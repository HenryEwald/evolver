// Editor workspace Task 32: large-file thresholds (IDE-9) and lexer speed on
// a generated 50,000-line vertices file.
#include "unit.h"
#include "ide/felexer.h"
#include "ide/largefile.h"

#include <QElapsedTimer>
#include <QStringList>

using namespace Ide;

UNIT_SUITE(largefile)
{
    u.check(!isLargeFile(LargeFileBytes,LargeFileLines),"exactly 2 MiB and 40,000 lines is not large");
    u.check(isLargeFile(LargeFileBytes+1,10),"one byte over 2 MiB is large");
    u.check(isLargeFile(100,LargeFileLines+1),"40,001 lines is large");
    u.check(!isLargeFile(0,0),"an empty file is not large");

    QStringList lines{QStringLiteral("// generated"),QStringLiteral("vertices")};
    for(int i=1;i<=50000;++i)
        lines<<QString("%1  %2 %3 %4").arg(i).arg(i*0.001,0,'f',6).arg(i*0.002,0,'f',6).arg(i*0.003,0,'f',6);
    const QString text=lines.join(u'\n');
    u.check(isLargeFile(text.toUtf8().size(),int(lines.size())),"the 50,000-line vertices file is large");

    FeLexer lexer;
    QElapsedTimer clock; clock.start();
    LineState state=lexer.initialState();
    int rows=0; bool labelsOk=true;
    for(int i=0;i<lines.size();++i) {
        const LexedLine l=lexer.lexLine(lines[i],state);
        state=l.end;
        if(l.rowStart) { ++rows; if(l.label!=i-1) labelsOk=false; }
    }
    const qint64 ms=clock.elapsed();
    u.check(rows==50000 && labelsOk,QString("every vertex row starts with its label (%1 rows)").arg(rows));
    u.check(state.region==Region::Vertices,"the file ends in the vertices section");
    u.check(ms<1000,QString("FeLexer lexes 50,000 lines in under 1 s (%1 ms)").arg(ms));
}
