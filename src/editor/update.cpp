#include "editor/update.h"
#include "editor/download.h"
#include "editor/editor.h"
#include <QDesktopServices>
#include <QProcess>
#include <QVersionNumber>
#include <zip.h>

static const QString repository = "FinalBossHabitat/OctoWarp";
static const QString oldEnding = ".octowarp-old";

// ---------------------------------------------------------------- releases

Release newerRelease(const QByteArray &json, const QString &mine, const QString &file) {
  auto o = QJsonDocument::fromJson(json).object();
  static const QRegularExpression name("^v?(\\d+(?:\\.\\d+)+)$");
  auto m = name.match(o["tag_name"].toString());
  if (!m.hasMatch() || QVersionNumber::fromString(m.captured(1)) <= QVersionNumber::fromString(mine))
    return {};
  for (auto v : o["assets"].toArray()) {
    auto a = v.toObject();
    auto address = a["browser_download_url"].toString(), sum = a["digest"].toString();
    if (a["name"].toString() == file && address.startsWith("https://github.com/" + repository + "/releases/download/") && sum.startsWith("sha256:"))
      return {m.captured(1), address, QByteArray::fromHex(sum.mid(7).toLatin1())};
  }
  return {};
}
QString packageName() {
#ifdef Q_OS_WIN
  // Copies that somebody built use the libraries of the system.
  return QDir(QCoreApplication::applicationDirPath()).exists("platforms") ? "OctoWarp-Windows.zip" : QString();
#else
  return programPath() != QCoreApplication::applicationFilePath() ? "OctoWarp-Linux-x86_64.AppImage" : QString();
#endif
}
void installRelease(const QByteArray &package) {
#ifdef Q_OS_WIN
  installFolder(package, QCoreApplication::applicationDirPath());
#else
  auto path = QFileInfo(programPath()).canonicalFilePath();
  auto rights = QFile::permissions(path) | QFile::ExeOwner;
  QSaveFile f(path); // the running program keeps the old file
  if (!f.open(QIODevice::WriteOnly) || f.write(package) != package.size() || !f.setPermissions(rights) || !f.commit())
    throw f.errorString();
#endif
}
void installFolder(const QByteArray &data, const QString &folder) {
  std::unique_ptr<zip_t, decltype(&zip_discard)> z(nullptr, zip_discard);
  auto src = zip_source_buffer_create(data.constData(), zip_uint64_t(data.size()), 0, nullptr);
  z.reset(zip_open_from_source(src, ZIP_RDONLY, nullptr));
  if (!z) {
    zip_source_free(src);
    throw QString(T("The download is damaged."));
  }
  // Everything is unpacked beside the program first.
  QTemporaryDir fresh(folder + "/update-XXXXXX");
  if (!fresh.isValid())
    throw fresh.errorString();
  QStringList names;
  for (zip_int64_t i = 0; i < zip_get_num_entries(z.get(), 0); ++i) {
    auto full = QString::fromUtf8(zip_get_name(z.get(), zip_uint64_t(i), 0));
    auto name = full.section('/', 1); // all files are in one folder
    if (name.isEmpty() || name.endsWith('/'))
      continue;
    zip_stat_t st;
    if (name.contains('\\') || name.contains(':') || name.split('/').contains("..") || zip_stat_index(z.get(), zip_uint64_t(i), 0, &st) < 0 ||
        st.size > 512 * 1024 * 1024)
      throw QString(T("The download is damaged."));
    QByteArray bytes(qsizetype(st.size), 0);
    std::unique_ptr<zip_file_t, decltype(&zip_fclose)> in(zip_fopen_index(z.get(), zip_uint64_t(i), 0), zip_fclose);
    if (!in || zip_fread(in.get(), bytes.data(), st.size) != zip_int64_t(st.size))
      throw QString(T("The download is damaged."));
    QFile out(fresh.filePath(name));
    if (!QDir().mkpath(QFileInfo(out).path()) || !out.open(QIODevice::WriteOnly) || out.write(bytes) != bytes.size() || !out.flush())
      throw out.errorString();
    names << name;
  }
  if (names.isEmpty())
    throw QString(T("The download is damaged."));
  QVector<std::pair<QString, QString>> moved; // to undo, newest last
  auto move = [&](const QString &from, const QString &to) {
    QFile f(from);
    if (f.rename(to)) {
      moved << std::pair{from, to};
      return;
    }
    auto why = f.errorString();
    while (!moved.isEmpty()) {
      auto [a, b] = moved.takeLast();
      QFile::rename(b, a);
    }
    throw why;
  };
  for (auto &name : names) {
    auto to = folder + "/" + name;
    if (QFile::exists(to)) {
      auto old = to + oldEnding;
      for (int n = 2; QFile::exists(old) && !QFile::remove(old); ++n) // another window may still use it
        old = to + "." + QString::number(n) + oldEnding;
      move(to, old);
    } else
      QDir().mkpath(QFileInfo(to).path());
    move(fresh.filePath(name), to);
  }
}
void removeOldFiles(const QString &folder) {
  QStringList old;
  for (QDirIterator it(folder, {"*" + oldEnding}, QDir::Files, QDirIterator::Subdirectories); it.hasNext();)
    old << it.next();
  for (auto &f : old)
    QFile::remove(f);
}

// ---------------------------------------------------------------- the window

void Editor::lookForUpdate(bool asked) {
  if (headless || (!asked && (packageName().isEmpty() || !settings.value("lookForUpdates", true).toBool())))
    return;
#ifdef Q_OS_WIN
  if (!asked)
    removeOldFiles(QCoreApplication::applicationDirPath());
#endif
  updates.trusted = true;
  auto job = updates.get("https://api.github.com/repos/" + repository + "/releases/latest", asked ? 2 : 1);
  job->then = [this, asked, job = std::weak_ptr(job)] {
    auto j = job.lock();
#ifdef Q_OS_WIN
    const QString usual = "OctoWarp-Windows.zip";
#else
    const QString usual = "OctoWarp-Linux-x86_64.AppImage";
#endif
    auto next = j && j->ok() ? newerRelease(j->data, OCTOWARP_VERSION, usual) : Release();
    if (next.ok())
      offerUpdate(next);
    else if (asked && j && j->ok())
      QMessageBox::information(this, T("Updates"), T("OctoWarp %1 is the newest version.").arg(OCTOWARP_VERSION));
    else if (asked)
      warn(T("Updates"), T("Could not look for a new version. Is this computer connected to the internet?"));
  };
  updateJob = job;
}
void Editor::offerUpdate(const Release &next) {
  // Not on top of another window, and not while a project is being played or filmed.
  if (QApplication::activeModalWidget() || QApplication::activePopupWidget() || vm.busy() || video) {
    QTimer::singleShot(2000, this, [this, next] { offerUpdate(next); });
    return;
  }
  Modal m(this, T("A new version is here!"), {420, 0});
  auto words = new QLabel(T("OctoWarp %1 is ready. You have %2.").arg(next.version, OCTOWARP_VERSION));
  words->setWordWrap(true);
  m.body->addWidget(words);
  auto hint = new QLabel(packageName().isEmpty() ? T("This copy was not downloaded from the release page, so it cannot update itself.")
                                                 : T("OctoWarp downloads it and starts again. Your projects stay as they are."));
  hint->setObjectName("hint");
  hint->setWordWrap(true);
  m.body->addWidget(hint);
  auto row = new QHBoxLayout;
  m.body->addSpacing(8);
  m.body->addLayout(row);
  auto later = new QPushButton(T("Not now")), now = new QPushButton(packageName().isEmpty() ? T("Open the download page") : T("Update now"));
  later->setObjectName("quiet");
  now->setObjectName("primary");
  now->setDefault(true);
  row->addStretch();
  row->addWidget(later);
  row->addWidget(now);
  connect(later, &QPushButton::clicked, &m, &QDialog::reject);
  connect(now, &QPushButton::clicked, &m, &QDialog::accept);
  now->setFocus();
  if (m.exec() != QDialog::Accepted)
    return;
  if (packageName().isEmpty())
    QDesktopServices::openUrl(QUrl("https://github.com/" + repository + "/releases/latest"));
  else
    installUpdate(next);
}
void Editor::installUpdate(const Release &next) {
  if (!discard())
    return;
  try {
    auto package = Downloader(this).get(next.address);
    if (QCryptographicHash::hash(package, QCryptographicHash::Sha256) != next.sha256)
      throw QString(T("The download is damaged."));
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    try {
      installRelease(package);
    } catch (...) {
      QGuiApplication::restoreOverrideCursor();
      throw;
    }
    QGuiApplication::restoreOverrideCursor();
  } catch (QString error) {
    if (!error.isEmpty())
      warn(T("The update did not work"), error + "\n\n" + T("OctoWarp stays as it was. You can try again later."));
    return;
  }
  modified = false; // saved, or not wanted
  QStringList args;
  if (!project.path.isEmpty())
    args << project.path;
  settings.sync();
  QProcess::startDetached(programPath(), args);
  close();
}

static const Korean texts{
    {"Updates", "업데이트"},
    {"Look for updates...", "업데이트 확인..."},
    {"Tell me about new versions", "새 버전이 나오면 알려주기"},
    {"OctoWarp %1 is the newest version.", "OctoWarp %1은(는) 최신 버전입니다."},
    {"Could not look for a new version. Is this computer connected to the internet?", "새 버전을 확인하지 못했습니다. 인터넷에 연결되어 있나요?"},
    {"A new version is here!", "새 버전이 나왔어요!"},
    {"OctoWarp %1 is ready. You have %2.", "OctoWarp %1 버전으로 업데이트할 수 있습니다. 지금은 %2 버전입니다."},
    {"OctoWarp downloads it and starts again. Your projects stay as they are.", "내려받은 뒤 OctoWarp가 다시 시작됩니다. 프로젝트는 그대로 남습니다."},
    {"This copy was not downloaded from the release page, so it cannot update itself.", "직접 빌드한 프로그램이라 스스로 업데이트할 수 없습니다."},
    {"Open the download page", "다운로드 페이지 열기"},
    {"Update now", "지금 업데이트"},
    {"The download is damaged.", "내려받은 파일이 손상되었습니다."},
    {"The update did not work", "업데이트하지 못했습니다"},
    {"OctoWarp stays as it was. You can try again later.", "OctoWarp는 원래대로 남아 있습니다. 나중에 다시 해 보세요."},
};
