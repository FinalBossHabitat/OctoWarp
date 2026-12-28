#pragma once
#include "project/project.h"
#include <QColor>

enum class Shape { Command, Hat, Cap, Reporter, Boolean };

struct Part {
  enum Kind { Label, Icon, Input, Bool, Stmt, Field } kind = Label;
  QString text;    // label text or icon name
  QString name;    // input or field name
  int literal = 0; // SB3 primitive number for typed inputs
  QString value;   // default literal, menu value or option
  QString menu;    // shadow opcode for menu inputs
  QString options; // "Label=VALUE|..." or a "$source"
};
struct BlockSpec {
  QString op, category;
  Shape shape = Shape::Command;
  QVector<Part> parts, english; // parts follow the selected language
  bool spriteOnly = false, stageOnly = false, monitor = false, hidden = false,
       loop = false;
  const Part *part(const QString &name) const;
  bool isC() const;
};
struct Category {
  QString id, name;
  QColor primary, secondary, tertiary;
  QStringList palette; // opcodes, "-" for a gap
  bool extension = false;
};
struct MenuSpec {
  QString op, field, options, category;
};

const BlockSpec *findSpec(const QString &op);
const MenuSpec *findMenu(const QString &op);
const Category &categoryOf(const QString &op);
const Category *findCategory(const QString &id);
const QVector<Category *> &categories();
QVector<QPair<QString, QString>> splitOptions(const QString &options);
void setBlockTheme(const QString &theme); // "three", "contrast" or "dark"

// Registers "FLAGS SHAPE opcode message" lines.
void defineCategory(const QString &id, const QString &name, QColor primary,
                    const QString &lines, bool extension);
void defineMenu(const MenuSpec &menu);
void removeCategory(const QString &id);
void defineNatives(); // blocks of popular extensions that OctoWarp has built in
bool isNative(const QString &category);
void localizeBlocks(); // call after changing the language
QString koreanMessage(const QString &opcode);

// Builds a block's JSON (without position) plus its shadow blocks.
Obj instantiate(const BlockSpec &spec, const QString &id, Obj &extra);

struct ProcInfo {
  QString code;
  QStringList ids, names, defaults;
  bool warp = false;
  static ProcInfo from(const Obj &mutation);
  Obj mutation(bool prototype) const;
};
