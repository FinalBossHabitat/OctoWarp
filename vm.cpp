#include "vm.h"
#include <QFontDatabase>
#include "specs.h"
#include <cmath>

double wrapDirection(double d) {
  if (!std::isfinite(d))
    return 90;
  return d - std::floor((d + 179) / 360) * 360;
}

// ---------------------------------------------------------------- compiler

struct Compiler {
  VM &vm;
  Unit &unit;
  Target &t;
  Script &s;
  const ProcInfo *info = nullptr;

  int put(Op op, int a = 0, int n = 0) {
    s.code.push_back({op, quint16(n), a});
    return int(s.code.size()) - 1;
  }
  int here() const { return int(s.code.size()); }
  void patch(int at) { s.code[at].a = here(); }
  void push(const Value &v) {
    s.pool.push_back(v);
    put(Op::Push, int(s.pool.size()) - 1);
  }
  Obj block(const QString &id) const { return unit.blocks.value(id).toObject(); }

  // Text such as "0" may reach "switch costume", where it is a name before it
  // is a number.
  bool namesCostume(const Obj &b, const QString &text) const {
    if (b["opcode"].toString().startsWith("operator_"))
      return false;
    for (auto &c : t.sprite->costumes)
      if (c->name == text)
        return true;
    return false;
  }
  void input(const Obj &b, const QString &name, bool boolean = false) {
    auto a = b["inputs"].toObject().value(name).toArray();
    auto v = a.at(1);
    if (v.isArray()) {
      auto lit = v.toArray();
      int kind = lit.at(0).toInt();
      auto text = lit.at(1).toVariant().toString();
      push(kind == 11 || (kind == 10 && namesCostume(b, text)) ? Value(text) : Value::literal(text));
    } else if (v.isString() && unit.blocks.contains(v.toString()))
      expression(v.toString());
    else
      push(boolean ? Value(false) : Value(QString()));
  }
  QString field(const Obj &b, const QString &name, int part = 0) const {
    return b["fields"].toObject().value(name).toArray().at(part).toVariant()
        .toString();
  }
  int prim(Prim fn) {
    s.prims.push_back(fn);
    return int(s.prims.size()) - 1;
  }
  void extension(const QString &id, const Obj &b) {
    ExtCall c{b["opcode"].toString(), id, {}};
    for (auto &k : b["inputs"].toObject().keys()) {
      if (k.startsWith("SUBSTACK"))
        continue;
      auto spec = findSpec(c.op);
      auto p = spec ? spec->part(k) : nullptr;
      input(b, k, p && p->kind == Part::Bool);
      c.names << k;
    }
    for (auto &k : b["fields"].toObject().keys()) {
      push(field(b, k));
      c.names << k;
    }
    s.exts.push_back(c);
    put(Op::Ext, int(s.exts.size()) - 1, int(c.names.size()));
  }
  // Pushes arguments, then emits the call. Leaves one value.
  bool primitive(const QString &id, const Obj &b) {
    auto op = b["opcode"].toString();
    auto it = primitives().constFind(op);
    if (it == primitives().constEnd()) {
      if (vm.extensions && vm.extensions->has(op)) {
        extension(id, b);
        return true;
      }
      return false;
    }
    auto inputs = b["inputs"].toObject(), fields = b["fields"].toObject();
    auto spec = findSpec(op);
    for (auto &name : it->args) {
      if (name == "LIST" && fields.contains(name)) {
        push(vm.slot(t, field(b, name, 1), field(b, name), true));
      } else if (name == "TABLE" && fields.contains(name)) {
        auto found = vm.findTable(t, field(b, name, 1));
        if (!found)
          found = vm.findTable(t, field(b, name));
        push(found ? found->id : QString());
      } else if (name == "#id")
        push(field(b, fields.contains("LIST") ? "LIST" : fields.contains("TABLE") ? "TABLE" : "VARIABLE", 1));
      else if (inputs.contains(name))
        input(b, name);
      else if (fields.contains(name))
        push(field(b, name));
      else {
        auto p = spec ? spec->part(name) : nullptr;
        push(p && p->kind == Part::Bool ? Value(false) : Value(QString()));
      }
    }
    put(Op::Prim, prim(it->fn), int(it->args.size()));
    return true;
  }
  void variable(const Obj &b, Op global, Op local) {
    int slot = vm.slot(t, field(b, "VARIABLE", 1), field(b, "VARIABLE"), false);
    if (slot < 0)
      put(global, -1 - slot);
    else
      put(local, slot);
  }
  bool call(const Obj &b) {
    auto code = b["mutation"].toObject()["proccode"].toString();
    auto it = unit.procs.constFind(code);
    if (it == unit.procs.constEnd())
      return false;
    auto p = it->get();
    for (int i = 0; i < p->info->ids.size(); ++i) {
      auto def = p->info->defaults.value(i);
      if (b["inputs"].toObject().contains(p->info->ids[i]))
        input(b, p->info->ids[i], def == "false");
      else
        push(def == "false" ? Value(false) : Value::literal(def));
    }
    s.procs.push_back(p);
    put(Op::Call, int(s.procs.size()) - 1, int(p->info->ids.size()));
    return true;
  }
  void expression(const QString &id) {
    const auto b = block(id);
    const auto op = b["opcode"].toString();
    static const QHash<QString, QPair<Op, QStringList>> binary = {
        {"operator_add", {Op::Add, {"NUM1", "NUM2"}}},
        {"operator_subtract", {Op::Sub, {"NUM1", "NUM2"}}},
        {"operator_multiply", {Op::Mul, {"NUM1", "NUM2"}}},
        {"operator_divide", {Op::Div, {"NUM1", "NUM2"}}},
        {"operator_mod", {Op::Mod, {"NUM1", "NUM2"}}},
        {"operator_lt", {Op::Lt, {"OPERAND1", "OPERAND2"}}},
        {"operator_gt", {Op::Gt, {"OPERAND1", "OPERAND2"}}},
        {"operator_equals", {Op::Eq, {"OPERAND1", "OPERAND2"}}},
        {"operator_and", {Op::And, {"OPERAND1", "OPERAND2"}}},
        {"operator_or", {Op::Or, {"OPERAND1", "OPERAND2"}}},
        {"operator_not", {Op::Not, {"OPERAND"}}},
        {"operator_round", {Op::Round, {"NUM"}}}};
    if (auto it = binary.constFind(op); it != binary.constEnd()) {
      bool logic = it->first == Op::And || it->first == Op::Or ||
                   it->first == Op::Not;
      for (auto &n : it->second)
        input(b, n, logic);
      put(it->first);
    } else if (op == "data_variable")
      variable(b, Op::GetGlobal, Op::GetLocal);
    else if (op.startsWith("argument_reporter")) {
      auto name = field(b, "VALUE");
      int i = info ? int(info->names.lastIndexOf(name)) : -1;
      if (i >= 0)
        put(Op::Arg, i);
      else if (name.toLower() == "is compiled?" ||
               name.toLower() == "is turbowarp?")
        push(op.endsWith("boolean"));
      else
        push(op.endsWith("boolean") ? Value(false) : Value(0));
    } else if (op == "procedures_call") {
      if (!call(b))
        push(0);
    } else if (primitive(id, b)) {
    } else {
      // Menu shadows and unknown reporters evaluate to their field.
      auto f = b["fields"].toObject();
      // It stays text: a costume called "0" is not costume number 0.
      push(f.isEmpty() ? Value(0) : Value(f.begin()->toArray().at(0).toVariant().toString()));
    }
  }
  void body(const Obj &b, const char *name) {
    stack(b["inputs"].toObject()[QLatin1String(name)].toArray().at(1)
              .toString());
  }
  void stack(QString id) {
    int guard = int(unit.blocks.size()) + 1;
    while (!id.isEmpty() && guard-- > 0) {
      auto b = block(id);
      if (b.isEmpty())
        break;
      statement(id, b);
      id = b["next"].toString();
    }
  }
  void statement(const QString &id, const Obj &b) {
    auto op = b["opcode"].toString();
    if (op == "control_repeat") {
      input(b, "TIMES");
      put(Op::RepeatInit);
      int top = here();
      int test = put(Op::Repeat);
      body(b, "SUBSTACK");
      put(Op::Yield);
      put(Op::Jump, top);
      patch(test);
    } else if (op == "control_forever") {
      int top = here();
      body(b, "SUBSTACK");
      put(Op::Yield);
      put(Op::Jump, top);
    } else if (op == "control_while" || op == "control_repeat_until") {
      int top = here();
      input(b, "CONDITION", true);
      int test = put(op == "control_while" ? Op::JumpFalse : Op::JumpTrue);
      body(b, "SUBSTACK");
      put(Op::Yield);
      put(Op::Jump, top);
      patch(test);
    } else if (op == "control_wait_until") {
      int top = here();
      input(b, "CONDITION", true);
      int test = put(Op::JumpTrue);
      put(Op::Yield);
      put(Op::Jump, top);
      patch(test);
    } else if (op == "control_for_each" || op == "table_foreach") {
      if (op == "table_foreach") {
        auto size = b;
        size["opcode"] = field(b, "PART") == "columns" ? "table_columns" : "table_rows";
        primitive(id, size);
      } else
        input(b, "VALUE");
      put(Op::ForEachInit);
      int top = here();
      int test = put(Op::ForEach);
      variable(b, Op::SetGlobal, Op::SetLocal);
      body(b, "SUBSTACK");
      put(Op::Yield);
      put(Op::Jump, top);
      patch(test);
    } else if (op == "lmsTempVars2_forEachThreadVariable") {
      input(b, "NUM");
      put(Op::ForEachInit);
      int top = here();
      int test = put(Op::ForEach);
      input(b, "VAR");
      put(Op::Prim, prim(primitives()["#eachThreadVariable"].fn), 2);
      put(Op::Pop);
      body(b, "SUBSTACK");
      put(Op::Yield);
      put(Op::Jump, top);
      patch(test);
    } else if (op == "control_if" || op == "control_if_else") {
      input(b, "CONDITION", true);
      int test = put(Op::JumpFalse);
      body(b, "SUBSTACK");
      if (op == "control_if_else") {
        int skip = put(Op::Jump);
        patch(test);
        body(b, "SUBSTACK2");
        patch(skip);
      } else
        patch(test);
    } else if (op == "control_all_at_once") {
      body(b, "SUBSTACK");
    } else if (op == "control_stop") {
      auto what = field(b, "STOP_OPTION");
      if (what == "all")
        put(Op::StopAll);
      else if (what == "this script") {
        push(QString());
        put(Op::Return);
      } else if (primitive(id, b))
        put(Op::Pop);
    } else if (op == "procedures_return") {
      input(b, "VALUE");
      put(Op::Return);
    } else if (op == "data_setvariableto") {
      input(b, "VALUE");
      variable(b, Op::SetGlobal, Op::SetLocal);
    } else if (op == "data_changevariableby") {
      input(b, "VALUE");
      variable(b, Op::ChangeGlobal, Op::ChangeLocal);
    } else if (op == "procedures_call") {
      if (call(b))
        put(Op::Pop);
    } else if (primitive(id, b))
      put(Op::Pop);
  }
};

int VM::slot(Target &t, const QString &id, const QString &name, bool list) {
  auto &own = list ? t.sprite->listIds : t.sprite->varIds;
  auto &global = list ? stageTarget().sprite->listIds
                      : stageTarget().sprite->varIds;
  if (int i = int(own.indexOf(id)); i >= 0 && !id.isEmpty())
    return i;
  if (int i = int(global.indexOf(id)); i >= 0 && !id.isEmpty())
    return -1 - i;
  auto byName = [&](Target &o, const QStringList &ids) {
    for (int i = 0; i < ids.size(); ++i)
      if (!ids[i].isEmpty() &&
          (list ? o.lists[i]->name : o.vars[i]->name) == name)
        return i;
    return -1;
  };
  if (int i = byName(t, own); i >= 0)
    return i;
  if (int i = byName(stageTarget(), global); i >= 0)
    return -1 - i;
  own << (id.isEmpty() ? newId() : id);
  for (auto &o : order)
    if (o->sprite == t.sprite) {
      if (list) {
        o->lists.push_back(std::make_shared<List>());
        o->lists.back()->id = own.last();
        o->lists.back()->name = name;
      } else {
        o->vars.push_back(std::make_shared<Var>());
        o->vars.back()->id = own.last();
        o->vars.back()->name = name;
      }
    }
  return int(own.size()) - 1;
}

UnitP VM::unitOf(Sprite &s) {
  if (s.unit && !s.unit->indexed) {
    auto &u = *s.unit;
    u.indexed = true;
    for (auto it = u.blocks.begin(); it != u.blocks.end(); ++it) {
      const auto b = it->toObject();
      if (!b["topLevel"].toBool())
        continue;
      auto op = b["opcode"].toString();
      if (op == "procedures_definition") {
        auto proto = b["inputs"].toObject().value("custom_block").toArray()
                         .at(1).toString();
        auto info = std::make_unique<ProcInfo>(ProcInfo::from(
            u.blocks.value(proto).toObject()["mutation"].toObject()));
        // The first definition wins when names clash, as in Scratch.
        if (u.procs.contains(info->code))
          continue;
        auto p = std::make_shared<Proc>();
        p->info = info.get();
        p->root = b["next"].toString();
        p->warp = info->warp;
        u.procs[info->code] = p;
        u.infos.push_back(std::move(info));
        continue;
      }
      auto spec = findSpec(op);
      bool hat = op.startsWith("event_when") || op == "control_start_as_clone" ||
                 (spec && spec->shape == Shape::Hat);
      if (!hat)
        continue;
      QString match;
      auto f = b["fields"].toObject();
      if (!f.isEmpty())
        match = f.begin()->toArray().at(0).toVariant().toString().toUpper();
      else if (op.startsWith("makeymakey_")) {
        auto in = b["inputs"].toObject();
        if (!in.isEmpty())
          match = u.blocks.value(in.begin()->toArray().at(1).toString())
                      .toObject()["fields"].toObject().begin()
                      ->toArray().at(0).toString().toUpper();
      }
      u.hats << HatDef{op, it.key(), match};
      if (op == "event_whengreaterthan" || op == "event_whentouchingobject" || op == "lmsclonesplus_whenCloneStartsWithVar")
        u.edges << op;
    }
  }
  return s.unit;
}

Script *VM::compile(Unit &unit, Target &t, const QString &block,
                    const QString &hat) {
  auto key = hat + "\n" + block;
  if (auto it = unit.scripts.constFind(key); it != unit.scripts.constEnd())
    return it->get();
  auto s = std::make_shared<Script>();
  unit.scripts[key] = s;
  Compiler c{*this, unit, t, *s};
  auto b = c.block(block);
  auto op = b["opcode"].toString();
  auto spec = findSpec(op);
  if (hat == "report") {
    c.expression(block);
    c.put(Op::Report);
  } else if (!hat.isEmpty()) {
    if (op == "event_whengreaterthan") {
      c.push(c.field(b, "WHENGREATERTHANMENU"));
      c.input(b, "VALUE");
      c.put(Op::Prim, c.prim([](Ctx &x, Value *a) -> Value {
               double v = a[0].str().toLower() == "timer" ? x.vm.timerSeconds()
                                                          : x.vm.loudness();
               return v > a[1].num();
             }),
             2);
      c.push(block);
      c.put(Op::HatTest);
    } else if (op == "event_whentouchingobject") {
      c.input(b, "TOUCHINGOBJECTMENU");
      c.put(Op::Prim, c.prim(primitives()["sensing_touchingobject"].fn), 1);
      c.push(block);
      c.put(Op::HatTest);
    } else if (op == "lmsclonesplus_whenCloneStartsWithVar") {
      c.primitive(block, b);
      c.push(block);
      c.put(Op::HatTest);
    } else if (extensions && extensions->has(op)) {
      c.extension(block, b);
      c.push(block);
      c.put(Op::HatTest);
    }
    c.stack(b["next"].toString());
  } else
    c.stack(spec && spec->shape == Shape::Hat ? b["next"].toString() : block);
  c.put(Op::Finish);
  return s.get();
}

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
      if (!p->script) {
        auto s = std::make_shared<Script>();
        th.unit->scripts["#proc\n" + p->info->code] = s;
        p->script = s.get();
        Compiler c{*this, *th.unit, t, *s, p->info};
        c.stack(p->root);
        c.push(QString());
        c.put(Op::Return);
      }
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
  if (paused)
    return;
  untilDraw = untilDraw > 0 ? untilDraw - 1 : perDraw - 1;
  for (auto &t : order) {
    t->lastX = t->x;
    t->lastY = t->y;
    t->lastDir = t->dir;
    t->lastSize = t->size;
    t->lastSeen = t->visible;
  }
  mic.poll();
  animateLooks();
  std::erase_if(threads, [](auto &t) { return t->done; });
  if (order.empty())
    return;
  edgeHats();
  redraw = false;
  QElapsedTimer timer;
  timer.start();
  const double budget = 750 / qMax(1., opt.fps > 0 ? opt.fps : 60.);
  int active = 1;
  while (!threads.empty() && active && double(timer.elapsed()) < budget &&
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
  return (paused ? pausedAt : double(clock.nsecsElapsed()) / 1e6) - pausedTotal;
}
void VM::setPaused(bool on) {
  if (on == paused)
    return;
  double t = double(clock.nsecsElapsed()) / 1e6;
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

// ---------------------------------------------------------------- input

void VM::mouse(double x, double y, bool down, int button) {
  mouseX = qBound(-opt.width / 2., x, opt.width / 2.);
  mouseY = qBound(-opt.height / 2., y, opt.height / 2.);
  if (button)
    mouseButtons = down ? mouseButtons | button : mouseButtons & ~button;
}
void VM::click(double x, double y) {
  if (paused)
    return;
  auto t = pick(x, y);
  startHats(!t || t->stage() ? "event_whenstageclicked"
                             : "event_whenthisspriteclicked",
            {}, t ? t : &stageTarget());
}
void VM::key(const QString &name, bool down) {
  if (!down) {
    keys.remove(name);
    return;
  }
  bool fresh = !keys.contains(name);
  keys.insert(name);
  lastKey = name;
  if (paused)
    return;
  startHats("event_whenkeypressed", name, nullptr, false);
  startHats("event_whenkeypressed", "any", nullptr, false);
  if (!fresh)
    return;
  static const QHash<QString, QString> makey = {{"space", "SPACE"},
                                                {"up arrow", "UP"},
                                                {"down arrow", "DOWN"},
                                                {"left arrow", "LEFT"},
                                                {"right arrow", "RIGHT"}};
  auto code = makey.value(name, name.toUpper());
  startHats("makeymakey_whenMakeyKeyPressed", code, nullptr, false);
  static QStringList recent;
  recent << code;
  if (recent.size() > 12)
    recent.removeFirst();
  for (int n = 1; n <= recent.size(); ++n)
    startHats("makeymakey_whenCodePressed",
              QStringList(recent.mid(recent.size() - n)).join(' '), nullptr,
              false);
}
bool VM::keyDown(const QString &name) const {
  return name == "any" ? !keys.isEmpty() : keys.contains(name);
}
QString keyNameFromScratch(const Value &v) {
  if (v.isNum() || (!v.isBlank() && !std::isnan(v.jsNum()) && v.str().size() > 1)) {
    double n = v.num();
    if (n >= 48 && n <= 90)
      return QString(QChar(int(n))).toLower();
    static const QHash<int, QString> codes = {
        {32, "space"},      {37, "left arrow"}, {38, "up arrow"},
        {39, "right arrow"}, {40, "down arrow"}};
    if (auto s = codes.value(int(n)); !s.isEmpty())
      return s;
  }
  auto s = v.str();
  static const QSet<QString> named = {
      "space",     "left arrow", "up arrow", "right arrow", "down arrow",
      "enter",     "any",        "backspace", "delete",     "shift",
      "caps lock", "scroll lock", "control", "escape",      "insert",
      "home",      "end",        "page up",  "page down",   "tab"};
  if (named.contains(s.toLower()))
    return s.toLower();
  if (s == " ")
    return "space";
  return s.left(1).toLower();
}
void VM::answerQuestion(const QString &text) {
  answer = text;
  asking = false;
  question.clear();
}

// ---------------------------------------------------------------- targets

TargetP VM::targetFor(int uid) const {
  for (auto &t : order)
    if (t->original && t->sprite->uid == uid)
      return t;
  return {};
}
Target *VM::findTarget(const QString &name) const {
  for (auto &t : order)
    if (t->original && !t->stage() && t->sprite->name == name)
      return t.get();
  return nullptr;
}
void VM::setDirection(Target &t, double d) {
  if (t.stage() || !std::isfinite(d))
    return;
  t.dir = wrapDirection(d);
  changed(t);
}
void VM::setSize(Target &t, double s) {
  if (t.stage())
    return;
  if (auto c = t.skin(); c && !opt.removeFencing) {
    c->load(*assets);
    double w = qMax(1., c->size.width()), h = qMax(1., c->size.height());
    double low = qMin(1., qMax(5 / w, 5 / h));
    double high = qMin(1.5 * opt.width / w, 1.5 * opt.height / h);
    s = qMax(low, qMin(s / 100, high)) * 100;
  }
  t.size = qMax(0., s);
  changed(t);
}
void VM::setCostumeIndex(Target &t, double index) {
  int n = int(t.sprite->costumes.size());
  if (!n)
    return;
  index = std::isfinite(index) ? std::floor(index + .5) : 0;
  index -= std::floor(index / n) * n;
  if (t.text)
    t.text->shown = false;
  bool same = t.costume == int(index);
  t.costume = int(index);
  if (t.stage() && !same)
    emit backdropChanged();
  changed(t);
}
void VM::setCostume(Target &t, const Value &v, bool backdrop) {
  auto &list = t.sprite->costumes;
  if (v.isNum()) {
    setCostumeIndex(t, v.raw() - 1);
    return;
  }
  auto s = v.str();
  for (int i = 0; i < list.size(); ++i)
    if (list[i]->name == s) {
      setCostumeIndex(t, i);
      return;
    }
  if (s == (backdrop ? "next backdrop" : "next costume"))
    setCostumeIndex(t, t.costume + 1);
  else if (s == (backdrop ? "previous backdrop" : "previous costume"))
    setCostumeIndex(t, t.costume - 1);
  else if (backdrop && s == "random backdrop") {
    int n = int(list.size());
    if (n > 1) {
      int k = QRandomGenerator::global()->bounded(n - 1);
      setCostumeIndex(t, k + (k >= t.costume));
    }
  } else if (double n = v.jsNum(); !std::isnan(n) && !v.isBlank())
    setCostumeIndex(t, n - 1);
}
void VM::moveTo(Target &t, double x, double y, bool force) {
  if (t.stage() || std::isnan(x) || std::isnan(y))
    return;
  double ox = t.x, oy = t.y;
  if (!force && !opt.removeFencing) {
    auto b = bounds(t);
    double w = opt.width / 2., h = opt.height / 2.;
    double inset = std::floor(qMin(b.width(), b.height()) / 2);
    double sx = w - qMin(15., inset), sy = h - qMin(15., inset);
    double left = b.left(), right = b.right(), low = b.top(),
           high = b.bottom();
    if (right + x - ox < -sx)
      x = std::ceil(ox - (sx + right));
    else if (left + x - ox > sx)
      x = std::floor(ox + (sx - left));
    if (high + y - oy < -sy)
      y = std::ceil(oy - (sy + high));
    else if (low + y - oy > sy)
      y = std::floor(oy + (sy - low));
  }
  t.x = x;
  t.y = y;
  if (t.pen.down && !force)
    penLine(t, ox, oy, x, y);
  changed(t);
}
void VM::say(Target &t, const QString &text, bool think) {
  static int serial = 0;
  t.bubble.text = text.left(330);
  t.bubble.think = think;
  t.bubble.serial = ++serial;
  redraw = true;
}
void VM::goLayer(Target *t, int to) {
  auto it = std::find_if(order.begin(), order.end(),
                         [&](auto &o) { return o.get() == t; });
  if (it == order.end() || t->stage())
    return;
  auto p = *it;
  order.erase(it);
  order.insert(order.begin() + qBound(1, to, int(order.size())), p);
  redraw = true;
}
TargetP VM::clone(Target &t) {
  if (t.stage() || ((clones >= 300 && !opt.infiniteClones)))
    return {};
  auto c = std::make_shared<Target>(t);
  c->original = false;
  c->bubble = {};
  c->edges.clear();
  if (c->vfx)
    c->vfx = std::make_shared<Vfx>(*c->vfx);
  if (c->text) {
    // The outline starts over, as in the original extension.
    auto &from = *t.text;
    c->text = std::make_shared<TextLook>(from);
    c->text->anim = TextLook::Still;
    c->text->outline = 0;
    c->text->outlineColor = "#000000";
    ++c->text->serial;
  }
  for (auto &v : c->vars)
    v = std::make_shared<Var>(*v);
  for (auto &l : c->lists)
    l = std::make_shared<List>(*l);
  for (auto &x : c->tables)
    x = std::make_shared<Table>(*x);
  c->born = ++births;
  auto it = std::find_if(order.begin(), order.end(),
                         [&](auto &o) { return o.get() == &t; });
  order.insert(it, c);
  ++clones;
  applyAudio(*c);
  startHats("control_start_as_clone", {}, c.get());
  changed(*c);
  return c;
}
void VM::removeClone(Target *t) {
  if (t->original)
    return;
  for (auto &th : threads)
    if (th->target.get() == t)
      finish(*th);
  mixer.stopOwner(t);
  std::erase_if(order, [&](auto &o) { return o.get() == t; });
  --clones;
  redraw = true;
}
void VM::applyAudio(Target &t) {
  mixer.setOwner(&t, t.volume, t.pitch, t.pan);
}
int VM::playSound(Target &t, const Value &which) {
  auto &list = t.sprite->sounds;
  if (list.isEmpty())
    return 0;
  int index = -1;
  auto s = which.str();
  for (int i = 0; i < list.size() && index < 0; ++i)
    if (list[i].name == s)
      index = i;
  if (index < 0) {
    double n = which.jsNum();
    if (std::isnan(n) || which.isBlank())
      return 0;
    n = std::floor(n) - 1;
    n -= std::floor(n / double(list.size())) * double(list.size());
    index = int(n);
  }
  auto &d = list[index];
  if (!d.loaded) {
    d.loaded = true;
    try {
      d.clip = decodeAudio(assets->get(d.key));
    } catch (const QString &) {
    }
  }
  applyAudio(t);
  return mixer.play(d.clip, &t);
}

// ---------------------------------------------------------------- project

VM::VM() { clock.start(); }
VM::~VM() = default;

void VM::buildSprite(Sprite &s, const Obj &t, const QSet<QString> *keys) {
  auto want = [&](const char *k) { return !keys || keys->contains(k); };
  s.name = t["name"].toString();
  s.stage = t["isStage"].toBool();
  if (want("costumes")) {
    QVector<CostumeP> old = s.costumes;
    s.costumes.clear();
    for (auto v : t["costumes"].toArray()) {
      auto o = v.toObject();
      auto c = std::make_shared<Costume>();
      c->name = o["name"].toString();
      c->key = assetKey(o);
      c->center = {o["rotationCenterX"].toDouble(),
                   o["rotationCenterY"].toDouble()};
      c->resolution = qMax(1., o["bitmapResolution"].toDouble(1));
      for (auto &p : old)
        if (p->key == c->key && p->center == c->center && p->loaded &&
            p->resolution == c->resolution) {
          auto name = c->name;
          c = std::make_shared<Costume>(*p);
          c->name = name;
          break;
        }
      s.costumes << c;
    }
  }
  if (want("sounds")) {
    auto old = s.sounds;
    s.sounds.clear();
    for (auto v : t["sounds"].toArray()) {
      auto o = v.toObject();
      SoundDef d{o["name"].toString(), assetKey(o), {}, false};
      for (auto &p : old)
        if (p.key == d.key && p.loaded) {
          d.clip = p.clip;
          d.loaded = true;
        }
      s.sounds << d;
    }
  }
  if (want("blocks") || want("variables") || want("lists") || want("tables")) {
    s.unit = std::make_shared<Unit>();
    s.unit->blocks = t["blocks"].toObject();
  }
}
void VM::loadData(Target &t, const Obj &json) {
  auto &s = *t.sprite;
  auto apply = [&](const char *key, bool list) {
    auto all = json[QLatin1String(key)].toObject();
    auto &ids = list ? s.listIds : s.varIds;
    for (int i = 0; i < ids.size(); ++i)
      if (!all.contains(ids[i]))
        ids[i] = QString();
    for (auto it = all.begin(); it != all.end(); ++it) {
      auto a = it->toArray();
      int i = int(ids.indexOf(it.key()));
      if (i < 0) {
        i = int(ids.size());
        ids << it.key();
      }
      if (list) {
        while (int(t.lists.size()) < ids.size())
          t.lists.push_back(std::make_shared<List>());
        auto &l = *t.lists[i];
        l.id = it.key();
        l.name = a.at(0).toString();
        l.items.clear();
        for (auto v : a.at(1).toArray())
          l.items.push_back(Value::fromJson(v));
        ++l.revision;
      } else {
        while (int(t.vars.size()) < ids.size())
          t.vars.push_back(std::make_shared<Var>());
        auto &v = *t.vars[i];
        v.id = it.key();
        v.name = a.at(0).toString();
        v.value = Value::fromJson(a.at(1));
        v.cloud = a.at(2).toBool();
      }
    }
  };
  apply("variables", false);
  apply("lists", true);
  auto tables = json["tables"].toObject();
  t.tables.clear();
  for (auto it = tables.begin(); it != tables.end(); ++it) {
    auto a = it->toArray();
    auto x = std::make_shared<Table>();
    x->id = it.key();
    x->name = a.at(0).toString();
    x->fromJson(a.at(1).toArray(), a.at(2).toInt());
    t.tables.push_back(x);
  }
}
void VM::loadState(Target &t, const Obj &j) {
  t.x = j["x"].toDouble();
  t.y = j["y"].toDouble();
  t.dir = j["direction"].toDouble(90);
  t.size = j["size"].toDouble(100);
  t.visible = j.value("visible").toBool(true);
  t.draggable = j["draggable"].toBool();
  t.volume = j["volume"].toDouble(100);
  t.costume = qBound(0, j["currentCostume"].toInt(),
                     qMax(0, int(t.sprite->costumes.size()) - 1));
  auto r = j["rotationStyle"].toString();
  t.rotation = r == "left-right"     ? Target::LeftRight
               : r == "don't rotate" ? Target::None
                                     : Target::All;
  if (t.stage()) {
    t.visible = true;
    tempo = j["tempo"].toDouble(60);
  }
  applyAudio(t);
}
void VM::load(const Project &project) {
  stopAll();
  threads.clear();
  mixer.stopAll();
  order.clear();
  sprites.clear();
  monitors.clear();
  keys.clear();
  penClear();
  assets = project.assets;
  for (int id : std::as_const(fonts))
    QFontDatabase::removeApplicationFont(id);
  fonts.clear();
  for (auto v : project.root["customFonts"].toArray()) {
    auto f = v.toObject();
    if (f["system"].toBool())
      continue;
    try {
      int id = QFontDatabase::addApplicationFontFromData(assets->get(f["md5ext"].toString()));
      auto family = QFontDatabase::applicationFontFamilies(id).value(0);
      if (family.isEmpty())
        continue;
      fonts << id;
      // Costumes and text use the name the project gave the font.
      if (family != f["family"].toString())
        QFont::insertSubstitutions(f["family"].toString(), {family});
    } catch (const QString &) {
    }
  }
  perDraw = 1;
  untilDraw = 0;
  answer.clear();
  temps.clear();
  storage.clear();
  stored.clear();
  resetTimer();
  QVector<QPair<int, TargetP>> layered;
  for (int i = 0; i < project.targets.size(); ++i) {
    auto &j = project.targets[i];
    auto s = std::make_shared<Sprite>();
    s->uid = project.uids[i];
    buildSprite(*s, j, nullptr);
    sprites[s->uid] = s;
    auto t = std::make_shared<Target>();
    t->sprite = s;
    loadData(*t, j);
    loadState(*t, j);
    layered << qMakePair(s->stage ? INT_MIN : j["layerOrder"].toInt(), t);
  }
  std::stable_sort(layered.begin(), layered.end(),
                   [](auto &a, auto &b) { return a.first < b.first; });
  for (auto &l : layered)
    order.push_back(l.second);
  for (auto v : project.root["monitors"].toArray()) {
    Monitor m;
    m.json = v.toObject();
    m.visible = m.json["visible"].toBool();
    m.pos = {m.json["x"].toDouble(), m.json["y"].toDouble()};
    m.size = {m.json["width"].toDouble(), m.json["height"].toDouble()};
    monitors << m;
  }
  redraw = true;
}
void VM::sync(const Project &project,
              const QHash<int, QSet<QString>> &changed) {
  QSet<int> alive(project.uids.begin(), project.uids.end());
  for (auto it = sprites.begin(); it != sprites.end();) {
    if (alive.contains(it->first)) {
      ++it;
      continue;
    }
    auto gone = it->second;
    for (auto &th : threads)
      if (th->target->sprite == gone)
        finish(*th);
    for (auto &t : order)
      if (t->sprite == gone) {
        mixer.stopOwner(t.get());
        clones -= !t->original;
      }
    std::erase_if(order, [&](auto &t) { return t->sprite == gone; });
    it = sprites.erase(it);
  }
  for (int i = 0; i < project.targets.size(); ++i) {
    int uid = project.uids[i];
    auto &j = project.targets[i];
    auto found = sprites.find(uid);
    if (found == sprites.end()) {
      auto s = std::make_shared<Sprite>();
      s->uid = uid;
      buildSprite(*s, j, nullptr);
      sprites[uid] = s;
      auto t = std::make_shared<Target>();
      t->sprite = s;
      loadData(*t, j);
      loadState(*t, j);
      auto at = j["layerOrder"].toInt();
      order.insert(order.begin() + qBound(int(!s->stage), at, int(order.size())),
                   t);
      continue;
    }
    auto keys = changed.value(uid);
    if (keys.isEmpty())
      continue;
    auto &s = *found->second;
    buildSprite(s, j, &keys);
    // Variables and lists are resolved to slots at compile time.
    if (keys.contains("variables") || keys.contains("lists") || keys.contains("tables")) {
      if (s.stage)
        for (auto &o : sprites)
          if (o.second->unit) {
            auto blocks = o.second->unit->blocks;
            o.second->unit = std::make_shared<Unit>();
            o.second->unit->blocks = blocks;
          }
      for (auto &t : order)
        if (t->sprite.get() == &s)
          loadData(*t, j);
    }
    static const QSet<QString> state = {
        "x",       "y",        "direction",     "size",
        "visible", "volume",   "rotationStyle", "currentCostume",
        "draggable", "costumes", "tempo"};
    if (keys.intersects(state))
      if (auto t = targetFor(uid)) {
        // Only take over what was edited; the rest keeps its live value.
        Target live = *t;
        loadState(*t, j);
        if (!keys.contains("x")) t->x = live.x;
        if (!keys.contains("y")) t->y = live.y;
        if (!keys.contains("direction")) t->dir = live.dir;
        if (!keys.contains("size")) t->size = live.size;
        if (!keys.contains("visible")) t->visible = live.visible;
        if (!keys.contains("volume")) t->volume = live.volume;
        if (!keys.contains("rotationStyle")) t->rotation = live.rotation;
        if (!keys.contains("draggable")) t->draggable = live.draggable;
        applyAudio(*t);
      }
    if (keys.contains("costumes"))
      for (auto &t : order)
        if (t->sprite.get() == &s) {
          t->costume = qBound(0, t->costume, qMax(0, int(s.costumes.size()) - 1));
          t->silKey.clear();
          t->fxKey.clear();
        }
  }
  redraw = true;
}
// Costumes and sounds that scripts load belong to the project from then on, as
// in TurboWarp.
bool VM::flushAssets(Project &project) const {
  bool any = false;
  for (auto &t : order) {
    int at = t->original && t->sprite->assetsChanged ? project.indexOf(t->sprite->uid) : -1;
    if (at < 0)
      continue;
    any = true;
    t->sprite->assetsChanged = false;
    auto &j = project.targets[at];
    // What the project knows already keeps its other details.
    auto known = [&](const char *part) {
      QHash<QString, Obj> all;
      for (auto v : std::as_const(j)[QLatin1String(part)].toArray()) {
        auto o = v.toObject();
        auto key = assetKey(o);
        all[key + '\n' + o["name"].toString()] = o;
        if (!all.contains(key))
          all[key] = o;
      }
      return all;
    };
    auto entry = [](const QHash<QString, Obj> &all, const QString &key, const QString &name) {
      auto o = all.value(key + '\n' + name, all.value(key));
      if (o.isEmpty())
        o = Obj{{"assetId", key.section('.', 0, 0)}, {"md5ext", key}, {"dataFormat", key.section('.', -1)}};
      o["name"] = name;
      return o;
    };
    Arr list;
    auto old = known("costumes");
    for (auto &c : t->sprite->costumes) {
      auto o = entry(old, c->key, c->name);
      if (!o.contains("rotationCenterX")) {
        // Loading moves the centre to the drawing's own origin.
        auto center = c->loaded && c->vector ? c->center + c->box.topLeft() : c->center;
        o["bitmapResolution"] = c->resolution;
        o["rotationCenterX"] = center.x();
        o["rotationCenterY"] = center.y();
      }
      list << o;
    }
    j["costumes"] = list;
    j["currentCostume"] = qBound(0, t->costume, qMax(0, int(list.size()) - 1));
    list = {};
    old = known("sounds");
    for (auto &s : t->sprite->sounds) {
      auto o = entry(old, s.key, s.name);
      if (!o.contains("rate")) {
        o["format"] = "";
        o["rate"] = 44100;
        o["sampleCount"] = 0; // worked out when it is shown
      }
      list << o;
    }
    j["sounds"] = list;
  }
  return any;
}
void VM::flush(Project &project) const {
  flushAssets(project);
  auto put = [](Obj &o, const char *key, const QJsonValue &v) {
    if (o.value(QLatin1String(key)) != v)
      o[QLatin1String(key)] = v;
  };
  // Relative layers only; original numbers may have gaps.
  int layer = 0;
  QVector<QPair<int, int>> old;
  for (auto &t : order)
    if (t->original) {
      int i = project.indexOf(t->sprite->uid);
      if (i < 0)
        continue;
      auto &j = project.targets[i];
      if (!t->stage()) {
        put(j, "x", Value(t->x).json());
        put(j, "y", Value(t->y).json());
        put(j, "direction", t->dir);
        put(j, "size", t->size);
        put(j, "visible", t->visible);
        put(j, "draggable", t->draggable);
        put(j, "rotationStyle",
            t->rotation == Target::All         ? "all around"
            : t->rotation == Target::LeftRight ? "left-right"
                                               : "don't rotate");
      } else
        put(j, "tempo", tempo);
      put(j, "volume", t->volume);
      put(j, "currentCostume", qBound(0, t->costume, qMax(0, int(j["costumes"].toArray().size()) - 1)));
      old << qMakePair(i, j["layerOrder"].toInt());
      auto vars = j["variables"].toObject();
      bool dirty = false;
      for (size_t k = 0; k < t->vars.size(); ++k) {
        auto &v = *t->vars[k];
        if (t->sprite->varIds.value(int(k)).isEmpty())
          continue;
        auto a = vars.value(v.id).toArray();
        auto now = v.value.json();
        if (a.isEmpty())
          a = Arr{v.name, now};
        else if (a.at(1) == now)
          continue;
        else
          a[1] = now;
        vars[v.id] = a;
        dirty = true;
      }
      if (dirty)
        j["variables"] = vars;
      auto lists = j["lists"].toObject();
      dirty = false;
      for (size_t k = 0; k < t->lists.size(); ++k) {
        auto &l = *t->lists[k];
        if (t->sprite->listIds.value(int(k)).isEmpty())
          continue;
        Arr items;
        for (auto &v : l.items)
          items.append(v.json());
        auto a = lists.value(l.id).toArray();
        if (!a.isEmpty() && a.at(1).toArray() == items)
          continue;
        lists[l.id] = Arr{l.name, items};
        dirty = true;
      }
      if (dirty)
        j["lists"] = lists;
      if (!t->tables.empty()) {
        const auto old = j["tables"].toObject();
        Obj now;
        for (auto &x : t->tables)
          now[x->id] = Arr{x->name, x->json(), x->cols};
        if (old != now)
          j["tables"] = now;
      }
    }
  bool sorted = true;
  for (int i = 1; i < old.size(); ++i)
    sorted &= old[i - 1].second < old[i].second;
  if (!sorted)
    for (auto &p : old)
      project.targets[p.first]["layerOrder"] = layer++;
  Arr list;
  for (auto &m : monitors) {
    auto j = m.json;
    put(j, "visible", m.visible);
    put(j, "x", Value(m.pos.x()).json());
    put(j, "y", Value(m.pos.y()).json());
    put(j, "width", Value(m.size.width()).json());
    put(j, "height", Value(m.size.height()).json());
    if (auto v = monitorVar(m))
      put(j, "value", v->value.json());
    list.append(j);
  }
  if (project.root["monitors"].toArray() != list)
    project.root["monitors"] = list;
}

// ---------------------------------------------------------------- monitors

Var *VM::monitorVar(const Monitor &m) const {
  if (m.json["opcode"] != "data_variable")
    return nullptr;
  auto id = m.id();
  for (auto &t : order)
    if (t->original)
      if (int i = int(t->sprite->varIds.indexOf(id)); i >= 0)
        return t->vars[i].get();
  return nullptr;
}
List *VM::monitorList(const Monitor &m) const {
  if (m.json["opcode"] != "data_listcontents")
    return nullptr;
  auto id = m.id();
  for (auto &t : order)
    if (t->original)
      if (int i = int(t->sprite->listIds.indexOf(id)); i >= 0)
        return t->lists[i].get();
  return nullptr;
}
Table *VM::findTable(const Target &t, const QString &what) const {
  if (what.isEmpty())
    return nullptr;
  for (auto o : {&t, static_cast<const Target *>(&stageTarget())})
    for (auto &x : o->tables)
      if (x->id == what || x->name == what)
        return x.get();
  return nullptr;
}
Table *VM::monitorTable(const Monitor &m) const {
  if (m.json["opcode"] != "table_contents")
    return nullptr;
  auto id = m.id();
  for (auto &t : order)
    if (t->original)
      for (auto &x : t->tables)
        if (x->id == id)
          return x.get();
  return nullptr;
}
Value VM::monitorValue(const Monitor &m, bool *ok) {
  if (ok)
    *ok = true;
  if (auto v = monitorVar(m))
    return v->value;
  auto name = m.json["spriteName"].toString();
  auto t = name.isEmpty() ? &stageTarget() : findTarget(name);
  auto it = primitives().constFind(m.json["opcode"].toString());
  if (!t || it == primitives().constEnd()) {
    if (ok)
      *ok = false;
    return QString();
  }
  auto params = m.json["params"].toObject();
  std::vector<Value> args;
  for (auto &a : it->args)
    args.emplace_back(params.value(a).toString());
  args.emplace_back();
  Thread idle;
  Ctx c{*this, idle, *t};
  return it->fn(c, args.data());
}
QString VM::monitorLabel(const Monitor &m) const {
  QString name;
  if (auto v = monitorVar(m))
    name = v->name;
  else if (auto l = monitorList(m))
    name = l->name;
  else if (auto x = monitorTable(m))
    name = x->name;
  else {
    auto op = m.json["opcode"].toString();
    auto params = m.json["params"].toObject();
    if (auto s = findSpec(op))
      for (auto &p : s->parts) {
        auto text = p.text;
        if (p.kind == Part::Field) {
          text = params.value(p.name).toString().toLower();
          for (auto &o : splitOptions(p.options))
            if (o.second == params.value(p.name).toString())
              text = o.first;
        }
        // Scratch shows "costume number", "current year" as plain words.
        if (op == "sensing_current" && p.kind == Part::Label)
          continue;
        name += (name.isEmpty() ? "" : " ") + text;
      }
    if (name.isEmpty())
      name = op;
  }
  auto sprite = m.json["spriteName"].toString();
  if (!sprite.isEmpty())
    name = sprite + ": " + name;
  return name;
}
Monitor *VM::monitor(const QString &op, const Target *t, const Obj &params,
                     const QString &id, bool create) {
  auto spec = findSpec(op);
  bool data = dataKindOf(op) >= 0;
  QString sprite;
  if (t && !t->stage() && (data || (spec && spec->spriteOnly)))
    sprite = t->sprite->name;
  for (auto &m : monitors)
    if (data ? m.id() == id
             : m.json["opcode"] == op &&
                   m.json["spriteName"].toString() == sprite &&
                   m.json["params"].toObject() == params)
      return &m;
  if (!create)
    return nullptr;
  Monitor m;
  bool list = op == "data_listcontents" || op == "table_contents";
  m.json = Obj{{"id", id},
               {"mode", op == "table_contents" ? "table" : list ? "list" : "default"},
               {"opcode", op},
               {"params", params},
               {"spriteName", sprite.isEmpty() ? QJsonValue() : QJsonValue(sprite)},
               {"value", list ? QJsonValue(Arr{}) : QJsonValue(0)}};
  if (!list) {
    m.json["sliderMin"] = 0;
    m.json["sliderMax"] = 100;
    m.json["isDiscrete"] = true;
  }
  // Stack new monitors down the left edge, then in further columns.
  double x = 5, y = 5;
  for (bool moved = true; moved;) {
    moved = false;
    for (auto &o : monitors) {
      if (!o.visible)
        continue;
      QRectF r(o.pos, o.mode() == "list" || o.mode() == "table"
                          ? QSizeF(o.size.width() > 0 ? o.size.width() : 100,
                                   o.size.height() > 0 ? o.size.height() : 200)
                          : QSizeF(100, 21));
      if (r.adjusted(0, -4, 0, 4).intersects({x, y, 90, list ? 200. : 21.})) {
        y = r.bottom() + 5;
        moved = true;
        if (y + (list ? 200 : 21) > opt.height) {
          y = 5;
          x += 105;
          if (x > opt.width - 60)
            moved = false;
        }
      }
    }
  }
  m.pos = {x, y};
  if (op == "table_contents")
    m.size = {240, 150};
  m.visible = false;
  monitors << m;
  return &monitors.last();
}
void VM::showMonitor(const QString &id, bool on) {
  for (auto &t : order) {
    if (!t->original)
      continue;
    if (int i = int(t->sprite->varIds.indexOf(id)); i >= 0 && !id.isEmpty())
      monitor("data_variable", t.get(), Obj{{"VARIABLE", t->vars[i]->name}}, id,
              true)
          ->visible = on;
    else if (int k = int(t->sprite->listIds.indexOf(id)); k >= 0 && !id.isEmpty())
      monitor("data_listcontents", t.get(), Obj{{"LIST", t->lists[k]->name}}, id,
              true)
          ->visible = on;
    else
      for (auto &x : t->tables)
        if (x->id == id)
          monitor("table_contents", t.get(), Obj{{"TABLE", x->name}}, id, true)->visible = on;
  }
  redraw = true;
}
