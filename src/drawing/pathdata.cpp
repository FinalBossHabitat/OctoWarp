#include "drawing/vector.h"
#include <cmath>

// ---------------------------------------------------------------- path data

static void arcTo(QPainterPath &p, double rx, double ry, double turn, bool large,
                  bool sweep, QPointF to) {
  auto from = p.currentPosition();
  rx = std::fabs(rx);
  ry = std::fabs(ry);
  if (rx == 0 || ry == 0 || from == to) {
    p.lineTo(to);
    return;
  }
  double a = turn * M_PI / 180, c = std::cos(a), s = std::sin(a);
  double dx = (from.x() - to.x()) / 2, dy = (from.y() - to.y()) / 2;
  double x = c * dx + s * dy, y = -s * dx + c * dy;
  double fit = x * x / (rx * rx) + y * y / (ry * ry);
  if (fit > 1) {
    rx *= std::sqrt(fit);
    ry *= std::sqrt(fit);
  }
  double num = rx * rx * ry * ry - rx * rx * y * y - ry * ry * x * x;
  double k = std::sqrt(qMax(0., num / (rx * rx * y * y + ry * ry * x * x)));
  if (large == sweep)
    k = -k;
  double cx = k * rx * y / ry, cy = -k * ry * x / rx;
  double t1 = std::atan2((y - cy) / ry, (x - cx) / rx);
  double t2 = std::atan2((-y - cy) / ry, (-x - cx) / rx);
  double d = t2 - t1;
  if (sweep && d < 0)
    d += 2 * M_PI;
  if (!sweep && d > 0)
    d -= 2 * M_PI;
  QPointF mid((from.x() + to.x()) / 2 + c * cx - s * cy, (from.y() + to.y()) / 2 + s * cx + c * cy);
  int n = qMax(1, int(std::ceil(std::fabs(d) / (M_PI / 2) - 1e-6)));
  double step = d / n, h = 4. / 3 * std::tan(step / 4);
  auto at = [&](double ux, double uy) {
    return mid + QPointF(c * rx * ux - s * ry * uy, s * rx * ux + c * ry * uy);
  };
  for (int i = 0; i < n; ++i) {
    double u = t1 + i * step, v = u + step;
    p.cubicTo(at(std::cos(u) - h * std::sin(u), std::sin(u) + h * std::cos(u)),
              at(std::cos(v) + h * std::sin(v), std::sin(v) - h * std::cos(v)),
              i == n - 1 ? to : at(std::cos(v), std::sin(v)));
  }
}
QPainterPath parsePathData(const QString &d) {
  QPainterPath p;
  qsizetype i = 0;
  auto skip = [&] {
    while (i < d.size() && (d[i].isSpace() || d[i] == ','))
      ++i;
  };
  auto number = [&](bool &ok) {
    skip();
    auto start = i;
    if (i < d.size() && (d[i] == '-' || d[i] == '+'))
      ++i;
    bool dot = false;
    while (i < d.size()) {
      if (d[i].isDigit())
        ++i;
      else if (d[i] == '.' && !dot) {
        dot = true;
        ++i;
      } else if ((d[i] == 'e' || d[i] == 'E') && i + 1 < d.size() && i > start) {
        ++i;
        if (d[i] == '-' || d[i] == '+')
          ++i;
        dot = true;
      } else
        break;
    }
    double v = QStringView(d).mid(start, i - start).toDouble(&ok);
    return v;
  };
  auto flag = [&] {
    skip();
    return i < d.size() && d[i++] == '1';
  };
  QChar cmd;
  QPointF cur, start, control;
  QChar last;
  while (true) {
    skip();
    if (i >= d.size())
      break;
    if (d[i].isLetter())
      cmd = d[i++];
    else if (cmd.isNull() || cmd.toLower() == 'z')
      break;
    bool rel = cmd.isLower(), ok = true;
    auto up = cmd.toUpper().toLatin1();
    auto point = [&] {
      bool a, b;
      double x = number(a), y = number(b);
      ok = ok && a && b;
      return QPointF(x, y) + (rel ? cur : QPointF());
    };
    if (up == 'Z') {
      p.closeSubpath();
      cur = start;
    } else if (up == 'M') {
      auto q = point();
      if (!ok) break;
      p.moveTo(q);
      cur = start = q;
      cmd = rel ? 'l' : 'L';
    } else if (up == 'L') {
      auto q = point();
      if (!ok) break;
      p.lineTo(cur = q);
    } else if (up == 'H' || up == 'V') {
      double v = number(ok);
      if (!ok) break;
      if (up == 'H')
        cur.setX(v + (rel ? cur.x() : 0));
      else
        cur.setY(v + (rel ? cur.y() : 0));
      p.lineTo(cur);
    } else if (up == 'C') {
      auto a = point(), b = point(), q = point();
      if (!ok) break;
      p.cubicTo(a, b, q);
      control = b;
      cur = q;
    } else if (up == 'S') {
      auto a = QString("CS").contains(last.toUpper()) ? 2 * cur - control : cur;
      auto b = point(), q = point();
      if (!ok) break;
      p.cubicTo(a, b, q);
      control = b;
      cur = q;
    } else if (up == 'Q' || up == 'T') {
      auto a = up == 'Q' ? point() : QString("QT").contains(last.toUpper()) ? 2 * cur - control : cur;
      auto q = point();
      if (!ok) break;
      p.quadTo(a, q);
      control = a;
      cur = q;
    } else if (up == 'A') {
      bool a, b, c;
      double rx = number(a), ry = number(b), turn = number(c);
      bool large = flag(), sweep = flag();
      auto q = point();
      if (!(ok && a && b && c)) break;
      arcTo(p, rx, ry, turn, large, sweep, q);
      cur = q;
    } else
      break;
    last = QChar(up);
  }
  return p;
}
QString svgNumber(double v) {
  auto s = QString::number(v, 'f', 3);
  while (s.endsWith('0'))
    s.chop(1);
  if (s.endsWith('.'))
    s.chop(1);
  return s == "-0" ? "0" : s;
}
QString pathData(const QPainterPath &p) {
  QString out;
  QPointF start, cur;
  bool open = false;
  auto close = [&] {
    if (open && cur == start)
      out += 'Z';
    open = false;
  };
  for (int i = 0; i < p.elementCount(); ++i) {
    auto e = p.elementAt(i);
    if (e.type == QPainterPath::MoveToElement) {
      close();
      out += 'M' + svgNumber(e.x) + ' ' + svgNumber(e.y);
      start = e;
    } else if (e.type == QPainterPath::LineToElement) {
      out += 'L' + svgNumber(e.x) + ' ' + svgNumber(e.y);
      open = true;
    } else {
      auto b = p.elementAt(i + 1), c = p.elementAt(i + 2);
      out += 'C' + svgNumber(e.x) + ' ' + svgNumber(e.y) + ' ' + svgNumber(b.x) + ' ' + svgNumber(b.y) + ' ' + svgNumber(c.x) + ' ' + svgNumber(c.y);
      i += 2;
      e = c;
      open = true;
    }
    cur = e;
  }
  close();
  return out;
}

QString shortPathData(const QPainterPath &p, int decimals) {
  // Positions are kept as whole steps, so rounding errors do not add up.
  double unit = std::pow(10, decimals);
  auto step = [&](double v) { return qint64(std::llround(v * unit)); };
  QString out;
  QChar last;
  auto put = [&](QChar command, std::initializer_list<qint64> values) {
    // A line follows a move without its own letter.
    if (command != last && !(command == 'l' && last == 'm'))
      out += command;
    bool first = command != last && !(command == 'l' && last == 'm');
    last = command;
    for (auto v : values) {
      auto s = QString::number(double(v) / unit, 'f', decimals);
      if (s.contains('.')) {
        while (s.endsWith('0'))
          s.chop(1);
        if (s.endsWith('.'))
          s.chop(1);
      }
      if (s == "-0")
        s = "0";
      if (s.startsWith("0."))
        s.remove(0, 1);
      else if (s.startsWith("-0."))
        s.remove(1, 1);
      if (!first && s[0] != '-')
        out += ' ';
      first = false;
      out += s;
    }
  };
  qint64 x = 0, y = 0, sx = 0, sy = 0;
  bool open = false;
  auto close = [&] {
    if (open && x == sx && y == sy) {
      out += 'z';
      last = 'z';
    }
    open = false;
  };
  for (int i = 0; i < p.elementCount(); ++i) {
    auto e = p.elementAt(i);
    auto nx = step(e.x), ny = step(e.y);
    if (e.type == QPainterPath::MoveToElement) {
      close();
      last = {};
      put('m', {nx - x, ny - y}); // at the start this counts from 0, 0
      sx = nx;
      sy = ny;
    } else if (e.type == QPainterPath::LineToElement) {
      if (nx == x && ny == y) {
        open = true;
        continue;
      }
      if (ny == y)
        put('h', {nx - x});
      else if (nx == x)
        put('v', {ny - y});
      else
        put('l', {nx - x, ny - y});
      open = true;
    } else {
      auto b = p.elementAt(i + 1), c = p.elementAt(i + 2);
      auto ex = step(c.x), ey = step(c.y);
      put('c', {nx - x, ny - y, step(b.x) - x, step(b.y) - y, ex - x, ey - y});
      i += 2;
      nx = ex;
      ny = ey;
      open = true;
    }
    x = nx;
    y = ny;
  }
  close();
  return out;
}
