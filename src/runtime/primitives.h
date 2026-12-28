#pragma once
#include "runtime/vm.h"

// Shared by the files that define primitives, the native code behind blocks.
#define DO []([[maybe_unused]] Ctx & c, [[maybe_unused]] Value * a) -> Value

// Each adds the blocks of one area. addNativePrimitives also calls the last three.
void addTablePrimitives(QHash<QString, PrimDef> &table);
void addNativePrimitives(QHash<QString, PrimDef> &table);
void addLookPrimitives(QHash<QString, PrimDef> &table);
void addJsonPrimitives(QHash<QString, PrimDef> &table);
void addAssetPrimitives(QHash<QString, PrimDef> &table);
