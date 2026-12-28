#include "editor/editor.h"
#include "base/addons.h"

// ---------------------------------------------------------------- extensions

// TurboWarp finds an extension by its address, so a project has to name the
// address of every one its blocks belong to.
void Editor::declareExtensions() {
  static const QHash<QString, QString> pages{
      {"lmsTempVars2", "Lily/TempVariables2.js"}, {"stretch", "stretch.js"}, {"truefantommath", "true-fantom/math.js"},
      {"lmsclonesplus", "Lily/ClonesPlus.js"}, {"text", "lab/text.js"}, {"xeltallivclipblend", "Xeltalliv/clippingblending.js"},
      {"skyhigh173JSON", "Skyhigh173/json.js"}, {"localstorage", "local-storage.js"}, {"files", "files.js"}, {"fetch", "fetch.js"}};
  static const QSet<QString> builtIn{"pen", "music", "text2speech", "makeymakey", "tw"};
  QSet<QString> used;
  for (auto &t : project.targets)
    for (auto v : t["blocks"].toObject()) {
      auto op = v.toObject()["opcode"].toString();
      if (int at = int(op.indexOf('_')); at > 0)
        used << op.left(at);
    }
  auto list = project.root["extensions"].toArray();
  auto urls = project.root["extensionURLs"].toObject();
  auto oldList = list;
  auto oldUrls = urls;
  for (auto &id : std::as_const(used)) {
    if (!builtIn.contains(id) && !pages.contains(id))
      continue;
    if (!list.contains(id))
      list << id;
    if (pages.contains(id) && !urls.contains(id))
      urls[id] = "https://extensions.turbowarp.org/" + pages[id];
  }
  if (list != oldList)
    project.root["extensions"] = list;
  if (urls != oldUrls)
    project.root["extensionURLs"] = urls;
}
void Editor::enableExtension(const QString &id) {
  auto a = project.root["extensions"].toArray();
  if (!a.contains(id)) {
    a << id;
    project.root["extensions"] = a;
    markModified();
  }
  setTab(0);
  refreshWorkspace();
  workspace->scrollToCategory(id);
}
void Editor::extensionLibrary() {
  QVector<TileList::Tile> tiles;
  QStringList ids;
  auto add = [&](const QString &id, const QString &name, const QString &glyph, QColor c) {
    QPixmap pm(200, 150);
    pm.fill(c);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    drawIcon(p, glyph, QRectF(65, 40, 70, 70), Qt::white);
    p.end();
    ids << id;
    tiles << TileList::Tile{name, {}, pm};
  };
  add("music", T("Music"), "sound", "#0fbd8c");
  add("pen", T("Pen"), "pencil", "#0fbd8c");
  add("text2speech", T("Text to Speech"), "record", "#0fbd8c");
  add("makeymakey", T("Makey Makey"), "extension", "#e0453a");
  add("tw", T("TurboWarp Blocks"), "turbo", "#ff4c4c");
  for (auto id : {"text", "xeltallivclipblend", "spritevfx", "SPtintOnly", "skyhigh173JSON", "localstorage", "files", "fetch", "textloader", "AssetsManager"})
    if (auto c = findCategory(id))
      add(id, T(c->name), "extension", c->primary);
  add("", T("Custom Extension"), "file", "#5b6ee1");
  int i = choose(T("Choose an Extension"), tiles);
  if (i < 0)
    return;
  ids[i].isEmpty() ? loadExtensionFile() : enableExtension(ids[i]);
}
void Editor::loadExtensionFile() {
  auto path = QFileDialog::getOpenFileName(this, T("Load a custom extension"), {}, T("JavaScript (*.js)"));
  if (path.isEmpty())
    return;
  QFile f(path);
  try {
    if (!f.open(QIODevice::ReadOnly))
      throw f.errorString();
    auto source = f.readAll();
    auto id = extensions.load(QString::fromUtf8(source));
    auto urls = project.root["extensionURLs"].toObject();
    urls[id] = "data:application/javascript," + QString::fromLatin1(QUrl::toPercentEncoding(QString::fromUtf8(source)));
    project.root["extensionURLs"] = urls;
    enableExtension(id);
  } catch (QString error) {
    warn(T("Could not load the extension"), error);
  }
}
// The addresses that blocks of the project name.
static QMap<QString, QStringList> sitesIn(const Project &project) {
  static const QRegularExpression link("https?://[^\\s\"'<>\\\\\\])},]+", QRegularExpression::CaseInsensitiveOption);
  static const QSet<QString> loaders{"rng", "textloader", "fetch", "https", "http", "skins", "looksplus", "assets", "AssetsManager", "assetsmanager", "TextLoader"};
  QMap<QString, QStringList> out;
  bool loads = false;
  std::function<void(const QJsonValue &)> scan = [&](const QJsonValue &v) {
    if (v.isString()) {
      auto s = v.toString();
      if (s.size() < 100000 && s.contains("://"))
        for (auto it = link.globalMatch(s); it.hasNext();) {
          auto address = it.next().captured();
          if (QUrl url(address); !url.host().isEmpty())
            if (auto &list = out[Web::siteOf(url)]; !list.contains(address) && list.size() < 6)
              list << address;
        }
    } else if (v.isArray())
      for (auto x : v.toArray())
        scan(x);
  };
  for (auto &t : project.targets) {
    for (auto v : t["blocks"].toObject()) {
      auto b = v.toObject();
      auto kind = b["opcode"].toString().section('_', 0, 0);
      loads |= loaders.contains(kind) || kind.contains("fetch", Qt::CaseInsensitive) || kind.contains("skin", Qt::CaseInsensitive) || kind.contains("asset", Qt::CaseInsensitive);
      for (auto in : b["inputs"].toObject())
        scan(in);
    }
    for (auto v : t["variables"].toObject())
      scan(v);
  }
  return loads ? out : QMap<QString, QStringList>();
}
// Everything a project needs permission for is asked at once, as it opens.
void Editor::loadProjectExtensions() {
  struct Custom {
    QString id, url;
    bool remote;
    QCheckBox *box = nullptr;
  };
  QVector<Custom> customs;
  auto urls = project.root["extensionURLs"].toObject();
  for (auto it = urls.begin(); it != urls.end(); ++it)
    if (!isNative(it.key()))
      customs << Custom{it.key(), it->toString(), !it->toString().startsWith("data:")};
  bool unsandboxed = false;
  if (!headless) {
    auto sites = sitesIn(project);
    if (customs.isEmpty() && sites.isEmpty())
      return;
    Modal m(this, T("Project permissions"), {520, 0});
    auto text = [&](const QString &s, const char *kind) {
      auto l = new QLabel(s);
      l->setTextFormat(Qt::PlainText);
      l->setWordWrap(true);
      l->setObjectName(kind);
      m.body->addWidget(l);
    };
    auto check = [&](const QString &s, bool on, const QString &tip) {
      auto c = new QCheckBox(QString(s).replace('&', "&&"));
      c->setChecked(on);
      c->setToolTip(tip);
      m.body->addWidget(c);
      return c;
    };
    text(T("This project asks for the following. Only allow it if you trust the project."), "");
    QVector<QPair<QString, QCheckBox *>> links;
    if (!sites.isEmpty()) {
      text(T("Load files from these sites"), "section");
      for (auto it = sites.begin(); it != sites.end(); ++it)
        links << qMakePair(it.key(), check(it.key(), true, it->join('\n')));
      text(T("A site sees your internet address and the file addresses the project asks for."), "hint");
    }
    QCheckBox *free = nullptr;
    if (!customs.isEmpty()) {
      text(T("Run custom extensions"), "section");
      for (auto &c : customs)
        c.box = check(c.remote ? T("%1 (from %2)").arg(c.id, QUrl(c.url).host()) : T("%1 (inside the project)").arg(c.id), true, c.remote ? c.url : QString());
      free = check(T("Run without sandbox"), false, {});
      text(T("Extensions that need full access to TurboWarp only partly work here. They cannot see your files either way."), "hint");
    }
    auto row = new QHBoxLayout;
    row->addStretch();
    auto no = new QPushButton(T("Don't allow")), yes = new QPushButton(T("Allow selected"));
    no->setObjectName("quiet");
    yes->setObjectName("primary");
    connect(no, &QPushButton::clicked, &m, &QDialog::reject);
    connect(yes, &QPushButton::clicked, &m, &QDialog::accept);
    row->addWidget(no);
    row->addWidget(yes);
    m.body->addLayout(row);
    bool allowed = m.exec() == QDialog::Accepted;
    unsandboxed = allowed && free && free->isChecked();
    bool web = false;
    for (auto &[site, box] : links)
      web |= allowed && box->isChecked();
    for (auto &c : customs)
      web |= allowed && c.remote && c.box->isChecked();
    if (web && !vm.web.on) {
      settings.setValue("webDownloads", true);
      vm.web.answerOn(true);
    }
    for (auto &[site, box] : links)
      vm.web.answer(site, allowed && box->isChecked());
    customs.removeIf([&](const Custom &c) { return !allowed || !c.box->isChecked(); });
    for (auto &c : customs)
      if (c.remote)
        vm.web.answer(Web::siteOf(QUrl(c.url)), true);
  }
  extensions.setUnsandboxed(unsandboxed);
  for (auto &c : customs) {
    try {
      QString source;
      if (c.remote) {
        if (headless)
          throw QString("OctoWarp does not download extensions in this mode.");
        QGuiApplication::setOverrideCursor(Qt::WaitCursor);
        auto job = vm.web.get(c.url, 2);
        QElapsedTimer waited;
        waited.start();
        while (!job->done && waited.elapsed() < 30000)
          QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents | QEventLoop::WaitForMoreEvents, 50);
        QGuiApplication::restoreOverrideCursor();
        if (!job->ok())
          throw QString(T("The file could not be downloaded."));
        source = QString::fromUtf8(job->data);
      } else {
        auto body = c.url.section(',', 1).toLatin1();
        source = QString::fromUtf8(c.url.section(',', 0, 0).endsWith(";base64") ? QByteArray::fromBase64(QByteArray::fromPercentEncoding(body))
                                                                                : QByteArray::fromPercentEncoding(body));
      }
      extensions.load(source);
    } catch (QString error) {
      warn(T("Could not load %1").arg(c.id), T("The project opens without it. Its blocks are kept, but they do nothing.") + "\n\n" + error);
    }
  }
}
