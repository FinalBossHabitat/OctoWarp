#pragma once
#include "blocks/blockedit.h"
#include "blocks/blockview.h"

struct DataItem {
  QString id, name;
  int kind = VariableData;
  bool global = false;
};

// What a block says, with the blocks inside of it down to some depth.
QString blockText(const Obj &all, const Obj &block, int depth = 0);
const char *scriptGroup(int group);

QString keyName(QKeyEvent *e); // as the key blocks call it

// Palette and script area in one widget, so blocks can be dragged across.
class Workspace : public QWidget {
  Q_OBJECT
public:
  using Options = QVector<QPair<QString, QString>>;
  // Implemented by the editor.
  std::function<Options(const QString &source, const Obj &block)> options;
  std::function<bool(const QString &op, const QString &id, const Obj &params)>
      monitorShown;
  std::function<QColor(QPoint)> sampler;

  explicit Workspace(QWidget *parent = nullptr);
  void setTarget(const Obj &target, int uid, const QVector<DataItem> &data,
                 const QVector<QPair<QString, QString>> &broadcasts,
                 const QStringList &extensions, bool stage);
  void setGlow(const QSet<QString> &ids);
  void setRunning(const QSet<QString> &ids, QColor color); // outlines the blocks at work
  QImage picture(const std::vector<ScriptP> &of) const;     // of whole scripts
  void showReport(const QString &block, const QString &text);
  void reveal(const QString &block);
  void insert(const Obj &part, QPoint global); // drop external blocks here
  void setWatermark(const QImage &img);
  void refreshPalette();
  void setGrid(bool on) { grid = on; update(); }
  Obj currentBlocks() const { return blocks; }
  QString selectedBlock() const { return selected; }
  void selectBlock(const QString &id) { selected = id; update(); }
  enum Group { Start, Messages, Clones, Events, Custom, Loose };
  struct Script {
    QString root, name, op;
    int group;
  };
  QVector<Script> outline() const; // sorted by group and name
  void setAreas(bool on); // a tinted area behind every script
  void toggleFold(const QString &block);
  void foldAll(bool fold);
  void deleteSelected();
  void zoomBy(double f);
  void resetZoom();
  void scrollToCategory(const QString &id);
  QRect canvasRect() const;
  int paletteWidth() const { return columnW + flyW; }
  void insertPopup(QPoint global); // block search at the mouse

signals:
  void edited(QString label, Obj blocks, Obj comments);
  void runRequested(QString block);
  void draggedOut(Obj part, QPoint global);
  void dragMoved(QPoint global, bool active);
  void request(QString action, QString argument); // new-variable, rename-variable...
  void monitorToggled(QString op, QString id, QJsonObject params, bool on);
  void extensionsWanted();
  void scriptsChanged();
  void listWanted();
  void undoRequested();
  void redoRequested();

protected:
  friend struct SelfTest;
  void paintEvent(QPaintEvent *) override;
  void resizeEvent(QResizeEvent *) override;
  void mousePressEvent(QMouseEvent *e) override;
  void mouseMoveEvent(QMouseEvent *e) override;
  void mouseReleaseEvent(QMouseEvent *e) override;
  void mouseDoubleClickEvent(QMouseEvent *e) override;
  void wheelEvent(QWheelEvent *e) override;
  void keyPressEvent(QKeyEvent *e) override;
  void contextMenuEvent(QContextMenuEvent *e) override;
  void leaveEvent(QEvent *) override;
  bool event(QEvent *e) override;

private:
  static constexpr double flyZoom = .675;
  static constexpr int columnW = 62, flyW = 250; // the categories and the blocks beside them
  struct FlyItem {
    enum { Heading, Button, Block } kind = Block;
    double y = 0, h = 0;
    QString text, action, category;
    ScriptP script;
    Obj part;
    bool check = false;
    QString checkOp, checkId;
    Obj params;
  };
  struct Comment {
    QString id, block, text;
    QRectF rect;
    bool minimized = false;
    bool above = false; // placed above its script, not where the project says
  };
  struct Target {
    enum Kind { None, Next, Stmt, Input, Above } kind = None;
    QString block, name;
    QPointF at;       // world position the dragged block will take
    QRectF highlight; // for inputs
    Shape shape = Shape::Reporter;
  };
  void rebuild(bool everything = false);
  void buildPalette();
  void addBlock(const QString &op, const QString &category, double &y,
                Obj custom = {}, const DataItem *data = nullptr);
  QPointF toWorld(QPointF p) const;
  QPointF toScreen(QPointF w) const;
  QRectF contentBounds() const;
  void clampScroll();
  ScriptP scriptAt(QPointF world, BlockView **block) const;
  ScriptP scriptOf(const QString &block) const;
  void placeNotes();
  QRectF areaOf(const ScriptView &s) const;
  QString foldAt(QPointF world) const;
  void beginDrag(QPointF pos);
  void updateDrag(QPointF pos);
  void endDrag(QPointF pos, QPoint global);
  Target findTarget();
  void commit(const QString &label);
  void editItem(const QString &block, const ViewItem &item, QRectF screen,
                double scale);
  void editText(const QString &block, const ViewItem &item, QRectF screen,
                double scale);
  void pickMenu(const QString &block, const ViewItem &item, QRectF screen);
  void pickKey(const QString &block, const ViewItem &item, QRectF screen);
  void setLiteral(const QString &block, const QString &name, const QString &value,
                  const QString &id = {}, bool live = false);
  void setField(const QString &block, const ViewItem &item, const QString &value,
                const QString &id);
  void blockMenu(const QString &id, QPoint global);
  void canvasMenu(QPoint global);
  void switchMenu(QMenu &menu, const QString &id);
  void dataBlocks(int kind, double &y);
  QVector<Obj> insertable() const;
  void copyBlock(const QString &id);
  void pasteBlock(QPointF world);
  void closeEditor();
  void addComment(const QString &block, QPointF world);
  void editComment(int index);
  QRectF commentScreen(const Comment &c) const;
  void saveComments();
  void drawPalette(QPainter &p);
  void drawHoveredBlock(QPainter &p);
  void drawCanvas(QPainter &p);
  void drawScrollbars(QPainter &p);
  void scrollBy(QPointF pixels, bool palette);
  void glideOn();
  QRectF vBar() const;
  QRectF hBar() const;
  QRectF flyBar() const;
  QRectF zoomButton(int i) const;
  FlyItem *flyAt(QPointF pos);
  const Category *categoryAt(QPointF pos) const;
  QVector<const Category *> visibleCategories() const;

  Obj blocks, comments;
  Obj built;           // the blocks that `scripts` shows
  bool saving = false; // the change being stored was made here
  int uid = 0;
  bool stage = false, grid = true;
  QVector<DataItem> data;
  QVector<QPair<QString, QString>> broadcasts;
  QStringList extensions;
  std::vector<ScriptP> scripts;
  QVector<Comment> notes;
  bool showAreas = true;
  QHash<QString, QRectF> areas; // of scripts with comments above them
  std::vector<FlyItem> fly;
  double flyHeight = 0, flyScroll = 0;
  double columnScroll = 0; // of the categories, when they do not all fit
  QString columnFor;
  double categoryStep(qsizetype count) const;
  QString category = "motion";
  double zoom = .675;
  QPointF scroll{0, 0}; // world coordinate at the canvas' top left
  QHash<int, QPair<QPointF, double>> remembered;
  QSet<QString> glow, running;
  QColor runningColor;
  void savePicture(const std::vector<ScriptP> &of);
  QString selected;
  QImage watermark;

  // Interaction
  enum Mode { Idle, Pressed, Dragging, Panning, BarV, BarH, BarFly, MovingNote,
              SizingNote, FlyPressed } mode = Idle;
  QPointF press, last;
  QString pressBlock;
  bool pressShift = false, pressAlt = false, pressNote = false;
  FlyItem *pressFly = nullptr;
  int hoverFly = -1; // a palette block too long for the palette, shown whole
  int noteIndex = -1;
  QPointF noteGrab;
  Obj dragBlocks;     // workspace without the dragged part
  Obj dragPart;       // the dragged blocks
  QString dragRoot;
  ScriptP dragView, preview;
  QString previewRoot;
  QPointF dragFrom;   // where the dragged script was
  QPointF dragOffset; // cursor to script origin, world units
  bool dragNew = false;
  Target target;

  QPointer<QWidget> editor;
  std::function<void()> finishEdit;
  ColorPicker *picker = nullptr;
  struct {
    QString block, text;
  } report;
  QTimer reportTimer, flashTimer;
  // What is left of a turn of the mouse wheel, so scrolling is smooth.
  QPointF glide;
  bool glidePalette = false;
  QTimer glideTimer;
  QElapsedTimer glideClock;
  QString flash;
  int hoverZoom = -1;
};
