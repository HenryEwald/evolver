#pragma once
#include <QString>
// The file or folder a path really leads to, with / separators; empty when
// there is none. Qt 6.8.3's canonicalFilePath does not follow Windows
// directory junctions, so every check that confines a path must use this.
QString finalPath(const QString &path);
