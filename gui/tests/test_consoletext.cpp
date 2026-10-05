#include "unit.h"
#include "consoletext.h"
#include <QStringList>

UNIT_SUITE(consoleNewlines)
{
    const QStringList examples={"alpha\r\nbeta\n","a\rb\r\r\nc","\r\n\r\n",
                               QString::fromUtf8("\xCF\x80\xF0\x9F\x99\x82\r\nend\r")};
    for(int n=0;n<examples.size();++n) {
        const auto &text=examples[n];auto expected=text;
        expected.replace("\r\n","\n");expected.replace('\r','\n');
        bool exact=true;
        // Every split into three chunks, including empty chunks and a split
        // between CR and LF, must give the same console paragraphs.
        for(int i=0;i<=text.size();++i)for(int j=i;j<=text.size();++j) {
            bool endedCR=false;
            QString actual=consoleText(text.left(i),endedCR);
            actual+=consoleText(text.mid(i,j-i),endedCR);
            actual+=consoleText(text.mid(j),endedCR);
            exact&=actual==expected;
        }
        u.check(exact,QString("all chunk splits preserve example %1").arg(n));
    }
}
