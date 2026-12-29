#include "editor/editor.h"
#include "base/addons.h"
#include <cmath>

static const Korean texts{
    {"The costumes are open in their own window.", "모양이 별도의 창에 열려 있습니다."},
    {"Show the window", "창 보기"},
    {"Put back here", "여기로 되돌리기"},
    {"Search sprites", "스프라이트 찾기"},
    {"Search costumes", "모양 찾기"},
    {"Search backdrops", "배경 찾기"},
    {"Search sounds", "소리 찾기"},
    {"Choose what is shown, and where", "보일 것과 놓을 자리를 화면에서 직접 고릅니다"},
};
// Wayland does not tell where windows are, so a point cannot be found in another one.
static bool sharedPositions() { return !QGuiApplication::platformName().startsWith("wayland"); }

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
  bool stageFirst = addonOn("editor-stage-left");
  row->addWidget(stageFirst ? right : left, !stageFirst);
  row->addWidget(divider);
  row->addWidget(stageFirst ? left : right, stageFirst);
  right->setObjectName("stageArea");
  makeMovable(right, "editor-stage-left", body);
  setCentralWidget(body);
  placeCostumes();
  setTab(tab);
  layoutStage();
}
QMenu *Editor::settingsMenu() {
  auto m = new QMenu;
  m->addAction(theme().dark ? T("Switch To Light Mode") : T("Switch To Dark Mode"), this, [this] {
    settings.setValue("dark", !theme().dark);
    setTheme(!theme().dark, theme().accent);
    QTimer::singleShot(0, this, &Editor::applyTheme);
  });
  auto colors = m->addMenu(T("Block Colors"));
  for (auto [name, id] : {std::pair{T("Original"), "three"}, {T("High Contrast"), "contrast"}, {T("Dark"), "dark"}}) {
    auto a = colors->addAction(name, this, [this, id = QString(id)] {
      settings.setValue("blocks", id);
      setBlockTheme(id);
      QTimer::singleShot(0, this, &Editor::applyTheme);
    });
    a->setCheckable(true);
    a->setChecked(settings.value("blocks", "three") == id);
  }
  auto accents = m->addMenu(T("Accent"));
  for (auto [name, c] : {std::pair{T("Red"), "#ff4c4c"}, {T("Purple"), "#855cd6"}, {T("Blue"), "#4c97ff"}}) {
    QPixmap dot(32, 32);
    dot.fill(QColor(c));
    accents->addAction(dot, name, this, [this, c = QString(c)] {
      settings.setValue("accent", c);
      setTheme(theme().dark, QColor(c));
      QTimer::singleShot(0, this, &Editor::applyTheme);
    });
  }
  auto languages = m->addMenu(T("Language"));
  for (auto [name, code] : {std::pair{"English", "en"}, {"한국어", "ko"}}) {
    auto a = languages->addAction(name, this, [this, code = QString(code)] { setLanguage(code); });
    a->setCheckable(true);
    a->setChecked(isKorean() == (code == QLatin1String("ko")));
  }
  m->addSeparator();
  m->addAction(T("Size, scrolling and graphics..."), this, &Editor::preferencesDialog);
  m->addSeparator();
  m->addAction(T("Look for updates..."), this, [this] { lookForUpdate(true); });
  auto tell = m->addAction(T("Tell me about new versions"), this, [this](bool on) { settings.setValue("lookForUpdates", on); });
  tell->setCheckable(true);
  tell->setChecked(settings.value("lookForUpdates", true).toBool());
  return m;
}
QMenu *Editor::fileMenu() {
  auto m = new QMenu;
  m->addAction(T("New"), QKeySequence("Ctrl+N"), this, [this] {
    if (discard())
      load(Project::blank(), T("Project"));
  });
  m->addAction(T("New window"), this, [] {
    QProcess::startDetached(programPath(), {});
  });
  m->addSeparator();
  m->addAction(T("Load from your computer"), this, [this] {
    if (!discard())
      return;
    auto path = QFileDialog::getOpenFileName(this, T("Load from your computer"), {}, T("Scratch projects (*.sb3 project.json)"));
    if (!path.isEmpty())
      openFile(path);
  });
  m->addAction(T("Open from a web address..."), this, &Editor::askUrl);
  m->addAction(T("Save to your computer"), this, [this] { save(false); });
  m->addAction(T("Save as..."), this, [this] { save(true); });
  m->addSeparator();
  m->addAction(T("Restore points"), this, &Editor::restorePoints);
  m->addAction(T("Versions and working together (Git)..."), this, &Editor::versionsDialog);
  return m;
}
QMenu *Editor::editMenu() {
  auto m = new QMenu;
  undoAction = m->addAction(T("Undo"), this, &Editor::undo);
  redoAction = m->addAction(T("Redo"), this, &Editor::redo);
  m->addSeparator();
  turboAction = m->addAction("", this, [this] {
    vm.opt.turbo = !vm.opt.turbo;
    refreshButtons();
  });
  m->addAction(T("Change Username"), this, [this] {
    bool ok = false;
    auto name = askText(this, T("Change Username"), T("New username:"), vm.opt.username, &ok).trimmed();
    if (ok) {
      vm.opt.username = name;
      settings.setValue("username", name);
    }
  });
  m->addSeparator();
  m->addAction(T("Fonts in this project") + "...", this, &Editor::manageFonts);
  m->addAction(T("Advanced Settings"), this, &Editor::advancedDialog);
  return m;
}
void Editor::helpDialog() {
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
}
QWidget *Editor::buildMenuBar() {
  auto bar = new QWidget;
  bar->setObjectName("menubar");
  bar->setAttribute(Qt::WA_StyledBackground);
  const bool compact = addonOn("editor-compact");
  const int high = compact ? 38 : 48;
  bar->setFixedHeight(high);
  auto l = new QHBoxLayout(bar);
  l->setContentsMargins(4, 0, 8, 0);
  l->setSpacing(0);
  auto button = [&](const QString &ic, const QString &text, QMenu *menu, std::function<void()> fn = {}) {
    auto b = new QPushButton(icon(ic, Qt::white), compact ? QString() : text);
    if (compact)
      b->setToolTip(text);
    b->setAccessibleName(text);
    b->setIconSize({20, 20});
    b->setFixedHeight(high);
    b->setFocusPolicy(Qt::NoFocus);
    if (menu) {
      menu->setParent(b, menu->windowFlags());
      b->setMenu(menu);
    } else
      connect(b, &QPushButton::clicked, this, fn);
    l->addWidget(b);
    return b;
  };
  button("gear", T("Settings"), settingsMenu());
  button("file", T("File"), fileMenu());
  button("pencil", T("Edit"), editMenu());
  button("puzzle", T("Addons"), nullptr, [this] { addonsDialog(); });
  button("colors", T("Arrange"), nullptr, [this] { arrange(); })->setToolTip(T("Choose what is shown, and where"));
  makePiece(button("advanced", T("Advanced"), nullptr, [this] { advancedDialog(); }), "window-buttons/advanced");
  l->addSpacing(12);
  title = new QLineEdit(T("Project"));
  title->setFixedHeight(compact ? 30 : 36);
  title->setMinimumWidth(80);
  title->setMaximumWidth(192);
  title->setAccessibleName(T("Project title"));
  connect(title, &QLineEdit::textEdited, this, [this] { markModified(); });
  l->addWidget(title, 1);
  blockLabel = new QLabel;
  blockLabel->setStyleSheet("color:rgba(255,255,255,0.75);padding-left:10px;");
  makePiece(blockLabel, "block-count");
  l->addWidget(blockLabel);
  l->addStretch();
  videoButton = button("film", "", nullptr, [this] { video ? keepVideo() : startVideo(); });
  videoButton->setProperty("on", !video); // so that it is drawn at first
  makePiece(videoButton, "mediarecorder");
  refreshVideo();
  padButton = button("gamepad", "", nullptr, [this] { padDialog(); });
  padButton->setToolTip(T("Gamepad"));
  padButton->setAccessibleName(T("Gamepad"));
  makePiece(padButton, "gamepad");
  refreshPad();
  button("upload", T("Save to your computer"), nullptr, [this] { save(false); });
  makePiece(button("help", "", nullptr, [this] { helpDialog(); }), "window-buttons/help");
  orderLayout(l, "menu-bar");
  return bar;
}
void Editor::buildTabs(QVBoxLayout *to) {
  auto row = new QHBoxLayout;
  row->setSpacing(0);
  row->setContentsMargins(0, 0, 0, 0);
  to->addLayout(row);
  const char *names[] = {"Code", "Costumes", "Sounds", "Variables"}, *icons[] = {"code", "brush", "sound", "list"};
  const bool compact = addonOn("editor-compact");
  for (int i = 0; i < 4; ++i) {
    auto b = tabs[i] = new QPushButton(icon(icons[i]), compact ? QString() : T(names[i]));
    b->setAccessibleName(T(names[i]));
    if (compact)
      b->setToolTip(T(names[i]));
    b->setCheckable(true);
    b->setAutoExclusive(true);
    b->setFixedHeight(compact ? 34 : 40);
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
  makePiece(tabs[3], "variable-manager");
  if (tab == 3 && !addonOn("variable-manager"))
    tab = 0;
  row->addSpacing(14);
  findBox = new QLineEdit;
  findBox->setObjectName("find");
  findBox->setPlaceholderText(T("Find (Ctrl+F)"));
  findBox->setAccessibleName(T("Find"));
  findBox->setFixedWidth(197);
  makePiece(findBox, "find-bar");
  connect(findBox, &QLineEdit::textEdited, this, &Editor::find);
  connect(findBox, &QLineEdit::returnPressed, this, [this] {
    if (results && results->count())
      emit results->itemClicked(results->item(qMax(0, results->currentRow())));
  });
  row->addWidget(findBox);
  row->addSpacing(6);
  scriptButton = flatButton("list", T("Script list"), 30);
  scriptButton->setCheckable(true);
  connect(scriptButton, &QPushButton::clicked, this, [this](bool on) {
    setTab(0);
    showScriptList(on);
  });
  makePiece(scriptButton, "script-list");
  row->addWidget(scriptButton);
  row->addStretch();
  orderLayout(row, "tabs");
}
void Editor::buildWorkspace() {
  ScriptView::folding = addonOn("block-folding");
  workspace = new Workspace;
  auto page = new QWidget;
  auto row = new QHBoxLayout(page);
  row->setContentsMargins(0, 0, 0, 0);
  row->setSpacing(6);
  row->addWidget(workspace, 1);
  bool open = listOpen || (!headless && settings.value("scriptList", false).toBool());
  bool listed = (open || arranging()) && addonOn("script-list");
  scriptSide = buildScriptList();
  scriptSide->setVisible(listed);
  scriptButton->setChecked(listed);
  row->insertWidget(piecePlace("script-list/side") == "left" ? 0 : 1, scriptSide);
  makeMovable(scriptSide, "script-list/side", page);
  pages->addWidget(page);
  workspace->setGrid(true);
  workspace->setAreas(addonOn("script-areas"));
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
}
// The list of costumes or sounds beside their editor. Returns its add button.
AddButton *Editor::addAssetPage(TileList *&list, const QString &ic, QWidget *editor) {
  auto p = new QFrame;
  p->setObjectName("panel");
  auto h = new QHBoxLayout(p);
  h->setContentsMargins(1, 1, 1, 1);
  h->setSpacing(0);
  auto side = new QWidget;
  side->setFixedWidth(152);
  side->setAttribute(Qt::WA_StyledBackground);
  side->setObjectName("side");
  bool after = editor == paint && piecePlace("paint-layout/list") == "right";
  if (editor == paint)
    makeMovable(side, "paint-layout/list", p);
  side->setStyleSheet("QWidget#side{background:" + theme().panelAlt.name() + (after ? ";border-left:1px solid " : ";border-right:1px solid ") +
                      theme().border.name(QColor::HexArgb) + ";}");
  auto v = new QVBoxLayout(side);
  v->setContentsMargins(after, 4, !after, 0);
  v->setSpacing(0);
  auto scroll = new QScrollArea;
  scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  list = new TileList({96, 96});
  auto searchRow = new QHBoxLayout;
  searchRow->setContentsMargins(8, 4, 8, 4);
  searchRow->addWidget(list->addSearch());
  list->setSearchName(editor == paint ? T("Search costumes") : T("Search sounds"));
  v->addLayout(searchRow);
  fillArea(scroll, list);
  v->addWidget(scroll, 1);
  auto foot = new QWidget;
  foot->setFixedHeight(64);
  v->addWidget(foot);
  auto add = new AddButton(ic, foot);
  add->move(49, 5);
  h->addWidget(editor, 1);
  h->insertWidget(after ? 1 : 0, side);
  pages->addWidget(p);
  return add;
}
void Editor::buildCostumePage() {
  paint = new PaintEditor;
  paint->sampler = [this](QPoint g) { return artWindow && !sharedPositions() ? QColor() : stage->pickColor(g); };
  addArt = addAssetPage(costumes, "sprite", paint);
  // The tab keeps a place for the editor, with a note while it is elsewhere.
  artPanel = pages->widget(pages->count() - 1);
  pages->removeWidget(artPanel);
  // Also while the list of costumes has the keyboard.
  auto pasting = new QShortcut(QKeySequence::Paste, artPanel);
  pasting->setContext(Qt::WidgetWithChildrenShortcut);
  connect(pasting, &QShortcut::activated, paint, &PaintEditor::paste);
  connect(paint, &PaintEditor::filesPasted, this, &Editor::importFiles, Qt::QueuedConnection);
  artSlot = new QWidget;
  auto slot = new QVBoxLayout(artSlot);
  slot->setContentsMargins(0, 0, 0, 0);
  artAway = new QFrame;
  artAway->setObjectName("panel");
  slot->addWidget(artAway);
  auto note = new QVBoxLayout(artAway);
  note->setSpacing(12);
  note->addStretch();
  auto words = new QLabel(T("The costumes are open in their own window."));
  words->setAlignment(Qt::AlignCenter);
  words->setWordWrap(true);
  note->addWidget(words);
  auto find = new QPushButton(T("Show the window")), back = new QPushButton(T("Put back here"));
  find->setObjectName("primary");
  for (auto b : {find, back})
    note->addWidget(b, 0, Qt::AlignCenter);
  note->addStretch();
  connect(find, &QPushButton::clicked, this, &Editor::showCostumes);
  connect(back, &QPushButton::clicked, this, [this] { moveCostumes(false); }, Qt::QueuedConnection);
  pages->addWidget(artSlot);
  connect(paint, &PaintEditor::windowWanted, this, [this] { moveCostumes(!artWindow); }, Qt::QueuedConnection);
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
  connect(paint, &PaintEditor::arrangeWanted, this, &Editor::arrange, Qt::QueuedConnection);
  connect(paint, &PaintEditor::toolWanted, this, &Editor::costumeTool);
  connect(paint, &PaintEditor::undoRequested, this, &Editor::undo);
  connect(paint, &PaintEditor::redoRequested, this, &Editor::redo);
  connect(paint, &PaintEditor::renamed, this, [this](const QString &n) { renameAsset("costumes", costumes->selected, n); });
  connectAssetList(costumes, true);
}
void Editor::placeCostumes() {
  if (artWindow) {
    // Changing the theme or the language makes a new editor.
    while (auto old = artWindow->layout()->takeAt(0)) {
      if (old->widget() != artPanel) {
        old->widget()->hide();
        old->widget()->deleteLater();
      }
      delete old;
    }
    artWindow->setStyleSheet(::styleSheet());
    artWindow->layout()->addWidget(artPanel);
  } else
    artSlot->layout()->addWidget(artPanel);
  artPanel->show();
  artAway->setVisible(artWindow);
  paint->setAway(artWindow);
}
void Editor::moveCostumes(bool away) {
  if (away == bool(artWindow))
    return;
  paint->finish();
  if (away) {
    costumeIndex.clear();
    // Without a parent, so that either window can be in front of the other.
    artWindow = new QWidget(nullptr, Qt::Window);
    artWindow->setObjectName("body");
    artWindow->setAttribute(Qt::WA_StyledBackground);
    artWindow->setAcceptDrops(true);
    auto l = new QVBoxLayout(artWindow);
    l->setContentsMargins(8, 8, 8, 8);
    auto room = screen()->availableSize();
    artWindow->setMinimumSize(QSize(680, 520).boundedTo(room * .95));
    artWindow->resize((room * .8).boundedTo({1280, 900}).expandedTo(artWindow->minimumSize()));
    if (!headless)
      artWindow->restoreGeometry(settings.value("costumeWindow").toByteArray());
    auto key = [this](QKeySequence k, auto fn) {
      connect(new QShortcut(k, artWindow), &QShortcut::activated, this, fn);
    };
    key(QKeySequence::Undo, [this] { undo(); });
    key(QKeySequence::Redo, [this] { redo(); });
    if (QKeySequence(QKeySequence::Redo) != QKeySequence("Ctrl+Y"))
      key(QKeySequence("Ctrl+Y"), [this] { redo(); });
    key(QKeySequence::Save, [this] { save(false); });
    placeCostumes();
    setTab(0);
    artWindow->show();
    paint->focusCanvas();
  } else {
    if (!headless)
      settings.setValue("costumeWindow", artWindow->saveGeometry());
    auto old = std::exchange(artWindow, nullptr);
    placeCostumes();
    old->hide();
    old->deleteLater();
    setTab(1);
    activateWindow();
  }
}
void Editor::showCostumes() {
  if (!artWindow) {
    setTab(1);
    return;
  }
  artWindow->setWindowState(artWindow->windowState() & ~Qt::WindowMinimized);
  artWindow->show();
  artWindow->raise();
  artWindow->activateWindow();
}
QWidget *Editor::front() { return artWindow && artWindow->isActiveWindow() ? artWindow : this; }
void Editor::buildSoundPage() {
  sound = new SoundEditor(vm.mixer);
  auto add = addAssetPage(sounds, "addsound", sound);
  add->addChoice("upload", T("Upload Sound"), [this] { uploadSound(); });
  add->addChoice("record", T("Record"), [this] { recordNew(); });
  connect(sound, &SoundEditor::uploadWanted, this, [this] { uploadSound(); });
  connect(sound, &SoundEditor::recordWanted, this, &Editor::recordNew);
  connect(sound, &SoundEditor::renamed, this, [this](const QString &n) { renameAsset("sounds", sounds->selected, n); });
  connect(sound, &SoundEditor::edited, this, [this](ClipP clip, const QString &label) {
    if (!clip)
      return;
    int i = sounds->selected;
    auto list = target()["sounds"].toArray();
    auto made = soundOf(i >= 0 && i < list.size() ? list[i].toObject()["name"].toString() : "sound1", *clip);
    if (label == "new") {
      addSound(made);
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
  connectAssetList(sounds, false);
}
// What the lists of costumes and of sounds have in common.
void Editor::connectAssetList(TileList *list, bool art) {
  const char *key = art ? "costumes" : "sounds";
  connect(list, &TileList::picked, this, [this, art](int i) {
    if (art) {
      if (auto t = vm.targetFor(current))
        vm.setCostumeIndex(*t, i);
      costumeIndex[current] = i;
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
  connect(list, &TileList::removeWanted, this, [this, art](int i) { removeAsset(art, i); });
  connect(list, &TileList::moved, this, [this, key, art](int from, int to) {
    edit(T("Reorder"), current, [&] {
      auto a = target()[QLatin1String(key)].toArray();
      auto v = a.takeAt(from);
      a.insert(to, v);
      target()[QLatin1String(key)] = a;
      if (art) {
        target()["currentCostume"] = to;
        costumeIndex[current] = to;
      } else
        soundIndex[current] = to;
    });
  });
  connect(list, &TileList::droppedOutside, this, [this, key, art](int i, QPoint g) {
    // What lies below the costume window is not meant.
    if (art && artWindow && (!sharedPositions() || artWindow->frameGeometry().contains(g)))
      return;
    auto a = target()[QLatin1String(key)].toArray()[i].toObject();
    if (packBody->isVisible() && packBody->rect().contains(packBody->mapFromGlobal(g))) {
      addToBackpack(packAsset(a, art ? "costume" : "sound"));
      return;
    }
    int to = sprites->rect().contains(sprites->mapFromGlobal(g)) ? sprites->tileAt(sprites->mapFromGlobal(g)) : -1;
    if (to >= 0)
      art ? addCostume(a, project.uids[to + 1]) : addSound(a, project.uids[to + 1]);
  });
  connect(list, &TileList::menuWanted, this, [this, art](int i, QPoint g) {
    QMenu m(front());
    auto dup = m.addAction(T("duplicate")), exp = m.addAction(T("export")), pk = m.addAction(T("add to backpack"));
    pk->setVisible(addonOn("backpack"));
    auto swap = m.addAction(T("replace with a file"));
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
      duplicateAsset(art, i);
    else if (a == exp)
      exportAsset(art, i);
    else if (a == swap)
      replaceAsset(art, i);
    else if (a == pk)
      addToBackpack(packAsset(target()[art ? "costumes" : "sounds"].toArray()[i].toObject(), art ? "costume" : "sound"));
    else if (a == del)
      removeAsset(art, i);
  });
}
void Editor::buildBackpack(QVBoxLayout *to) {
  auto packHead = new QPushButton(T("Backpack"));
  packHead->setFixedHeight(29);
  packHead->setFocusPolicy(Qt::NoFocus);
  packHead->setStyleSheet("QPushButton{border-radius:0;border:1px solid " + theme().border.name(QColor::HexArgb) + ";background:" +
                          theme().panel.name() + ";}");
  if (pieceShown("backpack"))
    to->addSpacing(8);
  to->addWidget(packHead);
  makePiece(packHead, "backpack");
  auto packScroll = new QScrollArea;
  packBody = packScroll;
  bool big = addonFlag("expanded-backpack", "upscale");
  int rows = addonOn("expanded-backpack") ? qBound(1, addonValue("expanded-backpack", "rows").toInt(1), 4) : 1;
  pack = new TileList(big ? QSize(112, 112) : QSize(80, 88));
  packScroll->setFixedHeight(16 + rows * (big ? 120 : 96));
  fillArea(packScroll, pack);
  packScroll->setVisible(backpackOpen && addonOn("backpack") && !arranging());
  to->addWidget(packScroll);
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
}
QWidget *Editor::buildLeft() {
  auto w = new QWidget;
  auto l = new QVBoxLayout(w);
  l->setContentsMargins(0, 5, 0, 0);
  l->setSpacing(0);
  buildTabs(l);
  pages = new QStackedWidget;
  l->addWidget(pages, 1);
  buildWorkspace();
  buildCostumePage();
  buildSoundPage();
  pages->addWidget(buildVariables());
  buildBackpack(l);
  return w;
}
void Editor::buildControls() {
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
  makePiece(pause, "pause");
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
  connect(volumeSlider, &QSlider::sliderReleased, this, [this] { QTimer::singleShot(400, this, &Editor::leaveVolume); });
  volumeNear = false;
  muteButton->installEventFilter(this);
  volumeSlider->installEventFilter(this);
  last->addWidget(volumeSlider);
  makePiece(muteButton, "mute-project");
  makePiece(volumeSlider, "vol-slider");
  statsBox = new QWidget;
  auto numbers = new QHBoxLayout(statsBox);
  numbers->setContentsMargins(6, 0, 0, 0);
  numbers->setSpacing(6);
  int n = 0;
  // In TurboWarp's colors. The clones are last, because they come and go.
  for (auto [id, name, look] : {std::tuple{"fps", "Frame counter", "color:#ffab19;"}, {"mouse-pos", "Mouse position", "color:#5cb1d6;"},
                                {"clones", "Clone counter", "color:#a065ff;padding-left:20px;"}}) {
    auto b = stats[size_t(n++)] = new QLabel;
    b->setTextFormat(Qt::PlainText);
    b->setStyleSheet(QString("font-size:11px;font-weight:bold;") + look);
    b->setToolTip(T(name));
    numbers->addWidget(b);
    makePiece(b, id);
  }
  cloneIcon = new QLabel(stats[2]);
  cloneIcon->setFixedSize(16, 16);
  cloneIcon->setStyleSheet("padding:0;"); // not the one of the number
  numbers->addStretch();
  orderLayout(numbers, "numbers");
  first->addWidget(statsBox);
  turboLabel = new QLabel(T("Turbo Mode"));
  turboLabel->setStyleSheet("color:#ffab19;font-weight:bold;padding-left:6px;");
  first->addWidget(turboLabel);
  first->addStretch();
  last->addStretch();
  speedButton = add(last, "full", T("Speed and frames"), [this] { speedPopup(); });
  speedButton->setIcon({});
  makePiece(speedButton, "window-buttons/speed");
  fullButton = add(last, "full", T("Enter full screen mode"), [this] { setFullscreen(!fullscreen); });
  makePiece(fullButton, "window-buttons/full");
  orderLayout(last, "stage-buttons");
}
// The name, place, size and direction of the selected sprite.
QWidget *Editor::buildInfo() {
  auto info = infoBox = new QWidget;
  info->setObjectName("info");
  info->setAttribute(Qt::WA_StyledBackground);
  auto g = new QVBoxLayout(info);
  for (auto &row : infoRows) {
    row = new QHBoxLayout;
    g->addLayout(row);
  }
  // arrangeInfo() puts all of these into the rows.
  auto label = [&](const QString &s) {
    auto h = new QLabel(s, info);
    infoLabels << h;
  };
  auto field = [&](const QString &name) {
    auto e = new QLineEdit(info);
    e->setAccessibleName(name);
    e->setToolTip(name);
    return e;
  };
  label(T("Sprite"));
  nameEdit = field(T("Sprite name"));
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
    stepNumbers(e, e == sizeEdit, false, [this, e, fn] {
      if (auto t = vm.targetFor(current); t && !t->stage()) {
        fn(*t, e->text().toDouble());
        vm.redraw = true;
        markModified();
      }
    });
  };
  const char *art[] = {"x", "y", "resize"};
  for (size_t i = 0; i < 3; ++i) {
    infoGlyphs[i] = new QLabel(info);
    infoGlyphs[i]->setPixmap(icon(art[i], theme().text).pixmap(14, 14));
  }
  xEdit = field(T("x position"));
  yEdit = field(T("y position"));
  number(xEdit, [this](Target &t, double n) { vm.moveTo(t, n, t.y); });
  number(yEdit, [this](Target &t, double n) { vm.moveTo(t, t.x, n); });
  label(T("Show"));
  showButton = flatButton("eye", T("Show sprite"), 30);
  hideButton = flatButton("eyeoff", T("Hide sprite"), 30);
  for (auto b : {showButton, hideButton}) {
    b->setCheckable(true);
    b->setAutoExclusive(true);
    b->setParent(info);
    connect(b, &QPushButton::clicked, this, [this, b] {
      if (auto t = vm.targetFor(current); t && !t->stage()) {
        t->visible = b == showButton;
        vm.redraw = true;
        markModified();
      }
    });
  }
  label(T("Size"));
  sizeEdit = field(T("Size"));
  number(sizeEdit, [this](Target &t, double n) { vm.setSize(t, n); });
  label(T("Direction"));
  dirEdit = field(T("Direction"));
  number(dirEdit, [this](Target &t, double n) { vm.setDirection(t, n); });
  infoDial = flatButton("redo", T("Direction and rotation style"), 24);
  infoDial->setParent(info);
  connect(infoDial, &QPushButton::clicked, this, &Editor::directionPopup);
  infoNarrow = -1;
  arrangeInfo(false);
  return info;
}
// Beside a small stage two rows have no room for everything, so it gets four.
void Editor::arrangeInfo(bool narrow) {
  if (infoNarrow == int(narrow))
    return;
  infoNarrow = narrow;
  for (auto row : infoRows)
    while (auto item = row->takeAt(0))
      delete item; // the widgets stay
  auto put = [&](int row, std::initializer_list<QWidget *> all) {
    for (auto w : all)
      infoRows[size_t(row)]->addWidget(w, w == nameEdit || (narrow && qobject_cast<QLineEdit *>(w)) ? 1 : 0);
  };
  for (auto e : {xEdit, yEdit, sizeEdit, dirEdit}) {
    e->setMinimumWidth(narrow ? 42 : 52);
    e->setMaximumWidth(narrow ? QWIDGETSIZE_MAX : 58);
  }
  infoGlyphs[2]->setVisible(narrow); // in place of the word
  auto &l = infoLabels;
  if (narrow) {
    put(0, {nameEdit});
    put(1, {infoGlyphs[0], xEdit, infoGlyphs[1], yEdit});
    put(2, {infoGlyphs[2], sizeEdit, dirEdit, infoDial});
    put(3, {showButton, hideButton});
    infoRows[3]->addStretch();
  } else {
    put(0, {l[0], nameEdit, infoGlyphs[0], xEdit, infoGlyphs[1], yEdit});
    put(1, {l[1], showButton, hideButton});
    infoRows[1]->addStretch();
    put(1, {l[2], sizeEdit});
    infoRows[1]->addStretch();
    put(1, {l[3], dirEdit, infoDial});
  }
  for (auto row : infoRows)
    row->setSpacing(narrow ? 4 : 6);
  auto g = infoBox->layout();
  g->setContentsMargins(narrow ? QMargins(8, 8, 8, 8) : QMargins(12, 8, 12, 8));
  g->setSpacing(narrow ? 4 : 6);
  infoBox->setFixedHeight(narrow ? 158 : 100);
  infoBox->setStyleSheet("QWidget#info{background:" + theme().panelAlt.name() + ";border-top-left-radius:7px;border-top-right-radius:7px;border-bottom:1px solid " +
                         theme().border.name(QColor::HexArgb) + ";} QLineEdit{padding:0 " + (narrow ? "4px" : "8px") + ";}");
}
QWidget *Editor::buildSpritePanel() {
  auto box = new QFrame;
  box->setObjectName("panel");
  auto v = new QVBoxLayout(box);
  v->setContentsMargins(1, 1, 1, 1);
  v->setSpacing(0);
  v->addWidget(buildInfo());
  sprites = new TileList({70, 64});
  auto searchRow = new QHBoxLayout;
  searchRow->setContentsMargins(8, 6, 8, 0);
  searchRow->addWidget(sprites->addSearch());
  sprites->setSearchName(T("Search sprites"));
  v->addLayout(searchRow);
  auto area = new QScrollArea;
  area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  fillArea(area, sprites);
  v->addWidget(area, 1);
  auto addOne = new AddButton("sprite", box);
  addOne->addChoice("brush", T("Paint"), [this] {
    auto t = makeTarget(false, "Sprite1");
    t["costumes"] = Arr{makeCostume(*project.assets, "costume1",
                                    emptyDrawing, "svg", 0, 0)};
    addSprite(t);
    showCostumes();
  });
  addOne->addChoice("upload", T("Upload Sprite"), [this] { uploadSprite(); });
  sprites->folders = addonOn("folders");
  connect(sprites, &TileList::folderWanted, this, [this](int i, const QString &f) {
    renameSprite(i + 1, f + "//" + project.targets[i + 1]["name"].toString().section("//", -1));
  });
  connect(sprites, &TileList::picked, this, [this](int i) { selectTarget(project.uids.value(i + 1)); });
  connect(sprites, &TileList::removeWanted, this, [this](int i) { askRemoveTarget(i + 1); });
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
    pk->setVisible(addonOn("backpack"));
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
      askRemoveTarget(i + 1);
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
  addOne->setProperty("corner", true); // the event filter keeps it there
  return box;
}
QWidget *Editor::buildStagePanel() {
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
  addBack->setProperty("corner", true);
  return side;
}
QWidget *Editor::buildRight() {
  auto w = new QWidget;
  auto l = new QVBoxLayout(w);
  l->setContentsMargins(0, 0, 9, 8);
  l->setSpacing(0);
  buildControls();
  l->addWidget(controls);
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
  gapBelowStage = new QSpacerItem(0, 8);
  l->addItem(gapBelowStage);
  l->addWidget(pane, 1);
  auto row = new QHBoxLayout(pane);
  row->setContentsMargins(0, 0, 0, 0);
  row->setSpacing(8);
  row->addWidget(buildSpritePanel(), 1);
  row->addWidget(buildStagePanel());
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
  int line = 0;
  auto widthFor = [&] {
    if (fullscreen)
      return int(qMin(double(width()), (height() - controls->height() - line) / ratio));
    int most = qMin(width() - 660, int((height() - 330 - line) / ratio));
    return qBound(240, qRound(width() * stageShare), qMax(240, most));
  };
  int w = widthFor();
  // The numbers stand beside the stop button, or below it where the stage is small.
  if (int wide = refreshStats()) {
    int room = (w - (pieceShown("pause") ? 36 : 2)) / 2 - 2 * 34 - (vm.opt.turbo ? turboLabel->sizeHint().width() + 2 : 0) - (fullscreen ? 6 : 0);
    if (wide > room) {
      line = 20;
      w = widthFor();
    }
  }
  auto column = static_cast<QVBoxLayout *>(right->layout());
  if (fullscreen) {
    // The stage takes the whole window. Fixed sizes would keep the window from getting smaller.
    right->setMinimumWidth(0);
    right->setMaximumWidth(QWIDGETSIZE_MAX);
    stage->setMinimumSize(0, 0);
    stage->setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
    controls->setMinimumWidth(0);
  } else {
    right->setFixedWidth(w + 9);
    stage->setFixedSize(w, int(w * ratio));
    controls->setMinimumWidth(w);
  }
  controls->setMaximumWidth(fullscreen ? QWIDGETSIZE_MAX : w);
  int side = fullscreen ? qMax(0, width() - w) / 2 : 0; // beside the stage
  auto beside = static_cast<QBoxLayout *>(stopButton->parentWidget()->layout());
  if ((statsBox->parentWidget() == right) != bool(line))
    line ? column->insertWidget(1, statsBox) : beside->insertWidget(beside->indexOf(stopButton) + 1, statsBox);
  statsBox->setFixedHeight(line ? line : 32);
  statsBox->layout()->setContentsMargins((line ? side : 0) + 6, 0, 0, 0);
  statsBox->setVisible(pieceShown("fps") || pieceShown("clones") || pieceShown("mouse-pos"));
  column->setAlignment(stage, fullscreen ? Qt::Alignment() : Qt::AlignCenter);
  column->setStretchFactor(stage, fullscreen ? 1 : 0);
  gapBelowStage->changeSize(0, fullscreen ? 0 : 8);
  controls->layout()->setContentsMargins(fullscreen ? side + 6 : 0, 0, fullscreen ? side + 6 : 0, 0);
  right->layout()->setContentsMargins(fullscreen ? QMargins() : addonOn("editor-stage-left") ? QMargins(9, 0, 0, 8) : QMargins(0, 0, 9, 8));
  for (auto h : infoLabels)
    h->setVisible(w >= 460);
  arrangeInfo(w < 345);
  refreshVolume();
  volumeSlider->setFixedWidth(fullscreen ? 140 : 80);
  right->layout()->activate();
}
void Editor::refreshVolume() {
  // Without the speaker there would be no way to get it.
  bool open = volumeNear || ::arranging() || addonFlag("vol-slider", "always") || !pieceShown("mute-project");
  volumeSlider->setVisible(pieceShown("vol-slider") && open && stage->width() >= 345);
}
void Editor::leaveVolume() {
  if (volumeSlider->isSliderDown() || volumeSlider->underMouse()) // its own leaving comes later
    return;
  volumeNear = muteButton->underMouse();
  refreshVolume();
}
// Only inside of the window, which keeps its size.
void Editor::setFullscreen(bool on) {
  fullscreen = on;
  stage->setEditing(!on);
  layoutStage();
  stage->setFocus(); // keys belong to the project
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
  if (i == 1 && !artWindow)
    paint->focusCanvas(); // so that pasting works at once
  const char *icons[] = {"code", "brush", "sound", "list"};
  for (int k = 0; k < 4; ++k)
    tabs[k]->setIcon(icon(icons[k], k == i ? theme().accent : theme().text));
  if (!project.targets.isEmpty()) {
    vm.flushAssets(project);
    refreshAssets();
    refreshVariables(true);
  }
}
