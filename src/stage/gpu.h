#pragma once
#include "runtime/vm.h"
#include <QOpenGLFunctions>
#include <QOpenGLShaderProgram>
#include <QOpenGLWidget>
#include <functional>

// Draws the stage on the graphics card. StageView uses it when it works and
// paints on the processor otherwise.
class GpuStage : public QOpenGLWidget, protected QOpenGLFunctions {
  Q_OBJECT
public:
  using Paint = std::function<void(QPainter &)>;
  GpuStage(VM &vm, QWidget *parent, Paint above);
  ~GpuStage() override;
  QRectF area;      // of the stage inside the widget
  double lerp = 1;
  QString card;     // name of the graphics card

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
  void clean();

  VM &vm;
  Paint above;
  std::unique_ptr<QOpenGLShaderProgram> plain, fancy, effects, *now = nullptr;
  QHash<qint64, Texture> textures;
  qint64 bytes = 0;
  int frame = 0;
  void setVfx(QOpenGLShaderProgram &p, const Look &l);
  GLuint corners = 0;
  bool works = false;
};
