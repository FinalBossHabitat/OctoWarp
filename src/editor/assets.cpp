#include "editor/editor.h"
#include "editor/download.h"
#include "base/addons.h"
#include <QBuffer>
#include <cmath>

static const Korean texts{
    {"Add files", "파일 추가"},
    {"Replace with a file", "파일로 바꾸기"},
    {"replace with a file", "파일로 바꾸기"},
    {"Replace costume", "모양 바꾸기"},
    {"Replace sound", "소리 바꾸기"},
    {"Delete the sprite \"%1\"?", "\"%1\" 스프라이트를 삭제할까요?"},
};

// ---------------------------------------------------------------- targets

void Editor::addSprite(Obj t) {
  t["name"] = project.uniqueName(t["name"].toString());
  int top = 0;
  for (auto &o : project.targets)
    top = qMax(top, o["layerOrder"].toInt());
  t["layerOrder"] = top + 1;
  edit(T("Add sprite"), 0, [&] {
    project.append(t);
  });
  selectTarget(project.uids.last());
}
void Editor::removeTarget(int i) {
  if (i < 1 || i >= project.targets.size())
    return;
  edit(T("Delete sprite"), 0, [&] {
    project.targets.remove(i);
    project.uids.remove(i);
    if (project.indexOf(current) < 0)
      current = project.uids[qMin(i, int(project.uids.size()) - 1)];
  });
}
void Editor::askRemoveTarget(int i) {
  if (i < 1 || i >= project.targets.size())
    return;
  if (addonOn("remove-sprite-confirm") &&
      QMessageBox::question(this, T("Delete sprite"), T("Delete the sprite \"%1\"?").arg(project.targets[i]["name"].toString().section("//", -1))) !=
          QMessageBox::Yes)
    return;
  removeTarget(i);
}
void Editor::duplicateTarget(int i) {
  auto t = project.targets.value(i);
  t["x"] = t["x"].toDouble() + QRandomGenerator::global()->bounded(20, 60);
  t["y"] = t["y"].toDouble() - QRandomGenerator::global()->bounded(20, 60);
  addSprite(t);
}
void Editor::addCostume(Obj c, int uid) {
  uid = uid ? uid : current;
  edit(T("Add costume"), uid, [&] {
    auto &t = project.targets[project.indexOf(uid)];
    auto a = t["costumes"].toArray();
    QStringList names;
    for (auto v : a)
      names << v.toObject()["name"].toString();
    c["name"] = uniqueIn(names, c["name"].toString());
    a << c;
    t["costumes"] = a;
    t["currentCostume"] = int(a.size()) - 1;
    costumeIndex[uid] = int(a.size()) - 1;
  });
}
void Editor::addSound(Obj s, int uid) {
  uid = uid ? uid : current;
  edit(T("Add sound"), uid, [&] {
    auto &t = project.targets[project.indexOf(uid)];
    auto a = t["sounds"].toArray();
    QStringList names;
    for (auto v : a)
      names << v.toObject()["name"].toString();
    s["name"] = uniqueIn(names, s["name"].toString());
    a << s;
    t["sounds"] = a;
    soundIndex[uid] = int(a.size()) - 1;
  });
}
void Editor::removeAsset(bool art, int i) {
  const char *key = art ? "costumes" : "sounds";
  auto a = target()[QLatin1String(key)].toArray();
  if (i < 0 || i >= a.size() || (art && a.size() < 2))
    return;
  edit(art ? T("Delete costume") : T("Delete sound"), current, [&] {
    a.removeAt(i);
    target()[QLatin1String(key)] = a;
    auto after = [&](int at) { return qBound(0, i < at ? at - 1 : at, qMax(0, int(a.size()) - 1)); };
    if (art) {
      target()["currentCostume"] = after(target()["currentCostume"].toInt());
      costumeIndex[current] = after(costumes->selected);
    } else
      soundIndex[current] = after(soundIndex[current]);
  });
}
void Editor::duplicateAsset(bool art, int i) {
  auto o = target()[art ? "costumes" : "sounds"].toArray().at(i).toObject();
  art ? addCostume(o) : addSound(o);
}
void Editor::exportAsset(bool art, int i) {
  auto o = target()[art ? "costumes" : "sounds"].toArray().at(i).toObject();
  auto ext = o["dataFormat"].toString();
  auto path = QFileDialog::getSaveFileName(front(), T("Export"), suggestedFileName(o["name"].toString() + "." + ext), "*." + ext);
  if (path.isEmpty())
    return;
  try {
    auto data = project.assets->get(assetKey(o));
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size() || !f.commit())
      throw f.errorString();
  } catch (QString error) {
    warn(T("Could not export the file"), error);
  }
}

// ---------------------------------------------------------------- files

int Editor::choose(const QString &title, const QVector<TileList::Tile> &tiles) {
  Modal m(this, title, {720, 560});
  auto search = new QLineEdit;
  search->setPlaceholderText(T("Search"));
  search->setAccessibleName(T("Search"));
  m.body->addWidget(search);
  auto scroll = new QScrollArea;
  scroll->setWidgetResizable(true);
  auto list = new TileList({120, 116});
  list->canRemove = list->canMove = false;
  scroll->setWidget(list);
  list->setAutoFillBackground(false);
  scroll->viewport()->setAutoFillBackground(false);
  m.body->addWidget(scroll, 1);
  QVector<int> shown;
  auto filter = [&] {
    QVector<TileList::Tile> some;
    shown.clear();
    for (int i = 0; i < tiles.size(); ++i)
      if (tiles[i].name.contains(search->text().trimmed(), Qt::CaseInsensitive)) {
        some << tiles[i];
        shown << i;
      }
    list->setTiles(some);
  };
  filter();
  connect(search, &QLineEdit::textChanged, &m, filter);
  int result = -1;
  connect(list, &TileList::picked, &m, [&](int i) {
    result = shown[i];
    m.accept();
  });
  m.exec();
  return result;
}
// Photos know which way is up; the picture itself is often stored lying down.
static QImage readPicture(const QByteArray &data, bool *turned = nullptr) {
  QBuffer in;
  in.setData(data);
  in.open(QIODevice::ReadOnly);
  QImageReader r(&in);
  r.setAllocationLimit(1024);
  r.setAutoTransform(true);
  if (turned)
    *turned = r.transformation() != QImageIOHandler::TransformationNone;
  return r.read();
}
static const char *pictureFiles = "Images (*.svg *.png *.jpg *.jpeg *.webp *.bmp *.gif)";
static const char *soundFiles = "Sounds (*.wav *.mp3 *.ogg *.flac)";
static bool isCostume(const Obj &asset) { return asset.contains("rotationCenterX"); }
static QByteArray readFile(const QString &path) {
  QFile f(path);
  if (!f.open(QIODevice::ReadOnly))
    throw f.errorString();
  if (f.size() > 256 * 1024 * 1024)
    throw QString(T("The file is too large."));
  return f.readAll();
}
void Editor::uploadSprite() {
  auto paths = QFileDialog::getOpenFileNames(this, T("Upload Sprite"), {}, T("Sprites and images (*.sprite3 *.svg *.png *.jpg *.jpeg *.bmp *.gif)"));
  together(T("Add files"), [&] {
    for (auto &p : paths) {
      if (p.endsWith(".sprite3", Qt::CaseInsensitive)) {
        importFile(p);
        continue;
      }
      try {
        auto t = makeTarget(false, QFileInfo(p).completeBaseName());
        t["costumes"] = Arr{readAsset(p)};
        addSprite(t);
      } catch (QString error) {
        warn(T("Could not add %1").arg(QFileInfo(p).fileName()), error);
      }
    }
  });
}
void Editor::uploadCostume(bool backdrop) {
  auto paths = QFileDialog::getOpenFileNames(front(), backdrop ? T("Upload Backdrop") : T("Upload Costume"), {}, T(pictureFiles));
  if (backdrop && !paths.isEmpty())
    selectTarget(project.uids[0]);
  importFiles(paths);
}
void Editor::uploadSound() {
  importFiles(QFileDialog::getOpenFileNames(this, T("Upload Sound"), {}, T(soundFiles)));
}
void Editor::recordNew() {
  bool was = vm.isPaused();
  auto clip = recordSound(this, vm.mixer, [&](bool on) { vm.setPaused(on || was); });
  if (clip)
    addSound(soundOf(T("recording1"), *clip));
}
void Editor::importFiles(const QStringList &paths) {
  together(T("Add files"), [&] {
    for (auto &p : paths)
      importFile(p);
  });
}
bool Editor::importFile(const QString &path) {
  try {
    if (path.endsWith(".sprite3", Qt::CaseInsensitive)) {
      addSprite(project.importSprite(readFile(path)));
      return true;
    }
    auto made = readAsset(path);
    isCostume(made) ? addCostume(made) : addSound(made);
    return true;
  } catch (QString error) {
    warn(T("Could not add %1").arg(QFileInfo(path).fileName()), error);
    return false;
  }
}
Obj Editor::readAsset(const QString &path) {
  auto base = QFileInfo(path).completeBaseName();
  auto ext = QFileInfo(path).suffix().toLower();
  auto data = readFile(path);
  if (ext == "svg") {
    if (!QSvgRenderer(readySvg(data)).isValid())
      throw QString(T("This is not a valid SVG image."));
    return makeCostume(*project.assets, base, data, "svg");
  }
  if (QStringList{"png", "jpg", "jpeg", "bmp", "gif", "webp"}.contains(ext)) {
    auto img = readPicture(data);
    if (img.isNull())
      throw QString(T("This image could not be read."));
    // Bitmaps are stored at two pixels per unit and fit the stage.
    QSize most(vm.opt.width * 2, vm.opt.height * 2);
    if (img.width() > most.width() || img.height() > most.height())
      img = img.scaled(most, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    return makeCostume(*project.assets, base, pngOf(img), "png", -1, -1, 2);
  }
  if (QStringList{"wav", "mp3", "ogg", "flac"}.contains(ext)) {
    auto clip = decodeAudio(data);
    if (!clip)
      throw QString(T("This sound could not be read."));
    // Scratch reads WAV and MP3 only.
    bool keep = ext == "wav" || ext == "mp3";
    return keep ? makeSound(*project.assets, base, data, ext, clip->rate, int(clip->frames())) : soundOf(base, *clip);
  }
  throw QString(T("This kind of file is not supported."));
}
void Editor::replaceAsset(bool art, int i) {
  auto path = QFileDialog::getOpenFileName(front(), T("Replace with a file"), {}, art ? T(pictureFiles) : T(soundFiles));
  if (!path.isEmpty())
    replaceWith(art, i, path);
}
// Another picture or sound under the same name, so that scripts still find it.
void Editor::replaceWith(bool art, int i, const QString &path) {
  if (art)
    paint->finish();
  try {
    auto made = readAsset(path);
    if (isCostume(made) != art)
      throw QString(T("This kind of file is not supported."));
    const char *key = art ? "costumes" : "sounds";
    auto old = target()[QLatin1String(key)].toArray().at(i).toObject();
    if (old.isEmpty())
      return;
    made["name"] = old["name"];
    if (art) {
      // The sprite keeps turning around the same part of the picture.
      auto was = pictureBox(old), now = pictureBox(made);
      if (was.width() > 4 && was.height() > 4) {
        auto off = QPointF(old["rotationCenterX"].toDouble(), old["rotationCenterY"].toDouble()) - was.center();
        made["rotationCenterX"] = made["rotationCenterX"].toDouble() + off.x() / was.width() * now.width();
        made["rotationCenterY"] = made["rotationCenterY"].toDouble() + off.y() / was.height() * now.height();
      }
      paintSignature.clear(); // nothing stays selected, and the view fits
    }
    edit(art ? T("Replace costume") : T("Replace sound"), current, [&] {
      auto list = target()[QLatin1String(key)].toArray();
      if (i < list.size())
        list[i] = made;
      target()[QLatin1String(key)] = list;
    });
  } catch (QString error) {
    warn(T("Could not add %1").arg(QFileInfo(path).fileName()), error);
  }
}
// In the units of the rotation center.
QRectF Editor::pictureBox(const Obj &costume) {
  try {
    auto data = project.assets->get(assetKey(costume));
    return costume["dataFormat"] == "svg" ? svgBox(data, QSvgRenderer(readySvg(data))) : QRectF(QPointF(), QSizeF(QImage::fromData(data).size()));
  } catch (const QString &) {
    return {}; // the file is missing
  }
}
void Editor::paintNew(bool backdrop) {
  if (backdrop)
    selectTarget(project.uids[0]);
  addCostume(makeCostume(*project.assets, onStage() ? "backdrop1" : "costume1",
                         emptyDrawing, "svg", 0, 0));
  showCostumes();
}
Obj Editor::soundOf(const QString &name, const Clip &clip) {
  if (addonOn("mp3-sounds"))
    if (auto data = encodeMp3(clip); !data.isEmpty())
      if (auto back = decodeAudio(data); back && std::llabs(back->frames() - clip.frames()) < 4096)
        return makeSound(*project.assets, name, data, "mp3", back->rate, int(back->frames()));
  return makeSound(*project.assets, name, encodeWav(clip), "wav", clip.rate, int(clip.frames()));
}
void Editor::uploadHd(bool backdrop) {
  auto paths = QFileDialog::getOpenFileNames(front(), T("HD Upload"), {}, T("Images (*.png *.jpg *.jpeg *.webp *.bmp *.gif)"));
  if (backdrop && !paths.isEmpty())
    selectTarget(project.uids[0]);
  together(T("Add files"), [&] {
    for (auto &p : paths)
      addPicture(p);
  });
}
// Keeps every pixel of the file by placing it in a vector costume.
void Editor::addPicture(const QString &path) {
  try {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
      throw f.errorString();
    if (f.size() > 64 * 1024 * 1024)
      throw QString(T("The file is too large."));
    auto data = f.readAll();
    bool turned = false;
    auto img = readPicture(data, &turned);
    if (img.isNull())
      throw QString(T("This image could not be read."));
    auto type = QMimeDatabase().mimeTypeForData(data).name();
    if (turned || !QStringList{"image/png", "image/jpeg", "image/gif", "image/webp", "image/bmp"}.contains(type)) {
      bool photo = type == "image/jpeg";
      data.clear();
      QBuffer out(&data);
      out.open(QIODevice::WriteOnly);
      img.save(&out, photo ? "JPEG" : "PNG", photo ? 95 : -1);
      type = photo ? "image/jpeg" : "image/png";
    }
    QSizeF size = img.size(), stage(vm.opt.width, vm.opt.height);
    auto fitting = addonValue("better-img-uploads", "fitting").toString();
    if (fitting != "original")
      size.scale(stage, fitting == "fill" ? Qt::KeepAspectRatioByExpanding : Qt::KeepAspectRatio);
    auto svg = QString("<svg version=\"1.1\" xmlns=\"http://www.w3.org/2000/svg\" xmlns:xlink=\"http://www.w3.org/1999/xlink\" viewBox=\"0 0 %1 %2\" "
                       "width=\"%1\" height=\"%2\"><g><image width=\"%1\" height=\"%2\" xlink:href=\"data:%3;base64,")
                   .arg(size.width()).arg(size.height()).arg(type).toUtf8() +
               data.toBase64() + "\"/></g></svg>";
    addCostume(makeCostume(*project.assets, QFileInfo(path).completeBaseName(), svg, "svg", size.width() / 2, size.height() / 2));
  } catch (QString error) {
    warn(T("Could not add %1").arg(QFileInfo(path).fileName()), error);
  }
}

// ---------------------------------------------------------------- renaming

// Menus and fields refer to sprites, costumes and sounds by name.
static void renameUses(Obj &t, const QStringList &sources, const QString &from, const QString &to) {
  eachBlock(t, [&](Obj &b) {
    auto op = b["opcode"].toString();
    QStringList fields;
    if (auto m = findMenu(op); m && sources.contains(m->options))
      fields << m->field;
    if (auto s = findSpec(op))
      for (auto &p : s->parts)
        if (p.kind == Part::Field && sources.contains(p.options))
          fields << p.name;
    bool any = false;
    auto f = b["fields"].toObject();
    for (auto &k : fields)
      if (auto a = f[k].toArray(); a.at(0) == from) {
        a[0] = to;
        f[k] = a;
        any = true;
      }
    if (any)
      b["fields"] = f;
    return any;
  });
}
void Editor::renameSprite(int i, const QString &wanted) {
  if (i < 1 || i >= project.targets.size() || wanted.trimmed().isEmpty() || project.targets[i]["name"] == wanted)
    return;
  edit(T("Rename sprite"), 0, [&] {
    auto old = project.targets[i]["name"].toString();
    project.targets[i]["name"] = QString();
    auto name = project.uniqueName(wanted);
    project.targets[i]["name"] = name;
    for (auto &t : project.targets)
      renameUses(t, {"$goto", "$towards", "$touching", "$clones", "$distance", "$objects"}, old, name);
    for (auto &m : vm.monitors)
      if (m.json["spriteName"] == old)
        m.json["spriteName"] = name;
  });
}
void Editor::renameAsset(const char *key, int i, const QString &wanted) {
  auto all = target()[QLatin1String(key)].toArray();
  auto o = all.at(i).toObject();
  auto old = o["name"].toString();
  if (o.isEmpty() || wanted.trimmed().isEmpty() || wanted == old)
    return;
  bool art = key == QLatin1String("costumes");
  edit(art ? T("Rename costume") : T("Rename sound"), 0, [&] {
    QStringList taken;
    for (int k = 0; k < all.size(); ++k)
      if (k != i)
        taken << all[k].toObject()["name"].toString();
    o["name"] = uniqueIn(taken, wanted);
    all[i] = o;
    target()[QLatin1String(key)] = all;
    auto name = o["name"].toString();
    if (art && onStage())
      for (auto &t : project.targets)
        renameUses(t, {"$backdrops", "$backdropnames"}, old, name);
    else
      renameUses(target(), {art ? "$costumes" : "$sounds"}, old, name);
  });
}
void Editor::folderMenu(QMenu &menu, TileList *list, const QString &name, const std::function<void(QString)> &rename) {
  if (!addonOn("folders"))
    return;
  auto sub = menu.addMenu(T("folder"));
  auto now = name.section("//", 0, -2), base = name.section("//", -1);
  sub->addAction(T("New folder..."), this, [this, base, rename] {
    bool ok = false;
    auto f = askText(front(), T("New Folder"), T("Folder name:"), {}, &ok).trimmed();
    if (ok && !f.isEmpty())
      rename(f + "//" + base);
  });
  for (auto &f : list->folderNames())
    if (f != now)
      sub->addAction(f, this, [f, base, rename] { rename(f + "//" + base); });
  if (!now.isEmpty())
    sub->addAction(T("Remove from folder"), this, [base, rename] { rename(base); });
}
