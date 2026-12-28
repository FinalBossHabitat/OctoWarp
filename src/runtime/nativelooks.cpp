#include "runtime/json.h"
#include "runtime/primitives.h"
#include "runtime/vm.h"
#include <cmath>

// Stretch, Animated Text, Clipping & Blending, Tint and Sprite VFX.

namespace {
void draw(Ctx &c) { c.vm.changed(c.t); }
QRgb cssRgb(const Value &v) {
  auto s = v.str();
  if (s.startsWith('#')) {
    QColor c(s.left(7));
    return c.isValid() ? c.rgb() : 0xff000000;
  }
  return quint32(qint64(v.num())) | 0xff000000u;
}
TextLook &textOf(Ctx &c) {
  if (!c.t.text) {
    c.t.text = std::make_shared<TextLook>();
    c.t.text->width = c.vm.opt.width;
  }
  return *c.t.text;
}
void showText(Ctx &c, const QString &s) {
  auto &t = textOf(c);
  t.anim = TextLook::Still;
  t.shown = true;
  t.text = s;
  draw(c);
}
void alignText(TextLook &t, const QString &how) { t.align = how == "center" ? 2 : how == "right" ? 1 : 0; }
bool animateText(Ctx &c, const QString &how) {
  auto &t = textOf(c);
  t.anim = TextLook::Still;
  int k = int(QStringList{"type", "rainbow", "zoom", "shake"}.indexOf(how));
  if (k < 0)
    return false;
  t.anim = TextLook::Anim(k + 1);
  t.start = c.vm.now();
  if (t.anim == TextLook::Type) {
    t.full = t.text;
    t.text = t.full.left(1);
  }
  draw(c);
  return true;
}
void untilStill(Ctx &c) {
  auto start = textOf(c).start;
  c.th.poll = [start](Ctx &x, Value &) { return !x.t.text || x.t.text->anim == TextLook::Still || x.t.text->start != start; };
}
double *duration(TextLook &t, const QString &how) { return how == "rainbow" ? &t.rainbow : how == "zoom" ? &t.zoom : how == "shake" ? &t.shake : nullptr; }
Vfx *vfxOf(Ctx &c) {
  if (c.t.stage())
    return nullptr;
  if (!c.t.vfx)
    c.t.vfx = std::make_shared<Vfx>();
  return c.t.vfx.get();
}
// Moves an effect or setting to a value over some seconds.
void tween(Ctx &c, bool param, int key, double to, double seconds, bool smooth) {
  auto v = vfxOf(c);
  if (!v || key < 0)
    return;
  auto put = [param, key](Vfx &x, double n) { param ? x.setParam(key, n) : x.set(key, n); };
  if (seconds <= 0) {
    put(*v, to);
    draw(c);
    return;
  }
  double from = param ? v->param[key] : v->fx[key], start = c.vm.now();
  c.th.poll = [=](Ctx &x, Value &) {
    double t = qBound(0., (x.vm.now() - start) / (seconds * 1000), 1.);
    if (auto live = vfxOf(x))
      put(*live, from + (to - from) * (smooth ? t * t * (3 - 2 * t) : t));
    draw(x);
    return t >= 1;
  };
}
} // namespace

void addLookPrimitives(QHash<QString, PrimDef> &t) {
  // ---- stretch
  t["stretch_setStretch"] = {DO { c.t.stretchX = a[0].num(); c.t.stretchY = a[1].num(); draw(c); return {}; }, {"X", "Y"}};
  t["stretch_changeStretch"] = {DO { c.t.stretchX += a[0].num(); c.t.stretchY += a[1].num(); draw(c); return {}; }, {"DX", "DY"}};
  t["stretch_setStretchX"] = {DO { c.t.stretchX = a[0].num(); draw(c); return {}; }, {"X"}};
  t["stretch_setStretchY"] = {DO { c.t.stretchY = a[0].num(); draw(c); return {}; }, {"Y"}};
  t["stretch_changeStretchX"] = {DO { c.t.stretchX += a[0].num(); draw(c); return {}; }, {"DX"}};
  t["stretch_changeStretchY"] = {DO { c.t.stretchY += a[0].num(); draw(c); return {}; }, {"DY"}};
  t["stretch_getX"] = {DO { return c.t.stretchX; }, {}};
  t["stretch_getY"] = {DO { return c.t.stretchY; }, {}};
  // ---- text
  t["text_setText"] = {DO { showText(c, a[0].str()); return {}; }, {"TEXT"}};
  t["text_animateText"] = t["text_animateTextInput"] = {
      DO { showText(c, a[1].str()); if (animateText(c, a[0].str())) untilStill(c); return {}; }, {"ANIMATE", "TEXT"}};
  t["text_clearText"] = {DO { if (c.t.text) { c.t.text->shown = false; c.t.text->anim = TextLook::Still; draw(c); } return {}; }, {}};
  t["text_addLine"] = {DO { auto old = textOf(c).text; showText(c, old.isEmpty() ? a[0].str() : old + "\n" + a[0].str()); return {}; }, {"TEXT"}};
  t["text_setFont"] = t["text_setFontInput"] = {
      DO {
        static const QStringList all = {"Sans Serif", "Serif", "Handwriting", "Marker", "Curly", "Pixel", "Scratch"};
        auto f = a[0].str();
        while (f == "Random" || (a[0].str() == "Random" && f == textOf(c).font))
          f = all[QRandomGenerator::global()->bounded(int(all.size()))];
        textOf(c).font = f;
        draw(c);
        return {};
      },
      {"FONT"}};
  t["text_setColor"] = {DO { textOf(c).color = a[0].str(); draw(c); return {}; }, {"COLOR"}};
  t["text_setWidth"] = t["text_setWidthInput"] = {DO { textOf(c).width = a[0].num(); alignText(textOf(c), a[1].str()); draw(c); return {}; }, {"WIDTH", "ALIGN"}};
  t["text_setWidthValue"] = {DO { textOf(c).width = a[0].num(); draw(c); return {}; }, {"WIDTH"}};
  t["text_resetWidth"] = {DO { textOf(c).width = c.vm.opt.width; draw(c); return {}; }, {}};
  t["text_setAlignment"] = {DO { alignText(textOf(c), a[0].str()); draw(c); return {}; }, {"ALIGN"}};
  t["text_setOutlineWidth"] = {DO { textOf(c).outline = qMax(0., a[0].num()); draw(c); return {}; }, {"WIDTH"}};
  t["text_setOutlineColor"] = {DO { textOf(c).outlineColor = a[0].str(); draw(c); return {}; }, {"COLOR"}};
  t["text_startAnimate"] = {DO { if (c.t.words()) animateText(c, a[0].str()); return {}; }, {"ANIMATE"}};
  t["text_animateUntilDone"] = {DO { if (c.t.words() && animateText(c, a[0].str())) untilStill(c); return {}; }, {"ANIMATE"}};
  t["text_isAnimating"] = {DO { return c.t.text && c.t.text->anim != TextLook::Still; }, {}};
  t["text_setAnimateDuration"] = {DO { if (auto d = duration(textOf(c), a[0].str())) *d = a[1].num() * 1000; return {}; }, {"ANIMATE", "NUM"}};
  t["text_getAnimateDuration"] = {DO { auto d = duration(textOf(c), a[0].str()); return d ? Value(*d / 1000) : Value(QString()); }, {"ANIMATE"}};
  t["text_resetAnimateDuration"] = {DO { if (auto d = duration(textOf(c), a[0].str())) *d = a[0].str() == "rainbow" ? 2000 : 500; return {}; }, {"ANIMATE"}};
  t["text_setShakeIntensity"] = {DO { textOf(c).force = a[0].num(); return {}; }, {"NUM"}};
  t["text_setTypeDelay"] = {DO { textOf(c).delay = a[0].num() * 1000; return {}; }, {"NUM"}};
  t["text_resetTypeDelay"] = {DO { textOf(c).delay = 1000 / 15.; return {}; }, {}};
  t["text_getTypeDelay"] = {DO { return textOf(c).delay / 1000; }, {}};
  t["text_textActive"] = {DO { return c.t.words(); }, {}};
  t["text_getDisplayedText"] = {DO { return c.t.text ? c.t.text->text : QString(); }, {}};
  t["text_getLines"] = {DO { return c.t.words() ? int(c.t.text->text.count('\n')) + 1 : 0; }, {}};
  t["text_getLinesV2"] = {
      DO {
        if (!c.t.words())
          return 0;
        if (a[0].str() != "with word wrap")
          return int(c.t.text->text.count('\n')) + 1;
        QSizeF size;
        QPointF center;
        c.vm.shape(c.t, size, center);
        return int(c.t.text->lines.size());
      },
      {"WITH_WORD_WRAP"}};
  t["text_getTextAttribute"] = {
      DO {
        auto &x = textOf(c);
        auto k = a[0].str();
        if (k == "font") return x.font;
        if (k == "color") return x.color;
        if (k == "width") return x.width;
        if (k == "outline color") return x.outlineColor;
        if (k == "outline width") return x.outline;
        if (k == "alignment") return x.align == 0 ? "left" : x.align == 1 ? "right" : "center";
        return QString();
      },
      {"ATTRIBUTE"}};
  // ---- clipping and blending
  t["xeltallivclipblend_setClipbox"] = {
      DO {
        double x1 = a[0].num(), y1 = a[1].num(), x2 = a[2].num(), y2 = a[3].num();
        // An empty box still hides the sprite, so it must not look like "off".
        c.t.clip = QRectF(QPointF(qMin(x1, x2), -qMax(y1, y2)), QPointF(qMax(x1, x2), -qMin(y1, y2)));
        if (c.t.clip.width() == 0 && c.t.clip.height() == 0)
          c.t.clip.setWidth(1e-6);
        draw(c);
        return {};
      },
      {"X1", "Y1", "X2", "Y2"}};
  t["xeltallivclipblend_clearClipbox"] = {DO { c.t.clip = {}; draw(c); return {}; }, {}};
  t["xeltallivclipblend_getClipbox"] = {
      DO {
        auto &b = c.t.clip;
        auto k = a[0].str();
        if (b.isNull()) return QString();
        return k == "width" ? b.width() : k == "height" ? b.height() : k == "min x" ? b.left() : k == "min y" ? -b.bottom()
             : k == "max x" ? b.right() : -b.top();
      },
      {"PROP"}};
  t["xeltallivclipblend_setBlend2"] = {
      DO {
        static const QStringList all = {"default", "default behind", "additive", "additive with alpha", "subtract", "subtract with alpha",
                                        "multiply", "invert", "mask", "erase"};
        if (!c.t.stage() && all.contains(a[0].str())) {
          c.t.blend = a[0].str();
          draw(c);
        }
        return {};
      },
      {"BLENDMODE"}};
  t["xeltallivclipblend_setBlend"] = t["xeltallivclipblend_setBlend2"];
  t["xeltallivclipblend_getBlend"] = {DO { return c.t.blend; }, {}};
  // ---- tint and pixel effects
  t["SPtintOnly_tintSprite"] = {
      DO {
        auto n = a[0].str();
        auto x = n == "_myself_" ? &c.t : n == "_stage_" ? &c.vm.stageTarget() : c.vm.findTarget(n);
        if (x) {
          x->tint = cssRgb(a[1]);
          c.vm.changed(*x);
        }
        return {};
      },
      {"TARGET", "COLOR"}};
  t["spritevfx_setEffect"] = {DO { int k = Vfx::find(Vfx::effects(), a[0].str()); if (auto v = k < 0 ? nullptr : vfxOf(c)) { v->set(k, a[1].num()); draw(c); } return {}; }, {"EFFECT", "VALUE"}};
  t["spritevfx_changeEffect"] = {DO { int k = Vfx::find(Vfx::effects(), a[0].str()); if (auto v = k < 0 ? nullptr : vfxOf(c)) { v->set(k, v->fx[k] + a[1].num()); draw(c); } return {}; }, {"EFFECT", "VALUE"}};
  t["spritevfx_getEffect"] = {DO { int k = Vfx::find(Vfx::effects(), a[0].str()); return k >= 0 && c.t.vfx ? c.t.vfx->fx[k] : 0; }, {"EFFECT"}};
  t["spritevfx_animateEffect"] = {DO { tween(c, false, Vfx::find(Vfx::effects(), a[0].str()), a[1].num(), a[2].num(), a[3].str() != "linear"); return {}; }, {"EFFECT", "VALUE", "SECS", "EASE"}};
  t["spritevfx_animateParam"] = {DO { tween(c, true, Vfx::find(Vfx::params(), a[0].str()), a[1].num(), a[2].num(), a[3].str() != "linear"); return {}; }, {"PARAM", "VALUE", "SECS", "EASE"}};
  t["spritevfx_setParam"] = {DO { int k = Vfx::find(Vfx::params(), a[0].str()); if (auto v = k < 0 ? nullptr : vfxOf(c)) { v->setParam(k, a[1].num()); draw(c); } return {}; }, {"PARAM", "VALUE"}};
  t["spritevfx_getParam"] = {DO { int k = Vfx::find(Vfx::params(), a[0].str()); return k < 0 ? 0 : c.t.vfx ? c.t.vfx->param[k] : Vfx().param[k]; }, {"PARAM"}};
  t["spritevfx_setColor"] = {DO { int k = int(Vfx::inks().indexOf(a[0].str())); if (auto v = k < 0 ? nullptr : vfxOf(c)) { v->ink[k] = cssRgb(a[1]); ++v->serial; draw(c); } return {}; }, {"COLORTYPE", "COLOR"}};
  t["spritevfx_getColor"] = {DO { int k = int(Vfx::inks().indexOf(a[0].str())); return k < 0 ? QString() : QColor(c.t.vfx ? c.t.vfx->ink[k] : Vfx().ink[k]).name(); }, {"COLORTYPE"}};
  t["spritevfx_clearEffects"] = {DO { if (c.t.vfx) { c.t.vfx->reset(); draw(c); } return {}; }, {}};
  t["spritevfx_clearAllEffects"] = {DO { for (auto &o : c.vm.order) if (o->vfx) o->vfx->reset(); c.vm.redraw = true; return {}; }, {}};
  t["spritevfx_setGradientSource"] = {
      DO {
        int k = int(QStringList{"luminance", "x", "y"}.indexOf(a[0].str()));
        if (auto v = vfxOf(c)) {
          v->setParam(Vfx::Source, k < 0 ? std::round(a[0].num()) : k);
          draw(c);
        }
        return {};
      },
      {"SOURCE"}};
  t["spritevfx_isWorking"] = {DO { return true; }, {}};
  t["spritevfx_getError"] = {DO { return QString(); }, {}};
}
