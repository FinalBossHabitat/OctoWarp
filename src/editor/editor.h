#pragma once
#include "runtime/extensions.h"
#include "runtime/gamepad.h"
#include "runtime/video.h"
#include "costumes/paint.h"
#include "editor/sounds.h"
#include "stage/stage.h"
#include "editor/tilelist.h"
#include "editor/update.h"
#include "blocks/workspace.h"

// Visits every block; the callback returns true when it changed one.
void eachBlock(Obj &target, const std::function<bool(Obj &)> &fn);

class Git;
class QLockFile;
class QTemporaryFile;

class Editor : public QMainWindow {
  Q_OBJECT
  friend struct SelfTest;
public:
  explicit Editor(bool headless = false);
  ~Editor() override;
  void load(Project p, const QString &title = {});
  void openFile(const QString &path);
  void openUrl(const QString &address);
  void offerRecovery(); // of work that was not saved before a crash
  void lookForUpdate(bool asked); // asked: by the user, who wants an answer in any case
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
  QMenu *settingsMenu();
  QMenu *fileMenu();
  QMenu *editMenu();
  void helpDialog();
  QWidget *buildLeft();
  void buildTabs(QVBoxLayout *to);
  void buildWorkspace();
  QWidget *buildScriptList();
  void showScriptList(bool on);
  void refreshScriptList();
  AddButton *addAssetPage(TileList *&list, const QString &icon, QWidget *editor);
  void buildCostumePage();
  void moveCostumes(bool away); // into a window of their own, or back into the tab
  void placeCostumes();
  void showCostumes();
  QWidget *front(); // the window in use, for dialogs
  void buildSoundPage();
  void connectAssetList(TileList *list, bool costumes);
  void buildBackpack(QVBoxLayout *to);
  QWidget *buildRight();
  void buildControls();
  QWidget *buildInfo();
  QWidget *buildSpritePanel();
  QWidget *buildStagePanel();
  void applyTheme();
  void arrange(); // choosing in the window itself what is shown, and where
  void layoutStage();
  void setLanguage(const QString &code);
  void refresh();        // everything that depends on the project
  void refreshWorkspace();
  void refreshAssets();
  void refreshSprites();
  void refreshInfo();
  void refreshButtons();
  void tick(int steps = 1);
  void pace(); // makes the steps that are due
  void startClock(); // after the frame rate or the speed changed
  double stepTime() const; // in milliseconds
  double pictureRate() const; // how often in a second the stage is drawn
  bool flowing() const; // whether there are pictures between the steps
  void setSpeed(double times);
  void setFrames(int rate); // 0 for as many as the project makes
  void speedPopup();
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
  QFuture<void> restorePoint; // the one being written
  QString dataDir(const QString &name) const;
  struct Lost {
    QString title, path, file;
    QDateTime when;
  };
  void writeRecovery();
  void clearRecovery();
  QVector<Lost> takeLost(const QString &restoreDir);
  bool recover(const Lost &lost);
  QString recoveryDir, recoveryFile; // without a folder no copies are kept
  std::unique_ptr<QLockFile> recoveryLock;
  QFuture<void> recovery;
  bool recoveryDue = false; // changed since the last copy

  void addSprite(Obj t);
  void addCostume(Obj c, int uid = 0);
  void addSound(Obj s, int uid = 0);
  void removeTarget(int index);
  void askRemoveTarget(int index); // for people, who can press the wrong button
  void duplicateTarget(int index);
  void removeAsset(bool art, int index);
  void duplicateAsset(bool art, int index);
  void exportAsset(bool art, int index);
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
  void recordNew();
  bool importFile(const QString &path);
  void importFiles(const QStringList &paths);
  Obj readAsset(const QString &path); // a costume or a sound; throws a QString
  QRectF pictureBox(const Obj &costume);
  void replaceAsset(bool art, int index);
  void replaceWith(bool art, int index, const QString &path);
  // Everything that fn edits becomes one step to undo.
  void together(const QString &label, const std::function<void()> &fn);
  void paintNew(bool backdrop);
  void uploadHd(bool backdrop);
  void addPicture(const QString &path);
  bool addFont(const QString &path, const QString &as = {}); // as: the missing font it stands for
  void storeFont(const QByteArray &data, QString format, const QString &as);
  void uploadFonts();
  void manageFonts();
  void findMissingFonts();
  void missingFontsDialog(bool opened);
  void downloadFont(const QString &name);
  QStringList missingFonts;
  void offerUpdate(const Release &next);
  void installUpdate(const Release &next);
  Web updates;
  Web::Job updateJob;
  void askUrl();
  QString projectFolder() const; // empty for a project in one file
  void versionsDialog();
  void startVersions();
  void joinProject();
  bool askGitName(Git &git);
  void syncProject();
  Obj soundOf(const QString &name, const Clip &clip); // as MP3 or WAV
  int choose(const QString &title, const QVector<TileList::Tile> &tiles);

  void loadBackpack();
  void saveBackpack();
  void refreshBackpack();
  void addToBackpack(Obj item);
  void useBackpack(int index, QPoint global);
  Obj packAsset(const Obj &asset, const QString &type);

  void costumeTool(const QString &what); // batch changes, see costumebatch.cpp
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

  // Filming the stage, see video.cpp.
  void startVideo();
  void film();
  bool stopVideo(); // the file is whole then
  void keepVideo(); // stops and asks where to
  void refreshVideo();
  std::unique_ptr<QTemporaryFile> videoFile;
  std::unique_ptr<VideoWriter> video;
  QElapsedTimer videoClock;
  double videoNext = 0;

  // Playing with a gamepad, see gamepad.cpp.
  Obj padSettings(); // of the project, or what suits it
  void storePad(const Obj &pad);
  void playWithPad();
  void refreshPad();
  void padDialog();
  Gamepad pad;
  Obj padMap;
  bool padDirty = true, padMouse = false, padTest = false;
  QSet<QString> padKeys; // that it holds down
  QElapsedTimer padClock, padHeld, padRepeat;

  JsExtensions extensions{vm};
  QVector<Change> history;
  int position = 0;
  QString joinLabel;
  bool joining = false, joined = false;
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
  QHash<int, int> soundIndex;
  QHash<int, int> costumeIndex; // drawn in the costume window, whatever scripts switch to
  QWidget *artWindow = nullptr; // holds the costume editor while it is out of its tab
  QTimer clock, autosave, recoveryTimer;
  QElapsedTimer paceClock;
  double nextStep = 0, nextPicture = 0; // when they are due, on that clock
  int frames = 0; // pictures in a second that the user wants, whatever the steps of the project
  bool drawn = false; // something new that no picture shows yet
  int frame = 0;
  int refreshStats(); // the line above the stage
  void refreshVolume(); // the slider comes when the mouse is on the speaker
  void leaveVolume();
  bool volumeNear = false;
  QElapsedTimer sinceCount;
  int pictures = 0, picturesPerSecond = 0;
  QSettings settings{"OctoWarp", "OctoWarp"};
  int volume = 100;

  // Rebuilt with the theme
  QWidget *left = nullptr, *right = nullptr, *menubar = nullptr, *pane = nullptr, *controls = nullptr, *divider = nullptr;
  QLineEdit *title = nullptr, *findBox = nullptr;
  QPushButton *videoButton = nullptr, *padButton = nullptr;
  QPushButton *tabs[4] = {};
  QTreeWidget *variables = nullptr;
  QLineEdit *variableFilter = nullptr;
  QStackedWidget *pages = nullptr;
  Workspace *workspace = nullptr;
  StageView *stage = nullptr;
  PaintEditor *paint = nullptr;
  AddButton *addArt = nullptr;
  QWidget *artSlot = nullptr, *artPanel = nullptr, *artAway = nullptr;
  SoundEditor *sound = nullptr;
  TileList *costumes = nullptr, *sounds = nullptr, *sprites = nullptr, *stageTile = nullptr, *pack = nullptr;
  std::array<QLabel *, 3> stats{}; // pictures per second, mouse, clones
  QLabel *cloneIcon = nullptr;
  QWidget *statsBox = nullptr;
  QWidget *packBody = nullptr;
  QPointer<QWidget> arranger; // while arranging the window
  QPushButton *flag = nullptr, *pause = nullptr, *stopButton = nullptr, *fullButton = nullptr, *speedButton = nullptr, *muteButton = nullptr;
  QSpacerItem *gapBelowStage = nullptr;
  QSlider *volumeSlider = nullptr;
  QLabel *turboLabel = nullptr, *blockLabel = nullptr, *backdropCount = nullptr;
  QLineEdit *nameEdit = nullptr, *xEdit = nullptr, *yEdit = nullptr, *sizeEdit = nullptr, *dirEdit = nullptr;
  QPushButton *showButton = nullptr, *hideButton = nullptr;
  QVector<QWidget *> infoLabels;
  QWidget *infoBox = nullptr;
  std::array<QHBoxLayout *, 4> infoRows{};
  std::array<QLabel *, 3> infoGlyphs{}; // across, up, size
  QPushButton *infoDial = nullptr;
  int infoNarrow = -1; // how it is arranged now
  void arrangeInfo(bool narrow);
  QAction *undoAction = nullptr, *redoAction = nullptr, *turboAction = nullptr;
  QListWidget *results = nullptr;
  QWidget *scriptSide = nullptr;
  QPushButton *scriptButton = nullptr;
  QLineEdit *scriptFilter = nullptr;
  QTreeWidget *scriptTree = nullptr;
  QSet<int> closedGroups; // of the script list
  bool listOpen = false; // the list of scripts
};
