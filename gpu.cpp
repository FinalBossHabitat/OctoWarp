#include "gpu.h"
#include <QOpenGLContext>
#include <QPainter>

GpuStage::GpuStage(VM &v, QWidget *parent, Paint fn) : QOpenGLWidget(parent), vm(v), above(std::move(fn)) {
  setAttribute(Qt::WA_TransparentForMouseEvents);
  setFocusPolicy(Qt::NoFocus);
}
GpuStage::~GpuStage() { clean(); }
void GpuStage::clean() {
  if (!context())
    return;
  makeCurrent();
  for (auto &t : textures)
    glDeleteTextures(1, &t.id);
  textures.clear();
  bytes = 0;
  if (corners)
    glDeleteBuffers(1, &corners);
  corners = 0;
  plain.reset();
  fancy.reset();
  works = false;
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
  works = plain && fancy;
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
  // From the picture's corners to -1..1 of the widget.
  auto t = QTransform::fromScale(size.width(), size.height()) * m *
           QTransform(2. / width(), 0, 0, -2. / height(), -1, 1);
  QMatrix4x4 place(float(t.m11()), float(t.m21()), 0, float(t.dx()), float(t.m12()), float(t.m22()), 0, float(t.dy()), 0, 0, 1, 0, 0, 0, 0, 1);
  (*now)->setUniformValue("place", place);
  glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}
void GpuStage::draw(const Look &l, const QTransform &stage) {
  bool warps = l.fx && (l.fx[FxFisheye] != 0 || l.fx[FxWhirl] != 0 || l.fx[FxPixelate] != 0 || l.fx[FxMosaic] != 0);
  auto &program = l.fx ? fancy : plain;
  if (now != &program) {
    program->bind();
    program->setUniformValue("image", 0);
    now = &program;
  }
  auto &t = texture(*l.image, l.fleeting);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, l.sharp && !warps ? GL_NEAREST : t.fleeting || warps ? GL_LINEAR : GL_LINEAR_MIPMAP_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, l.sharp && !warps ? GL_NEAREST : GL_LINEAR);
  float a = float(l.opacity);
  program->setUniformValue("tint", QVector4D(float(qRed(l.tint)) / 255 * a, float(qGreen(l.tint)) / 255 * a, float(qBlue(l.tint)) / 255 * a, a));
  if (l.fx) {
    float pixel = float(std::fabs(l.fx[FxPixelate]) / 10);
    program->setUniformValue("cells", pixel > 0 ? QSizeF(l.skin.width() / pixel, l.skin.height() / pixel) : QSizeF(0, 0));
    program->setUniformValue("mosaic", float(qBound(1., std::round((std::fabs(l.fx[FxMosaic]) + 10) / 10), 512.)));
    program->setUniformValue("whirl", float(-l.fx[FxWhirl] * M_PI / 180));
    program->setUniformValue("fish", float(qMax(0., (l.fx[FxFisheye] + 100) / 100)));
    program->setUniformValue("hue", float(l.fx[FxColor] / 200));
    program->setUniformValue("bright", float(l.fx[FxBrightness] / 100));
  }
  if (!l.clip.isNull()) {
    double k = devicePixelRatioF();
    auto r = stage.mapRect(l.clip).intersected(area);
    glEnable(GL_SCISSOR_TEST);
    int bottom = int(std::round((height() - r.bottom()) * k)), left = int(std::round(r.left() * k));
    glScissor(left, bottom, qMax(0, int(std::round(r.right() * k)) - left), qMax(0, int(std::round((height() - r.top()) * k)) - bottom));
  }
  blend(l.blend);
  quad(l.place * stage, l.image->size());
  if (!l.clip.isNull())
    glDisable(GL_SCISSOR_TEST);
}
void GpuStage::paintGL() {
  if (!works)
    return;
  ++frame;
  double k = devicePixelRatioF();
  glDisable(GL_SCISSOR_TEST);
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_CULL_FACE);
  glViewport(0, 0, int(std::round(width() * k)), int(std::round(height() * k)));
  glClearColor(1, 1, 1, 1);
  glClear(GL_COLOR_BUFFER_BIT);
  double s = area.width() / vm.opt.width;
  if (!vm.order.empty()) {
    auto stage = QTransform::fromScale(s, s) * QTransform::fromTranslate(area.x(), area.y());
    glEnable(GL_BLEND);
    glActiveTexture(GL_TEXTURE0);
    glBindBuffer(GL_ARRAY_BUFFER, corners);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
    now = nullptr;
    vm.setPenScale(vm.opt.hqPen || vm.finePen ? s * k : 1);
    vm.eachLook(s * k, lerp, [&](const Look &l) { draw(l, stage); });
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
