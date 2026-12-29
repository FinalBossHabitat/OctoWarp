#pragma once
#include "runtime/vm.h"
#include <QOpenGLFramebufferObject>
#include <QOpenGLFunctions>
#include <QOpenGLShaderProgram>
#include <QOpenGLWidget>
#include <functional>

// Draws the stage on the graphics card. StageView uses it when it works and
// paints on the processor otherwise.
class GpuStage : public QOpenGLWidget, protected QOpenGLFunctions, public PenCard {
  Q_OBJECT
public:
  using Paint = std::function<void(QPainter &)>;
  GpuStage(VM &vm, QWidget *parent, Paint above);
  ~GpuStage() override;
  QRectF area;      // of the stage inside the widget
  double lerp = 1;
  QString card;     // name of the graphics card
  void flushPen() override;
  QImage readPen(QRectF &area) override;

signals:
  void failed();

protected:
  void initializeGL() override;
  void paintGL() override;

private:
  struct Texture {
    GLuint id = 0;
    qint64 bytes = 0;
    int used = 0;
    bool fleeting = false;
  };
  Texture &texture(const QImage &img, bool fleeting);
  void blend(const QString &mode);
  void draw(const Look &l, const QTransform &stage);
  void quad(const QTransform &m, QSizeF size);
  void tidy();
  void useCorners();
  void layer(GLuint id, const QTransform &stage, bool square); // a picture as large as the stage
  void drawPen();
  void drawLines(int first, int count);
  QImage penPixels(const QRect &part);
  void clean();

  VM &vm;
  Paint above;
  std::unique_ptr<QOpenGLShaderProgram> plain, fancy, effects, lines, *now = nullptr;
  QHash<qint64, Texture> textures;
  qint64 bytes = 0;
  int frame = 0;
  void setVfx(QOpenGLShaderProgram &p, const Look &l);
  GLuint corners = 0, ink = 0;
  QTransform toView; // from where things are drawn to -1..1
  QSize port;        // pixels of the target
  std::unique_ptr<QOpenGLFramebufferObject> pen; // its first row is the top
  QImage seen;       // pixels of the pen that were read, and where
  QRect seenAt;
  bool works = false;
};
