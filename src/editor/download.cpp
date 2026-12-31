#include "editor/download.h"
#include "ui/ui.h"
#include <QtNetwork>

// ---------------------------------------------------------------- files

QString suggestedFileName(QString name) {
  static const QRegularExpression invalid(R"([<>:"/\\|?*\x00-\x1f])");
  static const QRegularExpression trailing(R"([ .]+$)");
  static const QRegularExpression device(R"(^(CON|PRN|AUX|NUL|COM[1-9¹²³]|LPT[1-9¹²³]) *(?:\.|$))",
                                         QRegularExpression::CaseInsensitiveOption);
  name.replace(invalid, "_");
  auto end = trailing.match(name);
  if (end.hasMatch())
    name.replace(end.capturedStart(), end.capturedLength(), QString(end.capturedLength(), '_'));
  if (device.match(name).hasMatch())
    name.prepend('_');
  return name.isEmpty() ? "_" : name;
}

QByteArray Downloader::get(const QString &address) {
  QByteArray out;
  bool found = false;
  all({address}, [&](int, const QByteArray &data) {
    out = data;
    found = true;
  });
  if (!found)
    throw QString(T("The file could not be downloaded."));
  return out;
}
void Downloader::all(const QStringList &addresses, const std::function<void(int, const QByteArray &)> &arrived) {
  std::unique_ptr<QProgressDialog> window;
  if (parent) {
    window = std::make_unique<QProgressDialog>(T("Downloading..."), T("Cancel"), 0, 0, parent);
    window->setWindowTitle(T("Downloading..."));
    window->setWindowModality(Qt::ApplicationModal);
    window->setMinimumDuration(300);
    window->setAutoReset(false);
  }
  QHash<int, Web::Job> jobs;
  int next = 0, done = 0;
  while (done < addresses.size()) {
    while (jobs.size() < 8 && next < addresses.size()) {
      jobs[next] = web.get(addresses[next], 3);
      ++next;
    }
    QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    if (window && window->wasCanceled()) {
      web.reset();
      throw QString();
    }
    for (auto i = jobs.begin(); i != jobs.end();) {
      auto job = *i;
      if (window && addresses.size() == 1 && job->all > 0) {
        window->setMaximum(1000);
        window->setValue(int(job->have * 1000 / job->all));
      }
      if (!job->done) {
        ++i;
        continue;
      }
      if (job->ok())
        arrived(i.key(), job->data);
      i = jobs.erase(i);
      ++done;
      if (window && addresses.size() > 1) {
        window->setMaximum(int(addresses.size()));
        window->setValue(done);
      }
    }
    if (done < addresses.size())
      QThread::msleep(2);
  }
}

// ---------------------------------------------------------------- projects

bool isWebAddress(const QString &text) {
  return text.startsWith("https://", Qt::CaseInsensitive) || text.startsWith("http://", Qt::CaseInsensitive);
}
ProjectLink projectLink(const QString &text) {
  auto s = text.trimmed();
  static const QRegularExpression number("^#?(\\d{1,15})$");
  if (auto m = number.match(s); m.hasMatch())
    return {m.captured(1), {}};
  if (!isWebAddress(s)) {
    if (!s.contains('.') || s.contains(' ') || s.contains("://"))
      return {};
    s.prepend("https://");
  }
  QUrl url(s);
  if (!url.isValid() || url.host().isEmpty())
    return {};
  auto host = url.host().toLower();
  if (host.startsWith("www."))
    host.remove(0, 4);
  auto path = url.path();
  static const QRegularExpression inPath("^/(?:projects/)?(\\d+)(?:/|$)");
  if (host == "scratch.mit.edu" || host == "turbowarp.org") {
    // TurboWarp also opens files, with their address behind the question mark.
    if (auto file = QUrlQuery(url).queryItemValue("project_url", QUrl::FullyDecoded); !file.isEmpty())
      return projectLink(isWebAddress(file) ? file : "https://" + file);
    if (auto m = inPath.match(path); m.hasMatch())
      return {m.captured(1), {}};
    if (auto m = number.match(url.fragment()); m.hasMatch())
      return {m.captured(1), {}};
    return {};
  }
  // Pages that show a file, and where the file itself is.
  if (host == "github.com") {
    static const QRegularExpression blob("^/([^/]+/[^/]+)/blob/(.+)$");
    if (auto m = blob.match(path); m.hasMatch())
      url.setPath("/" + m.captured(1) + "/raw/" + m.captured(2));
  } else if (host == "dropbox.com") {
    QUrlQuery q(url);
    q.removeAllQueryItems("dl");
    q.addQueryItem("dl", "1");
    url.setQuery(q);
  } else if (host == "drive.google.com") {
    static const QRegularExpression page("^/file/d/([^/]+)");
    if (auto m = page.match(path); m.hasMatch())
      url = QUrl("https://drive.usercontent.google.com/download?export=download&confirm=t&id=" + m.captured(1));
  }
  return {{}, url};
}
static Project scratchProject(const QByteArray &json, Downloader &load, QWidget *parent) {
  auto p = Project::from(json, std::make_shared<Assets>());
  QStringList keys, addresses;
  static const QRegularExpression plain("^[0-9a-fA-F]{32}\\.\\w+$");
  for (auto &key : p.refs())
    if (plain.match(key).hasMatch()) {
      keys << key;
      addresses << "https://assets.scratch.mit.edu/internalapi/asset/" + key + "/get/";
    }
  int got = 0;
  load.all(addresses, [&](int i, const QByteArray &data) {
    p.assets->add(keys[i], data);
    ++got;
  });
  if (got < keys.size() && parent)
    QMessageBox::warning(parent, T("Open from a web address"),
                         T("%1 costumes or sounds could not be downloaded. They are empty.").arg(keys.size() - got));
  return p;
}
Project openLink(const QString &text, QWidget *parent, QString &title) {
  auto link = projectLink(text);
  if (!link.ok())
    throw QString(T("This is not the address of a project."));
  Downloader load(parent);
  if (!link.scratchId.isEmpty()) {
    QByteArray about;
    load.all({"https://api.scratch.mit.edu/projects/" + link.scratchId}, [&](int, const QByteArray &data) { about = data; });
    auto info = QJsonDocument::fromJson(about).object();
    auto token = info["project_token"].toString();
    if (token.isEmpty())
      throw QString(T("Scratch did not provide this project. Only shared projects can be opened, and Scratch has to be reachable."));
    title = info["title"].toString();
    return scratchProject(load.get("https://projects.scratch.mit.edu/" + link.scratchId + "?token=" + token), load, parent);
  }
  auto data = load.get(link.file.toString(QUrl::FullyEncoded));
  title = QFileInfo(link.file.path()).completeBaseName();
  if (title.isEmpty())
    title = T("Project");
  if (data.trimmed().startsWith('{'))
    return scratchProject(data, load, parent);
  if (!data.startsWith("PK"))
    throw QString(T("The address leads to a web page or another kind of file, not to a project."));
  // The archive stays open, so its file is only needed for a moment.
  QTemporaryDir dir;
  QFile f(dir.filePath("project.sb3"));
  if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size())
    throw f.errorString();
  f.close();
  auto p = Project::open(f.fileName());
  p.path.clear(); // saving asks where to
  return p;
}

static const Korean texts{
    {"Downloading...", "내려받는 중..."},
    {"Open from a web address", "웹 주소로 열기"},
    {"Open from a web address...", "웹 주소로 열기..."},
    {"Address of an .sb3 file, or the address or number of a shared Scratch project:", ".sb3 파일 주소, 또는 공유된 스크래치 프로젝트의 주소나 번호:"},
    {"This is not the address of a project.", "프로젝트 주소가 아닙니다."},
    {"%1 costumes or sounds could not be downloaded. They are empty.", "모양이나 소리 %1개를 내려받지 못했습니다. 비어 있는 채로 엽니다."},
    {"Scratch did not provide this project. Only shared projects can be opened, and Scratch has to be reachable.", "스크래치에서 이 프로젝트를 받지 못했습니다. 공유된 프로젝트만 열 수 있고, 스크래치 사이트에 연결되어야 합니다."},
    {"The address leads to a web page or another kind of file, not to a project.", "이 주소는 프로젝트가 아니라 웹 페이지나 다른 종류의 파일입니다."},
};
