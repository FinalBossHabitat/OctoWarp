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
  void listFonts();
  void useFont(const QString &name); // for the selected text and what comes next
  std::function<QColor(QPoint)> sampler;
  std::function<QVector<Ghost>()> ghosts;
  std::function<QStringList()> fonts; // of the project

signals:
  void fontsWanted(bool upload);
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
  void pickColor(int which); // fill, outline, second colour of fill and outline
  QBrush brush(bool outline, const QRectF &box) const;
  void buildOptions(QVBoxLayout *to);
  void buildVectorTools(QBoxLayout *to);
  void showOptions();
  void adopt(const VecItem &item); // takes over its colours and font
  void convert();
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
  struct Option {
    QWidget *box;
    std::function<bool(const QString &tool, bool vector)> when;
  };
  QVector<Option> options;
  QWidget *optionRow = nullptr, *side = nullptr;
  QString lastFamily = "Sans Serif";
  QColor fill2 = QColor("#ffffff"), stroke2 = QColor("#ffffff");
  QComboBox *fillKind = nullptr, *strokeKind = nullptr, *family = nullptr; // kinds: solid, across, down, radial
  QPushButton *fill2Button = nullptr, *stroke2Button = nullptr;
  QSpinBox *smooth = nullptr, *corner = nullptr, *sides = nullptr, *spoke = nullptr;
  QToolButton *bold = nullptr, *italic = nullptr;
  QVector<QToolButton *> aligns, joins, caps;
  int align = 0;
  Qt::PenJoinStyle join = Qt::RoundJoin;
  Qt::PenCapStyle cap = Qt::RoundCap;
  bool hollow = false; // bitmap shapes without a filling
  QString nib = "round"; // box, ribbon, circle, square, star, heart
  bool squareEraser = false;
  QSettings settings{"OctoWarp", "OctoWarp"};
};

class PaintCanvas : public QWidget {
  Q_OBJECT
public:
  explicit PaintCanvas(PaintEditor *editor);
  void load(const QByteArray &data, bool vector, QPointF center, double resolution);
  void forget() { selected.clear(); nodes.clear(); hover = -1; }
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
  void combine(const QString &how);
  void center();
  void bend(bool curved);
  void restroke(); // joins and ends of the selection
  void restyleText();
  void blend(const QString &mode);
  bool hasText() const;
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
  void mouseDoubleClickEvent(QMouseEvent *e) override;
  void leaveEvent(QEvent *) override;
  bool eventFilter(QObject *o, QEvent *e) override;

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
  QPen strokePen(const QRectF &box = {}) const;
  QPen linePen(const QRectF &box = {}) const; // for things that are only a line
  QVector<QPointF> stroke() const; // the drawn trail, smoothed
  QPainterPath penPath(bool closed, bool hover) const;
  void finishPen(bool closed);
  bool addPoint(QPointF at);
  bool pressPoint(QPointF pos); // on a point or one of its handles
  void movePoints(QPointF by, bool alone);
  void setHover(QPointF pos);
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
  enum { None, Marquee, Move, Scale, Rotate, Draw, Node, Lever, Pan, FloatMove, PenDrag };
  int handle = -1, hover = -1;
  QSet<QPair<int, int>> nodes;     // chosen points: item and number of the point
  QPair<int, int> held{-1, -1};    // the point being dragged, or whose handle is
  bool wasChosen = false;
  QPointF start, last;
  VecDoc before;
  QRectF startBox;
  QVector<QPointF> trail;
  QVector<QPair<QPointF, QPointF>> pen; // points and the handles that leave them
  QImage beforeImage;
  bool shift = false, changed = false, fitting = false, converting = false;
  QImage floating;
  QPointF floatPos;
  QRectF marquee;
  QVector<PaintEditor::Ghost> ghosts;
  QVector<QLineF> guides;
  QPointer<QTextEdit> entry;
  int editing = -1; // the text that is being typed
  std::function<void()> finishEntry, restyleEntry;
  static QVector<VecItem> clipItems;
  static QImage clipImage;
};
