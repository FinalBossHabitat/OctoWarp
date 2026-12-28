#include "project/git.h"
#include "project/folder.h"
#include <QProcess>

static const QStringList ours{"project.json", "sprites", "assets", ".gitattributes"};

Git::Output Git::start(const QString &folder, const QStringList &args, const QByteArray &input) {
  QProcess p;
  p.setWorkingDirectory(folder);
  auto env = QProcessEnvironment::systemEnvironment();
  // Questions on a terminal that nobody sees would wait forever.
  env.insert("GIT_TERMINAL_PROMPT", "0");
  env.insert("GIT_EDITOR", "true");
  if (!env.contains("GIT_SSH_COMMAND") && !env.contains("GIT_SSH"))
    env.insert("GIT_SSH_COMMAND", "ssh -o BatchMode=yes");
  p.setProcessEnvironment(env);
  QEventLoop wait;
  QTimer late;
  late.setSingleShot(true);
  QObject::connect(&p, &QProcess::finished, &wait, &QEventLoop::quit);
  QObject::connect(&p, &QProcess::errorOccurred, &wait, &QEventLoop::quit);
  QObject::connect(&late, &QTimer::timeout, &p, &QProcess::kill);
  // A folder from somebody else must not start programs through its settings.
  p.start("git", QStringList{"-c", "core.fsmonitor=false", "-c", "core.quotePath=false"} + args);
  if (!p.waitForStarted(10000))
    return {-1, {}, "git: " + p.errorString().toUtf8()};
  p.write(input);
  p.closeWriteChannel();
  late.start(10 * 60 * 1000);
  // The window is drawn, but nothing can be clicked meanwhile.
  while (p.state() != QProcess::NotRunning)
    wait.exec(QEventLoop::ExcludeUserInputEvents);
  return {p.exitStatus() == QProcess::NormalExit ? p.exitCode() : -1, p.readAllStandardOutput(), p.readAllStandardError()};
}
QByteArray Git::run(const QStringList &args, const QByteArray &input) const {
  auto r = start(folder, args, input);
  if (r.code) {
    auto text = QString::fromUtf8(r.error + (r.error.trimmed().isEmpty() ? r.out : QByteArray())).trimmed();
    throw text.isEmpty() ? QString("git %1: error %2").arg(args.value(0)).arg(r.code) : text;
  }
  return r.out;
}
bool Git::installed() { return !QStandardPaths::findExecutable("git").isEmpty(); }
void Git::copy(const QString &address, const QString &folder) {
  auto r = start(QFileInfo(folder).absolutePath(), {"clone", "--", address, folder});
  if (r.code)
    throw QString::fromUtf8(r.error).trimmed();
}
bool Git::ready() const { return QFileInfo::exists(folder + "/.git"); }
void Git::start() { run({"init", "-b", "main"}); }
QString Git::setting(const QString &name) const { return QString::fromUtf8(start(folder, {"config", name}).out).trimmed(); }
void Git::setSetting(const QString &name, const QString &value) { run({"config", name, value}); }
QString Git::address() const { return QString::fromUtf8(start(folder, {"remote", "get-url", "origin"}).out).trimmed(); }
void Git::setAddress(const QString &to) {
  if (to.startsWith('-'))
    throw QString("Invalid address");
  if (!address().isEmpty())
    run({"remote", "set-url", "origin", to});
  else
    run({"remote", "add", "origin", to});
}
bool Git::save(const QString &message) {
  run(QStringList{"add", "-A", "--"} + ours);
  if (works(QStringList{"diff", "--cached", "--quiet", "--"} + ours) && works({"rev-parse", "--verify", "-q", "HEAD"}))
    return false;
  run(QStringList{"commit", "-q", "-m", message, "--"} + ours);
  return true;
}
QVector<Git::Version> Git::versions(int most) const {
  QVector<Version> out;
  auto r = start(folder, {"log", "-n", QString::number(most), "--format=%H%x1f%an%x1f%at%x1f%s"});
  for (auto &line : QString::fromUtf8(r.out).split('\n', Qt::SkipEmptyParts)) {
    auto f = line.split(QChar(0x1f));
    if (f.size() >= 4)
      out << Version{f[0], f[1], f.mid(3).join(' '), QDateTime::fromSecsSinceEpoch(f[2].toLongLong())};
  }
  return out;
}
QMap<QString, QByteArray> Git::read(const QString &version, const QStringList &files) const {
  QByteArray wanted;
  for (auto &f : files)
    wanted += (version + ":" + f + "\n").toUtf8();
  auto all = run({"cat-file", "--batch"}, wanted);
  QMap<QString, QByteArray> out;
  qsizetype at = 0;
  for (auto &f : files) {
    auto end = all.indexOf('\n', at);
    if (end < 0)
      break;
    auto head = all.mid(at, end - at);
    at = end + 1;
    if (head.endsWith(" missing"))
      continue;
    auto size = head.mid(head.lastIndexOf(' ') + 1).toLongLong();
    out[f] = all.mid(at, size);
    at += size + 1;
  }
  return out;
}
Project Git::at(const QString &version, const Assets *known) const {
  QStringList files;
  for (auto &f : QString::fromUtf8(run({"ls-tree", "-r", "-z", "--name-only", version, "--", "project.json", "sprites"})).split(QChar(0), Qt::SkipEmptyParts))
    files << f;
  auto p = fromFolderTexts(read(version, files), std::make_shared<Assets>());
  QStringList wanted;
  for (auto &key : p.refs())
    if (!known || !const_cast<Assets *>(known)->has(key))
      wanted << "assets/" + key;
  auto data = read(version, wanted);
  for (auto it = data.begin(); it != data.end(); ++it)
    p.assets->add(it.key().mid(7), *it);
  return p;
}
void Git::combine(const QString &theirs, const Choose &choose) {
  auto base = QString::fromUtf8(run({"merge-base", "HEAD", theirs})).trimmed();
  auto mine = openFolder(folder);
  auto old = at(base, mine.assets.get()), other = at(theirs, mine.assets.get());
  QVector<MergeConflict> conflicts;
  auto merged = mergeProjects(old, mine, other, {}, conflicts);
  if (!conflicts.isEmpty()) {
    auto take = choose(conflicts);
    if (!take)
      throw QString();
    if (!take->isEmpty())
      merged = mergeProjects(old, mine, other, *take, conflicts);
  }
  // Git combines the files that are not part of the project, and is given ours.
  auto r = start(folder, {"merge", "--no-commit", "--no-ff", theirs});
  if (!works({"rev-parse", "--verify", "-q", "MERGE_HEAD"}))
    throw QString::fromUtf8(r.error + r.out).trimmed();
  try {
    run({"checkout", "HEAD", "--", "project.json"});
    saveFolder(merged, folder);
    run(QStringList{"add", "-A", "--"} + ours);
    if (auto left = run({"diff", "--name-only", "--diff-filter=U"}); !left.trimmed().isEmpty())
      throw QString("These files changed in both versions and have to be combined by hand:\n%1").arg(QString::fromUtf8(left));
    run({"commit", "-q", "-m", "Combine the changes of everyone"});
  } catch (const QString &) {
    start(folder, {"merge", "--abort"});
    throw;
  }
}
Git::Result Git::sync(const Choose &choose) {
  auto branch = QString::fromUtf8(run({"symbolic-ref", "--short", "HEAD"})).trimmed();
  auto theirs = "refs/remotes/origin/" + branch;
  bool merged = false;
  for (int round = 0;; ++round) {
    run({"fetch", "-q", "origin"});
    int ahead = 1, behind = 0;
    if (works({"rev-parse", "--verify", "-q", theirs})) {
      auto counts = QString::fromUtf8(run({"rev-list", "--left-right", "--count", "HEAD..." + theirs})).simplified().split(' ');
      ahead = counts.value(0).toInt();
      behind = counts.value(1).toInt();
    }
    if (!ahead && !behind)
      return merged ? Merged : UpToDate;
    if (!ahead) {
      run({"merge", "-q", "--ff-only", theirs});
      return Received;
    }
    if (behind) {
      combine(theirs, choose);
      merged = true;
    }
    try {
      run({"push", "-q", "-u", "origin", "HEAD:refs/heads/" + branch});
      return merged ? Merged : Sent;
    } catch (const QString &) {
      if (round == 2) // otherwise somebody else may just have been faster
        throw;
    }
  }
}
