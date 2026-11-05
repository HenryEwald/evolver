#pragma once
// Editor workspace (D-238, IDE-9): a file over 2 MiB or 40,000 lines opens in
// large-file mode (lexer highlighting only, element sections folded, no inlay
// hints, FeIndex only on request).
#include <QtGlobal>

namespace Ide {

constexpr qint64 LargeFileBytes=2*1024*1024;
constexpr int LargeFileLines=40000;

inline bool isLargeFile(qint64 bytes,int lines) { return bytes>LargeFileBytes || lines>LargeFileLines; }

}
