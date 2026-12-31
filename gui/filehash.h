#pragma once
#include <QString>

// SHA-256 of a file as lower-case hex, or empty if it cannot be read. Dumps of
// large surfaces reach a gigabyte, so there is no size limit, and Windows uses
// the system's own SHA-256, which has the processor's SHA instructions (Qt's
// does not, and is some fifteen times slower). Safe to call in any thread.
QString fileSha256(const QString &path,qint64 *bytes=nullptr);
