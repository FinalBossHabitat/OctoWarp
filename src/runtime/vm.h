#pragma once
#include <QPainterPath>
#include "runtime/audio.h"
#include "project/project.h"
#include "blocks/specs.h"
#include "runtime/value.h"
#include "runtime/web.h"
#include <QPainter>
#include "drawing/vector.h"
#include <QtSvg/QSvgRenderer>
#include <functional>
#include <unordered_map>

class VM;
struct Target;
struct Thread;
struct Unit;

// ---------------------------------------------------------------- costumes

struct Costume {
  QString name, key;
  QPointF center; // relative to the image's top left, in stage units
  double resolution = 1;
  bool vector = false, loaded = false;
  bool sharp = false; // may take more memory to stay sharp when enlarged
  QImage bitmap;
  std::shared_ptr<SvgArt> svg;
  QRectF box;
  QSizeF size;
  QHash<int, QImage> levels;
  QFuture<QImage> job; // a level that is being drawn in the background
  int jobLevel = 0;
  static bool later;   // allow that

  void load(Assets &assets);
  // An image at least `scale` times stage size, and its true scale.
  const QImage &raster(double scale, double &actual);
};
using CostumeP = std::shared_ptr<Costume>;

// One picture of the stage, ready to be drawn.
struct Look {
  const QImage *image = nullptr;
  QTransform place; // from pixels of the picture to stage units, y down
  QSizeF skin;
  double opacity = 1;
  const double *fx = nullptr; // effects that are not in the picture yet
  QRgb tint = 0xffffffff;
  QString blend = "default";
  QRectF clip;
  bool fleeting = false, sharp = false; // changes every frame; keep its pixels square
  const struct Vfx *vfx = nullptr; // effects left to the graphics card
  double room = 0, grain = 1;      // space around the skin; pixels per unit of their noise
};

struct SoundDef {
  QString name, key;
  ClipP clip;
  bool loaded = false;
  QFuture<ClipP> job{}; // decoding a long one
};

enum Effect { FxColor, FxFisheye, FxWhirl, FxPixelate, FxMosaic, FxBrightness, FxGhost, FxCount };

// ---------------------------------------------------------------- bytecode

enum class Op : quint16 {
  Push, Pop, GetGlobal, GetLocal, SetGlobal, SetLocal, ChangeGlobal,
  ChangeLocal, Jump, JumpFalse, JumpTrue, RepeatInit, Repeat, ForEachInit,
  ForEach, Yield, Call, Arg, Return, Finish, StopAll, StopScript, Prim, Ext,
  Add, Sub, Mul, Div, Mod, Lt, Gt, Eq, And, Or, Not, Round, HatTest, Report
};
struct Ins {
  Op op;
  quint16 n = 0;
  int a = 0;
};
struct ExtCall {
  QString op, block;
  QStringList names;
};
struct Ctx {
  VM &vm;
  Thread &th;
  Target &t;
};
using Prim = Value (*)(Ctx &, Value *);
struct Var {
  QString id, name;
  Value value;
  bool cloud = false;
};
struct List {
  QString id, name;
  std::vector<Value> items;
  int revision = 0;
};
struct Table {
  QString id, name;
  int rows = 0, cols = 0;
  std::vector<Value> cells; // row by row
  static constexpr int limit = 200000;
  Value &at(int r, int c) { return cells[size_t(r) * size_t(cols) + size_t(c)]; }
  void resize(int r, int c); // keeps what still fits
  bool roomFor(int moreRows, int moreCols) const;
  void insertRow(int at); // does nothing in a full table
  void insertColumn(int at);
  void removeRow(int at);
  void removeColumn(int at);
  bool load(const QString &text); // JSON rows, CSV or TSV
  QString csv() const;
  Arr json() const;
  void fromJson(const Arr &rows, int columns);
};
using TableP = std::shared_ptr<Table>;
using VarP = std::shared_ptr<Var>;
using ListP = std::shared_ptr<List>;

struct Proc;
struct Script {
  std::vector<Ins> code;
  std::vector<Value> pool;
  std::vector<Proc *> procs;
  std::vector<Prim> prims;
  std::vector<ExtCall> exts;
  std::vector<std::pair<int, QString>> marks; // where the code of each block starts
};
struct Proc {
  ProcInfo *info = nullptr;
  QString root;
  Script *script = nullptr;
  bool warp = false;
};
struct HatDef {
  QString op, block, match;
};
// Everything compiled from one version of a sprite's blocks.
struct Unit {
  Obj blocks;
  QVector<HatDef> hats;
  QHash<QString, std::shared_ptr<Script>> scripts;
  QHash<QString, std::shared_ptr<Proc>> procs;
  std::vector<std::unique_ptr<ProcInfo>> infos;
  QSet<QString> edges; // hats that are checked every frame
  bool indexed = false;
};
using UnitP = std::shared_ptr<Unit>;

struct Sprite {
  int uid = 0;
  QString name;
  bool stage = false;
  QVector<CostumeP> costumes;
  QVector<SoundDef> sounds;
  bool assetsChanged = false; // scripts added, removed or renamed some
  UnitP unit;
  QStringList varIds, listIds; // slot order, only ever appended to
};
using SpriteP = std::shared_ptr<Sprite>;

struct Bubble {
  QString text;
  bool think = false;
  int serial = 0;
};
struct Silhouette {
  QImage image;  // premultiplied, one pixel per stage unit
  QPoint origin; // top left relative to the target's rounded position
  QRect tight;   // opaque part, in units from the origin
  int grain = 1; // units for each pixel, more than one for very large targets
};
// Text shown in place of a costume (the Animated Text blocks).
struct TextLook {
  QString text, color = "#575e75", font = "Handwriting", outlineColor = "#000000";
  double width = 480, outline = 0;
  int align = 2; // left, right, centre
  bool shown = false;
  enum Anim { Still, Type, Rainbow, Zoom, Shake } anim = Still;
  double start = 0, delay = 1000 / 15., rainbow = 2000, zoom = 500, shake = 500, force = 100;
  QString full; // what the typing animation is heading for
  struct Line {
    QPainterPath path;
    double x = 0, width = 0;
  };
  QVector<Line> lines;
  QSizeF size;
  QPointF center;
  QString laidOut, drawn;
  QImage image;
  QPointF offset;
  int serial = 0;
  void layout(double now, double scaleX);
  // The cropped image, or the whole skin when effects need its proportions.
  const QImage &render(double now, double scale, bool whole);
};
// Per-pixel effects beyond Scratch's own (the Sprite VFX blocks).
struct Vfx {
  enum Fx { Blur, Motion, Glow, Outline, Chroma, Wave, Ripple, Heat, Glitch, ScrollX, ScrollY, Saturation,
            Contrast, Invert, Posterize, Tint, Noise, Dissolve, Polar, Fluid, Gradient, Ring, Brush, Light, Rim, Bright, FxEnd };
  enum Param { GlowSize, MotionAngle, WaveFrequency, Speed, Grain, Spiral, FlowX, FlowY, FluidScale, Hole, Softness,
               Tail, Stretch, Source, Steps, LightAngle, Falloff, RimSize, ParamEnd };
  enum Ink { GlowInk, OutlineInk, TintInk, EdgeInk, DarkInk, MidInk, BrightInk, LightInk, RimInk, InkEnd };
  double fx[FxEnd], param[ParamEnd];
  QRgb ink[InkEnd];
  double time = 0, flow[2] = {};
  int serial = 0;
  int seen = -1;         // the serial last drawn
  double changedAt = 0;  // and when it changed
  Vfx() { reset(); }
  void reset();
  bool any() const;
  bool moving() const;
  void advance(double seconds);
  double pad() const;
  // Draws src (a skin of this size at some scale) at res pixels per unit,
  // with pad() units of room on every side.
  QImage apply(const QImage &src, QSizeF size, double res) const;
  static int find(const QStringList &names, const QString &name);
  static const QStringList &effects(), &params(), &inks();
  void set(int effect, double v);
  void setParam(int p, double v);
};
struct Pen {
  bool down = false;
  double size = 1, hue = 66.66, sat = 100, bright = 100, alpha = 0;
  double shade = 50;
  QColor color() const;
  void setColor(QColor c);
};
struct Target {
  SpriteP sprite;
  bool original = true;
  double x = 0, y = 0, dir = 90, size = 100, volume = 100;
  double pitch = 0, pan = 0;
  bool visible = true, draggable = false;
  int costume = 0;
  enum Rotation { All, LeftRight, None } rotation = All;
  double fx[FxCount] = {};
  std::vector<VarP> vars;
  std::vector<ListP> lists;
  std::vector<TableP> tables;
  int born = 0; // clones are numbered in the order they were made
  Bubble bubble;
  Pen pen;
  int instrument = 1;
  QString voice = "ALTO";
  QHash<QString, Value> edges;
  // Render caches
  QByteArray silKey, fxKey;
  Silhouette sil;
  QImage fxImage;
  double lastX = 0, lastY = 0, lastDir = 90, lastSize = 100;
  bool lastSeen = false;
  // Extension looks
  double stretchX = 100, stretchY = 100;
  QRgb tint = 0xffffffff;
  QRectF clip; // stage coordinates with y down; null when off
  QString blend = "default";
  std::shared_ptr<TextLook> text;
  std::shared_ptr<Vfx> vfx;
  QByteArray vfxKey;
  QImage vfxImage;
  bool words() const { return text && text->shown; }

  bool stage() const { return sprite->stage; }
  Costume *skin() const {
    return sprite->costumes.isEmpty()
               ? nullptr
               : sprite->costumes[qBound(0, costume, int(sprite->costumes.size()) - 1)]
                     .get();
  }
};
using TargetP = std::shared_ptr<Target>;

struct Frame {
  Script *script;
  int pc, base;
  bool warp;
  Proc *proc;
};
struct Thread {
  TargetP target;
  UnitP unit;
  QString top;
  Script *script = nullptr;
  int pc = 0, base = 0;
  bool warp = false;
  Proc *proc = nullptr;
  std::vector<Frame> frames;
  std::vector<Value> stack;
  bool done = false, waiting = false, clicked = false, report = false;
  std::function<bool(Ctx &, Value &)> poll; // true when the wait is over
  bool drawOnly = false;   // runs only in steps that end in a picture
  bool pollResult = false; // the wait also produces a reporter's value
  Value result;
  QHash<QString, Value> temps; // thread variables
};
using ThreadP = std::shared_ptr<Thread>;

// ---------------------------------------------------------------- monitors

struct Monitor {
  Obj json;
  bool visible = true;
  QPointF pos;
  QSizeF size;
  int scroll = 0, scrollX = 0;
  QString id() const { return json["id"].toString(); }
  QString mode() const { return json["mode"].toString("default"); }
};

struct RuntimeOptions {
  double fps = 30;
  bool turbo = false, interpolate = false, hqPen = false, warpTimer = true,
       infiniteClones = false, removeFencing = false, removeLimits = false;
  int width = 480, height = 360;
  QString username;
};

// What the pen drew since the graphics card last looked, in stage pixels with y down.
struct PenLine {
  float x0, y0, x1, y1, size;
  QRgb color; // not premultiplied
};
struct PenStamp {
  size_t after; // the number of lines that come before it
  Look look;    // its pointers belong to the members below
  QImage image;
  bool plain;   // without Scratch's effects
  double fx[FxCount];
  std::shared_ptr<Vfx> vfx;
};
// Keeps the picture of the pen on the graphics card.
class PenCard {
public:
  virtual ~PenCard() = default;
  virtual void flushPen() = 0; // draws what waits in penLines and penStamps
  // The pixels of at least that part of the stage; area becomes what they cover.
  virtual QImage readPen(QRectF &area) = 0;
};

class ExtensionHost {
public:
  virtual ~ExtensionHost() = default;
  virtual bool has(const QString &op) const = 0;
  virtual Value call(Ctx &ctx, const ExtCall &call, Value *args) = 0;
};

class VM : public QObject {
  Q_OBJECT
public:
  VM();
  ~VM() override;

  void load(const Project &project);
  // Bring live sprites in line with an edited project. Without keys only the
  // set of sprites is compared; with keys those parts of a sprite reload.
  void sync(const Project &project, const QHash<int, QSet<QString>> &changed);
  void redrawTexts(const Project &project); // after a font arrived
  void flush(Project &project) const; // live state back into the JSON
  bool flushAssets(Project &project) const; // costumes and sounds that scripts changed
  bool shaderVfx = false; // the graphics card can draw Vfx

  void greenFlag();
  void stopAll();
  void step(); // one frame
  // Projects can ask for a picture in every second or third step only.
  int perDraw = 1, untilDraw = 0;
  bool drawing() const { return !untilDraw; }
  bool busy() const;
  void setPaused(bool on);
  bool isPaused() const { return paused; }
  // How fast the time of the project passes, with its waits, timer and sounds.
  void setSpeed(double times);
  double speed() const { return pace; }

  ThreadP toggleScript(TargetP target, const QString &block);
  ThreadP runScript(TargetP target, const QString &block, bool report = false);
  std::vector<ThreadP> startHats(const QString &op, const QString &match = {},
                                 Target *only = nullptr, bool restart = true);
  Script *compile(Unit &unit, Target &t, const QString &block,
                  const QString &hat = {});
  QSet<QString> glowing(const Sprite *sprite) const;
  QSet<QString> running(const Sprite *sprite) const; // the block every script is at

  TargetP targetFor(int uid) const;
  Target *findTarget(const QString &name) const;
  Target &stageTarget() const { return *order.front(); }
  int cloneCount() const { return clones; }

  // Input, in stage coordinates
  void mouse(double x, double y, bool down, int button = 0);
  void key(const QString &name, bool down);
  bool keyDown(const QString &name) const;
  void click(double x, double y);
  void answerQuestion(const QString &text);
  QString question;
  bool asking = false;

  // Target operations shared with the editor
  void moveTo(Target &t, double x, double y, bool force = false);
  void setDirection(Target &t, double d);
  void setSize(Target &t, double s);
  void setCostume(Target &t, const Value &v, bool backdrop = false);
  void setCostumeIndex(Target &t, double index);
  void say(Target &t, const QString &text, bool think);
  void goLayer(Target *t, int to);
  TargetP clone(Target &t);
  void removeClone(Target *t);
  int playSound(Target &t, const Value &which);
  void applyAudio(Target &t);
  void changed(const Target &t) {
    if (t.visible)
      redraw = true;
  }

  // Rendering
  void paint(QPainter &p, double scale, double lerp = 1);
  // plain leaves out everything collisions do not see.
  void drawTarget(QPainter &p, Target &t, double scale, double lerp = 1, bool plain = false);
  bool look(Target &t, double scale, double lerp, bool plain, bool gpu, Look &out);
  void eachLook(double scale, double lerp, const std::function<void(const Look &)> &draw);
  bool shape(Target &t, QSizeF &size, QPointF &center); // of the costume or text
  const Silhouette &silhouette(Target &t, bool colors = false);
  QRect extent(Target &t);
  QImage shapeImage(Target &t, const QRect &area, bool colors, int grain);
  Silhouette part(Target &t, const QRect &area, bool colors = false); // in stage pixels
  QRectF bounds(Target &t); // left/bottom/width/height in stage units, y up
  Target *pick(double x, double y, bool draggableOnly = false);
  bool touchesPoint(Target &t, double x, double y);
  bool touches(Target &a, Target &b);
  bool touchingColor(Target &t, QRgb color, const QRgb *mask = nullptr);
  void penLine(Target &t, double x0, double y0, double x1, double y1);
  void penClear();
  void penStamp(Target &t);
  void setPenScale(double scale);
  void drawPen(QPainter &p, const QRectF &area); // that part of the stage
  QImage snapshot(double scale = 1);

  Value monitorValue(const Monitor &m, bool *ok = nullptr);
  List *monitorList(const Monitor &m) const;
  Var *monitorVar(const Monitor &m) const;
  Table *monitorTable(const Monitor &m) const;
  // A table the target can see, by id or else by name.
  Table *findTable(const Target &t, const QString &what) const;
  QString monitorLabel(const Monitor &m) const;
  Monitor *monitor(const QString &op, const Target *t, const Obj &params,
                   const QString &id, bool create);
  void showMonitor(const QString &id, bool on);

  double now() const; // milliseconds of unpaused time
  double timerSeconds() const { return (now() - timerStart) / 1000; }
  void resetTimer() { timerStart = now(); }

  std::vector<TargetP> order; // stage first, then bottom to top
  std::vector<ThreadP> threads;
  QVector<Monitor> monitors;
  RuntimeOptions opt;
  // The user's own wishes, for every project.
  bool finePen = false, smoothImages = false;
  Mixer mixer;
  Recorder mic;
  std::shared_ptr<Assets> assets;
  Web web;
  ExtensionHost *extensions = nullptr;
  bool redraw = false;
  double mouseX = 0, mouseY = 0;
  int mouseButtons = 0;
  QString answer, lastKey;
  QHash<QString, Value> temps; // runtime variables
  QString storage;             // namespace of the storage blocks
  QString storageDir;          // empty keeps stored values in memory
  QHash<QString, QJsonObject> stored;
  double tempo = 60, counter = 0;
  // The pen draws into penLayer, or on the graphics card while there is a penCard.
  void usePenCard(PenCard *card);
  QImage penLayer;
  double penScale = 1;
  bool penUsed = false, penWiped = false; // wiped: the card has to clear its picture first
  PenCard *penCard = nullptr;
  std::vector<PenLine> penLines;
  std::vector<PenStamp> penStamps;
  double loudness();

signals:
  void backdropChanged();
  void micWanted();
  void saveWanted(QString text, QString name);
  void reported(QString block, QString text);

private:
  friend struct Compiler;
  void compileProc(Unit &unit, Target &t, Proc &p);
  void buildSprite(Sprite &s, const Obj &t, const QSet<QString> *keys);
  int slot(Target &t, const QString &id, const QString &name, bool list);
  void loadState(Target &t, const Obj &json);
  void loadData(Target &t, const Obj &json);
  void stepThread(Thread &th);
  void execute(Thread &th);
  void finish(Thread &th);
  void penSurface();
  QPainter &penPainter();
  void endPen();
  UnitP unitOf(Sprite &s);
  void edgeHats();
  QImage effectImage(Target &t, const QImage &img, QSizeF size);
  void resetLooks(Target &t);
  void animateLooks();
  double lastTick = 0;
  friend class Editor; // adds fonts to the ones of the project
  QVector<int> fonts;

  std::unordered_map<int, SpriteP> sprites;
  QSet<QString> keys;
  bool paused = false, micAsked = false;
  double pausedAt = 0, pausedTotal = 0, timerStart = 0;
  double pace = 1, paceFrom = 0, paceSince = 0; // project time and real time at the last change
  double flow() const { return paceFrom + (double(clock.nsecsElapsed()) / 1e6 - paceSince) * pace; }
  QElapsedTimer clock;
  int clones = 0, births = 0;
  std::unique_ptr<QPainter> penDevice;
  QImage scratch;
};

// Primitives by opcode, with the argument names they expect.
struct PrimDef {
  Prim fn;
  QStringList args;
};
const QHash<QString, PrimDef> &primitives();
QString keyNameFromScratch(const Value &v);
double wrapDirection(double d);
