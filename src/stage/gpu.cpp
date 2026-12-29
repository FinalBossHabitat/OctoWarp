#include "stage/gpu.h"
#include <QOpenGLContext>
#include <QPainter>
#include <cmath>
#include <cstddef>

GpuStage::GpuStage(VM &v, QWidget *parent, Paint fn) : QOpenGLWidget(parent), vm(v), above(std::move(fn)) {
  setAttribute(Qt::WA_TransparentForMouseEvents);
  setFocusPolicy(Qt::NoFocus);
}
GpuStage::~GpuStage() { clean(); }
void GpuStage::clean() {
  if (!context())
    return;
  makeCurrent();
  if (vm.penCard == this) { // the processor goes on with the picture of the pen
    if (works && vm.penUsed && QOpenGLContext::currentContext() == context()) {
      drawPen();
      if (pen)
        vm.penLayer = penPixels(QRect(QPoint(), pen->size()));
    }
    vm.usePenCard(nullptr);
  }
  pen.reset();
  seen = {};
  for (auto &t : textures)
    glDeleteTextures(1, &t.id);
  textures.clear();
  bytes = 0;
  if (corners)
    glDeleteBuffers(1, &corners);
  if (ink)
    glDeleteBuffers(1, &ink);
  corners = ink = 0;
  lines.reset();
  plain.reset();
  fancy.reset();
  effects.reset();
  vm.shaderVfx = works = false;
  doneCurrent();
}

static const char *vertexCode = R"(
attribute vec2 corner;
uniform mat4 place;
varying vec2 at;
void main() {
  at = corner;
  gl_Position = place * vec4(corner, 0.0, 1.0);
}
)";
static const char *plainCode = R"(
#ifdef GL_ES
precision highp float;
#endif
varying vec2 at;
uniform sampler2D image;
uniform vec4 tint;
void main() { gl_FragColor = texture2D(image, at) * tint; }
)";
// Lines of the pen, see drawLine in render.cpp. Every corner knows the whole line.
static const char *lineVertexCode = R"(
attribute vec2 spot;
attribute vec4 ends;
attribute float size;
attribute vec4 color;
uniform vec2 pixels;
varying vec2 at;
varying vec4 line;
varying float reach;
varying vec4 paint;
void main() {
  at = spot;
  line = ends;
  reach = (size + 1.0) * 0.5;
  paint = color;
  gl_Position = vec4(spot / pixels * 2.0 - 1.0, 0.0, 1.0);
}
)";
static const char *lineCode = R"(
#ifdef GL_ES
precision highp float;
#endif
varying vec2 at;
varying vec4 line;
varying float reach;
varying vec4 paint;
void main() {
  vec2 d = line.zw - line.xy, p = at - line.xy;
  float along = clamp(dot(p, d) / max(dot(d, d), 0.000001), 0.0, 1.0);
  float a = clamp(reach - length(p - d * along), 0.0, 1.0) * paint.a;
  gl_FragColor = vec4(paint.rgb * a, a);
}
)";
struct LineCorner {
  float x, y, ends[4], size;
  uchar color[4];
};
// The same formulas as VM::effectImage.
static const char *fancyCode = R"(
#ifdef GL_ES
precision highp float;
#endif
varying vec2 at;
uniform sampler2D image;
uniform vec4 tint;
uniform vec2 cells;
uniform float mosaic, whirl, fish, hue, bright;
vec3 toHsv(vec3 c) {
  float v = max(c.r, max(c.g, c.b)), d = v - min(c.r, min(c.g, c.b)), h = 0.0;
  if (d > 0.00001) {
    if (v == c.r) h = (c.g - c.b) / d;
    else if (v == c.g) h = 2.0 + (c.b - c.r) / d;
    else h = 4.0 + (c.r - c.g) / d;
  }
  return vec3(fract(h / 6.0), v > 0.0 ? d / v : 0.0, v);
}
vec3 toRgb(vec3 c) {
  vec3 k = clamp(abs(fract(c.x + vec3(0.0, 2.0, 1.0) / 3.0) * 6.0 - 3.0) - 1.0, 0.0, 1.0);
  return c.z * mix(vec3(1.0), k, c.y);
}
void main() {
  vec2 p = at;
  if (mosaic > 1.0) p = fract(p * mosaic);
  if (cells.x > 0.0) p = (floor(p * cells) + 0.5) / cells;
  if (whirl != 0.0) {
    vec2 d = p - 0.5;
    float f = max(1.0 - length(d) / 0.5, 0.0), a = whirl * f * f, s = sin(a), k = cos(a);
    p = vec2(k * d.x - s * d.y, s * d.x + k * d.y) + 0.5;
  }
  if (fish != 1.0) {
    vec2 d = (p - 0.5) / 0.5;
    float l = length(d);
    if (l > 0.0) p = 0.5 + pow(min(l, 1.0), fish) * max(1.0, l) * d / l * 0.5;
  }
  if (p.x < 0.0 || p.y < 0.0 || p.x > 1.0 || p.y > 1.0) discard;
  vec4 c = texture2D(image, p);
  if (c.a > 0.0) {
    vec3 n = c.rgb / c.a;
    if (hue != 0.0) {
      vec3 t = toHsv(n);
      if (t.z < 0.055) t = vec3(0.0, 1.0, 0.055);
      else if (t.y < 0.09) t = vec3(0.0, 0.09, t.z);
      t.x = fract(t.x + hue);
      n = toRgb(t);
    }
    c.rgb = clamp(n + bright, 0.0, 1.0) * c.a;
  }
  gl_FragColor = c * tint;
}
)";

// The same formulas as Vfx::apply.
static const char *effectsCode = R"(
#ifdef GL_ES
precision highp float;
#endif
varying vec2 at;
uniform sampler2D image;
uniform vec4 tint;
uniform vec3 dye;
uniform vec2 skin, cells, scroll;
uniform float room, time, seed, levels;
uniform float fx[26];
uniform float param[18];
uniform vec4 ink[9];
uniform vec3 blurDisc[24];
uniform vec3 glowDisc[20];
uniform vec2 ring[24];
const float TURN = 6.2831853;
float grain(vec2 p) {
  p = fract(p * vec2(0.1031, 0.1030));
  p += dot(p, p.yx + 33.33);
  return fract((p.x + p.y) * p.x);
}
float noise(vec2 p) {
  vec2 i = floor(p), f = p - i, u = f * f * (3.0 - 2.0 * f);
  return mix(mix(grain(i), grain(i + vec2(1.0, 0.0)), u.x), mix(grain(i + vec2(0.0, 1.0)), grain(i + 1.0), u.x), u.y);
}
float cloud(vec2 p) {
  return (noise(p) + 0.5 * noise(p * 2.1 + vec2(3.1, 7.7)) + 0.25 * noise(p * 4.3 + vec2(8.4, 1.9))) / 1.75;
}
vec4 pick(vec2 p) {
  vec4 c = texture2D(image, p);
  return p.x < 0.0 || p.y < 0.0 || p.x > 1.0 || p.y > 1.0 ? vec4(0.0) : vec4(c.rgb * dye, c.a);
}
vec4 base(vec2 p) {
  vec4 blurred = vec4(0.0), moved = vec4(0.0);
  if (fx[BLUR] > 0.0) {
    blurred = pick(p);
    float sum = 1.0;
    for (int i = 0; i < 24; ++i) {
      float k = exp(-2.0 * blurDisc[i].z * blurDisc[i].z);
      blurred += pick(p + blurDisc[i].xy * fx[BLUR] / skin) * k;
      sum += k;
    }
    blurred /= sum;
  }
  if (fx[MOTION] > 0.0) {
    float a = radians(param[MOTIONANGLE]);
    vec2 way = vec2(sin(a), -cos(a)) * fx[MOTION] / skin;
    for (int i = 0; i < 15; ++i)
      moved += pick(p + way * (float(i) / 14.0 - 0.5));
    moved /= 15.0;
  }
  if (fx[BLUR] > 0.0) return fx[MOTION] > 0.0 ? (blurred + moved) * 0.5 : blurred;
  return fx[MOTION] > 0.0 ? moved : pick(p);
}
vec2 field(vec2 p, float along, float across) {
  if (fx[POLAR] > 0.0)
    return vec2(cos(p.x * TURN) * along * 0.16 + p.y * across, sin(p.x * TURN) * along * 0.16 + p.y * across * 0.7);
  return p * vec2(along, across);
}
float fluid(vec2 p) {
  float s = param[FLUIDSCALE];
  bool polar = fx[POLAR] > 0.0;
  vec2 q = polar ? field(p, s * 2.0, s * 2.2) : field(p, s, s);
  float a = cloud(q + vec2(0.0, time * 0.25)), b = cloud(q + vec2(5.2 - time * 0.2, 1.3));
  float n = cloud(q + 2.5 * vec2(a, b) + vec2(time * 0.1, -time * 0.12));
  if (polar) n = mix(n, 0.5 + 0.5 * sin(p.y * s * 10.0 + n * 14.0 - time * 1.5), 0.55);
  return clamp((n - 0.22) * 1.7, 0.0, 1.0);
}
float mask(float r, float a) {
  float hole = param[HOLE] / 200.0, soft = max(param[SOFTNESS] / 200.0, 0.001), tail = param[TAIL] / 100.0;
  float thick = (0.5 - hole) * (1.0 - tail * fract(a)), outer = 1.0 - smoothstep(0.5 - soft, 0.5, r);
  return outer * (hole + tail >= 0.0001 ? smoothstep(0.5 - thick - soft, 0.5 - thick, r) : 1.0);
}
float luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }
void main() {
  vec2 p0 = (at * (skin + 2.0 * room) - room) / skin, p = p0;
  float t = mod(time, TURN);
  if (fx[POLAR] > 0.0) {
    vec2 d = p - 0.5;
    float r = length(d) * 2.0, a = atan(d.y, d.x) / TURN + 0.5 + r * param[SPIRAL];
    p = mix(p, vec2(fract(a), r), fx[POLAR] / 100.0);
  }
  if ((fx[SCROLLX] != 0.0 || fx[SCROLLY] != 0.0 || param[FLOWX] != 0.0 || param[FLOWY] != 0.0) && p.x >= 0.0 && p.x <= 1.0 && p.y >= 0.0 && p.y <= 1.0)
    p = fract(p + scroll);
  if (fx[WAVE] != 0.0 || fx[RIPPLE] != 0.0) {
    p.x += sin(p.y * param[WAVEFREQUENCY] * TURN + t * 4.0) * fx[WAVE] / 100.0 * 0.05;
    vec2 d = p - 0.5;
    float r = length(d);
    p += d * sin(r * param[WAVEFREQUENCY] * 12.0 - t * 6.0) * fx[RIPPLE] / 100.0 * 0.02 / (r + 0.0001);
  }
  if (fx[HEAT] != 0.0 || fx[GLITCH] > 0.0) {
    float a = sin(p.y * 23.0 + t * 3.0) + 0.5 * sin(p.y * 41.0 - t * 5.0), b = sin(p.x * 19.0 + t * 4.0) + 0.5 * sin(p.x * 37.0 + t * 2.0);
    p += vec2(a, b) * fx[HEAT] / 100.0 * 0.01;
    if (fx[GLITCH] > 0.0) {
      float slice = floor(p.y * 24.0), beat = floor(t * 12.0);
      if (grain(vec2(slice, beat)) < fx[GLITCH] / 100.0 * 0.6)
        p.x += (grain(vec2(beat, slice + 7.0)) - 0.5) * fx[GLITCH] / 100.0 * 0.3;
    }
  }
  vec4 c = base(p);
  if (fx[CHROMA] != 0.0) {
    vec2 off = vec2(fx[CHROMA] / skin.x, 0.0);
    vec4 r = base(p + off), b = base(p - off);
    c = vec4(r.r, c.g, b.b, max(c.a, max(r.a, b.a) * 0.35));
  }
  if (fx[OUTLINE] > 0.0) {
    float m = 0.0;
    for (int i = 0; i < 24; ++i)
      m = max(m, pick(p + ring[i] * fx[OUTLINE] / skin).a);
    c += ink[OUTLINEINK] * m * max(1.0 - c.a, 0.0);
  }
  if (fx[GLOW] > 0.0 && param[GLOWSIZE] > 0.0) {
    float sum = 0.0, power = fx[GLOW] / 100.0;
    for (int i = 0; i < 20; ++i)
      sum += pick(p + glowDisc[i].xy * param[GLOWSIZE] / skin).a * (1.0 - 0.5 * glowDisc[i].z);
    c.rgb = min(c.rgb + ink[GLOWINK].rgb * c.a * 0.2 * min(power, 1.0), c.a);
    c += ink[GLOWINK] * clamp(sum / 13.5 * power, 0.0, 1.0) * (1.0 - c.a);
  }
  float angle = radians(param[LIGHTANGLE]);
  vec2 light = vec2(cos(angle), sin(angle));
  if (fx[LIGHT] > 0.0) {
    float facing = clamp(0.5 + dot(p - 0.5, light), 0.0, 1.0);
    c.rgb = min(c.rgb + ink[LIGHTINK].rgb * mix(1.0, facing, param[FALLOFF] / 100.0) * fx[LIGHT] / 100.0 * c.a, c.a);
  }
  if (fx[RIM] > 0.0 && param[RIMSIZE] > 0.0) {
    float edge = 0.0;
    for (int i = 0; i < 8; ++i) {
      float a = float(i) * 0.78539816;
      vec2 d = vec2(cos(a), sin(a));
      edge = max(edge, (c.a - pick(p + d * param[RIMSIZE] / skin).a) * max(dot(d, light), 0.0));
    }
    c.rgb = min(c.rgb + ink[RIMINK].rgb * clamp(edge * fx[RIM] / 100.0, 0.0, 1.0), c.a);
  }
  bool masked = fx[RING] > 0.0;
  if (c.a > 0.0 || fx[FLUID] > 0.0) {
    float A = c.a;
    vec3 rgb = clamp(c.rgb / max(A, 0.00001), 0.0, 1.0);
    if (fx[FLUID] > 0.0) rgb = mix(rgb, vec3(fluid(p)), fx[FLUID] / 100.0);
    if (fx[GRADIENT] > 0.0) {
      float down = masked ? (0.5 - length(p0 - 0.5)) / max(0.5 - param[HOLE] / 200.0, 0.001) : p.y;
      float by = floor(param[SOURCE] + 0.5), steps = floor(param[STEPS] + 0.5);
      float g = by == 0.0 ? luma(rgb) : clamp(by == 1.0 ? p.x : down, 0.0, 1.0);
      if (steps > 1.5) g = min(floor(g * steps), steps - 1.0) / (steps - 1.0);
      vec3 k = g < 0.5 ? mix(ink[DARKINK].rgb, ink[MIDINK].rgb, g * 2.0) : mix(ink[MIDINK].rgb, ink[BRIGHTINK].rgb, g * 2.0 - 1.0);
      rgb = mix(rgb, k, fx[GRADIENT] / 100.0);
    }
    if (fx[SATURATION] != 0.0 || fx[CONTRAST] != 0.0 || fx[INVERT] > 0.0 || levels > 0.0 || fx[TINT] > 0.0) {
      rgb = (mix(vec3(luma(rgb)), rgb, max(0.0, 1.0 + fx[SATURATION] / 100.0)) - 0.5) * max(0.0, 1.0 + fx[CONTRAST] / 100.0) + 0.5;
      rgb = mix(rgb, 1.0 - rgb, fx[INVERT] / 100.0);
      if (levels > 1.5) rgb = floor(clamp(rgb, 0.0, 1.0) * (levels - 1.0) + 0.5) / (levels - 1.0);
      rgb = mix(rgb, ink[TINTINK].rgb, fx[TINT] / 100.0);
    }
    if (fx[BRIGHT] != 0.0) rgb = clamp(rgb + fx[BRIGHT] / 100.0, 0.0, 1.0);
    if (fx[NOISE] > 0.0) rgb += (grain(floor(at * cells) + seed) - 0.5) * fx[NOISE] / 100.0;
    if (masked || fx[BRUSH] > 0.0) {
      vec2 d = p0 - 0.5;
      float r = length(d), a = atan(d.y, d.x) / TURN + 0.5 + r * 2.0 * param[SPIRAL] + scroll.x;
      float m = masked ? mix(1.0, mask(r, a), fx[RING] / 100.0) : 1.0;
      if (fx[BRUSH] > 0.0) {
        vec2 off = 6.0 / skin;
        float nb = min(min(pick(p + vec2(off.x, 0.0)).a, pick(p - vec2(off.x, 0.0)).a), min(pick(p + vec2(0.0, off.y)).a, pick(p - vec2(0.0, off.y)).a));
        if (masked) {
          float da = 0.005 * param[STRETCH];
          nb = min(nb, min(min(mask(r + 0.012, a), mask(r - 0.012, a)), min(mask(r, a + da), mask(r, a - da))));
        }
        vec2 q = field(p, 40.0 / param[STRETCH], 40.0);
        float n = 0.0, k = 0.5;
        for (int i = 0; i < 4; ++i) {
          n += k * noise(q);
          q = q * 2.03 + vec2(1.7, 9.2);
          k *= 0.5;
        }
        float edge = fx[BRUSH] / 100.0 * (0.3 + 0.7 * (1.0 - nb));
        m *= smoothstep(edge - 0.04, edge + 0.04, n / 0.9375);
      }
      A *= m;
    }
    if (fx[DISSOLVE] > 0.0) {
      float g = param[GRAIN], n = noise(p0 * g) * 0.75 + noise(p0 * g * 2.7 + 13.0) * 0.25, edge = fx[DISSOLVE] / 100.0 * 1.1;
      if (n < edge - 0.1) A = 0.0;
      else if (n < edge) rgb = ink[EDGEINK].rgb;
    }
    c = vec4(clamp(rgb, 0.0, 1.0) * A, A);
  }
  c.a = clamp(c.a, 0.0, 1.0);
  gl_FragColor = vec4(clamp(c.rgb, 0.0, c.a), c.a) * tint.a;
}
)";
// Names for the places in the arrays, taken from the enums themselves.
static QByteArray withNames(const char *code) {
  QByteArray names;
  auto add = [&](const char *name, int value) { names += QByteArray("#define ") + name + " " + QByteArray::number(value) + "\n"; };
#define FX(name, value) add(name, Vfx::value);
  FX("BLUR", Blur) FX("MOTION", Motion) FX("GLOW", Glow) FX("OUTLINE", Outline) FX("CHROMA", Chroma) FX("WAVE", Wave) FX("RIPPLE", Ripple)
  FX("HEAT", Heat) FX("GLITCH", Glitch) FX("SCROLLX", ScrollX) FX("SCROLLY", ScrollY) FX("SATURATION", Saturation) FX("CONTRAST", Contrast)
  FX("INVERT", Invert) FX("TINT", Tint) FX("NOISE", Noise) FX("DISSOLVE", Dissolve) FX("POLAR", Polar) FX("FLUID", Fluid) FX("GRADIENT", Gradient)
  FX("RING", Ring) FX("BRUSH", Brush) FX("LIGHT", Light) FX("RIM", Rim) FX("BRIGHT", Bright)
  FX("GLOWSIZE", GlowSize) FX("MOTIONANGLE", MotionAngle) FX("WAVEFREQUENCY", WaveFrequency) FX("GRAIN", Grain) FX("SPIRAL", Spiral)
  FX("FLOWX", FlowX) FX("FLOWY", FlowY) FX("FLUIDSCALE", FluidScale) FX("HOLE", Hole) FX("SOFTNESS", Softness) FX("TAIL", Tail) FX("STRETCH", Stretch)
  FX("SOURCE", Source) FX("STEPS", Steps) FX("LIGHTANGLE", LightAngle) FX("FALLOFF", Falloff) FX("RIMSIZE", RimSize)
  FX("GLOWINK", GlowInk) FX("OUTLINEINK", OutlineInk) FX("TINTINK", TintInk) FX("EDGEINK", EdgeInk) FX("DARKINK", DarkInk) FX("MIDINK", MidInk)
  FX("BRIGHTINK", BrightInk) FX("LIGHTINK", LightInk) FX("RIMINK", RimInk)
#undef FX
  static_assert(Vfx::FxEnd == 26 && Vfx::ParamEnd == 18 && Vfx::InkEnd == 9);
  return names + code;
}

void GpuStage::initializeGL() {
  initializeOpenGLFunctions();
  connect(context(), &QOpenGLContext::aboutToBeDestroyed, this, &GpuStage::clean, Qt::DirectConnection);
  auto build = [](const char *code) {
    auto p = std::make_unique<QOpenGLShaderProgram>();
    p->addShaderFromSourceCode(QOpenGLShader::Vertex, vertexCode);
    p->addShaderFromSourceCode(QOpenGLShader::Fragment, code);
    p->bindAttributeLocation("corner", 0);
    if (!p->link())
      p.reset();
    return p;
  };
  plain = build(plainCode);
  fancy = build(fancyCode);
  lines = std::make_unique<QOpenGLShaderProgram>();
  lines->addShaderFromSourceCode(QOpenGLShader::Vertex, lineVertexCode);
  lines->addShaderFromSourceCode(QOpenGLShader::Fragment, lineCode);
  int place = 0;
  for (auto name : {"spot", "ends", "size", "color"})
    lines->bindAttributeLocation(name, place++);
  works = lines->link() && plain && fancy;
  // Without it these effects are worked out on the processor.
  effects = build(withNames(effectsCode));
  vm.shaderVfx = works && effects;
  if (effects) {
    effects->bind();
    auto disc = [](int n) {
      QVector<QVector3D> o;
      for (int i = 0; i < n; ++i) {
        float r = std::sqrt((float(i) + .5f) / float(n)), a = (float(i) + .5f) * 2.39996323f;
        o << QVector3D(std::cos(a) * r, std::sin(a) * r, r);
      }
      return o;
    };
    auto blur = disc(24), glow = disc(20);
    QVector<QVector2D> ring;
    for (int i = 0; i < 24; ++i) {
      float a = i < 16 ? float(i) * .39269908f : float(i - 16) * .78539816f + .39269908f, r = i < 16 ? 1 : .5f;
      ring << QVector2D(std::cos(a) * r, std::sin(a) * r);
    }
    effects->setUniformValueArray("blurDisc", blur.constData(), 24);
    effects->setUniformValueArray("glowDisc", glow.constData(), 20);
    effects->setUniformValueArray("ring", ring.constData(), 24);
    effects->release();
  }
  if (!works) {
    QMetaObject::invokeMethod(this, &GpuStage::failed, Qt::QueuedConnection);
    return;
  }
  auto name = reinterpret_cast<const char *>(glGetString(GL_RENDERER));
  card = QString::fromLatin1(name ? name : "");
  const float points[] = {0, 0, 1, 0, 0, 1, 1, 1};
  glGenBuffers(1, &corners);
  glBindBuffer(GL_ARRAY_BUFFER, corners);
  glBufferData(GL_ARRAY_BUFFER, sizeof points, points, GL_STATIC_DRAW);
  glBindBuffer(GL_ARRAY_BUFFER, 0);
  glGenBuffers(1, &ink);
  vm.usePenCard(this);
}
GpuStage::Texture &GpuStage::texture(const QImage &img, bool fleeting) {
  auto &t = textures[img.cacheKey()];
  t.used = frame;
  if (t.id) {
    glBindTexture(GL_TEXTURE_2D, t.id);
    return t;
  }
  auto pixels = img.convertToFormat(QImage::Format_RGBA8888_Premultiplied);
  static GLint most = 0;
  if (!most)
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &most);
  if (pixels.width() > most || pixels.height() > most)
    pixels = pixels.scaled(qMin(pixels.width(), most), qMin(pixels.height(), most), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
  t.fleeting = fleeting;
  t.bytes = pixels.sizeInBytes() * (fleeting ? 3 : 4) / 3;
  bytes += t.bytes;
  glGenTextures(1, &t.id);
  glBindTexture(GL_TEXTURE_2D, t.id);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, pixels.width(), pixels.height(), 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.constBits());
  if (!fleeting)
    glGenerateMipmap(GL_TEXTURE_2D);
  return t;
}
void GpuStage::tidy() {
  auto drop = [&](auto it) {
    glDeleteTextures(1, &it->id);
    bytes -= it->bytes;
    return textures.erase(it);
  };
  for (auto it = textures.begin(); it != textures.end();)
    it = (it->fleeting && it->used < frame) || it->used < frame - 3600 ? drop(it) : std::next(it);
  // Long unused pictures make room when there are too many.
  for (int age = 600; bytes > (512ll << 20) && age > 0; age /= 4)
    for (auto it = textures.begin(); it != textures.end();)
      it = it->used < frame - age ? drop(it) : std::next(it);
}
void GpuStage::blend(const QString &mode) {
  glBlendEquation(GL_FUNC_ADD);
  auto use = [this](GLenum from, GLenum to) { glBlendFuncSeparate(from, to, GL_ONE, GL_ONE_MINUS_SRC_ALPHA); };
  if (mode == "default")
    use(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
  else if (mode.startsWith("additive"))
    use(GL_ONE, GL_ONE);
  else if (mode.startsWith("subtract")) {
    glBlendEquationSeparate(GL_FUNC_REVERSE_SUBTRACT, GL_FUNC_ADD);
    use(GL_ONE, GL_ONE);
  } else if (mode == "multiply")
    use(GL_DST_COLOR, GL_ONE_MINUS_SRC_ALPHA);
  else if (mode.startsWith("invert"))
    use(GL_ONE_MINUS_DST_COLOR, GL_ONE_MINUS_SRC_COLOR);
  else if (mode == "erase")
    use(GL_ZERO, GL_ONE_MINUS_SRC_ALPHA);
  else if (mode == "mask")
    use(GL_ZERO, GL_SRC_ALPHA);
  else if (mode == "default behind")
    use(GL_ONE_MINUS_DST_ALPHA, GL_ONE);
  else
    use(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
}
void GpuStage::quad(const QTransform &m, QSizeF size) {
  // From the picture's corners to -1..1 of the target.
  auto t = QTransform::fromScale(size.width(), size.height()) * m * toView;
  QMatrix4x4 place(float(t.m11()), float(t.m21()), 0, float(t.dx()), float(t.m12()), float(t.m22()), 0, float(t.dy()), 0, 0, 1, 0, 0, 0, 0, 1);
  (*now)->setUniformValue("place", place);
  glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}
void GpuStage::setVfx(QOpenGLShaderProgram &p, const Look &l) {
  auto &v = *l.vfx;
  float fx[Vfx::FxEnd], param[Vfx::ParamEnd];
  std::copy(v.fx, v.fx + Vfx::FxEnd, fx);
  std::copy(v.param, v.param + Vfx::ParamEnd, param);
  QVector4D ink[Vfx::InkEnd];
  for (int i = 0; i < Vfx::InkEnd; ++i)
    ink[i] = QVector4D(float(qRed(v.ink[i])), float(qGreen(v.ink[i])), float(qBlue(v.ink[i])), float(qAlpha(v.ink[i]))) / 255;
  auto part = [](double d) { return float(d - std::floor(d)); };
  p.setUniformValueArray("fx", fx, Vfx::FxEnd, 1);
  p.setUniformValueArray("param", param, Vfx::ParamEnd, 1);
  p.setUniformValueArray("ink", ink, Vfx::InkEnd);
  p.setUniformValue("dye", QVector3D(float(qRed(l.tint)), float(qGreen(l.tint)), float(qBlue(l.tint))) / 255);
  QSizeF skin(qMax(1., l.skin.width()), qMax(1., l.skin.height()));
  p.setUniformValue("skin", skin);
  p.setUniformValue("cells", (skin + QSizeF(2 * l.room, 2 * l.room)) * l.grain);
  p.setUniformValue("scroll", QVector2D(part(-(v.fx[Vfx::ScrollX] / 100 + v.flow[0])), part(v.fx[Vfx::ScrollY] / 100 + v.flow[1])));
  p.setUniformValue("room", float(l.room));
  p.setUniformValue("time", float(v.time));
  p.setUniformValue("seed", float(v.serial % 997) * .1f);
  p.setUniformValue("levels", v.fx[Vfx::Posterize] > 0 ? float(std::round(32 - 30 * v.fx[Vfx::Posterize] / 100)) : 0.f);
}
void GpuStage::draw(const Look &l, const QTransform &stage) {
  bool warps = l.fx && (l.fx[FxFisheye] != 0 || l.fx[FxWhirl] != 0 || l.fx[FxPixelate] != 0 || l.fx[FxMosaic] != 0);
  auto &program = l.vfx ? effects : l.fx ? fancy : plain;
  if (now != &program) {
    program->bind();
    program->setUniformValue("image", 0);
    now = &program;
  }
  auto &t = texture(*l.image, l.fleeting);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, l.sharp && !warps ? GL_NEAREST : t.fleeting || warps || l.vfx ? GL_LINEAR : GL_LINEAR_MIPMAP_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, l.sharp && !warps ? GL_NEAREST : GL_LINEAR);
  float a = float(l.opacity);
  program->setUniformValue("tint", QVector4D(float(qRed(l.tint)) / 255 * a, float(qGreen(l.tint)) / 255 * a, float(qBlue(l.tint)) / 255 * a, a));
  if (l.vfx)
    setVfx(*program, l);
  else if (l.fx) {
    float pixel = float(std::fabs(l.fx[FxPixelate]) / 10);
    program->setUniformValue("cells", pixel > 0 ? QSizeF(l.skin.width() / pixel, l.skin.height() / pixel) : QSizeF(0, 0));
    program->setUniformValue("mosaic", float(qBound(1., std::round((std::fabs(l.fx[FxMosaic]) + 10) / 10), 512.)));
    program->setUniformValue("whirl", float(-l.fx[FxWhirl] * M_PI / 180));
    program->setUniformValue("fish", float(qMax(0., (l.fx[FxFisheye] + 100) / 100)));
    program->setUniformValue("hue", float(l.fx[FxColor] / 200));
    program->setUniformValue("bright", float(l.fx[FxBrightness] / 100));
  }
  if (!l.clip.isNull()) {
    auto r = (stage * toView).mapRect(l.clip.intersected(QRectF(0, 0, vm.opt.width, vm.opt.height)));
    auto pixel = [](double at, int all) { return int(std::round((at + 1) / 2 * all)); };
    glEnable(GL_SCISSOR_TEST);
    int left = pixel(r.left(), port.width()), low = pixel(r.top(), port.height());
    glScissor(left, low, qMax(0, pixel(r.right(), port.width()) - left), qMax(0, pixel(r.bottom(), port.height()) - low));
  }
  blend(l.blend);
  // The effects may reach past the edges of the picture.
  QSizeF pixels = l.image->size();
  if (l.vfx)
    pixels = {pixels.width() * (1 + 2 * l.room / qMax(1e-6, l.skin.width())), pixels.height() * (1 + 2 * l.room / qMax(1e-6, l.skin.height()))};
  quad(l.place * stage, pixels);
  if (!l.clip.isNull())
    glDisable(GL_SCISSOR_TEST);
}
void GpuStage::useCorners() {
  glBindBuffer(GL_ARRAY_BUFFER, corners);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
  now = nullptr;
}
void GpuStage::layer(GLuint id, const QTransform &stage, bool square) {
  plain->bind();
  now = &plain;
  plain->setUniformValue("image", 0);
  plain->setUniformValue("tint", QVector4D(1, 1, 1, 1));
  glBindTexture(GL_TEXTURE_2D, id);
  for (auto way : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER})
    glTexParameteri(GL_TEXTURE_2D, way, square ? GL_NEAREST : GL_LINEAR);
  blend("default");
  quad(stage, QSizeF(vm.opt.width, vm.opt.height));
}
void GpuStage::drawLines(int first, int count) {
  if (!count)
    return;
  lines->bind();
  lines->setUniformValue("pixels", QSizeF(port));
  glBindBuffer(GL_ARRAY_BUFFER, ink);
  const std::pair<int, size_t> parts[] = {{2, offsetof(LineCorner, x)}, {4, offsetof(LineCorner, ends)}, {1, offsetof(LineCorner, size)}, {4, offsetof(LineCorner, color)}};
  for (GLuint i = 0; i < 4; ++i) {
    glEnableVertexAttribArray(i);
    glVertexAttribPointer(i, parts[i].first, i == 3 ? GL_UNSIGNED_BYTE : GL_FLOAT, i == 3, sizeof(LineCorner), reinterpret_cast<const void *>(parts[i].second));
  }
  blend("default");
  glDrawArrays(GL_TRIANGLES, first * 6, count * 6);
  for (GLuint i = 1; i < 4; ++i)
    glDisableVertexAttribArray(i);
  useCorners();
}
// Brings the picture of the pen up to date.
void GpuStage::drawPen() {
  if (!vm.penUsed)
    return;
  GLint most = 0;
  glGetIntegerv(GL_MAX_TEXTURE_SIZE, &most);
  QSize want(qBound(1, int(std::ceil(vm.opt.width * vm.penScale)), int(most)), qBound(1, int(std::ceil(vm.opt.height * vm.penScale)), int(most)));
  bool fresh = !pen || pen->size() != want;
  if (!fresh && !vm.penWiped && vm.penLines.empty() && vm.penStamps.empty())
    return;
  seen = {};
  glDisable(GL_SCISSOR_TEST);
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_CULL_FACE);
  glEnable(GL_BLEND);
  glActiveTexture(GL_TEXTURE0);
  std::unique_ptr<QOpenGLFramebufferObject> old;
  if (fresh) {
    old = std::move(pen);
    pen = std::make_unique<QOpenGLFramebufferObject>(want);
    if (!pen->isValid()) { // the processor takes over
      pen = std::move(old);
      works = false;
      QMetaObject::invokeMethod(this, &GpuStage::failed, Qt::QueuedConnection);
      glBindFramebuffer(GL_FRAMEBUFFER, defaultFramebufferObject());
      return;
    }
  }
  pen->bind();
  port = want;
  glViewport(0, 0, port.width(), port.height());
  toView = QTransform(2. / vm.opt.width, 0, 0, 2. / vm.opt.height, -1, -1);
  if (fresh || vm.penWiped) {
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT);
  }
  useCorners();
  if (fresh && !vm.penWiped) { // what was there before
    if (old)
      layer(old->texture(), {}, false);
    else if (!vm.penLayer.isNull())
      layer(texture(vm.penLayer, true).id, {}, false);
  }
  vm.penLayer = {};
  vm.penWiped = false;
  if (!vm.penLines.empty()) {
    std::vector<LineCorner> all;
    all.reserve(vm.penLines.size() * 6);
    float kx = float(port.width()) / float(vm.opt.width), ky = float(port.height()) / float(vm.opt.height), k = float(vm.penScale);
    for (auto &l : vm.penLines) {
      float ax = l.x0 * kx, ay = l.y0 * ky, bx = l.x1 * kx, by = l.y1 * ky, size = l.size * k;
      float dx = bx - ax, dy = by - ay, len = std::hypot(dx, dy), room = size / 2 + 1.5f;
      dx = len > 0 ? dx / len * room : room;
      dy = len > 0 ? dy / len * room : 0;
      LineCorner c{0, 0, {ax, ay, bx, by}, size, {uchar(qRed(l.color)), uchar(qGreen(l.color)), uchar(qBlue(l.color)), uchar(qAlpha(l.color))}};
      auto add = [&](float x, float y) {
        c.x = x;
        c.y = y;
        all.push_back(c);
      };
      for (int i : {0, 1, 2, 2, 1, 3}) {
        float side = i & 1 ? 1.f : -1.f;
        i < 2 ? add(ax - dx - dy * side, ay - dy + dx * side) : add(bx + dx - dy * side, by + dy + dx * side);
      }
    }
    glBindBuffer(GL_ARRAY_BUFFER, ink);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(all.size() * sizeof(LineCorner)), all.data(), GL_STREAM_DRAW);
    useCorners();
  }
  size_t done = 0;
  for (auto &s : vm.penStamps) {
    drawLines(int(done), int(s.after - done));
    done = s.after;
    s.look.image = &s.image;
    s.look.fx = s.plain ? nullptr : s.fx;
    s.look.vfx = s.vfx.get();
    draw(s.look, {});
  }
  drawLines(int(done), int(vm.penLines.size() - done));
  vm.penLines.clear();
  vm.penStamps.clear();
  glDisableVertexAttribArray(0);
  glBindBuffer(GL_ARRAY_BUFFER, 0);
  glBindTexture(GL_TEXTURE_2D, 0);
  plain->release();
  now = nullptr;
  glBlendEquation(GL_FUNC_ADD);
  glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
  glBindFramebuffer(GL_FRAMEBUFFER, defaultFramebufferObject());
}
void GpuStage::flushPen() {
  makeCurrent();
  ++frame;
  if (works)
    drawPen();
  tidy();
  doneCurrent();
  vm.penLines.clear();
  vm.penStamps.clear();
}
QImage GpuStage::penPixels(const QRect &part) {
  QImage out(part.size(), QImage::Format_RGBA8888_Premultiplied);
  pen->bind();
  glPixelStorei(GL_PACK_ALIGNMENT, 4);
  glReadPixels(part.x(), part.y(), part.width(), part.height(), GL_RGBA, GL_UNSIGNED_BYTE, out.bits());
  glBindFramebuffer(GL_FRAMEBUFFER, defaultFramebufferObject());
  return out.convertToFormat(QImage::Format_ARGB32_Premultiplied);
}
QImage GpuStage::readPen(QRectF &part) {
  bool current = QOpenGLContext::currentContext() == context();
  if (!current)
    makeCurrent();
  if (works)
    drawPen();
  if (pen) {
    QRect all(QPoint(), pen->size());
    double kx = double(all.width()) / vm.opt.width, ky = double(all.height()) / vm.opt.height;
    auto want = QRectF(part.x() * kx, part.y() * ky, part.width() * kx, part.height() * ky).toAlignedRect().intersected(all);
    if (seen.isNull() || !seenAt.contains(want)) {
      // Who asks a second time about the same picture gets all of it.
      seenAt = seen.isNull() ? want : all;
      seen = penPixels(seenAt);
    }
    part = QRectF(seenAt.x() / kx, seenAt.y() / ky, seenAt.width() / kx, seenAt.height() / ky);
  }
  if (!current)
    doneCurrent();
  return seen;
}
void GpuStage::paintGL() {
  if (!works)
    return;
  ++frame;
  double k = devicePixelRatioF(), s = area.width() / vm.opt.width;
  if (!vm.order.empty()) {
    vm.setPenScale(vm.opt.hqPen || vm.finePen ? s * k : 1);
    drawPen();
  }
  glDisable(GL_SCISSOR_TEST);
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_CULL_FACE);
  port = {int(std::round(width() * k)), int(std::round(height() * k))};
  toView = QTransform(2. / width(), 0, 0, -2. / height(), -1, 1);
  glViewport(0, 0, port.width(), port.height());
  glClearColor(1, 1, 1, 1);
  glClear(GL_COLOR_BUFFER_BIT);
  if (!vm.order.empty()) {
    auto stage = QTransform::fromScale(s, s) * QTransform::fromTranslate(area.x(), area.y());
    glEnable(GL_BLEND);
    glActiveTexture(GL_TEXTURE0);
    useCorners();
    vm.eachLook(s * k, lerp, [&](const Look &l) {
      if (l.image)
        draw(l, stage);
      else if (pen) // enlarged pixels stay square, like in Scratch
        layer(pen->texture(), stage, s * k * vm.opt.width > pen->width() * 1.01);
    });
    glDisableVertexAttribArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindTexture(GL_TEXTURE_2D, 0);
    if (now)
      (*now)->release();
    glBlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    tidy();
  }
  QPainter p(this);
  p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
  above(p);
}
