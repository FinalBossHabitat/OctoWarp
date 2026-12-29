#include "drawing/fonts.h"
#include <QFontDatabase>
#include <QHash>
#include <QReadWriteLock>
#include <QRegularExpression>

namespace {
struct Named {
  QString family, fallback;
};
QReadWriteLock lock;
QHash<QString, Named> &named() {
  static QHash<QString, Named> all;
  return all;
}
const QSet<QString> &generic() {
  static const QSet<QString> all{"sans serif", "sans-serif", "serif", "handwriting", "marker", "curly", "pixel",
                                 "scratch", "monospace", "cursive", "fantasy", "system-ui", "inherit", "initial", "none", ""};
  return all;
}
// The same design under other names.
QStringList twins(const QString &name) {
  static const QHash<QString, QStringList> all = [] {
    QHash<QString, QStringList> t;
    for (QString place : {"KR", "JP", "SC", "TC", "HK"})
      for (QString kind : {"Sans", "Serif"}) {
        QString web = "Noto " + kind + " " + place, desk = "Noto " + kind + " CJK " + place;
        QString adobe = "Source Han " + kind + (place == "JP" ? QString() : " " + place);
        t[web.toLower()] = {desk, adobe};
        t[desk.toLower()] = {web, adobe};
        t[adobe.toLower()] = {desk, web};
      }
    t["arial"] = t["helvetica"] = {"Arial", "Helvetica", "Liberation Sans", "Arimo"};
    t["times new roman"] = {"Liberation Serif", "Tinos"};
    t["courier new"] = {"Liberation Mono", "Cousine"};
    t["나눔고딕"] = {"NanumGothic", "Nanum Gothic"};
    t["nanum gothic"] = t["nanumgothic"] = {"NanumGothic", "Nanum Gothic", "나눔고딕"};
    t["나눔명조"] = {"NanumMyeongjo", "Nanum Myeongjo"};
    t["nanum myeongjo"] = t["nanummyeongjo"] = {"NanumMyeongjo", "Nanum Myeongjo", "나눔명조"};
    t["맑은 고딕"] = {"Malgun Gothic"};
    t["malgun gothic"] = {"맑은 고딕"};
    return t;
  }();
  auto out = all.value(name.toLower());
  // "Pretendard-Regular" is the regular style of "Pretendard".
  static const QRegularExpression style("[- ](Regular|Normal|Book|Roman)$", QRegularExpression::CaseInsensitiveOption);
  if (auto plain = QString(name).remove(style); plain != name && !plain.isEmpty())
    out << plain;
  return out;
}
// Fonts of the same kind, for names that say nothing to this computer.
QStringList cousins(const QString &name) {
  static const QStringList gothic{"Malgun Gothic", "Apple SD Gothic Neo", "Noto Sans CJK KR", "Noto Sans KR", "NanumGothic"};
  static const QStringList myeongjo{"Batang", "AppleMyungjo", "Noto Serif CJK KR", "Noto Serif KR", "NanumMyeongjo"};
  static const QRegularExpression serif("serif|batang|myeongjo|myungjo|gungsuh|바탕|명조|궁서|buri", QRegularExpression::CaseInsensitiveOption);
  static const QRegularExpression sans("sans|gothic|gulim|dotum|고딕|굴림|돋움", QRegularExpression::CaseInsensitiveOption);
  static const QRegularExpression korean("KR$|gothic|gulim|dotum|batang|myeongjo|myungjo|gungsuh|nanum|[가-힣]", QRegularExpression::CaseInsensitiveOption);
  if (!korean.match(name).hasMatch())
    return {};
  if (serif.match(name).hasMatch() && !sans.match(name).hasMatch())
    return myeongjo;
  return sans.match(name).hasMatch() ? gothic : QStringList();
}
} // namespace

static const QHash<QString, QStringList> &scratchFonts() {
  static const QHash<QString, QStringList> all{
      {"sans serif", {"OctoWarp Sans", "Noto Sans", "Segoe UI", "Helvetica", "Arial"}},
      {"serif", {"Source Serif Pro", "Noto Serif", "Times New Roman"}},
      {"handwriting", {"Handlee", "Comic Neue", "Segoe Print"}},
      {"marker", {"Knewave", "Permanent Marker"}},
      {"curly", {"Griffy"}},
      {"pixel", {"Grand9K Pixel"}},
      {"scratch", {"Scratch Savers"}}};
  return all;
}
void loadScratchFonts() {
  for (auto file : {"OctoWarpSans.ttf", "SourceSerifPro.otf", "Handlee.ttf", "Knewave.ttf", "Griffy.ttf", "Grand9KPixel.ttf", "ScratchSavers.ttf"})
    QFontDatabase::addApplicationFont(QString(":/fonts/") + file);
  // For drawings that Qt paints by itself.
  for (auto name : {"Sans Serif", "Serif", "Handwriting", "Marker", "Curly", "Pixel", "Scratch"})
    QFont::insertSubstitutions(name, scratchFamilies(name));
}
QStringList scratchFamilies(const QString &name) { return scratchFonts().value(name.toLower()); }

void useProjectFont(const QString &name, const QString &family, const QString &fallback) {
  QWriteLocker l(&lock);
  named()[name.toLower()] = {family, fallback};
}
void forgetProjectFonts() {
  QWriteLocker l(&lock);
  named().clear();
}
QStringList fontFamilies(const QString &name) {
  if (generic().contains(name.toLower()))
    return {};
  Named own;
  {
    QReadLocker l(&lock);
    own = named().value(name.toLower());
  }
  QStringList out;
  if (!own.family.isEmpty())
    out << own.family;
  out << name << twins(name) << cousins(name);
  if (own.fallback.compare("serif", Qt::CaseInsensitive) == 0)
    out << "Noto Serif" << "Times New Roman";
  else if (!own.fallback.isEmpty() && !generic().contains(own.fallback.toLower()))
    out << own.fallback;
  out.removeDuplicates();
  return out;
}
bool haveFont(const QString &name) {
  if (generic().contains(name.toLower()))
    return true;
  {
    QReadLocker l(&lock);
    if (!named().value(name.toLower()).family.isEmpty())
      return true;
  }
  for (auto &f : QStringList{name} + twins(name))
    if (QFontDatabase::hasFamily(f))
      return true;
  return false;
}
