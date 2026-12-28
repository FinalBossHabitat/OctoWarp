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
QJsonObject addonSettings();                 // whole file, for exporting
bool importAddons(const QJsonObject &file);  // false when it is not such a file
void resetAddons();
