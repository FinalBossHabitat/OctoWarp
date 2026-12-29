#pragma once
#include "ui/ui.h"
#include "drawing/vector.h"

class PaintCanvas;
class LayerTree;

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
  void setPage(QSize size);
  void finish(); // closes text entry and floating selections
  void setAway(bool on); // in a window of its own
  void paste();
  void focusCanvas();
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
  void filesPasted(QStringList paths); // copied in a file manager
  void arrangeWanted(); // choosing what is shown, and where
  void windowWanted(); // into a window of its own, or back

protected:
  void resizeEvent(QResizeEvent *e) override;

private:
  friend class PaintCanvas;
  friend class LayerTree;
  friend struct SelfTest;
  void showSide();
  void onionMenu(QPoint at);
  QMenu *canvasMenu(QWidget *owner);
  void setTool(const QString &tool);
  void refresh();
  void restyle();
  void pickColor(int which); // fill, outline, 4 the page
  void compact();
  void followSelection(); // hides what needs shapes while none are chosen
  bool gradients(bool outline) const;
  QBrush brush(bool outline, const QRectF &box) const;
  void buildCommands(QVBoxLayout *to);
  void buildTools(QBoxLayout *to, bool across);
  void buildFooter(QHBoxLayout *to);
  void buildSide(QHBoxLayout *to);
  void buildOptions(QVBoxLayout *to);
  void buildMore();
  void openMore(QToolButton *more);
  struct More {
    QString key, art, label, tip;
    bool vector; // only for shapes
  };
  static const QVector<More> &moreTools();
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
  struct Later {
    QWidget *widget;
    std::function<bool()> when;
  };
  QVector<Later> later; // shown for a selection only
  bool tight = false;   // no room for names and lines
  QHash<QToolButton *, QString> icons;
  ColorPicker *picker;
  QColor fill = QColor("#9966ff"), stroke = QColor("#000000");
  bool hasStroke = false;
  QToolButton *onion = nullptr, *snap = nullptr, *windowButton = nullptr;
  struct Option {
    QWidget *box;
    std::function<bool(const QString &tool, bool vector)> when;
  };
  QVector<Option> options;
  QWidget *optionRow = nullptr, *side = nullptr;
  QFrame *moreBox = nullptr; // the open menu while arranging
  QMenu *moreMenu = nullptr;
  LayerTree *layers = nullptr;
  QString lastFamily = "Sans Serif";
  QColor fill2 = QColor("#ffffff"), stroke2 = QColor("#ffffff");
  int fillKind = 0, strokeKind = 0; // solid, across, down, radial
  QComboBox *family = nullptr;
  QSpinBox *smooth = nullptr, *corner = nullptr, *sides = nullptr, *spoke = nullptr, *brushSize = nullptr, *eraserSize = nullptr;
  QToolButton *bold = nullptr, *italic = nullptr;
  QVector<QToolButton *> aligns, joins, caps;
  int align = 0;
  Qt::PenJoinStyle join = Qt::RoundJoin;
  Qt::PenCapStyle cap = Qt::RoundCap;
  bool hollow = false; // bitmap shapes without a filling
  QString nib = "round"; // box, ribbon, shape, circle, square, star, heart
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
  int chosen() const { return vector ? int(selected.size()) : 0; } // shapes
  bool choseGroup() const {
    return vector && std::ranges::any_of(selected, [this](int i) { return i < doc.items.size() && !doc.items[i].groups.isEmpty(); });
  }
  void loadGhosts();
  bool vector = true;
  QString tool = "select";
  QSize page{480, 360}; // as large as the stage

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
  friend class LayerTree;
  friend struct SelfTest;
  static constexpr double res = 2; // bitmap pixels per stage unit
  double scale() const;
  QPointF toDoc(QPointF p) const;
  QTransform view() const;
  void emitChange();
  void fitCostume();
  void drawSheet(QPainter &p) const;
  void drawStroke(QPainter &p) const;
  void drawSelection(QPainter &p) const;
  int hit(QPointF p) const;
  QSet<int> withGroup(int index) const;
  QRectF selectionBox() const;
  QVector<QPointF> handles(const QRectF &box) const; // screen positions
  QPen strokePen(const QRectF &box = {}) const;
  QPen linePen(const QRectF &box = {}) const; // for things that are only a line
  QVector<QPointF> stroke() const; // the drawn trail, smoothed
  QPair<int, bool> lineEnd(QPointF at) const;
  QPointF endPoint(QPair<int, bool> end) const;
  bool trailCloses(QPointF at) const;
  QPointF straight(QPointF at); // where a stroke goes while Shift is held
  void addLine(QPointF at); // drawn with the outline pen
  bool addPoint(QPointF at);
  bool pressSelect(QPointF pos);
  void pressReshape(QPointF pos);
  bool dragMove(QPointF p, Qt::KeyboardModifiers keys);
  void dragScale(QPointF p, Qt::KeyboardModifiers keys);
  void dragRotate(QPointF p);
  void transformSelected(const QTransform &change, QPointF fixed);
  void takeMarquee(const QRectF &r);
  void drawBitmap(QPointF p);
  void endShapeBrush();
  void eraseShapes();
  void addShape(QPointF p);
  void joinTouching(VecItem &item);
  bool pressPoint(QPointF pos); // on a point or one of its handles
  void movePoints(QPointF by, bool alone);
  void setHover(QPointF pos);
  QPointF toPixel(QPointF doc) const { return doc * res + middle(); }
  QPointF middle() const { return {double(page.width()), double(page.height())}; } // of a bitmap costume
  QRectF sheet() const { return {-page.width() / 2., -page.height() / 2., double(page.width()), double(page.height())}; }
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
  enum { None, Marquee, Move, Scale, Rotate, Draw, Node, Lever, Pan, FloatMove };
  int handle = -1, hover = -1;
  QSet<QPair<int, int>> nodes;     // chosen points: item and number of the point
  QPair<int, int> held{-1, -1};    // the point being dragged, or whose handle is
  bool wasChosen = false;
  QPointF start, last;
  VecDoc before;
  QRectF startBox;
  QVector<QPointF> trail;
  QPointF lockAt, lockAlong; // Shift keeps the brush and the eraser on this line
  bool locked = false;
  QPair<int, bool> continued{-1, false}; // the line that the outline pen continues, and whether from its first point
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
  void shareClip(bool picture); // tells other programs, and marks what is ours
  bool takeClip(); // a picture from another program; false when there is nothing to paste here
};

// The shapes and groups of a vector costume as a tree, front ones first.
class LayerTree : public QTreeWidget {
  Q_OBJECT
public:
  LayerTree(PaintCanvas *canvas, PaintEditor *editor);
  void follow(); // shows what the canvas has now

protected:
  void startDrag(Qt::DropActions actions) override;
  void dropEvent(QDropEvent *e) override;
  void contextMenuEvent(QContextMenuEvent *e) override;
  void keyPressEvent(QKeyEvent *e) override;
  void showEvent(QShowEvent *e) override;

private:
  enum { Index = Qt::UserRole, Group };
  void rebuild();
  void mark(); // the selection of the canvas
  void take(); // the selection of the tree
  void arrange(); // the order of the tree
  void hide(QTreeWidgetItem *i, bool on);
  QVector<int> below(QTreeWidgetItem *i) const; // shapes in it
  size_t signature() const;
  PaintCanvas *canvas;
  PaintEditor *ui;
  size_t shown = 0;
  QSet<int> marked;
  bool busy = false;
};
