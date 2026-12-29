#pragma once
#include <QStringList>

// Projects name fonts that this computer may not have, or has under another
// name. These functions find the best stand-in.

// The fonts Scratch and TurboWarp bring along. They are part of the program, so
// these names look the same on every computer.
void loadScratchFonts();
// The families for "Sans Serif", "Handwriting" and so on. Empty for other names.
QStringList scratchFamilies(const QString &name);

// Names for a font inside the project file or, without a file, what the
// project wants when the font is missing.
void useProjectFont(const QString &name, const QString &family, const QString &fallback);
void forgetProjectFonts();
// The families to try for a name, best first. Empty for "Sans Serif" and the like.
QStringList fontFamilies(const QString &name);
// Whether the font itself, or the same design under another name, is there.
bool haveFont(const QString &name);
