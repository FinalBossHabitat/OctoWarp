#include "drawing/fonts.h"
#include <QCryptographicHash>
#include <QFontDatabase>
#include <QGlyphRun>
#include <QHash>
#include <QRawFont>
#include <QReadWriteLock>
#include <QRegularExpression>
#include <QTextLayout>
#include <QtEndian>
#include <cmath>

namespace {
struct Named {
  QString family, fallback;
};
QReadWriteLock lock;
QHash<QString, Named> &named() {
  static QHash<QString, Named> all;
  return all;
}
// Whether the families, best first, have bold letters of their own.
QHash<QStringList, bool> &boldKnown() {
  static QHash<QStringList, bool> all;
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
// The tables of a font file. Empty for files that are packed in another way.
QMap<QByteArray, QByteArray> fontTables(const QByteArray &d) {
  auto u16 = [&](qsizetype at) { return at + 2 <= d.size() ? qFromBigEndian<quint16>(d.constData() + at) : quint16(0); };
  auto u32 = [&](qsizetype at) { return at + 4 <= d.size() ? qFromBigEndian<quint32>(d.constData() + at) : quint32(0); };
  QMap<QByteArray, QByteArray> out;
  bool woff = d.startsWith("wOFF");
  if (!woff && !d.startsWith("OTTO") && !d.startsWith("true") && u32(0) != 0x10000)
    return out;
  int count = u16(woff ? 12 : 4);
  for (int i = 0; i < count; ++i) {
    qsizetype at = woff ? 44 + i * 20 : 12 + i * 16;
    qsizetype from = u32(at + (woff ? 4 : 8)), size = u32(at + (woff ? 8 : 12)), full = woff ? u32(at + 12) : size;
    if (at + 16 > d.size() || from + size > d.size() || full > 256 * 1024 * 1024)
      return {};
    auto part = d.mid(from, size);
    if (size < full) {
      QByteArray head(4, 0);
      qToBigEndian(quint32(full), head.data());
      part = qUncompress(head + part);
    }
    if (part.size() != full)
      return {};
    out[d.mid(at, 4)] = part;
  }
  return out;
}
template <class T> void put(QByteArray &to, T v) {
  char b[sizeof(T)];
  qToBigEndian(v, b);
  to.append(b, sizeof(T));
}
// The same font under another family. Empty when that cannot be done.
QByteArray renamedFont(const QByteArray &data, const QString &family) {
  auto tables = fontTables(data);
  auto old = tables.value("name");
  if (old.size() < 6 || tables.value("head").size() < 12)
    return {};
  auto u16 = [&](qsizetype at) { return at + 2 <= old.size() ? qFromBigEndian<quint16>(old.constData() + at) : quint16(0); };
  struct Name {
    quint16 platform, encoding, language, id;
    QByteArray text;
  };
  QVector<Name> names;
  for (int i = 0; i < u16(2); ++i) {
    qsizetype at = 6 + i * 12;
    static const QSet<int> replaced{1, 3, 4, 6, 16, 17, 18, 20, 21, 22, 25};
    // Languages from 0x8000 on point to a list that is not kept.
    if (at + 12 <= old.size() && !replaced.contains(u16(at + 6)) && u16(at + 4) < 0x8000)
      names << Name{u16(at), u16(at + 2), u16(at + 4), u16(at + 6), old.mid(u16(4) + u16(at + 10), u16(at + 8))};
  }
  QByteArray wide;
  for (auto c : family)
    put(wide, quint16(c.unicode()));
  for (int id : {1, 3, 4, 6}) {
    names << Name{3, 1, 0x409, quint16(id), wide};
    names << Name{1, 0, 0, quint16(id), family.toLatin1()};
  }
  std::stable_sort(names.begin(), names.end(), [](auto &a, auto &b) {
    return std::tie(a.platform, a.encoding, a.language, a.id) < std::tie(b.platform, b.encoding, b.language, b.id);
  });
  QByteArray table, texts;
  put(table, quint16(0));
  put(table, quint16(names.size()));
  put(table, quint16(6 + names.size() * 12));
  for (auto &n : names) {
    if (texts.size() + n.text.size() > 0xffff)
      return {};
    for (auto v : {n.platform, n.encoding, n.language, n.id, quint16(n.text.size()), quint16(texts.size())})
      put(table, v);
    texts += n.text;
  }
  tables["name"] = table + texts;
  tables.remove("DSIG"); // signs the old names
  auto sum = [](const QByteArray &d) {
    quint32 s = 0;
    for (qsizetype i = 0; i + 4 <= d.size(); i += 4)
      s += qFromBigEndian<quint32>(d.constData() + i);
    return s;
  };
  std::fill_n(tables["head"].data() + 8, 4, 0);
  int count = int(tables.size()), power = 0;
  while (2 << power <= count)
    ++power;
  QByteArray out, body;
  put(out, tables.contains("CFF ") || tables.contains("CFF2") ? quint32(0x4f54544f) : quint32(0x10000));
  put(out, quint16(count));
  put(out, quint16(16 << power));
  put(out, quint16(power));
  put(out, quint16(count * 16 - (16 << power)));
  qsizetype start = 12 + count * 16, head = 0;
  for (auto it = tables.cbegin(); it != tables.cend(); ++it) {
    auto part = it.value();
    part.append((4 - part.size() % 4) % 4, 0);
    if (it.key() == "head")
      head = start + body.size();
    out += it.key();
    put(out, sum(part));
    put(out, quint32(start + body.size()));
    put(out, quint32(it.value().size()));
    body += part;
  }
  out += body;
  qToBigEndian(quint32(0xb1b0afba - sum(out)), out.data() + head + 8);
  return out;
}
// Moves the edges of a letter outwards, so that every stem gets wider by `extra`.
QPainterPath thicker(const QPainterPath &letter, double extra) {
  QVector<QPainterPath::Element> all;
  for (int i = 0; i < letter.elementCount(); ++i)
    all << letter.elementAt(i);
  QVector<std::pair<int, int>> parts; // from, to
  for (int i = 0; i < all.size(); ++i)
    if (all[i].isMoveTo())
      parts << std::pair{i, i + 1};
    else if (!parts.isEmpty())
      parts.last().second = i + 1;
  double area = 0; // its sign tells on which side of the edges the ink is
  for (auto [from, to] : parts)
    for (int i = from, j = to - 1; i < to; j = i++)
      area += all[j].x * all[i].y - all[i].x * all[j].y;
  double side = area > 0 ? 1 : -1;
  auto moved = all;
  for (auto [from, to] : parts) {
    // Neighbours at the same place move together.
    QVector<QPointF> at;
    QVector<int> which;
    for (int i = from; i < to; ++i) {
      if (at.isEmpty() || QLineF(at.last(), all[i]).length() > 1e-6)
        at << QPointF(all[i]);
      which << int(at.size()) - 1;
    }
    if (at.size() > 1 && QLineF(at.first(), at.last()).length() <= 1e-6) {
      for (auto &w : which)
        if (w == at.size() - 1)
          w = 0;
      at.removeLast();
    }
    int n = int(at.size());
    if (n < 3)
      continue;
    QVector<QPointF> to2(at);
    for (int i = 0; i < n; ++i) {
      QLineF in(at[(i + n - 1) % n], at[i]), out(at[i], at[(i + 1) % n]);
      double a = in.length(), b = out.length();
      QPointF u = (in.p2() - in.p1()) / a, v = (out.p2() - out.p1()) / b;
      double d = QPointF::dotProduct(u, v);
      if (d < -.94) // turns back on itself
        continue;
      // Sharp corners do not run further than their edges are long.
      double turn = std::fabs(u.x() * v.y() - u.y() * v.x()), l = qMin(a, b), half = extra / 2;
      double k = half * turn <= l * (1 + d) ? half / (1 + d) : l / turn;
      to2[i] += QPointF(u.y() + v.y(), -u.x() - v.x()) * side * k;
    }
    for (int i = from; i < to; ++i) {
      moved[i].x = to2[which[i - from]].x();
      moved[i].y = to2[which[i - from]].y();
    }
  }
  QPainterPath out;
  out.setFillRule(Qt::WindingFill);
  for (int i = 0; i < moved.size(); ++i)
    if (moved[i].isMoveTo())
      out.moveTo(moved[i]);
    else if (moved[i].isLineTo())
      out.lineTo(moved[i]);
    else if (moved[i].isCurveTo() && i + 2 < moved.size()) {
      out.cubicTo(moved[i], moved[i + 1], moved[i + 2]);
      i += 2;
    }
  return out;
}
} // namespace

AddedFont addFontData(const QByteArray &data) {
  AddedFont f;
  auto own = "OctoWarp " + QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Md5).toHex().left(16));
  if (auto renamed = renamedFont(data, own); !renamed.isEmpty())
    f.id = QFontDatabase::addApplicationFontFromData(renamed);
  if (f.id >= 0)
    f.title = QRawFont(data, 16).familyName();
  else
    f.id = QFontDatabase::addApplicationFontFromData(data);
  f.family = QFontDatabase::applicationFontFamilies(f.id).value(0);
  if (f.title.isEmpty())
    f.title = f.family;
  return f;
}
bool chooseWeight(QFont &f, int weight) {
  bool fake = false;
  if (weight >= 600) {
    auto families = f.families();
    QReadLocker l(&lock);
    auto known = boldKnown().constFind(families);
    if (known != boldKnown().constEnd())
      fake = !*known;
    else {
      l.unlock();
      bool has = false;
      for (auto &family : families)
        if (QFontDatabase::hasFamily(family)) {
          for (auto &style : QFontDatabase::styles(family))
            has |= QFontDatabase::weight(family, style) >= 600;
          break;
        }
      QWriteLocker w(&lock);
      boldKnown()[families] = has;
      fake = !has;
    }
  }
  f.setWeight(fake ? QFont::Normal : QFont::Weight(qBound(1, weight, 1000)));
  return fake;
}
QPainterPath boldText(const QFont &f, const QString &line) {
  QPainterPath out;
  out.setFillRule(Qt::WindingFill);
  QTextLayout t(line, f);
  t.beginLayout();
  auto l = t.createLine();
  if (l.isValid())
    l.setNumColumns(int(line.size()));
  t.endLayout();
  if (!l.isValid())
    return out;
  for (auto &run : t.glyphRuns()) {
    auto font = run.rawFont();
    auto glyphs = run.glyphIndexes();
    auto at = run.positions();
    for (qsizetype i = 0; i < glyphs.size(); ++i)
      out.addPath(thicker(font.pathForGlyph(glyphs[i]), font.pixelSize() / 24).translated(at[i] - QPointF(0, l.y() + l.ascent())));
  }
  return out;
}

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
  boldKnown().clear();
}
void forgetProjectFonts() {
  QWriteLocker l(&lock);
  named().clear();
  boldKnown().clear();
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
  if (auto builtIn = scratchFamilies(own.fallback); !builtIn.isEmpty())
    out << builtIn;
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
