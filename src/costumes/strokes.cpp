#include "costumes/strokes.h"
#include <QtCore>
#include <cmath>

// Least-squares fit of one Bezier curve (Schneider 1990). Says whether it stays close enough,
// and where it strays most.
static bool fitOne(const QPointF *pts, int n, QPointF t1, QPointF t2, double error, QPointF *p, int &split) {
  auto dot = [](QPointF a, QPointF b) { return QPointF::dotProduct(a, b); };
  auto a = pts[0], b = pts[n - 1];
  double far = QLineF(a, b).length();
  split = n / 2;
  p[0] = a;
  p[3] = b;
  if (n == 2) {
    p[1] = a + t1 * far / 3;
    p[2] = b + t2 * far / 3;
    return true;
  }
  QVector<double> u(n, 0);
  for (int i = 1; i < n; ++i)
    u[i] = u[i - 1] + QLineF(pts[i - 1], pts[i]).length();
  double length = u[n - 1];
  for (auto &x : u)
    x /= length;
  for (int round = 0; round < 8; ++round) {
    double c00 = 0, c01 = 0, c11 = 0, x0 = 0, x1 = 0;
    for (int i = 0; i < n; ++i) {
      double s = u[i], r = 1 - s, b0 = r * r * r, b1 = 3 * s * r * r, b2 = 3 * s * s * r, b3 = s * s * s;
      auto v1 = t1 * b1, v2 = t2 * b2, rest = pts[i] - a * (b0 + b1) - b * (b2 + b3);
      c00 += dot(v1, v1);
      c01 += dot(v1, v2);
      c11 += dot(v2, v2);
      x0 += dot(v1, rest);
      x1 += dot(v2, rest);
    }
    double det = c00 * c11 - c01 * c01;
    double l1 = std::fabs(det) > 1e-12 ? (x0 * c11 - x1 * c01) / det : 0, l2 = std::fabs(det) > 1e-12 ? (c00 * x1 - c01 * x0) / det : 0;
    if (l1 < far * 1e-3 || l2 < far * 1e-3 || l1 > length * 2 || l2 > length * 2)
      l1 = l2 = qMax(far, length * .5) / 3;
    p[1] = a + t1 * l1;
    p[2] = b + t2 * l2;
    double worst = 0;
    for (int i = 1; i + 1 < n; ++i) {
      double s = u[i], r = 1 - s;
      auto at = p[0] * (r * r * r) + p[1] * (3 * s * r * r) + p[2] * (3 * s * s * r) + p[3] * (s * s * s);
      auto off = at - pts[i];
      if (double d = dot(off, off); d > worst) {
        worst = d;
        split = i;
      }
      // One Newton step towards the nearest place on the curve.
      auto d1 = ((p[1] - p[0]) * (r * r) + (p[2] - p[1]) * (2 * s * r) + (p[3] - p[2]) * (s * s)) * 3;
      auto d2 = ((p[2] - p[1] * 2 + p[0]) * r + (p[3] - p[2] * 2 + p[1]) * s) * 6;
      if (double below = dot(d1, d1) + dot(off, d2); std::fabs(below) > 1e-12)
        u[i] = qBound(0., s - dot(off, d1) / below, 1.);
    }
    if (worst <= error * error)
      return true;
    if (worst > error * error * 36)
      break;
  }
  return false;
}
// As few curves as possible through the points. Directions are taken over the distance
// "reach", so that the steps of the mouse from pixel to pixel do not count as bends.
static void fitCurve(QPainterPath &out, const QPointF *pts, int n, QPointF t1, QPointF t2, double error, double reach = 0) {
  auto unit = [](QPointF v) { double l = std::hypot(v.x(), v.y()); return l > 0 ? v / l : v; };
  auto direction = [&](int i) { // from the point before to the point after
    int from = i - 1, to = i + 1;
    while (from > 0 && QLineF(pts[from], pts[i]).length() < reach)
      --from;
    while (to < n - 1 && QLineF(pts[to], pts[i]).length() < reach)
      ++to;
    auto d = pts[to] - pts[from];
    return unit(std::hypot(d.x(), d.y()) > 1e-9 ? d : pts[i] - pts[i - 1]);
  };
  struct Break {
    int at;
    QPointF along;
  };
  QVector<Break> breaks{{0, t1}, {n - 1, -t2}};
  QPointF p[4];
  int split = 0;
  for (qsizetype k = 0; k + 1 < breaks.size();) {
    auto a = breaks[k], b = breaks[k + 1];
    if (fitOne(pts + a.at, b.at - a.at + 1, a.along, -b.along, error, p, split))
      ++k;
    else
      breaks.insert(k + 1, {a.at + split, direction(a.at + split)});
  }
  // Splitting leaves points that are not needed in the end.
  for (bool again = true; again;) {
    again = false;
    for (qsizetype k = 1; k + 1 < breaks.size();) {
      auto a = breaks[k - 1], b = breaks[k + 1];
      if (fitOne(pts + a.at, b.at - a.at + 1, a.along, -b.along, error, p, split)) {
        breaks.removeAt(k);
        again = true;
      } else
        ++k;
    }
  }
  for (qsizetype k = 0; k + 1 < breaks.size(); ++k) {
    auto a = breaks[k], b = breaks[k + 1];
    fitOne(pts + a.at, b.at - a.at + 1, a.along, -b.along, error, p, split);
    out.cubicTo(p[1], p[2], p[3]);
  }
}
// A drawn line with few points: corners stay corners, straight stretches become straight.
QPainterPath curveThrough(const QVector<QPointF> &trail, double error) {
  QVector<QPointF> pts;
  for (auto p : trail)
    if (pts.isEmpty() || QLineF(pts.last(), p).length() > 1e-6)
      pts << p;
  QPainterPath out;
  if (pts.isEmpty())
    return out;
  out.moveTo(pts.first());
  int n = int(pts.size());
  if (n < 2)
    return out;
  auto unit = [](QPointF v) { double l = std::hypot(v.x(), v.y()); return l > 0 ? v / l : v; };
  auto away = [&](int i, int step, double reach, int end) { // the point that far along
    int k = i;
    while (k != end && QLineF(pts[k], pts[i]).length() < reach)
      k += step;
    return pts[k];
  };
  auto turn = [&](int i, double reach) {
    auto a = unit(pts[i] - away(i, -1, reach, 0)), b = unit(away(i, 1, reach, n - 1) - pts[i]);
    return std::acos(qBound(-1., QPointF::dotProduct(a, b), 1.));
  };
  double reach = error * 7;
  QVector<int> corners{0};
  for (int i = 1; i + 1 < n;) {
    if (turn(i, reach) < 1 || turn(i, reach / 2) < .7) {
      ++i;
      continue;
    }
    // The sharpest place of this bend.
    int best = i, k = i;
    double most = 0;
    for (; k + 1 < n && QLineF(pts[k], pts[i]).length() < reach; ++k)
      if (double t = turn(k, reach) + turn(k, reach / 2); t > most) {
        most = t;
        best = k;
      }
    if (QLineF(pts[best], pts.first()).length() > reach / 2 && QLineF(pts[best], pts.last()).length() > reach / 2)
      corners << best;
    i = qMax(k, i + 1);
  }
  corners << n - 1;
  for (int c = 0; c + 1 < corners.size(); ++c) {
    int from = corners[c], to = corners[c + 1];
    auto a = pts[from], b = pts[to], d = unit(b - a);
    double off = 0, along = 0;
    bool forward = QLineF(a, b).length() > error; // not when it comes back to where it began
    for (int i = from; i <= to; ++i) {
      auto v = pts[i] - a;
      double s = QPointF::dotProduct(v, d);
      off = qMax(off, std::fabs(v.x() * d.y() - v.y() * d.x()));
      forward = forward && s > along - error && s < QLineF(a, b).length() + error;
      along = qMax(along, s);
    }
    if (forward && off <= error * .75) {
      out.lineTo(b);
      continue;
    }
    // How far to look for the directions of the ends depends on the line. The best of a few.
    QPainterPath best;
    for (double r : {1.5, 3., 6.}) {
      QPainterPath one(a);
      fitCurve(one, pts.constData() + from, to - from + 1, unit(away(from, 1, r * error, to) - a), unit(away(to, -1, r * error, from) - b), error, r * error);
      if (best.isEmpty() || one.elementCount() < best.elementCount())
        best = one;
    }
    out.connectPath(best);
  }
  return out;
}

// The shape brush: makes a clean shape of a roughly drawn outline. An ellipse or a
// polygon if it is close to one, else a smooth outline that keeps its corners.
namespace {
using Points = QVector<QPointF>;
double apart(QPointF a, QPointF b) { return std::hypot(a.x() - b.x(), a.y() - b.y()); }
double dot(QPointF a, QPointF b) { return QPointF::dotProduct(a, b); }
QPointF unit(QPointF v) {
  double l = std::hypot(v.x(), v.y());
  return l > 0 ? v / l : v;
}
double toSide(QPointF p, QPointF a, QPointF b) {
  auto d = b - a;
  double n = dot(d, d);
  return apart(p, a + d * (n > 0 ? qBound(0., dot(p - a, d) / n, 1.) : 0));
}
double toRing(QPointF p, const Points &ring) {
  double best = 1e300;
  for (qsizetype i = 0; i < ring.size(); ++i)
    best = qMin(best, toSide(p, ring[i], ring[(i + 1) % ring.size()]));
  return best;
}
double areaOf(const Points &ring) {
  double sum = 0;
  for (qsizetype i = 0; i < ring.size(); ++i) {
    auto a = ring[i], b = ring[(i + 1) % ring.size()];
    sum += a.x() * b.y() - b.x() * a.y();
  }
  return std::fabs(sum) / 2;
}
bool crossesItself(const Points &ring) {
  auto side = [](QPointF a, QPointF b, QPointF c) { return (b.x() - a.x()) * (c.y() - a.y()) - (b.y() - a.y()) * (c.x() - a.x()); };
  auto n = ring.size();
  for (qsizetype i = 0; i < n; ++i)
    for (qsizetype j = i + 2; j < n; ++j) {
      if (!i && j == n - 1)
        continue;
      auto a = ring[i], b = ring[i + 1], c = ring[j], d = ring[(j + 1) % n];
      if (side(a, b, c) * side(a, b, d) < 0 && side(c, d, a) * side(c, d, b) < 0)
        return true;
    }
  return false;
}
// Points at even distances along the closed outline.
Points evenly(const Points &ring, int count) {
  double length = 0;
  for (qsizetype i = 0; i < ring.size(); ++i)
    length += apart(ring[i], ring[(i + 1) % ring.size()]);
  Points out;
  double passed = 0;
  for (qsizetype i = 0; i < ring.size() && out.size() < count; ++i) {
    auto a = ring[i], b = ring[(i + 1) % ring.size()];
    double l = apart(a, b);
    for (double at; out.size() < count && (at = length * double(out.size()) / count) < passed + l;)
      out << a + (b - a) * ((at - passed) / l);
    passed += l;
  }
  while (out.size() < count)
    out << ring.first();
  return out;
}
// The numbers of the points that matter (Douglas-Peucker), of a closed outline split at its farthest point.
QVector<int> thin(const Points &ring, double error) {
  int n = int(ring.size()), far = 1;
  for (int i = 2; i < n; ++i)
    if (apart(ring[0], ring[i]) > apart(ring[0], ring[far]))
      far = i;
  QSet<int> keep{0, far};
  QVector<QPair<int, int>> todo{{0, far}, {far, n}};
  while (!todo.isEmpty()) {
    auto [from, to] = todo.takeLast();
    double most = error;
    int at = -1;
    for (int i = from + 1; i < to; ++i)
      if (double d = toSide(ring[i], ring[from], ring[to % n]); d > most) {
        most = d;
        at = i;
      }
    if (at >= 0) {
      keep << at;
      todo << qMakePair(from, at) << qMakePair(at, to);
    }
  }
  auto out = keep.values();
  std::sort(out.begin(), out.end());
  return out;
}
Points corners(const Points &ring, double error, double flat) {
  Points out;
  for (int i : thin(ring, error))
    out << ring[i];
  for (bool again = true; again && out.size() > 3;) {
    again = false;
    for (qsizetype i = 0, n = out.size(); i < n; ++i)
      if (toSide(out[i], out[(i + n - 1) % n], out[(i + 1) % n]) < flat) {
        out.removeAt(i);
        again = true;
        break;
      }
  }
  return out;
}
double turnAt(const Points &ring, qsizetype i) { // cosine: 1 is straight on
  auto n = ring.size();
  return dot(unit(ring[i] - ring[(i + n - 1) % n]), unit(ring[(i + 1) % n] - ring[i]));
}
double strays(const Points &drawn, const Points &ring) {
  double worst = 0;
  for (auto p : drawn)
    worst = qMax(worst, toRing(p, ring));
  return worst;
}
// Whether the outline really turns where the polygon does, instead of being round there.
bool angular(const Points &drawn, const Points &ring, double size) {
  double length = 0;
  for (qsizetype i = 0; i < drawn.size(); ++i)
    length += apart(drawn[i], drawn[(i + 1) % drawn.size()]);
  int n = 240, reach = qBound(2, qRound(size * .05 / (length / n)), n / 8), sharp = 0;
  auto pts = evenly(drawn, n);
  auto turn = [](QPointF a, QPointF b) { return std::acos(qBound(-1., dot(unit(a), unit(b)), 1.)); };
  for (qsizetype i = 0; i < ring.size(); ++i) {
    int near = 0;
    for (int k = 1; k < n; ++k)
      if (apart(pts[k], ring[i]) < apart(pts[near], ring[i]))
        near = k;
    double most = 0;
    for (int k = near - reach; k <= near + reach; ++k) {
      auto at = [&](int j) { return pts[(j + 2 * n) % n]; };
      most = qMax(most, turn(at(k) - at(k - reach), at(k + reach) - at(k)));
    }
    auto m = ring.size();
    sharp += most > .7 * turn(ring[i] - ring[(i + m - 1) % m], ring[(i + 1) % m] - ring[i]);
  }
  return sharp >= ring.size() * .75;
}
double degrees(double angle) { return std::cos(angle * M_PI / 180); }
QPainterPath closed(const Points &ring) {
  QPainterPath out;
  out.addPolygon(ring);
  out.closeSubpath();
  return out;
}
// Polygons with many corners, such as stars.
Points manySided(const Points &drawn, double size) {
  auto ring = corners(drawn, size * .018, size * .012);
  if (ring.size() < 5 || ring.size() > 32)
    return {};
  int sharp = 0;
  for (qsizetype i = 0; i < ring.size(); ++i)
    sharp += turnAt(ring, i) < degrees(40);
  double ratio = areaOf(ring) / areaOf(drawn);
  if (double(sharp) / ring.size() < .6 || ratio <= .85 || ratio >= 1.15 || crossesItself(ring) || strays(drawn, ring) > size * .035 || !angular(drawn, ring, size))
    return {};
  return ring;
}
QPainterPath curved(const Points &drawn, double size, double zoom) {
  double length = 0;
  for (qsizetype i = 0; i < drawn.size(); ++i)
    length += apart(drawn[i], drawn[(i + 1) % drawn.size()]);
  int n = qBound(24, qCeil(length / qMax(1 / zoom, size / 350)), 1500);
  auto pts = evenly(drawn, n);
  auto rough = thin(pts, qMax(.7 / zoom, size * .008));
  Points ring;
  for (int i : rough)
    ring << pts[i];
  QVector<int> sharp;
  for (qsizetype i = 0; i < ring.size(); ++i)
    if (turnAt(ring, i) < degrees(55))
      sharp << rough[i];
  bool smooth = sharp.isEmpty();
  if (smooth)
    sharp << 0;
  auto fit = [&](double error) {
    QPainterPath out(pts[sharp[0]]);
    for (qsizetype c = 0; c < sharp.size(); ++c) {
      int from = sharp[c], to = c + 1 < sharp.size() ? sharp[c + 1] : sharp[0] + n;
      Points part;
      for (int i = from; i <= to; ++i)
        if (part.isEmpty() || apart(part.last(), pts[i % n]) > 1e-6)
          part << pts[i % n];
      if (part.size() < 2)
        continue;
      auto along = unit(pts[1] - pts[n - 1]);
      fitCurve(out, part.constData(), int(part.size()), smooth ? along : unit(part[1] - part[0]), smooth ? -along : unit(part[part.size() - 2] - part.last()), error);
    }
    out.closeSubpath();
    return out;
  };
  auto good = [&](const QPainterPath &path) {
    Points flat = path.toFillPolygon();
    if (flat.size() > 1 && apart(flat.first(), flat.last()) < 1e-9)
      flat.removeLast();
    double area = areaOf(drawn);
    return std::fabs(areaOf(flat) - area) / qMax(1., area) < .12 && !crossesItself(flat);
  };
  if (auto out = fit(qMax(1 / zoom, size * .013)); good(out))
    return out;
  if (auto out = fit(qMax(.7 / zoom, size * .006)); good(out))
    return out;
  return refit(closed(drawn).simplified(), qMin(.4, 1.2 / zoom)); // an outline that crosses itself
}
} // namespace
QPainterPath cleanShape(const Points &trail, double zoom) {
  Points drawn;
  for (auto p : trail)
    if (drawn.isEmpty() || apart(p, drawn.last()) > .3 / zoom)
      drawn << p;
  if (drawn.size() < 3)
    return {};
  auto box = QPolygonF(drawn).boundingRect();
  double size = std::hypot(box.width(), box.height());
  if (qMin(box.width(), box.height()) < 3 / zoom || size < 10 / zoom)
    return {};
  if (apart(drawn.first(), drawn.last()) < 2 / zoom)
    drawn.removeLast();
  if (drawn.size() < 3)
    return {};
  double area = areaOf(drawn);
  if (area < box.width() * box.height() * .08)
    return crossesItself(drawn) ? refit(closed(drawn).simplified(), qMin(.4, 1.2 / zoom)) : QPainterPath();
  // An ellipse, along the direction in which the points spread most.
  auto even = evenly(drawn, 80);
  QPointF middle;
  for (auto p : even)
    middle += p / double(even.size());
  double xx = 0, xy = 0, yy = 0;
  for (auto p : even) {
    auto d = p - middle;
    xx += d.x() * d.x();
    xy += d.x() * d.y();
    yy += d.y() * d.y();
  }
  double angle = std::atan2(2 * xy, xx - yy) / 2, wide = 0, high = 0, off = 0;
  QPointF along(std::cos(angle), std::sin(angle)), across(-along.y(), along.x());
  for (auto p : even) {
    wide = qMax(wide, std::fabs(dot(p - middle, along)));
    high = qMax(high, std::fabs(dot(p - middle, across)));
  }
  int straight = 0;
  for (qsizetype i = 0, n = even.size(); i < n; ++i) {
    auto d = even[i] - middle;
    off = qMax(off, wide > 0 && high > 0 ? std::fabs(std::hypot(dot(d, along) / wide, dot(d, across) / high) - 1) : 1e9);
    straight += dot(unit(even[i] - even[(i + n - 2) % n]), unit(even[(i + 2) % n] - even[i])) > degrees(2);
  }
  if (off < .1 || (off < .12 && straight < even.size() * .35)) {
    QPainterPath out;
    out.addEllipse(QPointF(), wide, high);
    QTransform t;
    t.translate(middle.x(), middle.y());
    t.rotateRadians(angle);
    return t.map(out);
  }
  Points found;
  auto rough = corners(drawn, size * .035, size * .035);
  if (rough.size() > 4 && rough.size() <= 12) {
    // Four sides whose corners were drawn round.
    auto four = rough;
    while (four.size() > 4) {
      qsizetype pick = -1;
      double least = size * .1;
      for (qsizetype i = 0, n = four.size(); i < n; ++i)
        if (double d = toSide(four[i], four[(i + n - 1) % n], four[(i + 1) % n]); turnAt(four, i) > degrees(55) && d < least) {
          least = d;
          pick = i;
        }
      if (pick < 0)
        break;
      four.removeAt(pick);
    }
    double ratio = areaOf(four) / area;
    if (four.size() == 4 && ratio > .65 && ratio < 1.35 && strays(drawn, four) < size * .1 && !crossesItself(four))
      found = four;
  }
  if (found.isEmpty() && rough.size() >= 3 && rough.size() <= 6)
    if (double ratio = areaOf(rough) / area; ratio > .78 && ratio < 1.22 && strays(drawn, rough) < size * .055 && angular(drawn, rough, size))
      found = rough;
  if (!found.isEmpty()) {
    // Not if a sharp corner would be lost.
    Points fine;
    for (int i : thin(drawn, size * .012))
      fine << drawn[i];
    for (qsizetype i = 0, n = fine.size(); i < n; ++i)
      if (qMin(apart(fine[i], fine[(i + n - 1) % n]), apart(fine[i], fine[(i + 1) % n])) > size * .025 && turnAt(fine, i) < degrees(50) && toRing(fine[i], found) > size * .025) {
        found.clear();
        break;
      }
  }
  if (found.isEmpty() || crossesItself(found))
    found = manySided(drawn, size);
  return found.isEmpty() ? curved(drawn, size, zoom) : closed(found);
}
// The same areas with as few points as possible, so that they are easy to reshape.
QPainterPath refit(const QPainterPath &path, double error) {
  QPainterPath out;
  auto unit = [](QPointF v) { return v / qMax(1e-9, std::hypot(v.x(), v.y())); };
  for (auto &poly : path.toSubpathPolygons(QTransform::fromScale(8, 8))) {
    QVector<QPointF> pts;
    for (auto q : poly)
      if (pts.isEmpty() || QLineF(pts.last(), q / 8).length() > .01)
        pts << q / 8;
    while (pts.size() > 1 && QLineF(pts.first(), pts.last()).length() < .01)
      pts.removeLast();
    if (pts.size() < 3)
      continue;
    // Straight sides need points in between, or the fit does not see them bulge.
    double around = 0;
    for (qsizetype i = 0; i < pts.size(); ++i)
      around += QLineF(pts[i], pts[(i + 1) % pts.size()]).length();
    QVector<QPointF> dense;
    for (qsizetype i = 0; i < pts.size(); ++i) {
      QLineF side(pts[i], pts[(i + 1) % pts.size()]);
      int parts = qMax(1, qCeil(side.length() / qMax(1., around / 3000)));
      for (int k = 0; k < parts; ++k)
        dense << side.pointAt(double(k) / parts);
    }
    pts = dense;
    int n = int(pts.size());
    QVector<int> corners;
    for (int i = 0; i < n; ++i)
      if (QPointF::dotProduct(unit(pts[i] - pts[(i + n - 1) % n]), unit(pts[(i + 1) % n] - pts[i])) < .8)
        corners << i;
    bool smooth = corners.isEmpty();
    if (smooth)
      corners << 0;
    out.moveTo(pts[corners[0]]);
    for (int c = 0; c < corners.size(); ++c) {
      int from = corners[c], to = c + 1 < corners.size() ? corners[c + 1] : corners[0] + n;
      QVector<QPointF> part;
      for (int i = from; i <= to; ++i)
        part << pts[i % n];
      auto along = unit(pts[1] - pts[n - 1]), d = unit(part.last() - part.first());
      double off = smooth ? 1 : 0;
      for (auto q : part)
        off = qMax(off, std::fabs((q.x() - part[0].x()) * d.y() - (q.y() - part[0].y()) * d.x()));
      if (off < .02 && !d.isNull())
        out.lineTo(part.last());
      else
        fitCurve(out, part.constData(), int(part.size()), smooth ? along : unit(part[1] - part[0]), smooth ? -along : unit(part[part.size() - 2] - part.last()), error);
    }
    out.closeSubpath();
  }
  out.setFillRule(Qt::OddEvenFill);
  return out;
}
