#pragma once
#include "editor.h"

// Native tools for vector costumes: tidying, tapered lines, shapes from lines
// and text, and changes to many costumes at once.
QByteArray tidySvg(const QByteArray &svg, int decimals);
// Rebuilds the drawing with fewer points. Returns the tidied original when the
// result would not look the same.
QByteArray optimizeSvg(const QByteArray &svg, QPointF &center, int decimals, bool strong, bool dropHidden);
QByteArray recolorSvg(const QByteArray &svg, const std::function<QColor(QColor)> &fn);
QByteArray refontSvg(const QByteArray &svg, const QString &from, const QString &to);
QStringList svgFonts(const QByteArray &svg);

// A line through the points whose half width changes from point to point.
QPainterPath ribbon(const QVector<QPointF> &points, const QVector<double> &half);
QPainterPath flatNib(const QVector<QPointF> &trail, double width);
QPainterPath stamps(const QVector<QPointF> &trail, double width, const QString &shape);
QVector<QPointF> smoothed(QVector<QPointF> points, int amount);
QPainterPath squareSweep(const QVector<QPointF> &trail, double width);
// Ready-made drawings for the shapes tool, by group.
const QVector<QPair<QString, QStringList>> &shapeGroups();
QPainterPath shapeArt(const QString &name);
void outlineLines(QVector<VecItem> &items, QSet<int> &selected);
void outlineText(QVector<VecItem> &items, const QSet<int> &selected);
bool editWidths(QWidget *parent, VecItem &item);
