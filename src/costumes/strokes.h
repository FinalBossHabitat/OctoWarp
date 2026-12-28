#pragma once
#include <QPainterPath>
#include <QVector>

// Turns drawn trails into paths with few points.

// A smooth line through the trail that strays from it by at most `error`.
QPainterPath curveThrough(const QVector<QPointF> &trail, double error);
// The same areas with as few points as possible, so that they are easy to reshape.
QPainterPath refit(const QPainterPath &path, double error);
// The shape brush: an ellipse or a polygon if the outline is close to one, else
// a smooth outline that keeps its corners.
QPainterPath cleanShape(const QVector<QPointF> &trail, double zoom);
