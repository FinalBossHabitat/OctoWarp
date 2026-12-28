#pragma once
#include "blocks/specs.h"
#include <QPointF>

// Editing operations on a target's blocks.
namespace blocks {
QString top(const Obj &all, QString id);
QSet<QString> changes(const Obj &a, const Obj &b); // ids that differ
void collect(const Obj &all, const QString &id, QStringList &out,
             bool following);
QString tail(const Obj &all, QString id);
bool capped(const Obj &all, const QString &id); // nothing may follow this block
bool isHat(const Obj &all, const QString &id);
void detach(Obj &all, const QString &id, bool single = false);
void placeTop(Obj &all, const QString &id, QPointF at);
void attachNext(Obj &all, const QString &after, const QString &id);
void attachInput(Obj &all, const QString &parent, const QString &name,
                 const QString &id);
void attachStmt(Obj &all, const QString &parent, const QString &name,
                const QString &id);
void attachAbove(Obj &all, const QString &target, const QString &id, QPointF at);
void remove(Obj &all, const QString &id, bool following);
Obj extract(const Obj &all, const QString &id, bool following); // with new ids
QString rootOf(const Obj &part);
} // namespace blocks
