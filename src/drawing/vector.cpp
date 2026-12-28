#include "drawing/vector.h"
#include "drawing/fonts.h"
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
  auto own = fonts.constFind(family);
  f.setFamilies(own != fonts.constEnd() ? *own : fontFamilies(family) + QStringList{"Noto Sans", "Segoe UI"});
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
