#include "runtime/vm.h"
#include "blocks/specs.h"
#include <cmath>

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
