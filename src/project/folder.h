#pragma once
#include "project/project.h"

// A project as a folder of text files instead of one archive, so that Git can
// show what changed and several people can work on it:
//   project.json    everything that belongs to no sprite, and the sprite order
//   sprites/*.json  one file per sprite, with one block, variable or costume per line
//   assets/         pictures, sounds and fonts, named by their content
bool isProjectFolder(const QString &path); // the folder or the project.json in it
Project openFolder(const QString &path);
void saveFolder(const Project &project, const QString &folder);
// The text files alone, by their name in the folder.
QMap<QString, QByteArray> folderTexts(const Project &project);
Project fromFolderTexts(const QMap<QString, QByteArray> &texts, std::shared_ptr<Assets> assets);
