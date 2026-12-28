#include "base/addons.h"
#include "blocks/workspace.h"
#include <cmath>

// Similar blocks one can be turned into. Inputs that differ in name are listed
// as "opcode:FROM>TO".
static const char *families[] = {
    "motion_turnright motion_turnleft",
    "motion_changexby:DX>X motion_setx:X>DX motion_changeyby:DY>Y motion_sety:Y>DY",
    "motion_goto motion_glideto",
    "motion_gotoxy motion_glidesecstoxy",
    "motion_xposition motion_yposition motion_direction looks_size",
    "looks_say looks_think looks_sayforsecs looks_thinkforsecs",
    "looks_seteffectto looks_changeeffectby",
    "looks_changesizeby looks_setsizeto",
    "looks_show looks_hide",
    "looks_costumenumbername looks_backdropnumbername",
    "looks_nextcostume looks_nextbackdrop",
    "looks_switchbackdropto looks_switchbackdroptoandwait",
    "motion_ifonedgebounce motion_setrotationstyle",
    "sound_play sound_playuntildone",
    "sound_changeeffectby sound_seteffectto",
    "sound_changevolumeby sound_setvolumeto",
    "event_broadcast event_broadcastandwait",
    "control_if control_if_else",
    "control_repeat_until control_while control_wait_until",
    "control_repeat control_forever control_for_each",
    "sensing_mousex sensing_mousey",
    "operator_add operator_subtract operator_multiply operator_divide operator_mod",
    "operator_gt operator_equals operator_lt operator_contains",
    "operator_join operator_letter_of operator_length",
    "sensing_touchingobject sensing_touchingcolor sensing_coloristouchingcolor",
    "sensing_mousedown sensing_keypressed",
    "sensing_timer sensing_dayssince2000 sensing_current",
    "data_lengthoflist data_itemnumoflist data_itemoflist",
    "operator_and operator_or",
    "data_setvariableto data_changevariableby",
    "data_showvariable data_hidevariable",
    "data_addtolist data_insertatlist data_replaceitemoflist",
    "data_deleteoflist data_deletealloflist",
    "data_showlist data_hidelist",
    "pen_penDown pen_penUp",
    "pen_setPenColorParamTo pen_changePenColorParamBy",
    "pen_setPenSizeTo pen_changePenSizeBy",
};
// Inputs that keep their value although the other block calls them differently.
static QString sameInput(const QString &name, const BlockSpec &to) {
  if (to.part(name))
    return name;
  static const QVector<QStringList> groups = {{"DX", "X", "DY", "Y"}, {"CHANGE", "VALUE", "SIZE"}, {"VOLUME", "VALUE"}};
  for (auto &g : groups)
    if (g.contains(name))
      for (auto &other : g)
        if (to.part(other))
          return other;
  return {};
}
static QString describe(const BlockSpec &s) {
  QStringList words;
  for (auto &p : s.parts)
    if (p.kind == Part::Label)
      words << p.text;
    else if (p.kind == Part::Icon)
      words << (p.text == "cw" ? "↻" : p.text == "ccw" ? "↺" : "");
    else if (p.kind == Part::Input)
      words << "○";
    else if (p.kind == Part::Bool)
      words << "◇";
    else if (p.kind == Part::Field)
      words << "▾";
  return words.join(' ').simplified();
}
void Workspace::switchMenu(QMenu &menu, const QString &id) {
  auto b = blocks.value(id).toObject();
  auto op = b["opcode"].toString();
  auto from = findSpec(op);
  if (!from || !addonOn("block-switching"))
    return;
  static const QHash<QString, const char *> names = {{"motion", "motion"}, {"looks", "looks"}, {"sound", "sound"}, {"event", "event"},
                                                     {"control", "control"}, {"operator", "operator"}, {"sensing", "sensing"},
                                                     {"data", "data"}, {"list", "data"}, {"table", "data"}};
  if (!addonFlag("block-switching", names.value(from->category, "extension")))
    return;
  QStringList found;
  for (auto f : families) {
    QStringList ops;
    for (auto &o : QString(f).split(' '))
      ops << o.section(':', 0, 0);
    if (ops.contains(op))
      for (auto &o : ops)
        if (!found.contains(o))
          found << o;
  }
  // Then every block of the category that fits in the same place and takes the
  // same inputs.
  auto sign = [](const BlockSpec &s) {
    QStringList names;
    for (auto &p : s.parts)
      if (p.kind == Part::Input || p.kind == Part::Bool || p.kind == Part::Stmt)
        names << QString::number(int(p.kind)) + p.name;
    names.sort();
    return names.join(',');
  };
  if (from->shape != Shape::Hat) {
    auto mine = sign(*from);
    int most = int(found.size()) + 24;
    if (auto c = findCategory(from->category))
      for (auto &o : c->palette)
        if (auto to = findSpec(o); to && found.size() < most && !found.contains(o) && to->shape == from->shape && !to->hidden && sign(*to) == mine)
          found << o;
  }
  if (!found.contains(op))
    found.prepend(op);
  if (found.size() < 2)
    return;
  auto sub = menu.addMenu(icon("switch", Qt::white, 18), T("Switch to"));
  for (auto &o : found) {
    auto to = findSpec(o);
    if (!to || (o == op && !addonFlag("block-switching", "noop")) || (stage && to->spriteOnly))
      continue;
    auto a = sub->addAction(describe(*to), this, [this, id, to] {
      auto b = blocks.value(id).toObject();
      auto old = b["inputs"].toObject(), fields = b["fields"].toObject();
      Obj extra, inputs, kept;
      auto fresh = instantiate(*to, id, extra);
      auto next = fresh["inputs"].toObject();
      QStringList used;
      for (auto it = old.begin(); it != old.end(); ++it)
        if (auto name = sameInput(it.key(), *to); !name.isEmpty() && !kept.contains(name)) {
          kept[name] = *it;
          used << it.key();
        }
      for (auto it = next.begin(); it != next.end(); ++it) {
        if (kept.contains(it.key()))
          continue;
        inputs[it.key()] = *it;
        if (auto shadow = it->toArray().at(1).toString(); extra.contains(shadow))
          blocks[shadow] = extra[shadow];
      }
      for (auto it = kept.begin(); it != kept.end(); ++it)
        inputs[it.key()] = *it;
      // Whatever no longer fits is put next to the script.
      auto s = scriptOf(id);
      auto at = s ? s->pos + QPointF(s->bounds.right() + 40, s->find(id)->pos.y()) : QPointF();
      for (auto it = old.begin(); it != old.end(); ++it)
        if (!used.contains(it.key()))
          for (auto v : it->toArray())
            if (auto child = v.toString(); blocks.contains(child)) {
              if (blocks[child].toObject()["shadow"].toBool())
                blocks.remove(child);
              else {
                auto c = blocks[child].toObject();
                c["parent"] = QJsonValue::Null;
                blocks[child] = c;
                blocks::placeTop(blocks, child, at);
                at.ry() += 60;
              }
            }
      auto made = fresh["fields"].toObject();
      for (auto it = made.begin(); it != made.end(); ++it)
        if (fields.contains(it.key()))
          *it = fields[it.key()];
      b["opcode"] = to->op;
      b["inputs"] = inputs;
      b["fields"] = made;
      blocks[id] = b;
      commit(T("Switch block"));
    });
    a->setEnabled(o != op);
  }
  if (sub->isEmpty())
    menu.removeAction(sub->menuAction());
}

// ---------------------------------------------------------------- block search

namespace {
struct Entry {
  Obj part;
  QString root, text;
  int inputs = 0;
};
class Results : public QWidget {
public:
  std::vector<std::pair<Entry, ScriptP>> rows;
  int at = 0;
  double zoom = .5;
  std::function<void(int)> chosen;
  Results() { setMouseTracking(true); }
  double heightOf(int i) const { return (rows[size_t(i)].second->bounds.height() + 14) * zoom; }
  int rowAt(double y) const {
    for (int i = 0; i < int(rows.size()); ++i)
      if ((y -= heightOf(i)) < 0)
        return i;
    return -1;
  }
  void refit() {
    double h = 0;
    for (int i = 0; i < int(rows.size()); ++i)
      h += heightOf(i);
    setMinimumHeight(int(h) + 2);
    update();
  }
  double topOf(int i) const {
    double y = 0;
    for (int k = 0; k < i; ++k)
      y += heightOf(k);
    return y;
  }
  void paintEvent(QPaintEvent *) override {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    double y = 0;
    for (int i = 0; i < int(rows.size()); ++i) {
      double h = heightOf(i);
      if (i == at)
        p.fillRect(QRectF(0, y, width(), h), theme().accent);
      auto &s = *rows[size_t(i)].second;
      p.save();
      p.translate(8, y + 7 * zoom);
      p.scale(zoom, zoom);
      p.translate(-s.pos - s.bounds.topLeft());
      s.paint(p);
      p.restore();
      y += h;
    }
  }
  void mouseMoveEvent(QMouseEvent *e) override {
    if (int i = rowAt(e->position().y()); i >= 0 && i != at) {
      at = i;
      update();
    }
  }
  void mouseReleaseEvent(QMouseEvent *e) override {
    if (int i = rowAt(e->position().y()); i >= 0)
      chosen(i);
  }
};
} // namespace
QVector<Obj> Workspace::insertable() const {
  QVector<Obj> out;
  for (auto &f : fly) {
    if (f.kind != FlyItem::Block)
      continue;
    auto b = f.part[f.script->root].toObject();
    auto fields = b["fields"].toObject();
    auto spec = findSpec(b["opcode"].toString());
    const Part *slot = nullptr;
    if (spec && dataKindOf(b["opcode"].toString()) < 0)
      for (auto &p : spec->parts)
        if (p.kind == Part::Field && dataKindOf(p.options) >= 0 && !slot)
          slot = &p;
    if (!slot) {
      out << f.part;
      continue;
    }
    for (auto &d : data)
      if (d.kind == dataKindOf(slot->options)) {
        fields[slot->name] = Arr{d.name, d.id};
        b["fields"] = fields;
        auto part = f.part;
        part[f.script->root] = b;
        out << part;
      }
  }
  return out;
}
void Workspace::insertPopup(QPoint global) {
  closeEditor();
  std::vector<Entry> all;
  for (auto &part : insertable()) {
    Entry e{part, blocks::rootOf(part), {}, 0};
    auto view = ScriptView::build(part, e.root);
    if (!view->head)
      continue;
    QStringList words;
    for (auto &i : view->head->items) {
      if (i.kind == ViewItem::Literal)
        ++e.inputs;
      else if (!i.text.isEmpty())
        words << i.text;
    }
    e.text = words.join(' ').toLower();
    all.push_back(e);
  }
  QDialog d(this, Qt::Popup);
  auto l = new QVBoxLayout(&d);
  l->setContentsMargins(6, 6, 6, 6);
  auto field = new QLineEdit;
  field->setPlaceholderText(T("Type part of a block"));
  field->setAccessibleName(T("Type part of a block"));
  l->addWidget(field);
  auto area = new QScrollArea;
  auto list = new Results;
  list->zoom = qBound(20, addonValue("middle-click-popup", "popup_scale").toInt(48), 100) / 80.;
  area->setWidgetResizable(true);
  area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  area->setWidget(list);
  area->setFrameShape(QFrame::NoFrame);
  l->addWidget(area, 1);
  auto search = [&](const QString &query) {
    // Words that are not part of a block's text fill its inputs in order.
    auto words = query.toLower().split(' ', Qt::SkipEmptyParts);
    std::vector<std::pair<int, Entry>> hits;
    for (auto &e : all) {
      QStringList values;
      int score = 0;
      for (auto &q : words) {
        auto i = e.text.indexOf(q);
        if (i < 0)
          values << q;
        else
          score += i ? (e.text[i - 1] == ' ' ? 2 : 5) : 0;
      }
      if (values.size() == words.size() ? !words.isEmpty() : values.size() > e.inputs)
        continue;
      auto hit = e;
      if (!values.isEmpty()) {
        auto b = hit.part[hit.root].toObject();
        auto in = b["inputs"].toObject();
        for (auto &i : ScriptView::build(hit.part, hit.root)->head->items)
          if (i.kind == ViewItem::Literal && !values.isEmpty()) {
            auto a = in[i.name].toArray();
            auto lit = a.at(1).toArray();
            lit[1] = values.takeFirst();
            a[1] = lit;
            in[i.name] = a;
          }
        b["inputs"] = in;
        hit.part[hit.root] = b;
        score += 20;
      }
      hits.push_back({score * 100 + int(e.text.size()), hit});
    }
    if (!words.isEmpty())
      std::stable_sort(hits.begin(), hits.end(), [](auto &a, auto &b) { return a.first < b.first; });
    list->rows.clear();
    for (size_t i = 0; i < hits.size() && i < 60; ++i)
      list->rows.push_back({hits[i].second, ScriptView::build(hits[i].second.part, hits[i].second.root)});
    list->at = 0;
    list->refit();
  };
  Obj picked;
  list->chosen = [&](int i) {
    picked = list->rows[size_t(i)].first.part;
    d.accept();
  };
  connect(field, &QLineEdit::textChanged, &d, search);
  connect(field, &QLineEdit::returnPressed, &d, [&] {
    if (!list->rows.empty())
      list->chosen(list->at);
  });
  for (int step : {1, -1})
    connect(new QShortcut(step > 0 ? Qt::Key_Down : Qt::Key_Up, &d), &QShortcut::activated, &d, [&, step] {
      if (list->rows.empty())
        return;
      list->at = qBound(0, list->at + step, int(list->rows.size()) - 1);
      area->ensureVisible(0, int(list->topOf(list->at) + list->heightOf(list->at) / 2), 0, 40);
      list->update();
    });
  search({});
  d.resize(300, 340);
  auto room = screen()->availableGeometry();
  d.move(qBound(room.left(), global.x(), room.right() - d.width()), qBound(room.top(), global.y(), room.bottom() - d.height()));
  field->setFocus();
  if (d.exec() == QDialog::Accepted && !picked.isEmpty())
    insert(picked, global);
}
