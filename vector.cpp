#include "vector.h"
#include <cmath>

// ---------------------------------------------------------------- items

QFont VecItem::font() const {
  static const QHash<QString, QStringList> fonts = {
      {"Sans Serif", {"Noto Sans", "Segoe UI", "Helvetica", "Arial"}},
      {"Serif", {"Noto Serif", "Source Serif Pro", "Times New Roman"}},
      {"Handwriting", {"Handlee", "Comic Neue", "Segoe Print", "Z003"}},
      {"Marker", {"Knewave", "Permanent Marker", "Noto Sans"}},
      {"Curly", {"Griffy", "Z003", "Noto Serif"}},
      {"Pixel", {"Grand9K Pixel", "Noto Sans Mono"}},
      {"Scratch", {"Scratch", "Noto Sans"}}};
  QFont f;
  f.setFamilies(fonts.value(family, {family}));
  f.setPixelSize(qMax(1, int(std::round(fontSize))));
  f.setBold(bold);
  f.setItalic(italic);
  return f;
}
QPainter::CompositionMode blendMode(const QString &css) {
  static const QHash<QString, QPainter::CompositionMode> modes = {
      {"multiply", QPainter::CompositionMode_Multiply},     {"darken", QPainter::CompositionMode_Darken},
      {"color-burn", QPainter::CompositionMode_ColorBurn},  {"screen", QPainter::CompositionMode_Screen},
      {"lighten", QPainter::CompositionMode_Lighten},       {"color-dodge", QPainter::CompositionMode_ColorDodge},
      {"overlay", QPainter::CompositionMode_Overlay},       {"soft-light", QPainter::CompositionMode_SoftLight},
      {"hard-light", QPainter::CompositionMode_HardLight},  {"difference", QPainter::CompositionMode_Difference},
      {"exclusion", QPainter::CompositionMode_Exclusion}};
  return modes.value(css, QPainter::CompositionMode_SourceOver);
}
QPainterPath VecItem::outline() const {
  if (kind == Path) {
    if (stroke.style() == Qt::NoPen || stroke.widthF() <= 0)
      return path;
    QPainterPathStroker s(stroke);
    s.setCurveThreshold(.1);
    auto edge = s.createStroke(path);
    return fill.style() == Qt::NoBrush ? edge : edge.united(path);
  }
  QPainterPath p;
  if (kind == Text) {
    double y = 0;
    QFontMetricsF fm(font());
    for (auto &line : text.split('\n')) {
      double w = fm.horizontalAdvance(line);
      p.addRect(QRectF(-w * align / 2, y - fm.ascent(), qMax(4., w), fm.height()));
      y += fontSize * 1.2;
    }
  } else
    p.addRect(rawBox);
  return matrix.map(p);
}
QRectF VecItem::bounds() const {
  auto r = kind == Path ? path.boundingRect() : outline().boundingRect();
  if (kind == Path && stroke.style() != Qt::NoPen) {
    double w = stroke.widthF() / 2;
    r.adjust(-w, -w, w, w);
  }
  return r;
}
void VecItem::transform(const QTransform &t) {
  if (kind != Path) {
    matrix = matrix * t;
    return;
  }
  path = t.map(path);
  double s = std::sqrt(std::fabs(t.determinant()));
  if (stroke.style() != Qt::NoPen)
    stroke.setWidthF(stroke.widthF() * s);
  // Gradients are kept in absolute coordinates.
  auto moved = [&](const QBrush &b) -> QBrush {
    if (!b.gradient())
      return b;
    if (b.gradient()->type() == QGradient::LinearGradient) {
      auto &l = static_cast<const QLinearGradient &>(*b.gradient());
      QLinearGradient n(t.map(l.start()), t.map(l.finalStop()));
      n.setStops(l.stops());
      return n;
    }
    if (b.gradient()->type() == QGradient::RadialGradient) {
      auto &r = static_cast<const QRadialGradient &>(*b.gradient());
      QRadialGradient n(t.map(r.center()), r.radius() * s, t.map(r.focalPoint()));
      n.setStops(r.stops());
      return n;
    }
    return b;
  };
  fill = moved(fill);
  if (stroke.style() != Qt::NoPen && stroke.brush().gradient())
    stroke.setBrush(moved(stroke.brush()));
}
void VecItem::paint(QPainter &p) const {
  p.save();
  p.setOpacity(p.opacity() * opacity);
  if (!blend.isEmpty())
    p.setCompositionMode(blendMode(blend));
  if (kind == Path) {
    p.setPen(stroke);
    p.setBrush(fill);
    p.drawPath(path);
  } else if (kind == Text) {
    p.setTransform(matrix, true);
    p.setFont(font());
    p.setPen(fill.color());
    double y = 0;
    for (auto &line : text.split('\n')) {
      p.drawText(QPointF(align ? -QFontMetricsF(font()).horizontalAdvance(line) * align / 2 : 0, y), line);
      y += fontSize * 1.2;
    }
  } else if (svg) {
    p.setTransform(matrix, true);
    svg->render(&p, rawBox);
  }
  p.restore();
}
QRectF VecDoc::bounds() const {
  QRectF r;
  for (auto &i : items)
    r = r.united(i.bounds());
  return r;
}
void VecDoc::paint(QPainter &p) const {
  if (std::any_of(items.begin(), items.end(), [](auto &i) { return !i.blend.isEmpty(); }) && p.device()) {
    // Shapes blend with each other, not with what is behind the costume.
    auto d = p.device();
    double r = d->devType() == QInternal::Widget ? d->devicePixelRatioF() : 1;
    QImage layer((QSizeF(d->width(), d->height()) * r).toSize(), QImage::Format_ARGB32_Premultiplied);
    layer.setDevicePixelRatio(r);
    layer.fill(Qt::transparent);
    QPainter q(&layer);
    q.setRenderHints(p.renderHints());
    q.setTransform(p.worldTransform());
    for (auto &i : items)
      i.paint(q);
    q.end();
    p.save();
    p.resetTransform();
    p.drawImage(0, 0, layer);
    p.restore();
    return;
  }
  for (auto &i : items)
    i.paint(p);
}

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
static QString num(double v) {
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
      out += 'M' + num(e.x) + ' ' + num(e.y);
      start = e;
    } else if (e.type == QPainterPath::LineToElement) {
      out += 'L' + num(e.x) + ' ' + num(e.y);
      open = true;
    } else {
      auto b = p.elementAt(i + 1), c = p.elementAt(i + 2);
      out += 'C' + num(e.x) + ' ' + num(e.y) + ' ' + num(b.x) + ' ' + num(b.y) + ' ' + num(c.x) + ' ' + num(c.y);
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

// ---------------------------------------------------------------- import

namespace {
struct Style {
  QString fill = "#000", stroke = "none";
  double fillOpacity = 1, strokeOpacity = 1, opacity = 1, width = 1, fontSize = 16;
  Qt::PenCapStyle cap = Qt::FlatCap;
  Qt::PenJoinStyle join = Qt::MiterJoin;
  bool evenOdd = false, bold = false, italic = false, hidden = false;
  QString family = "Sans Serif", color = "#000", blend;
  int align = 0;
  QTransform m;
  QVector<int> groups;
};
struct Gradient {
  bool radial = false, userSpace = false;
  double a[5] = {0, 0, 1, 0, 0};
  QGradientStops stops;
  QTransform m;
  QString href;
};
QColor cssColor(QString s, const QString &current) {
  s = s.trimmed();
  if (s == "currentColor")
    s = current;
  if (s.startsWith("rgb")) {
    auto parts = s.section('(', 1).section(')', 0, 0).split(',');
    auto v = [&](int i) {
      auto t = parts.value(i).trimmed();
      return t.endsWith('%') ? t.chopped(1).toDouble() / 100 : t.toDouble() / 255;
    };
    auto c = QColor::fromRgbF(float(qBound(0., v(0), 1.)), float(qBound(0., v(1), 1.)), float(qBound(0., v(2), 1.)));
    if (parts.size() > 3)
      c.setAlphaF(parts[3].trimmed().toFloat());
    return c;
  }
  if (s.startsWith('#') && s.size() == 9) // CSS keeps alpha last
    return QColor("#" + s.right(2) + s.mid(1, 6));
  return QColor(s);
}
QTransform parseTransform(const QString &s) {
  QTransform out;
  static const QRegularExpression re("(\\w+)\\s*\\(([^)]*)\\)"), sep("[\\s,]+");
  for (auto it = re.globalMatch(s); it.hasNext();) {
    auto m = it.next();
    QVector<double> v;
    for (auto &n : m.captured(2).split(sep, Qt::SkipEmptyParts))
      v << n.toDouble();
    auto f = m.captured(1);
    QTransform t;
    if (f == "matrix" && v.size() == 6)
      t = QTransform(v[0], v[1], v[2], v[3], v[4], v[5]);
    else if (f == "translate")
      t.translate(v.value(0), v.value(1));
    else if (f == "scale")
      t.scale(v.value(0, 1), v.value(1, v.value(0, 1)));
    else if (f == "rotate") {
      t.translate(v.value(1), v.value(2));
      t.rotate(v.value(0));
      t.translate(-v.value(1), -v.value(2));
    } else if (f == "skewX")
      t.shear(std::tan(v.value(0) * M_PI / 180), 0);
    else if (f == "skewY")
      t.shear(0, std::tan(v.value(0) * M_PI / 180));
    out = t * out;
  }
  return out;
}
double length(const QString &s, double fallback = 0) {
  static const QRegularExpression re("^\\s*([-+0-9.eE]+)");
  auto m = re.match(s);
  return m.hasMatch() ? m.captured(1).toDouble() : fallback;
}
struct Importer {
  QHash<QString, Gradient> gradients;
  QVector<VecItem> items;
  bool ok = true;

  static void apply(Style &s, const QHash<QString, QString> &a) {
    auto has = [&](const char *k) { return a.contains(QLatin1String(k)); };
    auto get = [&](const char *k) { return a.value(QLatin1String(k)).trimmed(); };
    if (has("color")) s.color = get("color");
    if (has("fill")) s.fill = get("fill");
    if (has("stroke")) s.stroke = get("stroke");
    if (has("fill-opacity")) s.fillOpacity = get("fill-opacity").toDouble();
    if (has("stroke-opacity")) s.strokeOpacity = get("stroke-opacity").toDouble();
    if (has("opacity")) s.opacity *= get("opacity").toDouble();
    if (has("stroke-width")) s.width = length(get("stroke-width"), 1);
    if (has("stroke-linecap"))
      s.cap = get("stroke-linecap") == "round" ? Qt::RoundCap : get("stroke-linecap") == "square" ? Qt::SquareCap : Qt::FlatCap;
    if (has("stroke-linejoin"))
      s.join = get("stroke-linejoin") == "round" ? Qt::RoundJoin : get("stroke-linejoin") == "bevel" ? Qt::BevelJoin : Qt::MiterJoin;
    if (has("fill-rule")) s.evenOdd = get("fill-rule") == "evenodd";
    if (has("font-size")) s.fontSize = length(get("font-size"), 16);
    if (has("font-family")) s.family = get("font-family").section(',', 0, 0).remove('"').remove('\'');
    if (has("font-weight")) s.bold = get("font-weight") == "bold" || get("font-weight").toInt() >= 600;
    if (has("font-style")) s.italic = get("font-style") == "italic";
    if (has("mix-blend-mode")) s.blend = get("mix-blend-mode") == "normal" ? QString() : get("mix-blend-mode");
    if (has("text-anchor")) s.align = get("text-anchor") == "middle" ? 1 : get("text-anchor") == "end" ? 2 : 0;
    if (has("display")) s.hidden |= get("display") == "none";
    if (has("visibility")) s.hidden = get("visibility") != "visible";
    if (has("transform")) s.m = parseTransform(get("transform")) * s.m;
  }
  static QHash<QString, QString> attributes(const QXmlStreamReader &x) {
    QHash<QString, QString> a;
    for (auto &at : x.attributes())
      a[at.name().toString()] = at.value().toString();
    for (auto &part : a.value("style").split(';', Qt::SkipEmptyParts))
      a[part.section(':', 0, 0).trimmed()] = part.section(':', 1).trimmed();
    return a;
  }
  QBrush brush(const QString &value, double opacity, const Style &s, const QPainterPath &path) {
    if (value == "none" || value.isEmpty() || value == "transparent")
      return Qt::NoBrush;
    if (value.startsWith("url(")) {
      auto id = value.section('#', 1).section(')', 0, 0).remove('"').remove('\'');
      if (!gradients.contains(id)) {
        ok = false;
        return Qt::NoBrush;
      }
      auto g = gradients[id];
      for (int guard = 0; g.stops.isEmpty() && gradients.contains(g.href) && guard < 5; ++guard) {
        auto base = gradients[g.href];
        g.stops = base.stops;
        g.href = base.href;
      }
      for (auto &st : g.stops)
        st.second.setAlphaF(float(st.second.alphaF() * opacity));
      auto t = g.m;
      if (!g.userSpace) {
        auto box = s.m.inverted().map(path).boundingRect();
        t = t * QTransform(box.width(), 0, 0, box.height(), box.x(), box.y());
      }
      t = t * s.m;
      if (g.radial) {
        QRadialGradient r(t.map(QPointF(g.a[0], g.a[1])), g.a[2] * std::sqrt(std::fabs(t.determinant())),
                          t.map(QPointF(g.a[3], g.a[4])));
        r.setStops(g.stops);
        return r;
      }
      QLinearGradient l(t.map(QPointF(g.a[0], g.a[1])), t.map(QPointF(g.a[2], g.a[3])));
      l.setStops(g.stops);
      return l;
    }
    auto c = cssColor(value, s.color);
    c.setAlphaF(float(c.alphaF() * opacity));
    return c.isValid() ? QBrush(c) : QBrush(Qt::NoBrush);
  }
  void add(QPainterPath path, const Style &s) {
    if (s.hidden || path.isEmpty())
      return;
    VecItem i;
    path = s.m.map(path);
    path.setFillRule(s.evenOdd ? Qt::OddEvenFill : Qt::WindingFill);
    i.path = path;
    i.fill = brush(s.fill, s.fillOpacity, s, path);
    auto line = brush(s.stroke, s.strokeOpacity, s, path);
    if (line.style() != Qt::NoBrush && s.width > 0)
      i.stroke = QPen(line, s.width * std::sqrt(std::fabs(s.m.determinant())), Qt::SolidLine, s.cap, s.join);
    i.opacity = s.opacity;
    i.groups = s.groups;
    i.blend = s.blend;
    if (i.fill.style() != Qt::NoBrush || i.stroke.style() != Qt::NoPen)
      items << i;
  }
  void collectGradients(const QByteArray &data) {
    QXmlStreamReader x(data);
    QString id;
    while (!x.atEnd()) {
      auto t = x.readNext();
      if (t == QXmlStreamReader::StartElement) {
        auto name = x.name();
        auto a = attributes(x);
        if (name == u"linearGradient" || name == u"radialGradient") {
          Gradient g;
          g.radial = name == u"radialGradient";
          g.userSpace = a["gradientUnits"] == "userSpaceOnUse";
          auto v = [&](const char *k, double def) {
            auto s = a.value(QLatin1String(k));
            return s.isEmpty() ? def : s.endsWith('%') ? s.chopped(1).toDouble() / 100 : length(s, def);
          };
          if (g.radial) {
            g.a[0] = v("cx", .5);
            g.a[1] = v("cy", .5);
            g.a[2] = v("r", .5);
            g.a[3] = v("fx", g.a[0]);
            g.a[4] = v("fy", g.a[1]);
          } else {
            g.a[0] = v("x1", 0);
            g.a[1] = v("y1", 0);
            g.a[2] = v("x2", 1);
            g.a[3] = v("y2", 0);
          }
          g.m = parseTransform(a["gradientTransform"]);
          g.href = a["href"].mid(1);
          id = a["id"];
          gradients[id] = g;
        } else if (name == u"stop" && !id.isEmpty()) {
          auto o = a["offset"];
          double at = o.endsWith('%') ? o.chopped(1).toDouble() / 100 : o.toDouble();
          auto c = cssColor(a.value("stop-color", "#000"), "#000");
          c.setAlphaF(float(c.alphaF() * a.value("stop-opacity", "1").toDouble()));
          gradients[id].stops << qMakePair(qBound(0., at, 1.), c);
        }
      }
    }
  }
  bool run(const QByteArray &data) {
    collectGradients(data);
    QXmlStreamReader x(data);
    QVector<Style> stack{Style{}};
    int group = 0, depthText = 0;
    VecItem text;
    while (!x.atEnd() && ok) {
      auto t = x.readNext();
      if (t == QXmlStreamReader::StartElement) {
        auto name = x.name().toString();
        if (name == "defs" || name == "metadata" || name == "title" || name == "desc" || name == "namedview") {
          x.skipCurrentElement();
          continue;
        }
        auto a = attributes(x);
        if (a.contains("mask") || a.contains("clip-path") || a.contains("filter") || a.contains("class") ||
            a.contains("stroke-dasharray")) {
          if (!a.value("mask", "none").contains("none") || !a.value("clip-path", "none").contains("none") ||
              !a.value("filter", "none").contains("none") || a.contains("class") ||
              (a.contains("stroke-dasharray") && a["stroke-dasharray"] != "none" && !a["stroke-dasharray"].isEmpty()))
            return false;
        }
        auto s = stack.last();
        apply(s, a);
        auto v = [&](const char *k) { return length(a.value(QLatin1String(k))); };
        if (name == "svg") {
          if (stack.size() > 1)
            return false;
        } else if (name == "g") {
          s.groups << ++group;
        } else if (name == "path")
          add(parsePathData(a["d"]), s);
        else if (name == "rect") {
          QPainterPath p;
          double rx = a.contains("rx") ? v("rx") : v("ry"), ry = a.contains("ry") ? v("ry") : rx;
          QRectF r(v("x"), v("y"), v("width"), v("height"));
          rx = qMin(rx, r.width() / 2);
          ry = qMin(ry, r.height() / 2);
          if (rx > 0 && ry > 0)
            p.addRoundedRect(r, rx, ry);
          else
            p.addRect(r);
          add(p, s);
        } else if (name == "circle" || name == "ellipse") {
          QPainterPath p;
          double rx = name == "circle" ? v("r") : v("rx"), ry = name == "circle" ? v("r") : v("ry");
          p.addEllipse(QPointF(v("cx"), v("cy")), rx, ry);
          add(p, s);
        } else if (name == "line") {
          QPainterPath p;
          p.moveTo(v("x1"), v("y1"));
          p.lineTo(v("x2"), v("y2"));
          s.fill = "none";
          add(p, s);
        } else if (name == "polygon" || name == "polyline")
          add(parsePathData("M" + a["points"] + (name == "polygon" ? "Z" : "")), s);
        else if (name == "text" || name == "tspan") {
          if (name == "text") {
            depthText = int(stack.size());
            text = {};
            text.kind = VecItem::Text;
            text.matrix = QTransform::fromTranslate(v("x"), v("y")) * s.m;
            text.groups = s.groups;
          } else if (!text.text.isEmpty())
            text.text += '\n';
          text.fill = brush(s.fill, s.fillOpacity, s, {});
          text.family = s.family;
          text.fontSize = s.fontSize;
          text.bold = s.bold;
          text.italic = s.italic;
          text.opacity = s.opacity;
          text.blend = s.blend;
          text.align = s.align;
        } else
          return false;
        stack << s;
      } else if (t == QXmlStreamReader::EndElement) {
        stack.removeLast();
        if (depthText && stack.size() == depthText) {
          depthText = 0;
          if (!text.text.trimmed().isEmpty() && text.fill.style() == Qt::SolidPattern)
            items << text;
          else if (!text.text.trimmed().isEmpty())
            return false;
        }
        if (stack.isEmpty())
          break;
      } else if (t == QXmlStreamReader::Characters && depthText) {
        auto s = x.text().toString();
        if (!s.trimmed().isEmpty())
          text.text += s;
      }
    }
    return ok && !x.hasError();
  }
};
QString colorName(QColor c) { return c.name(QColor::HexRgb); }
} // namespace

VecDoc VecDoc::parse(const QByteArray &data, QPointF center) {
  VecDoc doc;
  Importer in;
  if (in.run(data))
    doc.items = in.items;
  else {
    // Something the editor cannot take apart: keep it whole.
    VecItem i;
    i.kind = VecItem::Raw;
    i.raw = data;
    i.svg = std::make_shared<QSvgRenderer>(data);
    i.rawBox = i.svg->viewBoxF();
    if (i.svg->isValid())
      doc.items << i;
  }
  auto t = QTransform::fromTranslate(-center.x(), -center.y());
  for (auto &i : doc.items)
    i.transform(t);
  return doc;
}
QByteArray VecDoc::write(QPointF &center, int decimals) const {
  auto box = bounds();
  if (items.isEmpty() || box.isEmpty())
    box = QRectF(-1, -1, 2, 2);
  box.adjust(-.5, -.5, .5, .5);
  center = -box.topLeft();
  QString defs, body;
  int next = 0;
  auto paint = [&](const QBrush &b, const char *attr) {
    QString key = QLatin1String(attr);
    if (b.style() == Qt::NoBrush)
      return QString(" %1=\"none\"").arg(key);
    if (auto g = b.gradient()) {
      auto id = QString("g%1").arg(++next);
      QString stops;
      for (auto &s : g->stops())
        stops += QString("<stop offset=\"%1\" stop-color=\"%2\" stop-opacity=\"%3\"/>")
                     .arg(num(s.first), colorName(s.second), num(s.second.alphaF()));
      if (g->type() == QGradient::RadialGradient) {
        auto r = static_cast<const QRadialGradient *>(g);
        defs += QString("<radialGradient id=\"%1\" gradientUnits=\"userSpaceOnUse\" cx=\"%2\" cy=\"%3\" r=\"%4\" fx=\"%5\" fy=\"%6\">%7</radialGradient>")
                    .arg(id, num(r->center().x()), num(r->center().y()), num(r->radius()),
                         num(r->focalPoint().x()), num(r->focalPoint().y()), stops);
      } else {
        auto l = static_cast<const QLinearGradient *>(g);
        defs += QString("<linearGradient id=\"%1\" gradientUnits=\"userSpaceOnUse\" x1=\"%2\" y1=\"%3\" x2=\"%4\" y2=\"%5\">%6</linearGradient>")
                    .arg(id, num(l->start().x()), num(l->start().y()), num(l->finalStop().x()),
                         num(l->finalStop().y()), stops);
      }
      return QString(" %1=\"url(#%2)\"").arg(key, id);
    }
    auto c = b.color();
    QString out = QString(" %1=\"%2\"").arg(key, colorName(c));
    if (c.alpha() < 255)
      out += QString(" %1-opacity=\"%2\"").arg(key, num(c.alphaF()));
    return out;
  };
  auto matrix = [](const QTransform &m) {
    return QString("matrix(%1 %2 %3 %4 %5 %6)")
        .arg(m.m11(), 0, 'g', 8).arg(m.m12(), 0, 'g', 8).arg(m.m21(), 0, 'g', 8)
        .arg(m.m22(), 0, 'g', 8).arg(m.dx(), 0, 'g', 8).arg(m.dy(), 0, 'g', 8);
  };
  QVector<int> open;
  for (auto &i : items) {
    int same = 0;
    while (same < open.size() && same < i.groups.size() && open[same] == i.groups[same])
      ++same;
    while (open.size() > same) {
      body += "</g>";
      open.removeLast();
    }
    while (open.size() < i.groups.size()) {
      body += "<g>";
      open << i.groups[open.size()];
    }
    QString opacity = i.opacity < 1 ? QString(" opacity=\"%1\"").arg(num(i.opacity)) : QString();
    if (!i.blend.isEmpty()) {
      // Browsers read the style, the renderer of the stage the attribute.
      if (blendMode(i.blend) != QPainter::CompositionMode_SourceOver)
        opacity += " comp-op=\"" + i.blend + "\"";
      opacity += " style=\"mix-blend-mode:" + i.blend.toHtmlEscaped() + "\"";
    }
    if (i.kind == VecItem::Text && i.align)
      opacity += i.align == 1 ? " text-anchor=\"middle\"" : " text-anchor=\"end\"";
    if (i.kind == VecItem::Path) {
      body += "<path d=\"" + (decimals < 0 ? pathData(i.path) : shortPathData(i.path, decimals)) + "\"" + paint(i.fill, "fill");
      if (i.path.fillRule() == Qt::OddEvenFill)
        body += " fill-rule=\"evenodd\"";
      if (i.stroke.style() != Qt::NoPen)
        body += paint(i.stroke.brush(), "stroke") + QString(" stroke-width=\"%1\" stroke-linecap=\"%2\" stroke-linejoin=\"%3\"")
                    .arg(num(i.stroke.widthF()),
                         i.stroke.capStyle() == Qt::RoundCap ? "round" : i.stroke.capStyle() == Qt::SquareCap ? "square" : "butt",
                         i.stroke.joinStyle() == Qt::RoundJoin ? "round" : i.stroke.joinStyle() == Qt::BevelJoin ? "bevel" : "miter");
      body += opacity + "/>";
    } else if (i.kind == VecItem::Text) {
      body += QString("<text transform=\"%1\" font-family=\"%2\" font-size=\"%3\"%4%5%6%7 xml:space=\"preserve\">")
                  .arg(matrix(i.matrix), i.family.toHtmlEscaped(), num(i.fontSize), paint(i.fill, "fill"),
                       i.bold ? " font-weight=\"bold\"" : "", i.italic ? " font-style=\"italic\"" : "", opacity);
      auto lines = i.text.split('\n');
      if (lines.size() == 1)
        body += i.text.toHtmlEscaped();
      else
        for (int k = 0; k < lines.size(); ++k)
          body += QString("<tspan x=\"0\" y=\"%1\">%2</tspan>").arg(num(k * i.fontSize * 1.2)).arg(lines[k].toHtmlEscaped());
      body += "</text>";
    } else {
      // Unwrap the original <svg> so that its contents scale with the group.
      auto raw = QString::fromUtf8(i.raw);
      static const QRegularExpression start("<svg[^>]*>");
      auto m = start.match(raw);
      auto end = raw.lastIndexOf("</svg>");
      static const QRegularExpression ns("xmlns:\\w+=(\"[^\"]*\"|'[^']*')");
      QString spaces;
      for (auto it = ns.globalMatch(m.captured()); it.hasNext();)
        spaces += " " + it.next().captured();
      if (m.hasMatch() && end > 0)
        body += "<g transform=\"" + matrix(i.matrix) + "\"" + spaces + opacity + ">" +
                raw.mid(m.capturedEnd(), end - m.capturedEnd()) + "</g>";
    }
  }
  for (int k = 0; k < open.size(); ++k)
    body += "</g>";
  return QString("<svg version=\"1.1\" xmlns=\"http://www.w3.org/2000/svg\" xmlns:xlink=\"http://www.w3.org/1999/xlink\" "
                 "width=\"%1\" height=\"%2\" viewBox=\"0 0 %1 %2\">%3<g transform=\"translate(%4 %5)\">%6</g></svg>")
      .arg(num(box.width()), num(box.height()), defs.isEmpty() ? "" : "<defs>" + defs + "</defs>",
           num(center.x()), num(center.y()), body)
      .toUtf8();
}
QRectF svgBox(const QByteArray &data, const QSvgRenderer &loaded) {
  QXmlStreamReader x(data);
  if (!x.readNextStartElement() || x.attributes().hasAttribute("viewBox"))
    return loaded.viewBoxF();
  QRectF box;
  double widest = 0;
  for (auto &i : VecDoc::parse(data, {}).items) {
    box = box.united(i.kind == VecItem::Path ? i.path.boundingRect() : i.bounds());
    if (i.stroke.style() != Qt::NoPen)
      widest = qMax(widest, i.stroke.widthF());
  }
  if (box.isEmpty())
    return loaded.viewBoxF();
  // Scratch pads every side by half of the widest line.
  return box.adjusted(-widest / 2, -widest / 2, widest / 2, widest / 2);
}
