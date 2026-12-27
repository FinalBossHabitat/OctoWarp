#pragma once
#include "extensions.h"
#include "paint.h"
#include "sounds.h"
#include "stage.h"
#include "workspace.h"

// A flow of selectable tiles: sprites, costumes, sounds, backpack, libraries.
class TileList : public QWidget {
  Q_OBJECT
public:
  struct Tile {
    QString name, detail;
    QPixmap art;
    bool number = false;
    std::function<void(Tile &)> fill; // makes the rest once the tile is seen
  };
  explicit TileList(QSize tile, QWidget *parent = nullptr);
  void setTiles(const QVector<Tile> &t, int selected = -1);
  int tileAt(QPoint p) const;
  QString folderAt(QPoint p) const;
  bool folders = false; // names such as "group//item" form folders
  QStringList folderNames() const;
  QVector<Tile> tiles;
  int selected = -1;
  bool canRemove = true, canMove = true, glow = false;
  int marked = -1;
  bool hasHeightForWidth() const override { return true; }
  int heightForWidth(int w) const override;
  QSize sizeHint() const override { return {tile.width(), heightForWidth(width())}; }

signals:
  void picked(int index);
  void activated(int index);
  void removeWanted(int index);
  void moved(int from, int to);
  void droppedOutside(int index, QPoint global);
  void menuWanted(int index, QPoint global);
  void folderWanted(int index, QString folder);

protected:
  void paintEvent(QPaintEvent *) override;
  void resizeEvent(QResizeEvent *) override;
  void mousePressEvent(QMouseEvent *e) override;
  void mouseMoveEvent(QMouseEvent *e) override;
  void mouseReleaseEvent(QMouseEvent *e) override;
  void mouseDoubleClickEvent(QMouseEvent *e) override;
  void contextMenuEvent(QContextMenuEvent *e) override;
  void leaveEvent(QEvent *) override;
  void keyPressEvent(QKeyEvent *e) override;

private:
  int columns(int w) const;
  struct Cell {
    int tile = -1;
    QString folder;
    int count = 0;
  };
  void arrange();
  QRect cellRect(int cell) const;
  QRect rectOf(int i) const;
  QVector<Cell> cells;
  QVector<int> where; // cell of each tile, -1 inside a closed folder
  QSet<QString> open;
  QString pressedFolder;
  QRect bin(int i) const;
  QSize tile;
  int hover = -1, pressed = -1;
  QPoint pressAt, dragAt;
  bool dragging = false;
};

class Editor : public QMainWindow {
  Q_OBJECT
public:
  explicit Editor(bool headless = false);
  ~Editor() override;
  void load(Project p, const QString &title = {});
  void openFile(const QString &path);
  bool saveTo(const QString &path);
  void edit(const QString &label, int uid, const std::function<void()> &fn);
  void undo();
  void redo();
  void selectTarget(int uid);
  void setTab(int index);
  Project project;
  VM vm;
  int current = 0; // uid
  const bool headless; // no dialogs, and nothing is written to the profile

protected:
  void closeEvent(QCloseEvent *e) override;
  void resizeEvent(QResizeEvent *e) override;
  bool eventFilter(QObject *o, QEvent *e) override;
  void dragEnterEvent(QDragEnterEvent *e) override;
  void dropEvent(QDropEvent *e) override;

private:
  struct Snapshot {
    QVector<Obj> targets;
    QVector<int> uids;
  };
  struct Change {
    QString label;
    Snapshot before, after;
    QHash<int, QSet<QString>> keys;
    int focus = 0;
  };
  Obj &target() { return project.targets[qMax(0, project.indexOf(current))]; }
  bool onStage() { return project.indexOf(current) == 0; }
  Snapshot snapshot() const { return {project.targets, project.uids}; }
  void apply(const Snapshot &from, const Snapshot &to,
             const QHash<int, QSet<QString>> &keys);

  void buildUi();
  QWidget *buildMenuBar();
  QWidget *buildLeft();
  QWidget *buildRight();
  void applyTheme();
  void layoutStage();
  void setLanguage(const QString &code);
  void refresh();        // everything that depends on the project
  void refreshWorkspace();
  void refreshAssets();
  void refreshSprites();
  void refreshInfo();
  void refreshButtons();
  void tick();
  QPixmap thumb(const Obj &costume, QSize size);
  QPixmap soundThumb(QSize size);
  ClipP clipOf(const Obj &sound);

  Workspace::Options menuOptions(const QString &source, const Obj &block);
  void handleRequest(const QString &action, const QString &argument);
  void newData(int kind); // VariableData, ListData or TableData
  void renameData(const QString &id);
  void deleteData(const QString &id);
  void renameBroadcast(const QString &id);
  void blockDialog(const QString &proccode);
  void deleteDefinition(const QString &id);
  void runPalette(const Obj &part);

  bool discard();
  bool save(bool ask);
  void warn(const QString &title, const QString &text);
  void askAboutWeb(const QString &site); // without a site: about downloads as such
  QStringList webQuestions;
  void markModified(bool on = true);
  void restorePoints();
  void writeRestorePoint();
  QString dataDir(const QString &name) const;

  void addSprite(Obj t);
  void addCostume(Obj c, int uid = 0);
  void addSound(Obj s, int uid = 0);
  void removeTarget(int index);
  void duplicateTarget(int index);
  void removeAsset(int index);
  void duplicateAsset(int index);
  void exportAsset(int index);
  void renameAsset(const char *key, int index, const QString &name);
  void renameSprite(int index, const QString &name);
  // Adds the folder commands to a tile menu; the callback gets the new name.
  void folderMenu(QMenu &menu, TileList *list, const QString &name, const std::function<void(QString)> &rename);
  void swapScope(const QString &id);
  QWidget *buildVariables();
  void refreshVariables(bool rebuild);
  void editListValue(const QString &id);
  void editTableValue(const QString &id);
  void adoptData(Obj &target, const Obj &before); // for blocks from other sprites
  void declareExtensions();
  void uploadSprite();
  void uploadCostume(bool backdrop);
  void uploadSound();
  bool importFile(const QString &path);
  void paintNew(bool backdrop);
  void uploadHd(bool backdrop);
  void addPicture(const QString &path);
  bool addFont(const QString &path);
  void uploadFonts();
  void manageFonts();
  Obj soundOf(const QString &name, const Clip &clip); // as MP3 or WAV
  int choose(const QString &title, const QVector<TileList::Tile> &tiles);

  void loadBackpack();
  void saveBackpack();
  void refreshBackpack();
  void addToBackpack(Obj item);
  void useBackpack(int index, QPoint global);
  Obj packAsset(const Obj &asset, const QString &type);

  void costumeTool(const QString &what); // batch changes, see vectortools.cpp
  QVector<PaintEditor::Ghost> ghosts();  // neighbouring costumes for onion skinning
  void extensionLibrary();
  void enableExtension(const QString &id);
  void loadExtensionFile();
  void loadProjectExtensions();
  void advancedDialog();
  void addonsDialog();
  void readConfig();
  void writeConfig();
  void setFullscreen(bool on);
  void directionPopup();
  void find(const QString &text);

  JsExtensions extensions{vm};
  QVector<Change> history;
  int position = 0;
  bool modified = false;
  int tab = 0;
  double stageShare = .4; // of the width of the window, set by dragging the divider
  void setStageWidth(int w);
  void preferencesDialog();
  void applyPreferences();
  QString stageSizeText() const;
  int dragFrom = 0;
  bool fullscreen = false, backpackOpen = false;
  Arr backpack;
  QHash<QString, QPixmap> thumbs;
  QHash<QString, QSizeF> artSizes;
  QHash<int, std::pair<Obj, qsizetype>> counted; // blocks of every target
  QString paintSignature, soundSignature;
  bool smoothMotion = false;
  QHash<int, int> soundIndex, costumeIndex;
  QTimer clock, smooth, autosave;
  QElapsedTimer sinceStep;
  int frame = 0;
  QSettings settings{"OctoWarp", "OctoWarp"};
  int volume = 100;

  // Rebuilt with the theme
  QWidget *left = nullptr, *right = nullptr, *menubar = nullptr, *pane = nullptr, *controls = nullptr, *divider = nullptr;
  QLineEdit *title = nullptr, *findBox = nullptr;
  QPushButton *tabs[4] = {};
  QTreeWidget *variables = nullptr;
  QLineEdit *variableFilter = nullptr;
  QStackedWidget *pages = nullptr;
  Workspace *workspace = nullptr;
  StageView *stage = nullptr;
  PaintEditor *paint = nullptr;
  AddButton *addArt = nullptr;
  SoundEditor *sound = nullptr;
  TileList *costumes = nullptr, *sounds = nullptr, *sprites = nullptr, *stageTile = nullptr, *pack = nullptr;
  QWidget *packBody = nullptr;
  QPushButton *flag = nullptr, *pause = nullptr, *stopButton = nullptr, *fullButton = nullptr, *muteButton = nullptr;
  QSlider *volumeSlider = nullptr;
  QLabel *turboLabel = nullptr, *cloneLabel = nullptr, *blockLabel = nullptr, *backdropCount = nullptr;
  QLineEdit *nameEdit = nullptr, *xEdit = nullptr, *yEdit = nullptr, *sizeEdit = nullptr, *dirEdit = nullptr;
  QPushButton *showButton = nullptr, *hideButton = nullptr;
  QVector<QWidget *> infoLabels;
  QAction *undoAction = nullptr, *redoAction = nullptr, *turboAction = nullptr, *fpsAction = nullptr;
  QListWidget *results = nullptr;
};
