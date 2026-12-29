#pragma once
#include <QJsonObject>
#include <QVector>

// Optional editor features. Their ids and setting names are the ones TurboWarp
// uses, so a settings file exported there can be loaded here. The defaults come
// from resources/addons.json.
struct AddonSetting {
  const char *key, *label;
  const char *choices = ""; // "value=Label|..." for text settings
  int least = 0, most = 100;
};
struct AddonInfo {
  const char *id, *name, *about;
  QVector<AddonSetting> settings;
};
const QVector<AddonInfo> &addonList(); // the ones this editor implements
bool addonOn(const QString &id);
QJsonValue addonValue(const QString &id, const QString &setting);
// The setting's value, or false while the addon is off.
bool addonFlag(const QString &id, const QString &setting);
void setAddonOn(const QString &id, bool on);
void setAddonValue(const QString &id, const QString &setting, const QJsonValue &v);
QJsonObject savedAddons(const QByteArray &json); // stored settings, with what is new since then
QJsonObject addonSettings();                 // whole file, for exporting
bool importAddons(const QJsonObject &file);  // false when it is not such a file
void resetAddons();

// Parts of the window that people can hide or move. A piece is an addon, or
// one of its settings as in "paint-tools/brush".
bool &arranging(); // everything is shown, to choose from
bool pieceOn(const QString &piece);
inline bool pieceShown(const QString &piece) { return arranging() || pieceOn(piece); }
void setPiece(const QString &piece, bool on);
QString pieceName(const QString &piece);
QStringList piecePlaces(const QString &piece); // where it can stand
QString piecePlace(const QString &piece);
void setPiecePlace(const QString &piece, const QString &place);
// The keys of a row in the order that people gave it.
QStringList orderRow(const QString &row, const QStringList &usual);
void moveInRow(const QString &row, const QString &key, const QString &beside, bool after);
void resetPieces(); // as the chosen mode has them
// How much is shown: 0 compact, 1 like Scratch, 2 like TurboWarp, 3 everything, -1 a choice of
// one's own. Places stay as they are.
int windowMode();
void setWindowMode(int mode);
