#pragma once
#include "ui.h"
#include "vector.h"

class PaintCanvas;

// Vector and bitmap costume editor. Every change is reported as finished
// costume data; undo is handled by the project history.
class PaintEditor : public QWidget {
  Q_OBJECT
public:
  // A neighbouring costume shown with onion skinning.
  struct Ghost {
    QImage image; // two pixels per stage unit
    QPointF at;
    double opacity = 1;
    bool previous = false;
  };
  explicit PaintEditor(QWidget *parent = nullptr);
  void setCostume(const QString &name, const QByteArray &data, bool vector,
                  QPointF center, double resolution, bool fit = true);
  void clearCostume();
  std::function<QColor(QPoint)> sampler;
  std::function<QVector<Ghost>()> ghosts;

signals:
  void toolWanted(QString name); // a tool that works on many costumes
  void edited(QByteArray data, QString format, QPointF center, int resolution);
  void renamed(QString name);
  void undoRequested();
  void redoRequested();

protected:
  void resizeEvent(QResizeEvent *e) override;

private:
  friend class PaintCanvas;
  void setTool(const QString &tool);
  void refresh();
  void restyle();
  void pickColor(bool outline);
  void convert();
  void buildVectorMenu(QToolButton *button);
  void toolAction(const QString &what);
  QToolButton *action(QBoxLayout *to, const QString &icon, const QString &label,
                      std::function<void()> fn, bool vectorOnly = false);
  PaintCanvas *canvas;
  QWidget *content;
  QLabel *empty;
  QLineEdit *name;
  QPushButton *fillButton, *strokeButton, *convertButton;
  QSpinBox *width;
  QWidget *strokeBox;
  QMap<QString, QToolButton *> tools;
  QVector<QToolButton *> vectorOnly;
  QHash<QToolButton *, QString> icons;
  ColorPicker *picker;
  QColor fill = QColor("#9966ff"), stroke = QColor("#000000");
  bool hasStroke = false;
  QToolButton *onion = nullptr, *snap = nullptr;
  QString brush = "round"; // ribbon, circle, square, star, heart
  bool squareEraser = false;
  QSettings settings{"OctoWarp", "OctoWarp"};
};

class PaintCanvas : public QWidget {
  Q_OBJECT
public:
  explicit PaintCanvas(PaintEditor *editor);
  void load(const QByteArray &data, bool vector, QPointF center, double resolution);
  void fitView() { fitting = true; update(); }
  void setTool(const QString &t);
  void applyFill();
  void applyStroke();
  void group();
  void ungroup();
  void reorder(int step); // -2 back, -1, 1, 2 front
  void copy();
  void paste();
  void removeSelected();
  void flip(bool horizontal);
  void convert();
  void zoomBy(double f);
  void resetView();
  void selectAll();
  void finish(); // closes text entry and floating selections
  void taper();
  void outline(bool text);
  void loadGhosts();
  bool vector = true;
  QString tool = "select";

protected:
  void paintEvent(QPaintEvent *) override;
  void mousePressEvent(QMouseEvent *e) override;
  void mouseMoveEvent(QMouseEvent *e) override;
  void mouseReleaseEvent(QMouseEvent *e) override;
  void wheelEvent(QWheelEvent *e) override;
  void keyPressEvent(QKeyEvent *e) override;

private:
  static constexpr double res = 2; // bitmap pixels per stage unit
  double scale() const;
  QPointF toDoc(QPointF p) const;
  QTransform view() const;
  void emitChange();
  int hit(QPointF p) const;
  QSet<int> withGroup(int index) const;
  QRectF selectionBox() const;
  QVector<QPointF> handles(const QRectF &box) const; // screen positions
  QPen strokePen() const;
  QPointF toPixel(QPointF doc) const { return doc * res + QPointF(480, 360); }
  void floodFill(QPoint at);
  void dropFloating();
  void editText(QPointF doc, int index);
  QPainterPath shape(QPointF a, QPointF b, bool constrain) const;
  QPainterPath brushPath() const; // of the brushes that draw shapes
  QPainterPath rubPath() const;
  QPointF snapped(QPointF move);

  PaintEditor *ui;
  VecDoc doc;
  QImage image;
  QSet<int> selected;
  double zoom = 1;
  QPointF pan;
  int mode = 0; // drag state
  enum { None, Marquee, Move, Scale, Rotate, Draw, Node, Pan, FloatMove };
  int handle = -1, node = -1;
  QPointF start, last;
  VecDoc before;
  QRectF startBox;
  QVector<QPointF> trail;
  QImage beforeImage;
  bool shift = false, changed = false, fitting = false, converting = false;
  QImage floating;
  QPointF floatPos;
  QRectF marquee;
  QVector<PaintEditor::Ghost> ghosts;
  QVector<QLineF> guides;
  QPointer<QLineEdit> entry;
  std::function<void()> finishEntry;
  static QVector<VecItem> clipItems;
  static QImage clipImage;
};
