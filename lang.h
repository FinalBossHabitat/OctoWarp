#pragma once
#include <QString>
#include <initializer_list>
#include <utility>

// The interface is written in English. T() returns the Korean text when Korean
// is selected and one is known, and the English text otherwise.
QString T(const char *english);
QString T(const QString &english);
bool isKorean();
void setKorean(bool on);
// Adds Korean texts; call it from a static initialiser next to the strings.
struct Korean {
  Korean(std::initializer_list<std::pair<const char *, const char *>> list);
};
