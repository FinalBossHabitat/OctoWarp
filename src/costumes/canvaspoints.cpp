#include "costumes/paint.h"
#include "costumes/knots.h"
#include "costumes/strokes.h"
#include <cmath>

// ---------------------------------------------------------------- outline pen

QPointF PaintCanvas::endPoint(QPair<int, bool> end) const {
  auto &path = doc.items[end.first].path;
  return path.elementAt(end.second ? 0 : path.elementCount() - 1);
}
// The open line that ends at a place, and whether that is its first point.
QPair<int, bool> PaintCanvas::lineEnd(QPointF at) const {
  for (int i = int(doc.items.size()) - 1; i >= 0; --i) {
    auto &item = doc.items[i];
    if (item.kind != VecItem::Path || item.hidden || item.fill.style() != Qt::NoBrush || item.stroke.style() == Qt::NoPen || item.path.elementCount() < 2)
      continue;
    int parts = 0;
    for (int k = 0; k < item.path.elementCount(); ++k)
      parts += item.path.elementAt(k).isMoveTo();
    if (parts != 1 || QLineF(endPoint({i, true}), endPoint({i, false})).length() < 1e-3)
      continue;
    for (bool first : {true, false})
      if (QLineF(endPoint({i, first}), at).length() * scale() < 8 && !(mode == Draw && continued == qMakePair(i, first)))
        return {i, first};
  }
  return {-1, false};
}
// Whether a new line comes back to where it began.
bool PaintCanvas::trailCloses(QPointF at) const {
  if (mode != Draw || continued.first >= 0 || trail.size() < 4 || QLineF(trail.first(), at).length() * scale() >= 8)
    return false;
  auto box = QPolygonF(trail).boundingRect();
  return qMax(box.width(), box.height()) * scale() > 16;
}
void PaintCanvas::addLine(QPointF at) {
  auto end = lineEnd(at);
  bool closes = trailCloses(at);
  auto box = QPolygonF(trail).boundingRect();
  if (end.first < 0 && !closes && qMax(box.width(), box.height()) * scale() < 3)
    return; // only a click
  trail << (end.first >= 0 ? endPoint(end) : closes ? trail.first() : at);
  auto line = curveThrough(trail, qMax(.05, ui->smooth->value() * qMin(.35, .6 / scale())));
  if (line.elementCount() < 2)
    return;
  VecItem i;
  if (continued.first >= 0) {
    i = doc.items[continued.first];
    if (continued.second)
      i.path = i.path.toReversed();
    i.path.connectPath(line);
    closes = end.first == continued.first;
  } else {
    i.path = line;
    i.stroke = linePen(line.boundingRect());
  }
  if (!closes && end.first >= 0) {
    auto &other = doc.items[end.first].path;
    i.path.connectPath(end.second ? other : other.toReversed());
  }
  if (closes)
    i.path.closeSubpath();
  if (continued.first >= 0)
    doc.items[continued.first] = i;
  else
    doc.items << i;
  if (!closes && end.first >= 0)
    doc.items.remove(end.first);
  selected.clear();
  emitChange();
}
void PaintCanvas::mouseDoubleClickEvent(QMouseEvent *e) {
  auto pos = e->position();
  if (vector && tool == "reshape" && pressPoint(pos) && mode == Node) {
    // A second click on a point takes it away.
    mode = None;
    nodes = {held};
    removeSelected();
    return;
  }
  if (vector && tool == "select")
    if (int i = hit(toDoc(pos)); i >= 0) {
      auto kind = doc.items[i].kind;
      if (kind == VecItem::Text) {
        ui->setTool("text");
        editText(toDoc(pos), i);
        return;
      }
      if (kind == VecItem::Path) {
        ui->setTool("reshape");
        selected = {i};
        nodes.clear();
        mode = None;
        update();
        return;
      }
    }
  mousePressEvent(e);
}
void PaintCanvas::leaveEvent(QEvent *) {
  hover = -1;
  update();
}
void PaintCanvas::setHover(QPointF pos) {
  int now = -1;
  auto shape = tool == "text" ? Qt::IBeamCursor : Qt::CrossCursor;
  if (tool == "select" || tool == "reshape")
    shape = Qt::ArrowCursor;
  if (vector && (tool == "select" || tool == "reshape" || tool == "fill")) {
    now = hit(toDoc(pos));
    if (tool == "select") {
      if (auto box = selectionBox(); !box.isEmpty()) {
        auto h = handles(box);
        static const Qt::CursorShape shapes[] = {Qt::SizeFDiagCursor, Qt::SizeVerCursor, Qt::SizeBDiagCursor, Qt::SizeHorCursor, Qt::SizeFDiagCursor,
                                                 Qt::SizeVerCursor, Qt::SizeBDiagCursor, Qt::SizeHorCursor, Qt::PointingHandCursor};
        for (int i = 0; i < 9; ++i)
          if (QLineF(h[i], pos).length() < 9)
            shape = shapes[i];
      }
      if (shape == Qt::ArrowCursor && now >= 0)
        shape = Qt::SizeAllCursor;
    }
  }
  if (auto next = clearCursor(shape); cursor() != next)
    setCursor(next);
  if (now != hover) {
    hover = now;
    update();
  }
}
// ---------------------------------------------------------------- reshaping

bool PaintCanvas::pressPoint(QPointF pos) {
  auto v = view();
  double best = 9;
  int part = -1;
  QPair<int, int> found;
  auto near = [&](QPointF at, int what, int i, int n) {
    if (double d = QLineF(v.map(at), pos).length(); d < best) {
      best = d;
      part = what;
      found = {i, n};
    }
  };
  for (int i : selected) {
    if (i >= doc.items.size() || doc.items[i].kind != VecItem::Path)
      continue;
    auto all = strands(doc.items[i].path);
    eachKnot(all, [&](Knot &k, int n, Strand &) {
      near(k.at, 0, i, n);
      if (nodes.contains({i, n})) {
        if (k.in != k.at)
          near(k.in, 1, i, n);
        if (k.out != k.at)
          near(k.out, 2, i, n);
      }
    });
  }
  if (part < 0)
    return false;
  held = found;
  handle = part;
  mode = part ? Lever : Node;
  wasChosen = !part && nodes.contains(found);
  if (!part && !wasChosen) {
    if (!shift)
      nodes.clear();
    nodes << found;
  }
  return true;
}
// Moves the chosen points, or the held handle. The handle on the other side
// keeps in line with it unless the point was a corner.
void PaintCanvas::movePoints(QPointF by, bool alone) {
  doc = before;
  QSet<int> items;
  for (auto &n : mode == Lever ? QSet<QPair<int, int>>{held} : nodes)
    items << n.first;
  for (int i : items) {
    if (i >= doc.items.size())
      continue;
    auto &path = doc.items[i].path;
    auto all = strands(path);
    eachKnot(all, [&](Knot &k, int n, Strand &) {
      if (mode == Node) {
        if (nodes.contains({i, n})) {
          k.in += by;
          k.at += by;
          k.out += by;
        }
        return;
      }
      if (held != qMakePair(i, n))
        return;
      auto &end = handle == 1 ? k.in : k.out, &other = handle == 1 ? k.out : k.in;
      auto a = end - k.at, b = other - k.at;
      double la = std::hypot(a.x(), a.y()), lb = std::hypot(b.x(), b.y());
      bool smooth = lb > 0 && la > 0 && (a.x() * b.x() + a.y() * b.y()) / la / lb < -.995;
      end += by;
      auto now = end - k.at;
      if (double l = std::hypot(now.x(), now.y()); smooth && !alone && l > .01)
        other = k.at - now * (lb / l);
    });
    path = joined(all, path.fillRule());
  }
}

// Makes the chosen point, or every point of the shape, round or sharp.
void PaintCanvas::bend(bool curved) {
  bool any = false;
  for (int i : selected) {
    if (doc.items[i].kind != VecItem::Path)
      continue;
    bool some = std::any_of(nodes.begin(), nodes.end(), [&](auto &n) { return n.first == i; });
    if (!some && !nodes.isEmpty())
      continue;
    any = true;
    auto &path = doc.items[i].path;
    auto all = strands(path);
    int number = 0;
    for (auto &s : all) {
      auto old = s.knots;
      auto n = old.size();
      for (qsizetype k = 0; k < n; ++k, ++number) {
        if (some && !nodes.contains({i, number}))
          continue;
        auto &knot = s.knots[k];
        knot.in = knot.out = knot.at;
        if (!curved || n < 2)
          continue;
        auto a = k ? old[k - 1].at : s.closed ? old[n - 1].at : knot.at;
        auto b = k + 1 < n ? old[k + 1].at : s.closed ? old[0].at : knot.at;
        auto way = b - a;
        double l = std::hypot(way.x(), way.y());
        if (l < 1e-6)
          continue;
        way /= l;
        // A third of the way to each neighbour, along the line between them.
        if (a != knot.at)
          knot.in = knot.at - way * QLineF(a, knot.at).length() / 3;
        if (b != knot.at)
          knot.out = knot.at + way * QLineF(b, knot.at).length() / 3;
      }
    }
    path = joined(all, path.fillRule());
  }
  if (!any) {
    QMessageBox::information(this, T("Reshape"), T("Select a shape first."));
    return;
  }
  emitChange();
  update();
}
// A click on the edge of the selected shape adds a point there.
bool PaintCanvas::addPoint(QPointF at) {
  double best = 6 / scale(), when = 0;
  int item = -1, strand = -1;
  qsizetype after = 0;
  QVector<Strand> all;
  for (int which : selected) {
  if (doc.items[which].kind != VecItem::Path)
    continue;
  all = strands(doc.items[which].path);
  for (int i = 0; i < all.size(); ++i) {
    auto &s = all[i];
    for (qsizetype k = 0; k + (s.closed ? 0 : 1) < s.knots.size(); ++k) {
      auto &a = s.knots[k], &b = s.knots[(k + 1) % s.knots.size()];
      for (int step = 1; step < 48; ++step) {
        double t = step / 48., u = 1 - t;
        auto q = u * u * u * a.at + 3 * u * u * t * a.out + 3 * u * t * t * b.in + t * t * t * b.at;
        if (double d = QLineF(q, at).length(); d < best) {
          best = d;
          when = t;
          strand = i;
          after = k;
          item = which;
        }
      }
    }
  }
  }
  if (strand < 0)
    return false;
  all = strands(doc.items[item].path);
  auto &s = all[strand];
  auto &a = s.knots[after], &b = s.knots[(after + 1) % s.knots.size()];
  Knot fresh{at, at, at, -1};
  if (a.out != a.at || b.in != b.at) {
    auto mix = [&](QPointF x, QPointF y) { return x + (y - x) * when; };
    auto ab = mix(a.at, a.out), bc = mix(a.out, b.in), cd = mix(b.in, b.at), abc = mix(ab, bc), bcd = mix(bc, cd);
    a.out = ab;
    b.in = cd;
    fresh = {abc, mix(abc, bcd), bcd, -1};
  }
  s.knots.insert(after + 1, fresh);
  int number = int(after) + 1;
  for (int i = 0; i < strand; ++i)
    number += int(all[i].knots.size());
  auto &path = doc.items[item].path;
  path = joined(all, path.fillRule());
  held = {item, number};
  nodes = {held};
  handle = 0;
  wasChosen = false;
  mode = Node;
  before = doc;
  changed = true;
  return true;
}
