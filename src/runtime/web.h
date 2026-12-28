#pragma once
#include <QtCore>
#include <functional>

class QNetworkAccessManager;
class QNetworkReply;

// Files that a running project loads from the web. This is off unless the user
// turned it on, and every site is asked about once per opened project.
class Web : public QObject {
  Q_OBJECT
public:
  struct Download {
    bool done = false, retry = false;
    int status = 0;
    qint64 have = 0, all = 0; // bytes
    QByteArray data;
    QString type, reason, error; // error is empty when all went well
    std::function<void()> then;
    bool ok() const { return done && error.isEmpty(); }
  };
  using Job = std::shared_ptr<Download>;

  bool on = false;
  bool asks = false; // somebody answers the questions below
  bool trusted = false; // the user asked for these files, so nothing is asked

  Web();
  ~Web() override;
  Job get(const QString &address, int tries = 1);
  // Starts loading before the files are needed; get() then takes these over.
  void early(const QStringList &addresses);
  void answerOn(bool yes);
  void answer(const QString &site, bool yes);
  void reset(); // for a new project
  static QString siteOf(const QUrl &url);

signals:
  void onWanted();
  void siteWanted(QString site);

private:
  struct Work {
    Job job;
    QUrl url;
    int tries = 1, round = 0, hops = 0;
  };
  void begin(const Work &w);
  void start(const Work &w);
  void finished(const Work &w, QNetworkReply *r);
  void end(const Job &job, const QString &error = {});
  void nextEarly();
  QNetworkAccessManager *net = nullptr;
  QList<QNetworkReply *> replies;
  QList<Work> held; // waiting for an answer
  QHash<QString, bool> answers;
  QSet<QString> asked;
  bool askedOn = false, refused = false;
  QHash<QString, Job> ready;
  QStringList queue;
  int running = 0, round = 0;
};
