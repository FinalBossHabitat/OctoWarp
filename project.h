#pragma once
#include <QImage>
#include <QtCore>
using Obj = QJsonObject;
using Arr = QJsonArray;
struct Project {
  Obj root;
  QString path;
  QMap<QString, QByteArray> assets;
  qint64 bytes = 0, micros = 0;
  static Project open(QString, bool eager = false);
  static Project demo();
  void save(QString) const;
  Arr targets() const { return root.value("targets").toArray(); }
};
QString costume(Obj);
QHash<QString, QImage> images(Project);
QByteArray assetData(const Project &, QString);
