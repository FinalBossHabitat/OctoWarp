#include "runtime/vm.h"
#include "drawing/fonts.h"
#include <QPainterPath>
#include <QTextLayout>
#include <QtConcurrent>
#include <cmath>

// Looks that go beyond Scratch: text costumes, blending, clipping and per-pixel
// effects. The effects reproduce the formulas of the Sprite VFX extension (MIT)
// and the text layout that of the Animated Text extension, so projects made
// with those look the same.

// ---------------------------------------------------------------- text

static QColor cssColor(const QString &s) {
  // CSS puts the alpha last, Qt puts it first.
  if (s.startsWith('#') && s.size() == 9)
    return QColor('#' + s.right(2) + s.mid(1, 6));
  QColor c(s.trimmed());
  return c.isValid() ? c : QColor(Qt::black);
}
static QFont cssFont(const QString &list) {
  static const QHash<QString, QStringList> own = {
      {"Handwriting", {"Handlee", "Comic Neue", "Segoe Print"}}, {"Marker", {"Knewave", "Permanent Marker"}},
      {"Curly", {"Griffy"}}, {"Pixel", {"Grand9K Pixel", "Silkscreen", "Press Start 2P"}},
      {"Scratch", {"Scratch"}}};
  QStringList names;
  for (auto name : list.split(',')) {
    name = name.trimmed().remove('"').remove('\'');
    if (name.compare("sans serif", Qt::CaseInsensitive) == 0 || name.compare("sans-serif", Qt::CaseInsensitive) == 0)
      names << "Noto Sans" << "Segoe UI" << "sans-serif";
    else if (name.compare("serif", Qt::CaseInsensitive) == 0)
      names << "Noto Serif" << "Times New Roman" << "serif";
    else if (own.contains(name))
      names << name << own.value(name);
    else
      names << fontFamilies(name);
  }
  names << "sans-serif";
  QFont f;
  f.setFamilies(names);
  f.setPixelSize(100);
  f.setHintingPreference(QFont::PreferNoHinting);
  return f;
}
static constexpr double baseSize = 24;
void TextLook::layout(double now, double scaleX) {
  double part = anim == Zoom ? qBound(0., (now - start) / zoom, 1.) : 1;
  double font100 = baseSize * part / 100;
  double wrap = width / qMax(1e-4, std::fabs(scaleX));
  auto key = QString("%1\n%2\n%3\n%4\n").arg(wrap).arg(part).arg(outline).arg(anim == Shake ? now : 0) + font + '\n' + text;
  if (key == laidOut)
    return;
  bool same = laidOut.section('\n', 0, 2) == key.section('\n', 0, 2) && laidOut.section('\n', 4) == key.section('\n', 4);
  laidOut = key;
  double line = baseSize * 8 / 7, margin = baseSize / 7;
  if (!same) {
    lines.clear();
    ++serial;
    auto f = cssFont(font);
    QFontMetricsF metrics(f);
    auto add = [&](QString s) {
      while (!s.isEmpty() && s.back().isSpace())
        s.chop(1);
      Line l;
      if (!s.isEmpty() && part > 0) {
        QPainterPath path;
        path.addText(0, 0, f, s);
        l.path = QTransform::fromScale(font100, font100).map(path);
        l.width = metrics.horizontalAdvance(s) * font100;
      }
      lines << l;
    };
    for (auto &para : text.split('\n')) {
      if (para.isEmpty() || part <= 0) {
        add(para);
        continue;
      }
      QTextLayout t(para, f);
      QTextOption o;
      o.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
      t.setTextOption(o);
      t.beginLayout();
      for (;;) {
        auto l = t.createLine();
        if (!l.isValid())
          break;
        l.setLineWidth(qMax(1., wrap / font100));
        add(para.mid(l.textStart(), l.textLength()));
      }
      t.endLayout();
    }
  }
  size = {wrap + 2 * outline, double(lines.size()) * line + 2 * margin + 2 * outline};
  center = {size.width() / 2, baseSize * part * .9 + margin + outline};
  if (anim == Shake) {
    double reach = qMax(0., force / 20);
    auto off = [&] { return (QRandomGenerator::global()->generateDouble() * 2 - 1) * reach; };
    center += QPointF(off(), off());
  }
}
const QImage &TextLook::render(double now, double scale, bool whole) {
  double turn = anim == Rainbow ? (now - start) / 1000 : 0;
  auto key = QString("%1|%2|%3|%4|%5|%6|%7").arg(serial).arg(scale).arg(whole).arg(align).arg(turn).arg(color, outlineColor);
  if (key == drawn)
    return image;
  drawn = key;
  double line = baseSize * 8 / 7, margin = baseSize / 7, wrap = size.width() - 2 * outline;
  QRectF box;
  QVector<QPointF> at;
  for (int i = 0; i < lines.size(); ++i) {
    auto &l = lines[i];
    double x = align == 0 ? 0 : align == 2 ? (wrap - l.width) / 2 : wrap - l.width;
    at << QPointF(x + outline, outline + margin + i * line + baseSize);
    if (!l.path.isEmpty())
      box |= l.path.boundingRect().translated(at.last());
  }
  double edge = outline / 2 + 1;
  box = whole ? QRectF(QPointF(), size) : box.adjusted(-edge, -edge, edge, edge) & QRectF(QPointF(), size);
  offset = box.topLeft();
  QSize px(int(std::ceil(box.width() * scale)), int(std::ceil(box.height() * scale)));
  if (px.isEmpty() || px.width() > 8192 || px.height() > 8192) {
    image = {};
    return image;
  }
  image = QImage(px, QImage::Format_ARGB32_Premultiplied);
  image.fill(Qt::transparent);
  QPainter p(&image);
  p.setRenderHint(QPainter::Antialiasing);
  p.scale(scale, scale);
  p.translate(-offset);
  for (int i = 0; i < lines.size(); ++i) {
    p.save();
    p.translate(at[i]);
    if (outline > 0)
      p.strokePath(lines[i].path, QPen(cssColor(outlineColor), outline, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    QBrush fill(cssColor(color));
    if (anim == Rainbow) {
      QLinearGradient g(0, 0, qMax(1., lines[i].width), 0);
      for (int k = 0; k < 20; ++k) {
        double hue = k / 20. - turn;
        g.setColorAt(k / 20., QColor::fromHsvF(float(hue - std::floor(hue)), 1, 1));
      }
      fill = g;
    }
    p.fillPath(lines[i].path, fill);
    p.restore();
  }
  return image;
}

// ---------------------------------------------------------------- effects

const QStringList &Vfx::effects() {
  static const QStringList n = {"blur", "motionBlur", "glow", "outline", "chromatic", "wave", "ripple", "heat", "glitch",
                                "scrollX", "scrollY", "saturation", "contrast", "invert", "posterize", "tint", "noise",
                                "dissolve", "polar", "fluid", "gradientMap", "ringMask", "brush", "lighting", "rimLight",
                                "vfxBrightness"};
  return n;
}
const QStringList &Vfx::params() {
  static const QStringList n = {"glowSize", "motionAngle", "waveFrequency", "speed", "dissolveGrain", "spiral", "flowX",
                                "flowY", "fluidScale", "holeSize", "maskSoftness", "maskTail", "brushStretch",
                                "gradientSource", "gradientSteps", "lightAngle", "lightFalloff", "rimSize"};
  return n;
}
const QStringList &Vfx::inks() {
  static const QStringList n = {"glow", "outline", "tint", "dissolveEdge", "gradientDark", "gradientMid", "gradientBright", "light", "rimLight"};
  return n;
}
int Vfx::find(const QStringList &names, const QString &name) {
  if (int i = int(names.indexOf(name)); i >= 0)
    return i;
  auto plain = name.toLower().remove(' ').remove('_').remove('-');
  for (int i = 0; i < names.size(); ++i)
    if (names[i].toLower() == plain)
      return i;
  return -1;
}
void Vfx::reset() {
  std::fill(fx, fx + FxEnd, 0.);
  static const double p[ParamEnd] = {16, 90, 3, 100, 8, 0, 0, 0, 4, 0, 8, 0, 6, 0, 0, 0, 65, 5};
  std::copy(p, p + ParamEnd, param);
  static const QRgb c[InkEnd] = {0xffffd43b, 0xff000000, 0xffff4040, 0xffff8a1f, 0xff1b1030, 0xffff7a1a, 0xfffff3b0, 0xfffff0c2, 0xfffff0c2};
  std::copy(c, c + InkEnd, ink);
  flow[0] = flow[1] = 0;
  ++serial;
}
void Vfx::set(int i, double v) {
  static const double top[FxEnd] = {64, 128, 400, 32, 64, 500, 500, 500, 100, INFINITY, INFINITY, 500, 500, 100, 100, 100, 100,
                                    100, 100, 100, 100, 100, 100, 100, 100, 100};
  double low = i == Chroma ? -64 : i == Wave || i == Ripple ? -500 : i == ScrollX || i == ScrollY ? -INFINITY
             : i == Saturation || i == Contrast || i == Bright ? -100 : 0;
  fx[i] = qBound(low, std::isfinite(v) ? v : 0, top[i]);
  ++serial;
}
void Vfx::setParam(int i, double v) {
  static const double low[ParamEnd] = {0, -INFINITY, 0, -1000, .5, -20, -1000, -1000, .5, 0, 0, 0, 1, 0, 0, -360, 0, 0};
  static const double top[ParamEnd] = {64, INFINITY, 50, 1000, 100, 20, 1000, 1000, 40, 95, 50, 100, 50, 2, 32, 360, 100, 32};
  param[i] = qBound(low[i], std::isfinite(v) ? v : 0, top[i]);
  ++serial;
}
bool Vfx::any() const {
  return param[FlowX] != 0 || param[FlowY] != 0 || std::any_of(fx, fx + FxEnd, [](double v) { return v != 0; });
}
bool Vfx::moving() const {
  return fx[Wave] != 0 || fx[Ripple] != 0 || fx[Heat] != 0 || fx[Glitch] > 0 || fx[Noise] > 0 || fx[Fluid] > 0 ||
         param[FlowX] != 0 || param[FlowY] != 0;
}
void Vfx::advance(double s) {
  if (!moving())
    return;
  time = std::fmod(time + s * param[Speed] / 100, 1000);
  for (int i : {0, 1}) {
    flow[i] += s * param[FlowX + i] / 100;
    flow[i] -= std::floor(flow[i]);
  }
  ++serial;
}
double Vfx::pad() const {
  double p = qMax(qMax(fx[Blur], fx[Motion] / 2), qMax(std::fabs(fx[Chroma]), fx[Outline]));
  if (fx[Glow] > 0)
    p = qMax(p, param[GlowSize]);
  return p > 0 ? p + 2 : 0;
}
namespace {
struct Rgba {
  float r = 0, g = 0, b = 0, a = 0;
  Rgba operator+(Rgba o) const { return {r + o.r, g + o.g, b + o.b, a + o.a}; }
  Rgba operator*(float k) const { return {r * k, g * k, b * k, a * k}; }
};
Rgba rgba(QRgb c) { return Rgba{float(qRed(c)), float(qGreen(c)), float(qBlue(c)), float(qAlpha(c))} * (1 / 255.f); }
float fract(float v) { return v - std::floor(v); }
float mix(float a, float b, float k) { return a + (b - a) * k; }
float unit(float v) { return std::clamp(v, 0.f, 1.f); }
float smoothstep(float a, float b, float x) {
  float t = unit((x - a) / (b - a));
  return t * t * (3 - 2 * t);
}
float grain(float x, float y) {
  x = fract(x * .1031f);
  y = fract(y * .1030f);
  float d = x * (y + 33.33f) + y * (x + 33.33f);
  x += d;
  y += d;
  return fract((x + y) * x);
}
float noise(float x, float y) {
  float ix = std::floor(x), iy = std::floor(y), fx = x - ix, fy = y - iy;
  float u = fx * fx * (3 - 2 * fx), v = fy * fy * (3 - 2 * fy);
  return mix(mix(grain(ix, iy), grain(ix + 1, iy), u), mix(grain(ix, iy + 1), grain(ix + 1, iy + 1), u), v);
}
float cloud(float x, float y) {
  return (noise(x, y) + .5f * noise(x * 2.1f + 3.1f, y * 2.1f + 7.7f) + .25f * noise(x * 4.3f + 8.4f, y * 4.3f + 1.9f)) / 1.75f;
}
constexpr float turnF = 6.2831853f;
} // namespace
QImage Vfx::apply(const QImage &src, QSizeF size, double res) const {
  double room = pad();
  QSize px(qMax(1, int(std::ceil((size.width() + 2 * room) * res))), qMax(1, int(std::ceil((size.height() + 2 * room) * res))));
  QImage out(px, QImage::Format_ARGB32_Premultiplied);
  if (out.isNull() || src.isNull())
    return src;
  const float w = float(size.width()), h = float(size.height());
  const int sw = src.width(), sh = src.height();
  const auto *bits = reinterpret_cast<const QRgb *>(src.constBits());
  const auto stride = src.bytesPerLine() / 4;
  auto f = [&](int i) { return float(fx[i]); };
  auto q = [&](int i) { return float(param[i]); };
  Rgba color[InkEnd];
  for (int i = 0; i < InkEnd; ++i)
    color[i] = rgba(ink[i]);
  const float t = std::fmod(float(time), turnF), sx = 1 / qMax(1.f, w), sy = 1 / qMax(1.f, h);
  const float scrollX = fract(-(f(ScrollX) / 100 + float(flow[0]))), scrollY = fract(f(ScrollY) / 100 + float(flow[1]));
  const bool scrolls = fx[ScrollX] != 0 || fx[ScrollY] != 0 || param[FlowX] != 0 || param[FlowY] != 0;
  const bool polar = fx[Polar] > 0, masked = fx[Ring] > 0;
  const float seed = fx[Noise] > 0 ? float(serial % 997) * .1f : 0;
  struct Offset {
    float x, y, w;
  };
  auto disc = [](int n) {
    std::vector<Offset> o;
    for (int i = 0; i < n; ++i) {
      float r = std::sqrt((float(i) + .5f) / float(n)), a = (float(i) + .5f) * 2.39996323f;
      o.push_back({std::cos(a) * r, std::sin(a) * r, r});
    }
    return o;
  };
  const auto blurDisc = disc(24), glowDisc = disc(20);
  std::vector<Offset> ring;
  for (int i = 0; i < 24; ++i) {
    float a = i < 16 ? float(i) * .39269908f : float(i - 16) * .78539816f + .39269908f, r = i < 16 ? 1 : .5f;
    ring.push_back({std::cos(a) * r, std::sin(a) * r, 0});
  }
  auto pixel = [&](int x, int y) { return x < 0 || y < 0 || x >= sw || y >= sh ? 0u : bits[y * stride + x]; };
  auto near = [&](float u, float v) {
    return u < 0 || v < 0 || u > 1 || v > 1 ? Rgba{} : rgba(pixel(int(u * float(sw)), int(v * float(sh))));
  };
  auto tex = [&](float u, float v) {
    if (u < 0 || v < 0 || u > 1 || v > 1)
      return Rgba{};
    float x = u * float(sw) - .5f, y = v * float(sh) - .5f;
    int ix = int(std::floor(x)), iy = int(std::floor(y));
    float ax = x - float(ix), ay = y - float(iy);
    // Edges repeat, as textures do.
    int x0 = std::clamp(ix, 0, sw - 1), x1 = std::clamp(ix + 1, 0, sw - 1), y0 = std::clamp(iy, 0, sh - 1), y1 = std::clamp(iy + 1, 0, sh - 1);
    return (rgba(pixel(x0, y0)) * (1 - ax) + rgba(pixel(x1, y0)) * ax) * (1 - ay) +
           (rgba(pixel(x0, y1)) * (1 - ax) + rgba(pixel(x1, y1)) * ax) * ay;
  };
  const float moveX = std::sin(q(MotionAngle) * float(M_PI) / 180) * sx * f(Motion), moveY = -std::cos(q(MotionAngle) * float(M_PI) / 180) * sy * f(Motion);
  auto base = [&](float u, float v) {
    Rgba blurred, moved;
    if (fx[Blur] > 0) {
      blurred = near(u, v);
      float sum = 1;
      for (auto &o : blurDisc) {
        float k = std::exp(-2 * o.w * o.w);
        blurred = blurred + near(u + o.x * f(Blur) * sx, v + o.y * f(Blur) * sy) * k;
        sum += k;
      }
      blurred = blurred * (1 / sum);
    }
    if (fx[Motion] > 0) {
      for (int i = 0; i < 15; ++i)
        moved = moved + near(u + moveX * (float(i) / 14 - .5f), v + moveY * (float(i) / 14 - .5f));
      moved = moved * (1 / 15.f);
    }
    return fx[Blur] > 0 && fx[Motion] > 0 ? (blurred + moved) * .5f : fx[Blur] > 0 ? blurred : fx[Motion] > 0 ? moved : tex(u, v);
  };
  auto field = [&](float u, float v, float along, float across) {
    if (polar)
      return QPointF(std::cos(u * turnF) * along * .16f + v * across, std::sin(u * turnF) * along * .16f + v * across * .7f);
    return QPointF(u * along, v * across);
  };
  auto fluid = [&](float u, float v) {
    float s = q(FluidScale), T = float(time);
    auto p = polar ? field(u, v, s * 2, s * 2.2f) : field(u, v, s, s);
    float x = float(p.x()), y = float(p.y());
    float a = cloud(x, y + T * .25f), b = cloud(x + 5.2f - T * .2f, y + 1.3f);
    float n = cloud(x + 2.5f * a + T * .1f, y + 2.5f * b - T * .12f);
    if (polar)
      n = mix(n, .5f + .5f * std::sin(v * s * 10 + n * 14 - T * 1.5f), .55f);
    return unit((n - .22f) * 1.7f);
  };
  const float hole = .5f * q(Hole) / 100, soft = qMax(.5f * q(Softness) / 100, .001f), tail = q(Tail) / 100;
  auto mask = [&](float r, float a) {
    float thick = (.5f - hole) * (1 - tail * fract(a));
    float outer = 1 - smoothstep(.5f - soft, .5f, r);
    return outer * (hole + tail >= .0001f ? smoothstep(.5f - thick - soft, .5f - thick, r) : 1);
  };
  const float lightA = q(LightAngle) * float(M_PI) / 180, lightX = std::cos(lightA), lightY = std::sin(lightA);
  const bool recolor = fx[Saturation] != 0 || fx[Contrast] != 0 || fx[Invert] > 0 || fx[Posterize] > 0 || fx[Tint] > 0;
  const bool paints = recolor || fx[Noise] > 0 || fx[Dissolve] > 0 || fx[Fluid] > 0 || fx[Gradient] > 0 || masked || fx[Brush] > 0 || fx[Bright] != 0;
  const float levels = fx[Posterize] > 0 ? std::round(32 - 30 * f(Posterize) / 100) : 0;
  auto row = [&](int py) {
    auto *line = reinterpret_cast<QRgb *>(out.scanLine(py));
    for (int pxX = 0; pxX < px.width(); ++pxX) {
      const float u0 = float((pxX + .5) / res - room) / w, v0 = float((py + .5) / res - room) / h;
      float u = u0, v = v0;
      if (polar) {
        float dx = u - .5f, dy = v - .5f, r = std::hypot(dx, dy) * 2;
        float a = std::atan2(dy, dx) / turnF + .5f + r * q(Spiral), k = f(Polar) / 100;
        u = mix(u, fract(a), k);
        v = mix(v, r, k);
      }
      if (scrolls && u >= 0 && u <= 1 && v >= 0 && v <= 1) {
        u = fract(u + scrollX);
        v = fract(v + scrollY);
      }
      if (fx[Wave] != 0 || fx[Ripple] != 0) {
        u += std::sin(v * q(WaveFrequency) * turnF + t * 4) * f(Wave) / 100 * .05f;
        float dx = u - .5f, dy = v - .5f, r = std::hypot(dx, dy);
        float k = std::sin(r * q(WaveFrequency) * 12 - t * 6) * f(Ripple) / 100 * .02f / (r + .0001f);
        u += dx * k;
        v += dy * k;
      }
      if (fx[Heat] != 0 || fx[Glitch] > 0) {
        float a = std::sin(v * 23 + t * 3) + .5f * std::sin(v * 41 - t * 5), b = std::sin(u * 19 + t * 4) + .5f * std::sin(u * 37 + t * 2);
        u += a * f(Heat) / 100 * .01f;
        v += b * f(Heat) / 100 * .01f;
        if (fx[Glitch] > 0) {
          float slice = std::floor(v * 24), tick = std::floor(t * 12);
          if (grain(slice, tick) < f(Glitch) / 100 * .6f)
            u += (grain(tick, slice + 7) - .5f) * f(Glitch) / 100 * .3f;
        }
      }
      Rgba c;
      if (fx[Chroma] != 0) {
        float off = f(Chroma) * sx;
        auto r = base(u + off, v), g = base(u, v), b = base(u - off, v);
        c = {r.r, g.g, b.b, qMax(g.a, qMax(r.a, b.a) * .35f)};
      } else
        c = base(u, v);
      if (fx[Outline] > 0 && c.a < 1) {
        float m = 0;
        for (auto &o : ring)
          m = qMax(m, near(u + o.x * f(Outline) * sx, v + o.y * f(Outline) * sy).a);
        c = c + color[OutlineInk] * (m * (1 - c.a));
      }
      if (fx[Glow] > 0 && param[GlowSize] > 0) {
        float sum = 0, power = f(Glow) / 100;
        for (auto &o : glowDisc)
          sum += near(u + o.x * q(GlowSize) * sx, v + o.y * q(GlowSize) * sy).a * (1 - .5f * o.w);
        float g = unit(sum / 13.5f * power), in = c.a * .2f * qMin(power, 1.f);
        auto &k = color[GlowInk];
        c = {qMin(c.r + k.r * in, c.a), qMin(c.g + k.g * in, c.a), qMin(c.b + k.b * in, c.a), c.a};
        c = c + k * (g * (1 - c.a));
      }
      auto lit = [&](const Rgba &k, float by) { c = {qMin(c.r + k.r * by, c.a), qMin(c.g + k.g * by, c.a), qMin(c.b + k.b * by, c.a), c.a}; };
      if (fx[Light] > 0) {
        float facing = unit(.5f + ((u - .5f) * lightX + (v - .5f) * lightY));
        lit(color[LightInk], mix(1, facing, q(Falloff) / 100) * f(Light) / 100 * c.a);
      }
      if (fx[Rim] > 0 && param[RimSize] > 0 && c.a > 0) {
        float edge = 0;
        for (int i = 0; i < 8; ++i) {
          float a = float(i) * .78539816f, dx = std::cos(a), dy = std::sin(a);
          edge = qMax(edge, (c.a - near(u + dx * q(RimSize) * sx, v + dy * q(RimSize) * sy).a) * qMax(dx * lightX + dy * lightY, 0.f));
        }
        lit(color[RimInk], unit(edge * f(Rim) / 100));
      }
      if (paints && (c.a > 0 || fx[Fluid] > 0)) {
        float A = c.a, rgb[3] = {unit(c.r / (A + .001f)), unit(c.g / (A + .001f)), unit(c.b / (A + .001f))};
        auto toward = [&](const Rgba &k, float by) {
          rgb[0] = mix(rgb[0], k.r, by);
          rgb[1] = mix(rgb[1], k.g, by);
          rgb[2] = mix(rgb[2], k.b, by);
        };
        auto luma = [&] { return rgb[0] * .299f + rgb[1] * .587f + rgb[2] * .114f; };
        if (fx[Fluid] > 0) {
          float n = fluid(u, v);
          toward({n, n, n, 1}, f(Fluid) / 100);
        }
        if (fx[Gradient] > 0) {
          float down = masked ? (.5f - std::hypot(u0 - .5f, v0 - .5f)) / qMax(.5f - hole, .001f) : v;
          int by = int(std::round(q(Source)));
          float g = by == 0 ? luma() : unit(by == 1 ? u : down), steps = std::round(q(Steps));
          if (steps > 1.5f)
            g = qMin(std::floor(g * steps), steps - 1) / (steps - 1);
          auto &a = color[g < .5f ? DarkInk : MidInk], &b = color[g < .5f ? MidInk : BrightInk];
          float k = g < .5f ? g * 2 : g * 2 - 1;
          toward(a * (1 - k) + b * k, f(Gradient) / 100);
        }
        if (recolor) {
          float grey = luma(), sat = qMax(0.f, 1 + f(Saturation) / 100), con = qMax(0.f, 1 + f(Contrast) / 100);
          for (auto &x : rgb) {
            x = (mix(grey, x, sat) - .5f) * con + .5f;
            x = mix(x, 1 - x, f(Invert) / 100);
            if (levels > 1.5f)
              x = std::floor(unit(x) * (levels - 1) + .5f) / (levels - 1);
          }
          toward(color[TintInk], f(Tint) / 100);
        }
        if (fx[Bright] != 0)
          for (auto &x : rgb)
            x = unit(x + f(Bright) / 100);
        if (fx[Noise] > 0) {
          float n = (grain(float(pxX) + seed, float(py) + seed) - .5f) * f(Noise) / 100;
          for (auto &x : rgb)
            x += n;
        }
        if (masked || fx[Brush] > 0) {
          float r = std::hypot(u0 - .5f, v0 - .5f), a = std::atan2(v0 - .5f, u0 - .5f) / turnF + .5f + r * 2 * q(Spiral) + scrollX;
          float m = masked ? mix(1, mask(r, a), f(Ring) / 100) : 1;
          if (fx[Brush] > 0) {
            float nb = qMin(qMin(near(u + 6 * sx, v).a, near(u - 6 * sx, v).a), qMin(near(u, v + 6 * sy).a, near(u, v - 6 * sy).a));
            if (masked) {
              float da = .005f * q(Stretch);
              nb = qMin(nb, qMin(qMin(mask(r + .012f, a), mask(r - .012f, a)), qMin(mask(r, a + da), mask(r, a - da))));
            }
            auto p = field(u, v, 40 / q(Stretch), 40);
            float x = float(p.x()), y = float(p.y()), n = 0, k = .5f;
            for (int i = 0; i < 4; ++i, k *= .5f) {
              n += k * noise(x, y);
              x = x * 2.03f + 1.7f;
              y = y * 2.03f + 9.2f;
            }
            float edge = f(Brush) / 100 * (.3f + .7f * (1 - nb));
            m *= smoothstep(edge - .04f, edge + .04f, n / .9375f);
          }
          A *= m;
        }
        if (fx[Dissolve] > 0) {
          float g = q(Grain), n = noise(u0 * g, v0 * g) * .75f + noise(u0 * g * 2.7f + 13, v0 * g * 2.7f + 13) * .25f, edge = f(Dissolve) / 100 * 1.1f;
          if (n < edge - .1f)
            A = 0;
          else if (n < edge)
            toward(color[EdgeInk], 1);
        }
        c = {unit(rgb[0]) * A, unit(rgb[1]) * A, unit(rgb[2]) * A, A};
      }
      float a = unit(c.a);
      auto byte = [](float x) { return int(x * 255 + .5f); };
      line[pxX] = qRgba(byte(std::clamp(c.r, 0.f, a)), byte(std::clamp(c.g, 0.f, a)), byte(std::clamp(c.b, 0.f, a)), byte(a));
    }
  };
  if (px.width() * px.height() < 12000)
    for (int y = 0; y < px.height(); ++y)
      row(y);
  else {
    out.bits(); // detach before the rows are shared out
    QVector<int> rows(px.height());
    std::iota(rows.begin(), rows.end(), 0);
    QtConcurrent::blockingMap(rows, [&](int y) { row(y); });
  }
  return out;
}

// ---------------------------------------------------------------- engine

void VM::resetLooks(Target &t) {
  t.tint = 0xffffffff;
  t.clip = {};
  t.blend = "default";
  if (t.vfx)
    t.vfx->reset();
  if (t.text) {
    t.text->shown = false;
    t.text->anim = TextLook::Still;
  }
}
void VM::animateLooks() {
  double time = now(), passed = qBound(0., (time - lastTick) / 1000, .25);
  lastTick = time;
  for (auto &t : order) {
    if (t->vfx)
      t->vfx->advance(passed);
    if (!t->text || t->text->anim == TextLook::Still)
      continue;
    auto &x = *t->text;
    double gone = time - x.start;
    switch (x.anim) {
    case TextLook::Type: {
      double shown = 1 + (x.delay > 0 ? std::floor(gone / x.delay) : 1e9);
      x.text = x.full.left(int(qMin(shown, double(x.full.size()))));
      if (shown > 1 && shown >= double(x.full.size()))
        x.anim = TextLook::Still;
      break;
    }
    case TextLook::Rainbow:
      if (gone >= x.rainbow)
        x.anim = TextLook::Still;
      break;
    case TextLook::Zoom:
      if (gone >= x.zoom)
        x.anim = TextLook::Still;
      break;
    default:
      if (gone >= x.shake)
        x.anim = TextLook::Still;
    }
  }
}
