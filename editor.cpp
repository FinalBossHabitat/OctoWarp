#include "editor.h"
#include "addons.h"
#include <QBuffer>
#include <cmath>

// ---------------------------------------------------------------- tiles

static constexpr int gap = 8;
// Scroll areas paint their contents with the palette's background otherwise.
static void fill(QScrollArea *area, QWidget *w) {
  area->setWidgetResizable(true);
  area->setWidget(w);
  w->setAutoFillBackground(false);
  area->viewport()->setAutoFillBackground(false);
}
TileList::TileList(QSize t, QWidget *parent) : QWidget(parent), tile(t) {
  setMouseTracking(true);
  setFocusPolicy(Qt::ClickFocus);
  auto p = QSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
  p.setHeightForWidth(true);
  setSizePolicy(p);
}
int TileList::columns(int w) const { return qMax(1, (w - gap) / (tile.width() + gap)); }
int TileList::heightForWidth(int w) const {
  int c = columns(w);
  return gap + int((cells.size() + c - 1) / c) * (tile.height() + gap);
}
void TileList::arrange() {
  cells.clear();
  where.fill(-1, tiles.size());
  auto put = [&](int i, const QString &folder = {}) {
    where[i] = int(cells.size());
    cells << Cell{i, folder};
  };
  auto folderOf = [&](int i) { return folders ? tiles[i].name.section("//", 0, -2) : QString(); };
  QSet<QString> done;
  for (int i = 0; i < tiles.size(); ++i) {
    auto f = folderOf(i);
    if (f.isEmpty()) {
      put(i);
      continue;
    }
    if (done.contains(f))
      continue;
    done << f;
    int head = int(cells.size());
    cells << Cell{-1, f};
    for (int k = i; k < tiles.size(); ++k)
      if (folderOf(k) == f) {
        ++cells[head].count;
        if (open.contains(f))
          put(k, f);
      }
  }
  updateGeometry();
  setMinimumHeight(heightForWidth(width()));
  update();
}
QStringList TileList::folderNames() const {
  QStringList out;
  for (auto &c : cells)
    if (c.tile < 0)
      out << c.folder;
  return out;
}
QRect TileList::cellRect(int i) const {
  int c = columns(width());
  int x = c == 1 ? (width() - tile.width()) / 2 : gap;
  return QRect(QPoint(x + i % c * (tile.width() + gap), gap + i / c * (tile.height() + gap)), tile);
}
QRect TileList::rectOf(int i) const { return where.value(i, -1) < 0 ? QRect() : cellRect(where[i]); }
QRect TileList::bin(int i) const {
  auto r = rectOf(i);
  return r.isNull() ? QRect() : QRect(r.right() - 14, r.top() - 6, 22, 22);
}
int TileList::tileAt(QPoint p) const {
  for (int i = 0; i < tiles.size(); ++i)
    if (rectOf(i).contains(p) || (canRemove && i == selected && bin(i).contains(p)))
      return i;
  return -1;
}
QString TileList::folderAt(QPoint p) const {
  for (int i = 0; i < cells.size(); ++i)
    if (cells[i].tile < 0 && cellRect(i).contains(p))
      return cells[i].folder;
  return {};
}
void TileList::setTiles(const QVector<Tile> &t, int s) {
  tiles = t;
  selected = s;
  arrange();
}
void TileList::resizeEvent(QResizeEvent *) { setMinimumHeight(heightForWidth(width())); }
void TileList::paintEvent(QPaintEvent *e) {
  QPainter p(this);
  p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
  auto &t = theme();
  auto draw = [&](int i, QRect box) {
    auto &d = tiles[i];
    if (d.fill)
      std::exchange(d.fill, nullptr)(d);
    auto r = QRectF(box);
    bool on = i == selected;
    QPainterPath shape;
    shape.addRoundedRect(r.adjusted(1, 1, -1, -1), 7, 7);
    p.fillPath(shape, i == marked ? QColor(t.accent.red(), t.accent.green(), t.accent.blue(), 90) : t.panel);
    p.save();
    p.setClipPath(shape);
    int text = d.detail.isEmpty() ? 18 : 30;
    if (!d.art.isNull()) {
      auto room = r.adjusted(5, 5, -5, -text - 2);
      auto s = QSizeF(d.art.size()) / d.art.devicePixelRatio();
      s.scale(room.size(), Qt::KeepAspectRatio);
      p.drawPixmap(QRectF(room.center() - QPointF(s.width(), s.height()) / 2, s), d.art, QRectF(d.art.rect()));
    }
    auto strip = QRectF(r.left(), r.bottom() - text, r.width(), text);
    if (on)
      p.fillRect(strip, t.accent);
    p.setPen(on ? QColor(Qt::white) : t.text);
    p.setFont(blockFont(10, QFont::Medium));
    auto line = strip.adjusted(5, 0, -5, 0);
    line.setHeight(d.detail.isEmpty() ? text : 17);
    p.drawText(line, Qt::AlignCenter, p.fontMetrics().elidedText(folders ? d.name.section("//", -1) : d.name, Qt::ElideRight, int(line.width())));
    if (!d.detail.isEmpty()) {
      p.setFont(blockFont(9));
      p.setOpacity(.8);
      p.drawText(strip.adjusted(4, 14, -4, -1), Qt::AlignCenter, d.detail);
      p.setOpacity(1);
    }
    if (d.number) {
      p.setFont(blockFont(10));
      p.setPen(t.text);
      p.drawText(QRectF(r.left() + 6, r.top() + 4, 30, 14), Qt::AlignLeft, QString::number(i + 1));
    }
    p.restore();
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(on || i == hover ? t.accent : t.border, on ? 2 : 1));
    p.drawPath(shape);
  };
  for (int i = 0; i < cells.size(); ++i) {
    auto &c = cells[i];
    auto r = QRectF(cellRect(i));
    if (!r.adjusted(-12, -12, 12, 12).intersects(e->rect()))
      continue;
    if (!c.folder.isEmpty()) {
      auto tint = t.accent;
      tint.setAlpha(c.tile < 0 ? 55 : 28);
      p.setPen(Qt::NoPen);
      p.setBrush(tint);
      p.drawRoundedRect(r.adjusted(-3, -3, 3, 3), 8, 8);
    }
    if (c.tile >= 0) {
      if (!(dragging && c.tile == pressed))
        draw(c.tile, cellRect(i));
      continue;
    }
    bool holds = selected >= 0 && selected < tiles.size() && where[selected] < 0 && tiles[selected].name.section("//", 0, -2) == c.folder;
    p.setBrush(t.panel);
    p.setPen(QPen(holds ? t.accent : t.border, holds ? 2 : 1));
    p.drawRoundedRect(r.adjusted(1, 1, -1, -1), 7, 7);
    double side = qMin(r.width(), r.height()) * .42;
    drawIcon(p, "folder", QRectF(r.center().x() - side / 2, r.top() + 8, side, side), t.accent);
    p.setPen(t.text);
    p.setFont(blockFont(10, QFont::Bold));
    p.drawText(QRectF(r.left() + 4, r.bottom() - 32, r.width() - 8, 16), Qt::AlignCenter,
               p.fontMetrics().elidedText(c.folder, Qt::ElideRight, int(r.width()) - 8));
    p.setFont(blockFont(9));
    p.drawText(QRectF(r.left() + 4, r.bottom() - 18, r.width() - 8, 14), Qt::AlignCenter,
               (open.contains(c.folder) ? "▾ " : "▸ ") + QString::number(c.count));
  }
  if (canRemove && selected >= 0 && selected < tiles.size() && !dragging && where[selected] >= 0) {
    auto b = QRectF(bin(selected));
    p.setPen(Qt::NoPen);
    p.setBrush(t.accent);
    p.drawEllipse(b);
    drawIcon(p, "trash", b.adjusted(5, 5, -5, -5), Qt::white);
  }
  if (dragging) {
    p.setOpacity(.85);
    draw(pressed, rectOf(pressed).translated(dragAt - pressAt));
  }
}
void TileList::mousePressEvent(QMouseEvent *e) {
  if (e->button() != Qt::LeftButton)
    return;
  pressAt = dragAt = e->pos();
  if (canRemove && selected >= 0 && selected < tiles.size() && bin(selected).contains(e->pos())) {
    pressed = -1;
    emit removeWanted(selected);
    return;
  }
  pressed = tileAt(e->pos());
  pressedFolder = pressed < 0 ? folderAt(e->pos()) : QString();
}
void TileList::mouseMoveEvent(QMouseEvent *e) {
  if (pressed >= 0 && canMove && (e->buttons() & Qt::LeftButton)) {
    dragAt = e->pos();
    if (!dragging && (dragAt - pressAt).manhattanLength() > 8)
      dragging = true;
  } else {
    int h = tileAt(e->pos());
    if (h != hover)
      setToolTip(h >= 0 ? tiles[h].name : QString());
    hover = h;
  }
  update();
}
void TileList::mouseReleaseEvent(QMouseEvent *e) {
  int from = std::exchange(pressed, -1);
  bool drag = std::exchange(dragging, false);
  update();
  if (auto f = std::exchange(pressedFolder, {}); !f.isEmpty() && f == folderAt(e->pos())) {
    if (!open.remove(f))
      open << f;
    arrange();
    return;
  }
  if (from < 0 || from >= tiles.size() || e->button() != Qt::LeftButton)
    return;
  if (!drag) {
    selected = from;
    emit picked(from);
    return;
  }
  auto area = parentWidget() ? QRect(mapFromParent(QPoint()), parentWidget()->size()) : rect();
  if (!area.contains(e->pos())) {
    emit droppedOutside(from, e->globalPosition().toPoint());
    return;
  }
  if (auto f = folderAt(e->pos()); !f.isEmpty()) {
    emit folderWanted(from, f);
    return;
  }
  int to = tileAt(e->pos());
  if (to < 0)
    to = int(tiles.size()) - 1;
  if (to != from)
    emit moved(from, to);
}
void TileList::mouseDoubleClickEvent(QMouseEvent *e) {
  if (int i = tileAt(e->pos()); i >= 0)
    emit activated(i);
}
void TileList::contextMenuEvent(QContextMenuEvent *e) {
  if (int i = tileAt(e->pos()); i >= 0)
    emit menuWanted(i, e->globalPos());
}
void TileList::leaveEvent(QEvent *) {
  hover = -1;
  update();
}
void TileList::keyPressEvent(QKeyEvent *e) {
  if ((e->key() == Qt::Key_Delete || e->key() == Qt::Key_Backspace) && canRemove && selected >= 0)
    emit removeWanted(selected);
  else
    QWidget::keyPressEvent(e);
}

// ---------------------------------------------------------------- setup

Editor::Editor(bool quiet) : headless(quiet) {
  setAcceptDrops(true);
  auto room = screen()->availableSize();
  setMinimumSize(QSize(900, 600).boundedTo(room * .95));
  resize(headless ? QSize(1320, 810) : (room * .88).expandedTo(minimumSize()));
  if (!headless && !restoreGeometry(settings.value("window").toByteArray()) && room.width() < 1440)
    setWindowState(Qt::WindowMaximized);
  setKorean(settings.value("language", QLocale::system().language() == QLocale::Korean ? "ko" : "en") == "ko");
  localizeBlocks();
  setBlockTheme(settings.value("blocks", "three").toString());
  setTheme(settings.value("dark", true).toBool(), QColor(settings.value("accent", "#ff4c4c").toString()));
  volume = settings.value("volume", addonOn("vol-slider") ? addonValue("vol-slider", "defVol").toInt(100) : 100).toInt();
  stageShare = settings.value("stageShare", .4).toDouble();
  vm.opt.username = settings.value("username", "player").toString();
  vm.mixer.setMaster(volume / 100.);
  vm.extensions = &extensions;
  if (!headless)
    vm.storageDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/storage";
  connect(&vm, &VM::saveWanted, this, [this](const QString &text, const QString &name) {
    if (headless)
      return;
    auto path = QFileDialog::getSaveFileName(this, T("Save to your computer"), QFileInfo(name).fileName());
    if (path.isEmpty())
      return;
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(text.toUtf8()) < 0 || !f.commit())
      warn(T("Could not save"), f.errorString());
  }, Qt::QueuedConnection);
  vm.web.on = !headless && settings.value("webDownloads", false).toBool();
  vm.web.asks = !headless;
  connect(&vm.web, &Web::onWanted, this, [this] { askAboutWeb({}); });
  connect(&vm.web, &Web::siteWanted, this, &Editor::askAboutWeb);
  loadBackpack();
  applyPreferences();
  buildUi();
  connect(&vm, &VM::backdropChanged, this, [this] {
    thumbs.remove("stage");
    refreshSprites();
  });
  connect(&vm, &VM::reported, this, [this](const QString &b, const QString &t) { workspace->showReport(b, t); });
  connect(&vm, &VM::micWanted, this, [this] {
    if (headless)
      return;
    if (QMessageBox::question(this, T("Use the microphone?"),
                              T("This project uses the loudness of your microphone. The sound stays on this computer.")) ==
        QMessageBox::Yes)
      vm.mic.start();
  }, Qt::QueuedConnection);
  clock.setTimerType(Qt::PreciseTimer);
  connect(&clock, &QTimer::timeout, this, &Editor::tick);
  smooth.setTimerType(Qt::PreciseTimer);
  smooth.setInterval(16);
  connect(&smooth, &QTimer::timeout, this, [this] {
    stage->lerp = qMin(1., sinceStep.nsecsElapsed() / 1e6 / clock.interval());
    stage->redraw();
  });
  autosave.setInterval(5 * 60 * 1000);
  connect(&autosave, &QTimer::timeout, this, &Editor::writeRestorePoint);
  autosave.start();
  qApp->installEventFilter(this);
  auto key = [this](QKeySequence k, auto fn) {
    connect(new QShortcut(k, this), &QShortcut::activated, this, fn);
  };
  key(QKeySequence::Undo, [this] { undo(); });
  key(QKeySequence::Redo, [this] { redo(); });
  if (QKeySequence(QKeySequence::Redo) != QKeySequence("Ctrl+Y"))
    key(QKeySequence("Ctrl+Y"), [this] { redo(); });
  key(QKeySequence::Save, [this] { save(false); });
  key(QKeySequence("Ctrl+Shift+S"), [this] { save(true); });
  key(QKeySequence::Find, [this] {
    setTab(0);
    findBox->setFocus();
    findBox->selectAll();
  });
  key(QKeySequence::Open, [this] {
    if (!discard())
      return;
    auto path = QFileDialog::getOpenFileName(this, T("Load from your computer"), {}, T("Scratch projects (*.sb3)"));
    if (!path.isEmpty())
      openFile(path);
  });
  load(Project::blank(), T("Project"));
}
Editor::~Editor() {
  qApp->removeEventFilter(this);
  vm.extensions = nullptr;
}
void Editor::warn(const QString &t, const QString &text) {
  if (headless)
    qWarning().noquote() << t << text;
  else
    QMessageBox::warning(this, t, text);
}
void Editor::load(Project p, const QString &name) {
  vm.mic.stop();
  vm.web.reset();
  extensions.clear();
  project = std::move(p);
  history.clear();
  position = 0;
  thumbs.clear();
  soundIndex.clear();
  paintSignature.clear();
  soundSignature.clear();
  readConfig();
  loadProjectExtensions();
  vm.load(project);
  paint->listFonts();
  current = project.uids.value(project.uids.size() > 1 ? 1 : 0);
  for (int i = 1; i < project.targets.size(); ++i)
    if (project.targets[i]["visible"].toBool(true)) {
      current = project.uids[i];
      break;
    }
  if (!name.isEmpty())
    title->setText(name);
  markModified(false);
  clock.start(int(std::round(1000 / qMax(1., vm.opt.fps > 0 ? vm.opt.fps : 60.))));
  layoutStage();
  refresh();
  workspace->setFocus();
}
void Editor::openFile(const QString &path) {
  QGuiApplication::setOverrideCursor(Qt::WaitCursor);
  try {
    auto p = Project::open(path);
    QGuiApplication::restoreOverrideCursor();
    load(std::move(p), QFileInfo(path).completeBaseName());
  } catch (QString error) {
    QGuiApplication::restoreOverrideCursor();
    warn(T("Could not open the project"), error);
  }
}
bool Editor::saveTo(const QString &path) {
  try {
    vm.flush(project);
    declareExtensions();
    project.save(path);
    project.path = QFileInfo(path).absoluteFilePath();
    markModified(false);
    return true;
  } catch (QString error) {
    warn(T("Could not save the project"), error);
    return false;
  }
}
bool Editor::save(bool ask) {
  auto path = project.path;
  if (ask || path.isEmpty()) {
    path = QFileDialog::getSaveFileName(this, T("Save to your computer"),
                                        path.isEmpty() ? title->text() + ".sb3" : path,
                                        T("Scratch projects (*.sb3)"));
    if (path.isEmpty())
      return false;
    if (!path.endsWith(".sb3", Qt::CaseInsensitive)) {
      path += ".sb3";
      if (QFile::exists(path) &&
          QMessageBox::question(this, T("Replace project"), T("Replace \"%1\"?").arg(path)) != QMessageBox::Yes)
        return false;
    }
    title->setText(QFileInfo(path).completeBaseName());
  }
  return saveTo(path);
}
bool Editor::discard() {
  if (!modified || headless)
    return true;
  auto a = QMessageBox::question(this, T("Unsaved changes"), T("Save your changes to \"%1\"?").arg(title->text()),
                                 QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
  return a == QMessageBox::Discard || (a == QMessageBox::Save && save(false));
}
void Editor::markModified(bool on) {
  modified = on;
  setWindowTitle((title ? title->text() : QString()) + (on ? " • " : "") + " - OctoWarp");
}

// ---------------------------------------------------------------- history

static QSet<QString> changedKeys(const Obj &a, const Obj &b) {
  QSet<QString> out;
  for (auto it = a.begin(); it != a.end(); ++it)
    if (b.value(it.key()) != *it)
      out << it.key();
  for (auto it = b.begin(); it != b.end(); ++it)
    if (!a.contains(it.key()))
      out << it.key();
  return out;
}
void Editor::edit(const QString &label, int uid, const std::function<void()> &fn) {
  vm.flush(project);
  Change c{label, snapshot(), {}, {}, current};
  fn();
  c.after = snapshot();
  for (int i = 0; i < project.uids.size(); ++i) {
    int id = project.uids[i], old = int(c.before.uids.indexOf(id));
    if (old < 0 || (uid && id != uid))
      continue;
    auto keys = changedKeys(c.before.targets[old], project.targets[i]);
    if (!keys.isEmpty())
      c.keys[id] = keys;
  }
  if (c.keys.isEmpty() && c.before.uids == c.after.uids)
    return;
  history.resize(position);
  history << c;
  if (history.size() > 100)
    history.removeFirst();
  position = int(history.size());
  vm.sync(project, c.keys);
  if (project.indexOf(current) < 0)
    current = project.uids.last();
  markModified();
  refresh();
}
void Editor::apply(const Snapshot &from, const Snapshot &to, const QHash<int, QSet<QString>> &keys) {
  vm.flush(project);
  for (int id : from.uids)
    if (!to.uids.contains(id))
      if (int i = project.indexOf(id); i >= 0) {
        project.uids.remove(i);
        project.targets.remove(i);
      }
  for (int i = 0; i < to.uids.size(); ++i)
    if (!from.uids.contains(to.uids[i]) && project.indexOf(to.uids[i]) < 0) {
      int at = qMin(i, int(project.uids.size()));
      project.uids.insert(at, to.uids[i]);
      project.targets.insert(at, to.targets[i]);
    }
  if (project.uids != to.uids && QSet<int>(project.uids.begin(), project.uids.end()) ==
                                     QSet<int>(to.uids.begin(), to.uids.end())) {
    QVector<Obj> sorted;
    for (int id : to.uids)
      sorted << project.targets[project.indexOf(id)];
    project.targets = sorted;
    project.uids = to.uids;
  }
  static const QSet<QString> entries = {"variables", "lists", "tables", "broadcasts"};
  for (auto it = keys.begin(); it != keys.end(); ++it) {
    int i = project.indexOf(it.key()), a = int(from.uids.indexOf(it.key())), b = int(to.uids.indexOf(it.key()));
    if (i < 0 || a < 0 || b < 0)
      continue;
    auto &t = project.targets[i];
    for (auto &k : it.value()) {
      auto was = from.targets[a].value(k), next = to.targets[b].value(k);
      if (entries.contains(k)) {
        // Entries the edit did not touch keep the values they have now.
        auto live = t[k].toObject(), x = was.toObject(), y = next.toObject();
        for (auto &e : changedKeys(x, y))
          if (y.contains(e))
            live[e] = y[e];
          else
            live.remove(e);
        t[k] = live;
      } else if (next.isUndefined())
        t.remove(k);
      else
        t[k] = next;
    }
  }
  vm.sync(project, keys);
}
void Editor::undo() {
  if (!position)
    return;
  auto &c = history[--position];
  apply(c.after, c.before, c.keys);
  current = project.indexOf(c.focus) >= 0 ? c.focus : project.uids.last();
  markModified();
  refresh();
}
void Editor::redo() {
  if (position >= history.size())
    return;
  auto &c = history[position++];
  apply(c.before, c.after, c.keys);
  if (project.indexOf(c.focus) >= 0)
    current = c.focus;
  if (project.indexOf(current) < 0)
    current = project.uids.last();
  markModified();
  refresh();
}

// ---------------------------------------------------------------- layout

void Editor::setLanguage(const QString &code) {
  settings.setValue("language", code);
  setKorean(code == "ko");
  localizeBlocks();
  applyTheme();
}
void Editor::applyTheme() {
  auto name = title->text();
  vm.flush(project);
  buildUi();
  title->setText(name);
  markModified(modified);
  refresh();
}
void Editor::buildUi() {
  setStyleSheet(::styleSheet());
  paintSignature.clear();
  soundSignature.clear();
  infoLabels.clear();
  results = nullptr;
  thumbs.clear();
  auto body = new QWidget;
  body->setObjectName("body");
  auto l = new QVBoxLayout(body);
  l->setContentsMargins(0, 0, 0, 0);
  l->setSpacing(0);
  menubar = buildMenuBar();
  l->addWidget(menubar);
  auto row = new QHBoxLayout;
  row->setContentsMargins(0, 0, 0, 0);
  row->setSpacing(0);
  l->addLayout(row, 1);
  left = buildLeft();
  right = buildRight();
  divider = new QWidget;
  divider->setFixedWidth(9);
  divider->setCursor(Qt::SplitHCursor);
  divider->setToolTip(T("Drag to resize the stage. Double-click to show it at its real size."));
  divider->installEventFilter(this);
  row->addWidget(left, 1);
  row->addWidget(divider);
  row->addWidget(right);
  setCentralWidget(body);
  setTab(tab);
  layoutStage();
}
QWidget *Editor::buildMenuBar() {
  auto bar = new QWidget;
  bar->setObjectName("menubar");
  bar->setAttribute(Qt::WA_StyledBackground);
  bar->setFixedHeight(48);
  auto l = new QHBoxLayout(bar);
  l->setContentsMargins(4, 0, 8, 0);
  l->setSpacing(0);
  auto button = [&](const QString &ic, const QString &text, QMenu *menu, std::function<void()> fn = {}) {
    auto b = new QPushButton(icon(ic, Qt::white), text);
    b->setIconSize({20, 20});
    b->setFixedHeight(48);
    b->setFocusPolicy(Qt::NoFocus);
    if (menu) {
      menu->setParent(b, menu->windowFlags());
      b->setMenu(menu);
    } else
      connect(b, &QPushButton::clicked, this, fn);
    l->addWidget(b);
  };
  auto set = new QMenu;
  set->addAction(theme().dark ? T("Switch To Light Mode") : T("Switch To Dark Mode"), this, [this] {
    settings.setValue("dark", !theme().dark);
    setTheme(!theme().dark, theme().accent);
    QTimer::singleShot(0, this, &Editor::applyTheme);
  });
  auto colors = set->addMenu(T("Block Colors"));
  for (auto [name, id] : {std::pair{T("Original"), "three"}, {T("High Contrast"), "contrast"}, {T("Dark"), "dark"}}) {
    auto a = colors->addAction(name, this, [this, id = QString(id)] {
      settings.setValue("blocks", id);
      setBlockTheme(id);
      QTimer::singleShot(0, this, &Editor::applyTheme);
    });
    a->setCheckable(true);
    a->setChecked(settings.value("blocks", "three") == id);
  }
  auto accents = set->addMenu(T("Accent"));
  for (auto [name, c] : {std::pair{T("Red"), "#ff4c4c"}, {T("Purple"), "#855cd6"}, {T("Blue"), "#4c97ff"}}) {
    QPixmap dot(32, 32);
    dot.fill(QColor(c));
    accents->addAction(dot, name, this, [this, c = QString(c)] {
      settings.setValue("accent", c);
      setTheme(theme().dark, QColor(c));
      QTimer::singleShot(0, this, &Editor::applyTheme);
    });
  }
  auto languages = set->addMenu(T("Language"));
  for (auto [name, code] : {std::pair{"English", "en"}, {"한국어", "ko"}}) {
    auto a = languages->addAction(name, this, [this, code = QString(code)] { setLanguage(code); });
    a->setCheckable(true);
    a->setChecked(isKorean() == (code == QLatin1String("ko")));
  }
  set->addSeparator();
  set->addAction(T("Size, scrolling and graphics..."), this, &Editor::preferencesDialog);
  button("gear", T("Settings"), set);
  auto fileMenu = new QMenu;
  fileMenu->addAction(T("New"), QKeySequence("Ctrl+N"), this, [this] {
    if (discard())
      load(Project::blank(), T("Project"));
  });
  fileMenu->addAction(T("New window"), this, [] {
    QProcess::startDetached(programPath(), {});
  });
  fileMenu->addSeparator();
  fileMenu->addAction(T("Load from your computer"), this, [this] {
    if (!discard())
      return;
    auto path = QFileDialog::getOpenFileName(this, T("Load from your computer"), {}, T("Scratch projects (*.sb3)"));
    if (!path.isEmpty())
      openFile(path);
  });
  fileMenu->addAction(T("Save to your computer"), this, [this] { save(false); });
  fileMenu->addAction(T("Save as..."), this, [this] { save(true); });
  fileMenu->addSeparator();
  fileMenu->addAction(T("Restore points"), this, &Editor::restorePoints);
  button("file", T("File"), fileMenu);
  auto editMenu = new QMenu;
  undoAction = editMenu->addAction(T("Undo"), this, &Editor::undo);
  redoAction = editMenu->addAction(T("Redo"), this, &Editor::redo);
  editMenu->addSeparator();
  turboAction = editMenu->addAction("", this, [this] {
    vm.opt.turbo = !vm.opt.turbo;
    refreshButtons();
  });
  fpsAction = editMenu->addAction("", this, [this] {
    vm.opt.fps = vm.opt.fps == 60 ? 30 : 60;
    clock.start(int(std::round(1000 / vm.opt.fps)));
    refreshButtons();
  });
  editMenu->addAction(T("Change Username"), this, [this] {
    bool ok = false;
    auto name = askText(this, T("Change Username"), T("New username:"), vm.opt.username, &ok).trimmed();
    if (ok) {
      vm.opt.username = name;
      settings.setValue("username", name);
    }
  });
  editMenu->addSeparator();
  editMenu->addAction(T("Advanced Settings"), this, &Editor::advancedDialog);
  button("pencil", T("Edit"), editMenu);
  button("puzzle", T("Addons"), nullptr, [this] { addonsDialog(); });
  button("advanced", T("Advanced"), nullptr, [this] { advancedDialog(); });
  l->addSpacing(12);
  title = new QLineEdit(T("Project"));
  title->setFixedSize(192, 36);
  title->setAccessibleName(T("Project title"));
  connect(title, &QLineEdit::textEdited, this, [this] { markModified(); });
  l->addWidget(title);
  blockLabel = new QLabel;
  blockLabel->setStyleSheet("color:rgba(255,255,255,0.75);padding-left:10px;");
  blockLabel->setVisible(addonOn("block-count"));
  l->addWidget(blockLabel);
  l->addStretch();
  button("upload", T("Save to your computer"), nullptr, [this] { save(false); });
  button("help", "", nullptr, [this] {
    Modal m(this, T("Help"), {440, 0});
    auto intro = new QLabel(T("Drag blocks from the left into the script area and press the green flag to run them."));
    intro->setWordWrap(true);
    m.body->addWidget(intro);
    auto grid = new QGridLayout;
    grid->setHorizontalSpacing(24);
    int n = 0;
    for (auto [keys, what] : {std::pair{"Ctrl+Z / Ctrl+Y", "Undo and redo"}, {"Ctrl+F", "Find in this sprite"}, {"Ctrl+S", "Save"}, {"Ctrl+O", "Load from your computer"}, {"Ctrl+Wheel", "Zoom"}, {"Shift+Green flag", "Turbo Mode"}}) {
      auto k = new QLabel(T(keys));
      k->setObjectName("head");
      grid->addWidget(k, n, 0);
      grid->addWidget(new QLabel(T(what)), n++, 1);
    }
    grid->setColumnStretch(1, 1);
    m.body->addLayout(grid);
    auto ok = new QPushButton(T("OK"));
    ok->setObjectName("primary");
    connect(ok, &QPushButton::clicked, &m, &QDialog::accept);
    m.body->addSpacing(8);
    m.body->addWidget(ok, 0, Qt::AlignRight);
    ok->setFocus();
    m.exec();
  });
  return bar;
}
QWidget *Editor::buildLeft() {
  auto w = new QWidget;
  auto l = new QVBoxLayout(w);
  l->setContentsMargins(0, 5, 0, 0);
  l->setSpacing(0);
  auto row = new QHBoxLayout;
  row->setSpacing(0);
  row->setContentsMargins(0, 0, 0, 0);
  l->addLayout(row);
  const char *names[] = {"Code", "Costumes", "Sounds", "Variables"}, *icons[] = {"code", "brush", "sound", "list"};
  for (int i = 0; i < 4; ++i) {
    auto b = tabs[i] = new QPushButton(icon(icons[i]), T(names[i]));
    b->setCheckable(true);
    b->setAutoExclusive(true);
    b->setFixedHeight(40);
    b->setIconSize({20, 20});
    b->setFocusPolicy(Qt::NoFocus);
    b->setStyleSheet(QString("QPushButton{border:1px solid %1;border-bottom:0;border-radius:0;border-top-left-radius:16px;"
                             "border-top-right-radius:16px;padding:0 20px;background:%2;}"
                             "QPushButton:checked{background:%3;color:%4;}")
                         .arg(theme().border.name(QColor::HexArgb), theme().panelAlt.name(), theme().panel.name(),
                              theme().accent.name()));
    connect(b, &QPushButton::clicked, this, [this, i] { setTab(i); });
    row->addWidget(b);
  }
  tabs[3]->setVisible(addonOn("variable-manager"));
  if (tab == 3 && !addonOn("variable-manager"))
    tab = 0;
  row->addSpacing(14);
  findBox = new QLineEdit;
  findBox->setObjectName("find");
  findBox->setPlaceholderText(T("Find (Ctrl+F)"));
  findBox->setAccessibleName(T("Find"));
  findBox->setFixedWidth(197);
  findBox->setVisible(addonOn("find-bar"));
  connect(findBox, &QLineEdit::textEdited, this, &Editor::find);
  connect(findBox, &QLineEdit::returnPressed, this, [this] {
    if (results && results->count())
      emit results->itemClicked(results->item(qMax(0, results->currentRow())));
  });
  row->addWidget(findBox);
  row->addStretch();

  pages = new QStackedWidget;
  l->addWidget(pages, 1);
  workspace = new Workspace;
  pages->addWidget(workspace);
  workspace->setGrid(true);
  workspace->options = [this](const QString &s, const Obj &b) { return menuOptions(s, b); };
  workspace->monitorShown = [this](const QString &op, const QString &id, const Obj &params) {
    auto t = vm.targetFor(current);
    auto m = t ? vm.monitor(op, t.get(), params, id, false) : nullptr;
    return m && m->visible;
  };
  workspace->sampler = [this](QPoint g) { return stage->pickColor(g); };
  connect(workspace, &Workspace::edited, this, [this](const QString &label, const Obj &b, const Obj &c) {
    edit(label, 0, [&] {
      auto &t = target();
      const auto before = t["blocks"].toObject();
      t["blocks"] = b;
      t["comments"] = c;
      adoptData(t, before);
    });
  });
  connect(workspace, &Workspace::runRequested, this, [this](const QString &b) {
    if (auto t = vm.targetFor(current))
      vm.toggleScript(t, b);
  });
  connect(workspace, &Workspace::dragMoved, this, [this](QPoint g, bool on) {
    int i = on ? sprites->tileAt(sprites->mapFromGlobal(g)) : -1;
    if (sprites->marked != i) {
      sprites->marked = i;
      sprites->update();
    }
  });
  connect(workspace, &Workspace::draggedOut, this, [this](const Obj &part, QPoint g) {
    if (pack->parentWidget() && packBody->isVisible() && packBody->rect().contains(packBody->mapFromGlobal(g))) {
      addToBackpack({{"type", "script"}, {"name", "code"}, {"blocks", part}});
      return;
    }
    int i = sprites->rect().contains(sprites->mapFromGlobal(g)) ? sprites->tileAt(sprites->mapFromGlobal(g)) + 1 : 0;
    if (!i && stageTile->rect().contains(stageTile->mapFromGlobal(g)))
      i = -1;
    if (!i)
      return;
    int to = project.uids.value(qMax(0, i));
    if (to == current)
      return;
    edit(T("Copy blocks"), to, [&] {
      auto &t = project.targets[qMax(0, i)];
      auto all = t["blocks"].toObject();
      auto fresh = blocks::extract(part, blocks::rootOf(part), true);
      for (auto it = fresh.begin(); it != fresh.end(); ++it)
        all[it.key()] = *it;
      blocks::placeTop(all, blocks::rootOf(fresh), {40, 40});
      const auto before = t["blocks"].toObject();
      t["blocks"] = all;
      adoptData(t, before);
    });
  });
  connect(workspace, &Workspace::request, this, &Editor::handleRequest, Qt::QueuedConnection);
  connect(workspace, &Workspace::monitorToggled, this,
          [this](const QString &op, const QString &id, const QJsonObject &params, bool on) {
            if (auto t = vm.targetFor(current))
              vm.monitor(op, t.get(), params, id, true)->visible = on;
            vm.redraw = true;
            markModified();
            workspace->update();
          });
  connect(workspace, &Workspace::extensionsWanted, this, &Editor::extensionLibrary);
  connect(workspace, &Workspace::undoRequested, this, &Editor::undo);
  connect(workspace, &Workspace::redoRequested, this, &Editor::redo);

  auto page = [&](TileList *&list, AddButton *&add, const QString &ic, QWidget *editor) {
    auto p = new QFrame;
    p->setObjectName("panel");
    auto h = new QHBoxLayout(p);
    h->setContentsMargins(1, 1, 1, 1);
    h->setSpacing(0);
    auto side = new QWidget;
    side->setFixedWidth(152);
    side->setAttribute(Qt::WA_StyledBackground);
    side->setObjectName("side");
    side->setStyleSheet("QWidget#side{background:" + theme().panelAlt.name() + ";border-right:1px solid " +
                        theme().border.name(QColor::HexArgb) + ";}");
    auto v = new QVBoxLayout(side);
    v->setContentsMargins(0, 4, 1, 0);
    v->setSpacing(0);
    auto scroll = new QScrollArea;
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list = new TileList({96, 96});
    fill(scroll, list);
    v->addWidget(scroll, 1);
    auto foot = new QWidget;
    foot->setFixedHeight(64);
    v->addWidget(foot);
    add = new AddButton(ic, foot);
    add->move(49, 5);
    h->addWidget(side);
    h->addWidget(editor, 1);
    pages->addWidget(p);
  };
  AddButton *addSound;
  paint = new PaintEditor;
  paint->sampler = [this](QPoint g) { return stage->pickColor(g); };
  page(costumes, addArt, "sprite", paint);
  addArt->addChoice("brush", T("Paint"), [this] { paintNew(false); });
  addArt->addChoice("upload", T("Upload"), [this] { uploadCostume(false); });
  addArt->addChoice("hdupload", T("HD Upload"), [this] { uploadHd(false); });
  connect(paint, &PaintEditor::edited, this, [this](const QByteArray &data, const QString &format, QPointF center, int res) {
    int i = costumes->selected;
    edit(T("Edit costume"), current, [&] {
      auto list = target()["costumes"].toArray();
      if (i < 0 || i >= list.size())
        return;
      auto next = makeCostume(*project.assets, list[i].toObject()["name"].toString(), data, format, center.x(), center.y(), res);
      list[i] = next;
      target()["costumes"] = list;
      paintSignature = QString("%1|%2|%3").arg(current).arg(i).arg(assetKey(next));
    });
  });
  paint->ghosts = [this] { return ghosts(); };
  paint->fonts = [this] {
    QStringList names;
    for (auto v : project.root["customFonts"].toArray())
      names << v.toObject()["family"].toString();
    return names;
  };
  connect(paint, &PaintEditor::fontsWanted, this, [this](bool upload) { upload ? uploadFonts() : manageFonts(); });
  connect(paint, &PaintEditor::toolWanted, this, &Editor::costumeTool);
  connect(paint, &PaintEditor::undoRequested, this, &Editor::undo);
  connect(paint, &PaintEditor::redoRequested, this, &Editor::redo);
  connect(paint, &PaintEditor::renamed, this, [this](const QString &n) { renameAsset("costumes", costumes->selected, n); });
  sound = new SoundEditor(vm.mixer);
  page(sounds, addSound, "addsound", sound);
  addSound->addChoice("upload", T("Upload Sound"), [this] { uploadSound(); });
  connect(sound, &SoundEditor::uploadWanted, this, [this] { uploadSound(); });
  connect(sound, &SoundEditor::renamed, this, [this](const QString &n) { renameAsset("sounds", sounds->selected, n); });
  connect(sound, &SoundEditor::edited, this, [this](ClipP clip, const QString &label) {
    if (!clip)
      return;
    int i = sounds->selected;
    auto list = target()["sounds"].toArray();
    auto made = soundOf(i >= 0 && i < list.size() ? list[i].toObject()["name"].toString() : "sound1", *clip);
    if (label == "new") {
      this->addSound(made);
      return;
    }
    if (i < 0 || i >= list.size())
      return;
    soundSignature = QString("%1|%2|%3").arg(current).arg(i).arg(assetKey(made));
    edit(label, current, [&] {
      list[i] = made;
      target()["sounds"] = list;
    });
  });
  for (auto list : {costumes, sounds}) {
    bool art = list == costumes;
    const char *key = art ? "costumes" : "sounds";
    connect(list, &TileList::picked, this, [this, art](int i) {
      if (art) {
        if (auto t = vm.targetFor(current))
          vm.setCostumeIndex(*t, i);
        vm.flush(project);
        thumbs.remove("stage");
      } else
        soundIndex[current] = i;
      refreshAssets();
      refreshSprites();
    });
    list->folders = addonOn("folders");
    connect(list, &TileList::folderWanted, this, [this, key](int i, const QString &f) {
      renameAsset(key, i, f + "//" + target()[QLatin1String(key)].toArray()[i].toObject()["name"].toString().section("//", -1));
    });
    connect(list, &TileList::removeWanted, this, &Editor::removeAsset);
    connect(list, &TileList::moved, this, [this, key, art](int from, int to) {
      edit(T("Reorder"), current, [&] {
        auto a = target()[QLatin1String(key)].toArray();
        auto v = a.takeAt(from);
        a.insert(to, v);
        target()[QLatin1String(key)] = a;
        if (art)
          target()["currentCostume"] = to;
        else
          soundIndex[current] = to;
      });
    });
    connect(list, &TileList::droppedOutside, this, [this, key, art](int i, QPoint g) {
      auto a = target()[QLatin1String(key)].toArray()[i].toObject();
      if (packBody->isVisible() && packBody->rect().contains(packBody->mapFromGlobal(g))) {
        addToBackpack(packAsset(a, art ? "costume" : "sound"));
        return;
      }
      int to = sprites->rect().contains(sprites->mapFromGlobal(g)) ? sprites->tileAt(sprites->mapFromGlobal(g)) : -1;
      if (to >= 0)
        art ? this->addCostume(a, project.uids[to + 1]) : this->addSound(a, project.uids[to + 1]);
    });
    connect(list, &TileList::menuWanted, this, [this, art](int i, QPoint g) {
      QMenu m(this);
      auto dup = m.addAction(T("duplicate")), exp = m.addAction(T("export")), pk = m.addAction(T("add to backpack"));
      QAction *top = nullptr, *bottom = nullptr;
      if (addonOn("move-to-top-bottom")) {
        top = m.addAction(T("move to top"));
        bottom = m.addAction(T("move to bottom"));
      }
      auto now = target()[art ? "costumes" : "sounds"].toArray();
      folderMenu(m, art ? costumes : sounds, now[i].toObject()["name"].toString(),
                 [this, art, i](const QString &n) { renameAsset(art ? "costumes" : "sounds", i, n); });
      m.addSeparator();
      auto del = m.addAction(T("delete"));
      auto a = m.exec(g);
      if (a && (a == top || a == bottom))
        emit(art ? costumes : sounds)->moved(i, a == top ? 0 : int(now.size()) - 1);
      else if (a == dup)
        duplicateAsset(i);
      else if (a == exp)
        exportAsset(i);
      else if (a == pk)
        addToBackpack(packAsset(target()[art ? "costumes" : "sounds"].toArray()[i].toObject(), art ? "costume" : "sound"));
      else if (a == del)
        removeAsset(i);
    });
  }

  pages->addWidget(buildVariables());

  auto packHead = new QPushButton(T("Backpack"));
  packHead->setFixedHeight(29);
  packHead->setFocusPolicy(Qt::NoFocus);
  packHead->setStyleSheet("QPushButton{border-radius:0;border:1px solid " + theme().border.name(QColor::HexArgb) + ";background:" +
                          theme().panel.name() + ";}");
  l->addSpacing(8);
  l->addWidget(packHead);
  auto packScroll = new QScrollArea;
  packBody = packScroll;
  bool big = addonFlag("expanded-backpack", "upscale");
  int rows = addonOn("expanded-backpack") ? qBound(1, addonValue("expanded-backpack", "rows").toInt(1), 4) : 1;
  pack = new TileList(big ? QSize(112, 112) : QSize(80, 88));
  packScroll->setFixedHeight(16 + rows * (big ? 120 : 96));
  fill(packScroll, pack);
  packScroll->setVisible(backpackOpen);
  l->addWidget(packScroll);
  connect(packHead, &QPushButton::clicked, this, [this] {
    backpackOpen = !backpackOpen;
    packBody->setVisible(backpackOpen);
  });
  connect(pack, &TileList::activated, this, [this](int i) { useBackpack(i, {}); });
  connect(pack, &TileList::droppedOutside, this, &Editor::useBackpack);
  connect(pack, &TileList::moved, this, [this](int from, int to) {
    auto v = backpack.takeAt(from);
    backpack.insert(to, v);
    saveBackpack();
  });
  connect(pack, &TileList::removeWanted, this, [this](int i) {
    if (QMessageBox::question(this, T("Backpack"), T("Delete this item from your backpack?")) != QMessageBox::Yes)
      return;
    backpack.removeAt(i);
    saveBackpack();
  });
  refreshBackpack();
  return w;
}
QWidget *Editor::buildRight() {
  auto w = new QWidget;
  auto l = new QVBoxLayout(w);
  l->setContentsMargins(0, 0, 9, 8);
  l->setSpacing(0);
  controls = new QWidget;
  controls->setFixedHeight(45);
  auto top = new QHBoxLayout(controls);
  top->setContentsMargins(0, 0, 0, 0);
  top->setSpacing(2);
  // Two halves of the same width keep the pause button in the middle.
  auto half = [&] {
    auto g = new QWidget;
    g->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    auto r = new QHBoxLayout(g);
    r->setContentsMargins(0, 0, 0, 0);
    r->setSpacing(2);
    return r;
  };
  auto first = half(), last = half();
  auto add = [&](QHBoxLayout *to, const QString &ic, const QString &tip, std::function<void()> fn) {
    auto b = flatButton(ic, tip, 32);
    connect(b, &QPushButton::clicked, this, fn);
    to->addWidget(b);
    return b;
  };
  top->addWidget(first->parentWidget(), 1);
  flag = add(first, "flag", T("Go"), [this] {
    if (QApplication::keyboardModifiers() & Qt::ShiftModifier)
      vm.opt.turbo = !vm.opt.turbo;
    else if (QApplication::keyboardModifiers() & Qt::ControlModifier && addonOn("mute-project"))
      muteButton->click();
    else {
      vm.setPaused(false);
      vm.greenFlag();
    }
    refreshButtons();
  });
  pause = add(top, "pause", T("Pause"), [this] {
    vm.setPaused(!vm.isPaused());
    refreshButtons();
  });
  pause->setVisible(addonOn("pause"));
  top->addWidget(last->parentWidget(), 1);
  stopButton = add(first, "stop", T("Stop"), [this] {
    vm.setPaused(false);
    vm.stopAll();
    refreshButtons();
  });
  muteButton = add(last, "sound", T("Mute"), [this] { volumeSlider->setValue(volumeSlider->value() ? 0 : qMax(10, settings.value("volume", 100).toInt())); });
  volumeSlider = new QSlider(Qt::Horizontal);
  volumeSlider->setRange(0, 100);
  volumeSlider->setFixedWidth(80);
  volumeSlider->setFocusPolicy(Qt::NoFocus);
  volumeSlider->setAccessibleName(T("Volume"));
  volumeSlider->setValue(volume);
  connect(volumeSlider, &QSlider::valueChanged, this, [this](int v) {
    volume = v;
    vm.mixer.setMaster(v / 100.);
    if (v)
      settings.setValue("volume", v);
    refreshButtons();
  });
  last->addWidget(volumeSlider);
  muteButton->setVisible(addonOn("mute-project") || addonOn("vol-slider"));
  cloneLabel = new QLabel;
  cloneLabel->setStyleSheet("padding-left:6px;");
  cloneLabel->hide();
  first->addWidget(cloneLabel);
  turboLabel = new QLabel(T("Turbo Mode"));
  turboLabel->setStyleSheet("color:#ffab19;font-weight:bold;padding-left:6px;");
  first->addWidget(turboLabel);
  first->addStretch();
  last->addStretch();
  fullButton = add(last, "full", T("Enter full screen mode"), [this] { setFullscreen(!fullscreen); });
  l->addWidget(controls, 0, Qt::AlignHCenter);
  stage = new StageView(vm);
  stage->setEditing(!fullscreen);
  if (!headless)
    stage->useGpu(settings.value("gpu", true).toBool(), settings.value("smoothEdges", true).toBool());
  l->addWidget(stage, 0, Qt::AlignCenter);
  connect(stage, &StageView::targetMoved, this, [this](int uid) {
    if (uid != current)
      selectTarget(uid);
    markModified();
    refreshInfo();
  });
  connect(stage, &StageView::targetClicked, this, [this](int uid) {
    if (!vm.busy())
      selectTarget(uid);
  });
  connect(stage, &StageView::monitorEdited, this, [this] {
    markModified();
    workspace->update();
  });

  pane = new QWidget;
  l->addSpacing(8);
  l->addWidget(pane, 1);
  auto row = new QHBoxLayout(pane);
  row->setContentsMargins(0, 0, 0, 0);
  row->setSpacing(8);
  auto box = new QFrame;
  box->setObjectName("panel");
  auto v = new QVBoxLayout(box);
  v->setContentsMargins(1, 1, 1, 1);
  v->setSpacing(0);
  auto info = new QWidget;
  info->setObjectName("info");
  info->setAttribute(Qt::WA_StyledBackground);
  info->setFixedHeight(100);
  info->setStyleSheet("QWidget#info{background:" + theme().panelAlt.name() + ";border-top-left-radius:7px;border-top-right-radius:7px;border-bottom:1px solid " +
                      theme().border.name(QColor::HexArgb) + ";} QLineEdit{padding:0 8px;}");
  auto g = new QVBoxLayout(info);
  g->setContentsMargins(12, 8, 12, 8);
  auto one = new QHBoxLayout, two = new QHBoxLayout;
  one->setSpacing(6);
  two->setSpacing(6);
  g->addLayout(one);
  g->addLayout(two);
  auto label = [&](QHBoxLayout *to, const QString &s, bool optional = true) {
    auto h = new QLabel(s);
    to->addWidget(h);
    if (optional)
      infoLabels << h;
  };
  auto field = [&](QHBoxLayout *to, const QString &name, int width) {
    auto e = new QLineEdit;
    e->setAccessibleName(name);
    e->setToolTip(name);
    if (width) {
      e->setMinimumWidth(38);
      e->setMaximumWidth(width);
    }
    to->addWidget(e, width ? 0 : 1);
    return e;
  };
  label(one, T("Sprite"));
  nameEdit = field(one, T("Sprite name"), 0);
  connect(nameEdit, &QLineEdit::editingFinished, this, [this] {
    auto n = nameEdit->text().trimmed();
    if (onStage() || n.isEmpty() || n == target()["name"].toString()) {
      refreshInfo();
      return;
    }
    renameSprite(project.indexOf(current), n);
  });
  auto number = [this](QLineEdit *e, std::function<void(Target &, double)> fn) {
    connect(e, &QLineEdit::editingFinished, this, [this, e, fn] {
      bool ok;
      double n = e->text().toDouble(&ok);
      auto t = vm.targetFor(current);
      if (ok && t && !t->stage() && e->isModified()) {
        fn(*t, n);
        vm.redraw = true;
        markModified();
      }
      e->setModified(false);
      refreshInfo();
    });
  };
  auto glyph = [&](QHBoxLayout *to, const QString &n) {
    auto h = new QLabel;
    h->setPixmap(icon(n, theme().text).pixmap(14, 14));
    to->addWidget(h);
  };
  glyph(one, "x");
  xEdit = field(one, T("x position"), 58);
  glyph(one, "y");
  yEdit = field(one, T("y position"), 58);
  number(xEdit, [this](Target &t, double n) { vm.moveTo(t, n, t.y); });
  number(yEdit, [this](Target &t, double n) { vm.moveTo(t, t.x, n); });
  label(two, T("Show"));
  showButton = flatButton("eye", T("Show sprite"), 30);
  hideButton = flatButton("eyeoff", T("Hide sprite"), 30);
  for (auto b : {showButton, hideButton}) {
    b->setCheckable(true);
    b->setAutoExclusive(true);
    two->addWidget(b);
    connect(b, &QPushButton::clicked, this, [this, b] {
      if (auto t = vm.targetFor(current); t && !t->stage()) {
        t->visible = b == showButton;
        vm.redraw = true;
        markModified();
      }
    });
  }
  two->addStretch();
  label(two, T("Size"));
  sizeEdit = field(two, T("Size"), 58);
  number(sizeEdit, [this](Target &t, double n) { vm.setSize(t, n); });
  two->addStretch();
  label(two, T("Direction"));
  dirEdit = field(two, T("Direction"), 58);
  number(dirEdit, [this](Target &t, double n) { vm.setDirection(t, n); });
  auto dial = flatButton("redo", T("Direction and rotation style"), 24);
  connect(dial, &QPushButton::clicked, this, &Editor::directionPopup);
  two->addWidget(dial);
  v->addWidget(info);

  auto area = new QScrollArea;
  area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  sprites = new TileList({70, 64});
  fill(area, sprites);
  v->addWidget(area, 1);
  auto addOne = new AddButton("sprite", box);
  addOne->addChoice("brush", T("Paint"), [this] {
    auto t = makeTarget(false, "Sprite1");
    t["costumes"] = Arr{makeCostume(*project.assets, "costume1",
                                    "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"2\" height=\"2\" viewBox=\"-1 -1 2 2\"/>", "svg", 0, 0)};
    addSprite(t);
    setTab(1);
  });
  addOne->addChoice("upload", T("Upload Sprite"), [this] { uploadSprite(); });
  sprites->folders = addonOn("folders");
  connect(sprites, &TileList::folderWanted, this, [this](int i, const QString &f) {
    renameSprite(i + 1, f + "//" + project.targets[i + 1]["name"].toString().section("//", -1));
  });
  connect(sprites, &TileList::picked, this, [this](int i) { selectTarget(project.uids.value(i + 1)); });
  connect(sprites, &TileList::removeWanted, this, [this](int i) { removeTarget(i + 1); });
  connect(sprites, &TileList::moved, this, [this](int from, int to) {
    edit(T("Reorder sprites"), 0, [&] {
      project.targets.move(from + 1, to + 1);
      project.uids.move(from + 1, to + 1);
    });
  });
  connect(sprites, &TileList::droppedOutside, this, [this](int i, QPoint g) {
    if (packBody->isVisible() && packBody->rect().contains(packBody->mapFromGlobal(g))) {
      vm.flush(project);
      addToBackpack({{"type", "sprite"}, {"name", project.targets[i + 1]["name"]},
                     {"data", QString::fromLatin1(project.exportSprite(i + 1).toBase64())}});
    }
  });
  connect(sprites, &TileList::menuWanted, this, [this](int i, QPoint g) {
    QMenu m(this);
    auto dup = m.addAction(T("duplicate")), exp = m.addAction(T("export")), pk = m.addAction(T("add to backpack"));
    folderMenu(m, sprites, project.targets[i + 1]["name"].toString(), [this, i](const QString &n) { renameSprite(i + 1, n); });
    m.addSeparator();
    auto del = m.addAction(T("delete"));
    auto a = m.exec(g);
    if (a != dup && a != exp && a != pk && a != del)
      return;
    vm.flush(project);
    if (a == dup)
      duplicateTarget(i + 1);
    else if (a == del)
      removeTarget(i + 1);
    else
      try {
        auto data = project.exportSprite(i + 1);
        auto name = project.targets[i + 1]["name"].toString();
        if (a == pk) {
          addToBackpack({{"type", "sprite"}, {"name", name}, {"data", QString::fromLatin1(data.toBase64())}});
          return;
        }
        auto path = QFileDialog::getSaveFileName(this, T("Export sprite"), name + ".sprite3", T("Sprites (*.sprite3)"));
        if (path.isEmpty())
          return;
        QSaveFile f(path);
        if (exp && (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size() || !f.commit()))
          throw f.errorString();
      } catch (QString error) {
        warn(T("Could not export the sprite"), error);
      }
  });
  row->addWidget(box, 1);

  auto side = new QFrame;
  side->setObjectName("panel");
  side->setFixedWidth(72);
  auto s = new QVBoxLayout(side);
  s->setContentsMargins(3, 10, 3, 6);
  s->setSpacing(5);
  auto centred = [&](const QString &text, bool bold) {
    auto h = new QLabel(text);
    h->setAlignment(Qt::AlignCenter);
    if (bold)
      h->setObjectName("head");
    s->addWidget(h);
    return h;
  };
  centred(T("Stage"), true);
  stageTile = new TileList({62, 64});
  stageTile->canRemove = stageTile->canMove = false;
  stageTile->setFixedHeight(76);
  connect(stageTile, &TileList::picked, this, [this] { selectTarget(project.uids.value(0)); });
  s->addWidget(stageTile);
  centred(T("Backdrops"), false);
  backdropCount = centred("1", false);
  s->addStretch();
  s->addSpacing(54);
  auto addBack = new AddButton("backdrop", side);
  addBack->addChoice("brush", T("Paint"), [this] { paintNew(true); });
  addBack->addChoice("upload", T("Upload Backdrop"), [this] { uploadCostume(true); });
  addBack->addChoice("hdupload", T("HD Upload"), [this] { uploadHd(true); });
  row->addWidget(side);
  // The event filter keeps both in their corners.
  addOne->setProperty("corner", true);
  addBack->setProperty("corner", true);
  return w;
}
void Editor::layoutStage() {
  if (!stage)
    return;
  double ratio = double(vm.opt.height) / vm.opt.width;
  menubar->setVisible(!fullscreen);
  left->setVisible(!fullscreen);
  pane->setVisible(!fullscreen);
  divider->setVisible(!fullscreen);
  fullButton->setIcon(icon(fullscreen ? "unfull" : "full"));
  fullButton->setToolTip(fullscreen ? T("Exit full screen mode") : T("Enter full screen mode"));
  // The script area and the sprite list always keep some room.
  int most = qMin(width() - 660, int((height() - 330) / ratio));
  int w = qBound(240, qRound(width() * stageShare), qMax(240, most));
  if (fullscreen) {
    w = int(qMin(double(width()), (height() - controls->height()) / ratio));
    right->setMinimumWidth(0);
    right->setMaximumWidth(QWIDGETSIZE_MAX);
  } else
    right->setFixedWidth(w + 9);
  stage->setFixedSize(w, int(w * ratio));
  controls->setFixedWidth(w);
  controls->layout()->setContentsMargins(fullscreen ? 6 : 0, 0, fullscreen ? 6 : 0, 0);
  right->layout()->setContentsMargins(fullscreen ? QMargins() : QMargins(0, 0, 9, 8));
  for (auto h : infoLabels)
    h->setVisible(w >= 420);
  volumeSlider->setVisible(addonOn("vol-slider") && w >= 345);
  volumeSlider->setFixedWidth(fullscreen ? 140 : 80);
  right->layout()->activate();
}
void Editor::setFullscreen(bool on) {
  fullscreen = on;
  stage->setEditing(!on);
  if (!headless)
    on ? showFullScreen() : showNormal();
  layoutStage();
}
void Editor::setStageWidth(int w) {
  stageShare = double(w) / qMax(1, width());
  layoutStage();
}
void Editor::resizeEvent(QResizeEvent *e) {
  QMainWindow::resizeEvent(e);
  layoutStage();
}
void Editor::setTab(int i) {
  tab = i;
  tabs[i]->setChecked(true);
  pages->setCurrentIndex(i);
  const char *icons[] = {"code", "brush", "sound", "list"};
  for (int k = 0; k < 4; ++k)
    tabs[k]->setIcon(icon(icons[k], k == i ? theme().accent : theme().text));
  if (!project.targets.isEmpty()) {
    vm.flushAssets(project);
    refreshAssets();
    refreshVariables(true);
  }
}

// ---------------------------------------------------------------- refresh

void Editor::refresh() {
  if (project.targets.isEmpty())
    return;
  refreshWorkspace();
  refreshAssets();
  refreshSprites();
  refreshInfo();
  refreshButtons();
  refreshVariables(true);
  if (addonOn("block-count")) {
    qsizetype n = 0;
    for (int i = 0; i < project.targets.size(); ++i) {
      auto &known = counted[project.uids[i]];
      if (auto all = project.targets[i].value("blocks").toObject(); all != known.first) {
        qsizetype k = 0;
        for (auto v : std::as_const(all))
          k += !v[u"shadow"].toBool();
        known = {all, k};
      }
      n += known.second;
    }
    blockLabel->setText(T("%1 blocks").arg(QLocale().toString(n)));
  }
  stage->refresh();
}
void Editor::refreshWorkspace() {
  QVector<DataItem> data;
  QVector<QPair<QString, QString>> messages;
  auto collect = [&](const Obj &t, bool global) {
    for (int kind = 0; kind < 3; ++kind) {
      auto all = t.value(QLatin1String(dataKinds[kind].key)).toObject();
      for (auto it = all.begin(); it != all.end(); ++it)
        data << DataItem{it.key(), it->toArray().at(0).toString(), kind, global};
    }
  };
  collect(project.targets[0], true);
  if (!onStage())
    collect(target(), false);
  std::sort(data.begin(), data.end(), [](auto &a, auto &b) { return a.name.compare(b.name, Qt::CaseInsensitive) < 0; });
  auto b = project.targets[0]["broadcasts"].toObject();
  for (auto it = b.begin(); it != b.end(); ++it)
    messages << qMakePair(it->toString(), it.key());
  std::sort(messages.begin(), messages.end());
  QStringList ext;
  for (auto v : project.root["extensions"].toArray())
    ext << v.toString();
  workspace->setTarget(target(), current, data, messages, ext, onStage());
  auto list = target()["costumes"].toArray();
  if (!list.isEmpty())
    workspace->setWatermark(thumb(list[qBound(0, target()["currentCostume"].toInt(), int(list.size()) - 1)].toObject(), {60, 60}).toImage());
}
QPixmap Editor::thumb(const Obj &c, QSize size) {
  auto key = QString("%1|%2x%3").arg(assetKey(c)).arg(size.width()).arg(size.height());
  if (thumbs.contains(key))
    return thumbs[key];
  QPixmap out(size * 2);
  out.fill(Qt::transparent);
  try {
    auto data = project.assets->get(assetKey(c));
    QPainter p(&out);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    auto fit = [&](QSizeF s) {
      s.scale(out.size(), Qt::KeepAspectRatio);
      return QRectF(QPointF(out.width() - s.width(), out.height() - s.height()) / 2, s);
    };
    if (c["dataFormat"] == "svg") {
      SvgArt::load(data).render(p, out.rect());
    } else if (auto img = QImage::fromData(data); !img.isNull())
      p.drawImage(fit(img.size()), img);
  } catch (QString) {
    // A missing asset shows as an empty tile.
  }
  out.setDevicePixelRatio(2);
  return thumbs[key] = out;
}
QPixmap Editor::soundThumb(QSize size) { return icon("sound", theme().accent).pixmap(size); }
ClipP Editor::clipOf(const Obj &s) {
  try {
    return decodeAudio(project.assets->get(assetKey(s)));
  } catch (QString) {
    return {};
  }
}
void Editor::refreshAssets() {
  bool back = onStage();
  tabs[1]->setText(back ? T("Backdrops") : T("Costumes"));
  addArt->setGlyph(back ? "backdrop" : "sprite");
  if (tab == 1) {
    auto list = target()["costumes"].toArray();
    QVector<TileList::Tile> t;
    for (auto v : list) {
      auto c = v.toObject();
      // There can be hundreds, so each is drawn when it scrolls into view.
      t << TileList::Tile{c["name"].toString(), " ", {}, true, [this, c](TileList::Tile &tile) {
        auto key = assetKey(c);
        if (!artSizes.contains(key)) {
          QSizeF s;
          try {
            auto data = project.assets->get(key);
            s = c["dataFormat"] == "svg" ? svgBox(data, QSvgRenderer(readySvg(data))).size()
                                         : QSizeF(QImage::fromData(data).size()) / qMax(1, c["bitmapResolution"].toInt(1));
          } catch (QString) {
          }
          artSizes[key] = s;
        }
        auto s = artSizes[key];
        tile.art = thumb(c, {80, 56});
        tile.detail = QString("%1 x %2").arg(qCeil(s.width())).arg(qCeil(s.height()));
      }};
    }
    int i = qBound(-1, target()["currentCostume"].toInt(), int(list.size()) - 1);
    costumes->canRemove = list.size() > 1;
    costumes->setTiles(t, i);
    if (i < 0) {
      paint->clearCostume();
      paintSignature.clear();
    } else {
      auto c = list[i].toObject();
      auto sign = QString("%1|%2|%3").arg(current).arg(i).arg(assetKey(c));
      if (sign != paintSignature)
        try {
          paint->setPage({vm.opt.width, vm.opt.height});
          paint->setCostume(c["name"].toString(), project.assets->get(assetKey(c)), c["dataFormat"] == "svg",
                            {c["rotationCenterX"].toDouble(), c["rotationCenterY"].toDouble()},
                            c["bitmapResolution"].toDouble(1),
                            !paintSignature.startsWith(sign.section('|', 0, 1) + "|"));
          paintSignature = sign;
        } catch (QString) {
          paint->clearCostume();
        }
    }
  } else if (tab == 2) {
    auto list = target()["sounds"].toArray();
    QVector<TileList::Tile> t;
    for (auto v : list) {
      auto s = v.toObject();
      double sec = s["sampleCount"].toDouble() / qMax(1., s["rate"].toDouble(44100));
      TileList::Tile tile{s["name"].toString(), QString::number(sec, 'f', 2) + "s", soundThumb({48, 48}), true, {}};
      if (sec <= 0) // loaded by a script, so its length is not known yet
        tile.fill = [this, s](TileList::Tile &x) {
          if (auto clip = clipOf(s))
            x.detail = QString::number(clip->seconds(), 'f', 2) + "s";
        };
      t << tile;
    }
    int i = qBound(-1, soundIndex.value(current), int(list.size()) - 1);
    sounds->setTiles(t, i);
    if (i < 0) {
      sound->clearSound();
      soundSignature.clear();
    } else {
      auto s = list[i].toObject();
      auto sign = QString("%1|%2|%3").arg(current).arg(i).arg(assetKey(s));
      if (sign != soundSignature) {
        sound->setSound(s["name"].toString(), clipOf(s));
        soundSignature = sign;
      }
    }
  }
}
void Editor::refreshSprites() {
  if (project.targets.isEmpty())
    return;
  auto art = [&](const Obj &t, QSize size) {
    auto list = t["costumes"].toArray();
    int i = t["currentCostume"].toInt();
    if (auto live = vm.targetFor(project.uids[&t - project.targets.constData()]))
      i = live->costume;
    return list.isEmpty() ? QPixmap() : thumb(list[qBound(0, i, int(list.size()) - 1)].toObject(), size);
  };
  QVector<TileList::Tile> tiles;
  for (int i = 1; i < project.targets.size(); ++i)
    tiles << TileList::Tile{project.targets[i]["name"].toString(), {}, art(std::as_const(project.targets)[i], {60, 42})};
  int at = project.indexOf(current);
  sprites->setTiles(tiles, at - 1);
  auto back = art(std::as_const(project.targets)[0], {56, 42});
  stageTile->setTiles({{T("Stage"), {}, back}}, at == 0 ? 0 : -1);
  backdropCount->setText(QString::number(project.targets[0]["costumes"].toArray().size()));
}
void Editor::refreshInfo() {
  auto t = vm.targetFor(current);
  bool sprite = t && !t->stage();
  for (auto w : std::initializer_list<QWidget *>{nameEdit, xEdit, yEdit, sizeEdit, dirEdit, showButton, hideButton})
    w->setEnabled(sprite);
  auto put = [](QLineEdit *e, const QString &s) {
    if (!e->hasFocus() || !e->isModified())
      if (e->text() != s)
        e->setText(s);
  };
  put(nameEdit, t ? t->sprite->name : QString());
  put(xEdit, sprite ? QString::number(qRound(t->x)) : "");
  put(yEdit, sprite ? QString::number(qRound(t->y)) : "");
  put(sizeEdit, sprite ? QString::number(qRound(t->size)) : "");
  put(dirEdit, sprite ? QString::number(qRound(t->dir)) : "");
  auto &on = sprite && t->visible ? showButton : hideButton;
  if (sprite && !on->isChecked())
    on->setChecked(true);
}
void Editor::refreshButtons() {
  undoAction->setEnabled(position > 0);
  redoAction->setEnabled(position < history.size());
  undoAction->setText(position ? T("Undo") + ": " + history[position - 1].label : T("Undo"));
  turboAction->setText(vm.opt.turbo ? T("Turn off Turbo Mode") : T("Turn on Turbo Mode"));
  fpsAction->setText(vm.opt.fps == 60 ? T("Turn off 60 FPS Mode") : T("Turn on 60 FPS Mode"));
  turboLabel->setVisible(vm.opt.turbo);
  pause->setIcon(icon(vm.isPaused() ? "resume" : "pause"));
  pause->setToolTip(vm.isPaused() ? T("Resume") : T("Pause"));
  muteButton->setIcon(icon(volume ? "sound" : "mute"));
  muteButton->setToolTip(volume ? T("Mute") : T("Unmute"));
}
void Editor::tick() {
  bool was = flag->property("running").toBool();
  vm.step();
  sinceStep.start();
  bool flowing = vm.opt.interpolate || smoothMotion;
  if (flowing && !smooth.isActive())
    smooth.start();
  else if (!flowing && smooth.isActive()) {
    smooth.stop();
    stage->lerp = 1;
  }
  if (vm.drawing() || vm.isPaused())
    stage->refresh();
  bool now = vm.busy();
  if (was != now) {
    flag->setProperty("running", now);
    flag->setStyleSheet(now ? "QPushButton{background:rgba(76,191,86,0.3);border-radius:4px;}" : "");
    stopButton->setGraphicsEffect(nullptr);
  }
  if (auto t = vm.targetFor(current))
    workspace->setGlow(vm.glowing(t->sprite.get()));
  if (++frame % 4 == 0 && !fullscreen) {
    refreshInfo();
    refreshVariables(false);
    int n = vm.cloneCount();
    cloneLabel->setVisible(n && addonOn("clones"));
    cloneLabel->setText(addonFlag("clones", "showicononly") ? "⧉ " + QString::number(n) : T("Clones: %1").arg(n));
  }
  if (frame % 30 == 0 && !fullscreen && (tab == 1 || tab == 2) && vm.flushAssets(project))
    refreshAssets();
  stage->canDrag = !addonOn("disable-stage-drag-select") || (addonValue("disable-stage-drag-select", "drag_while_stopped").toBool() && !now);
}
void Editor::selectTarget(int uid) {
  if (project.indexOf(uid) < 0 || uid == current)
    return;
  vm.flush(project);
  current = uid;
  refresh();
}

// ---------------------------------------------------------------- input

QString keyName(QKeyEvent *e) {
  static const QHash<int, QString> names = {
      {Qt::Key_Space, "space"},      {Qt::Key_Left, "left arrow"},   {Qt::Key_Right, "right arrow"},
      {Qt::Key_Up, "up arrow"},      {Qt::Key_Down, "down arrow"},   {Qt::Key_Return, "enter"},
      {Qt::Key_Enter, "enter"},      {Qt::Key_Backspace, "backspace"}, {Qt::Key_Delete, "delete"},
      {Qt::Key_Shift, "shift"},      {Qt::Key_CapsLock, "caps lock"}, {Qt::Key_ScrollLock, "scroll lock"},
      {Qt::Key_Control, "control"},  {Qt::Key_Escape, "escape"},     {Qt::Key_Insert, "insert"},
      {Qt::Key_Home, "home"},        {Qt::Key_End, "end"},           {Qt::Key_PageUp, "page up"},
      {Qt::Key_PageDown, "page down"}, {Qt::Key_Tab, "tab"}};
  if (auto n = names.value(e->key()); !n.isEmpty())
    return n;
  // Letters come from the key itself so that a release always matches.
  if (e->key() >= Qt::Key_A && e->key() <= Qt::Key_Z)
    return QString(QChar(e->key())).toLower();
  return e->text().left(1).toLower();
}
bool Editor::eventFilter(QObject *o, QEvent *e) {
  if (o == divider && !fullscreen) {
    if (e->type() == QEvent::MouseButtonPress) {
      dragFrom = stage->width() + int(static_cast<QMouseEvent *>(e)->globalPosition().x());
      return true;
    }
    if (e->type() == QEvent::MouseMove && static_cast<QMouseEvent *>(e)->buttons() & Qt::LeftButton) {
      setStageWidth(dragFrom - int(static_cast<QMouseEvent *>(e)->globalPosition().x()));
      setStageWidth(stage->width()); // do not run past the limits
      settings.setValue("stageShare", stageShare);
      QToolTip::showText(static_cast<QMouseEvent *>(e)->globalPosition().toPoint() + QPoint(12, 0), stageSizeText(), divider);
      return true;
    }
    if (e->type() == QEvent::MouseButtonDblClick) {
      setStageWidth(vm.opt.width);
      settings.setValue("stageShare", stageShare);
      QToolTip::showText(static_cast<QMouseEvent *>(e)->globalPosition().toPoint() + QPoint(12, 0), stageSizeText(), divider);
      return true;
    }
  }
  if (e->type() == QEvent::Resize && (o == pane || o->objectName() == "panel"))
    for (auto b : o->findChildren<AddButton *>(Qt::FindDirectChildrenOnly))
      if (b->property("corner").toBool())
        QMetaObject::invokeMethod(b, [b] { b->place(); }, Qt::QueuedConnection);
  if ((e->type() == QEvent::KeyPress || e->type() == QEvent::KeyRelease) && o == windowHandle()) {
    auto k = static_cast<QKeyEvent *>(e);
    bool down = e->type() == QEvent::KeyPress;
    auto f = QApplication::focusWidget();
    bool typing = f && (qobject_cast<QLineEdit *>(f) || qobject_cast<QPlainTextEdit *>(f) || qobject_cast<QTextEdit *>(f));
    if (down && fullscreen && k->key() == Qt::Key_Escape) {
      setFullscreen(false);
      return true;
    }
    if (!(down && (typing || QApplication::activeModalWidget() || (k->modifiers() & (Qt::ControlModifier | Qt::AltModifier) &&
                                                                    k->key() != Qt::Key_Control))))
      if (auto n = keyName(k); !n.isEmpty() && !(k->isAutoRepeat() && !down))
        vm.key(n, down);
    if (down && !k->isAutoRepeat() && !k->modifiers() && k->key() >= Qt::Key_F1 && k->key() <= Qt::Key_F12 && !vm.isPaused())
      vm.startHats("rng_whenKey", "F" + QString::number(k->key() - Qt::Key_F1 + 1));
  }
  return QMainWindow::eventFilter(o, e);
}
void Editor::closeEvent(QCloseEvent *e) {
  if (!discard())
    e->ignore();
  else if (!headless && !fullscreen)
    settings.setValue("window", saveGeometry());
}
void Editor::dragEnterEvent(QDragEnterEvent *e) {
  if (e->mimeData()->hasUrls() && addonOn("drag-drop"))
    e->acceptProposedAction();
}
void Editor::dropEvent(QDropEvent *e) {
  for (auto &u : e->mimeData()->urls()) {
    auto path = u.toLocalFile();
    if (path.endsWith(".sb3", Qt::CaseInsensitive)) {
      if (discard())
        openFile(path);
      return;
    }
    if (!path.isEmpty())
      importFile(path);
  }
}
