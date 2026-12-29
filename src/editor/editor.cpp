#include "editor/editor.h"
#include "editor/download.h"
#include "project/folder.h"
#include "base/addons.h"
#include <QBuffer>
#include <QLockFile>
#include <QTemporaryFile>
#include <cmath>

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
  // Newcomers start with little. Everybody else keeps what they are used to.
  if (!headless && !settings.contains("window") && !settings.contains("addons"))
    setWindowMode(1);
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
  connect(&clock, &QTimer::timeout, this, &Editor::pace);
  if (!headless)
    frames = qBound(0, settings.value("frames", 0).toInt(), 250);
  autosave.setInterval(5 * 60 * 1000);
  connect(&autosave, &QTimer::timeout, this, &Editor::writeRestorePoint);
  autosave.start();
  if (!headless)
    recoveryDir = dataDir("recovery");
  recoveryTimer.setInterval(60 * 1000);
  connect(&recoveryTimer, &QTimer::timeout, this, &Editor::writeRecovery);
  recoveryTimer.start();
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
    auto path = QFileDialog::getOpenFileName(this, T("Load from your computer"), {}, T("Scratch projects (*.sb3 project.json)"));
    if (!path.isEmpty())
      openFile(path);
  });
  load(Project::blank(), T("Project"));
}
Editor::~Editor() {
  restorePoint.waitForFinished();
  recovery.waitForFinished();
  qApp->removeEventFilter(this);
  vm.extensions = nullptr;
  delete artWindow;
  if (stage)
    stage->useGpu(false); // it needs the project, which goes before the widgets
}
void Editor::warn(const QString &t, const QString &text) {
  if (headless)
    qWarning().noquote() << t << text;
  else
    QMessageBox::warning(front(), t, text);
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
  costumeIndex.clear();
  paintSignature.clear();
  soundSignature.clear();
  padDirty = true;
  readConfig();
  vm.setSpeed(1);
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
  startClock();
  layoutStage();
  refresh();
  workspace->setFocus();
  findMissingFonts();
}
void Editor::openFile(const QString &path) {
  QGuiApplication::setOverrideCursor(Qt::WaitCursor);
  try {
    bool folder = isProjectFolder(path);
    auto p = folder ? openFolder(path) : Project::open(path);
    auto name = folder ? QFileInfo(p.path).absoluteDir().dirName() : QFileInfo(path).completeBaseName();
    QGuiApplication::restoreOverrideCursor();
    load(std::move(p), name);
  } catch (QString error) {
    QGuiApplication::restoreOverrideCursor();
    warn(T("Could not open the project"), error);
  }
}
void Editor::openUrl(const QString &address) {
  try {
    QString name;
    auto p = openLink(address, headless ? nullptr : this, name);
    load(std::move(p), name);
  } catch (QString error) {
    if (!error.isEmpty())
      warn(T("Could not open the project"), error);
  }
}
void Editor::askUrl() {
  if (!discard())
    return;
  auto copied = QGuiApplication::clipboard()->text().trimmed();
  if (!isWebAddress(copied) || !projectLink(copied).ok())
    copied.clear();
  auto address = askText(this, T("Open from a web address"),
                         T("Address of an .sb3 file, or the address or number of a shared Scratch project:"), copied);
  if (!address.trimmed().isEmpty())
    openUrl(address);
}
bool Editor::saveTo(const QString &path) {
  try {
    vm.flush(project);
    declareExtensions();
    if (QFileInfo(path).fileName() == "project.json")
      saveFolder(project, QFileInfo(path).absolutePath());
    else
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
  padDirty = true;
  if (on)
    recoveryDue = true;
  else
    clearRecovery();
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
  if (joining && joined) {
    auto &all = history.last();
    all.label = joinLabel;
    all.after = c.after;
    for (auto it = c.keys.begin(); it != c.keys.end(); ++it)
      all.keys[it.key()] |= *it;
  } else {
    history.resize(position);
    history << c;
    if (history.size() > 100)
      history.removeFirst();
    position = int(history.size());
    joined = joining;
  }
  vm.sync(project, c.keys);
  if (project.indexOf(current) < 0)
    current = project.uids.last();
  markModified();
  refresh();
}
void Editor::together(const QString &label, const std::function<void()> &fn) {
  joinLabel = label;
  joining = true;
  joined = false;
  fn();
  joining = false;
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
    if (it.value().contains("currentCostume"))
      costumeIndex.remove(it.key()); // the costumes themselves changed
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
  auto art = back ? T("Backdrops") : T("Costumes");
  tabs[1]->setAccessibleName(art);
  addonOn("editor-compact") ? tabs[1]->setToolTip(art) : tabs[1]->setText(art);
  addArt->setGlyph(back ? "backdrop" : "sprite");
  if (tab == 1 || artWindow) {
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
    int live = target()["currentCostume"].toInt();
    int i = qBound(-1, artWindow ? costumeIndex.value(current, live) : live, int(list.size()) - 1);
    if (artWindow) {
      if (i >= 0)
        costumeIndex[current] = i;
      artWindow->setWindowTitle((back ? T("Stage") : target()["name"].toString()) + " - " + tabs[1]->accessibleName());
    }
    costumes->canRemove = list.size() > 1;
    costumes->setTiles(t, i);
    costumes->setSearchName(back ? T("Search backdrops") : T("Search costumes"));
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
  }
  if (tab == 2) {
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
  if (turboLabel->isHidden() == vm.opt.turbo) {
    turboLabel->setVisible(vm.opt.turbo);
    QTimer::singleShot(0, this, &Editor::layoutStage); // it takes room from the numbers
  }
  speedButton->setText(QString("%1×").arg(vm.speed()));
  speedButton->setStyleSheet(QString("font-size:11px;") + (vm.speed() == 1 ? "" : "color:#ffab19;"));
  pause->setIcon(icon(vm.isPaused() ? "resume" : "pause"));
  pause->setToolTip(vm.isPaused() ? T("Resume") : T("Pause"));
  muteButton->setIcon(icon(volume ? "sound" : "mute"));
  muteButton->setToolTip(volume ? T("Mute") : T("Unmute"));
}
double Editor::stepTime() const { return 1000 / (qMax(1., vm.opt.fps > 0 ? vm.opt.fps : 60.) * vm.speed()); }
double Editor::pictureRate() const {
  const double steps = 1000 / stepTime();
  return frames ? frames : vm.opt.interpolate || smoothMotion ? qMax(60., steps) : steps;
}
bool Editor::flowing() const { return pictureRate() * stepTime() > 1010; }
void Editor::startClock() {
  paceClock.start();
  nextStep = stepTime();
  nextPicture = 0;
  clock.start(1);
}
void Editor::setSpeed(double times) {
  vm.setSpeed(times);
  startClock();
  refreshButtons();
}
void Editor::setFrames(int rate) {
  frames = qBound(0, rate, 250);
  if (!headless)
    settings.setValue("frames", frames);
  startClock();
}
void Editor::pace() {
  // Timers count whole milliseconds, which is too coarse for 60, 120 or 144
  // frames. So every wait is measured against the time the next one is due.
  auto time = [this] { return double(paceClock.nsecsElapsed()) / 1e6; };
  const double start = time(), each = stepTime();
  if (start - nextStep > 100) // the computer was busy; that time is not made up for
    nextStep = start;
  int steps = 0;
  for (; nextStep <= start + .5; nextStep += each)
    ++steps;
  if (steps)
    tick(steps);
  const bool between = flowing();
  if (double now = time(); between && now + .5 >= nextPicture) {
    // The sprites are on their way from the last step to this one.
    stage->lerp = vm.isPaused() ? 1 : qBound(0., 1 - (nextStep - now) / each, 1.);
    stage->refresh();
    film();
    ++pictures;
    nextPicture = qMax(nextPicture + 1000 / pictureRate(), now);
  }
  // Fast projects take several steps for one picture.
  const double due = between ? qMin(nextStep, nextPicture) : qMax(nextStep, start + 4);
  clock.start(qMax(1, int(std::round(due - time()))));
}
void Editor::tick(int steps) {
  bool was = flag->property("running").toBool();
  playWithPad();
  QElapsedTimer spent;
  spent.start();
  do {
    vm.step();
    drawn |= vm.drawing();
  } while (--steps > 0 && !vm.isPaused() && spent.elapsed() < 25); // the window has to stay usable
  if (!flowing()) {
    const double now = double(paceClock.nsecsElapsed()) / 1e6;
    const bool due = !frames || now + stepTime() / 2 >= nextPicture;
    stage->lerp = 1;
    if ((drawn && due) || vm.isPaused()) {
      stage->refresh();
      film();
      pictures += drawn;
      drawn = false;
      nextPicture += 1000 / pictureRate();
      if (nextPicture < now)
        nextPicture = now;
    }
  }
  bool now = vm.busy();
  if (was != now) {
    flag->setProperty("running", now);
    flag->setStyleSheet(now ? "QPushButton{background:rgba(76,191,86,0.3);border-radius:4px;}" : "");
    stopButton->setGraphicsEffect(nullptr);
  }
  if (auto t = vm.targetFor(current)) {
    workspace->setGlow(vm.glowing(t->sprite.get()));
    bool outlined = addonOn("editor-stepping");
    workspace->setRunning(outlined ? vm.running(t->sprite.get()) : QSet<QString>(),
                          outlined ? QColor(addonValue("editor-stepping", "highlight-color").toString("#0000ff")) : QColor());
  }
  if (!sinceCount.isValid())
    sinceCount.start();
  else if (auto ms = sinceCount.elapsed(); ms >= 500) {
    picturesPerSecond = int(std::round(pictures * 1000. / ms));
    pictures = 0;
    sinceCount.start();
  }
  if (++frame % 4 == 0) {
    refreshStats();
    if (!fullscreen) {
      refreshInfo();
      refreshVariables(false);
    }
  }
  if (frame % 30 == 0 && !fullscreen && (tab == 1 || tab == 2 || artWindow) && vm.flushAssets(project))
    refreshAssets();
  stage->canDrag = !addonOn("disable-stage-drag-select") || (addonValue("disable-stage-drag-select", "drag_while_stopped").toBool() && !now);
}
// Tells how much room the numbers need, whatever they are at the moment.
int Editor::refreshStats() {
  auto clones = addonValue("clones", "showicononly").toBool() ? QString("%1") : T("Clones: %1");
  auto place = [](int x, int y) { return QString("%1, %2").arg(x).arg(y); };
  const int count = vm.cloneCount();
  const std::array<QString, 3> now = {QString("%1 FPS").arg(picturesPerSecond), place(qRound(vm.mouseX), qRound(vm.mouseY)), clones.arg(count)},
                               most = {QString("000 FPS"), place(-vm.opt.width / 2, -vm.opt.height / 2), clones.arg(qMax(300, count))};
  const char *ids[] = {"fps", "mouse-pos", "clones"};
  // Red when no more clones can be made.
  const bool full = count >= 300 && !vm.opt.infiniteClones;
  if (auto was = cloneIcon->property("full"); !was.isValid() || was.toBool() != full) {
    cloneIcon->setProperty("full", full);
    cloneIcon->setPixmap(icon(full ? "clonesfull" : "clones", {}, 16).pixmap(QSize(16, 16), devicePixelRatioF()));
    stats[2]->setStyleSheet(QString("font-size:11px;font-weight:bold;padding-left:20px;color:") + (full ? "#ff6680;" : "#a065ff;"));
  }
  int wide = 0;
  for (size_t i = 0; i < 3; ++i) {
    stats[i]->setText(now[i]);
    stats[i]->ensurePolished();
    int w = stats[i]->fontMetrics().horizontalAdvance(most[i]) + (i == 2 ? 22 : 2);
    stats[i]->setMinimumWidth(w); // so that the others stay in place
    // Without clones there is nothing to tell, but their room is kept.
    stats[i]->setVisible(pieceShown(ids[i]) && (i != 2 || count || ::arranging()));
    if (pieceShown(ids[i]))
      wide += w + 6;
  }
  cloneIcon->move(0, (stats[2]->height() - 16) / 2);
  return wide;
}
void Editor::selectTarget(int uid) {
  if (project.indexOf(uid) < 0 || uid == current)
    return;
  paint->finish(); // while the drawing still belongs to the selected sprite
  vm.flush(project);
  current = uid;
  for (auto list : {costumes, sounds})
    list->search->clear();
  costumeIndex.remove(uid);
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
  if (artWindow && o == artWindow) {
    if (e->type() == QEvent::Close)
      QTimer::singleShot(0, this, [this] {
        if (isVisible())
          moveCostumes(false);
      });
    else if (e->type() == QEvent::DragEnter)
      dragEnterEvent(static_cast<QDragEnterEvent *>(e));
    else if (e->type() == QEvent::Drop)
      dropEvent(static_cast<QDropEvent *>(e));
  }
  if (o == muteButton || o == volumeSlider) {
    if (e->type() == QEvent::Enter) {
      volumeNear = true;
      refreshVolume();
    } else if (e->type() == QEvent::Leave)
      QTimer::singleShot(400, this, &Editor::leaveVolume); // time to get from one to the other
  }
  if (o == divider && !fullscreen) {
    if (e->type() == QEvent::MouseButtonPress) {
      dragFrom = stage->width() + (addonOn("editor-stage-left") ? -1 : 1) * int(static_cast<QMouseEvent *>(e)->globalPosition().x());
      return true;
    }
    if (e->type() == QEvent::MouseMove && static_cast<QMouseEvent *>(e)->buttons() & Qt::LeftButton) {
      setStageWidth(dragFrom - (addonOn("editor-stage-left") ? -1 : 1) * int(static_cast<QMouseEvent *>(e)->globalPosition().x()));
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
  if (video && !headless)
    keepVideo();
  if (!discard()) {
    e->ignore();
    return;
  }
  clearRecovery(); // saved, or not wanted
  recoveryTimer.stop();
  if (artWindow) { // the program ends with the last window
    settings.setValue("costumeWindow", artWindow->saveGeometry());
    artWindow->hide();
  }
  if (!headless)
    settings.setValue("window", saveGeometry());
}
void Editor::dragEnterEvent(QDragEnterEvent *e) {
  if (e->mimeData()->hasUrls() && addonOn("drag-drop"))
    e->acceptProposedAction();
}
void Editor::dropEvent(QDropEvent *e) {
  QStringList files;
  for (auto &u : e->mimeData()->urls()) {
    auto path = u.toLocalFile();
    if (path.endsWith(".sb3", Qt::CaseInsensitive)) {
      if (discard())
        openFile(path);
      return;
    }
    if (!path.isEmpty())
      files << path;
  }
  importFiles(files);
}
