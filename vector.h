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
  QVector<int> groups; // outermost first
  // Text and raw items keep a transform instead.
  QTransform matrix;
  QString text, family;
  double fontSize = 24;
  bool bold = false, italic = false;
  int align = 0; // of text around its position: left, middle, right
  QString blend; // CSS name, empty for normal
  QByteArray raw; // SVG fragment that is kept as it is
  QRectF rawBox;
  std::shared_ptr<QSvgRenderer> svg;

  QPainterPath outline() const; // clickable area
  QRectF bounds() const;        // including the stroke
  void transform(const QTransform &t);
  void paint(QPainter &p) const;
  QFont font() const;
};
struct VecDoc {
  QVector<VecItem> items;
  static VecDoc parse(const QByteArray &svg, QPointF center);
  // With a number of decimals, paths are written as compactly as possible.
  QByteArray write(QPointF &center, int decimals = -1) const;
  QRectF bounds() const;
  void paint(QPainter &p) const;
};
// The area a costume covers: its view box or, without one, its drawn content.
QRectF svgBox(const QByteArray &svg, const QSvgRenderer &loaded);
QPainterPath parsePathData(const QString &d);
QString pathData(const QPainterPath &p);
QPainter::CompositionMode blendMode(const QString &css);
QString shortPathData(const QPainterPath &p, int decimals);
