#include "runtime/vm.h"
#include <cmath>

// ---------------------------------------------------------------- execution

bool VM::busy() const {
  return std::any_of(threads.begin(), threads.end(),
                     [](auto &t) { return !t->done; });
}
void VM::finish(Thread &th) {
  th.done = true;
  th.poll = nullptr;
}
void VM::stepThread(Thread &th) {
  if (th.done)
    return;
  if (th.waiting) {
    Ctx ctx{*this, th, *th.target};
    Value v;
    if (th.poll && !th.poll(ctx, v))
      return;
    if (th.done)
      return;
    if (th.pollResult && !th.stack.empty())
      th.stack.back() = v;
    th.waiting = th.pollResult = false;
    th.poll = nullptr;
  }
  execute(th);
}
void VM::execute(Thread &th) {
  Script *script = th.script;
  const Ins *code = script->code.data();
  int pc = th.pc;
  auto &st = th.stack;
  Target &t = *th.target;
  Ctx ctx{*this, th, t};
  double warpStart = -1;
  int spins = 0;
  const double warpLimit = opt.warpTimer ? 500 : 10000;
  auto leave = [&] {
    th.script = script;
    th.pc = pc;
  };
  auto binary = [&](auto fn) {
    auto n = st.size();
    double v = fn(st[n - 2].num(), st[n - 1].num());
    st.pop_back();
    st.back().setNum(v);
  };
  for (;;) {
    const Ins &in = code[pc++];
    switch (in.op) {
    case Op::Push:
      st.push_back(script->pool[in.a]);
      break;
    case Op::Pop:
      st.pop_back();
      break;
    case Op::GetGlobal:
      st.push_back(order.front()->vars[in.a]->value);
      break;
    case Op::GetLocal:
      st.push_back(t.vars[in.a]->value);
      break;
    case Op::SetGlobal:
    case Op::SetLocal: {
      auto &v = in.op == Op::SetGlobal ? order.front()->vars[in.a]->value
                                       : t.vars[in.a]->value;
      v = std::move(st.back());
      st.pop_back();
      break;
    }
    case Op::ChangeGlobal:
    case Op::ChangeLocal: {
      auto &v = in.op == Op::ChangeGlobal ? order.front()->vars[in.a]->value
                                          : t.vars[in.a]->value;
      v.setNum(v.num() + st.back().num());
      st.pop_back();
      break;
    }
    case Op::Jump:
      pc = in.a;
      break;
    case Op::JumpFalse:
    case Op::JumpTrue: {
      bool on = st.back().truthy();
      st.pop_back();
      if (on == (in.op == Op::JumpTrue))
        pc = in.a;
      break;
    }
    case Op::RepeatInit:
      // Scratch rounds the count half up.
      st.back().setNum(std::floor(st.back().num() + .5));
      break;
    case Op::Repeat: {
      double n = st.back().raw();
      if (n >= .5)
        st.back().setNum(n - 1);
      else {
        st.pop_back();
        pc = in.a;
      }
      break;
    }
    case Op::ForEachInit:
      st.back().setNum(st.back().num());
      st.push_back(0);
      break;
    case Op::ForEach: {
      auto n = st.size();
      double i = st[n - 1].raw();
      if (i < st[n - 2].raw()) {
        st[n - 1].setNum(i + 1);
        st.push_back(i + 1);
      } else {
        st.pop_back();
        st.pop_back();
        pc = in.a;
      }
      break;
    }
    case Op::Yield:
      if (!th.warp) {
        leave();
        return;
      }
      if ((++spins & 63) == 0) {
        double ms = double(clock.elapsed());
        if (warpStart < 0)
          warpStart = ms;
        else if (ms - warpStart > warpLimit) {
          leave();
          return;
        }
      }
      break;
    case Op::Call: {
      auto p = script->procs[in.a];
      if (!p->script)
        compileProc(*th.unit, t, *p);
      // Recursion outside "run without screen refresh" yields, which keeps
      // endless recursion from freezing the project.
      bool recursive = false;
      if (!th.warp) {
        recursive = th.proc == p;
        for (int i = int(th.frames.size()) - 1, k = 0; i >= 0 && k < 5; --i, ++k)
          recursive |= th.frames[i].proc == p;
      }
      if (th.frames.size() > 200000) {
        finish(th);
        return;
      }
      th.frames.push_back({script, pc, th.base, th.warp, th.proc});
      th.base = int(st.size()) - in.n;
      th.warp = th.warp || p->warp;
      th.proc = p;
      script = p->script;
      code = script->code.data();
      pc = 0;
      if (recursive) {
        leave();
        return;
      }
      if (th.warp && (++spins & 1023) == 0) {
        double ms = double(clock.elapsed());
        if (warpStart < 0)
          warpStart = ms;
        else if (ms - warpStart > warpLimit) {
          leave();
          return;
        }
      }
      break;
    }
    case Op::Arg:
      st.push_back(st[th.base + in.a]);
      break;
    case Op::Return: {
      if (th.frames.empty()) {
        finish(th);
        return;
      }
      Value v = std::move(st.back());
      st.resize(th.base);
      st.push_back(std::move(v));
      auto f = th.frames.back();
      th.frames.pop_back();
      script = f.script;
      code = script->code.data();
      pc = f.pc;
      th.base = f.base;
      th.warp = f.warp;
      th.proc = f.proc;
      break;
    }
    case Op::Finish:
      finish(th);
      return;
    case Op::StopScript:
      finish(th);
      return;
    case Op::StopAll:
      stopAll();
      finish(th);
      return;
    case Op::Report:
      th.result = st.back();
      th.report = true;
      finish(th);
      return;
    case Op::HatTest: {
      auto id = st.back().str();
      st.pop_back();
      bool on = st.back().truthy();
      st.pop_back();
      auto old = t.edges.value(id, Value(false)).truthy();
      t.edges[id] = Value(on);
      if (!on || old) {
        finish(th);
        return;
      }
      break;
    }
    case Op::Prim:
    case Op::Ext: {
      auto base = st.size() - in.n;
      // Arguments stay on the stack during the call so that nothing the
      // primitive starts can invalidate them.
      Value args[4];
      std::vector<Value> many;
      Value *a = args;
      if (in.n > 4) {
        many.resize(in.n);
        a = many.data();
      }
      for (int i = 0; i < in.n; ++i)
        a[i] = std::move(st[base + i]);
      st.resize(base);
      Value v = in.op == Op::Prim ? script->prims[in.a](ctx, a)
                                  : extensions->call(ctx, script->exts[in.a], a);
      st.push_back(std::move(v));
      if (th.done)
        return;
      if (th.poll) {
        th.waiting = true;
        leave();
        return;
      }
      break;
    }
    case Op::Add:
      binary([](double a, double b) { return a + b; });
      break;
    case Op::Sub:
      binary([](double a, double b) { return a - b; });
      break;
    case Op::Mul:
      binary([](double a, double b) { return a * b; });
      break;
    case Op::Div:
      binary([](double a, double b) { return a / b; });
      break;
    case Op::Mod:
      binary([](double a, double b) {
        double r = std::fmod(a, b);
        if (r / b < 0)
          r += b;
        return r;
      });
      break;
    case Op::Round:
      st.back().setNum(std::floor(st.back().num() + .5));
      break;
    case Op::Lt:
    case Op::Gt:
    case Op::Eq: {
      auto n = st.size();
      double d = Value::compare(st[n - 2], st[n - 1]);
      st.pop_back();
      st.back() = Value(in.op == Op::Lt ? d < 0 : in.op == Op::Gt ? d > 0 : d == 0);
      break;
    }
    case Op::And:
    case Op::Or: {
      bool b = st.back().truthy();
      st.pop_back();
      bool a = st.back().truthy();
      st.back() = Value(in.op == Op::And ? a && b : a || b);
      break;
    }
    case Op::Not:
      st.back() = Value(!st.back().truthy());
      break;
    }
  }
}

std::vector<ThreadP> VM::startHats(const QString &op, const QString &match,
                                   Target *only, bool restart) {
  std::vector<ThreadP> started;
  auto wanted = match.toUpper();
  auto targets = order; // scripts may add or remove clones
  for (auto it = targets.rbegin(); it != targets.rend(); ++it) {
    if (only && it->get() != only)
      continue;
    auto unit = unitOf(*(*it)->sprite);
    for (auto &h : unit->hats) {
      if (h.op != op || (!match.isNull() && h.match != wanted))
        continue;
      ThreadP *existing = nullptr;
      for (auto &th : threads)
        if (!th->done && !th->clicked && th->target == *it &&
            th->top == h.block) {
          existing = &th;
          break;
        }
      if (existing && !restart)
        continue;
      auto th = std::make_shared<Thread>();
      th->target = *it;
      th->unit = unit;
      th->top = h.block;
      th->script = compile(*unit, **it, h.block, op);
      if (existing) {
        finish(**existing);
        *existing = th;
      } else
        threads.push_back(th);
      started.push_back(th);
    }
  }
  return started;
}
ThreadP VM::runScript(TargetP target, const QString &block, bool report) {
  auto unit = unitOf(*target->sprite);
  auto th = std::make_shared<Thread>();
  th->target = target;
  th->unit = unit;
  th->top = block;
  th->clicked = true;
  th->script = compile(*unit, *target, block, report ? "report" : QString());
  threads.push_back(th);
  return th;
}
ThreadP VM::toggleScript(TargetP target, const QString &block) {
  bool stopped = false;
  for (auto &th : threads)
    if (!th->done && th->target == target && th->top == block) {
      finish(*th);
      stopped = true;
    }
  if (stopped)
    return {};
  auto op = target->sprite->unit->blocks.value(block).toObject()["opcode"]
                .toString();
  auto spec = findSpec(op);
  bool report = spec && (spec->shape == Shape::Reporter ||
                         spec->shape == Shape::Boolean);
  if (op == "procedures_call")
    report = target->sprite->unit->blocks.value(block).toObject()["mutation"]
                 .toObject().value("return").toVariant().toInt() > 0;
  return runScript(target, block, report);
}
QSet<QString> VM::glowing(const Sprite *sprite) const {
  QSet<QString> ids;
  for (auto &th : threads)
    if (!th->done && th->target->sprite.get() == sprite)
      ids << th->top;
  return ids;
}
QSet<QString> VM::running(const Sprite *sprite) const {
  QSet<QString> ids;
  auto add = [&](const Script *s, int pc) {
    // The counter is already behind the instruction that a script waits in.
    auto it = std::upper_bound(s->marks.begin(), s->marks.end(), pc - 1, [](int at, auto &m) { return at < m.first; });
    if (it != s->marks.begin())
      ids << std::prev(it)->second;
  };
  for (auto &th : threads)
    if (!th->done && th->script && th->target->sprite.get() == sprite) {
      add(th->script, th->pc);
      for (size_t i = th->frames.size(), least = i > 50 ? i - 50 : 0; i-- > least;)
        add(th->frames[i].script, th->frames[i].pc);
    }
  return ids;
}
void VM::edgeHats() {
  QSet<QString> used;
  for (auto &s : sprites)
    if (auto u = unitOf(*s.second))
      used |= u->edges;
  for (auto &op : std::as_const(used))
    startHats(op, {}, nullptr, false);
  if (extensions)
    for (auto &t : std::vector<TargetP>(order))
      for (auto &h : unitOf(*t->sprite)->hats)
        if (extensions->has(h.op))
          startHats(h.op, {}, t.get(), false);
}
void VM::step() {
  // While paused too, or interpolation would repeat the last movement forever.
  for (auto &t : order) {
    t->lastX = t->x;
    t->lastY = t->y;
    t->lastDir = t->dir;
    t->lastSize = t->size;
    t->lastSeen = t->visible;
  }
  if (paused)
    return;
  untilDraw = untilDraw > 0 ? untilDraw - 1 : perDraw - 1;
  mic.poll();
  animateLooks();
  std::erase_if(threads, [](auto &t) { return t->done; });
  if (order.empty())
    return;
  edgeHats();
  redraw = false;
  QElapsedTimer timer;
  timer.start();
  const double budget = 750 / (qMax(1., opt.fps > 0 ? opt.fps : 60.) * pace);
  int active = 1;
  while (!threads.empty() && active && double(timer.nsecsElapsed()) / 1e6 < budget &&
         (opt.turbo || !redraw)) {
    active = 0;
    for (size_t i = 0; i < threads.size(); ++i) {
      auto th = threads[i];
      if (th->done)
        continue;
      if (th->drawOnly && !drawing()) {
        redraw = true; // one round is enough for this step
        continue;
      }
      stepThread(*th);
      if (th->done) {
        if (th->report)
          emit reported(th->top, th->result.str());
      } else if (!th->waiting)
        ++active;
      if (paused)
        break;
    }
    std::erase_if(threads, [](auto &t) { return t->done; });
    if (paused)
      break;
  }
}
void VM::greenFlag() {
  stopAll();
  resetTimer();
  for (auto &t : order)
    t->edges.clear();
  setPaused(false);
  startHats("event_whenflagclicked");
}
void VM::stopAll() {
  for (auto &th : threads)
    finish(*th);
  std::erase_if(order, [&](auto &t) {
    if (!t->original)
      mixer.stopOwner(t.get());
    return !t->original;
  });
  clones = 0;
  mixer.stopAll();
  temps.clear();
  asking = false;
  question.clear();
  for (auto &t : order) {
    t->bubble = {};
    std::fill(t->fx, t->fx + FxCount, 0.);
    resetLooks(*t);
    t->pitch = t->pan = 0;
    applyAudio(*t);
  }
  setPaused(false);
  redraw = true;
}
double VM::now() const {
  return (paused ? pausedAt : flow()) - pausedTotal;
}
void VM::setSpeed(double times) {
  paceFrom = flow();
  paceSince = double(clock.nsecsElapsed()) / 1e6;
  pace = qBound(.1, times, 20.);
  mixer.setSpeed(pace);
}
void VM::setPaused(bool on) {
  if (on == paused)
    return;
  double t = flow();
  if (on)
    pausedAt = t;
  else
    pausedTotal += t - pausedAt;
  paused = on;
  mixer.setPaused(on);
}
double VM::loudness() {
  if (!mic.active()) {
    if (!micAsked) {
      micAsked = true;
      emit micWanted();
    }
    return -1;
  }
  return mic.level;
}
