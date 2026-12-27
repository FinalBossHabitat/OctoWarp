#pragma once
#include "lang.h"
#include "specs.h"
#include "ui.h"

struct BlockView;
struct ViewItem {
  enum Kind { Label, Icon, Literal, Menu, FieldMenu, BoolSlot, Child, Stmt, Arg }
      kind = Label;
  QString text, name;  // display text, input or field name
  QString shadow;      // id of a menu shadow block
  QString source;      // options for menus
  int literal = 0;
  QColor swatch;
  QRectF rect;         // relative to the block
  int row = 0;
  BlockView *child = nullptr;
};
struct BlockView {
  QString id, op;
  const BlockSpec *spec = nullptr;
  const Category *cat = nullptr;
  Shape shape = Shape::Command;
  bool loop = false, prototype = false, definition = false, marker = false,
       dim = false;
  QVector<ViewItem> items;
  QPointF pos; // relative to the script origin
  double w = 0, h = 0;
  QVector<double> rowTop, rowHeight;
  BlockView *next = nullptr, *parent = nullptr;
  QString parentInput; // empty when attached through "next"
  QPainterPath path;
  bool reporter() const {
    return shape == Shape::Reporter || shape == Shape::Boolean;
  }
  bool hasStmt() const {
    for (auto &i : items)
      if (i.kind == ViewItem::Stmt)
        return true;
    return false;
  }
  QRectF rect() const { return {pos.x(), pos.y(), w, h}; }
};
// A connected group of blocks laid out for drawing.
struct ScriptView {
  QString root;
  QPointF pos;
  QRectF bounds; // relative to pos
  std::vector<std::unique_ptr<BlockView>> all;
  BlockView *head = nullptr;
  QHash<QString, BlockView *> byId;

  static std::shared_ptr<ScriptView> build(const Obj &blocks, const QString &id,
                                           const QSet<QString> &markers = {});
  // Only blocks touching the visible area, given relative to pos, are drawn.
  void paint(QPainter &p, const QString &selected = {}, bool glow = false,
             const QRectF &visible = {}) const;
  BlockView *hit(QPointF local) const;
  BlockView *find(const QString &id) const;
  // First input or field under the point, if any.
  static ViewItem *itemAt(BlockView *b, QPointF local);
};
using ScriptP = std::shared_ptr<ScriptView>;

double textWidth(const QString &s);
QString menuLabel(const QString &source, const QString &value);
QHash<QString, QString> &dataNames(); // of the shown sprite, for menus that store ids
QPainterPath reporterPath(Shape shape, double w, double h);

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
