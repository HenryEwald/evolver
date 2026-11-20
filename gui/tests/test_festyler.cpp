// Editor workspace Task 7: the syntax palette is readable in both schemes.
#include "unit.h"
#include "ide/festylerpalette.h"

using namespace Ide;

UNIT_SUITE(festyler)
{
    for(auto scheme:{Theme::Scheme::Dark,Theme::Scheme::Light}) {
        const auto &p=syntaxPalette(scheme);
        const QString name=scheme==Theme::Scheme::Dark?"dark":"light";
        QStringList low;
        for(int i=0;i<int(Style::Count);++i) {
            const double c=Theme::contrast(p.style[i],p.background);
            if(c<4.5) low<<QString("%1:%2(%3)").arg(i).arg(p.style[i].name()).arg(c,0,'f',2);
        }
        u.check(low.isEmpty(),name+" syntax colours reach contrast 4.5: "+low.join(' '));
        u.check(Theme::contrast(p.gutterText,p.gutter)>=4.5 && Theme::contrast(p.hintText,p.hintBackground)>=4.5 &&
                Theme::contrast(p.liveHintText,p.liveHintBackground)>=4.5,name+" gutter and hint text reach 4.5");
        u.check(Theme::contrast(p.text,p.currentLine)>=4.5 && Theme::contrast(p.text,p.selection)>=4.5,
                name+" text stays readable on the current line and the selection");
    }
    u.check(styleOf(Tok::SectionWord)==Style::SectionWord && styleOf(Tok::Space)==Style::Default &&
            int(Style::Invalid)==int(Tok::Invalid),"token kinds map to the first style block");
}
