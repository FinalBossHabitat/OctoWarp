#include "runtime/web.h"
#include <QtNetwork>

static constexpr qint64 fileLimit = 256ll * 1024 * 1024;
static const QString failed = "Failed to fetch";

Web::Web() = default;
Web::~Web() {
  for (auto r : replies) {
    r->disconnect(this);
    r->abort();
  }
}
QString Web::siteOf(const QUrl &url) {
  return url.scheme() + "://" + url.host() + (url.port() > 0 ? ":" + QString::number(url.port()) : QString());
}
Web::Job Web::get(const QString &address, int tries) {
  QUrl url(address.trimmed());
  if (auto job = ready.take(url.toString())) {
    if (queue.removeOne(url.toString()))
      begin({job, url, tries, round});
    return job;
  }
  auto job = std::make_shared<Download>();
  begin({job, url, tries, round});
  return job;
}
void Web::early(const QStringList &addresses) {
  queue.clear();
  ready.clear();
  for (auto &a : addresses) {
    auto name = QUrl(a).toString();
    if (name.isEmpty() || ready.contains(name))
      continue;
    ready[name] = std::make_shared<Download>();
    queue << name;
  }
  nextEarly();
}
void Web::nextEarly() {
  while (running < 4 && !queue.isEmpty()) {
    auto name = queue.takeFirst();
    auto job = ready.value(name);
    ++running;
    job->then = [this, now = round] {
      if (now != round)
        return;
      --running;
      nextEarly();
    };
    begin({job, QUrl(name), 3, round});
  }
}
void Web::end(const Job &job, const QString &error) {
  if (job->done)
    return;
  job->error = error;
  job->done = true;
  // Later, as this can happen while the block that asked is still running.
  if (auto then = std::exchange(job->then, nullptr))
    QMetaObject::invokeMethod(this, then, Qt::QueuedConnection);
}
void Web::begin(const Work &w) {
  if (!w.url.isValid() || w.url.host().isEmpty() || !w.url.userInfo().isEmpty() ||
      (w.url.scheme() != "https" && w.url.scheme() != "http"))
    return end(w.job, failed);
  if (trusted)
    return start(w);
  if (!on) {
    if (refused || !asks)
      return end(w.job, failed);
    held << w;
    if (!std::exchange(askedOn, true))
      emit onWanted();
    return;
  }
  auto site = siteOf(w.url);
  if (auto it = answers.constFind(site); it != answers.constEnd()) {
    if (*it)
      start(w);
    else
      end(w.job, failed);
  } else if (!asks)
    end(w.job, failed);
  else {
    held << w;
    if (!asked.contains(site)) {
      asked << site;
      emit siteWanted(site);
    }
  }
}
void Web::answerOn(bool yes) {
  on = yes;
  refused = !yes;
  askedOn = false;
  for (auto &w : std::exchange(held, {}))
    begin(w);
}
void Web::answer(const QString &site, bool yes) {
  answers[site] = yes;
  asked.remove(site);
  for (auto &w : std::exchange(held, {}))
    begin(w);
}
void Web::reset() {
  ++round;
  running = 0;
  queue.clear();
  ready.clear();
  answers.clear();
  asked.clear();
  askedOn = refused = false;
  for (auto &w : std::exchange(held, {}))
    end(w.job, failed);
  for (auto r : QList(replies))
    r->abort();
}
void Web::start(const Work &w) {
  if (!net) {
    net = new QNetworkAccessManager(this);
    net->setRedirectPolicy(QNetworkRequest::ManualRedirectPolicy);
    // Files that did not change are not sent again.
    auto cache = new QNetworkDiskCache(net);
    cache->setCacheDirectory(QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + "/OctoWarp/web");
    cache->setMaximumCacheSize(512ll * 1024 * 1024);
    net->setCache(cache);
  }
  // Nothing about the user or the computer goes along.
  QNetworkRequest q(w.url);
  q.setHeader(QNetworkRequest::UserAgentHeader, "OctoWarp");
  q.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
  q.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
  q.setAttribute(QNetworkRequest::AuthenticationReuseAttribute, QNetworkRequest::Manual);
  q.setTransferTimeout(30000); // without any data
  auto r = net->get(q);
  replies << r;
  auto big = [r, job = w.job](qint64 have, qint64 all) {
    job->have = have;
    job->all = all;
    if (have > fileLimit || all > fileLimit)
      r->abort();
  };
  connect(r, &QNetworkReply::downloadProgress, r, big);
  connect(r, &QNetworkReply::finished, this, [this, w, r] { finished(w, r); });
}
void Web::finished(const Work &w, QNetworkReply *r) {
  replies.removeOne(r);
  r->deleteLater();
  if (w.round != round)
    return end(w.job, failed);
  auto &d = *w.job;
  d.status = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
  d.reason = r->attribute(QNetworkRequest::HttpReasonPhraseAttribute).toString();
  if (auto to = r->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl(); d.status >= 300 && d.status < 400 && !to.isEmpty()) {
    auto next = w;
    next.url = w.url.resolved(to);
    if (++next.hops > 10 || (w.url.scheme() == "https" && next.url.scheme() != "https"))
      return end(w.job, failed);
    return begin(next); // another site is asked about as well
  }
  bool late = r->error() == QNetworkReply::OperationCanceledError || r->error() == QNetworkReply::TimeoutError;
  if (d.status < 200 || (late && r->error() != QNetworkReply::NoError)) {
    d.retry = true;
    d.error = late ? "timeout" : failed;
  } else if (d.status >= 300) {
    d.retry = d.status >= 500 || d.status == 429;
    d.error = QString("HTTP %1 %2").arg(d.status).arg(d.reason).trimmed();
  } else {
    d.data = r->readAll();
    d.type = r->header(QNetworkRequest::ContentTypeHeader).toString().section(';', 0, 0).trimmed().toLower();
    return end(w.job);
  }
  if (d.retry && w.tries > 1) {
    auto again = w;
    --again.tries;
    QTimer::singleShot(500 * (4 - qMin(w.tries, 3)), this, [this, again] {
      if (again.round == round)
        begin(again);
      else
        end(again.job, failed);
    });
    return;
  }
  end(w.job, d.error);
}
