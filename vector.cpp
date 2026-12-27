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
  f.setFamilies(fonts.value(family, {family, "Noto Sans", "Segoe UI"}));
  f.setHintingPreference(QFont::PreferNoHinting);
  f.setPixelSize(qMax(1, int(std::round(fontSize))));
  f.setBold(bold);
  f.setItalic(italic);
  return f;
}
// Text is measured and drawn at one size and scaled, so that fractions of a
// pixel in its size count.
static constexpr int textUnit = 64;
static QFont unitFont(const VecItem &i) {
  auto f = i.font();
  f.setPixelSize(textUnit);
  return f;
}
double VecItem::advance(const QString &line) const { return QFontMetricsF(unitFont(*this)).horizontalAdvance(line) * fontSize / textUnit; }
QPainterPath VecItem::textPath() const {
  QPainterPath p;
  auto f = unitFont(*this);
  double k = fontSize / textUnit, y = 0;
  QFontMetricsF fm(f);
  for (auto &line : text.split('\n')) {
    p.addText(align ? -fm.horizontalAdvance(line) * align / 2 : 0, y / k, f, line);
    y += lineHeight();
  }
  p.setFillRule(Qt::WindingFill);
  return QTransform::fromScale(k, k).map(p);
}
QBrush movedBrush(const QBrush &b, const QTransform &t) {
  auto g = b.gradient();
  if (!g)
    return b;
  bool even = std::fabs(t.m11() * t.m21() + t.m12() * t.m22()) < 1e-6 * std::fabs(t.determinant()) + 1e-12 &&
              std::fabs(std::hypot(t.m11(), t.m12()) - std::hypot(t.m21(), t.m22())) < 1e-4 * std::hypot(t.m11(), t.m12());
  if (!even || !b.transform().isIdentity()) {
    QBrush out(b);
    out.setTransform(b.transform() * t);
    return out;
  }
  if (g->type() == QGradient::LinearGradient) {
    auto &l = static_cast<const QLinearGradient &>(*g);
    QLinearGradient n(t.map(l.start()), t.map(l.finalStop()));
    n.setStops(l.stops());
    n.setInterpolationMode(QGradient::ComponentInterpolation); // as browsers do
    n.setSpread(l.spread());
    return n;
  }
  if (g->type() == QGradient::RadialGradient) {
    auto &r = static_cast<const QRadialGradient &>(*g);
    QRadialGradient n(t.map(r.center()), r.radius() * std::sqrt(std::fabs(t.determinant())), t.map(r.focalPoint()));
    n.setStops(r.stops());
    n.setInterpolationMode(QGradient::ComponentInterpolation); // as browsers do
    n.setSpread(r.spread());
    return n;
  }
  return b;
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
    QFontMetricsF fm(unitFont(*this));
    double k = fontSize / textUnit;
    for (auto &line : text.split('\n')) {
      double w = fm.horizontalAdvance(line) * k;
      p.addRect(QRectF(-w * align / 2, y - fm.ascent() * k, qMax(4., w), fm.height() * k));
      y += lineHeight();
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
  return clip.isEmpty() ? r : r.intersected(clip.boundingRect());
}
void VecItem::transform(const QTransform &t) {
  clip = t.map(clip);
  // Gradients are kept in the coordinates of the drawing.
  fill = movedBrush(fill, t);
  if (stroke.style() != Qt::NoPen)
    stroke.setBrush(movedBrush(stroke.brush(), t));
  if (kind != Path) {
    matrix = matrix * t;
    return;
  }
  path = t.map(path);
  if (stroke.style() != Qt::NoPen)
    stroke.setWidthF(stroke.widthF() * std::sqrt(std::fabs(t.determinant())));
}
void VecItem::paint(QPainter &p) const {
  if (hidden)
    return;
  p.save();
  if (!clip.isEmpty())
    p.setClipPath(clip, Qt::IntersectClip);
  p.setOpacity(p.opacity() * opacity);
  if (!blend.isEmpty())
    p.setCompositionMode(blendMode(blend));
  if (kind == Path) {
    p.setPen(stroke);
    p.setBrush(fill);
    p.drawPath(path);
  } else if (kind == Text) {
    if (stroke.style() != Qt::NoPen || fill.gradient()) {
      auto pen = stroke;
      if (pen.style() != Qt::NoPen)
        pen.setWidthF(pen.widthF() * std::sqrt(std::fabs(matrix.determinant())));
      p.setPen(pen);
      p.setBrush(fill);
      p.drawPath(matrix.map(textPath()));
    } else {
      double k = fontSize / textUnit, y = 0;
      p.setTransform(matrix, true);
      p.scale(k, k);
      p.setFont(unitFont(*this));
      p.setPen(fill.color());
      for (auto &line : text.split('\n')) {
        p.drawText(QPointF(align ? -advance(line) / k * align / 2 : 0, y / k), line);
        y += lineHeight();
      }
    }
  } else if (!picture.isNull()) {
    p.setTransform(matrix, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, !raw.contains("pixelated"));
    // Shrinking a lot at once would leave out pixels, so that is done first.
    auto m = p.worldTransform();
    double ratio = p.device() ? p.device()->devicePixelRatioF() : 1;
    QSize fits(qCeil(rawBox.width() * std::hypot(m.m11(), m.m12()) * ratio), qCeil(rawBox.height() * std::hypot(m.m21(), m.m22()) * ratio));
    if (!fits.isEmpty() && p.testRenderHint(QPainter::SmoothPixmapTransform) && picture.width() > fits.width() * 1.5 && picture.height() > fits.height() * 1.5) {
      if (shown.size() != fits)
        shown = picture.scaled(fits, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
      p.drawImage(rawBox, shown);
    } else
      p.drawImage(rawBox, picture);
  } else if (svg) {
    p.setTransform(matrix, true);
    svg->render(&p, rawBox);
  }
  p.restore();
}
// The blend modes that QPainter does not know, as CSS defines them.
static bool blendsColors(const QString &mode) { return mode == "hue" || mode == "saturation" || mode == "color" || mode == "luminosity"; }
static void blendColors(QImage &below, const QImage &above, const QString &mode) {
  struct C {
    float r, g, b;
  };
  auto lum = [](C c) { return .3f * c.r + .59f * c.g + .11f * c.b; };
  auto sat = [](C c) { return qMax(c.r, qMax(c.g, c.b)) - qMin(c.r, qMin(c.g, c.b)); };
  auto setLum = [&](C c, float l) {
    float d = l - lum(c);
    c = {c.r + d, c.g + d, c.b + d};
    float now = lum(c), low = qMin(c.r, qMin(c.g, c.b)), high = qMax(c.r, qMax(c.g, c.b));
    auto fit = [&](float v) {
      if (low < 0 && now > low)
        v = now + (v - now) * now / (now - low);
      if (high > 1 && high > now)
        v = now + (v - now) * (1 - now) / (high - now);
      return v;
    };
    return C{fit(c.r), fit(c.g), fit(c.b)};
  };
  auto setSat = [](C c, float s) {
    float low = qMin(c.r, qMin(c.g, c.b)), span = qMax(c.r, qMax(c.g, c.b)) - low;
    return span <= 0 ? C{0, 0, 0} : C{(c.r - low) * s / span, (c.g - low) * s / span, (c.b - low) * s / span};
  };
  for (int y = 0; y < below.height(); ++y) {
    auto to = reinterpret_cast<QRgb *>(below.scanLine(y));
    auto from = reinterpret_cast<const QRgb *>(above.constScanLine(y));
    for (int x = 0; x < below.width(); ++x) {
      float as = qAlpha(from[x]) / 255.f, ab = qAlpha(to[x]) / 255.f;
      if (as <= 0)
        continue;
      C s{qRed(from[x]) / 255.f / as, qGreen(from[x]) / 255.f / as, qBlue(from[x]) / 255.f / as}, b{0, 0, 0}, m = s;
      if (ab > 0) {
        b = {qRed(to[x]) / 255.f / ab, qGreen(to[x]) / 255.f / ab, qBlue(to[x]) / 255.f / ab};
        m = mode == "hue" ? setLum(setSat(s, sat(b)), lum(b)) : mode == "saturation" ? setLum(setSat(b, sat(s)), lum(b)) : mode == "color" ? setLum(s, lum(b)) : setLum(b, lum(s));
      }
      auto mix = [&](float cs, float cb, float cm) { return qBound(0, qRound(255 * (as * (1 - ab) * cs + ab * (1 - as) * cb + as * ab * cm)), 255); };
      int a = qBound(0, qRound(255 * (as + ab - as * ab)), 255);
      to[x] = qRgba(qMin(a, mix(s.r, b.r, m.r)), qMin(a, mix(s.g, b.g, m.g)), qMin(a, mix(s.b, b.b, m.b)), a);
    }
  }
}
QRectF VecDoc::bounds() const {
  QRectF r;
  for (auto &i : items)
    if (!i.hidden)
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
    for (auto &i : items) {
      if (!blendsColors(i.blend)) {
        i.paint(q);
        continue;
      }
      QImage one(layer.size(), layer.format());
      one.setDevicePixelRatio(r);
      one.fill(Qt::transparent);
      QPainter o(&one);
      o.setRenderHints(p.renderHints());
      o.setTransform(p.worldTransform());
      i.paint(o);
      o.end();
      q.end();
      blendColors(layer, one, i.blend);
      q.begin(&layer);
      q.setRenderHints(p.renderHints());
      q.setTransform(p.worldTransform());
    }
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
  double fillOpacity = 1, strokeOpacity = 1, opacity = 1, width = 1, fontSize = 16, miter = 4;
  Qt::PenCapStyle cap = Qt::FlatCap;
  Qt::PenJoinStyle join = Qt::MiterJoin;
  bool evenOdd = false, bold = false, italic = false, hidden = false;
  QString family = "Sans Serif", color = "#000", blend;
  int align = 0;
  QTransform m;
  QString label;
  QVector<int> groups;
  QPainterPath clip;
};
struct Gradient {
  bool radial = false, userSpace = false;
  double a[5] = {0, 0, 1, 0, 0};
  QGradient::Spread spread = QGradient::PadSpread;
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
    if (has("stroke-miterlimit")) s.miter = get("stroke-miterlimit").toDouble();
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
      if (g.stops.isEmpty())
        return Qt::NoBrush;
      if (g.radial) {
        if (g.a[2] <= 0)
          return QBrush(g.stops.last().second);
        QRadialGradient r(QPointF(g.a[0], g.a[1]), g.a[2], QPointF(g.a[3], g.a[4]));
        r.setStops(g.stops);
        r.setInterpolationMode(QGradient::ComponentInterpolation); // as browsers do
        r.setSpread(g.spread);
        return movedBrush(r, t);
      }
      if (g.a[0] == g.a[2] && g.a[1] == g.a[3])
        return QBrush(g.stops.last().second);
      QLinearGradient l(QPointF(g.a[0], g.a[1]), QPointF(g.a[2], g.a[3]));
      l.setStops(g.stops);
      l.setInterpolationMode(QGradient::ComponentInterpolation); // as browsers do
      l.setSpread(g.spread);
      // A slanted line keeps its angle when it is stretched, unlike in SVG.
      return movedBrush(l, t);
    }
    auto c = cssColor(value, s.color);
    c.setAlphaF(float(c.alphaF() * opacity));
    return c.isValid() ? QBrush(c) : QBrush(Qt::NoBrush);
  }
  void add(QPainterPath path, const Style &s) {
    if (path.isEmpty())
      return;
    VecItem i;
    auto flat = path;
    path = s.m.map(path);
    path.setFillRule(s.evenOdd ? Qt::OddEvenFill : Qt::WindingFill);
    i.path = path;
    i.fill = brush(s.fill, s.fillOpacity, s, path);
    auto line = brush(s.stroke, s.strokeOpacity, s, path);
    double along = std::hypot(s.m.m11(), s.m.m12()), across = std::hypot(s.m.m21(), s.m.m22());
    bool lined = line.style() != Qt::NoBrush && s.width > 0,
         uneven = lined && (std::fabs(along - across) > .03 * qMax(along, across) || std::fabs(s.m.m11() * s.m.m21() + s.m.m12() * s.m.m22()) > .03 * along * across);
    if (lined) {
      i.stroke = QPen(line, s.width * std::sqrt(std::fabs(s.m.determinant())), Qt::SolidLine, s.cap, s.join);
      i.stroke.setMiterLimit(s.miter / 2);
    }
    i.opacity = s.opacity;
    i.groups = s.groups;
    i.hidden = s.hidden;
    i.label = s.label;
    i.blend = s.blend;
    if (uneven) {
      // A stretched line is not equally wide everywhere, so it becomes a shape.
      QPainterPathStroker st(QPen(Qt::black, s.width, Qt::SolidLine, s.cap, s.join));
      st.setMiterLimit(s.miter / 2);
      st.setCurveThreshold(.05);
      auto edge = i;
      edge.path = s.m.map(st.createStroke(flat));
      edge.path.setFillRule(Qt::WindingFill);
      edge.fill = line;
      edge.stroke = i.stroke = Qt::NoPen;
      if (i.fill.style() != Qt::NoBrush)
        items << i;
      items << edge;
      return;
    }
    if (i.fill.style() != Qt::NoBrush || i.stroke.style() != Qt::NoPen)
      items << i;
  }
  // A piece of text with one look, at a place of its own.
  struct Run {
    QString text;
    double x, y;
    Style s;
    bool starts; // names its own x
  };
  QVector<Run> runs;
  QHash<int, QString> groupNames;
  double penX = 0, penY = 0;
  bool preserve = false;
  static VecItem look(const Style &s) {
    VecItem i;
    i.kind = VecItem::Text;
    i.family = s.family;
    i.fontSize = s.fontSize;
    i.bold = s.bold;
    i.italic = s.italic;
    i.align = s.align;
    i.opacity = s.opacity;
    i.blend = s.blend;
    i.groups = s.groups;
    i.hidden = s.hidden;
    i.label = s.label;
    return i;
  }
  void place(const QHash<QString, QString> &a, const Style &s, bool first) {
    auto size = [&](const char *k) {
      auto v = a.value(QLatin1String(k)).trimmed();
      return v.endsWith("em") ? length(v) * s.fontSize : length(v);
    };
    if (first)
      penX = penY = 0;
    if (a.contains("x"))
      penX = size("x");
    if (a.contains("y"))
      penY = size("y");
    penX += size("dx");
    penY += size("dy");
    if (a.contains("x") || a.contains("y") || a.contains("dy") || first)
      runs << Run{{}, penX, penY, s, first || a.contains("x")};
  }
  void characters(QString t, const Style &s) {
    t.replace('\n', ' ').replace('\t', ' ').remove('\r');
    if (!preserve) {
      static const QRegularExpression many(" +");
      t.replace(many, " ");
      if ((runs.isEmpty() || runs.last().text.isEmpty() || runs.last().text.endsWith(' ')) && t.startsWith(' '))
        t.remove(0, 1);
    }
    if (t.isEmpty())
      return;
    auto alike = [](const Style &a, const Style &b) {
      return a.fill == b.fill && a.stroke == b.stroke && a.fontSize == b.fontSize && a.bold == b.bold && a.italic == b.italic && a.family == b.family && a.fillOpacity == b.fillOpacity;
    };
    if (runs.isEmpty() || (!runs.last().text.isEmpty() && !alike(runs.last().s, s)))
      runs << Run{{}, penX, penY, s, false};
    else if (runs.last().text.isEmpty())
      runs.last().s = s;
    runs.last().text += t;
    penX += look(s).advance(t);
  }
  void finishText() {
    auto all = std::exchange(runs, {});
    while (!all.isEmpty() && all.first().text.isEmpty())
      all.removeFirst();
    while (!all.isEmpty() && all.last().text.isEmpty())
      all.removeLast();
    if (all.isEmpty())
      return;
    auto &one = all.first();
    double step = all.size() > 1 ? all[1].y - one.y : 0;
    bool block = all.size() == 1 || step > 0;
    for (qsizetype i = 1; i < all.size() && block; ++i) {
      auto &r = all[i];
      block = r.starts && r.x == one.x && std::fabs(r.y - one.y - step * double(i)) < .01 &&
              (r.text.isEmpty() || (r.s.fill == one.s.fill && r.s.stroke == one.s.stroke && r.s.fontSize == one.s.fontSize && r.s.bold == one.s.bold &&
                                    r.s.italic == one.s.italic && r.s.family == one.s.family && r.s.width == one.s.width && r.s.align == one.s.align));
    }
    auto put = [&](const Run &r, const QString &text, int group) {
      if (text.trimmed().isEmpty())
        return;
      auto i = look(r.s);
      i.text = text;
      i.leading = block && all.size() > 1 ? step : 0;
      i.matrix = QTransform::fromTranslate(r.x, r.y) * r.s.m;
      if (group)
        i.groups << group;
      auto area = i.outline();
      i.fill = brush(r.s.fill, r.s.fillOpacity, r.s, area);
      auto line = brush(r.s.stroke, r.s.strokeOpacity, r.s, area);
      if (line.style() != Qt::NoBrush && r.s.width > 0) {
        i.stroke = QPen(line, r.s.width, Qt::SolidLine, r.s.cap, r.s.join);
        i.stroke.setMiterLimit(r.s.miter / 2);
      }
      if (i.fill.style() != Qt::NoBrush || i.stroke.style() != Qt::NoPen)
        items << i;
    };
    if (block) {
      QStringList lines;
      for (auto &r : all)
        lines << r.text;
      put(one, lines.join('\n'), 0);
    } else {
      int id = 1000000 + int(items.size());
      for (auto &r : all)
        put(r, r.text, id);
    }
  }
  bool addPicture(const QHash<QString, QString> &a, const Style &s) {
    auto url = a.value("href");
    auto comma = url.indexOf(',');
    if (!url.startsWith("data:") || comma < 0)
      return true; // files elsewhere are not loaded
    auto body = url.mid(comma + 1).toLatin1();
    auto data = url.left(comma).contains("base64") ? QByteArray::fromBase64(body) : QByteArray::fromPercentEncoding(body);
    VecItem i;
    static QCache<QByteArray, QImage> known(400000); // kilobytes
    auto key = QCryptographicHash::hash(data, QCryptographicHash::Md5);
    if (auto k = known.object(key))
      i.picture = *k;
    else {
      if (!i.picture.loadFromData(data))
        return false;
      known.insert(key, new QImage(i.picture), qMax<qsizetype>(1, i.picture.sizeInBytes() / 1024));
    }
    QSizeF size(i.picture.size());
    QRectF r(length(a.value("x")), length(a.value("y")), length(a.value("width"), size.width()), length(a.value("height"), size.height()));
    if (r.isEmpty())
      return true;
    if (!a.value("preserveAspectRatio").startsWith("none")) {
      auto fit = size.scaled(r.size(), Qt::KeepAspectRatio);
      r = QRectF(r.x() + (r.width() - fit.width()) / 2, r.y() + (r.height() - fit.height()) / 2, fit.width(), fit.height());
    }
    i.kind = VecItem::Raw;
    i.rawBox = r;
    i.matrix = s.m;
    i.opacity = s.opacity;
    i.blend = s.blend;
    i.groups = s.groups;
    i.hidden = s.hidden;
    i.label = s.label;
    bool dots = a.value("image-rendering") == "pixelated" || a.value("image-rendering") == "optimizeSpeed";
    i.raw = QString("<svg xmlns=\"http://www.w3.org/2000/svg\" xmlns:xlink=\"http://www.w3.org/1999/xlink\"><image x=\"%1\" y=\"%2\" width=\"%3\" height=\"%4\" preserveAspectRatio=\"none\"%5 xlink:href=\"%6\"/></svg>")
                .arg(num(r.x()), num(r.y()), num(r.width()), num(r.height()), dots ? " style=\"image-rendering:pixelated\"" : "", url.toHtmlEscaped())
                .toUtf8();
    items << i;
    return true;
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
          g.spread = a["spreadMethod"] == "reflect" ? QGradient::ReflectSpread : a["spreadMethod"] == "repeat" ? QGradient::RepeatSpread : QGradient::PadSpread;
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
  // Leaves out what a clip hides whole, and marks what it hides in part.
  void cut(qsizetype from, const QPainterPath &clip) {
    if (clip.isEmpty())
      return;
    auto edge = clip.boundingRect();
    for (auto k = from; k < items.size();) {
      auto &i = items[k];
      auto b = i.bounds();
      if (!b.intersects(edge) && !(b.width() * b.height() == 0 && edge.contains(b.center()))) {
        items.removeAt(k);
        continue;
      }
      if (!clip.contains(b))
        i.clip = clip;
      ++k;
    }
  }
  bool run(const QByteArray &data) {
    collectGradients(data);
    QXmlStreamReader x(data);
    QVector<Style> stack{Style{}};
    int group = 0, depthText = 0;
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
        auto before = items.size();
        if (a.contains("data-clip")) { // the edges of a drawing inside the drawing
          auto r = a["data-clip"].split(' ');
          QPainterPath edge;
          edge.addRect(r.value(0).toDouble(), r.value(1).toDouble(), r.value(2).toDouble(), r.value(3).toDouble());
          edge = s.m.map(edge);
          s.clip = s.clip.isEmpty() ? edge : s.clip.intersected(edge);
          if (s.clip.isEmpty())
            s.hidden = true;
        }
        s.label = a.value("data-name", a.value("id")).left(80);
        auto v = [&](const char *k) { return length(a.value(QLatin1String(k))); };
        if (name == "svg") {
          if (stack.size() > 1)
            return false;
        } else if (name == "g") {
          s.groups << ++group;
          if (!s.label.isEmpty())
            groupNames[group] = s.label;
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
          bool first = name == "text";
          if (first) {
            depthText = int(stack.size());
            runs.clear();
            preserve = a.value("space") == "preserve";
          } else if (!depthText)
            return false;
          place(a, s, first);
        } else if (name == "image") {
          if (!addPicture(a, s))
            return false;
        } else
          return false;
        cut(before, s.clip);
        stack << s;
      } else if (t == QXmlStreamReader::EndElement) {
        stack.removeLast();
        if (depthText && stack.size() == depthText) {
          depthText = 0;
          auto before = items.size();
          finishText();
          cut(before, stack.isEmpty() ? QPainterPath() : stack.last().clip);
        }
        if (stack.isEmpty())
          break;
      } else if (t == QXmlStreamReader::Characters && depthText) {
        characters(x.text().toString(), stack.last());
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
  if (in.run(readySvg(data))) {
    doc.items = in.items;
    doc.groupNames = in.groupNames;
  } else {
    // Something the editor cannot take apart: keep it whole.
    VecItem i;
    i.kind = VecItem::Raw;
    i.raw = data;
    i.svg = std::make_shared<QSvgRenderer>(readySvg(data));
    i.rawBox = i.svg->viewBoxF();
    if (i.svg->isValid())
      doc.items << i;
  }
  auto t = QTransform::fromTranslate(-center.x(), -center.y());
  for (auto &i : doc.items)
    i.transform(t);
  return doc;
}
static QString matrix(const QTransform &m) {
  return QString("matrix(%1 %2 %3 %4 %5 %6)")
      .arg(m.m11(), 0, 'g', 8).arg(m.m12(), 0, 'g', 8).arg(m.m21(), 0, 'g', 8)
      .arg(m.m22(), 0, 'g', 8).arg(m.dx(), 0, 'g', 8).arg(m.dy(), 0, 'g', 8);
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
      QString more = b.transform().isIdentity() ? QString() : " gradientTransform=\"" + matrix(b.transform()) + "\"";
      if (g->spread() != QGradient::PadSpread)
        more += g->spread() == QGradient::ReflectSpread ? " spreadMethod=\"reflect\"" : " spreadMethod=\"repeat\"";
      QString stops;
      for (auto &s : g->stops())
        stops += QString("<stop offset=\"%1\" stop-color=\"%2\" stop-opacity=\"%3\"/>")
                     .arg(num(s.first), colorName(s.second), num(s.second.alphaF()));
      if (g->type() == QGradient::RadialGradient) {
        auto r = static_cast<const QRadialGradient *>(g);
        defs += "<radialGradient" + more + QString(" id=\"%1\" gradientUnits=\"userSpaceOnUse\" cx=\"%2\" cy=\"%3\" r=\"%4\" fx=\"%5\" fy=\"%6\">%7</radialGradient>")
                    .arg(id, num(r->center().x()), num(r->center().y()), num(r->radius()),
                         num(r->focalPoint().x()), num(r->focalPoint().y()), stops);
      } else {
        auto l = static_cast<const QLinearGradient *>(g);
        defs += "<linearGradient" + more + QString(" id=\"%1\" gradientUnits=\"userSpaceOnUse\" x1=\"%2\" y1=\"%3\" x2=\"%4\" y2=\"%5\">%6</linearGradient>")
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
  auto outline = [&](const VecItem &i) {
    if (i.stroke.style() == Qt::NoPen)
      return QString();
    auto out = paint(i.stroke.brush(), "stroke") + QString(" stroke-width=\"%1\" stroke-linecap=\"%2\" stroke-linejoin=\"%3\"")
                    .arg(num(i.stroke.widthF()),
                         i.stroke.capStyle() == Qt::RoundCap ? "round" : i.stroke.capStyle() == Qt::SquareCap ? "square" : "butt",
                         i.stroke.joinStyle() == Qt::RoundJoin ? "round" : i.stroke.joinStyle() == Qt::BevelJoin ? "bevel" : "miter");
    if (i.stroke.joinStyle() == Qt::MiterJoin && std::fabs(i.stroke.miterLimit() - 2) > 1e-6)
      out += QString(" stroke-miterlimit=\"%1\"").arg(num(i.stroke.miterLimit() * 2));
    return out;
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
      open << i.groups[open.size()];
      auto name = groupNames.value(open.last());
      body += name.isEmpty() || decimals >= 0 ? QString("<g>") : "<g data-name=\"" + name.toHtmlEscaped() + "\">";
    }
    QString opacity = i.opacity < 1 ? QString(" opacity=\"%1\"").arg(num(i.opacity)) : QString();
    if (i.hidden)
      opacity += " display=\"none\"";
    if (!i.label.isEmpty() && decimals < 0)
      opacity += " data-name=\"" + i.label.toHtmlEscaped() + "\"";
    if (!i.blend.isEmpty()) {
      // Browsers read the style, the renderer of the stage the attribute.
      if (blendMode(i.blend) != QPainter::CompositionMode_SourceOver)
        opacity += " comp-op=\"" + i.blend + "\"";
      opacity += " style=\"mix-blend-mode:" + i.blend.toHtmlEscaped() + "\"";
    }
    if (i.kind == VecItem::Text && i.align)
      opacity += i.align == 1 ? " text-anchor=\"middle\"" : " text-anchor=\"end\"";
    if (!i.clip.isEmpty()) { // a drawing inside the drawing cuts at its edges
      auto r = i.clip.boundingRect();
      auto x = num(r.x()), y = num(r.y()), w = num(r.width()), h = num(r.height());
      body += "<svg x=\"" + x + "\" y=\"" + y + "\" width=\"" + w + "\" height=\"" + h + "\" viewBox=\"" + x + " " + y + " " + w + " " + h + "\">";
    }
    if (i.kind == VecItem::Path) {
      body += "<path d=\"" + (decimals < 0 ? pathData(i.path) : shortPathData(i.path, decimals)) + "\"" + paint(i.fill, "fill");
      if (i.path.fillRule() == Qt::OddEvenFill)
        body += " fill-rule=\"evenodd\"";
      body += outline(i) + opacity + "/>";
    } else if (i.kind == VecItem::Text) {
      body += QString("<text transform=\"%1\" font-family=\"%2\" font-size=\"%3\"%4%5%6%7 xml:space=\"preserve\">")
                  .arg(matrix(i.matrix), i.family.toHtmlEscaped(), num(i.fontSize), paint(i.fill, "fill"),
                       i.bold ? " font-weight=\"bold\"" : "", i.italic ? " font-style=\"italic\"" : "", outline(i) + opacity);
      auto lines = i.text.split('\n');
      if (lines.size() == 1)
        body += i.text.toHtmlEscaped();
      else
        for (int k = 0; k < lines.size(); ++k)
          body += QString("<tspan x=\"0\" y=\"%1\">%2</tspan>").arg(num(k * i.lineHeight())).arg(lines[k].toHtmlEscaped());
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
    if (!i.clip.isEmpty())
      body += "</svg>";
  }
  for (int k = 0; k < open.size(); ++k)
    body += "</g>";
  return QString("<svg version=\"1.1\" xmlns=\"http://www.w3.org/2000/svg\" xmlns:xlink=\"http://www.w3.org/1999/xlink\" "
                 "width=\"%1\" height=\"%2\" viewBox=\"0 0 %1 %2\">%3<g transform=\"translate(%4 %5)\">%6</g></svg>")
      .arg(num(box.width()), num(box.height()), defs.isEmpty() ? "" : "<defs>" + defs + "</defs>",
           num(center.x()), num(center.y()), body)
      .toUtf8();
}
// The renderer knows masks but no clip paths. A white shape masks the same way.
static QByteArray clipsToMasks(const QByteArray &svg) {
  auto text = QString::fromUtf8(svg);
  static const QRegularExpression whole("<clipPath\\b((?:[^>\"']|\"[^\"]*\"|'[^']*')*?)(?:/>|>(.*?)</clipPath\\s*>)", QRegularExpression::DotMatchesEverythingOption),
      item("([\\w:-]+)\\s*=\\s*(?:\"([^\"]*)\"|'([^']*)')"), use("<use\\b((?:[^>\"']|\"[^\"]*\"|'[^']*')*?)(?:/>|>\\s*</use\\s*>)"),
      paint("\\s(?:fill|stroke|opacity|fill-opacity|stroke-opacity|stroke-width|fill-rule|style)\\s*=\\s*(?:\"[^\"]*\"|'[^']*')");
  auto read = [](const QString &s) {
    QHash<QString, QString> a;
    for (auto k = item.globalMatch(s); k.hasNext();) {
      auto one = k.next();
      a[one.captured(1)] = one.captured(2) + one.captured(3);
    }
    return a;
  };
  QSet<QString> ids;
  QString out;
  qsizetype last = 0;
  for (auto it = whole.globalMatch(text); it.hasNext();) {
    auto m = it.next();
    auto a = read(m.captured(1));
    auto shapes = m.captured(2);
    for (auto u = use.match(shapes); u.hasMatch(); u = use.match(shapes)) { // shapes from elsewhere
      auto b = read(u.captured(1));
      auto id = QRegularExpression::escape(b.value("href", b["xlink:href"]).mid(1));
      auto from = QRegularExpression("<(?!use\\b)\\w+\\b(?:[^>\"']|\"[^\"]*\"|'[^']*')*?\\sid\\s*=\\s*[\"']" + id + "[\"'](?:[^>\"']|\"[^\"]*\"|'[^']*')*?/>").match(text).captured();
      auto place = b["transform"] + QString(" translate(%1 %2)").arg(num(length(b["x"])), num(length(b["y"])));
      shapes = shapes.left(u.capturedStart()) + "<g transform=\"" + place + "\">" + from + "</g>" + shapes.mid(u.capturedEnd());
    }
    shapes.replace(paint, "");
    shapes.replace("clip-rule", "fill-rule");
    auto body = "<g fill=\"#fff\" stroke=\"none\"" + (a["transform"].isEmpty() ? QString() : " transform=\"" + a["transform"] + "\"") +
                (a["clip-path"].isEmpty() ? QString() : " clip-path=\"" + a["clip-path"] + "\"") + ">" + shapes + "</g>";
    QRectF box;
    for (auto &i : VecDoc::parse(("<svg xmlns=\"http://www.w3.org/2000/svg\">" + body.section('>', 0, 0).remove(QRegularExpression(" clip-path=\"[^\"]*\"")) + ">" + shapes + "</g></svg>").toUtf8(), {}).items)
      box = box.united(i.bounds());
    bool part = a["clipPathUnits"] == "objectBoundingBox";
    double edge = part ? .001 : 1;
    box.adjust(-edge, -edge, edge, edge);
    ids << a["id"];
    out += QStringView(text).mid(last, m.capturedStart() - last);
    out += "<mask id=\"" + a["id"] + "\" maskUnits=\"" + (part ? "objectBoundingBox" : "userSpaceOnUse") + "\" maskContentUnits=\"" + (part ? "objectBoundingBox" : "userSpaceOnUse") +
           QString("\" x=\"%1\" y=\"%2\" width=\"%3\" height=\"%4\">").arg(num(box.x()), num(box.y()), num(box.width()), num(box.height())) + body + "</mask>";
    last = m.capturedEnd();
  }
  out += QStringView(text).mid(last);
  static const QRegularExpression link("\\sclip-path\\s*=\\s*[\"']\\s*url\\(\\s*['\"]?#([^)'\"]+)['\"]?\\s*\\)\\s*[\"']"),
      css("\\sstyle\\s*=\\s*\"([^\"]*?)clip-path\\s*:\\s*url\\(\\s*'?#([^)']+)'?\\s*\\)\\s*;?([^\"]*)\"");
  out.replace(css, " clip-path=\"url(#\\2)\" style=\"\\1\\3\"");
  text.clear();
  last = 0;
  for (auto it = link.globalMatch(out); it.hasNext();) {
    auto m = it.next();
    text += QStringView(out).mid(last, m.capturedStart() - last);
    text += ids.contains(m.captured(1)) ? " mask=\"url(#" + m.captured(1) + ")\"" : QString();
    last = m.capturedEnd();
  }
  return (text + QStringView(out).mid(last)).toUtf8();
}
QByteArray readySvg(const QByteArray &svg) {
  if (svg.contains("<clipPath"))
    return readySvg(clipsToMasks(svg));
  bool nested = svg.indexOf("<svg", svg.indexOf("<svg") + 4) > 0, blends = svg.contains("mix-blend-mode") && !svg.contains("comp-op");
  static const QByteArray plain = "mix-blend-mode: normal";
  if (blends && svg.count("mix-blend-mode") == svg.count(plain))
    blends = false;
  if (!nested && !blends)
    return svg;
  auto text = QString::fromUtf8(svg);
  if (blends) {
    static const QRegularExpression css("style=\"([^\"]*mix-blend-mode:\\s*([a-z-]+)[^\"]*)\"");
    text.replace(css, "comp-op=\"\\2\" style=\"\\1\"");
  }
  if (!nested)
    return text.toUtf8();
  static const QRegularExpression tag("<(/?)svg\\b((?:[^>\"']|\"[^\"]*\"|'[^']*')*?)(/?)>"),
      item("([\\w:-]+)\\s*=\\s*(?:\"([^\"]*)\"|'([^']*)')");
  QString out;
  qsizetype last = 0;
  int depth = 0;
  for (auto it = tag.globalMatch(text); it.hasNext();) {
    auto m = it.next();
    bool close = !m.captured(1).isEmpty(), empty = !m.captured(3).isEmpty();
    if (close)
      --depth;
    if (depth > 0) {
      out += QStringView(text).mid(last, m.capturedStart() - last);
      last = m.capturedEnd();
      if (close)
        out += "</g>";
      else {
        QHash<QString, QString> a;
        QString keep;
        static const QSet<QString> own{"x", "y", "width", "height", "viewBox", "preserveAspectRatio", "version", "overflow", "enable-background"};
        for (auto k = item.globalMatch(m.captured(2)); k.hasNext();) {
          auto one = k.next();
          auto name = one.captured(1);
          a[name] = one.captured(2) + one.captured(3);
          if (!own.contains(name) && name != "xmlns" && name != "id")
            keep += " " + one.captured();
        }
        QTransform t;
        QRectF seen(length(a["x"]), length(a["y"]), a["width"].endsWith('%') ? 0 : length(a["width"]), a["height"].endsWith('%') ? 0 : length(a["height"]));
        t.translate(length(a["x"]), length(a["y"]));
        auto box = a["viewBox"].simplified().replace(',', ' ').split(' ', Qt::SkipEmptyParts);
        if (box.size() == 4 && box[2].toDouble() > 0 && box[3].toDouble() > 0) {
          double bw = box[2].toDouble(), bh = box[3].toDouble();
          double w = a["width"].endsWith('%') ? bw : length(a["width"], bw), h = a["height"].endsWith('%') ? bh : length(a["height"], bh);
          double sx = w / bw, sy = h / bh;
          auto how = a["preserveAspectRatio"];
          if (!how.startsWith("none")) {
            double k = how.contains("slice") ? qMax(sx, sy) : qMin(sx, sy);
            double ax = how.contains("xMin") ? 0 : how.contains("xMax") ? 1 : .5, ay = how.contains("YMin") ? 0 : how.contains("YMax") ? 1 : .5;
            t.translate((w - bw * k) * ax, (h - bh * k) * ay);
            sx = sy = k;
          }
          t.scale(sx, sy);
          t.translate(-box[0].toDouble(), -box[1].toDouble());
        }
        if (!seen.isEmpty() && t.isInvertible() && a["overflow"] != "visible" && a["overflow"] != "auto" && !a["style"].contains("overflow")) {
          seen = t.inverted().mapRect(seen);
          keep += QString(" data-clip=\"%1 %2 %3 %4\"").arg(num(seen.x()), num(seen.y()), num(seen.width()), num(seen.height()));
        }
        out += QString("<g transform=\"matrix(%1 %2 %3 %4 %5 %6)\"").arg(num(t.m11()), num(t.m12()), num(t.m21()), num(t.m22()), num(t.dx()), num(t.dy())) + keep + (empty ? "/>" : ">");
      }
    }
    if (!close && !empty)
      ++depth;
  }
  out += QStringView(text).mid(last);
  return out.toUtf8();
}
SvgArt SvgArt::load(const QByteArray &data) {
  SvgArt a;
  auto r = std::make_shared<QSvgRenderer>();
  r->setAspectRatioMode(Qt::KeepAspectRatio);
  if (!r->load(readySvg(data)))
    return a;
  a.valid = true;
  a.box = svgBox(data, *r);
  a.doc = VecDoc::parse(data, {});
  bool whole = std::all_of(a.doc.items.begin(), a.doc.items.end(), [](const VecItem &i) { return i.kind != VecItem::Raw || !i.picture.isNull(); });
  if (!whole) {
    r->setViewBox(a.box);
    a.svg = r;
    a.doc = {};
  }
  return a;
}
void SvgArt::render(QPainter &p, const QRectF &target) const {
  if (!valid || box.isEmpty())
    return;
  if (svg) {
    svg->render(&p, target);
    return;
  }
  auto fit = box.size().scaled(target.size(), Qt::KeepAspectRatio);
  p.save();
  p.translate(target.center() - QPointF(fit.width(), fit.height()) / 2);
  p.scale(fit.width() / box.width(), fit.height() / box.height());
  p.translate(-box.topLeft());
  doc.paint(p);
  p.restore();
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
