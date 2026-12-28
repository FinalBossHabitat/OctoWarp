#include "costumes/paint.h"
#include "base/addons.h"
#include "costumes/knots.h"
#include "costumes/strokes.h"
#include "costumes/vectortools.h"
#include <cmath>

// ---------------------------------------------------------------- drawing

QPointF PaintCanvas::straight(QPointF at) {
  if (!shift) {
    locked = false;
    return at;
  }
  if (!locked) {
    locked = true;
    lockAt = trail.last();
    lockAlong = {};
  }
  auto d = at - lockAt;
  if (lockAlong.isNull()) {
    // The first few pixels choose one of eight directions.
    if (std::hypot(d.x(), d.y()) * scale() < 4)
      return lockAt;
    double turn = qRound(std::atan2(d.y(), d.x()) / (M_PI / 4)) * (M_PI / 4);
    lockAlong = {std::cos(turn), std::sin(turn)};
  }
  return lockAt + lockAlong * QPointF::dotProduct(d, lockAlong);
}
QPainterPath PaintCanvas::brushPath() const {
  double w = ui->brushSize->value();
  if (ui->nib == "round") {
    // The outline of a line through the trail, with few points.
    auto trail = stroke();
    QPainterPath out;
    if (auto box = QPolygonF(trail).boundingRect(); qMax(box.width(), box.height()) < .01) {
      out.addEllipse(trail.first(), w / 2, w / 2);
      return out;
    }
    QPainterPathStroker s;
    s.setWidth(w);
    s.setCapStyle(Qt::RoundCap);
    s.setJoinStyle(Qt::RoundJoin);
    s.setCurveThreshold(.05);
    auto line = curveThrough(trail, qMin(.8, 1.2 / scale()));
    out = s.createStroke(line);
    out.setFillRule(Qt::WindingFill);
    return out.simplified();
  }
  return ui->nib == "ribbon" ? flatNib(stroke(), w) : ui->nib == "box" ? squareSweep(stroke(), w) : stamps(stroke(), w, ui->nib);
}
QPainterPath PaintCanvas::rubPath() const {
  double w = ui->eraserSize->value();
  auto points = stroke();
  if (ui->squareEraser)
    return squareSweep(points, w);
  QPainterPath line;
  line.moveTo(points.first());
  for (auto &q : points)
    line.lineTo(q + QPointF(.001, 0));
  if (auto curve = mode == Draw ? QPainterPath() : curveThrough(points, qMin(.5, .8 / scale())); curve.elementCount() > 1)
    line = curve; // what is cut gets fewer points
  QPainterPathStroker s;
  s.setWidth(w);
  s.setCapStyle(Qt::RoundCap);
  s.setJoinStyle(Qt::RoundJoin);
  auto rub = s.createStroke(line);
  rub.setFillRule(Qt::WindingFill);
  return rub;
}
// Moves a drag so that the selection lines up with the page or other shapes.
QPointF PaintCanvas::snapped(QPointF d) {
  auto on = [](const char *s) { return addonValue("paint-snap", s).toBool(); };
  QRectF box;
  for (int i : selected)
    box |= before.items[i].bounds();
  box.translate(d);
  QVector<QPair<double, QLineF>> xs, ys; // where, and the guide to show
  auto addX = [&](double x, double top, double bottom) { xs << qMakePair(x, QLineF(x, top, x, bottom)); };
  auto addY = [&](double y, double left, double right) { ys << qMakePair(y, QLineF(left, y, right, y)); };
  if (on("pageCenter") || on("pageAxes")) {
    addX(0, -page.height() / 2., page.height() / 2.);
    addY(0, -page.width() / 2., page.width() / 2.);
  }
  if (on("pageEdges"))
    for (int s : {-1, 1}) {
      addX(s * page.width() / 2., -page.height() / 2., page.height() / 2.);
      addY(s * page.height() / 2., -page.width() / 2., page.width() / 2.);
    }
  for (int i = 0; i < before.items.size(); ++i) {
    if (selected.contains(i))
      continue;
    auto o = before.items[i].bounds();
    if (on("objectEdges")) {
      for (double x : {o.left(), o.right()})
        addX(x, qMin(o.top(), box.top()), qMax(o.bottom(), box.bottom()));
      for (double y : {o.top(), o.bottom()})
        addY(y, qMin(o.left(), box.left()), qMax(o.right(), box.right()));
    }
    if (on("objectCenters")) {
      addX(o.center().x(), qMin(o.top(), box.top()), qMax(o.bottom(), box.bottom()));
      addY(o.center().y(), qMin(o.left(), box.left()), qMax(o.right(), box.right()));
    }
  }
  double reach = qMax(1., addonValue("paint-snap", "threshold").toDouble(6)) / scale();
  auto settle = [&](const QVector<QPair<double, QLineF>> &to, std::initializer_list<double> from) {
    double best = reach, move = 0;
    const QLineF *guide = nullptr;
    for (auto &t : to)
      for (double f : from)
        if (double gap = std::fabs(t.first - f); gap < best) {
          best = gap;
          move = t.first - f;
          guide = &t.second;
        }
    if (guide)
      guides << *guide;
    return move;
  };
  auto c = box.center();
  bool middle = on("boxCenter");
  double mx = settle(xs, {box.left(), box.right(), middle ? c.x() : box.left()});
  double my = settle(ys, {box.top(), box.bottom(), middle ? c.y() : box.top()});
  return d + QPointF(mx, my);
}
QPainterPath PaintCanvas::shape(QPointF a, QPointF b, bool constrain) const {
  QPainterPath p;
  auto d = b - a;
  if (constrain) {
    if (tool == "line") {
      double step = M_PI / 4, angle = std::round(std::atan2(d.y(), d.x()) / step) * step, len = std::hypot(d.x(), d.y());
      d = QPointF(std::cos(angle), std::sin(angle)) * len;
    } else {
      double m = qMax(std::fabs(d.x()), std::fabs(d.y()));
      d = {std::copysign(m, d.x()), std::copysign(m, d.y())};
    }
  }
  auto r = QRectF(a, a + d).normalized();
  if (tool == "line") {
    p.moveTo(a);
    p.lineTo(a + d);
  } else if (tool == "polygon") {
    int n = ui->sides->value();
    double inner = ui->spoke->value() / 100.;
    bool star = inner < 1;
    QPolygonF points;
    for (int k = 0; k < (star ? 2 * n : n); ++k) {
      double angle = (star ? k * M_PI : k * 2 * M_PI) / n - M_PI / 2, reach = star && k % 2 ? inner : 1;
      points << QPointF(std::cos(angle), std::sin(angle)) * reach;
    }
    // The drawn area is filled whatever the number of sides.
    auto box = points.boundingRect();
    for (auto &q : points)
      q = {r.x() + (q.x() - box.x()) / box.width() * r.width(), r.y() + (q.y() - box.y()) / box.height() * r.height()};
    p.addPolygon(points);
    p.closeSubpath();
  } else if (tool == "circle")
    p.addEllipse(r);
  else if (double round = qMin<double>(ui->corner->value(), qMin(r.width(), r.height()) / 2); round > 0)
    p.addRoundedRect(r, round, round);
  else
    p.addRect(r);
  return p;
}
// Shows a bitmap costume with the stroke or shape that ends at p.
void PaintCanvas::drawBitmap(QPointF p) {
  image = beforeImage;
  QPainter g(&image);
  g.setRenderHint(QPainter::Antialiasing, tool != "eraser");
  g.translate(middle());
  g.scale(res, res);
  if (tool == "brush" || tool == "eraser") {
    if (tool == "eraser")
      g.setCompositionMode(QPainter::CompositionMode_Clear);
    g.setPen(QPen(ui->fill, (tool == "eraser" ? ui->eraserSize : ui->brushSize)->value(), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    auto points = stroke();
    if (tool == "eraser" && ui->squareEraser)
      g.fillPath(rubPath(), Qt::transparent);
    else if (tool == "brush" && ui->nib == "shape") {
      g.setPen(QPen(ui->fill, 3 / scale(), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
      g.drawPolygon(QPolygonF(trail));
    } else if (tool == "brush" && ui->nib != "round")
      g.fillPath(brushPath(), ui->fill);
    else if (points.size() == 1)
      g.drawPoint(points.first());
    else
      g.drawPolyline(points.constData(), int(points.size()));
  } else {
    auto path = shape(start, p, shift);
    auto box = path.boundingRect();
    bool line = tool == "line" || ui->hollow;
    g.setPen(line ? QPen(ui->brush(false, box), qMax(1, ui->width->value()), Qt::SolidLine, ui->cap, ui->join) : strokePen(box));
    g.setBrush(line ? QBrush(Qt::NoBrush) : ui->brush(false, box));
    g.drawPath(path);
  }
}
// Puts the finished shape in place of its outline in a bitmap costume.
void PaintCanvas::endShapeBrush() {
  // The outline makes way for the shape.
  auto path = cleanShape(trail, scale());
  image = beforeImage;
  changed = !path.isEmpty();
  QPainter g(&image);
  g.setRenderHint(QPainter::Antialiasing);
  g.translate(middle());
  g.scale(res, res);
  g.fillPath(path, ui->fill);
}

// ---------------------------------------------------------------- pressing

// Says whether the view has to be drawn again.
bool PaintCanvas::pressSelect(QPointF pos) {
  auto box = selectionBox();
  if (!box.isEmpty() && vector) {
    auto h = handles(box);
    for (int i = 0; i < 9; ++i)
      if (QLineF(h[i], pos).length() < (i == 8 ? 12 : 9)) {
        mode = i == 8 ? Rotate : Scale;
        handle = i;
        startBox = box;
        return false;
      }
  }
  if (!vector) {
    if (!floating.isNull() && box.contains(start)) {
      mode = FloatMove;
      return false;
    }
    dropFloating();
    mode = Marquee;
    return false;
  }
  int i = hit(start);
  if (i < 0) {
    if (!shift)
      selected.clear();
    mode = Marquee;
  } else {
    auto g = withGroup(i);
    if (shift && selected.contains(i))
      selected -= g;
    else if (!selected.contains(i))
      selected = shift ? selected + g : g;
    mode = Move;
    ui->adopt(doc.items[i]);
  }
  return true;
}
void PaintCanvas::pressReshape(QPointF pos) {
  if (pressPoint(pos) || addPoint(start))
    return;
  int i = hit(start);
  if (i < 0) {
    if (!shift) {
      nodes.clear();
      selected.clear();
    }
    mode = Marquee;
  } else {
    if (!selected.contains(i)) {
      nodes.clear();
      selected = shift ? selected + QSet<int>{i} : QSet<int>{i};
    }
    mode = Move;
    ui->adopt(doc.items[i]);
  }
}
void PaintCanvas::mousePressEvent(QMouseEvent *e) {
  setFocus();
  shift = e->modifiers() & Qt::ShiftModifier;
  auto pos = e->position();
  bool hadEntry = entry;
  if (hadEntry)
    finish();
  start = last = toDoc(pos);
  if (e->button() == Qt::MiddleButton) {
    mode = Pan;
    last = pos;
    return;
  }
  if (e->button() != Qt::LeftButton)
    return;
  before = doc;
  beforeImage = image;
  changed = false;
  if (tool == "select") {
    if (!pressSelect(pos))
      return;
  } else if (tool == "reshape") {
    pressReshape(pos);
  } else if (tool == "fill") {
    if (vector) {
      int i = hit(start);
      if (i >= 0 && doc.items[i].kind != VecItem::Raw) {
        auto &item = doc.items[i];
        item.fill = item.kind == VecItem::Text ? QBrush(ui->fill) : ui->brush(false, item.bounds());
        emitChange();
      }
    } else
      floodFill(toPixel(start).toPoint());
  } else if (tool == "text") {
    if (!hadEntry) {
      int i = vector ? hit(start) : -1;
      editText(start, i >= 0 && doc.items[i].kind == VecItem::Text ? i : -1);
    }
  } else if (tool == "pen") {
    mode = Draw;
    continued = lineEnd(start);
    trail = {continued.first >= 0 ? endPoint(continued) : start};
    last = start;
  } else {
    mode = Draw;
    trail = {start};
    locked = false;
    if (!vector && (tool == "brush" || tool == "eraser"))
      mouseMoveEvent(e);
  }
  update();
}

// ---------------------------------------------------------------- dragging

// Changes the selected shapes as they were before the drag, around a fixed point.
void PaintCanvas::transformSelected(const QTransform &change, QPointF fixed) {
  auto t = QTransform::fromTranslate(-fixed.x(), -fixed.y()) * change * QTransform::fromTranslate(fixed.x(), fixed.y());
  doc = before;
  for (int i : selected)
    doc.items[i].transform(t);
}
// Says whether the shapes moved.
bool PaintCanvas::dragMove(QPointF p, Qt::KeyboardModifiers keys) {
  auto d = p - start;
  guides.clear();
  if (!changed && std::hypot(d.x(), d.y()) * scale() < 3)
    return false;
  if (!changed && keys & Qt::AltModifier) {
    // The originals stay and copies are dragged.
    int id = 0;
    for (auto &i : before.items)
      for (int g : i.groups)
        id = qMax(id, g + 1);
    auto list = selected.values();
    std::sort(list.begin(), list.end());
    selected.clear();
    for (int i : list) {
      auto copy = before.items[i];
      for (int &g : copy.groups)
        g += id;
      before.items << copy;
      selected << int(before.items.size()) - 1;
    }
  }
  changed = true;
  doc = before;
  if (shift)
    std::fabs(d.x()) > std::fabs(d.y()) ? d.setY(0) : d.setX(0);
  else if (ui->snap && ui->snap->isChecked())
    d = snapped(d);
  for (int i : selected)
    doc.items[i].transform(QTransform::fromTranslate(d.x(), d.y()));
  return true;
}
void PaintCanvas::dragScale(QPointF p, Qt::KeyboardModifiers keys) {
  changed = true;
  static const int fx[] = {1, 0, -1, -1, -1, 0, 1, 1}, fy[] = {1, 1, 1, 0, -1, -1, -1, 0};
  QPointF anchor(fx[handle] > 0 ? startBox.right() : fx[handle] < 0 ? startBox.left() : startBox.center().x(),
                 fy[handle] > 0 ? startBox.bottom() : fy[handle] < 0 ? startBox.top() : startBox.center().y());
  if (keys & Qt::AltModifier) // both sides move
    anchor = startBox.center();
  auto from = start - anchor, to = p - anchor;
  if ((keys & Qt::ControlModifier) && handle % 2 && addonOn("paint-skew") && !startBox.isEmpty()) {
    // An edge slides along itself while the opposite one stays.
    auto d = p - start;
    transformSelected(fy[handle] ? QTransform().shear(d.x() / (start.y() - anchor.y()), 0)
                                 : QTransform().shear(0, d.y() / (start.x() - anchor.x())), anchor);
    return;
  }
  double sx = fx[handle] && std::fabs(from.x()) > .01 ? to.x() / from.x() : 1;
  double sy = fy[handle] && std::fabs(from.y()) > .01 ? to.y() / from.y() : 1;
  if (shift && fx[handle] && fy[handle])
    sx = sy = qMax(sx, sy);
  if (std::fabs(sx) < .01) sx = .01;
  if (std::fabs(sy) < .01) sy = .01;
  transformSelected(QTransform::fromScale(sx, sy), anchor);
}
void PaintCanvas::dragRotate(QPointF p) {
  changed = true;
  auto c = startBox.center();
  double a = std::atan2(p.y() - c.y(), p.x() - c.x()) - std::atan2(start.y() - c.y(), start.x() - c.x());
  a *= 180 / M_PI;
  if (shift)
    a = std::round(a / 45) * 45;
  transformSelected(QTransform().rotate(a), c);
}
void PaintCanvas::mouseMoveEvent(QMouseEvent *e) {
  auto pos = e->position();
  auto p = toDoc(pos);
  shift = e->modifiers() & Qt::ShiftModifier;
  if (mode == None) {
    if (tool == "pen") {
      last = p;
      update();
    }
    setHover(pos);
    return;
  }
  if (mode == Pan) {
    pan += pos - last;
    last = pos;
    update();
    return;
  }
  if (mode == Move) {
    if (!dragMove(p, e->modifiers()))
      return;
  } else if (mode == Scale) {
    dragScale(p, e->modifiers());
  } else if (mode == Rotate) {
    dragRotate(p);
  } else if (mode == Node || mode == Lever) {
    auto d = p - start;
    if (!changed && std::hypot(d.x(), d.y()) * scale() < 2)
      return;
    changed = true;
    if (mode == Node && shift)
      std::fabs(d.x()) > std::fabs(d.y()) ? d.setY(0) : d.setX(0);
    movePoints(d, e->modifiers() & Qt::AltModifier);
  } else if (mode == FloatMove) {
    floatPos += p - last;
    last = p;
    changed = true;
  } else if (mode == Draw) {
    if (tool == "brush" || tool == "eraser")
      p = straight(p);
    if (QLineF(trail.last(), p).length() * scale() >= 2)
      trail << p;
    if (!vector) {
      drawBitmap(p);
      changed = true;
    }
    last = p;
  } else
    last = p;
  update();
}

// ---------------------------------------------------------------- letting go

void PaintCanvas::takeMarquee(const QRectF &r) {
  if (vector) {
    if (r.width() * scale() > 3 || r.height() * scale() > 3)
      for (int i = 0; i < doc.items.size(); ++i) {
        auto &item = doc.items[i];
        if (item.hidden)
          continue;
        if (tool == "reshape") {
          if (item.kind != VecItem::Path)
            continue;
          auto all = strands(item.path);
          eachKnot(all, [&](Knot &k, int n, Strand &) {
            if (r.contains(k.at)) {
              nodes << qMakePair(i, n);
              selected << i;
            }
          });
        } else if (auto box = item.bounds(); r.contains(box) || (r.intersects(box) && item.outline().intersects(r)))
          selected += withGroup(i); // touching is enough
      }
  } else {
    auto px = QRectF(toPixel(r.topLeft()), toPixel(r.bottomRight())).toAlignedRect().intersected(image.rect());
    if (px.width() > 3 && px.height() > 3) {
      floating = image.copy(px);
      floatPos = (QPointF(px.topLeft()) - middle()) / res;
      QPainter g(&image);
      g.setCompositionMode(QPainter::CompositionMode_Clear);
      g.fillRect(px, Qt::transparent);
    }
  }
}
void PaintCanvas::eraseShapes() {
  auto rub = rubPath().simplified();
  bool any = false;
  QVector<VecItem> next;
  for (auto i : doc.items) {
    if (i.kind != VecItem::Path || !i.outline().intersects(rub)) {
      next << i;
      continue;
    }
    any = true;
    // Outlines become shapes of their own so that both can be cut.
    if (i.stroke.style() != Qt::NoPen) {
      QPainterPathStroker ps(i.stroke);
      auto edge = i;
      edge.path = refit(ps.createStroke(i.path).simplified().subtracted(rub), .15);
      edge.fill = i.stroke.brush();
      edge.stroke = Qt::NoPen;
      i.stroke = Qt::NoPen;
      i.path = refit(i.path.subtracted(rub), .15);
      if (i.fill.style() != Qt::NoBrush && !i.path.isEmpty())
        next << i;
      if (!edge.path.isEmpty())
        next << edge;
      continue;
    }
    i.path = refit(i.path.subtracted(rub), .15);
    if (!i.path.isEmpty())
      next << i;
  }
  if (any) {
    doc.items = next;
    emitChange();
  }
}
// A shape of the brush takes in the ones of its colour that it touches.
void PaintCanvas::joinTouching(VecItem &i) {
  QVector<int> gone;
  auto area = i.path.boundingRect();
  for (int k = int(doc.items.size()) - 1; k >= 0; --k) {
    auto &o = doc.items[k];
    bool same = o.kind == VecItem::Path && !o.hidden && o.groups.isEmpty() && o.stroke.style() == Qt::NoPen && o.fill == i.fill && o.opacity == 1 && o.blend.isEmpty() && o.path.elementCount() < 4000;
    if (!o.hidden && !o.bounds().intersects(area))
      continue;
    if (same && o.path.intersects(i.path)) {
      i.path = i.path.united(o.path);
      i.label = i.label.isEmpty() ? o.label : i.label;
      area = i.path.boundingRect();
      gone << k;
    } else if (!o.hidden)
      break; // what lies below something else stays below it
  }
  for (int k : gone)
    doc.items.remove(k);
  if (!gone.isEmpty()) // joining adds points where the shapes met
    i.path = refit(i.path.simplified(), .15);
}
// The new shape of a brush, a line or one of the shape tools.
void PaintCanvas::addShape(QPointF p) {
  VecItem i;
  if (tool == "brush" && ui->nib == "shape") {
    i.path = cleanShape(trail, scale());
    i.fill = ui->fill;
    if (i.path.isEmpty())
      return;
  } else if (tool == "brush") {
    // The brush makes shapes. One that touches others of its colour joins them.
    i.path = brushPath();
    // A straight stroke already has few points.
    if (ui->nib != "round" || i.path.elementCount() > 20)
      i.path = refit(i.path.simplified(), qMin(.4, ui->brushSize->value() * .035));
    i.fill = ui->fill;
    joinTouching(i);
  } else {
    i.path = shape(start, p, shift);
    if (QLineF(start, p).length() < 1)
      return;
    auto box = i.path.boundingRect();
    if (tool == "line")
      i.stroke = linePen(box);
    else {
      i.fill = ui->brush(false, box);
      i.stroke = strokePen(box);
    }
  }
  doc.items << i;
  if (tool != "brush")
    selected = {int(doc.items.size()) - 1};
  emitChange();
}
void PaintCanvas::mouseReleaseEvent(QMouseEvent *e) {
  auto was = mode;
  mode = None;
  guides.clear();
  QTimer::singleShot(0, ui, [this] { ui->showOptions(); });
  auto p = toDoc(e->position());
  if (was == Marquee) {
    takeMarquee(QRectF(start, p).normalized());
  } else if ((was == Move || was == Scale || was == Rotate || was == Node || was == Lever) && changed)
    emitChange();
  else if (was == Node && wasChosen) { // a plain click leaves only this point chosen
    if (shift)
      nodes.remove(held);
    else
      nodes = {held};
  } else if (was == Draw) {
    if (!vector) {
      if (tool == "brush" && ui->nib == "shape")
        endShapeBrush();
      if (changed)
        emitChange();
    } else if (tool == "eraser") {
      eraseShapes();
    } else if (tool == "pen") {
      mode = Draw; // for the ends that count while drawing
      addLine(p);
      mode = None;
      continued = {-1, false};
    } else {
      addShape(p);
    }
  }
  update();
}

// ---------------------------------------------------------------- wheel and keys

void PaintCanvas::wheelEvent(QWheelEvent *e) {
  if (e->modifiers() & Qt::ControlModifier) {
    auto p = toDoc(e->position());
    zoom = qBound(.4, zoom * std::exp(e->angleDelta().y() * .0015), 20.);
    pan += e->position() - view().map(p);
  } else {
    auto d = wheelPixels(e);
    pan += e->modifiers() & Qt::ShiftModifier && !d.x() ? d.transposed() : d;
  }
  update();
}
void PaintCanvas::keyPressEvent(QKeyEvent *e) {
  auto nudge = [&](double x, double y) {
    if (!floating.isNull())
      floatPos += QPointF(x, y);
    else if (tool == "reshape" && !nodes.isEmpty()) {
      before = doc;
      mode = Node;
      movePoints({x, y}, false);
      mode = None;
      emitChange();
    } else if (!selected.isEmpty()) {
      for (int i : selected)
        doc.items[i].transform(QTransform::fromTranslate(x, y));
      emitChange();
    }
    update();
  };
  double far = e->modifiers() & Qt::ShiftModifier ? 10 : 1;
  if (e->matches(QKeySequence::Copy))
    copy();
  else if (e->matches(QKeySequence::Cut)) {
    copy();
    removeSelected();
  } else if (e->matches(QKeySequence::Paste))
    paste();
  else if (e->matches(QKeySequence::SelectAll))
    selectAll();
  else if (e->key() == Qt::Key_Delete || e->key() == Qt::Key_Backspace)
    removeSelected();
  else if (e->key() == Qt::Key_Left)
    nudge(-far, 0);
  else if (e->key() == Qt::Key_Right)
    nudge(far, 0);
  else if (e->key() == Qt::Key_Up)
    nudge(0, -far);
  else if (e->key() == Qt::Key_Down)
    nudge(0, far);
  else if (e->key() == Qt::Key_Escape) {
    finish();
    selected.clear();
    update();
  } else
    QWidget::keyPressEvent(e);
}
