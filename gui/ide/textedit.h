#pragma once
// Editor workspace (D-238, IDE-7): every tool changes the text through a list
// of edits applied as one undo step; there is no second document model.
#include <QString>
#include <QVector>
#include <algorithm>

namespace Ide {

struct TextEdit { qsizetype begin=0, end=0; QString replacement; };   // UTF-16 offsets in the editor text

// Applies sorted or unsorted, non-overlapping edits. Overlapping edits are a
// caller bug: the result is then empty and `ok` is false.
inline QString applyEdits(const QString &text,QVector<TextEdit> edits,bool *ok=nullptr)
{
    std::sort(edits.begin(),edits.end(),[](const TextEdit &a,const TextEdit &b) { return a.begin<b.begin; });
    for(int i=0;i<edits.size();++i) {
        const bool bad=edits[i].begin<0 || edits[i].end<edits[i].begin || edits[i].end>text.size() ||
                       (i && edits[i].begin<edits[i-1].end);
        if(bad) { if(ok) *ok=false; return {}; }
    }
    QString out=text;
    for(int i=int(edits.size())-1;i>=0;--i)
        out.replace(edits[i].begin,edits[i].end-edits[i].begin,edits[i].replacement);
    if(ok) *ok=true;
    return out;
}

}
