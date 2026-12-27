#include "playback.h"
#include <QtConcurrent>
#include <QtWidgets>
#include <cmath>

struct Spec {
  QString op, label, key, value;
  int type = 4;
};
const QList<Spec> blockSpecs = {
    {"event_whenflagclicked", "when  ⚑  clicked", {}, {}},
    {"motion_movesteps", "move % steps", "STEPS", "10"},
    {"motion_turnright", "turn clockwise % °", "DEGREES", "15"},
    {"motion_turnleft", "turn left % °", "DEGREES", "15"},
    {"motion_changexby", "change x by %", "DX", "10"},
    {"motion_changeyby", "change y by %", "DY", "10"},
    {"motion_setx", "set x to %", "X", "0"},
    {"motion_sety", "set y to %", "Y", "0"},
    {"looks_say", "say %", "MESSAGE", "Hello!", 10},
    {"looks_show", "show", {}, {}},
    {"looks_hide", "hide", {}, {}},
    {"looks_setsizeto", "set size to % percent", "SIZE", "100"},
    {"control_wait", "wait % seconds", "DURATION", "1", 5}};
QColor color(QString op) {
  static QHash<QString, QColor> colors = {
      {"motion", QColor("#4c97ff")},  {"event", QColor("#ffbf00")},
      {"looks", QColor("#9966ff")},   {"control", QColor("#ffab19")},
      {"sensing", QColor("#209fbc")}, {"operator", QColor("#34a570")},
      {"sound", QColor("#cf63cf")},   {"data", QColor("#ed6a35")}};
  return colors.value(op.section('_', 0, 0), QColor("#55708a"));
}
QString literal(const Obj b, QString key) {
  return b["inputs"]
      .toObject()
      .value(key)
      .toArray()
      .at(1)
      .toArray()
      .at(1)
      .toVariant()
      .toString();
}
QString caption(const Obj b) {
  auto op = b["opcode"].toString();
  for (auto s : blockSpecs)
    if (s.op == op)
      return s.label.replace("%", "  " + literal(b, s.key) + "  ");
  auto str = op.section('_', 1).replace('_', ' ');
  if (str.isEmpty())
    str = op;
  for (auto f : b["fields"].toObject())
    str += "   " + f.toArray().at(0).toVariant().toString();
  for (auto k : b["inputs"].toObject().keys())
    if (!literal(b, k).isEmpty())
      str += "   " + literal(b, k);
  return str;
}
class Tile : public QGraphicsItem {
public:
  QString id, label;
  QColor fill;
  QRectF rect;
  bool hat;
  Tile(QString key, const Obj b, QGraphicsItem *parent)
      : QGraphicsItem(parent), id(key), label(caption(b)),
        fill(color(b["opcode"].toString())),
        hat(b["opcode"].toString().startsWith("event_when")) {
    label = QFontMetrics(qApp->font()).elidedText(label, Qt::ElideRight, 520);
    rect = {0, 0,
            qreal(32 + QFontMetrics(qApp->font()).horizontalAdvance(label)),
            39};
    setFlag(ItemIsSelectable);
    setCursor(Qt::PointingHandCursor);
    setToolTip(QJsonDocument(b).toJson().left(2048));
  }
  QRectF boundingRect() const override { return rect.adjusted(-4, -16, 4, 9); }
  QPainterPath shape() const override {
    QPainterPath p;
    p.addRect(rect);
    return p;
  }
  void paint(QPainter *p, const QStyleOptionGraphicsItem *,
             QWidget *) override {
    QPainterPath a;
    a.addRoundedRect(rect, 7, 7);
    QPainterPath tab;
    tab.addRoundedRect(18, 34, 25, 10, 4, 4);
    a = a.united(tab);
    if (hat) {
      QPainterPath arc;
      arc.addEllipse(0, -12, 89, 33);
      a = a.united(arc);
    } else
      a = a.subtracted(tab.translated(0, -39));
    p->setPen(QPen(isSelected() ? QColor("#fff477") : fill.darker(115),
                   isSelected() ? 3 : 1));
    p->setBrush(fill);
    p->drawPath(a);
    p->setPen(Qt::white);
    p->drawText(rect, Qt::AlignCenter, label);
  }
};
class Canvas : public QGraphicsView {
public:
  QGraphicsScene scene;
  std::function<void(QString, QPointF)> moved;
  std::function<void()> edit;
  QGraphicsItem *stack = nullptr;
  QPointF start;
  Canvas() {
    setScene(&scene);
    setAlignment(Qt::AlignLeft | Qt::AlignTop);
    setRenderHint(QPainter::Antialiasing);
    setDragMode(ScrollHandDrag);
    setTransformationAnchor(AnchorUnderMouse);
  }
  void drawBackground(QPainter *p, const QRectF &r) override {
    p->fillRect(r, QColor("#1e1e1e"));
    p->setPen(QPen(QColor("#383838"), 2));
    for (int x = int(r.left() / 20) * 20; x < r.right(); x += 20)
      for (int y = int(r.top() / 20) * 20; y < r.bottom(); y += 20)
        p->drawPoint(x, y);
  }
  void mousePressEvent(QMouseEvent *e) override {
    stack = nullptr;
    if (auto tile = dynamic_cast<Tile *>(itemAt(e->pos()))) {
      scene.clearSelection();
      tile->setSelected(true);
      stack = tile->parentItem();
      start = mapToScene(e->pos()) - stack->pos();
      return;
    }
    QGraphicsView::mousePressEvent(e);
  }
  void mouseMoveEvent(QMouseEvent *e) override {
    if (stack)
      stack->setPos(mapToScene(e->pos()) - start);
    else
      QGraphicsView::mouseMoveEvent(e);
  }
  void mouseReleaseEvent(QMouseEvent *e) override {
    if (stack) {
      auto group = stack;
      stack = nullptr;
      moved(group->data(0).toString(), group->pos());
    } else
      QGraphicsView::mouseReleaseEvent(e);
  }
  void mouseDoubleClickEvent(QMouseEvent *e) override {
    if (dynamic_cast<Tile *>(itemAt(e->pos())))
      edit();
  }
  QString selected() {
    auto items = scene.selectedItems();
    return items.isEmpty() ? QString() : static_cast<Tile *>(items.first())->id;
  }
  void display(const Obj blocks, QString focus = {}) {
    stack = nullptr;
    scene.clear();
    QSet<QString> seen;
    QGraphicsItem *active = nullptr;
    for (auto it = blocks.begin(); it != blocks.end(); ++it) {
      const auto root = it.value().toObject();
      if (!root["topLevel"].toBool())
        continue;
      auto group = scene.addRect(QRectF(), Qt::NoPen);
      group->setData(0, it.key());
      group->setPos(root["x"].toDouble(), root["y"].toDouble());
      QList<QPair<QString, int>> pending{{it.key(), 0}};
      int y = 0;
      while (!pending.empty()) {
        auto [id, depth] = pending.takeLast();
        if (id.isEmpty() || seen.contains(id))
          continue;
        seen.insert(id);
        const auto b = blocks.value(id).toObject();
        if (b.empty())
          continue;
        auto tile = new Tile(id, b, group);
        tile->setPos(depth * 25, y);
        y += 39;
        if (id == focus) {
          tile->setSelected(true);
          active = tile;
        }
        pending.append({b["next"].toString(), depth});
        for (auto in : b["inputs"].toObject())
          pending.append({in.toArray().at(1).toString(), depth + 1});
      }
    }
    scene.setSceneRect(scene.itemsBoundingRect()
                           .adjusted(-50, -50, 260, 200)
                           .united(QRectF(0, 0, 800, 700)));
    if (active)
      ensureVisible(active);
  }
};
class Stage : public QWidget {
public:
  Arr targets;
  QHash<QString, QImage> art;
  QString speech;
  Stage() { setFixedSize(480, 360); }
  void paintEvent(QPaintEvent *) override {
    QPainter p(this);
    p.fillRect(rect(), Qt::white);
    p.scale(width() / 480., height() / 360.);
    p.setRenderHints(QPainter::SmoothPixmapTransform | QPainter::Antialiasing);
    QList<Obj> layers;
    for (auto v : targets)
      layers << v.toObject();
    std::stable_sort(layers.begin(), layers.end(),
                     [](const Obj &a, const Obj &b) {
                       return a["layerOrder"].toInt() < b["layerOrder"].toInt();
                     });
    for (auto t : layers) {
      if (!t.value("visible").toBool(true))
        continue;
      auto img = art.value(costume(t));
      if (img.isNull())
        continue;
      auto c =
          t["costumes"].toArray().at(t["currentCostume"].toInt()).toObject();
      p.save();
      p.translate(240 + t["x"].toDouble(), 180 - t["y"].toDouble());
      auto d = t["direction"].toDouble(90);
      if (t["rotationStyle"] == "all around")
        p.rotate(d - 90);
      if (t["rotationStyle"] == "left-right" && d < 0)
        p.scale(-1, 1);
      double scale = t["size"].toDouble(100) / 100 /
                     qMax(1, c["bitmapResolution"].toInt(1));
      p.scale(scale, scale);
      p.drawImage(QPointF(-c["rotationCenterX"].toDouble(),
                          -c["rotationCenterY"].toDouble()),
                  img);
      p.restore();
    }
    if (!speech.isEmpty()) {
      p.setBrush(Qt::white);
      p.setPen(QColor("#213054"));
      p.drawRoundedRect(70, 18, 340, 42, 15, 15);
      p.drawText(QRect(75, 18, 330, 42), Qt::AlignCenter,
                 fontMetrics().elidedText(speech, Qt::ElideRight, 320));
    }
  }
};
class Editor : public QMainWindow {
public:
  Project project;
  Canvas canvas;
  Stage stage;
  QListWidget sprites, costumes, sounds;
  QLabel title, info;
  QUndoStack history;
  QTimer timer;
  QString pc;
  int index = 0, epoch = 0;
  bool busy = false;
  Obj target() { return project.targets().at(index).toObject(); }
  Obj blocks() { return target()["blocks"].toObject(); }
  Audio audio;
  QPushButton *runButton, *pauseButton, *speaker;
  QSlider *volume;
  QLabel properties;
  QTimer audioPoll;
  bool running = false, paused = false, waiting = false;
  int remaining = 0, lastLevel = 100;
  void icon(QPushButton *b, QString name) {
    b->setIcon(symbol(name));
    b->setToolTip(name);
    b->setAccessibleName(name);
  }
  void refresh() {
    icon(runButton, running ? "Stop" : "Start");
    icon(pauseButton, paused ? "Resume" : "Pause");
    pauseButton->setEnabled(running);
    auto t = stage.targets.at(index).toObject();
    properties.setText(
        t["isStage"].toBool()
            ? "Stage    •    480 × 360"
            : QString(
                  "x   %1       y   %2       Size   %3%       Direction   %4°")
                  .arg(t["x"].toDouble(), 0, 'f', 0)
                  .arg(t["y"].toDouble(), 0, 'f', 0)
                  .arg(t["size"].toDouble(100))
                  .arg(t["direction"].toDouble(90)));
  }
  void finish(QString message = "Preview finished") {
    timer.stop();
    audioPoll.stop();
    audio.clear();
    running = paused = waiting = false;
    pc.clear();
    refresh();
    statusBar()->showMessage(message);
  }
  void pausePreview() {
    if (!running)
      return;
    paused = !paused;
    if (paused) {
      remaining = timer.remainingTime();
      timer.stop();
      audioPoll.stop();
    } else {
      if (remaining >= 0)
        timer.start(remaining);
      if (audio.stream)
        audioPoll.start();
    }
    audio.pause(paused);
    refresh();
    statusBar()->showMessage(paused ? "Paused" : "Playing");
  }
  void playSound(Obj sound, bool wait) {
    try {
      audio.play(project, target(), sound);
    } catch (QString error) {
      finish(error);
      return;
    }
    waiting = wait;
    audioPoll.start();
    if (!wait && !pc.isEmpty())
      timer.start(0);
  }
  void stop() {
    finish("Stopped");
    stage.targets = project.targets();
    stage.speech.clear();
    refresh();
    stage.update();
  }
  void tick() {
    auto b = blocks().value(pc).toObject();
    auto op = b["opcode"].toString();
    if (b.empty()) {
      finish();
      return;
    }
    pc = b["next"].toString();
    auto t = stage.targets.at(index).toObject();
    int delay = 180;
    if (op == "sound_play" || op == "sound_playuntildone") {
      auto menu =
          b["inputs"].toObject().value("SOUND_MENU").toArray().at(1).toString();
      auto name = blocks()
                      .value(menu)
                      .toObject()["fields"]
                      .toObject()
                      .value("SOUND_MENU")
                      .toArray()
                      .at(0)
                      .toString();
      for (auto v : t["sounds"].toArray())
        if (v.toObject()["name"] == name) {
          playSound(v.toObject(), op == "sound_playuntildone");
          return;
        }
      finish("Sound not found");
      return;
    }
    bool supported = false;
    for (auto s : blockSpecs)
      if (op == s.op) {
        auto value = literal(b, s.key);
        if (!s.key.isEmpty() &&
            b["inputs"].toObject().value(s.key).toArray().at(1).isString())
          break;
        supported = true;
        double n = value.toDouble(), d = t["direction"].toDouble(90);
        if (s.key == "STEPS") {
          t["x"] = t["x"].toDouble() + n * std::sin(qDegreesToRadians(d));
          t["y"] = t["y"].toDouble() + n * std::cos(qDegreesToRadians(d));
        }
        if (s.key == "DEGREES")
          t["direction"] = d + (op.endsWith("right") ? n : -n);
        if (s.key == "DX")
          t["x"] = t["x"].toDouble() + n;
        if (s.key == "DY")
          t["y"] = t["y"].toDouble() + n;
        if (s.key == "X")
          t["x"] = n;
        if (s.key == "Y")
          t["y"] = n;
        if (s.key == "SIZE")
          t["size"] = n;
        if (s.key == "DURATION")
          delay = int(qBound(1., 1000 * n, 600000.));
        if (s.key == "MESSAGE")
          stage.speech = value;
        if (op == "looks_show" || op == "looks_hide")
          t["visible"] = op == "looks_show";
      }
    if (!supported) {
      finish("Preview stopped at unsupported block " + op);
      return;
    }
    stage.targets[index] = t;
    stage.update();
    refresh();
    if (!pc.isEmpty() || op == "control_wait")
      timer.start(delay);
    else if (!audio.playing())
      finish();
  }
  void preview() {
    stop();
    pc.clear();
    if (pc.isEmpty()) {
      auto bs = blocks();
      for (auto i = bs.begin(); i != bs.end(); ++i)
        if (i.value().toObject()["opcode"] == "event_whenflagclicked") {
          pc = i.key();
          break;
        }
    }
    if (pc.isEmpty())
      pc = canvas.selected();
    if (pc.isEmpty()) {
      statusBar()->showMessage("Select a block or add a flag event first.");
      return;
    }
    running = true;
    refresh();
    statusBar()->showMessage(
        "Previewing a single script   •   Stop resets the stage");
    tick();
  }
  void select(int row, QString focus = {}) {
    if (row < 0)
      return;
    bool reset = row != index;
    index = row;
    stop();
    QSignalBlocker lock(&sprites);
    sprites.setCurrentRow(row);
    costumes.clear();
    sounds.clear();
    for (auto v : target()["costumes"].toArray())
      costumes.addItem(v.toObject()["name"].toString() + "     " +
                       v.toObject()["dataFormat"].toString().toUpper());
    for (auto v : target()["sounds"].toArray())
      sounds.addItem("▶    " + v.toObject()["name"].toString() + "     " +
                     v.toObject()["dataFormat"].toString().toUpper());
    if (!sounds.count()) {
      sounds.addItem("No sounds for this target");
      sounds.item(0)->setFlags(Qt::NoItemFlags);
    }

    auto bs = blocks();
    canvas.display(bs, focus);
    if (reset || focus.isEmpty()) {
      canvas.horizontalScrollBar()->setValue(
          canvas.horizontalScrollBar()->minimum());
      canvas.verticalScrollBar()->setValue(
          canvas.verticalScrollBar()->minimum());
    }
    info.setText(target()["name"].toString() + "    /    " +
                 QString::number(bs.size()) + " blocks");
  }
  struct Change : QUndoCommand {
    Editor *e;
    int row;
    Obj before, after;
    QString focus;
    Change(Editor *editor, Obj bs, QString key)
        : e(editor), row(e->index), before(e->blocks()), after(bs), focus(key) {
    }
    void apply(Obj bs) {
      auto ts = e->project.targets();
      auto t = ts.at(row).toObject();
      t["blocks"] = bs;
      ts[row] = t;
      e->project.root["targets"] = ts;
      e->select(row, focus);
    }
    void redo() override { apply(after); }
    void undo() override { apply(before); }
  };
  void commit(Obj bs, QString key) { history.push(new Change(this, bs, key)); }
  void insertBlock(Spec s) {
    if (target()["isStage"].toBool() &&
        (s.op.startsWith("motion") || s.op.startsWith("looks"))) {
      statusBar()->showMessage("Choose a sprite for this block.");
      return;
    }
    auto bs = blocks();
    QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    auto prev = s.op.startsWith("event_") ? QString() : canvas.selected();
    Obj inputs;
    if (!s.key.isEmpty())
      inputs[s.key] = Arr{1, Arr{s.type, s.value}};
    Obj b{{"opcode", s.op},
          {"inputs", inputs},
          {"fields", Obj{}},
          {"shadow", false},
          {"topLevel", prev.isEmpty()},
          {"parent", QJsonValue::Null},
          {"next", QJsonValue::Null}};
    if (prev.isEmpty()) {
      auto pos = canvas.mapToScene(46, 60);
      for (auto v : std::as_const(bs)) {
        auto a = v.toObject();
        if (a["topLevel"].toBool())
          pos.setX(qMax(pos.x(), a["x"].toDouble() + 250));
      }
      b["x"] = pos.x();
      b["y"] = pos.y();
    } else {
      auto a = bs[prev].toObject();
      if (!a["topLevel"].toBool() &&
          bs.value(a["parent"].toString()).toObject()["next"] != prev) {
        statusBar()->showMessage("Select a stack block to insert after.");
        return;
      }
      auto next = a["next"].toString();
      if (!next.isEmpty()) {
        auto n = bs[next].toObject();
        n["parent"] = id;
        bs[next] = n;
        b["next"] = next;
      }
      b["parent"] = prev;
      a["next"] = id;
      bs[prev] = a;
    }
    bs[id] = b;
    commit(bs, id);
  }
  void removeBlock() {
    auto id = canvas.selected();
    if (id.isEmpty())
      return;
    auto bs = blocks();
    auto b = bs[id].toObject();
    auto parent = b["parent"].toString(), next = b["next"].toString();
    auto a = bs.value(parent).toObject();
    bool safe = b["topLevel"].toBool() || a["next"] == id;
    for (auto in : b["inputs"].toObject())
      for (auto v : in.toArray())
        if (v.isString())
          safe = false;
    if (!safe || b.contains("comment") || b.contains("mutation")) {
      statusBar()->showMessage("Only simple stack blocks can be deleted.");
      return;
    }
    if (!parent.isEmpty()) {
      a["next"] = b["next"];
      bs[parent] = a;
    }
    if (!next.isEmpty()) {
      auto n = bs[next].toObject();
      n["parent"] = b["parent"];
      if (parent.isEmpty()) {
        n["topLevel"] = true;
        n["x"] = b["x"];
        n["y"] = b["y"];
      }
      bs[next] = n;
    }
    bs.remove(id);
    commit(bs, next);
  }
  void editBlock() {
    auto id = canvas.selected();
    auto bs = blocks();
    auto b = bs.value(id).toObject();
    auto ins = b["inputs"].toObject();
    QDialog dialog(this);
    dialog.setWindowTitle("Edit inputs");
    QFormLayout form(&dialog);
    QMap<QString, QLineEdit *> entries;
    for (auto k : ins.keys()) {
      auto type = ins.value(k).toArray().at(1).toArray().at(0).toInt();
      if (type < 4 || type > 10)
        continue;
      auto field = new QLineEdit(literal(b, k));
      entries[k] = field;
      form.addRow(k, field);
    }
    if (entries.empty()) {
      statusBar()->showMessage("Select a block with editable literal inputs.");
      return;
    }
    QDialogButtonBox buttons(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    form.addRow(&buttons);
    connect(&buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(&buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (!dialog.exec())
      return;
    for (auto k : entries.keys()) {
      auto in = ins[k].toArray();
      auto value = in.at(1).toArray();
      value[1] = entries[k]->text();
      in[1] = value;
      ins[k] = in;
    }
    b["inputs"] = ins;
    bs[id] = b;
    commit(bs, id);
  }
  bool discard() {
    return history.isClean() ||
           QMessageBox::question(this, "Unsaved edits",
                                 "Discard unsaved changes?") ==
               QMessageBox::Yes;
  }
  void closeEvent(QCloseEvent *e) override {
    if (busy || !discard())
      e->ignore();
  }
  void install(Project p) {
    project = p;
    history.clear();
    sprites.clear();
    stage.art.clear();
    int first = 0;
    for (auto v : p.targets()) {
      const auto t = v.toObject();
      if (!first && !t["isStage"].toBool())
        first = sprites.count();
      sprites.addItem(t["name"].toString());
    }
    select(first);
    title.setText(p.path.isEmpty() ? "Lagoon"
                                   : QFileInfo(p.path).completeBaseName());
    statusBar()->showMessage(
        QString("Scripts ready   •   %1 targets   •   %2 ms to read and parse")
            .arg(sprites.count())
            .arg(p.micros / 1000., 0, 'f', 2));
    auto w = new QFutureWatcher<QHash<QString, QImage>>(this);
    connect(w, &QFutureWatcherBase::finished, this, [this, w, n = ++epoch] {
      w->deleteLater();
      if (epoch != n)
        return;
      try {
        stage.art = w->result();
        auto targets = project.targets();
        for (int i = 0; i < sprites.count(); ++i) {
          auto img = stage.art.value(costume(targets.at(i).toObject()));
          if (!img.isNull())
            sprites.item(i)->setIcon(QPixmap::fromImage(img.scaled(
                132, 108, Qt::KeepAspectRatio, Qt::SmoothTransformation)));
        }
        stage.update();
      } catch (...) {
        statusBar()->showMessage("Stage assets unavailable");
      }
    });
    w->setFuture(QtConcurrent::run(images, p));
  }
  void fileJob(QString path, bool saving) {
    if (path.isEmpty())
      return;
    busy = true;
    centralWidget()->setEnabled(false);
    statusBar()->showMessage(saving ? "Saving archive…" : "Opening scripts…");
    using Result = QPair<Project, QString>;
    auto w = new QFutureWatcher<Result>(this);
    connect(w, &QFutureWatcherBase::finished, this, [this, w, saving, path] {
      w->deleteLater();
      busy = false;
      centralWidget()->setEnabled(true);
      auto [p, error] = w->result();
      if (!error.isEmpty()) {
        statusBar()->showMessage(error);
        QMessageBox::warning(this, "File error", error);
        return;
      }
      if (saving) {
        project.path = QFileInfo(path).absoluteFilePath();
        project.assets.clear();
        history.setClean();
        title.setText(QFileInfo(path).completeBaseName());
        statusBar()->showMessage("Saved " + path);
      } else
        install(p);
    });
    w->setFuture(QtConcurrent::run([p = project, path, saving]() -> Result {
      try {
        if (saving) {
          p.save(path);
          return {};
        }
        return {Project::open(path), {}};
      } catch (QString error) {
        return {{}, error};
      }
    }));
  }
  Editor() {
    resize(1320, 810);
    setWindowTitle("OctoWarp[*]");
    setStyleSheet(R"(

        QWidget {background:#202020;color:#f2f2f2;}
        QFrame {border:none;}
        QWidget#bar,QWidget#bar QLabel {background:#ff4c4c;color:white;}
        QWidget#bar QPushButton {background:rgba(0,0,0,0.12);}
        QWidget#bar QPushButton:hover {background:rgba(0,0,0,0.25);}
        QPushButton {border:0;background:#333;border-radius:6px;padding:7px 11px;font-weight:600;}
        QPushButton:hover {background:#494949;}
        QPushButton:pressed {background:#555;}
        QLineEdit, QListWidget {background:#171717;border:1px solid #414141;border-radius:7px;padding:6px;}
        QListWidget::item {background:#303030;border:2px solid #444;border-radius:8px;padding:6px;margin:4px;}
        QListWidget::item:selected {background:#492929;border:2px solid #ff4c4c;color:white;}
        QScrollBar {background:#242424;border:0;}
        QScrollBar:vertical{width:10px;} QScrollBar:horizontal{height:10px;}
        QScrollBar::handle{background:#525252;border-radius:5px;min-height:20px;min-width:20px;}
        QScrollBar::add-line,QScrollBar::sub-line {width:0;height:0;}
        QScrollBar::add-page,QScrollBar::sub-page{background:none;}
        QSlider::groove:horizontal {height:5px;background:#555;border-radius:2px;}
        QSlider::sub-page:horizontal {background:#ff4c4c;border-radius:2px;}
        QSlider::handle:horizontal {width:14px;margin:-5px 0;background:white;border-radius:7px;}
        QStatusBar {color:#ababab;}
        QToolTip {color:white;background:#333;border:1px solid #555;}
        QTabBar::tab {padding:11px 17px;background:#292929;border:1px solid #444;border-top-left-radius:8px;border-top-right-radius:8px;}
        QTabBar::tab:selected {color:#ff6666;background:#353535;font-weight:bold;}
        QTabWidget::pane {border:1px solid #444;}
        )");
    auto body = new QWidget;
    setCentralWidget(body);
    auto layout = new QVBoxLayout(body);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    auto bar = new QWidget;
    bar->setObjectName("bar");
    auto top = new QHBoxLayout(bar);
    top->setContentsMargins(8, 6, 8, 6);
    layout->addWidget(bar);
    auto button = [this](QBoxLayout *l, QString text, std::function<void()> fn,
                         QKeySequence key = {}) {
      auto b = new QPushButton(text);
      l->addWidget(b);
      connect(b, &QPushButton::clicked, this, fn);
      if (!key.isEmpty()) {
        b->setShortcut(key);
        b->setToolTip(key.toString());
      }
      return b;
    };
    top->addWidget(new QLabel("   <b>◉ &nbsp; OctoWarp</b>    "));
    button(
        top, "New",
        [this] {
          if (discard())
            install(Project::demo());
        },
        QKeySequence::New);
    button(
        top, "Open…",
        [this] {
          auto path = QFileDialog::getOpenFileName(this, "Open project", {},
                                                   "Scratch projects (*.sb3)");
          if (!path.isEmpty() && discard())
            fileJob(path, false);
        },
        QKeySequence::Open);
    button(
        top, "Save As…",
        [this] {
          auto path = QFileDialog::getSaveFileName(this, "Save project",
                                                   title.text() + ".sb3",
                                                   "Scratch projects (*.sb3)");
          if (!path.isEmpty()) {
            if (!path.endsWith(".sb3", Qt::CaseInsensitive)) {
              path += ".sb3";
              if (QFile::exists(path) &&
                  QMessageBox::question(this, "Replace project",
                                        "Replace " + path + "?") !=
                      QMessageBox::Yes)
                return;
            }
            fileJob(path, true);
          }
        },
        QKeySequence::Save);
    top->addStretch();
    title.setTextFormat(Qt::PlainText);
    title.setStyleSheet(
        "background:rgba(0,0,0,0.15);border-radius:5px;padding:6px 32px;");
    top->addWidget(&title);
    top->addStretch();
    button(top, "Undo", [this] { history.undo(); }, QKeySequence::Undo);
    button(top, "Redo", [this] { history.redo(); }, QKeySequence::Redo);
    connect(&history, &QUndoStack::cleanChanged, this,
            [this](bool clean) { setWindowModified(!clean); });
    auto row = new QHBoxLayout;
    layout->addLayout(row, 1);
    auto tabs = new QTabWidget;
    auto code = new QWidget;
    auto codeRow = new QHBoxLayout(code);
    codeRow->setSpacing(0);
    codeRow->setContentsMargins(0, 0, 0, 0);
    tabs->addTab(code, "Code");
    tabs->addTab(&costumes, "Costumes");
    tabs->addTab(&sounds, "Sounds");
    row->addWidget(tabs, 1);
    connect(&sounds, &QListWidget::itemDoubleClicked, this,
            [this](QListWidgetItem *item) {
              stop();
              running = true;
              refresh();
              playSound(
                  target()["sounds"].toArray().at(sounds.row(item)).toObject(),
                  true);
            });
    sounds.setToolTip("Double-click a WAV sound to preview");

    row->setSpacing(0);
    row->setContentsMargins(5, 5, 0, 0);
    auto scroll = new QScrollArea;
    scroll->setFixedWidth(225);
    scroll->setWidgetResizable(true);
    codeRow->addWidget(scroll);
    auto panel = new QWidget;
    scroll->setWidget(panel);
    auto left = new QVBoxLayout(panel);
    left->setContentsMargins(14, 17, 14, 12);

    left->addSpacing(5);
    QString category;
    for (auto s : blockSpecs) {
      auto group = s.op.section('_', 0, 0);
      if (group != category) {
        category = group;
        left->addSpacing(6);
        left->addWidget(new QLabel("<b>" + group.left(1).toUpper() +
                                   group.mid(1) +
                                   (group == "event" ? "s" : "") + "</b>"));
      }
      auto b = button(left, s.label.replace("%", s.value), [this, op = s.op] {
        for (auto spec : blockSpecs)
          if (spec.op == op)
            insertBlock(spec);
      });
      b->setStyleSheet(
          "QPushButton{background:" + color(s.op).name() +
          ";color:white;text-align:left;} QPushButton:hover{background:" +
          color(s.op).lighter(115).name() + ";}");
    }
    left->addStretch();
    auto center = new QVBoxLayout;
    codeRow->addLayout(center, 1);
    auto tools = new QHBoxLayout;
    tools->setContentsMargins(10, 9, 10, 9);
    center->addLayout(tools);
    info.setTextFormat(Qt::PlainText);
    info.setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    tools->addWidget(&info, 1);
    button(tools, "Edit", [this] { editBlock(); }, Qt::Key_Return);
    button(tools, "Delete", [this] { removeBlock(); }, QKeySequence::Delete);
    button(tools, "−", [this] {
      if (canvas.transform().m11() > .4)
        canvas.scale(.8, .8);
    });
    button(tools, "+", [this] {
      if (canvas.transform().m11() < 2)
        canvas.scale(1.25, 1.25);
    });
    center->addWidget(&canvas, 1);
    center->addWidget(new QLabel("   Select to insert after   ·   Double-click "
                                 "to edit   ·   Drag to move a stack"));
    canvas.edit = [this] { editBlock(); };
    canvas.moved = [this](QString id, QPointF pos) {
      auto bs = blocks();
      auto b = bs[id].toObject();
      if (pos == QPointF(b["x"].toDouble(), b["y"].toDouble()))
        return;
      b["x"] = pos.x();
      b["y"] = pos.y();
      bs[id] = b;
      commit(bs, id);
    };
    auto right = new QVBoxLayout;
    right->setContentsMargins(10, 4, 10, 9);
    row->addLayout(right);
    auto controls = new QHBoxLayout;
    controls->setSpacing(2);
    right->addLayout(controls);
    auto transport = [&](std::function<void()> fn) {
      auto b = button(controls, "", fn);
      b->setFixedSize(32, 32);
      b->setIconSize(QSize(23, 23));
      b->setStyleSheet("QPushButton{padding:0;background:transparent;}"
                       "QPushButton:hover{background:#454545;}");
      return b;
    };
    runButton = transport([this] {
      if (running)
        stop();
      else
        preview();
    });
    speaker = transport(
        [this] { volume->setValue(volume->value() ? 0 : lastLevel); });
    volume = new QSlider(Qt::Horizontal);
    volume->setRange(0, 100);
    volume->setFixedWidth(106);
    volume->setAccessibleName("Preview volume");
    controls->addWidget(volume);
    connect(volume, &QSlider::valueChanged, this, [this](int level) {
      audio.gain(level);
      if (level)
        lastLevel = level;
      icon(speaker, level ? "Mute" : "Unmute");
      volume->setToolTip(QString("Volume %1%").arg(level));
    });
    volume->setValue(100);
    controls->addStretch();
    pauseButton = transport([this] { pausePreview(); });
    controls->addStretch();
    controls->addSpacing(174);
    audioPoll.setInterval(25);
    connect(&audioPoll, &QTimer::timeout, this, [this] {
      if (audio.playing())
        return;
      audioPoll.stop();
      if (waiting && !pc.isEmpty()) {
        waiting = false;
        tick();
      } else if (!timer.isActive())
        finish();
    });
    right->addWidget(&stage);
    right->addSpacing(5);
    properties.setAlignment(Qt::AlignCenter);
    properties.setStyleSheet(
        "background:#292929;border-radius:7px;padding:12px;");
    right->addWidget(&properties);
    sprites.setViewMode(QListView::IconMode);
    sprites.setMovement(QListView::Static);
    sprites.setResizeMode(QListView::Adjust);
    sprites.setIconSize({66, 54});
    sprites.setGridSize({106, 98});
    sprites.setSpacing(4);
    right->addWidget(&sprites, 1);
    connect(&sprites, &QListWidget::currentRowChanged, this,
            [this](int i) { select(i); });
    timer.setSingleShot(true);
    connect(&timer, &QTimer::timeout, this, &Editor::tick);
    history.setUndoLimit(40);
  }
};
int main(int argc, char **argv) {
  QApplication app(argc, argv);
  app.setStyle("Fusion");
  auto font = app.font();
  font.setPixelSize(14);
  app.setFont(font);
  auto args = app.arguments();
  try {
    if (args.value(1) == "--bench" && argc == 3) {
      auto p = Project::open(args[2]);
      QTextStream out(stdout);
      out << "project.json bytes " << p.bytes << " read+parse us " << p.micros
          << Qt::endl;
      QElapsedTimer clock;
      clock.start();
      Editor e;
      e.install(p);
      e.show();
      app.processEvents();
      out << "additional UI ms " << clock.elapsed() << Qt::endl;
      if (qEnvironmentVariableIsSet("OCTOWARP_COMPARE_EAGER"))
        out << "eager read+parse us " << Project::open(args[2], true).micros
            << Qt::endl;
      return 0;
    }
    Editor e;
    if (args.value(1) == "--test" && argc == 5) {
      e.install(args[2] == "demo" ? Project::demo() : Project::open(args[2]));
      e.show();
      app.processEvents();
      e.stage.art = images(e.project);
      e.grab().save(args[4]);
      int initial = e.blocks().size();
      e.insertBlock(blockSpecs[0]);
      e.insertBlock(blockSpecs[1]);
      if (e.blocks().size() != initial + 2)
        return 2;
      e.removeBlock();
      e.history.undo();
      e.history.undo();
      e.history.undo();
      if (e.blocks().size() != initial)
        return 3;
      if (args[2] == "demo") {
        e.preview();
        e.tick();
        if (e.stage.targets.at(1).toObject()["x"].toDouble() != 30)
          return 4;
        e.stop();
      }
      e.project.save(args[3]);
      return 0;
    }
    e.install(Project::demo());
    e.show();
    if (argc > 1)
      e.fileJob(args[1], false);
    return app.exec();
  } catch (QString error) {
    qCritical() << error;
    return 1;
  }
}
