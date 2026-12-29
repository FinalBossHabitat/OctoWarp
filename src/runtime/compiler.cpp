#include "runtime/vm.h"
#include "blocks/specs.h"
#include <cmath>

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
  void mark(const QString &id) { s.marks.push_back({here(), id}); }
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
      mark(id);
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
      mark(id); // the loop again, not the last block in it
      put(Op::Yield);
      put(Op::Jump, top);
      patch(test);
    } else if (op == "control_forever") {
      int top = here();
      body(b, "SUBSTACK");
      mark(id); // the loop again, not the last block in it
      put(Op::Yield);
      put(Op::Jump, top);
    } else if (op == "control_while" || op == "control_repeat_until") {
      int top = here();
      input(b, "CONDITION", true);
      int test = put(op == "control_while" ? Op::JumpFalse : Op::JumpTrue);
      body(b, "SUBSTACK");
      mark(id); // the loop again, not the last block in it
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
      mark(id); // the loop again, not the last block in it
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
      mark(id); // the loop again, not the last block in it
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
    c.mark(block);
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

// The body of a custom block, compiled when it is first called.
void VM::compileProc(Unit &unit, Target &t, Proc &p) {
  auto s = std::make_shared<Script>();
  unit.scripts["#proc\n" + p.info->code] = s;
  p.script = s.get();
  Compiler c{*this, unit, t, *s, p.info};
  c.stack(p.root);
  c.push(QString());
  c.put(Op::Return);
}
