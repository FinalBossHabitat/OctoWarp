#pragma once
#include "project/project.h"
#include "runtime/web.h"

class QWidget;

// A single portable filename for the save dialog.
QString suggestedFileName(QString name);

// Downloads that the user asked for. With a parent, a window shows the
// progress and can cancel. Failures and cancelling throw a QString, which is
// empty when the user cancelled.
class Downloader {
public:
  explicit Downloader(QWidget *parent) : parent(parent) { web.trusted = true; }
  QByteArray get(const QString &address);
  // Loads several files at once and hands over those that arrived.
  void all(const QStringList &addresses, const std::function<void(int, const QByteArray &)> &arrived);

private:
  QWidget *parent;
  Web web;
};

// What a pasted address or project number leads to.
struct ProjectLink {
  QString scratchId; // a shared project on scratch.mit.edu
  QUrl file;         // or a file to download
  bool ok() const { return !scratchId.isEmpty() || file.isValid(); }
};
ProjectLink projectLink(const QString &text);
bool isWebAddress(const QString &text);
Project openLink(const QString &text, QWidget *parent, QString &title);
