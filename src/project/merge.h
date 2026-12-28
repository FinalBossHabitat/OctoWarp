#pragma once
#include "project/project.h"

// Brings together two versions of a project that both came from `base`.
// Changes to different sprites, scripts, variables, costumes or settings are
// combined. Where both changed the same thing, `mine` counts unless the
// conflict's key is in `theirs`.
struct MergeConflict {
  QString key;    // the same each time the same versions are merged
  QString sprite; // empty for the project itself
  QString kind;   // "blocks", "variables", "costumes", ... or the name of a setting
  QString name;   // of the variable or costume, or the opcode a script starts with
};
Project mergeProjects(const Project &base, const Project &mine, const Project &theirs, const QSet<QString> &takeTheirs,
                      QVector<MergeConflict> &conflicts);
