#include "editor/editor.h"
#include "costumes/vectortools.h"
#include "drawing/fonts.h"
#include "editor/download.h"
#include <QtConcurrent>

// ---------------------------------------------------------------- fonts

// Fonts are stored in the project the way TurboWarp does it, so every costume
// and everyone who opens the project can use them.
void Editor::storeFont(const QByteArray &data, QString format, const QString &as) {
  if (data.size() > 64 * 1024 * 1024)
    throw QString(T("The file is too large."));
  int id = QFontDatabase::addApplicationFontFromData(data);
  auto family = QFontDatabase::applicationFontFamilies(id).value(0);
  if (family.isEmpty())
    throw QString(T("This font could not be read."));
  vm.fonts << id;
  auto list = project.root["customFonts"].toArray();
  static const QRegularExpression odd("[^\\w \\-]", QRegularExpression::UseUnicodePropertiesOption);
  auto name = as.isEmpty() ? QString(family).remove(odd).trimmed() : as;
  if (name.isEmpty())
    name = "Font";
  format = format.toLower();
  auto key = project.assets->put(data, format) + "." + format;
  if (as.isEmpty()) {
    QStringList names{"Sans Serif", "Serif", "Handwriting", "Marker", "Curly", "Pixel", "Scratch"};
    for (auto v : list) {
      auto o = v.toObject();
      if (o["md5ext"] == key) {
        paint->useFont(o["family"].toString());
        return;
      }
      names << o["family"].toString();
    }
    auto wanted = name;
    for (int n = 2; names.contains(name, Qt::CaseInsensitive); ++n)
      name = wanted + " " + QString::number(n);
  }
  // A missing font may be listed already, as one that every computer should have.
  QString fallback = "Sans Serif";
  for (int i = int(list.size()); i-- > 0;)
    if (auto o = list[i].toObject(); o["family"].toString().compare(name, Qt::CaseInsensitive) == 0) {
      fallback = o["fallback"].toString(fallback);
      list.removeAt(i);
    }
  useProjectFont(name, family, fallback);
  if (name != family)
    QFont::insertSubstitutions(name, {family});
  list << Obj{{"system", false}, {"family", name}, {"fallback", fallback}, {"md5ext", key}};
  project.root["customFonts"] = list;
  markModified();
  if (as.isEmpty())
    return paint->useFont(name);
  missingFonts.removeAll(as);
  vm.flush(project);
  vm.redrawTexts(project);
  thumbs.clear();
  paintSignature.clear();
  paint->listFonts();
  refresh();
}
bool Editor::addFont(const QString &path, const QString &as) {
  try {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
      throw f.errorString();
    storeFont(f.readAll(), QFileInfo(path).suffix(), as);
    return true;
  } catch (QString error) {
    warn(T("Could not add %1").arg(QFileInfo(path).fileName()), error);
    return false;
  }
}
void Editor::uploadFonts() {
  for (auto &p : QFileDialog::getOpenFileNames(front(), T("Upload font..."), {}, T("Fonts (*.ttf *.otf *.woff *.woff2)")))
    addFont(p);
}
void Editor::manageFonts() {
  Modal m(front(), T("Fonts in this project"), {460, 0});
  auto note = new QLabel(T("These fonts are saved inside the project file and can be used in every costume."));
  note->setWordWrap(true);
  note->setObjectName("hint");
  m.body->addWidget(note);
  if (!missingFonts.isEmpty()) {
    auto names = QFontMetrics(font()).elidedText(missingFonts.join(", "), Qt::ElideRight, 260).replace("&", "&&");
    auto b = new QPushButton(T("Missing on this computer: %1").arg(names));
    connect(b, &QPushButton::clicked, &m, [&] {
      m.reject();
      missingFontsDialog(false);
    });
    m.body->addWidget(b);
  }
  auto list = new QListWidget;
  list->setMinimumHeight(220);
  list->setStyleSheet("QListWidget::item{padding:6px;}");
  m.body->addWidget(list);
  auto fill = [&] {
    list->clear();
    for (auto v : project.root["customFonts"].toArray()) {
      auto name = v.toObject()["family"].toString();
      auto i = new QListWidgetItem(name + "    가나다 Abc 123", list);
      VecItem probe;
      probe.family = name;
      auto f = probe.font();
      f.setPixelSize(18);
      i->setFont(f);
    }
  };
  fill();
  auto row = new QHBoxLayout;
  auto add = new QPushButton(T("Upload font...")), drop = new QPushButton(T("Remove"));
  connect(add, &QPushButton::clicked, &m, [&] {
    uploadFonts();
    fill();
  });
  connect(drop, &QPushButton::clicked, &m, [&] {
    int i = list->currentRow();
    auto all = project.root["customFonts"].toArray();
    if (i < 0 || i >= all.size())
      return;
    all.removeAt(i);
    project.root["customFonts"] = all;
    markModified();
    paint->listFonts();
    fill();
  });
  row->addWidget(add);
  row->addWidget(drop);
  row->addStretch();
  m.body->addLayout(row);
  m.buttons()->button(QDialogButtonBox::Cancel)->hide();
  m.exec();
}

// ---------------------------------------------------------------- missing fonts

// Looks through the costumes in the background, as large projects have thousands.
void Editor::findMissingFonts() {
  missingFonts.clear();
  if (headless)
    return;
  QStringList names, keys;
  for (auto v : project.root["customFonts"].toArray())
    if (auto f = v.toObject(); f["system"].toBool())
      names << f["family"].toString();
  for (auto &key : project.refs())
    if (key.endsWith(".svg", Qt::CaseInsensitive))
      keys << key;
  auto watcher = new QFutureWatcher<QStringList>(this);
  connect(watcher, &QFutureWatcher<QStringList>::finished, this, [this, watcher, from = project.assets] {
    watcher->deleteLater();
    if (from != project.assets) // another project was opened meanwhile
      return;
    for (auto &name : watcher->result())
      if (!haveFont(name) && !missingFonts.contains(name, Qt::CaseInsensitive))
        missingFonts << name;
    auto known = settings.value("missingFonts").toStringList();
    if (!QApplication::activeModalWidget() && std::any_of(missingFonts.begin(), missingFonts.end(), [&](auto &f) { return !known.contains(f); }))
      missingFontsDialog(true);
  });
  watcher->setFuture(QtConcurrent::run([names, keys, assets = project.assets]() mutable {
    for (auto &key : keys)
      try {
        for (auto &name : svgFonts(assets->get(key).replace("&quot;", "'").replace("&apos;", "'")))
          if (auto first = name.section(',', 0, 0).remove('"').remove('\'').trimmed(); !names.contains(first))
            names << first;
      } catch (const QString &) {
      }
    return names;
  }));
}
// Asked once for every font when a project is opened, and always from the font window.
void Editor::missingFontsDialog(bool opened) {
  Modal m(this, T("Missing fonts"), {560, 0});
  auto note = new QLabel(T("This project uses fonts that are not on this computer, so its text looks different. Add them once and they are saved inside the project, for everyone who opens it."));
  note->setWordWrap(true);
  m.body->addWidget(note);
  for (auto &name : QStringList(missingFonts)) {
    auto w = new QWidget;
    auto row = new QHBoxLayout(w);
    row->setContentsMargins(0, 0, 0, 0);
    auto label = new QLabel(name);
    label->setTextFormat(Qt::PlainText);
    label->setObjectName("section");
    row->addWidget(label, 1);
    auto pick = new QPushButton(T("Choose a file...")), get = new QPushButton(T("Get from Google Fonts"));
    get->setToolTip(T("Sends the name of the font to fonts.googleapis.com."));
    auto update = [this, w, name] { w->setEnabled(missingFonts.contains(name)); };
    connect(pick, &QPushButton::clicked, &m, [this, name, update] {
      auto path = QFileDialog::getOpenFileName(this, name, {}, T("Fonts (*.ttf *.otf *.woff *.woff2)"));
      if (!path.isEmpty())
        addFont(path, name);
      update();
    });
    connect(get, &QPushButton::clicked, &m, [this, name, update] {
      downloadFont(name);
      update();
    });
    row->addWidget(pick);
    row->addWidget(get);
    m.body->addWidget(w);
  }
  m.buttons(T("Done"))->button(QDialogButtonBox::Cancel)->hide();
  m.exec();
  if (opened) {
    auto known = settings.value("missingFonts").toStringList();
    known << missingFonts;
    known.removeDuplicates();
    settings.setValue("missingFonts", known);
  }
}
void Editor::downloadFont(const QString &name) {
  try {
    Downloader load(headless ? nullptr : this);
    QByteArray css;
    load.all({"https://fonts.googleapis.com/css2?family=" + QUrl::toPercentEncoding(name)},
             [&](int, const QByteArray &data) { css = data; });
    static const QRegularExpression link("url\\((https://fonts\\.gstatic\\.com/[^)]+\\.(ttf|otf|woff2?))\\)");
    auto m = link.match(QString::fromUtf8(css));
    if (!m.hasMatch())
      throw QString(T("Google Fonts does not have this font, or cannot be reached. Choose a font file instead."));
    storeFont(load.get(m.captured(1)), m.captured(2), name);
  } catch (QString error) {
    if (!error.isEmpty())
      warn(T("Could not add %1").arg(name), error);
  }
}

static const Korean texts{
    {"Missing fonts", "없는 글꼴"},
    {"Missing on this computer: %1", "이 컴퓨터에 없음: %1"},
    {"This project uses fonts that are not on this computer, so its text looks different. Add them once and they are saved inside the project, for everyone who opens it.", "이 프로젝트가 쓰는 글꼴이 이 컴퓨터에 없어서 글자가 다르게 보입니다. 한 번 추가하면 프로젝트 안에 저장되어, 누가 열어도 제대로 보입니다."},
    {"Choose a file...", "파일 고르기..."},
    {"Get from Google Fonts", "Google Fonts에서 받기"},
    {"Sends the name of the font to fonts.googleapis.com.", "글꼴 이름을 fonts.googleapis.com에 보냅니다."},
    {"Google Fonts does not have this font, or cannot be reached. Choose a font file instead.", "Google Fonts에 이 글꼴이 없거나 연결할 수 없습니다. 대신 글꼴 파일을 고르세요."},
};
