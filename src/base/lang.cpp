#include "base/lang.h"
#include <QHash>

static QHash<QString, QString> &table() {
  static QHash<QString, QString> t;
  return t;
}
static bool korean = false;
bool isKorean() { return korean; }
void setKorean(bool on) { korean = on; }
QString T(const QString &s) { return korean ? table().value(s, s) : s; }
QString T(const char *s) { return T(QString::fromUtf8(s)); }
Korean::Korean(std::initializer_list<std::pair<const char *, const char *>> list) {
  for (auto &[en, ko] : list)
    table()[QString::fromUtf8(en)] = QString::fromUtf8(ko);
}
