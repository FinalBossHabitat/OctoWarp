#include "editor/editor.h"
#include <QtConcurrent>
#include "base/addons.h"

// ---------------------------------------------------------------- backpack

QString Editor::dataDir(const QString &name) const {
  auto dir = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/OctoWarp/" + name;
  QDir().mkpath(dir);
  return dir;
}
void Editor::loadBackpack() {
  QFile f(dataDir("") + "backpack.json");
  if (!headless && f.open(QIODevice::ReadOnly))
    backpack = QJsonDocument::fromJson(f.readAll()).array();
}
static QPixmap svgTile(const QByteArray &svg, QSize size) {
  QPixmap pm(size * 2);
  pm.fill(Qt::transparent);
  QPainter p(&pm);
  p.setRenderHint(QPainter::Antialiasing);
  SvgArt::load(svg).render(p, pm.rect());
  p.end();
  pm.setDevicePixelRatio(2);
  return pm;
}
void Editor::refreshBackpack() {
  QVector<TileList::Tile> tiles;
  for (auto v : backpack) {
    auto o = v.toObject();
    auto type = o["type"].toString();
    QPixmap art = icon(type == "script" ? "code" : type == "sound" ? "sound" : type == "sprite" ? "sprite" : "brush", theme().accent).pixmap(44, 44);
    if (type == "script") {
      auto part = o["blocks"].toObject();
      if (auto s = ScriptView::build(part, blocks::rootOf(part)); s && !s->bounds.isEmpty()) {
        QImage img((s->bounds.size() * 1.0).toSize() + QSize(8, 8), QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing);
        p.translate(QPointF(4, 4) - s->pos - s->bounds.topLeft());
        s->paint(p);
        p.end();
        art = QPixmap::fromImage(img);
      }
    } else if (type == "costume" && o["asset"].toObject()["dataFormat"] == "svg")
      art = svgTile(QByteArray::fromBase64(o["data"].toString().toLatin1()), {64, 50});
    else if (type == "costume")
      art.loadFromData(QByteArray::fromBase64(o["data"].toString().toLatin1()));
    tiles << TileList::Tile{o["name"].toString(), type, art};
  }
  pack->setTiles(tiles, tiles.isEmpty() ? -1 : qBound(-1, pack->selected, int(tiles.size()) - 1));
}
void Editor::saveBackpack() {
  refreshBackpack();
  if (headless)
    return;
  QSaveFile f(dataDir("") + "backpack.json");
  if (f.open(QIODevice::WriteOnly)) {
    f.write(QJsonDocument(backpack).toJson(QJsonDocument::Compact));
    f.commit();
  }
}
void Editor::addToBackpack(Obj item) {
  if (item.isEmpty())
    return;
  backpack.prepend(item);
  saveBackpack();
}
Obj Editor::packAsset(const Obj &a, const QString &type) {
  try {
    return {{"type", type}, {"name", a["name"]}, {"asset", a},
            {"data", QString::fromLatin1(project.assets->get(assetKey(a)).toBase64())}};
  } catch (QString error) {
    warn(T("Could not add to the backpack"), error);
    return {};
  }
}
void Editor::useBackpack(int i, QPoint global) {
  auto o = backpack.at(i).toObject();
  auto type = o["type"].toString();
  auto data = QByteArray::fromBase64(o["data"].toString().toLatin1());
  try {
    if (type == "script") {
      setTab(0);
      workspace->insert(o["blocks"].toObject(), global.isNull() ? workspace->mapToGlobal(workspace->canvasRect().center()) : global);
    } else if (type == "sprite")
      addSprite(project.importSprite(data));
    else {
      auto a = o["asset"].toObject();
      project.assets->put(data, a["dataFormat"].toString());
      type == "costume" ? addCostume(a) : addSound(a);
    }
  } catch (QString error) {
    warn(T("Could not use this item"), error);
  }
}

// ---------------------------------------------------------------- restore points

void Editor::writeRestorePoint() {
  if (!modified || headless || restorePoint.isRunning())
    return;
  auto dir = dataDir("restore");
  auto name = title->text();
  name.replace(QRegularExpression("[^\\w -]"), "_");
  vm.flush(project);
  declareExtensions();
  auto file = dir + "/" + QDateTime::currentDateTime().toString("yyyy-MM-dd HH-mm-ss") + " " + name.left(60) + ".sb3";
  // Packing a large project takes a while, and the game goes on meanwhile.
  restorePoint = QtConcurrent::run([copy = project, dir, file] {
    try {
      copy.save(file);
    } catch (const QString &error) {
      qWarning().noquote() << "Restore point:" << error;
    }
    auto old = QDir(dir).entryInfoList({"*.sb3"}, QDir::Files, QDir::Name | QDir::Reversed);
    for (int i = 10; i < old.size(); ++i)
      QFile::remove(old[i].absoluteFilePath());
  });
}
void Editor::restorePoints() {
  Modal m(this, T("Restore Points"), {520, 420});
  auto hint = new QLabel(T("A copy of unsaved work is kept on this computer every five minutes. The newest ten are kept."));
  hint->setWordWrap(true);
  m.body->addWidget(hint);
  auto list = new QListWidget;
  m.body->addWidget(list, 1);
  auto fill = [&] {
    list->clear();
    for (auto &f : QDir(dataDir("restore")).entryInfoList({"*.sb3"}, QDir::Files, QDir::Name | QDir::Reversed)) {
      auto i = new QListWidgetItem(f.completeBaseName().mid(20) + "    " + f.lastModified().toString("d MMM, HH:mm") + "    " +
                                       QLocale().formattedDataSize(f.size()), list);
      i->setData(Qt::UserRole, f.absoluteFilePath());
    }
    if (!list->count())
      (new QListWidgetItem(T("No restore points yet"), list))->setFlags(Qt::NoItemFlags);
  };
  fill();
  auto row = new QHBoxLayout;
  m.body->addLayout(row);
  auto make = new QPushButton(T("Create now")), open = new QPushButton(T("Load"));
  open->setObjectName("primary");
  row->addWidget(make);
  row->addStretch();
  row->addWidget(open);
  connect(make, &QPushButton::clicked, &m, [&] {
    bool was = std::exchange(modified, true);
    restorePoint.waitForFinished();
    writeRestorePoint();
    restorePoint.waitForFinished();
    modified = was;
    fill();
  });
  auto load = [&] {
    auto i = list->currentItem();
    auto path = i ? i->data(Qt::UserRole).toString() : QString();
    if (path.isEmpty() || !discard())
      return;
    m.accept();
    openFile(path);
    project.path.clear(); // saving must not write into the restore folder
    title->setText(QFileInfo(path).completeBaseName().mid(20));
    markModified();
  };
  connect(open, &QPushButton::clicked, &m, load);
  connect(list, &QListWidget::itemDoubleClicked, &m, load);
  m.exec();
}
