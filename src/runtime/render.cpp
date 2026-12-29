#include "drawing/vector.h"
#include "runtime/vm.h"
#include <QFontDatabase>
#include <QtConcurrent>
#include <cmath>

// ---------------------------------------------------------------- costumes

void Costume::load(Assets &assets) {
  if (loaded)
    return;
  loaded = true;
  vector = key.endsWith(".svg", Qt::CaseInsensitive);
  try {
    auto data = assets.get(key);
    if (vector) {
      svg = std::make_shared<SvgArt>(SvgArt::load(data));
      if (!svg->valid) {
        svg.reset();
        return;
      }
      box = svg->box;
      size = box.size();
      resolution = 1;
      // Rotation centres are stored in view box coordinates.
      center -= box.topLeft();
    } else {
      bitmap = QImage::fromData(data).convertToFormat(
          QImage::Format_ARGB32_Premultiplied);
      size = QSizeF(bitmap.size()) / resolution;
      center /= resolution;
    }
  } catch (const QString &) {
  }
}
bool Costume::later = false;
static QImage draw(const SvgArt &art, QSizeF area) {
  // Whole pixels, with the drawing kept at its exact scale.
  QSize px(qMax(1, int(std::ceil(area.width()))), qMax(1, int(std::ceil(area.height()))));
  if (px.width() > 8192 || px.height() > 8192)
    return {};
  QImage img(px, QImage::Format_ARGB32_Premultiplied);
  img.fill(Qt::transparent);
  QPainter p(&img);
  p.setRenderHint(QPainter::Antialiasing);
  art.render(p, QRectF(QPointF(), area));
  return img;
}
const QImage &Costume::raster(double scale, double &actual) {
  if (!vector) {
    actual = resolution;
    return bitmap;
  }
  static const QImage none;
  actual = 1;
  if (!svg || size.isEmpty())
    return none;
  int level = qBound(0, int(std::ceil(std::log2(qMax(scale, 1e-3)) - .01)), 5);
  double most = sharp ? qMin(std::sqrt(16.8e6 / (size.width() * size.height())), 8192 / qMax(size.width(), size.height()))
                      : 3000 / qMax(size.width(), size.height());
  while (level > 0 && (1 << level) > most)
    --level;
  actual = 1 << level;
  auto &img = levels[level];
  if (img.isNull() && later && level > 0 && size.width() * size.height() * actual * actual > 4e5) {
    // Large drawings are made ready beside the project, which goes on with a
    // coarser picture until then.
    if (job.isValid() && jobLevel == level && job.isFinished()) {
      img = job.result();
      job = {};
    } else {
      if (!job.isValid() || (jobLevel != level && job.isFinished())) {
        jobLevel = level;
        job = QtConcurrent::run([art = svg, area = size * actual] { return draw(*art, area); });
      }
      int other = 0;
      for (auto it = levels.cbegin(); it != levels.cend(); ++it)
        if (!it->isNull() && (other == 0 || (it.key() < level ? it.key() > other || other > level : other > level && it.key() < other)))
          other = it.key();
      return raster(1 << other, actual);
    }
  }
  if (img.isNull()) {
    if (job.isRunning()) // a drawing is not made for two at once
      job.waitForFinished();
    img = draw(*svg, size * actual);
    if (img.isNull())
      return none;
  }
  return img;
}

// ---------------------------------------------------------------- effects

QImage VM::effectImage(Target &t, const QImage &src, QSizeF skin) {
  auto *fx = t.fx;
  int w = src.width(), h = src.height();
  QImage out(w, h, QImage::Format_ARGB32_Premultiplied);
  double mosaic = qBound(1., std::round((std::fabs(fx[FxMosaic]) + 10) / 10), 512.);
  double pixel = std::fabs(fx[FxPixelate]) / 10;
  double whirl = -fx[FxWhirl] * M_PI / 180;
  double fish = qMax(0., (fx[FxFisheye] + 100) / 100);
  double hue = fx[FxColor] / 200;
  int bright = int(std::round(fx[FxBrightness] * 2.55));
  double tw = pixel > 0 ? skin.width() / pixel : 0,
         th = pixel > 0 ? skin.height() / pixel : 0;
  bool warpPixels = mosaic > 1 || pixel > 0 || whirl != 0 || fish != 1;
  auto *bits = reinterpret_cast<const QRgb *>(src.constBits());
  auto stride = src.bytesPerLine() / 4;
  for (int y = 0; y < h; ++y) {
    auto *row = reinterpret_cast<QRgb *>(out.scanLine(y));
    for (int x = 0; x < w; ++x) {
      QRgb c;
      if (warpPixels) {
        double u = (x + .5) / w, v = (y + .5) / h;
        if (mosaic > 1) {
          u = u * mosaic - std::floor(u * mosaic);
          v = v * mosaic - std::floor(v * mosaic);
        }
        if (pixel > 0) {
          u = (std::floor(u * tw) + .5) / tw;
          v = (std::floor(v * th) + .5) / th;
        }
        if (whirl != 0) {
          double dx = u - .5, dy = v - .5;
          double f = qMax(1 - std::hypot(dx, dy) / .5, 0.);
          double a = whirl * f * f, s = std::sin(a), k = std::cos(a);
          u = k * dx - s * dy + .5;
          v = s * dx + k * dy + .5;
        }
        if (fish != 1) {
          double dx = (u - .5) / .5, dy = (v - .5) / .5;
          double len = std::hypot(dx, dy);
          if (len > 0) {
            double r = std::pow(qMin(len, 1.), fish) * qMax(1., len);
            u = .5 + r * dx / len * .5;
            v = .5 + r * dy / len * .5;
          }
        }
        int sx = int(std::floor(u * w)), sy = int(std::floor(v * h));
        c = sx < 0 || sy < 0 || sx >= w || sy >= h ? 0 : bits[sy * stride + sx];
      } else
        c = bits[y * stride + x];
      int a = qAlpha(c);
      if (a && (hue != 0 || bright)) {
        QRgb n = qUnpremultiply(c);
        if (hue != 0) {
          float hh, ss, vv;
          QColor::fromRgb(n).getHsvF(&hh, &ss, &vv);
          if (hh < 0)
            hh = 0;
          // Black, white and grey get enough colour for the hue to show.
          if (vv < .055f) {
            hh = 0;
            ss = 1;
            vv = .055f;
          } else if (ss < .09f) {
            hh = 0;
            ss = .09f;
          }
          double nh = hh + hue;
          n = QColor::fromHsvF(float(nh - std::floor(nh)), ss, vv).rgb();
        }
        if (bright)
          n = qRgb(qBound(0, qRed(n) + bright, 255),
                   qBound(0, qGreen(n) + bright, 255),
                   qBound(0, qBlue(n) + bright, 255));
        c = qPremultiply(qRgba(qRed(n), qGreen(n), qBlue(n), a));
      }
      row[x] = c;
    }
  }
  return out;
}

bool VM::shape(Target &t, QSizeF &size, QPointF &center) {
  if (t.words()) {
    t.text->layout(now(), t.size / 100 * t.stretchX / 100);
    size = t.text->size;
    center = t.text->center;
    return true;
  }
  auto c = t.skin();
  if (!c)
    return false;
  c->load(*assets);
  size = c->size;
  center = c->center;
  return true;
}
// Paints the image with one of the blend modes of the Clipping & Blending
// blocks. The page behind the stage counts as black.
static void blendImage(QPainter &p, const QImage &img, const QString &mode) {
  static const QHash<QString, QPainter::CompositionMode> direct = {
      {"additive", QPainter::CompositionMode_Plus}, {"additive with alpha", QPainter::CompositionMode_Plus},
      {"additive legacy", QPainter::CompositionMode_Plus}, {"multiply", QPainter::CompositionMode_Multiply},
      {"invert", QPainter::CompositionMode_Exclusion}, {"invert legacy", QPainter::CompositionMode_Exclusion},
      {"default behind", QPainter::CompositionMode_DestinationOver}};
  if (auto m = direct.constFind(mode); m != direct.constEnd())
    p.setCompositionMode(*m);
  else if (mode == "erase" || mode == "mask") {
    auto dark = img.copy();
    for (int y = 0; y < dark.height(); ++y) {
      auto row = reinterpret_cast<QRgb *>(dark.scanLine(y));
      for (int x = 0; x < dark.width(); ++x)
        row[x] = qRgba(0, 0, 0, mode == "erase" ? qAlpha(row[x]) : 255 - qAlpha(row[x]));
    }
    p.drawImage(QPointF(), dark);
    return;
  } else if (mode.startsWith("subtract")) {
    // Inverting before and after turns adding into subtracting.
    QRectF area(QPointF(), QSizeF(img.size()));
    double opacity = p.opacity();
    p.setRenderHint(QPainter::Antialiasing, false);
    for (int pass : {0, 1, 2}) {
      p.setOpacity(pass == 1 ? opacity : 1);
      p.setCompositionMode(pass == 1 ? QPainter::CompositionMode_Plus : QPainter::CompositionMode_Difference);
      pass == 1 ? p.drawImage(QPointF(), img) : p.fillRect(area, Qt::white);
    }
    return;
  }
  p.drawImage(QPointF(), img);
}
// Works out what to draw for a target and where. With gpu the effects are left
// to the graphics card where it knows them.
bool VM::look(Target &t, double scale, double lerp, bool plain, bool gpu, Look &out) {
  QSizeF skin;
  QPointF center;
  if (!shape(t, skin, center))
    return false;
  double x = t.x, y = t.y, dir = t.dir, size = t.size;
  if (lerp < 1 && t.lastSeen && std::hypot(x - t.lastX, y - t.lastY) < 100) {
    x = t.lastX + (x - t.lastX) * lerp;
    y = t.lastY + (y - t.lastY) * lerp;
    size = t.lastSize + (size - t.lastSize) * lerp;
    double turn = std::remainder(dir - t.lastDir, 360);
    if (t.rotation == Target::All && std::fabs(turn) < 90)
      dir = t.lastDir + turn * lerp;
  }
  double kx = size / 100 * t.stretchX / 100, ky = size / 100 * t.stretchY / 100;
  if (t.stage()) {
    x = y = 0;
    kx = ky = 1;
    dir = 90;
  }
  if (kx == 0 || ky == 0)
    return false;
  bool special = false;
  for (int i = 0; i < FxGhost; ++i)
    special |= t.fx[i] != 0;
  bool tinted = !plain && (t.tint & 0xffffff) != 0xffffff;
  bool vfx = !plain && ((t.vfx && t.vfx->any()) || (tinted && !gpu));
  double need = qMax(std::fabs(kx), std::fabs(ky)) * scale, actual;
  const QImage *img;
  if (t.words()) {
    actual = qBound(.05, need, 10.);
    img = &t.text->render(now(), actual, special || vfx);
    center -= t.text->offset;
  } else
    img = &t.skin()->raster(need, actual);
  if (img->isNull())
    return false;
  auto source = [&] { return t.words() ? t.text->drawn.toUtf8() : t.skin()->key.toUtf8() + QByteArray::number(actual); };
  bool rest = gpu && special && !vfx; // for the shader
  if (special && !rest) {
    QByteArray key(reinterpret_cast<const char *>(t.fx), sizeof(double) * FxGhost);
    key += source();
    if (key != t.fxKey) {
      t.fxImage = effectImage(t, *img, skin);
      t.fxKey = key;
    }
    img = &t.fxImage;
  }
  bool card = vfx && gpu && shaderVfx; // drawn by GpuStage
  double room = 0, grain = 1;
  if (card) {
    room = t.vfx->pad();
    grain = qMin(need, 1.25 * qMax(1., need / scale));
    center += QPointF(room, room);
  } else if (vfx) {
    bool any = t.vfx && t.vfx->any();
    room = any ? t.vfx->pad() : 0;
    double res = actual;
    if (any) {
      // Moving effects are redrawn every frame, so they stay near stage size.
      // The same goes for those that scripts keep changing.
      auto &v = *t.vfx;
      if (v.seen != v.serial) {
        v.changedAt = v.seen < 0 ? -1e9 : now();
        v.seen = v.serial;
      }
      bool busy = v.moving() || now() - v.changedAt < 200;
      res = qMin(need, busy ? 1.25 * qMax(1., need / scale) : 4.);
      double area = (skin.width() + 2 * room) * (skin.height() + 2 * room);
      res = qBound(.05, qMin(res, std::sqrt((busy ? 6e5 : 2e6) / area)), 10.);
    }
    auto key = source() + (special ? t.fxKey : QByteArray()) + QByteArray::number(t.tint) + '|' + QByteArray::number(res) + '|' +
               QByteArray::number(any ? t.vfx->serial : 0) + '|' + QByteArray::number(quintptr(any ? t.vfx.get() : nullptr));
    if (key != t.vfxKey) {
      t.vfxImage = *img;
      if ((t.tint & 0xffffff) != 0xffffff) {
        int r = qRed(t.tint), g = qGreen(t.tint), b = qBlue(t.tint);
        for (int py = 0; py < t.vfxImage.height(); ++py) {
          auto row = reinterpret_cast<QRgb *>(t.vfxImage.scanLine(py));
          for (int px = 0; px < t.vfxImage.width(); ++px)
            row[px] = qRgba(qRed(row[px]) * r / 255, qGreen(row[px]) * g / 255, qBlue(row[px]) * b / 255, qAlpha(row[px]));
        }
      }
      if (any)
        t.vfxImage = t.vfx->apply(t.vfxImage, skin, res);
      t.vfxKey = key;
    }
    img = &t.vfxImage;
    actual = res;
    center += QPointF(room, room);
  }
  out = {};
  out.image = img;
  out.skin = skin;
  out.fx = rest ? t.fx : nullptr;
  out.tint = tinted && (card || !vfx) ? t.tint : 0xffffffff;
  if (card) {
    out.vfx = t.vfx.get();
    out.room = room;
    out.grain = grain;
  }
  out.fleeting = (vfx && !card && t.vfx && t.vfx->moving()) || (special && !rest) || (t.words() && t.text->anim != TextLook::Still);
  out.sharp = !smoothImages && !t.words() && !vfx && !t.skin()->vector;
  if (!plain) {
    out.blend = t.blend;
    if (!t.clip.isNull())
      out.clip = t.clip.translated(opt.width / 2., opt.height / 2.);
  }
  out.opacity = 1 - qBound(0., t.fx[FxGhost], 100.) / 100;
  auto &m = out.place;
  m.translate(opt.width / 2. + x, opt.height / 2. - y);
  if (t.rotation == Target::All && !t.stage())
    m.rotate(dir - 90);
  else if (t.rotation == Target::LeftRight && dir < 0)
    m.scale(-1, 1);
  m.scale(kx / actual, ky / actual);
  m.translate(-center.x() * actual, -center.y() * actual);
  return true;
}
void VM::drawTarget(QPainter &p, Target &t, double scale, double lerp, bool plain) {
  Look l;
  if (!look(t, scale, lerp, plain, false, l))
    return;
  p.save();
  if (!l.clip.isNull())
    p.setClipRect(l.clip, Qt::IntersectClip);
  p.setTransform(l.place, true);
  p.setOpacity(p.opacity() * l.opacity);
  if (l.blend == "default")
    p.drawImage(QPointF(), *l.image);
  else
    blendImage(p, *l.image, l.blend);
  p.restore();
}
// Hands over everything on the stage from back to front. The picture of the
// pen comes without an image.
void VM::eachLook(double scale, double lerp, const std::function<void(const Look &)> &draw) {
  for (size_t i = 0; i < order.size(); ++i) {
    auto &t = *order[i];
    Look l;
    if (t.visible && t.fx[FxGhost] < 100 && look(t, scale, lerp, false, true, l))
      draw(l);
    if (!i && penUsed)
      draw({});
  }
}
void VM::paint(QPainter &p, double scale, double lerp) {
  p.setRenderHints(QPainter::SmoothPixmapTransform | QPainter::Antialiasing);
  for (size_t i = 0; i < order.size(); ++i) {
    auto &t = *order[i];
    if (t.visible && t.fx[FxGhost] < 100)
      drawTarget(p, t, scale, lerp);
    if (!i && penUsed)
      drawPen(p, QRectF(0, 0, opt.width, opt.height));
  }
}
QImage VM::snapshot(double scale) {
  QImage img(int(opt.width * scale), int(opt.height * scale),
             QImage::Format_ARGB32_Premultiplied);
  img.fill(Qt::white);
  QPainter p(&img);
  p.scale(scale, scale);
  if (!order.empty())
    paint(p, scale);
  return img;
}

// ---------------------------------------------------------------- collisions

// Up to this many pixels a silhouette is kept whole. Larger ones, of sprites
// that a camera zoomed in on, would take seconds and hundreds of megabytes.
static constexpr double wholeLimit = 1 << 20;

// Where the picture of a target can be, relative to its rounded position.
QRect VM::extent(Target &t) {
  QSizeF skin;
  QPointF center;
  if (!shape(t, skin, center))
    return {};
  QTransform m;
  if (t.rotation == Target::All && !t.stage())
    m.rotate(t.dir - 90);
  else if (t.rotation == Target::LeftRight && t.dir < 0)
    m.scale(-1, 1);
  if (!t.stage())
    m.scale(t.size / 100 * t.stretchX / 100, t.size / 100 * t.stretchY / 100);
  m.translate(-center.x(), -center.y());
  auto area = m.mapRect(QRectF(QPointF(), skin)).toAlignedRect().adjusted(-1, -1, 1, 1);
  return area.intersected(QRect(-4000, -4000, 8000, 8000));
}
static bool large(const QRect &area) { return double(area.width()) * area.height() > wholeLimit; }
// Draws that part of the extent, one pixel for `grain` stage units.
QImage VM::shapeImage(Target &t, const QRect &area, bool colors, int grain) {
  QImage out((area.width() + grain - 1) / grain, (area.height() + grain - 1) / grain, QImage::Format_ARGB32_Premultiplied);
  if (out.isNull())
    return out;
  out.fill(Qt::transparent);
  double x = t.x, y = t.y, fx[FxCount];
  std::copy(t.fx, t.fx + FxCount, fx);
  auto back = qScopeGuard([&] {
    std::copy(fx, fx + FxCount, t.fx);
    t.x = x;
    t.y = y;
  });
  t.fx[FxGhost] = 0;
  if (!colors) // they do not change the shape
    t.fx[FxColor] = t.fx[FxBrightness] = 0;
  t.x = -opt.width / 2. - area.left();
  t.y = opt.height / 2. + area.top();
  QPainter p(&out);
  p.setRenderHint(QPainter::SmoothPixmapTransform, t.words() || t.skin()->vector);
  if (grain > 1)
    p.scale(1. / grain, 1. / grain);
  if (t.stage())
    p.translate(-opt.width / 2. - area.left(), -opt.height / 2. - area.top());
  drawTarget(p, t, 1, 1, true);
  return out;
}
const Silhouette &VM::silhouette(Target &t, bool colors) {
  auto area = extent(t);
  if (area.isEmpty()) {
    t.sil = {};
    t.silKey.clear();
    return t.sil;
  }
  bool words = t.words();
  struct {
    const void *skin;
    double dir, size, x, y, fx[FxGhost];
  } raw{};
  raw.skin = words ? static_cast<const void *>(t.text.get()) : t.skin();
  raw.dir = t.rotation == Target::All         ? t.dir
            : t.rotation == Target::LeftRight ? (t.dir < 0 ? -1 : 1)
                                              : 0;
  raw.size = t.size;
  raw.x = t.stretchX;
  raw.y = t.stretchY;
  std::copy(t.fx, t.fx + FxGhost, raw.fx);
  if (!colors)
    raw.fx[FxColor] = raw.fx[FxBrightness] = 0;
  QByteArray key(reinterpret_cast<const char *>(&raw), sizeof raw);
  key += words ? QByteArray::number(t.text->serial) + char(t.text->align) : t.skin()->key.toUtf8();
  if (key == t.silKey)
    return t.sil;
  t.silKey = key;
  auto &sil = t.sil;
  sil.origin = area.topLeft();
  sil.grain = large(area) ? int(std::ceil(std::sqrt(double(area.width()) * area.height() / wholeLimit))) : 1;
  sil.image = shapeImage(t, area, colors, sil.grain);
  int l = area.width(), r = -1, top = area.height(), b = -1;
  for (int py = 0; py < sil.image.height(); ++py) {
    auto row = reinterpret_cast<const QRgb *>(sil.image.constScanLine(py));
    for (int px = 0; px < sil.image.width(); ++px)
      if (qAlpha(row[px]) > 24) {
        l = qMin(l, px);
        r = qMax(r, px);
        top = qMin(top, py);
        b = qMax(b, py);
      }
  }
  int g = sil.grain;
  sil.tight = r < 0 ? QRect() : QRect(l * g, top * g, (r - l + 1) * g, (b - top + 1) * g);
  return sil;
}
// The rounded position of a target, in pixels of the stage.
static QPoint spot(const VM &vm, const Target &t) {
  return QPoint(int(std::floor(vm.opt.width / 2. + (t.stage() ? 0 : t.x) + .5)),
                int(std::floor(vm.opt.height / 2. - (t.stage() ? 0 : t.y) + .5)));
}
// The pixels of a target within an area of the stage. Only large ones are drawn anew.
Silhouette VM::part(Target &t, const QRect &area, bool colors) {
  auto at = spot(*this, t);
  if (auto all = extent(t); !large(all)) {
    auto s = silhouette(t, colors);
    s.origin += at;
    s.tight = s.tight.translated(s.origin).intersected(area);
    return s;
  } else {
    Silhouette s;
    s.tight = all.translated(at).intersected(area);
    s.origin = s.tight.topLeft();
    if (!s.tight.isEmpty())
      s.image = shapeImage(t, s.tight.translated(-at), colors, 1);
    return s;
  }
}
QRectF VM::bounds(Target &t) {
  auto &s = silhouette(t);
  if (s.tight.isEmpty())
    return {t.x, t.y, 0, 0};
  double left = t.x + s.origin.x() + s.tight.left();
  double top = t.y - s.origin.y() - s.tight.top();
  return {left, top - s.tight.height(), double(s.tight.width()),
          double(s.tight.height())};
}
bool VM::touchesPoint(Target &t, double x, double y) {
  QPoint p(int(std::floor(opt.width / 2. + x)), int(std::floor(opt.height / 2. - y)));
  // Most targets are somewhere else, which takes no picture to see.
  if (!extent(t).translated(spot(*this, t)).contains(p))
    return false;
  auto s = part(t, QRect(p, QSize(1, 1)));
  return !s.tight.isEmpty() && qAlpha(s.image.pixel(p - s.origin)) > 24;
}
Target *VM::pick(double x, double y, bool draggableOnly) {
  for (auto it = order.rbegin(); it != order.rend(); ++it) {
    auto &t = **it;
    if (t.stage() || !t.visible || t.fx[FxGhost] >= 100)
      continue;
    if (touchesPoint(t, x, y))
      return draggableOnly && !t.draggable ? nullptr : &t;
  }
  return nullptr;
}
bool VM::touches(Target &a, Target &b) {
  auto ea = extent(a), eb = extent(b);
  auto r = ea.translated(spot(*this, a)).intersected(eb.translated(spot(*this, b)));
  if (large(ea) || large(eb)) // like Scratch, only what is on the stage
    r = r.intersected(QRect(0, 0, opt.width, opt.height));
  if (r.isEmpty())
    return false;
  auto sa = part(a, r), sb = part(b, r);
  r = sa.tight.intersected(sb.tight);
  for (int y = r.top(); y <= r.bottom(); ++y) {
    auto ra = reinterpret_cast<const QRgb *>(sa.image.constScanLine(y - sa.origin.y())) - sa.origin.x();
    auto rb = reinterpret_cast<const QRgb *>(sb.image.constScanLine(y - sb.origin.y())) - sb.origin.x();
    for (int x = r.left(); x <= r.right(); ++x)
      if (qAlpha(ra[x]) > 24 && qAlpha(rb[x]) > 24)
        return true;
  }
  return false;
}
bool VM::touchingColor(Target &t, QRgb color, const QRgb *mask) {
  auto s = part(t, QRect(0, 0, opt.width, opt.height), mask);
  auto at = s.origin;
  auto r = s.tight;
  if (r.isEmpty())
    return false;
  if (scratch.width() < r.width() || scratch.height() < r.height())
    scratch = QImage(qMax(r.width(), scratch.width()),
                     qMax(r.height(), scratch.height()),
                     QImage::Format_ARGB32_Premultiplied);
  {
    QPainter p(&scratch);
    p.fillRect(QRect(QPoint(), r.size()), Qt::white);
    p.setClipRect(QRect(QPoint(), r.size()));
    p.translate(-r.topLeft());
    QRectF area(r);
    for (size_t i = 0; i < order.size(); ++i) {
      auto &o = *order[i];
      if (o.visible && &o != &t) {
        if (o.stage() || extent(o).translated(spot(*this, o)).intersects(r))
          drawTarget(p, o, 1);
      }
      if (!i && penUsed)
        drawPen(p, area);
    }
  }
  auto close = [](QRgb a, QRgb b) {
    return (qRed(a) & 0xf8) == (qRed(b) & 0xf8) &&
           (qGreen(a) & 0xf8) == (qGreen(b) & 0xf8) &&
           (qBlue(a) & 0xf0) == (qBlue(b) & 0xf0);
  };
  auto maskClose = [](QRgb a, QRgb b) {
    return (qRed(a) & 0xfc) == (qRed(b) & 0xfc) &&
           (qGreen(a) & 0xfc) == (qGreen(b) & 0xfc) &&
           (qBlue(a) & 0xfc) == (qBlue(b) & 0xfc);
  };
  for (int y = 0; y < r.height(); ++y) {
    auto own = reinterpret_cast<const QRgb *>(
                   s.image.constScanLine(y + r.top() - at.y())) + r.left() - at.x();
    auto back = reinterpret_cast<const QRgb *>(scratch.constScanLine(y));
    for (int x = 0; x < r.width(); ++x) {
      if (qAlpha(own[x]) <= 24)
        continue;
      if (mask && !maskClose(qUnpremultiply(own[x]), *mask))
        continue;
      if (close(back[x], color))
        return true;
    }
  }
  return false;
}

// ---------------------------------------------------------------- pen

QColor Pen::color() const {
  return QColor::fromHsvF(float(qBound(0., hue / 100 - std::floor(hue / 100), 1.)),
                          float(sat / 100), float(bright / 100),
                          float(1 - alpha / 100));
}
void Pen::setColor(QColor c) {
  float h, s, v, a;
  c.getHsvF(&h, &s, &v, &a);
  hue = h < 0 ? 0 : h * 100;
  sat = s * 100;
  bright = v * 100;
  alpha = 100 - a * 100;
}
// Makes sure that the layer has the right size.
void VM::penSurface() {
  QSize want(int(std::ceil(opt.width * penScale)),
             int(std::ceil(opt.height * penScale)));
  if (penLayer.size() != want) {
    penDevice.reset();
    QImage next(want, QImage::Format_ARGB32_Premultiplied);
    next.fill(Qt::transparent);
    if (penUsed && !penLayer.isNull()) {
      QPainter p(&next);
      p.setRenderHint(QPainter::SmoothPixmapTransform);
      p.drawImage(next.rect(), penLayer);
    }
    penLayer = next;
  }
  penUsed = true;
  penWiped = false;
}
QPainter &VM::penPainter() {
  penSurface();
  if (!penDevice) {
    penDevice = std::make_unique<QPainter>(&penLayer);
    penDevice->setRenderHints(QPainter::Antialiasing |
                              QPainter::SmoothPixmapTransform);
    penDevice->scale(penScale, penScale);
  }
  return *penDevice;
}
void VM::setPenScale(double scale) {
  if (scale == penScale)
    return;
  penScale = scale;
  if (penUsed && !penCard)
    penSurface();
}
void VM::endPen() { penDevice.reset(); }
void VM::usePenCard(PenCard *card) {
  endPen();
  penCard = card;
  penLines.clear();
  penStamps.clear();
}
void VM::penClear() {
  penDevice.reset();
  penLayer = {};
  penLines.clear();
  penStamps.clear();
  penWiped = true;
  penUsed = false;
}
void VM::drawPen(QPainter &p, const QRectF &area) {
  endPen();
  QRectF all(0, 0, opt.width, opt.height), part = area.intersected(all);
  if (part.isEmpty())
    return;
  auto img = penCard ? penCard->readPen(part) : penLayer;
  if (img.isNull())
    return;
  if (!penCard)
    part = all;
  // Enlarged pixels stay square, like in Scratch.
  auto hints = p.renderHints();
  if (p.transform().mapRect(part).width() > img.width() * 1.01)
    p.setRenderHint(QPainter::SmoothPixmapTransform, false);
  p.drawImage(part, img);
  p.setRenderHints(QPainter::SmoothPixmapTransform, hints & QPainter::SmoothPixmapTransform);
}
// A line with round ends as Scratch and TurboWarp draw it: full inside and
// fading over one pixel at the edge. GpuStage has the same formula.
static void drawLine(QImage &img, QPointF a, QPointF b, double size, QRgb color) {
  auto d = b - a;
  double len = std::hypot(d.x(), d.y()), reach = (size + 1) / 2, square = qMax(len * len, 1e-9);
  double low = qMin(a.x(), b.x()) - reach, high = qMax(a.x(), b.x()) + reach;
  int top = int(qBound(0., std::floor(qMin(a.y(), b.y()) - reach), double(img.height())));
  int end = int(qBound(0., std::ceil(qMax(a.y(), b.y()) + reach), double(img.height())));
  for (int y = top; y < end; ++y) {
    double left = low, right = high, dy = y + .5 - a.y();
    if (std::fabs(d.y()) > 1e-6) { // only the part of the row near the line
      double mid = a.x() + dy * d.x() / d.y(), side = reach * len / std::fabs(d.y());
      left = qMax(left, mid - side);
      right = qMin(right, mid + side);
    }
    int from = int(qBound(0., std::floor(left), double(img.width()))), to = int(qBound(0., std::ceil(right), double(img.width())));
    auto row = reinterpret_cast<QRgb *>(img.scanLine(y));
    for (int x = from; x < to; ++x) {
      double dx = x + .5 - a.x(), along = qBound(0., (dx * d.x() + dy * d.y()) / square, 1.);
      double cover = qMin(reach - std::hypot(dx - d.x() * along, dy - d.y() * along), 1.);
      if (cover <= 0)
        continue;
      auto c = qPremultiply(qRgba(qRed(color), qGreen(color), qBlue(color), int(std::round(qAlpha(color) * cover))));
      int rest = 255 - qAlpha(c);
      auto mix = [rest](int over, int under) { return qMin(255, over + (under * rest + 127) / 255); };
      auto o = row[x];
      row[x] = rest ? qRgba(mix(qRed(c), qRed(o)), mix(qGreen(c), qGreen(o)), mix(qBlue(c), qBlue(o)), mix(qAlpha(c), qAlpha(o))) : c;
    }
  }
}
void VM::penLine(Target &t, double x0, double y0, double x1, double y1) {
  double w = opt.width / 2., h = opt.height / 2.;
  double size = t.pen.size > 0 ? t.pen.size : 1;
  // Lines that are one or three pixels wide sit on pixel centres, up and to
  // the right, like in Scratch.
  double off = size == 1 || size == 3 ? .5 : 0;
  QPointF a(w + x0 + off, h - y0 - off), b(w + x1 + off, h - y1 - off);
  if (!std::isfinite(a.x() + a.y() + b.x() + b.y() + size))
    return;
  auto color = t.pen.color().rgba();
  if (penCard) {
    penUsed = true;
    penLines.push_back({float(a.x()), float(a.y()), float(b.x()), float(b.y()), float(size), color});
    if (penLines.size() >= 32768) // while the stage is hidden nobody else fetches them
      penCard->flushPen();
    return;
  }
  endPen();
  penSurface();
  drawLine(penLayer, a * penScale, b * penScale, size * penScale, color);
}
void VM::penStamp(Target &t) {
  if (t.stage())
    return;
  if (!penCard) {
    drawTarget(penPainter(), t, penScale);
    return;
  }
  PenStamp s;
  if (!look(t, penScale, 1, false, true, s.look) || s.look.opacity <= 0)
    return;
  s.after = penLines.size();
  s.image = *s.look.image;
  s.look.fleeting |= t.words(); // the same text is rarely stamped for long
  s.plain = !s.look.fx;
  std::copy(t.fx, t.fx + FxCount, s.fx);
  if (s.look.vfx)
    s.vfx = std::make_shared<Vfx>(*s.look.vfx);
  penUsed = true;
  penStamps.push_back(std::move(s));
  if (penStamps.size() >= 1024)
    penCard->flushPen();
}
