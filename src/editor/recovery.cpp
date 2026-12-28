#include "editor/editor.h"
#include <QtConcurrent>
#include <QLockFile>

// ---------------------------------------------------------------- after a crash

// While there are unsaved changes, a copy lies in the recovery folder next to
// a lock file. Saving, discarding and closing remove it. A copy whose lock
// belongs to no running program was left behind by a crash.
void Editor::writeRecovery() {
  if (recoveryDir.isEmpty() || !modified || !recoveryDue || recovery.isRunning())
    return;
  if (!recoveryLock) {
    QDir().mkpath(recoveryDir);
    recoveryFile = recoveryDir + "/" + QUuid::createUuid().toString(QUuid::WithoutBraces);
    auto lock = std::make_unique<QLockFile>(recoveryFile + ".lock");
    lock->setStaleLockTime(0); // only the end of the program counts, not the age
    if (!lock->tryLock(0))
      return;
    recoveryLock = std::move(lock);
  }
  recoveryDue = false;
  vm.flush(project);
  declareExtensions();
  auto about = QJsonDocument(Obj{{"title", title->text()}, {"path", project.path}}).toJson();
  recovery = QtConcurrent::run([copy = project, about, file = recoveryFile] {
    try {
      copy.save(file + ".sb3");
      QSaveFile f(file + ".json");
      if (f.open(QIODevice::WriteOnly) && f.write(about) == about.size())
        f.commit();
    } catch (const QString &error) {
      qWarning().noquote() << "Recovery copy:" << error;
    }
  });
}
void Editor::clearRecovery() {
  recoveryDue = false;
  if (!recoveryLock)
    return;
  recovery.waitForFinished();
  QFile::remove(recoveryFile + ".sb3");
  QFile::remove(recoveryFile + ".json");
}
// Moves what crashed programs left to the restore points, so that it is safe
// whatever is chosen, and a project that crashes OctoWarp is offered only once.
QVector<Editor::Lost> Editor::takeLost(const QString &restoreDir) {
  QVector<Lost> out;
  QDir dir(recoveryDir);
  for (auto &info : dir.entryInfoList({"*.lock"}, QDir::Files)) {
    auto id = info.completeBaseName();
    QLockFile lock(info.absoluteFilePath());
    lock.setStaleLockTime(0);
    if (!lock.tryLock(0))
      continue; // still running
    QFileInfo saved(dir.filePath(id + ".sb3"));
    if (saved.exists()) {
      Lost x;
      if (QFile f(dir.filePath(id + ".json")); f.open(QIODevice::ReadOnly)) {
        auto about = QJsonDocument::fromJson(f.readAll()).object();
        x.title = about["title"].toString();
        x.path = about["path"].toString();
      }
      if (x.title.isEmpty())
        x.title = T("Project");
      x.when = saved.lastModified();
      auto name = x.title;
      name.replace(QRegularExpression("[^\\w -]"), "_");
      x.file = restoreDir + "/" + x.when.toString("yyyy-MM-dd HH-mm-ss") + " " + name.left(60) + ".sb3";
      if (!QFile::rename(saved.absoluteFilePath(), x.file))
        continue; // stays for the next time
      out << x;
    }
    for (auto &rest : dir.entryList({id + ".*"}, QDir::Files))
      if (!rest.endsWith(".lock"))
        dir.remove(rest);
  }
  std::sort(out.begin(), out.end(), [](auto &a, auto &b) { return a.when > b.when; });
  return out;
}
bool Editor::recover(const Lost &x) {
  try {
    load(Project::open(x.file), x.title);
  } catch (QString error) {
    warn(T("Could not open the project"), error);
    return false;
  }
  // Saving goes to the file that was being worked on.
  project.path = QFile::exists(x.path) ? x.path : QString();
  markModified();
  writeRecovery();
  return true;
}
void Editor::offerRecovery() {
  if (recoveryDir.isEmpty())
    return;
  auto lost = takeLost(dataDir("restore"));
  if (lost.isEmpty())
    return;
  Modal m(this, T("Get your work back?"), {460, 0});
  auto words = new QLabel(T("OctoWarp was not closed properly last time. This work was not saved yet:"));
  words->setWordWrap(true);
  m.body->addWidget(words);
  auto list = new QListWidget;
  list->setFixedHeight(qMin(180, 24 + 34 * int(lost.size())));
  for (auto &x : lost)
    list->addItem(x.title + "    " + QLocale().toString(x.when, QLocale::ShortFormat));
  list->setCurrentRow(0);
  m.body->addWidget(list);
  auto hint = new QLabel(T("You can also find it later under File > Restore points."));
  hint->setObjectName("hint");
  hint->setWordWrap(true);
  m.body->addWidget(hint);
  auto row = new QHBoxLayout;
  m.body->addSpacing(8);
  m.body->addLayout(row);
  auto later = new QPushButton(T("Not now")), open = new QPushButton(T("Open it"));
  later->setObjectName("quiet");
  open->setObjectName("primary");
  open->setDefault(true);
  row->addStretch();
  row->addWidget(later);
  row->addWidget(open);
  connect(later, &QPushButton::clicked, &m, &QDialog::reject);
  connect(open, &QPushButton::clicked, &m, &QDialog::accept);
  connect(list, &QListWidget::itemDoubleClicked, &m, &QDialog::accept);
  open->setFocus();
  // Something may have been changed before this window came up.
  if (m.exec() == QDialog::Accepted && discard())
    recover(lost[qBound(0, list->currentRow(), int(lost.size()) - 1)]);
}

static const Korean texts{
    {"Get your work back?", "작업을 되찾을까요?"},
    {"OctoWarp was not closed properly last time. This work was not saved yet:", "지난번에 OctoWarp가 제대로 닫히지 않았습니다. 아직 저장하지 않은 작업이 있습니다:"},
    {"You can also find it later under File > Restore points.", "나중에 파일 > 복원 지점에서도 찾을 수 있습니다."},
    {"Not now", "나중에"},
    {"Open it", "열기"},
};
