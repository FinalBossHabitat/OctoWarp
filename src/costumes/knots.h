#pragma once
#include <QPainterPath>
#include <QVector>

// The points of a path with their handles, for reshaping.
struct Knot {
  QPointF in, at, out;
  int index;
};
struct Strand {
  QVector<Knot> knots;
  bool closed = false;
  int twin = -1; // the last point of a closed line lies on its first
};
inline QVector<Strand> strands(const QPainterPath &p) {
  QVector<Strand> out;
  for (int k = 0; k < p.elementCount(); ++k) {
    QPointF e = p.elementAt(k);
    auto type = p.elementAt(k).type;
    if (type == QPainterPath::MoveToElement)
      out << Strand{{{e, e, e, k}}};
    else if (type == QPainterPath::LineToElement)
      out.last().knots << Knot{e, e, e, k};
    else {
      out.last().knots.last().out = e;
      QPointF at = p.elementAt(k + 2);
      out.last().knots << Knot{p.elementAt(k + 1), at, at, k + 2};
      k += 2;
    }
  }
  for (auto &s : out)
    if (s.knots.size() > 2 && QLineF(s.knots.first().at, s.knots.last().at).length() < .001) {
      auto end = s.knots.takeLast();
      s.knots.first().in = end.in;
      s.twin = end.index;
      s.closed = true;
    }
  return out;
}
inline QPainterPath joined(const QVector<Strand> &all, Qt::FillRule rule) {
  QPainterPath p;
  p.setFillRule(rule);
  for (auto &s : all) {
    p.moveTo(s.knots.first().at);
    auto to = [&](const Knot &a, const Knot &b) {
      if (a.out == a.at && b.in == b.at)
        p.lineTo(b.at);
      else
        p.cubicTo(a.out, b.in, b.at);
    };
    for (qsizetype k = 1; k < s.knots.size(); ++k)
      to(s.knots[k - 1], s.knots[k]);
    if (s.closed) {
      to(s.knots.last(), s.knots.first());
      p.closeSubpath();
    }
  }
  return p;
}
// Runs through all points; a point keeps its number when the path is rebuilt.
template <class F> void eachKnot(QVector<Strand> &all, const F &fn) {
  int n = 0;
  for (auto &s : all)
    for (auto &k : s.knots)
      fn(k, n++, s);
}
