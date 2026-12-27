#include "blockview.h"
#include <cmath>

namespace {
constexpr double corner = 4, fieldH = 32, gap = 8, slotW = 48;

const QFont &labelFont() {
  static const QFont f = blockFont(16, 500);
  return f;
}
void notchRight(QPainterPath &p) { // left to right
  auto o = p.currentPosition();
  auto c = [&](double ax, double ay, double bx, double by, double x, double y) {
    auto q = p.currentPosition();
    p.cubicTo(q + QPointF(ax, ay), q + QPointF(bx, by), q + QPointF(x, y));
  };
  Q_UNUSED(o);
  c(2, 0, 3, 1, 4, 2);
  p.lineTo(p.currentPosition() + QPointF(4, 4));
  c(1, 1, 2, 2, 4, 2);
  p.lineTo(p.currentPosition() + QPointF(12, 0));
  c(2, 0, 3, -1, 4, -2);
  p.lineTo(p.currentPosition() + QPointF(4, -4));
  c(1, -1, 2, -2, 4, -2);
}
void notchLeft(QPainterPath &p) {
  auto c = [&](double ax, double ay, double bx, double by, double x, double y) {
    auto q = p.currentPosition();
    p.cubicTo(q + QPointF(ax, ay), q + QPointF(bx, by), q + QPointF(x, y));
  };
  c(-2, 0, -3, 1, -4, 2);
  p.lineTo(p.currentPosition() + QPointF(-4, 4));
  c(-1, 1, -2, 2, -4, 2);
  p.lineTo(p.currentPosition() + QPointF(-12, 0));
  c(-2, 0, -3, -1, -4, -2);
  p.lineTo(p.currentPosition() + QPointF(-4, -4));
  c(-1, -1, -2, -2, -4, -2);
}
void quarter(QPainterPath &p, double dx, double dy, bool horizontalFirst) {
  auto q = p.currentPosition();
  QPointF control = horizontalFirst ? q + QPointF(dx, 0) : q + QPointF(0, dy);
  auto end = q + QPointF(dx, dy);
  constexpr double k = .5523;
  p.cubicTo(q + (control - q) * k, end + (control - end) * k, end);
}
QPainterPath commandPath(const BlockView &b) {
  QPainterPath p;
  if (b.definition) {
    p.moveTo(0, 0);
    p.cubicTo(0, -11, 9, -20, 20, -20);
    p.lineTo(b.w - 20, -20);
    p.cubicTo(b.w - 9, -20, b.w, -11, b.w, 0);
  } else if (b.shape == Shape::Hat) {
    p.moveTo(0, 0);
    p.cubicTo(25, -22, 71, -22, 96, 0);
    p.lineTo(b.w - corner, 0);
    quarter(p, corner, corner, true);
  } else {
    p.moveTo(0, corner);
    quarter(p, corner, -corner, false);
    p.lineTo(12, 0);
    notchRight(p);
    p.lineTo(b.w - corner, 0);
    quarter(p, corner, corner, true);
  }
  for (auto &i : b.items) {
    if (i.kind != ViewItem::Stmt)
      continue;
    double y0 = i.rect.top(), y1 = i.rect.bottom();
    p.lineTo(b.w, y0 - corner);
    quarter(p, -corner, corner, false);
    p.lineTo(16 + 12 + 36, y0);
    notchLeft(p);
    p.lineTo(16 + corner, y0);
    quarter(p, -corner, corner, true);
    p.lineTo(16, y1 - corner);
    quarter(p, corner, corner, false);
    p.lineTo(b.w - corner, y1);
    quarter(p, corner, corner, true);
  }
  p.lineTo(b.w, b.h - corner);
  quarter(p, -corner, corner, false);
  if (b.shape != Shape::Cap) {
    p.lineTo(48, b.h);
    notchLeft(p);
  }
  p.lineTo(corner, b.h);
  quarter(p, -corner, -corner, true);
  p.closeSubpath();
  return p;
}
double edgePad(Shape outer, const ViewItem &i) {
  Shape inner = Shape::Command; // plain text or a square field
  if (i.kind == ViewItem::BoolSlot ||
      (i.child && i.child->shape == Shape::Boolean))
    inner = Shape::Boolean;
  else if (i.kind == ViewItem::Literal || i.kind == ViewItem::Menu || i.child)
    inner = Shape::Reporter;
  if (outer == Shape::Boolean)
    return inner == Shape::Boolean ? 8 : 20;
  if (outer == Shape::Reporter)
    return inner == Shape::Reporter ? 4 : i.kind == ViewItem::FieldMenu ? 8 : 12;
  return 8;
}

struct Builder {
  const Obj &blocks;
  const QSet<QString> &markers;
  ScriptView &script;
  QSet<QString> seen;

  BlockView *make(const QString &id) {
    if (id.isEmpty() || seen.contains(id))
      return nullptr;
    const auto b = blocks.value(id).toObject();
    if (b.isEmpty())
      return nullptr;
    seen.insert(id);
    script.all.push_back(std::make_unique<BlockView>());
    auto v = script.all.back().get();
    v->id = id;
    v->op = b["opcode"].toString();
    v->marker = markers.contains(id);
    v->spec = findSpec(v->op);
    v->cat = &categoryOf(v->op);
    const auto inputs = b["inputs"].toObject(), fields = b["fields"].toObject();
    const auto mutation = b["mutation"].toObject();
    int row = 0;
    if (v->cat->extension && v->spec) {
      static const QHash<QString, QString> icons = {
          {"pen", "pen"}, {"music", "music"}, {"text2speech", "speech"},
          {"makeymakey", "key"}, {"tw", "turbo"}};
      if (auto name = icons.value(v->cat->id); !name.isEmpty()) {
        ViewItem i;
        i.kind = ViewItem::Icon;
        i.text = name;
        v->items << i;
      }
    }
    if (v->op == "procedures_definition") {
      v->shape = Shape::Hat;
      v->definition = true;
      label(*v, T("define"), row);
      ViewItem i;
      i.kind = ViewItem::Child;
      i.name = "custom_block";
      i.child = make(inputs.value("custom_block").toArray().at(1).toString());
      if (i.child) {
        i.child->parent = v;
        i.child->parentInput = i.name;
        v->items << i;
      }
    } else if (v->op == "procedures_prototype" || v->op == "procedures_call") {
      v->prototype = v->op == "procedures_prototype";
      auto info = ProcInfo::from(mutation);
      int returns = mutation.value("return").toVariant().toInt();
      if (returns)
        v->shape = returns == 2 ? Shape::Boolean : Shape::Reporter;
      int arg = 0;
      QString text;
      for (auto &word : info.code.split(' ')) {
        if (word == "%s" || word == "%b" || word == "%n") {
          label(*v, text, row);
          text.clear();
          auto key = info.ids.value(arg);
          Part part;
          part.name = key;
          part.kind = word == "%b" ? Part::Bool : Part::Input;
          part.literal = 10;
          input(*v, part, inputs, row);
          if (v->prototype && !v->items.isEmpty() && !v->items.last().child) {
            auto &i = v->items.last();
            i.kind = ViewItem::Arg;
            i.text = info.names.value(arg);
          }
          ++arg;
        } else
          text += (text.isEmpty() ? "" : " ") + word;
      }
      label(*v, text.replace("\\%", "%"), row);
      if (v->items.isEmpty())
        label(*v, " ", row);
    } else if (v->op.startsWith("argument_reporter")) {
      v->shape = v->op.endsWith("boolean") ? Shape::Boolean : Shape::Reporter;
      label(*v, field(fields, "VALUE"), row);
    } else if (int kind = dataKindOf(v->op); kind >= 0) {
      v->shape = Shape::Reporter;
      label(*v, field(fields, dataKinds[kind].field),
            row);
    } else if (v->spec) {
      v->shape = v->spec->shape;
      v->loop = v->spec->loop;
      if (v->op == "control_stop" &&
          field(fields, "STOP_OPTION") == "other scripts in sprite")
        v->shape = Shape::Command;
      for (auto &p : v->spec->parts) {
        if (p.kind == Part::Label)
          label(*v, p.text, row);
        else if (p.kind == Part::Icon) {
          ViewItem i;
          i.kind = ViewItem::Icon;
          i.text = p.text;
          i.row = row;
          v->items << i;
        } else if (p.kind == Part::Field) {
          ViewItem i;
          i.kind = ViewItem::FieldMenu;
          i.name = p.name;
          i.source = p.options;
          i.text = menuLabel(p.options, field(fields, p.name));
          i.row = row;
          v->items << i;
        } else if (p.kind == Part::Stmt) {
          ViewItem i;
          i.kind = ViewItem::Stmt;
          i.name = p.name;
          i.row = ++row;
          i.child = chain(inputs.value(p.name).toArray().at(1).toString());
          if (i.child) {
            i.child->parent = v;
            i.child->parentInput = p.name;
          }
          v->items << i;
          ++row;
        } else
          input(*v, p, inputs, row);
      }
    } else {
      unknown(*v, b, row);
    }
    layout(*v);
    return v;
  }
  void unknown(BlockView &v, const Obj &b, int &row) {
    // Blocks from extensions that are not loaded still show their contents.
    auto name = v.op;
    label(v, name.replace('_', ' '), row);
    for (auto f : b["fields"].toObject())
      label(v, f.toArray().at(0).toVariant().toString(), row);
    auto in = b["inputs"].toObject();
    QStringList stmts;
    for (auto &k : in.keys()) {
      if (k.startsWith("SUBSTACK")) {
        stmts << k;
        continue;
      }
      Part p;
      p.name = k;
      p.kind = Part::Input;
      p.literal = 10;
      input(v, p, in, row);
    }
    for (auto &k : stmts) {
      ViewItem i;
      i.kind = ViewItem::Stmt;
      i.name = k;
      i.row = ++row;
      i.child = chain(in[k].toArray().at(1).toString());
      if (i.child) {
        i.child->parent = &v;
        i.child->parentInput = k;
      }
      v.items << i;
      ++row;
    }
    auto parent = blocks.value(b["parent"].toString()).toObject();
    if (!b["topLevel"].toBool() && !parent.isEmpty() &&
        parent["next"].toString() != v.id) {
      bool stmt = false;
      auto pin = parent["inputs"].toObject();
      for (auto &k : pin.keys())
        stmt |= k.startsWith("SUBSTACK") &&
                pin[k].toArray().at(1).toString() == v.id;
      if (!stmt)
        v.shape = Shape::Reporter;
    }
  }
  static QString field(const Obj &fields, const QString &name) {
    return fields.value(name).toArray().at(0).toVariant().toString();
  }
  void label(BlockView &v, const QString &text, int row) {
    if (text.isEmpty())
      return;
    ViewItem i;
    i.text = text;
    i.row = row;
    v.items << i;
  }
  void input(BlockView &v, const Part &p, const Obj &inputs, int row) {
    ViewItem i;
    i.name = p.name;
    i.row = row;
    i.literal = p.literal;
    auto a = inputs.value(p.name).toArray();
    auto value = a.at(1);
    if (value.isArray()) {
      auto lit = value.toArray();
      i.literal = lit.at(0).toInt();
      i.text = lit.at(1).toVariant().toString();
      i.kind = i.literal == 11 ? ViewItem::Menu : ViewItem::Literal;
      if (i.literal == 11)
        i.source = "$broadcasts";
      if (i.literal == 9)
        i.swatch = QColor(i.text);
    } else {
      auto id = value.toString();
      const auto child = blocks.value(id).toObject(); // const: [] would add the key
      auto menu = child["shadow"].toBool() ? findMenu(child["opcode"].toString())
                                           : nullptr;
      if (menu) {
        i.kind = ViewItem::Menu;
        i.shadow = id;
        i.source = menu->options;
        i.text = menuLabel(menu->options, field(child["fields"].toObject(), menu->field));
        seen.insert(id);
      } else if (!child.isEmpty()) {
        i.kind = ViewItem::Child;
        i.child = make(id);
        if (!i.child)
          return;
        i.child->parent = &v;
        i.child->parentInput = p.name;
      } else if (p.kind == Part::Bool)
        i.kind = ViewItem::BoolSlot;
      else
        i.kind = p.menu.isEmpty() ? ViewItem::Literal : ViewItem::Menu;
    }
    v.items << i;
  }
  BlockView *chain(const QString &first) {
    BlockView *head = nullptr, *prev = nullptr;
    for (auto id = first; !id.isEmpty();) {
      auto v = make(id);
      if (!v)
        break;
      if (prev) {
        prev->next = v;
        v->parent = prev;
      } else
        head = v;
      prev = v;
      id = blocks.value(id).toObject()["next"].toString();
    }
    return head;
  }
  static double stackHeight(const BlockView *b) {
    double h = 0;
    for (; b; b = b->next)
      h += b->h;
    return h;
  }
  void layout(BlockView &v) {
    int rows = 0;
    for (auto &i : v.items)
      rows = qMax(rows, i.row + 1);
    bool c = v.hasStmt();
    if (c && v.items.last().kind == ViewItem::Stmt)
      rows = qMax(rows, v.items.last().row + 2);
    rows = qMax(rows, 1);
    QVector<double> width(rows, 0), height(rows, 0);
    bool first = true;
    for (int r = 0; r < rows; ++r) {
      double x = -1, tallest = 0;
      const ViewItem *last = nullptr;
      for (auto &i : v.items) {
        if (i.row != r)
          continue;
        if (i.kind == ViewItem::Stmt) {
          height[r] = qMax(24., stackHeight(i.child));
          i.rect = {16, 0, 0, height[r]};
          tallest = -1;
          break;
        }
        QSizeF s = measure(i);
        if (x < 0)
          x = edgePad(v.shape, i);
        else
          x += gap;
        i.rect = {x, 0, s.width(), s.height()};
        x += s.width();
        if (i.kind == ViewItem::Icon && first && &i == &v.items.first() &&
            v.cat->extension)
          x += 9; // room for the divider
        tallest = qMax(tallest, s.height());
        last = &i;
      }
      if (tallest < 0)
        continue;
      width[r] = last ? x + edgePad(v.shape, *last) : 0;
      if (v.reporter())
        height[r] = qMax(40., tallest + 8);
      else if (r == 0)
        height[r] = qMax(48., tallest + 16);
      else
        height[r] = qMax(32., last && tallest > 24 ? tallest + 8 : 0);
      if (v.definition)
        height[r] = qMax(height[r], tallest + 24);
      first = false;
    }
    double w = 0, y = 0;
    for (double x : width)
      w = qMax(w, x);
    w = qMax(w, c                            ? 160.
                : v.shape == Shape::Reporter ? 48.
                : v.shape == Shape::Boolean  ? 56.
                                             : 64.);
    if (v.shape == Shape::Hat && !v.definition)
      w = qMax(w, 108.);
    v.w = w;
    v.rowTop.clear();
    for (int r = 0; r < rows; ++r) {
      v.rowTop << y;
      for (auto &i : v.items)
        if (i.row == r) {
          if (i.kind == ViewItem::Stmt)
            i.rect.moveTop(y);
          else
            i.rect.moveTop(y + (height[r] - i.rect.height()) / 2 +
                           (v.definition && i.kind == ViewItem::Child ? 0 : 0));
        }
      y += height[r];
    }
    v.rowHeight = height;
    v.h = y;
    // Reporters grow their rounded ends with their height, so shift contents.
    if (v.reporter() && v.h > 40) {
      double extra = (v.h - 40) / 2;
      bool pad = v.shape == Shape::Boolean ||
                 (!v.items.isEmpty() && !v.items.first().child);
      bool tailPad = v.shape == Shape::Boolean ||
                     (!v.items.isEmpty() && !v.items.last().child);
      if (pad) {
        for (auto &i : v.items)
          i.rect.translate(extra, 0);
        v.w += extra;
      }
      if (tailPad)
        v.w += extra;
    }
    v.path = v.reporter() ? reporterPath(v.shape, v.w, v.h) : commandPath(v);
  }
  static QSizeF measure(const ViewItem &i) {
    switch (i.kind) {
    case ViewItem::Label: return {textWidth(i.text), 20};
    case ViewItem::Icon:
      return i.text == "flag" || i.text == "cw" || i.text == "ccw"
                 ? QSizeF(24, 24) : QSizeF(28, 28);
    case ViewItem::Literal:
      return i.literal == 9 ? QSizeF(40, fieldH)
                            : QSizeF(qMax(40., textWidth(i.text) + 24), fieldH);
    case ViewItem::Menu: return {textWidth(i.text) + 48, fieldH};
    case ViewItem::FieldMenu: return {textWidth(i.text) + 40, fieldH};
    case ViewItem::BoolSlot: return {slotW, fieldH};
    case ViewItem::Arg: return {textWidth(i.text) + 28, fieldH};
    case ViewItem::Child: return {i.child->w, i.child->h};
    default: return {};
    }
  }
  void position(BlockView *b, QPointF at) {
    for (; b; b = b->next) {
      b->pos = at;
      for (auto &i : b->items)
        if (i.child)
          position(i.child, at + i.rect.topLeft());
      at.ry() += b->h;
    }
  }
};
void drawText(QPainter &p, const QRectF &r, const QString &s, QColor c, bool centered = false) {
  // Shaping text is the slowest part of drawing blocks, so its result is kept.
  static QHash<QString, QStaticText> cache;
  auto it = cache.find(s);
  if (it == cache.end()) {
    if (cache.size() > 8000)
      cache.clear();
    QStaticText t(s);
    t.setTextFormat(Qt::PlainText);
    t.setPerformanceHint(QStaticText::AggressiveCaching);
    t.prepare({}, labelFont());
    it = cache.insert(s, t);
  }
  auto size = it->size();
  p.setPen(c);
  p.drawStaticText(QPointF(centered ? r.center().x() - size.width() / 2 : r.x(),
                           r.center().y() - size.height() / 2), *it);
}
void drawArrow(QPainter &p, QPointF c) {
  p.setPen(QPen(Qt::white, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
  p.setBrush(Qt::white);
  p.drawPolygon(QPolygonF{c + QPointF(-4.5, -2), c + QPointF(4.5, -2), c + QPointF(0, 3)});
}
void paintBlock(QPainter &p, const BlockView &b) {
  auto &c = *b.cat;
  p.save();
  p.translate(b.pos);
  if (b.marker) {
    p.setPen(Qt::NoPen);
    p.setBrush(theme().dark ? QColor("#888888") : QColor("#a5a5a5"));
    p.drawPath(b.path);
    p.restore();
    return;
  }
  p.setPen(QPen(c.tertiary, 1));
  p.setBrush(b.prototype ? c.secondary : c.primary);
  p.drawPath(b.path);
  for (auto &i : b.items) {
    auto &r = i.rect;
    switch (i.kind) {
    case ViewItem::Label:
      drawText(p, r, i.text, Qt::white);
      break;
    case ViewItem::Icon: {
      drawIcon(p, i.text, r.adjusted(1, 1, -1, -1), Qt::white);
      if (&i == &b.items.first() && c.extension) {
        p.setPen(QPen(c.tertiary, 1));
        p.drawLine(QPointF(r.right() + 8, 4), QPointF(r.right() + 8, b.rowHeight[0] - 4));
      }
      break;
    }
    case ViewItem::Literal:
      p.setPen(QPen(c.tertiary, 1));
      p.setBrush(i.literal == 9 ? i.swatch : QColor(Qt::white));
      p.drawRoundedRect(r, 16, 16);
      if (i.literal != 9) {
        drawText(p, r, i.text, QColor("#575e75"), true);
      }
      break;
    case ViewItem::Menu:
      p.setPen(QPen(c.tertiary, 1));
      p.setBrush(c.secondary);
      p.drawRoundedRect(r, 16, 16);
      drawText(p, r.adjusted(12, 0, 0, 0), i.text, Qt::white);
      drawArrow(p, {r.right() - 18, r.center().y()});
      break;
    case ViewItem::FieldMenu:
      p.setPen(QPen(c.tertiary, 1));
      p.setBrush(c.primary);
      p.drawRoundedRect(r, 4, 4);
      drawText(p, r.adjusted(8, 0, 0, 0), i.text, Qt::white);
      drawArrow(p, {r.right() - 15, r.center().y()});
      break;
    case ViewItem::BoolSlot:
      p.setPen(Qt::NoPen);
      p.setBrush(c.tertiary);
      p.save();
      p.translate(r.topLeft());
      p.drawPath(reporterPath(Shape::Boolean, r.width(), r.height()));
      p.restore();
      break;
    case ViewItem::Arg:
      p.setPen(QPen(c.tertiary, 1));
      p.setBrush(c.primary);
      p.drawRoundedRect(r, 16, 16);
      drawText(p, r.adjusted(14, 0, 0, 0), i.text, Qt::white);
      break;
    default:
      break;
    }
  }
  if (b.loop)
    drawIcon(p, "repeat", {b.w - 32, b.h - 28, 24, 24}, Qt::white);
  p.restore();
}
bool shown(const BlockView &b, const QRectF &visible) {
  return visible.isNull() || b.rect().adjusted(-8, -28, 8, 16).intersects(visible);
}
QPainterPath outline(const BlockView *b, const QRectF &visible) {
  QPainterPath all;
  all.setFillRule(Qt::WindingFill);
  for (; b; b = b->next) {
    if (!shown(*b, visible))
      continue;
    all.addPath(b->path.translated(b->pos));
    for (auto &i : b->items)
      if (i.kind == ViewItem::Stmt && i.child)
        all.addPath(outline(i.child, visible));
  }
  return all;
}
} // namespace

double textWidth(const QString &s) {
  static const QFontMetricsF metrics(labelFont());
  static QHash<QString, double> cache;
  auto it = cache.constFind(s);
  if (it != cache.constEnd())
    return *it;
  if (cache.size() > 20000)
    cache.clear();
  return cache[s] = std::ceil(metrics.horizontalAdvance(s));
}
QHash<QString, QString> &dataNames() {
  static QHash<QString, QString> names;
  return names;
}
QString menuLabel(const QString &source, const QString &value) {
  if (!source.startsWith('$')) {
    for (auto &o : splitOptions(source))
      if (o.second == value)
        return T(o.first);
    return value;
  }
  const QHash<QString, QString> special = {
      {"_mouse_", T("mouse-pointer")}, {"_random_", T("random position")},
      {"_edge_", T("edge")},           {"_myself_", T("myself")},
      {"_stage_", T("Stage")}};
  if (source == "$localvars")
    return dataNames().value(value);
  if (value == "_random_" && source == "$towards")
    return T("random direction");
  if (source == "$keys" || source == "$properties" || source == "$backdrops")
    return T(value);
  return special.value(value, value);
}
QPainterPath reporterPath(Shape shape, double w, double h) {
  QPainterPath p;
  double e = h / 2;
  if (shape == Shape::Boolean) {
    p.moveTo(e, 0);
    p.lineTo(w - e, 0);
    p.lineTo(w, e);
    p.lineTo(w - e, h);
    p.lineTo(e, h);
    p.lineTo(0, e);
    p.closeSubpath();
  } else
    p.addRoundedRect(QRectF(0, 0, w, h), e, e);
  return p;
}
ScriptP ScriptView::build(const Obj &blocks, const QString &id,
                          const QSet<QString> &markers) {
  auto s = std::make_shared<ScriptView>();
  Builder b{blocks, markers, *s, {}};
  s->root = id;
  s->head = b.chain(id);
  if (!s->head)
    return s;
  b.position(s->head, {});
  auto o = blocks.value(id).toObject();
  s->pos = {o["x"].toDouble(), o["y"].toDouble()};
  for (auto &v : s->all) {
    if (!v->id.isEmpty() && !s->byId.contains(v->id))
      s->byId[v->id] = v.get();
    auto r = v->rect().adjusted(-1, v->shape == Shape::Hat ? -22 : -1, 1, 9);
    s->bounds = s->bounds.united(r);
  }
  return s;
}
void ScriptView::paint(QPainter &p, const QString &selected, bool glow, const QRectF &visible) const {
  p.save();
  p.translate(pos);
  p.setFont(labelFont());
  if (glow && head) {
    p.setBrush(Qt::NoBrush);
    auto path = head->reporter() ? head->path.translated(head->pos) : outline(head, visible);
    QColor c("#fff200");
    for (auto [w, a] : {std::pair{12, 60}, std::pair{6, 220}}) {
      c.setAlpha(a);
      p.setPen(QPen(c, w, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
      p.drawPath(path);
    }
  }
  // Parents are created before their children, so this draws outside in.
  for (auto &b : all)
    if (shown(*b, visible))
      paintBlock(p, *b);
  if (!selected.isEmpty())
    if (auto b = find(selected)) {
      p.setBrush(Qt::NoBrush);
      p.setPen(QPen(QColor("#fff200"), 3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
      p.drawPath(b->path.translated(b->pos));
    }
  p.restore();
}
BlockView *ScriptView::hit(QPointF local) const {
  for (auto it = all.rbegin(); it != all.rend(); ++it)
    if ((*it)->rect().adjusted(0, -20, 0, 8).contains(local) &&
        (*it)->path.contains(local - (*it)->pos))
      return it->get();
  return nullptr;
}
BlockView *ScriptView::find(const QString &id) const { return byId.value(id); }
ViewItem *ScriptView::itemAt(BlockView *b, QPointF local) {
  for (auto &i : b->items)
    if (i.kind != ViewItem::Stmt && i.kind != ViewItem::Label &&
        i.kind != ViewItem::Child && i.rect.contains(local - b->pos))
      return &i;
  return nullptr;
}

// ---------------------------------------------------------------- editing

namespace blocks {
static Obj get(const Obj &all, const QString &id) { return all.value(id).toObject(); }
QSet<QString> changes(const Obj &a, const Obj &b) {
  QSet<QString> out;
  auto i = a.begin(), j = b.begin();
  while (i != a.end() || j != b.end()) {
    if (j == b.end()) {
      out << i.key();
      ++i;
    } else if (i == a.end()) {
      out << j.key();
      ++j;
    } else if (auto x = i.key(), y = j.key(); x == y) {
      if (i.value() != j.value())
        out << x;
      ++i;
      ++j;
    } else if (x < y) {
      out << x;
      ++i;
    } else {
      out << y;
      ++j;
    }
  }
  return out;
}
QString top(const Obj &all, QString id) {
  for (int guard = int(all.size()); guard >= 0; --guard) {
    auto b = get(all, id);
    auto p = b["parent"].toString();
    if (b["topLevel"].toBool() || p.isEmpty() || !all.contains(p))
      break;
    id = p;
  }
  return id;
}
void collect(const Obj &all, const QString &id, QStringList &out, bool following) {
  auto next = id;
  while (!next.isEmpty() && !out.contains(next)) {
    auto b = get(all, next);
    if (b.isEmpty())
      return;
    out << next;
    for (auto in : b["inputs"].toObject())
      for (auto v : in.toArray())
        if (v.isString())
          collect(all, v.toString(), out, true);
    if (!following)
      return;
    next = b["next"].toString();
  }
}
QString tail(const Obj &all, QString id) {
  for (int guard = int(all.size()); guard > 0; --guard) {
    auto n = get(all, id)["next"].toString();
    if (n.isEmpty())
      break;
    id = n;
  }
  return id;
}
bool capped(const Obj &all, const QString &id) {
  auto b = get(all, id);
  auto op = b["opcode"].toString();
  if (op == "control_stop")
    return b["fields"].toObject().value("STOP_OPTION").toArray().at(0) !=
           "other scripts in sprite";
  auto s = findSpec(op);
  return s && s->shape != Shape::Command && s->shape != Shape::Hat;
}
bool isHat(const Obj &all, const QString &id) {
  auto op = get(all, id)["opcode"].toString();
  auto s = findSpec(op);
  return op == "procedures_definition" || (s && s->shape == Shape::Hat);
}
static void set(Obj &all, const QString &id, const char *key, const QJsonValue &v) {
  auto b = get(all, id);
  b[QLatin1String(key)] = v;
  all[id] = b;
}
void placeTop(Obj &all, const QString &id, QPointF at) {
  auto b = get(all, id);
  b["topLevel"] = true;
  b["parent"] = QJsonValue::Null;
  b["x"] = std::round(at.x());
  b["y"] = std::round(at.y());
  all[id] = b;
}
static void own(Obj &all, const QString &id, const QString &parent) {
  auto b = get(all, id);
  b["topLevel"] = false;
  b["parent"] = parent;
  b.remove("x");
  b.remove("y");
  all[id] = b;
}
void detach(Obj &all, const QString &id, bool single) {
  auto b = get(all, id);
  auto parent = b["parent"].toString();
  auto next = single ? b["next"].toString() : QString();
  if (!parent.isEmpty() && all.contains(parent)) {
    auto p = get(all, parent);
    if (p["next"].toString() == id)
      p["next"] = next.isEmpty() ? QJsonValue() : QJsonValue(next);
    else {
      auto in = p["inputs"].toObject();
      for (auto it = in.begin(); it != in.end(); ++it) {
        auto a = it->toArray();
        if (a.at(1).toString() != id || !a.at(1).isString())
          continue;
        if (!next.isEmpty())
          *it = Arr{2, next};
        else if (a.size() > 2 && !a.at(2).isNull())
          *it = Arr{1, a.at(2)}; // the shadow shows again
        else
          in.erase(it);
        break;
      }
      p["inputs"] = in;
    }
    all[parent] = p;
    if (!next.isEmpty())
      own(all, next, parent);
  } else if (!next.isEmpty())
    placeTop(all, next, {b["x"].toDouble(), b["y"].toDouble()});
  if (!next.isEmpty()) {
    b["next"] = QJsonValue::Null;
  }
  b["parent"] = QJsonValue::Null;
  b["topLevel"] = true;
  all[id] = b;
}
static void bump(Obj &all, const QString &id, const QString &near) {
  auto t = get(all, top(all, near));
  placeTop(all, id, {t["x"].toDouble() + 48, t["y"].toDouble() + 48});
}
// Joins whatever used to follow an insertion point to the inserted stack.
static void rejoin(Obj &all, const QString &id, const QString &orphan) {
  if (orphan.isEmpty())
    return;
  auto b = get(all, id);
  auto s = findSpec(b["opcode"].toString());
  if (s && s->isC() && !b["inputs"].toObject().contains("SUBSTACK") &&
      b["next"].toString().isEmpty()) {
    auto in = b["inputs"].toObject();
    in["SUBSTACK"] = Arr{2, orphan};
    b["inputs"] = in;
    all[id] = b;
    own(all, orphan, id);
    return;
  }
  auto end = tail(all, id);
  if (capped(all, end)) {
    bump(all, orphan, id);
    return;
  }
  set(all, end, "next", orphan);
  own(all, orphan, end);
}
void attachNext(Obj &all, const QString &after, const QString &id) {
  auto orphan = get(all, after)["next"].toString();
  set(all, after, "next", id);
  own(all, id, after);
  rejoin(all, id, orphan);
}
void attachStmt(Obj &all, const QString &parent, const QString &name,
                const QString &id) {
  auto p = get(all, parent);
  auto in = p["inputs"].toObject();
  auto orphan = in.value(name).toArray().at(1).toString();
  in[name] = Arr{2, id};
  p["inputs"] = in;
  all[parent] = p;
  own(all, id, parent);
  rejoin(all, id, orphan);
}
void attachInput(Obj &all, const QString &parent, const QString &name,
                 const QString &id) {
  auto p = get(all, parent);
  auto in = p["inputs"].toObject();
  auto a = in.value(name).toArray();
  int kind = a.at(0).toInt();
  auto current = a.at(1);
  if (kind == 1 && (current.isArray() || !current.toString().isEmpty()))
    in[name] = Arr{3, id, current};
  else {
    if (current.isString() && !current.toString().isEmpty())
      bump(all, current.toString(), parent);
    in[name] = kind == 3 ? Arr{3, id, a.at(2)} : Arr{2, id};
  }
  p["inputs"] = in;
  all[parent] = p;
  own(all, id, parent);
}
void attachAbove(Obj &all, const QString &target, const QString &id, QPointF at) {
  placeTop(all, id, at);
  rejoin(all, id, target);
}
void remove(Obj &all, const QString &id, bool following) {
  detach(all, id, !following);
  QStringList gone;
  collect(all, id, gone, following);
  for (auto &g : gone)
    all.remove(g);
}
Obj extract(const Obj &all, const QString &id, bool following) {
  QStringList ids;
  collect(all, id, ids, following);
  QHash<QString, QString> fresh;
  for (auto &i : ids)
    fresh[i] = newId();
  Obj out;
  for (auto &i : ids) {
    auto b = get(all, i);
    auto in = b["inputs"].toObject();
    for (auto it = in.begin(); it != in.end(); ++it) {
      auto a = it->toArray();
      for (int k = 1; k < a.size(); ++k)
        if (a.at(k).isString())
          a[k] = fresh.value(a.at(k).toString(), a.at(k).toString());
      *it = a;
    }
    b["inputs"] = in;
    auto link = [&](const char *key) {
      auto to = fresh.value(b[QLatin1String(key)].toString());
      b[QLatin1String(key)] = to.isEmpty() ? QJsonValue() : QJsonValue(to);
    };
    link("next");
    link("parent");
    b.remove("comment");
    if (i == id) {
      if (!following)
        b["next"] = QJsonValue::Null;
      b["parent"] = QJsonValue::Null;
      b["topLevel"] = true;
      if (!b.contains("x")) {
        b["x"] = 0;
        b["y"] = 0;
      }
    }
    out[fresh[i]] = b;
  }
  return out;
}
QString rootOf(const Obj &part) {
  for (auto it = part.begin(); it != part.end(); ++it)
    if (it->toObject()["topLevel"].toBool())
      return it.key();
  return {};
}
} // namespace blocks
