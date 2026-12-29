#pragma once
#include <QtSvg/QSvgRenderer>
#include <QtWidgets>

// An editable drawing. Coordinates are stage units with the rotation centre at
// the origin.
struct VecItem {
  enum Kind { Path, Text, Raw } kind = Path;
  QPainterPath path; // transforms are baked in
  QBrush fill{Qt::NoBrush};
  QPen stroke{Qt::NoPen};
  double opacity = 1;
  bool hidden = false;
  QString label; // name in the list of layers
  QVector<int> groups; // outermost first
  // Text and raw items keep a transform instead.
  QTransform matrix;
  QString text, family;
  double fontSize = 24, leading = 0; // distance of lines, 0 for the usual one
  int weight = 400; // as in CSS: 700 is bold
  bool italic = false;
  int align = 0; // of text around its position: left, middle, right
  QString blend; // CSS name, empty for normal
  QPainterPath clip; // the only part that shows, empty for everything
  QByteArray raw; // SVG fragment that is kept as it is
  QRectF rawBox;
  std::shared_ptr<QSvgRenderer> svg;
  QImage picture; // of a raw <image>
  mutable QImage shown; // the same at the size it was last drawn

  QPainterPath outline() const; // clickable area
  QRectF bounds() const;        // including the stroke
  void transform(const QTransform &t);
  void paint(QPainter &p) const;
  bool bold() const { return weight >= 600; }
  void setBold(bool on) {
    if (on != bold())
      weight = on ? 700 : 400;
  }
  QFont font(bool *thicken = nullptr) const; // thicken: whether the letters have to be made bold
  double lineHeight() const { return leading > 0 ? leading : fontSize * 1.2; }
  double advance(const QString &line) const;
  QPainterPath textPath() const; // before the transform
};
QBrush movedBrush(const QBrush &b, const QTransform &t);
struct VecDoc {
  QVector<VecItem> items;
  QHash<int, QString> groupNames;
  static VecDoc parse(const QByteArray &svg, QPointF center);
  // With a number of decimals, paths are written as compactly as possible.
  QByteArray write(QPointF &center, int decimals = -1) const;
  QRectF bounds() const;
  void paint(QPainter &p) const;
};
// The drawing in the form the renderer understands: it skips nested <svg>
// elements and knows blend modes only as an attribute.
QByteArray readySvg(const QByteArray &svg);
// The area a costume covers: its view box or, without one, its drawn content.
QRectF svgBox(const QByteArray &svg, const QSvgRenderer &loaded);
// A drawing that is only shown. Qt's renderer steps in for what VecDoc cannot
// take apart; on its own it runs lines of text together and drops shapes.
struct SvgArt {
  VecDoc doc;
  std::shared_ptr<QSvgRenderer> svg;
  QRectF box;
  bool valid = false;
  static SvgArt load(const QByteArray &data);
  void render(QPainter &p, const QRectF &target) const;
};
QPainterPath parsePathData(const QString &d);
QString svgNumber(double v); // with up to three decimals
QString pathData(const QPainterPath &p);
QPainter::CompositionMode blendMode(const QString &css);
QString shortPathData(const QPainterPath &p, int decimals);
