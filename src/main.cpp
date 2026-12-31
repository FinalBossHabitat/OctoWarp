#include "editor/editor.h"
#include "base/addons.h"
#include "drawing/fonts.h"
#include "editor/download.h"
#include "project/folder.h"
#include "project/merge.h"
#include <QTemporaryFile>
#include <SDL3/SDL_gamepad.h>
#include <cmath>
#include <source_location>
#include <zip.h>
#ifndef Q_OS_WIN
#include <poll.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

// Prints the variables and lists of a project after running it for a while.
static int run(const QString &file, int frames) {
  VM vm;
  QString title;
  auto p = isWebAddress(file) ? openLink(file, nullptr, title) : isProjectFolder(file) ? openFolder(file) : Project::open(file);
  vm.load(p);
  vm.greenFlag();
  double step = 1000 / vm.opt.fps;
  QElapsedTimer clock;
  clock.start();
  for (int i = 0; i < frames && (vm.busy() || !i); ++i) {
    vm.step();
    if (auto rest = qint64((i + 1) * step) - clock.elapsed(); rest > 0)
      QThread::msleep(ulong(rest));
  }
  vm.flush(p);
  Obj out;
  for (auto &t : p.targets) {
    Obj o;
    for (auto key : {"variables", "lists", "tables"})
      for (auto v : t[QLatin1String(key)].toObject())
        o[v.toArray().at(0).toString()] = v.toArray().at(1);
    out[t["name"].toString()] = o;
  }
  QTextStream(stdout) << QJsonDocument(out).toJson() << Qt::endl;
  return 0;
}
static qint64 readEverything(const QString &file) {
  QElapsedTimer clock;
  clock.start();
  std::unique_ptr<zip_t, decltype(&zip_discard)> z(zip_open(archivePath(file), ZIP_RDONLY, nullptr), zip_discard);
  for (zip_int64_t i = 0; z && i < zip_get_num_entries(z.get(), 0); ++i) {
    zip_stat_t st;
    zip_stat_index(z.get(), i, 0, &st);
    QByteArray data(qsizetype(st.size), Qt::Uninitialized);
    auto f = zip_fopen_index(z.get(), i, 0);
    zip_fread(f, data.data(), st.size);
    zip_fclose(f);
  }
  return clock.nsecsElapsed() / 1000;
}
// Gives Qt's own buttons and menus the selected language.
class StandardTexts : public QTranslator {
public:
  using QTranslator::QTranslator;
  bool isEmpty() const override { return false; }
  QString translate(const char *, const char *source, const char *, int) const override {
    if (!isKorean())
      return {};
    auto plain = QString::fromUtf8(source).remove('&');
    auto text = T(plain);
    return text == plain ? QString() : text;
  }
};
// The costume editor in its own window, and back.
struct SelfTest {
  // Tells which check failed, for the systems where nobody can look.
  static bool check(bool fine, std::source_location at = std::source_location::current()) {
    if (!fine)
      fprintf(stderr, "Check failed in line %d, %s\n", int(at.line()), at.function_name());
    return fine;
  }
  // The first run ends like a crash; the second one gets the work back.
  static int recovery(const QString &dir) {
    Editor e(true);
    e.recoveryDir = dir + "/recovery";
    QDir().mkpath(dir + "/restore");
    auto add = [&](const char *name) {
      e.edit("Add costume", e.current, [&] {
        e.target()["costumes"] = Arr{makeCostume(*e.project.assets, name, emptyDrawing, "svg", 0, 0)};
      });
    };
    auto copies = [&] { return QDir(e.recoveryDir).entryList({"*.sb3"}, QDir::Files).size(); };
    if (!QDir(e.recoveryDir).exists()) {
      add("saved");
      e.writeRecovery();
      e.recovery.waitForFinished();
      if (copies() != 1)
        return 9;
      e.markModified(false);
      if (copies())
        return 10;
      e.title->setText("Lost: work");
      e.project.path = dir + "/original.sb3";
      add("not saved");
      e.writeRecovery();
      e.recovery.waitForFinished();
      // A program that is running is left alone.
      if (copies() != 1 || !e.takeLost(dir + "/restore").isEmpty())
        return 11;
      std::_Exit(3);
    }
    auto lost = e.takeLost(dir + "/restore");
    if (lost.size() != 1 || copies() || !QFile::exists(lost[0].file) || !e.recover(lost[0]))
      return 12;
    if (e.title->text() != "Lost: work" || !e.modified || e.project.path != dir + "/original.sb3" ||
        e.target()["costumes"].toArray().at(0).toObject()["name"] != "not saved")
      return 13;
    e.recovery.waitForFinished();
    if (copies() != 1)
      return 14;
    e.close();
    return copies() || !e.takeLost(dir + "/restore").isEmpty() ? 15 : 0;
  }
  // With the "disk" driver of SDL the microphone is a file, see test.py.
  static bool recording(Editor &e, const QString &shot) {
    Clip c;
    c.data.assign(size_t(c.rate) * 3, .001f);
    std::fill_n(c.data.begin() + c.rate, c.rate, .5f);
    if (std::abs(withoutSilence(c)->seconds() - 1.35) > .01)
      return false;
    if (qEnvironmentVariable("SDL_AUDIO_DRIVER") != "disk" || !Recorder().start())
      return true;
    const auto before = e.target()["sounds"].toArray();
    auto press = [&](int after, const char *name, const char *picture) {
      QTimer::singleShot(after, &e, [=] {
        auto w = QApplication::activeModalWidget();
        if (!w)
          return;
        w->grab().save(shot + picture);
        if (auto b = w->findChild<QPushButton *>(name))
          b->click();
      });
    };
    press(200, "record", "-record1.png");
    press(1700, "record", "-record2.png");
    press(2000, "primary", "-record3.png");
    QTimer::singleShot(9000, &e, [] {
      if (auto w = QApplication::activeModalWidget())
        w->close();
    });
    e.recordNew();
    const auto now = e.target()["sounds"].toArray();
    if (now.size() != before.size() + 1 || e.vm.isPaused())
      return false;
    auto clip = decodeAudio(e.project.assets->get(assetKey(now.last().toObject())));
    float peak = 0;
    for (float v : clip ? clip->data : std::vector<float>())
      peak = qMax(peak, std::fabs(v));
    e.undo();
    return clip && clip->seconds() > .5 && peak > .2f && e.target()["sounds"].toArray() == before;
  }
  static bool importing(Editor &e) {
    QTemporaryDir dir;
    auto picture = [&](const QString &name, QSize size) {
      QImage img(size, QImage::Format_ARGB32);
      img.fill(Qt::red);
      img.save(dir.filePath(name));
      return dir.filePath(name);
    };
    auto costumes = [&] { return e.target()["costumes"].toArray(); };
    const auto before = costumes();
    auto json = [&] { e.vm.flush(e.project); return e.project.json(); };
    const auto whole = json();
    int steps = e.position, n = int(before.size());
    // Several files are one step.
    e.importFiles({picture("a.png", {40, 20}), picture("b.png", {60, 60}), picture("c.png", {10, 10})});
    if (costumes().size() != n + 3 || e.position != steps + 1)
      return false;
    e.undo();
    if (json() != whole)
      return false;
    e.redo();
    if (costumes().size() != n + 3)
      return false;
    // Another picture keeps the name and the place it turns around.
    e.edit("Center", e.current, [&] {
      auto all = costumes();
      auto c = all[n].toObject();
      c["rotationCenterX"] = 10;
      all[n] = c;
      e.target()["costumes"] = all;
    });
    e.replaceWith(true, n, picture("d.png", {80, 80}));
    auto c = costumes()[n].toObject();
    if (c["name"] != "a" || c["rotationCenterX"].toDouble() != 20 || c["rotationCenterY"].toDouble() != 40 || costumes().size() != n + 3)
      return false;
    e.undo();
    e.undo();
    QImage copied(1600, 200, QImage::Format_ARGB32);
    copied.fill(Qt::blue);
    QGuiApplication::clipboard()->setImage(copied);
    if (QGuiApplication::clipboard()->image().isNull()) { // Wayland without a keyboard and mouse has none
      qWarning("No clipboard: pasting is not tested");
      e.undo();
      return json() == whole;
    }
    // A picture from another program goes into a vector and a bitmap costume.
    e.setTab(1);
    e.addCostume(makeCostume(*e.project.assets, "empty", emptyDrawing, "svg", 0, 0));
    e.paint->paste();
    c = costumes().last().toObject();
    if (c["dataFormat"] != "svg" || !e.project.assets->get(assetKey(c)).contains("<image"))
      return false;
    e.undo();
    e.undo();
    if (costumes().size() != n + 3)
      return false;
    e.paint->paste(); // c.png is shown
    e.paint->finish();
    c = costumes().last().toObject();
    if (c["dataFormat"] != "png" || QImage::fromData(e.project.assets->get(assetKey(c))).width() < 900)
      return false;
    e.undo();
    e.undo();
    e.setTab(0);
    return json() == whole;
  }
  // Scripts fold, their comments stand above them, and both travel along.
  static bool folding(Editor &e, const QString &shot) {
    auto json = [&] { e.vm.flush(e.project); return e.project.json(); };
    const auto whole = json();
    auto &w = *e.workspace;
    e.edit("Fold test", e.current, [&] {
      auto all = e.target()["blocks"].toObject();
      auto notes = e.target()["comments"].toObject();
      const char *ops[] = {"control_start_as_clone", "control_forever", "control_if_else", "motion_movesteps", "looks_say"};
      for (int i = 0; i < 5; ++i) {
        Obj extra;
        auto id = QString("fold%1").arg(i);
        all[id] = instantiate(*findSpec(ops[i]), id, extra);
        for (auto it = extra.begin(); it != extra.end(); ++it)
          all[it.key()] = *it;
        blocks::placeTop(all, id, {60, 700});
      }
      blocks::attachNext(all, "fold0", "fold1");
      blocks::attachStmt(all, "fold1", "SUBSTACK", "fold2");
      blocks::attachStmt(all, "fold2", "SUBSTACK", "fold3");
      blocks::attachStmt(all, "fold2", "SUBSTACK2", "fold4");
      for (auto [note, block] : {std::pair{"note0", "fold0"}, std::pair{"note3", "fold3"}}) {
        auto b = all[block].toObject();
        b["comment"] = note;
        all[block] = b;
        notes[note] = Obj{{"blockId", block}, {"x", 600}, {"y", 700}, {"width", 200}, {"height", 200}, {"minimized", false}, {"text", "mine"}};
      }
      e.target()["blocks"] = all;
      e.target()["comments"] = notes;
    });
    const auto before = json();
    auto shown = [&](const char *id) { return bool(w.scriptOf(id)); };
    auto note = [&](const char *id) { return std::find_if(w.notes.begin(), w.notes.end(), [&](auto &n) { return n.id == id; }); };
    auto mouse = [&](QEvent::Type type, QPointF world, Qt::MouseButtons held) {
      auto at = w.toScreen(world);
      QMouseEvent m(type, at, w.mapToGlobal(at), type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton, held, Qt::NoModifier);
      QCoreApplication::sendEvent(&w, &m);
    };
    auto arrow = [&](const char *id) {
      auto s = w.scriptOf(id);
      return s->pos + s->find(id)->foldRect().center();
    };
    auto click = [&](QPointF at) {
      mouse(QEvent::MouseButtonPress, at, Qt::LeftButton);
      mouse(QEvent::MouseButtonRelease, at, Qt::NoButton);
    };
    // Changing a value does not select its block, and comments keep their size.
    w.reveal("fold3");
    auto s = w.scriptOf("fold3");
    auto v = s->find("fold3");
    auto number = std::find_if(v->items.begin(), v->items.end(), [](auto &i) { return i.kind == ViewItem::Literal; });
    click(s->pos + v->pos + number->rect.center());
    bool values = w.editor && w.selected.isEmpty();
    w.closeEditor();
    w.reveal("fold0");
    QCoreApplication::processEvents();
    e.grab().save(shot + "-area.png");
    click(note("note0")->rect.center() + QPointF(0, 10));
    QCoreApplication::processEvents();
    e.grab().save(shot + "-note.png");
    values = values && w.editor && w.editor->font().pixelSize() == blockFont(14 * w.zoom, 400).pixelSize();
    w.closeEditor();
    // Nothing moves while the project is paused.
    auto &sprite = *e.vm.targetFor(e.current);
    const double wasX = sprite.x;
    sprite.x += 40;
    e.vm.setPaused(true);
    e.vm.step();
    values = values && sprite.lastX == sprite.x;
    e.vm.setPaused(false);
    sprite.x = wasX;
    bool ok = values && note("note0")->above && note("note0")->rect.bottom() < w.scriptOf("fold0")->pos.y() && !note("note3")->above;
    click(arrow("fold2"));
    ok = ok && check(shown("fold2") && !shown("fold3") && !shown("fold4") && note("note3") == w.notes.end());
    e.grab().save(shot + "-foldin.png");
    w.reveal("fold4"); // finding a hidden block shows it
    ok = ok && check(shown("fold4") && json() == before);
    click(arrow("fold0"));
    ok = ok && check(shown("fold0") && !shown("fold1"));
    e.grab().save(shot + "-fold.png");
    // The comment above moves the whole script, folded blocks included.
    auto grip = note("note0")->rect.topLeft() + QPointF(60, 10);
    mouse(QEvent::MouseButtonPress, grip, Qt::LeftButton);
    mouse(QEvent::MouseMove, grip + QPointF(30, 20), Qt::LeftButton);
    mouse(QEvent::MouseMove, grip + QPointF(90, 60), Qt::LeftButton);
    mouse(QEvent::MouseButtonRelease, grip + QPointF(90, 60), Qt::NoButton);
    auto all = e.target()["blocks"].toObject(), notes = e.target()["comments"].toObject();
    ok = ok && check(all["fold0"].toObject()["x"].toInt() == 150 && all["fold0"].toObject()["y"].toInt() == 760 && all["fold0"].toObject()["next"] == "fold1" &&
         notes["note0"].toObject()["x"].toInt() == 690 && notes["note3"].toObject()["y"].toInt() == 760 && note("note0")->rect.bottom() < 760);
    click(arrow("fold0"));
    ok = ok && check(shown("fold4"));
    w.foldAll(true);
    ok = ok && check(!shown("fold1"));
    w.foldAll(false);
    ok = ok && check(shown("fold4"));
    w.setAreas(false);
    ok = ok && check(!note("note0")->above && note("note0")->rect.x() == 690);
    w.setAreas(true);
    while (json() != whole && e.position > 0)
      e.undo();
    return ok && check(json() == whole);
  }
  // The arrow below a selection turns it, and its box is away meanwhile.
  static bool turning(Editor &e, const QString &shot) {
    auto c = e.paint->canvas;
    const int position = e.position;
    e.paint->setTool("select");
    for (int i = 0; i < c->doc.items.size(); ++i)
      c->selected << i;
    // What works on shapes is there while some are chosen.
    auto seen = [&](const char *name) {
      return std::ranges::any_of(e.paint->findChildren<QToolButton *>(), [&](auto b) { return b->accessibleName() == name && b->isVisible(); });
    };
    bool waits = check(!seen("Merge")) && check(!seen("Copy")) && check(!seen("Front") && !seen("Group")) && check(seen("Paste") && seen("Center") && seen("Flip Horizontal"));
    if (!waits) {
      fprintf(stderr, "Check failed: chosen %d, vector %d, buttons", c->chosen(), c->vector);
      for (auto b : e.paint->findChildren<QToolButton *>())
        if (b->isVisible())
          fprintf(stderr, ", %s", qPrintable(b->accessibleName()));
      fprintf(stderr, "\n");
    }
    const int canvasTop = c->mapTo(&e, QPoint()).y();
    c->update();
    c->grab().save(shot + "-turn.png");
    e.paint->followSelection();
    QCoreApplication::processEvents();
    waits = waits && check(seen("Merge")) && check(seen("Copy") && seen("Front") && seen("Group") && seen("Delete")) && check(c->mapTo(&e, QPoint()).y() == canvasTop);
    e.grab().save(shot + "-paintchosen.png");
    auto mouse = [&](QEvent::Type type, QPointF at, Qt::MouseButtons held) {
      QMouseEvent m(type, at, c->mapToGlobal(at), type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton, held, Qt::NoModifier);
      QCoreApplication::sendEvent(c, &m);
    };
    const auto box = c->selectionBox();
    const auto middle = c->view().map(box.center()), grip = c->handles(box)[8];
    const auto side = middle - QPointF(grip.y() - middle.y(), 0);
    mouse(QEvent::MouseButtonPress, grip, Qt::LeftButton);
    mouse(QEvent::MouseMove, side + QPointF(0, 60), Qt::LeftButton);
    c->grab().save(shot + "-turning.png");
    mouse(QEvent::MouseMove, side, Qt::LeftButton);
    const auto now = c->selectionBox();
    bool ok = waits && check(std::abs(now.width() - box.height()) < 1 && std::abs(now.height() - box.width()) < 1);
    mouse(QEvent::MouseButtonRelease, side, Qt::NoButton);
    c->grab().save(shot + "-turned.png");
    c->forget();
    while (e.position > position)
      e.undo();
    for (int i = 0; i < 4; ++i)
      QCoreApplication::processEvents();
    return ok;
  }
  // The parts of the costume editor go where the addons say, and features can be switched off.
  static bool arranging(Editor &e, const QString &shot) {
    const auto kept = addonSettings();
    auto settle = [] {
      for (int i = 0; i < 4; ++i)
        QCoreApplication::processEvents();
    };
    auto left = [&](QWidget *w) { return w->mapTo(&e, QPoint()).x(); };
    e.setTab(1);
    e.paint->settings.setValue("layers", true);
    e.paint->showSide();
    settle();
    const auto shown = [&] {
      int n = 0;
      for (auto b : e.paint->findChildren<QToolButton *>())
        n += b->isVisible();
      return n;
    };
    const int all = shown();
    bool ok = check(left(e.costumes) < left(e.paint) && left(e.paint->tools["brush"]) < left(e.paint->canvas) && left(e.paint->side) > left(e.paint->canvas) &&
                    e.scriptButton->isVisible());
    e.grab().save(shot + "-paint.png");
    ok = ok && check(turning(e, shot));
    setAddonValue("paint-layout", "tools", "right");
    setAddonValue("paint-layout", "panel", "left");
    setAddonValue("paint-layout", "list", "right");
    e.applyTheme();
    settle();
    ok = ok && check(left(e.costumes) > left(e.paint) && left(e.paint->tools["brush"]) > left(e.paint->canvas) && left(e.paint->side) < left(e.paint->canvas) && shown() == all);
    e.grab().save(shot + "-paintright.png");
    setAddonValue("paint-layout", "tools", "top");
    setAddonOn("editor-compact", true);
    for (auto key : {"pen", "polygon"})
      setAddonValue("paint-tools", key, false);
    for (auto key : {"order", "widths", "blend", "convert"})
      setAddonValue("paint-buttons", key, false);
    for (auto id : {"script-list", "script-areas", "block-folding"})
      setAddonOn(id, false);
    e.applyTheme();
    settle();
    if (shown() != all - 2)
      fprintf(stderr, "%d buttons of %d\n", shown(), all);
    ok = ok && check(e.paint->tools["brush"]->mapTo(&e, QPoint()).y() < e.paint->canvas->mapTo(&e, QPoint()).y() && !e.paint->tools["pen"]->isVisible() &&
         !e.paint->convertButton->isVisible() && e.paint->tools["select"]->isVisible() && shown() == all - 2 && // the others are in a menu, or wait for a selection
         !e.scriptButton->isVisible() &&
         !e.workspace->showAreas && !ScriptView::folding);
    e.grab().save(shot + "-painttop.png");
    setAddonOn("paint-tools", false); // shows all of them again
    e.applyTheme();
    settle();
    ok = ok && check(e.paint->tools["pen"]->isVisible());
    importAddons(kept);
    e.applyTheme();
    settle();
    // Each mode shows more than the one before it.
    int less = 0;
    for (int mode : {0, 1, 2, 3}) {
      setWindowMode(mode);
      e.applyTheme();
      settle();
      ok = ok && check(windowMode() == mode && shown() > less && e.paint->tools["brush"]->isVisible() && !addonOn("backpack") &&
           e.pause->isVisible() == (mode > 1) && bool(e.paint->moreMenu) == (mode == 3) &&
           addonOn("block-switching") == (mode > 1) && addonOn("script-areas") == (mode > 2) &&
           std::ranges::any_of(e.workspace->visibleCategories(), [](auto c) { return c->id == "table"; }) == (mode > 2) && e.stats[0]->isVisible() == (mode > 1) &&
           e.stats[1]->isVisible() == (mode > 1) && !e.stats[2]->isVisible());
      less = shown();
      e.grab().save(shot + QString("-mode%1.png").arg(mode));
      e.setTab(0);
      settle();
      e.grab().save(shot + QString("-modecode%1.png").arg(mode));
      e.setTab(1);
      settle();
    }
    ok = ok && check(e.paint->moreMenu->actions().size() == 10);
    setPiece("pause", false);
    ok = ok && check(windowMode() == -1);
    resetAddons();
    ok = ok && check(windowMode() == 3); // which it remembers
    // The window with all addons changes the mode as well.
    QTimer::singleShot(300, &e, [&] {
      auto dialog = QApplication::activeModalWidget();
      if (!dialog)
        return;
      dialog->grab().save(shot + "-addons.png");
      auto groups = dialog->findChild<QListWidget *>();
      groups->setCurrentRow(groups->count() - 1);
      settle();
      dialog->grab().save(shot + "-addonsall.png");
      for (auto b : dialog->findChildren<QPushButton *>())
        if (b->text() == "Simple")
          b->click();
      static_cast<QDialog *>(dialog)->accept();
    });
    e.addonsDialog();
    settle();
    ok = ok && check(windowMode() == 1 && !e.pause->isVisible());
    setWindowMode(3);
    importAddons(kept);
    e.applyTheme();
    settle();
    // The same with the mouse, in the window itself.
    ok = ok && check(!e.packBody->isVisible() && !addonOn("backpack"));
    e.arrange();
    settle();
    auto middle = [&](QWidget *w) { return w->mapTo(&e, w->rect().center()); };
    auto mouse = [&](QEvent::Type type, QPoint p) {
      QMouseEvent m(type, p, e.mapToGlobal(p), type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                    type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier);
      QCoreApplication::sendEvent(e.arranger, &m);
    };
    auto click = [&](QWidget *w) {
      auto p = middle(w);
      mouse(QEvent::MouseButtonPress, p);
      mouse(QEvent::MouseButtonRelease, p);
      settle();
    };
    auto drag = [&](QPoint from, QPoint to, const QString &save) {
      mouse(QEvent::MouseButtonPress, from);
      mouse(QEvent::MouseMove, (from + to) / 2);
      mouse(QEvent::MouseMove, to);
      if (!save.isEmpty())
        e.grab().save(save);
      mouse(QEvent::MouseButtonRelease, to);
      settle();
    };
    click(e.paint->tools["pen"]);
    click(e.pause);
    ok = ok && check(!pieceOn("paint-tools/pen") && !addonOn("pause") && e.paint->tools["pen"]->isVisible());
    static_cast<QWidget *>(e.arranger)->repaint();
    e.grab().save(shot + "-arrange.png");
    // The menu with more tools is open where its button is, and nowhere else.
    auto more = [&](const QString &key) {
      for (auto b : e.paint->moreBox->findChildren<QToolButton *>())
        if (b->property("piece") == "paint-buttons/" + key)
          return b;
      return static_cast<QToolButton *>(nullptr);
    };
    QElapsedTimer wait;
    wait.start();
    while (wait.elapsed() < 100)
      QCoreApplication::processEvents();
    ok = ok && check(e.paint->moreBox->isVisible() && e.paint->canvas->geometry().contains(e.paint->moreBox->geometry()) &&
         e.paint->side->findChildren<QToolButton *>().isEmpty());
    e.grab().save(shot + "-arrangemore.png");
    drag(middle(more("blend")), middle(more("optimize")) - QPoint(0, 8), {});
    ok = ok && check(e.paint->moreTools().first().key == "blend");
    click(more("layers"));
    ok = ok && check(!pieceOn("paint-buttons/layers") && !e.paint->side->isVisible());
    click(more("layers"));
    ok = ok && check(e.paint->side->isVisible());
    // Pieces change places within their rows.
    auto spot = [&](QWidget *w) { return w->mapTo(&e, QPoint()); };
    auto end = [&](QWidget *w) { return w->mapTo(&e, QPoint(w->width() - 4, w->height() / 2)); };
    const auto first = spot(e.paint->tools["reshape"]);
    drag(middle(e.paint->tools["rect"]), spot(e.paint->tools["reshape"]) + QPoint(4, 20), shot + "-arrangeorder.png");
    ok = ok && check(spot(e.paint->tools["rect"]) == first && pieceOn("paint-tools/rect") && left(e.fullButton) > left(e.volumeSlider));
    drag(middle(e.fullButton), middle(e.muteButton) - QPoint(10, 0), {});
    ok = ok && check(left(e.fullButton) < left(e.muteButton));
    drag(middle(e.findBox), end(e.scriptButton), {});
    ok = ok && check(left(e.findBox) > left(e.scriptButton) && e.tab == 1);
    e.grab().save(shot + "-arrangeordered.png");
    auto corner = e.paint->mapTo(&e, QPoint());
    drag(middle(e.paint->tools["select"]), corner + QPoint(e.paint->rect().right() - 30, e.paint->rect().center().y()), shot + "-arrangedrag.png");
    ok = ok && check(piecePlace("paint-layout/tools") == "right" && left(e.paint->tools["brush"]) > left(e.paint->canvas));
    drag(middle(e.sprites), QPoint(30, e.height() / 2), {});
    ok = ok && check(addonOn("editor-stage-left") && left(e.stage) < left(e.paint));
    e.grab().save(shot + "-arrangeleft.png");
    // The explanation can be moved away, and hides what is below it from the mouse.
    auto card = e.arranger->findChild<QFrame *>("panel");
    const auto before = addonSettings();
    const auto was = card->pos();
    drag(was + QPoint(60, 6), was + QPoint(100, 146), {});
    ok = ok && check(card->pos() == was + QPoint(40, 140) && addonSettings() == before);
    click(e.tabs[0]);
    ok = ok && check(e.tab == 0 && e.arranger);
    e.grab().save(shot + "-arrangecode.png");
    click(e.tabs[2]);
    auto clip = std::make_shared<Clip>();
    clip->rate = 8000;
    clip->channels = 1;
    clip->data.assign(8000, .3f);
    e.sound->setSound("tone", clip);
    settle();
    ClipP heard;
    auto listening = QObject::connect(e.sound, &SoundEditor::edited, [&](ClipP c) { heard = c; });
    auto effect = [&](const QString &name) {
      e.sound->setSound("tone", clip);
      heard = nullptr;
      for (auto b : e.sound->findChildren<QToolButton *>())
        if (b->text() == name)
          b->click();
      return heard ? heard->data : std::vector<float>();
    };
    auto same = [](float a, float b) { return std::fabs(a - b) < .01f; };
    ok = ok && check(effect("Faster").size() == 6400 && effect("Slower").size() == 10000 && effect("Echo").size() == 12800 && effect("Robot").size() == 8000 &&
         effect("Reverse") == clip->data);
    auto in = effect("Fade in"), out = effect("Fade out"), quiet = effect("Mute");
    ok = ok && check(in.size() == 8000 && same(in[0], 0) && same(in[7999], .3f) && out.size() == 8000 && same(out[0], .3f) && same(out[7999], 0) &&
         quiet.size() == 8000 && same(quiet[4000], 0));
    QObject::disconnect(listening);
    e.sound->setSound("tone", clip);
    auto trim = [&] {
      for (auto b : e.sound->findChildren<QToolButton *>())
        if (b->property("piece") == "sound-buttons/trim")
          return b;
      return static_cast<QToolButton *>(nullptr);
    };
    click(trim());
    ok = ok && check(!pieceOn("sound-buttons/trim") && pieceOn("sound-buttons/undo") && trim()->isVisible());
    e.grab().save(shot + "-arrangesound.png");
    QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
    QCoreApplication::sendEvent(e.arranger, &escape);
    settle();
    ok = ok && check(!e.arranger && !::arranging() && !e.pause->isVisible());
    e.setTab(1);
    settle();
    ok = ok && check(!e.paint->tools["pen"]->isVisible());
    e.grab().save(shot + "-arranged.png");
    resetPieces();
    ok = ok && check(addonSettings()["addons"].toObject()["piece-order"].toObject().isEmpty() && addonOn("pause") && pieceOn("paint-tools/pen") && !addonOn("editor-stage-left") && !addonOn("backpack"));
    importAddons(kept);
    e.setTab(0);
    e.applyTheme();
    settle();
    e.paint->settings.remove("layers");
    auto plain = [](QJsonObject all) { // without the mode that was chosen last
      auto addons = all["addons"].toObject();
      addons.remove("window-mode");
      addons.remove("piece-order");
      all["addons"] = addons;
      return all;
    };
    return ok && check(plain(addonSettings()) == plain(kept));
  }
  // The stage fills the window, and the line above it can be switched on and off.
  static bool stageSize(Editor &e, const QString &shot) {
    auto settle = [] {
      for (int i = 0; i < 4; ++i)
        QCoreApplication::processEvents();
    };
    const auto size = e.size();
    const auto small = e.stage->size();
    const bool had[] = {addonOn("fps"), addonOn("clones"), addonOn("mouse-pos")};
    const char *ids[] = {"fps", "clones", "mouse-pos"};
    for (auto id : ids)
      setAddonOn(id, true);
    e.vm.mouse(12, -34, false);
    e.layoutStage();
    settle();
    const auto beside = [&] { return e.statsBox->parentWidget() == e.stopButton->parentWidget(); };
    bool ok = e.stats[0]->isVisible() && e.stats[0]->text().contains("FPS") && e.stats[1]->text() == "12, -34" && !e.stats[2]->isVisible() && beside() && e.stage->size() == small;
    // Clones are counted as soon as there are some, and in red when there cannot be more.
    auto pip = *std::ranges::find_if(e.vm.order, [](auto &t) { return !t->stage(); });
    while (e.vm.cloneCount() < 7)
      e.vm.clone(*pip);
    e.refreshStats();
    settle();
    ok = ok && check(e.stats[2]->isVisible() && e.stats[2]->text().contains("7") && !e.cloneIcon->property("full").toBool());
    e.grab().save(shot + "-statsclones.png");
    while (e.vm.cloneCount() < 300)
      e.vm.clone(*pip);
    e.refreshStats();
    settle();
    ok = ok && check(e.cloneIcon->property("full").toBool());
    e.controls->grab().save(shot + "-statsfull.png");
    e.vm.stopAll();
    e.refreshStats();
    settle();
    ok = ok && check(!e.stats[2]->isVisible());
    // Nothing about the sprite is cut off or on top of something else, whatever the size.
    auto tidy = [&] {
      const auto all = e.infoBox->findChildren<QWidget *>(Qt::FindDirectChildrenOnly);
      for (auto a : all) {
        if (!a->isVisible())
          continue;
        if (!e.infoBox->rect().contains(a->geometry()) || (qobject_cast<QLabel *>(a) && a->width() < a->minimumSizeHint().width()))
          return false;
        for (auto b : all)
          if (a != b && b->isVisible() && a->geometry().intersects(b->geometry()))
            return false;
      }
      for (auto f : {e.xEdit, e.yEdit, e.sizeEdit, e.dirEdit})
        if (f->width() < f->fontMetrics().horizontalAdvance("-240") + (e.infoNarrow ? 14 : 22)) // with the space around it
          return false;
      return e.nameEdit->width() >= 60;
    };
    for (int w : {240, 344, 345, 400, 459, 460, 480}) {
      e.setStageWidth(w);
      settle();
      if (!tidy()) {
        qWarning("The sprite's fields do not fit beside a stage of %d", w);
        ok = false;
      }
      if (w == 345)
        e.grab().save(shot + "-info345.png");
    }
    e.setStageWidth(240); // no room beside the button
    settle();
    ok = ok && check(!beside() && e.stats[1]->isVisible());
    e.grab().save(shot + "-statssmall.png");
    e.setStageWidth(small.width());
    settle();
    ok = ok && check(beside());
    e.grab().save(shot + "-stats.png");
    e.setFullscreen(true);
    settle();
    ok = ok && check(!e.isFullScreen() && e.size() == size && e.stage->width() == e.width() && e.stage->height() > small.height());
    e.grab().save(shot + "-full.png");
    if (QGuiApplication::platformName() == "offscreen") { // elsewhere the desktop decides
      e.resize(size.width() - 200, size.height() - 100);
      settle();
      ok = ok && check(e.width() == size.width() - 200 && e.stage->width() == e.width());
      e.resize(size);
    }
    e.setFullscreen(false);
    for (auto id : ids)
      setAddonOn(id, false);
    e.layoutStage();
    settle();
    ok = ok && check(!e.statsBox->isVisible() && e.size() == size && e.left->isVisible());
    for (int i = 0; i < 3; ++i)
      setAddonOn(ids[i], had[i]);
    e.layoutStage();
    settle();
    return ok && check(e.stage->size() == small);
  }
  // Settings that were stored before an addon existed do not turn it off.
  static bool upgrade() {
    auto on = [](int mode, bool now) {
      Obj off{{"enabled", false}};
      Obj file{{"addons", Obj{{"gamepad", off}, {"editor-stepping", off}, {"window-mode", Obj{{"enabled", true}, {"settings", Obj{{"mode", mode}}}}}}}};
      if (now)
        file["revision"] = 1;
      auto all = savedAddons(QJsonDocument(file).toJson())["addons"].toObject();
      return std::pair(all["gamepad"].toObject()["enabled"].toBool(), all["editor-stepping"].toObject()["enabled"].toBool());
    };
    const std::pair yes(true, false), no(false, false);
    return on(-1, false) == yes && on(0, false) == no && on(1, false) == yes && on(3, false) == yes && on(1, true) == no;
  }
  // Newer versions, and putting one in the place of the program.
  static bool updating() {
    auto about = [](const char *tag, const char *site = "https://github.com/FinalBossHabitat/OctoWarp/releases/download/x/a.zip") {
      return QJsonDocument(Obj{{"tag_name", tag}, {"assets", Arr{Obj{{"name", "a.zip"}, {"browser_download_url", site}, {"digest", "sha256:00ff"}}}}}).toJson();
    };
    auto next = newerRelease(about("v1.0.10"), "1.0.9", "a.zip");
    if (!check(next.version == "1.0.10" && next.sha256 == QByteArray("\0\xff", 2)) || !check(!newerRelease(about("v1.0.9"), "1.0.9", "a.zip").ok()) ||
        !check(!newerRelease(about("v1.0.9"), "1.0.10", "a.zip").ok()) || !check(!newerRelease(about("v2.0"), "1.0.9", "b.zip").ok()) ||
        !check(!newerRelease(about("v2.0", "https://example.com/a.zip"), "1.0.9", "a.zip").ok()) || !check(!newerRelease("{}", "1.0.9", "a.zip").ok()))
      return false;
    QTemporaryDir dir;
    auto pack = [&](const QVector<std::pair<const char *, QByteArray>> &files) {
      auto path = dir.filePath("new.zip");
      auto z = zip_open(path.toUtf8(), ZIP_CREATE | ZIP_TRUNCATE, nullptr);
      for (auto &[name, data] : files)
        zip_file_add(z, name, zip_source_buffer(z, data.constData(), zip_uint64_t(data.size()), 0), 0);
      zip_close(z);
      QFile f(path);
      return f.open(QFile::ReadOnly) ? f.readAll() : QByteArray();
    };
    auto put = [&](const QString &name, const QByteArray &data) {
      QFile f(dir.filePath("app/" + name));
      return f.open(QFile::WriteOnly) && f.write(data) == data.size();
    };
    auto has = [&](const QString &name) {
      QFile f(dir.filePath("app/" + name));
      return f.open(QFile::ReadOnly) ? f.readAll() : QByteArray();
    };
    QDir(dir.path()).mkpath("app/sub");
    if (!check(put("a.exe", "old") && put("sub/b.dll", "old") && put("mine.sb3", "mine")))
      return false;
    auto app = dir.filePath("app");
    installFolder(pack({{"OctoWarp/a.exe", "new"}, {"OctoWarp/sub/b.dll", "new"}, {"OctoWarp/more/c.dll", "new"}}), app);
    if (!check(has("a.exe") == "new" && has("sub/b.dll") == "new" && has("more/c.dll") == "new" && has("mine.sb3") == "mine" && has("a.exe.octowarp-old") == "old"))
      return false;
    removeOldFiles(app);
    if (!check(!QFile::exists(app + "/a.exe.octowarp-old") && !QFile::exists(app + "/sub/b.dll.octowarp-old")))
      return false;
    // What goes wrong leaves everything as it was.
    for (auto &bad : {pack({{"OctoWarp/a.exe", "newer"}, {"OctoWarp/../../evil", "x"}}), pack({{"OctoWarp/a.exe", "newer"}, {"OctoWarp/more", "x"}, {"OctoWarp/more/c.dll/d", "x"}}), QByteArray("no zip")}) {
      bool threw = false;
      try {
        installFolder(bad, app);
      } catch (const QString &) {
        threw = true;
      }
      if (!check(threw && has("a.exe") == "new" && has("more/c.dll") == "new" && !QFile::exists(dir.filePath("evil"))))
        return false;
    }
    return check(QDir(app).entryList({"update-*"}, QDir::Dirs).isEmpty());
  }
  // Searching sprites, numbers with the arrow keys, pictures of scripts and running blocks.
  static bool helpers(Editor &e, const QString &shot) {
    auto json = [&] { e.vm.flush(e.project); return e.project.json(); };
    const auto whole = json();
    const int steps = e.position;
    auto settle = [] {
      for (int i = 0; i < 4; ++i)
        QCoreApplication::processEvents();
    };
    // The search comes with the eighth sprite.
    bool ok = !e.sprites->search->isVisible();
    while (e.project.targets.size() < 9)
      e.duplicateTarget(1);
    settle();
    ok = ok && check(e.sprites->search->isVisible());
    e.grab().save(shot + "-manysprites.png");
    while (e.position > steps)
      e.undo();
    settle();
    ok = ok && check(!e.sprites->search->isVisible());
    // The same above costumes and sounds.
    for (auto [kind, tab, list] : {std::tuple{"costumes", 1, e.costumes}, {"sounds", 2, e.sounds}}) {
      e.setTab(tab);
      settle();
      ok = ok && check(!list->search->isVisible());
      e.edit("Search test", e.current, [&, kind = kind] {
        auto all = e.target()[kind].toArray();
        auto one = all.isEmpty() ? Obj{{"name", "pop"}, {"assetId", "0"}, {"dataFormat", "wav"}, {"rate", 8000}, {"sampleCount", 8000}} : all[0].toObject();
        while (all.size() < 9) {
          one["name"] = QString("walk%1").arg(all.size());
          all << one;
        }
        e.target()[kind] = all;
      });
      e.refresh();
      settle();
      ok = ok && check(list->search->isVisible() && list->tiles.size() == 9);
      list->search->setText("WALK8");
      settle();
      ok = ok && check(list->tileAt({list->width() / 2, 40}) == 8);
      e.grab().save(shot + "-search" + kind + ".png");
      // A tile that cannot be seen is not deleted.
      QKeyEvent press(QEvent::KeyPress, Qt::Key_Delete, Qt::NoModifier);
      QCoreApplication::sendEvent(list, &press);
      ok = ok && check(list->tiles.size() == 9 && list->selected != 8);
      list->search->setText("no such name");
      settle();
      e.grab().save(shot + "-searchnone.png");
      list->search->clear();
      while (e.position > steps)
        e.undo();
      settle();
      ok = ok && check(!list->search->isVisible());
    }
    e.setTab(0);
    settle();
    // The volume comes while the mouse is on the speaker.
    ok = ok && check(e.muteButton->isVisible() && !e.volumeSlider->isVisible());
    QEnterEvent enter(QPointF(5, 5), QPointF(5, 5), e.muteButton->mapToGlobal(QPointF(5, 5)));
    QCoreApplication::sendEvent(e.muteButton, &enter);
    ok = ok && check(e.volumeSlider->isVisible());
    e.controls->grab().save(shot + "-volume.png");
    QEvent leave(QEvent::Leave);
    QCoreApplication::sendEvent(e.muteButton, &leave);
    e.leaveVolume(); // which happens a moment later
    ok = ok && check(!e.volumeSlider->isVisible() && !e.padButton->isVisible());
    e.sprites->search->setText("no sprite is called this");
    ok = ok && check(e.sprites->tileAt({20, 20}) < 0);
    e.sprites->search->setText(e.sprites->tiles[0].name.left(3).toUpper());
    ok = ok && check(e.sprites->tileAt({20, 20}) == 0);
    settle();
    e.grab().save(shot + "-search.png");
    e.sprites->search->clear();
    auto key = [&](QWidget *w, int k, Qt::KeyboardModifiers with = {}) {
      QKeyEvent press(QEvent::KeyPress, k, with);
      QCoreApplication::sendEvent(w, &press);
    };
    QLineEdit field("1.5");
    stepNumbers(&field);
    auto now = [&](const char *text) { ok = ok && check(field.text() == text); };
    key(&field, Qt::Key_Up);
    now("2.5");
    key(&field, Qt::Key_Down, Qt::ShiftModifier);
    now("-7.5");
    key(&field, Qt::Key_Up, Qt::AltModifier);
    now("-7.4");
    field.setText("word");
    key(&field, Qt::Key_Up);
    now("word");
    auto &t = *e.vm.targetFor(e.current);
    if (!t.stage()) {
      double x = t.x;
      key(e.xEdit, Qt::Key_Up);
      ok = ok && check(std::fabs(t.x - std::round(x) - 1) < 1e-9);
      e.xEdit->setModified(false);
      t.x = x;
    }
    auto &w = *e.workspace;
    e.edit("Run test", e.current, [&] {
      auto all = e.target()["blocks"].toObject();
      const char *ops[] = {"event_whenflagclicked", "control_forever", "control_wait"};
      for (int i = 0; i < 3; ++i) {
        Obj extra;
        auto id = QString("run%1").arg(i);
        all[id] = instantiate(*findSpec(ops[i]), id, extra);
        for (auto it = extra.begin(); it != extra.end(); ++it)
          all[it.key()] = *it;
        blocks::placeTop(all, id, {60, 900});
      }
      blocks::attachNext(all, "run0", "run1");
      blocks::attachStmt(all, "run1", "SUBSTACK", "run2");
      e.target()["blocks"] = all;
    });
    auto script = w.scriptOf("run0");
    auto one = w.picture({script}), every = w.picture(w.scripts);
    ok = ok && check(!one.isNull() && one.width() <= every.width() && one.height() <= every.height() && qAlpha(one.pixel(0, 0)) == 0 &&
         qAlpha(one.pixel(one.width() / 3, one.height() / 2)) == 255);
    one.save(shot + "-script.png");
    auto running = [&] { return e.vm.running(e.vm.targetFor(e.current)->sprite.get()); };
    const bool had = addonOn("editor-stepping");
    setAddonOn("editor-stepping", true);
    e.vm.runScript(e.vm.targetFor(e.current), "run0");
    e.tick();
    ok = ok && check(running().contains("run2") && !running().contains("run1") && w.running.contains("run2"));
    w.reveal("run2");
    settle();
    e.grab().save(shot + "-running.png");
    setAddonOn("editor-stepping", false);
    e.tick();
    ok = ok && check(w.running.isEmpty());
    setAddonOn("editor-stepping", had);
    e.vm.stopAll();
    e.vm.step();
    ok = ok && check(running().isEmpty());
    while (e.position > steps)
      e.undo();
    // Two values of a color are on one square.
    ColorPicker picker(&e);
    QColor c;
    QObject::connect(&picker, &ColorPicker::picked, [&](QColor to) { c = to; });
    picker.open(Qt::red, e.mapToGlobal(QPoint(200, 200)));
    settle();
    picker.grab().save(shot + "-square.png");
    QMouseEvent press(QEvent::MouseButtonPress, QPointF(103, 164), picker.mapToGlobal(QPointF(103, 164)), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    if (picker.findChildren<QToolButton *>().size() && QSettings("OctoWarp", "OctoWarp").value("colorSystem", 0).toInt() == 0) {
      QCoreApplication::sendEvent(&picker, &press);
      ok = ok && check(std::abs(c.hsvSaturation() - 128) < 8 && std::abs(c.value() - 128) < 8);
    }
    picker.hide();
    return ok && check(json() == whole);
  }
  // A gamepad that SDL makes up presses keys and moves the mouse.
  static bool gamepad(Editor &e, const QString &shot) {
    e.padTest = true;
    e.playWithPad();
    if (e.pad.connected()) { // a real one
      e.padTest = false;
      return true;
    }
    SDL_VirtualJoystickDesc d;
    SDL_INIT_INTERFACE(&d);
    d.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    d.naxes = SDL_GAMEPAD_AXIS_COUNT;
    d.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    d.name = "Test pad";
    auto id = SDL_AttachVirtualJoystick(&d);
    if (!id) {
      qWarning("No virtual gamepad: gamepads are not tested");
      e.padTest = false;
      return true;
    }
    auto joystick = SDL_OpenJoystick(id);
    // Triggers rest at the lower end.
    SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, SDL_JOYSTICK_AXIS_MIN);
    SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, SDL_JOYSTICK_AXIS_MIN);
    auto play = [&] {
      e.playWithPad();
      QThread::msleep(5);
      e.playWithPad();
    };
    play();
    bool ok = e.pad.connected() && e.padButton->isVisible() && e.pad.name() == "Test pad" && e.padKeys.isEmpty() && !e.padMouse;
    SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_DPAD_LEFT, true);
    play();
    ok = ok && check(e.vm.keyDown("left arrow"));
    SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_DPAD_LEFT, false);
    e.vm.mouse(0, 0, false);
    SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_RIGHTX, SDL_JOYSTICK_AXIS_MAX);
    play();
    ok = ok && check(!e.vm.keyDown("left arrow") && e.vm.mouseX > 0 && e.vm.mouseY == 0 && e.stage->pointer);
    SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_RIGHTX, 0);
    SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, SDL_JOYSTICK_AXIS_MAX);
    play();
    ok = ok && check(e.vm.mouseButtons == 1);
    SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, SDL_JOYSTICK_AXIS_MIN);
    play();
    ok = ok && check(!e.vm.mouseButtons);
    // Other keys are kept in the project, and can be taken back.
    auto own = e.padSettings();
    auto buttons = own["buttons"].toArray();
    buttons[Gamepad::A] = Obj{{"type", "key"}, {"high", "k"}, {"low", QJsonValue::Null}};
    own["buttons"] = buttons;
    e.storePad(own);
    SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_SOUTH, true);
    play();
    ok = ok && check(e.vm.keyDown("k") && e.padSettings() == own);
    QTimer::singleShot(200, &e, [&] {
      if (auto dialog = QApplication::activeModalWidget()) {
        dialog->grab().save(shot + "-gamepad.png");
        static_cast<QDialog *>(dialog)->reject();
      }
    });
    e.padDialog();
    SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_SOUTH, false);
    play();
    ok = ok && check(!e.vm.keyDown("k"));
    e.undo();
    ok = ok && check(e.padSettings() != own);
    SDL_CloseJoystick(joystick);
    SDL_DetachVirtualJoystick(id);
    play();
    ok = ok && check(!e.pad.connected() && !e.padButton->isVisible());
    e.stage->pointer = e.padTest = false;
    e.vm.stopAll();
    return ok;
  }
  // Frame rate and speed: steps come as often as they should, and time passes as fast.
  static bool speeds(Editor &e, const QString &shot) {
    const int steps = e.position;
    e.edit("test", e.current, [&] {
      auto all = e.target()["blocks"].toObject();
      all["fast0"] = Obj{{"opcode", "control_forever"}, {"next", QJsonValue::Null}, {"parent", QJsonValue::Null}, {"inputs", Obj{{"SUBSTACK", Arr{2, "fast1"}}}},
                         {"fields", Obj()}, {"shadow", false}, {"topLevel", true}, {"x", 0}, {"y", 1500}};
      all["fast1"] = Obj{{"opcode", "motion_turnright"}, {"next", QJsonValue::Null}, {"parent", "fast0"}, {"inputs", Obj{{"DEGREES", Arr{1, Arr{4, "0.1"}}}}},
                         {"fields", Obj()}, {"shadow", false}, {"topLevel", false}};
      e.target()["blocks"] = all;
    });
    const double fps = e.vm.opt.fps;
    bool ok = check(e.vm.speed() == 1 && e.speedButton->isVisible() && e.speedButton->text() == "1×");
    struct Try {
      double rate, times;
      int frames;
    };
    for (auto [rate, times, frames] : {Try{30, 1, 0}, {30, 1, 144}, {30, 1, 120}, {60, 1, 30}, {144, 1, 0}, {60, .5, 60}, {30, 8, 60}}) {
      e.vm.stopAll();
      auto t = e.vm.targetFor(e.current);
      const double before = t->dir;
      e.vm.setDirection(*t, 0);
      e.vm.opt.fps = rate;
      e.setFrames(frames);
      e.setSpeed(times);
      e.vm.runScript(t, "fast0");
      const double from = e.vm.now();
      e.pictures = 0;
      e.sinceCount.start();
      QElapsedTimer clock;
      clock.start();
      while (clock.elapsed() < 450) // the counter starts again after 500
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
      const double real = double(clock.nsecsElapsed()) / 1e6, made = t->dir / .1, wanted = rate * times * real / 1000;
      const double seen = e.pictures, hoped = (frames ? qMin<double>(frames, 250) : rate * times) * real / 1000;
      qInfo().noquote() << rate << "steps," << times << "times the speed," << frames << "frames:" << made << "steps of" << wanted << "and" << seen << "pictures of" << hoped;
      // Slow computers may make fewer, but never more. The frames do not change the steps.
      ok = ok && check(made > wanted * .5 && made < wanted * 1.1 + 2);
      ok = ok && check(seen > hoped * .4 && seen < hoped * 1.1 + 2);
      ok = ok && check(std::abs((e.vm.now() - from) / real - times) < times * .1);
      e.vm.setDirection(*t, before);
    }
    ok = ok && check(e.speedButton->text() == "8×");
    e.vm.stopAll();
    // The same with the button at the stage.
    e.speedButton->click();
    QCoreApplication::processEvents();
    auto popup = QApplication::activePopupWidget();
    ok = ok && check(popup);
    if (popup) {
      for (const auto &name : {T("Playback speed") + " 2", T("Frames per second") + " 144"})
        for (auto b : popup->findChildren<QPushButton *>())
          if (b->accessibleName() == name)
            b->click();
      ok = ok && check(e.vm.speed() == 2 && e.frames == 144 && e.vm.opt.fps == 30);
      popup->grab().save(shot + "-speedpopup.png");
      popup->close();
    }
    e.grab().save(shot + "-speed.png");
    e.vm.opt.fps = fps;
    e.setFrames(0);
    e.setSpeed(1);
    while (e.position > steps)
      e.undo();
    return ok;
  }
  // Lines are as wide as in Scratch, and the same with and without the graphics card.
  static bool pens(Editor &e, const QString &shot) {
    auto &vm = e.vm;
    auto t = vm.targetFor(e.current);
    if (!check(t && !t->stage()))
      return false;
    const auto before = t->pen;
    auto draw = [&](bool stamp) {
      vm.penClear();
      t->pen = {};
      t->pen.setColor(Qt::red);
      double y = 150;
      for (double size : {1., 2., 3., 5., 10., 20.}) {
        t->pen.size = size;
        vm.penLine(*t, -200, y, -100, y);
        y -= 25;
      }
      t->pen.size = 6;
      vm.penLine(*t, -80, 150, 40, 20);
      vm.penLine(*t, 100, 100, 100, 100);
      t->pen.setColor(QColor(0, 0, 255, 128));
      vm.penLine(*t, -80, 20, 40, 150);
      if (stamp)
        vm.penStamp(*t);
      t->pen.size = 9;
      vm.penLine(*t, -30, 0, 30, 0); // over the stamp
    };
    auto layer = [&] {
      QImage out(480, 360, QImage::Format_ARGB32_Premultiplied);
      out.fill(Qt::transparent);
      QPainter p(&out);
      vm.drawPen(p, QRectF(0, 0, 480, 360));
      return out;
    };
    auto wide = [](const QImage &img) {
      bool ok = true;
      int middle = 30;
      for (double size : {1., 2., 3., 5., 10., 20.}) {
        double sum = 0;
        for (int y = middle - 12; y < middle + 12; ++y)
          sum += qAlpha(img.pixel(90, y)) / 255.;
        ok = ok && check(std::abs(sum - size) < .05);
        middle += 25;
      }
      // One pixel, right above the position.
      return ok && check(img.pixel(90, 29) == qRgb(255, 0, 0) && !qAlpha(img.pixel(90, 28)) && !qAlpha(img.pixel(90, 30)));
    };
    auto apart = [](const QImage &a, const QImage &b) {
      double sum = 0;
      for (int y = 0; y < 360; ++y)
        for (int x = 0; x < 480; ++x)
          sum += std::abs(qAlpha(a.pixel(x, y)) - qAlpha(b.pixel(x, y))) + std::abs(qRed(a.pixel(x, y)) - qRed(b.pixel(x, y))) + std::abs(qBlue(a.pixel(x, y)) - qBlue(b.pixel(x, y)));
      return sum / (480. * 360);
    };
    const bool fine = vm.finePen, hq = vm.opt.hqPen;
    vm.finePen = vm.opt.hqPen = false;
    vm.setPenScale(1);
    std::vector<QImage> without;
    for (double scale : {2., 1.}) { // as on a large screen, and as in Scratch
      vm.setPenScale(scale);
      draw(false);
      without.push_back(layer());
    }
    bool ok = wide(without[1]);
    draw(true);
    auto plain = layer();
    plain.save(shot + "-pen.png");
    e.stage->useGpu(true, true);
    for (int i = 0; i < 20; ++i) {
      QCoreApplication::processEvents();
      QThread::msleep(10);
    }
    if (vm.penCard) {
      ok = ok && check(apart(plain, layer()) < .01); // it took over what was there
      std::vector<double> differences;
      QImage drawn;
      for (double scale : {2., 1.}) {
        vm.setPenScale(scale);
        draw(false);
        drawn = layer();
        differences.push_back(apart(without[differences.size()], drawn));
      }
      ok = ok && wide(drawn);
      draw(true);
      drawn = layer();
      drawn.save(shot + "-pencard.png");
      differences.push_back(apart(plain, drawn));
      qInfo() << "Pen with" << e.stage->card() << "differences" << differences;
      // The edges of costumes are smoothed in another way.
      ok = ok && check(differences[0] < .1 && differences[1] < .1 && differences[2] < 3);
      ok = ok && check(vm.touchingColor(*t, qRgb(255, 0, 0)) == [&] {
        e.stage->useGpu(false); // and the processor takes it back
        return vm.touchingColor(*t, qRgb(255, 0, 0));
      }());
      ok = ok && check(!vm.penCard && apart(drawn, layer()) < .01);
    }
    e.stage->useGpu(false);
    vm.penClear();
    vm.finePen = fine;
    vm.opt.hqPen = hq;
    t->pen = before;
    return ok;
  }
  static bool filming(Editor &e, const QString &shot) {
    // The graphics card, where there is one, films the same as the processor.
    auto plain = e.stage->picture({480, 360});
    e.stage->useGpu(true, true);
    for (int i = 0; i < 20; ++i) {
      QCoreApplication::processEvents();
      QThread::msleep(10);
    }
    auto drawn = e.stage->picture({480, 360});
    double apart = 0;
    for (int y = 0; y < 360; ++y)
      for (int x = 0; x < 480; ++x)
        apart += std::abs(qGray(plain.pixel(x, y)) - qGray(drawn.pixel(x, y))) / (480. * 360);
    if (auto card = e.stage->card(); !card.isEmpty()) {
      QElapsedTimer clock;
      clock.start();
      for (int i = 0; i < 20; ++i)
        e.stage->picture({960, 720});
      qInfo().noquote() << "Filming with" << card << clock.elapsed() / 20. << "ms, difference" << apart;
    }
    if (apart > 3)
      return false;
    e.startVideo();
    if (!e.video)
      return false;
    auto tone = std::make_shared<Clip>();
    tone->rate = 48000;
    for (int i = 0; i < 48000; ++i)
      tone->data.push_back(float(.4 * std::sin(i / 17.)));
    e.vm.mixer.play(tone, &e);
    QElapsedTimer clock;
    clock.start();
    while (clock.elapsed() < 1500)
      QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    bool shown = e.videoButton->isVisible() && e.videoButton->text() == "0:01";
    e.grab().save(shot + "-filming.png");
    e.stage->picture({960, 720}).save(shot + "-picture.png");
    if (!e.stopVideo())
      return false;
    QFile::remove(shot + ".webm");
    bool kept = QFile::copy(e.videoFile->fileName(), shot + ".webm");
    e.videoFile.reset();
    e.stage->useGpu(false);
    return shown && kept && e.videoButton->text().isEmpty();
  }
  // The program can end while the costumes are still in their window.
  static bool closing(Editor &e) {
    e.moveCostumes(true);
    QCoreApplication::processEvents();
    bool shown = e.artWindow && e.artWindow->isVisible();
    e.close();
    QCoreApplication::processEvents();
    return shown && e.artWindow && !e.artWindow->isVisible();
  }
  static bool costumeWindow(Editor &e, const QString &shot) {
    auto drawn = [&](int i) { return e.target()["costumes"].toArray()[i].toObject(); };
    const auto before = e.target()["costumes"].toArray();
    if (before.isEmpty())
      return true;
    int live = e.vm.targetFor(e.current)->costume, last = int(before.size());
    e.addCostume(drawn(0));
    e.costumeIndex[e.current] = 0; // left over from before
    e.moveCostumes(true);
    QCoreApplication::processEvents();
    if (!e.artWindow || e.paint->window() != e.artWindow || e.tab != 0 || e.costumes->selected != last)
      return false;
    // Scripts switch costumes without changing what is being drawn.
    e.vm.setCostumeIndex(*e.vm.targetFor(e.current), 0);
    e.applyTheme();
    QCoreApplication::processEvents();
    if (e.paint->window() != e.artWindow || e.costumes->selected != last)
      return false;
    emit e.paint->edited(QByteArray(emptyDrawing), "svg", {0, 0}, 1);
    if (drawn(0) != before[0].toObject() || assetKey(drawn(last)) == assetKey(drawn(0)) || e.costumes->selected != last)
      return false;
    e.undo();
    if (assetKey(drawn(last)) != assetKey(drawn(0)) || e.costumes->selected != last)
      return false;
    e.artWindow->grab().save(shot + "-window.png");
    e.setTab(1);
    e.grab().save(shot + "-away.png");
    e.artWindow->close();
    QCoreApplication::processEvents();
    QCoreApplication::processEvents();
    if (e.artWindow || e.paint->window() != &e || e.tab != 1)
      return false;
    e.grab().save(shot + "-back.png");
    e.undo();
    e.vm.setCostumeIndex(*e.vm.targetFor(e.current), live);
    e.setTab(0);
    e.vm.flush(e.project);
    return e.target()["costumes"].toArray() == before;
  }
};
// The names Scratch knows show the fonts that come with the program.
static bool scratchFontsWork() {
  VecItem i;
  for (auto [name, family] : {std::pair{"Sans Serif", "OctoWarp Sans"}, {"Serif", "Source Serif Pro"}, {"Handwriting", "Handlee"}, {"Marker", "Knewave"},
                              {"Curly", "Griffy"}, {"Pixel", "Grand9K Pixel"}, {"Scratch", "Scratch Savers"}}) {
    i.family = name;
    if (!SelfTest::check(QFontInfo(i.font()).family() == family))
      return false;
  }
  // Without bold letters of its own, a font gets thicker ones of the same width.
  auto art = VecDoc::parse("<svg xmlns='http://www.w3.org/2000/svg'><g font-family='Sans Serif'><text>I</text><text font-weight='bolder'>I</text>"
                           "<text font-weight='900'>I</text></g></svg>", {});
  if (!SelfTest::check(art.items.size() == 3 && art.items[1].weight == 700 && art.items[2].weight == 900))
    return false;
  auto wide = [&](int k) { return art.items[k].textPath().boundingRect().width(); };
  if (!SelfTest::check(wide(1) > wide(0) * 1.05 && art.items[1].advance("I") == art.items[0].advance("I")))
    return false;
  // A font from a file is not mistaken for another one with the same name.
  QFile file(":/fonts/Handlee.ttf");
  if (!SelfTest::check(file.open(QFile::ReadOnly)))
    return false;
  auto added = addFontData(file.readAll());
  bool fine = added.title == "Handlee" && added.family.startsWith("OctoWarp ") && QFontInfo(QFont(added.family)).family() == added.family;
  QFontDatabase::removeApplicationFont(added.id);
  return SelfTest::check(fine);
}
static int selfTest(Editor &e, const QStringList &args, QApplication &app) {
  if (!SelfTest::check(suggestedFileName("모양 12:30.svg") == "모양 12_30.svg" &&
                       suggestedFileName("<>:\"/\\|?*\n.svg") == "__________.svg" &&
                       suggestedFileName("Con.svg") == "_Con.svg" && suggestedFileName("a. ") == "a__" &&
                       suggestedFileName("그림 1.2.svg") == "그림 1.2.svg"))
    return 1;
  if (!scratchFontsWork())
    return 24;
  e.load(args[2] == "demo" ? Project::demo() : Project::open(args[2]), "Test");
  e.show();
  app.processEvents();
  e.grab().save(args[4]);
  // Monitors save their live values, so take those over before comparing.
  e.vm.flush(e.project);
  auto original = e.project.json();
  e.edit("Add block", e.current, [&] {
    auto &t = e.project.targets[e.project.indexOf(e.current)];
    auto all = t["blocks"].toObject();
    Obj extra;
    auto id = newId();
    all[id] = instantiate(*findSpec("motion_movesteps"), id, extra);
    blocks::placeTop(all, id, {300, 300});
    t["blocks"] = all;
  });
  auto changed = e.project.json();
  if (changed == original)
    return 2;
  e.undo();
  if (e.project.json() != original)
    return 3;
  e.redo();
  if (e.project.json() != changed)
    return 4;
  e.undo();
  if (!SelfTest::costumeWindow(e, args[4]))
    return 6;
  if (!SelfTest::stageSize(e, args[4]))
    return 10;
  if (!SelfTest::folding(e, args[4]))
    return 16;
  if (!SelfTest::arranging(e, args[4]))
    return 17;
  if (!SelfTest::upgrade())
    return 21;
  if (!SelfTest::updating())
    return 25;
  if (!SelfTest::helpers(e, args[4]))
    return 18;
  if (!SelfTest::gamepad(e, args[4]))
    return 19;
  if (!SelfTest::speeds(e, args[4]))
    return 22;
  if (!SelfTest::pens(e, args[4]))
    return 23;
  if (!SelfTest::filming(e, args[4]))
    return 20;
  if (!SelfTest::importing(e))
    return 8;
  if (!SelfTest::recording(e, args[4]))
    return 9;
  e.saveTo(args[3]);
  if (args[2] == "demo") {
    e.vm.greenFlag();
    e.vm.step();
    if (std::fabs(e.vm.targetFor(e.current)->x - 30) > 1e-9)
      return 5;
  }
  return SelfTest::closing(e) ? 0 : 7;
}
#ifdef Q_OS_WIN
extern "C" __declspec(dllimport) int __stdcall GetSystemMetrics(int);
#endif
// The scale cannot change once the program has started, so the screen is measured before.
static QSize screenSize(int argc, char **argv) {
#ifdef Q_OS_WIN
  Q_UNUSED(argc)
  Q_UNUSED(argv)
  return {GetSystemMetrics(0), GetSystemMetrics(1)};
#else
  // Another process looks. An application object in this one would close the
  // line to the desktop when it goes, and file dialogs would wait forever.
  int ends[2], size[2] = {0, 0};
  if (pipe(ends))
    return {};
  auto child = fork();
  if (!child) {
    qputenv("QT_QPA_PLATFORMTHEME", "generic");
    std::vector<char *> copy(argv, argv + argc + 1);
    QGuiApplication probe(argc, copy.data());
    if (auto s = probe.primaryScreen()) {
      size[0] = s->size().width();
      size[1] = s->size().height();
    }
    _exit(write(ends[1], size, sizeof size) != sizeof size);
  }
  close(ends[1]);
  pollfd answer{ends[0], POLLIN, 0};
  bool ok = child > 0 && poll(&answer, 1, 4000) > 0 && read(ends[0], size, sizeof size) == sizeof size;
  close(ends[0]);
  if (child > 0) {
    if (!ok)
      kill(child, SIGKILL);
    waitpid(child, nullptr, 0);
  }
  return ok ? QSize(size[0], size[1]) : QSize();
#endif
}
int main(int argc, char **argv) {
#ifdef Q_OS_LINUX
  // Files are picked in the desktop's own window, as in other apps.
  bool portal = !qEnvironmentVariableIsSet("QT_QPA_PLATFORMTHEME");
  if (portal)
    qputenv("QT_QPA_PLATFORMTHEME", "xdgdesktopportal");
#endif
  // Everything grows with the chosen size of the interface.
  if (!qEnvironmentVariableIsSet("QT_SCALE_FACTOR") && !(argc > 1 && QByteArray(argv[1]).startsWith("--")))
  {
    double chosen = QSettings("OctoWarp", "OctoWarp").value("interfaceSize", 0).toDouble() / 100;
    qputenv("QT_SCALE_FACTOR", QByteArray::number(chosen > 0 ? qBound(.75, chosen, 3.) : fittingScale(screenSize(argc, argv))));
  }
  QApplication app(argc, argv);
  qunsetenv("QT_SCALE_FACTOR"); // not for the programs it starts
#ifdef Q_OS_LINUX
  if (portal)
    qunsetenv("QT_QPA_PLATFORMTHEME");
#endif
  if (argc > 1 && QByteArray(argv[1]).startsWith("--")) // tests leave the user's settings alone
    QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, QDir::tempPath() + "/octowarp-test");
  setWheelSpeed(1);
  app.setApplicationName("OctoWarp");
  app.setStyle("Fusion");
  loadScratchFonts();
  app.setWindowIcon(icon("logo", {}, 64));
  StandardTexts texts;
  app.installTranslator(&texts);
  auto args = app.arguments();
  auto mode = args.value(1);
  try {
    if (mode == "--run" && argc >= 3)
      return run(args[2], args.value(3, "300").toInt());
    auto openAny = [](const QString &path) { return isProjectFolder(path) ? openFolder(path) : Project::open(path); };
    auto saveAny = [](const Project &p, const QString &path) {
      path.endsWith(".sb3", Qt::CaseInsensitive) ? p.save(path) : saveFolder(p, path);
    };
    if (mode == "--convert" && argc == 4) { // between an archive and a folder
      saveAny(openAny(args[2]), args[3]);
      return 0;
    }
    if (mode == "--merge" && argc == 6) { // base, mine, theirs, result
      QVector<MergeConflict> conflicts;
      saveAny(mergeProjects(openAny(args[2]), openAny(args[3]), openAny(args[4]), {}, conflicts), args[5]);
      QTextStream out(stdout);
      for (auto &c : conflicts)
        out << "conflict " << c.sprite << " " << c.kind << " " << QString(c.name).remove('\n') << Qt::endl;
      return conflicts.isEmpty() ? 0 : 2;
    }
    if (mode == "--bench" && argc == 3) {
      auto p = Project::open(args[2]);
      QTextStream out(stdout);
      out << "project.json bytes " << p.bytes << " read+parse us " << p.micros << Qt::endl;
      QElapsedTimer clock;
      clock.start();
      Editor e(true);
      e.load(p, "Benchmark");
      e.show();
      app.processEvents();
      out << "additional UI ms " << clock.elapsed() << Qt::endl;
      if (qEnvironmentVariableIsSet("OCTOWARP_COMPARE_EAGER"))
        out << "eager read+parse us " << p.micros + readEverything(args[2]) << Qt::endl;
      return 0;
    }
    if (mode == "--test-recovery" && argc == 3)
      return SelfTest::recovery(args[2]);
    if (mode == "--test" && argc == 5) {
      if (!qEnvironmentVariableIsSet("SDL_AUDIO_DRIVER"))
        qputenv("SDL_AUDIO_DRIVER", "dummy"); // nobody wants to hear the tests
      Editor e(true);
      return selfTest(e, args, app);
    }
    Editor e;
    e.show();
    if (argc > 1 && !mode.startsWith("--"))
      isWebAddress(args[1]) ? e.openUrl(args[1]) : e.openFile(args[1]);
    QTimer::singleShot(0, &e, &Editor::offerRecovery);
    QTimer::singleShot(3000, &e, [&e] { e.lookForUpdate(false); });
    return app.exec();
  } catch (QString error) {
    qCritical().noquote() << error;
    return 1;
  }
}
