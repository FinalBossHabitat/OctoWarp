#include "blocks/workspace.h"
#include "base/addons.h"
#include <QCollator>

// ---------------------------------------------------------------- list, areas and folding of scripts

static const Korean texts{
    {"Start", "시작할 때"},
    {"Messages", "메시지를 받았을 때"},
    {"Clones", "복제되었을 때"},
    {"Other events", "그 밖의 이벤트"},
    {"Custom blocks", "나만의 블록"},
    {"Not connected", "연결 안 된 블록"},
    {"Fold", "접기"},
    {"Unfold", "펼치기"},
    {"Fold all scripts", "스크립트 모두 접기"},
    {"Unfold all", "모두 펼치기"},
    {"%1 blocks folded", "블록 %1개 접힘"},
    {"green flag", "초록 깃발을"},
};

const char *scriptGroup(int group) {
  static const char *names[] = {"Start", "Messages", "Clones", "Other events", "Custom blocks", "Not connected"};
  return names[group];
}
QString blockText(const Obj &all, const Obj &b, int depth) {
  auto op = b["opcode"].toString();
  auto fields = b["fields"].toObject(), inputs = b["inputs"].toObject();
  QStringList words;
  if (op == "procedures_definition") {
    auto p = all[inputs["custom_block"].toArray().at(1).toString()].toObject();
    words << T("define") << p["mutation"].toObject()["proccode"].toString();
  } else if (op == "procedures_call")
    words << b["mutation"].toObject()["proccode"].toString();
  else if (auto s = findSpec(op))
    for (auto &p : s->parts) {
      if (p.kind == Part::Label)
        words << p.text;
      else if (p.kind == Part::Icon && p.text == "flag")
        words << T("green flag");
      else if (p.kind == Part::Field)
        words << menuLabel(p.options, fields[p.name].toArray().at(0).toString());
      else if (p.kind == Part::Input || p.kind == Part::Bool) {
        auto a = inputs[p.name].toArray();
        if (a.at(1).isArray())
          words << a.at(1).toArray().at(1).toVariant().toString();
        else if (auto k = all[a.at(1).toString()].toObject(); k["shadow"].toBool()) {
          if (auto f = k["fields"].toObject(); !f.isEmpty())
            words << f.begin()->toArray().at(0).toString();
        } else if (depth && !k.isEmpty())
          words << "(" + blockText(all, k, depth - 1) + ")";
      }
    }
  return words.join(' ').simplified();
}
QVector<Workspace::Script> Workspace::outline() const {
  QVector<Script> out;
  QHash<QString, int> seen;
  for (auto &s : scripts) {
    auto b = blocks[s->root].toObject();
    auto op = b["opcode"].toString();
    Script x{s->root, {}, op, Loose};
    if (op == "procedures_definition") {
      x.group = Custom;
      x.name = blocks[b["inputs"].toObject()["custom_block"].toArray().at(1).toString()].toObject()["mutation"].toObject()["proccode"].toString();
      x.name = x.name.replace("%s", "( )").replace("%n", "( )").replace("%b", "< >").simplified();
    } else if (op == "event_whenbroadcastreceived") {
      x.group = Messages;
      x.name = b["fields"].toObject()["BROADCAST_OPTION"].toArray().at(0).toString();
    } else {
      if (op == "event_whenflagclicked")
        x.group = Start;
      else if (op == "control_start_as_clone" || op == "lmsclonesplus_whenCloneStartsWithVar")
        x.group = Clones;
      else if (s->head->shape == Shape::Hat)
        x.group = Events;
      x.name = blockText(blocks, b, 2);
    }
    if (x.name.isEmpty())
      x.name = op;
    ++seen[QString::number(x.group) + x.name];
    out << x;
  }
  // Scripts that start alike are told apart by their comment or their next block.
  for (auto &x : out) {
    if (seen[QString::number(x.group) + x.name] < 2)
      continue;
    auto b = blocks[x.root].toObject();
    auto more = comments[b["comment"].toString()].toObject()["text"].toString().trimmed().section('\n', 0, 0);
    if (auto next = b["next"].toString(); more.isEmpty() && !next.isEmpty())
      more = blockText(blocks, blocks[next].toObject(), 2);
    if (!more.isEmpty())
      x.name += " → " + more.left(120);
  }
  QCollator order;
  order.setNumericMode(true);
  order.setCaseSensitivity(Qt::CaseInsensitive);
  std::stable_sort(out.begin(), out.end(), [&](auto &a, auto &b) {
    return a.group != b.group ? a.group < b.group : order.compare(a.name, b.name) < 0;
  });
  return out;
}
// Comments of the first block stand above their script, inside its area.
void Workspace::placeNotes() {
  areas.clear();
  if (!showAreas || !addonValue("script-areas", "notes").toBool())
    return;
  static const QFontMetricsF metrics(blockFont(14, 400));
  for (auto &n : notes) {
    auto s = n.block.isEmpty() ? nullptr : scriptOf(n.block);
    if (!s)
      continue;
    auto v = s->find(n.block);
    if (v != s->head && !(v->prototype && v->parent == s->head))
      continue;
    auto body = s->bounds.translated(s->pos);
    auto &area = areas[s->root];
    if (area.isNull())
      area = body;
    double w = qBound(240., body.width(), 480.), h = 32;
    if (!n.minimized)
      h = qMax(80., metrics.boundingRect(QRectF(0, 0, w - 28, 100000), Qt::TextWordWrap, n.text).height() + 56);
    n.above = true;
    n.rect = {body.left(), area.top() - h - 8, w, h};
    area |= n.rect;
  }
}
QRectF Workspace::areaOf(const ScriptView &s) const {
  auto r = s.bounds.translated(s.pos);
  if (auto it = areas.find(s.root); it != areas.end())
    r |= *it;
  else if (!s.head->next && s.head->shape != Shape::Hat && !s.head->hasStmt())
    return {}; // a block on its own
  return r.adjusted(s.head->shape == Shape::Hat ? -34 : -14, -14, 14, 10);
}
void Workspace::setAreas(bool on) {
  showAreas = on;
  rebuild();
  update();
}

static bool unfold(Obj &blocks, const QString &id) {
  auto b = blocks.value(id).toObject();
  if (!b.contains("folded"))
    return false;
  b.remove("folded");
  blocks[id] = b;
  return true;
}
void Workspace::toggleFold(const QString &id) {
  closeEditor();
  auto s = scriptOf(id);
  auto v = s ? s->find(id) : nullptr;
  if (!v || !(v->folded || v->foldable()))
    return;
  bool open = v->folded;
  if (open)
    unfold(blocks, id);
  else {
    auto b = blocks[id].toObject();
    b["folded"] = true;
    blocks[id] = b;
  }
  selected = id;
  commit(open ? T("Unfold") : T("Fold"));
}
void Workspace::foldAll(bool fold) {
  closeEditor();
  const auto before = blocks;
  if (fold) {
    for (auto &s : scripts)
      if (s->head->shape == Shape::Hat && s->head->foldable()) {
        auto b = blocks[s->root].toObject();
        b["folded"] = true;
        blocks[s->root] = b;
      }
  } else
    for (auto &id : before.keys())
      unfold(blocks, id);
  if (blocks == before)
    return;
  selected.clear();
  commit(fold ? T("Fold all scripts") : T("Unfold all"));
}
QString Workspace::foldAt(QPointF world) const {
  for (auto it = scripts.rbegin(); it != scripts.rend(); ++it) {
    auto &s = **it;
    auto at = world - s.pos;
    if (!s.bounds.adjusted(-34, 0, 0, 0).contains(at))
      continue;
    for (auto &b : s.all)
      if (b->foldRect().contains(at))
        return b->id;
    if (s.hit(at))
      break;
  }
  return {};
}
