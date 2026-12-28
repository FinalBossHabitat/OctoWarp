#include "blocks/workspace.h"
#include "base/addons.h"
#include <cmath>

// ---------------------------------------------------------------- palette

QVector<const Category *> Workspace::visibleCategories() const {
  QVector<const Category *> out;
  for (auto c : categories())
    if ((c->id != "list" || addonFlag("data-category-tweaks-v2", "separateListCategory")) &&
        (!c->extension || extensions.contains(c->id)) &&
        // A project with tables always has their blocks.
        (c->id != "table" || addonOn("tables") || std::any_of(data.begin(), data.end(), [](auto &d) { return d.kind == TableData; })))
      out << c;
  return out;
}
void Workspace::addBlock(const QString &op, const QString &cat, double &y,
                         Obj custom, const DataItem *item) {
  auto spec = findSpec(op);
  FlyItem f;
  f.category = cat;
  QString id = newId();
  Obj part;
  if (custom.isEmpty()) {
    if (!spec)
      return;
    auto b = instantiate(*spec, id, part);
    part[id] = b;
  } else
    part[id] = custom;
  // Fill dynamic menus with their first choice.
  for (auto it = part.begin(); it != part.end(); ++it) {
    auto b = it->toObject();
    auto bop = b["opcode"].toString();
    auto fields = b["fields"].toObject();
    bool touched = false;
    auto choose = [&](const QString &name, const QString &source) {
      auto a = fields.value(name).toArray();
      if (!a.at(0).toString().isEmpty())
        return;
      QPair<QString, QString> first;
      if (source == "$note")
        first = {"60", ""};
      else if (item && source == dataKinds[item->kind].menu)
        first = {item->name, item->id};
      else if (options) {
        auto list = options(source, b);
        if (!list.isEmpty())
          first = dataKindOf(source) >= 0 || source == "$broadcasts"
                      ? list.first()
                      : qMakePair(list.first().second, QString());
      }
      fields[name] = Arr{first.first, first.second.isEmpty()
                                          ? QJsonValue()
                                          : QJsonValue(first.second)};
      touched = true;
    };
    if (auto m = findMenu(bop)) {
      auto source = m->options.startsWith('$')
                        ? m->options
                        : QString();
      if (!source.isEmpty())
        choose(m->field, source);
      else if (fields.value(m->field).toArray().at(0).toString().isEmpty()) {
        fields[m->field] = Arr{splitOptions(m->options).value(0).second, QJsonValue()};
        touched = true;
      }
    } else if (auto s = findSpec(bop)) {
      for (auto &p : s->parts)
        if (p.kind == Part::Field && p.options.startsWith('$'))
          choose(p.name, p.options);
      auto in = b["inputs"].toObject();
      if (in.contains("BROADCAST_INPUT")) {
        auto first = broadcasts.value(0, {"message1", ""});
        in["BROADCAST_INPUT"] = Arr{1, Arr{11, first.first, first.second}};
        b["inputs"] = in;
        *it = b;
      }
    }
    if (touched) {
      b["fields"] = fields;
      *it = b;
    }
  }
  auto root = part[id].toObject();
  root["topLevel"] = true;
  root["x"] = 0;
  root["y"] = 0;
  part[id] = root;
  f.part = part;
  f.script = ScriptView::build(part, id);
  if (!f.script->head)
    return;
  auto head = f.script->head;
  double above = head->shape == Shape::Hat ? 16 : 0;
  double x = 10;
  if ((spec && spec->monitor) || item) {
    if (dataKindOf(op) >= 0 ||
        (spec && spec->monitor)) {
      f.check = true;
      f.checkOp = op;
      f.checkId = item ? item->id : QString();
      auto fields = root["fields"].toObject();
      for (auto k = fields.begin(); k != fields.end(); ++k)
        f.params[k.key()] = k->toArray().at(0);
      x = 40;
    }
  }
  f.y = y;
  f.h = head->h + above;
  f.script->pos = {x, above};
  y += f.h + (head->reporter() ? 12 : 20);
  fly.push_back(f);
}
void Workspace::refreshPalette() {
  buildPalette();
  update();
}
void Workspace::dataBlocks(int kind, double &y) {
  auto &info = dataKinds[kind];
  auto cat = findCategory(info.category);
  auto row = [&](int type, const QString &label, double h, const QString &action = {}) {
    FlyItem f;
    f.kind = decltype(f.kind)(type);
    f.text = label;
    f.category = type == FlyItem::Heading ? "note" : cat->id;
    f.action = action;
    f.y = y;
    f.h = h;
    y += h + (type == FlyItem::Heading ? 8 : 20);
    fly.push_back(f);
  };
  row(FlyItem::Button, kind == ListData ? T("Make a List") : kind == TableData ? T("Make a Table") : T("Make a Variable"), 60,
      kind == ListData ? "new-list" : kind == TableData ? "new-table" : "new-variable");
  const DataItem *first = nullptr;
  bool split = false, lists = false;
  for (auto &d : data) {
    lists |= d.kind == ListData;
    if (d.kind == kind) {
      if (!first)
        first = &d;
      split |= !d.global;
    }
  }
  split &= addonFlag("data-category-tweaks-v2", "separateLocalVariables");
  auto reporters = [&] {
    for (bool local : {true, false}) {
      if (split && std::any_of(data.begin(), data.end(), [&](auto &d) { return d.kind == kind && d.global != local; }))
        row(FlyItem::Heading, local ? T("For this sprite only") : T("For all sprites"), 28);
      for (auto &d : data)
        if (d.kind == kind && (split ? d.global != local : local))
          addBlock(info.reporter, cat->id, y, {}, &d);
    }
  };
  bool down = addonFlag("data-category-tweaks-v2", "moveReportersDown");
  if (!down)
    reporters();
  // Blocks before the first heading need something to work on.
  bool extra = false, shown = false;
  auto finish = [&] {
    if (down)
      reporters();
  };
  for (auto &op : cat->palette) {
    if (op.startsWith('#')) {
      if (!extra)
        finish();
      extra = true;
      y += 16;
      row(FlyItem::Heading, T(op.mid(1)), 32);
      shown = false;
    } else if (op == "-") {
      if (shown)
        y += 24;
      shown = false;
    } else if (extra || (first && (lists || !findSpec(op)->part("LIST") || kind == ListData))) {
      addBlock(op, cat->id, y, {}, extra ? nullptr : first);
      shown = true;
    }
  }
  if (!extra)
    finish();
}
void Workspace::buildPalette() {
  hoverFly = -1;
  pressFly = nullptr;
  if (mode == FlyPressed)
    mode = Idle;
  fly.clear();
  double y = 16;
  auto text = [&](int kind, const QString &label, const QString &cat,
                  const QString &action = {}) {
    FlyItem f;
    f.kind = decltype(f.kind)(kind);
    f.text = label;
    f.category = cat;
    f.action = action;
    f.y = y;
    f.h = kind == FlyItem::Heading ? 32 : 60;
    y += f.h + (kind == FlyItem::Heading ? 16 : 20);
    fly.push_back(f);
  };
  for (auto c : visibleCategories()) {
    text(FlyItem::Heading, T(c->name), c->id);
    if (c->id == "data") {
      dataBlocks(VariableData, y);
      if (!addonFlag("data-category-tweaks-v2", "separateListCategory")) {
        y += 12;
        dataBlocks(ListData, y);
      }
    } else if (c->id == "list") {
      dataBlocks(ListData, y);
    } else if (c->id == "table") {
      dataBlocks(TableData, y);
    } else if (c->id == "procedures") {
      text(FlyItem::Button, T("Make a Block"), c->id, "new-block");
      for (auto v : blocks) {
        auto b = v.toObject();
        if (b["opcode"] != "procedures_prototype")
          continue;
        auto info = ProcInfo::from(b["mutation"].toObject());
        Obj inputs;
        for (int i = 0; i < info.ids.size(); ++i)
          if (info.defaults.value(i) != "false")
            inputs[info.ids[i]] = Arr{1, Arr{10, ""}};
        addBlock("procedures_call", c->id, y,
                 Obj{{"opcode", "procedures_call"},
                     {"inputs", inputs},
                     {"fields", Obj{}},
                     {"shadow", false},
                     {"next", QJsonValue::Null},
                     {"parent", QJsonValue::Null},
                     {"mutation", info.mutation(false)}});
      }
      y += 12;
      addBlock("procedures_return", c->id, y);
    } else {
      bool shown = false;
      for (auto &op : c->palette) {
        if (op == "-") {
          if (shown)
            y += 24;
          shown = false;
          continue;
        }
        if (op.startsWith('#')) {
          y += 16;
          text(FlyItem::Heading, T(op.mid(1)), "note");
          shown = false;
          continue;
        }
        auto s = findSpec(op);
        if ((s->spriteOnly && stage) || (s->stageOnly && !stage))
          continue;
        addBlock(op, c->id, y);
        shown = true;
      }
      if (stage && c->id == "motion") {
        FlyItem f;
        f.kind = FlyItem::Heading;
        f.text = T("Stage selected: no motion blocks");
        f.category = "note";
        f.y = y;
        f.h = 32;
        y += 48;
        fly.push_back(f);
      }
    }
    y += 20;
  }
  flyHeight = y * flyZoom;
  flyScroll = qBound(0., flyScroll, qMax(0., flyHeight - height() + 40));
}
void Workspace::scrollToCategory(const QString &id) {
  for (auto &f : fly)
    if (f.kind == FlyItem::Heading && f.category == id) {
      category = id;
      flyScroll = qBound(0., f.y * flyZoom - 8, qMax(0., flyHeight - height() + 40));
      update();
      return;
    }
}
double Workspace::categoryStep(qsizetype count) const {
  return qBound(38., double(height() - 54) / double(qMax<qsizetype>(1, count)), 48.);
}
const Category *Workspace::categoryAt(QPointF pos) const {
  if (pos.x() >= columnW || pos.y() >= height() - 54)
    return nullptr;
  auto list = visibleCategories();
  return list.value(int((pos.y() + columnScroll) / categoryStep(list.size())));
}
Workspace::FlyItem *Workspace::flyAt(QPointF pos) {
  if (pos.x() < columnW || pos.x() >= paletteWidth())
    return nullptr;
  double x = (pos.x() - columnW) / flyZoom, y = (pos.y() + flyScroll) / flyZoom;
  for (auto &f : fly) {
    if (y < f.y - 4 || y > f.y + f.h + 10)
      continue;
    if (f.kind == FlyItem::Button)
      return x > 10 && x < flyW / flyZoom - 24 ? &f : nullptr;
    if (f.kind == FlyItem::Block) {
      if (f.check && x < 36)
        return &f;
      if (f.script->hit(QPointF(x, y - f.y) - f.script->pos))
        return &f;
    }
  }
  return nullptr;
}
