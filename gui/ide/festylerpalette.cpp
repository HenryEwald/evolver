// Editor workspace (D-238): see festylerpalette.h.
#include "ide/festylerpalette.h"

namespace Ide {
namespace {
SyntaxPalette make(bool dark)
{
    SyntaxPalette p;
    const auto &t=Theme::tokens(dark?Theme::Scheme::Dark:Theme::Scheme::Light);
    if(dark) {
        p.background=QColor("#1e2228"); p.text=QColor("#d5dae1"); p.currentLine=QColor("#262d36");
        p.selection=QColor("#2c4a6e"); p.gutter=QColor("#1e2228"); p.gutterText=QColor("#8d97a3");
        p.foldMargin=QColor("#1e2228"); p.foldMarker=QColor("#8a93a0"); p.braceMatch=QColor("#3b4656"); p.braceBad=QColor("#5a2a2a");
        p.changeModified=QColor("#3b8eea"); p.changeAdded=QColor("#4caf6a");
        // Hints sit on a chip that stays distinct from the current-line band
        // (#262d36); an error hint is red as in card D.
        p.hintText=QColor("#aab3bf"); p.hintBackground=QColor("#343b46"); p.hintBorder=QColor("#454e5b");
        p.errorHintText=QColor("#f3a19d"); p.errorHintBackground=QColor("#3b2526"); p.errorHintBorder=QColor("#5a3234");
        p.liveHintText=QColor("#8fd3a5"); p.liveHintBackground=QColor("#22352b"); p.liveHintBorder=QColor("#2f4a3a");
        p.mathInk=QColor("#e6eaf0"); p.mathFaint=QColor("#8d97a3");
        const char *c[]={"#d5dae1","#7fae6b","#b9d79a","#ce9178","#d5dae1","#6aa9f0","#d98ee6","#4ec9b0",
                         "#e8a3c8","#dcdcaa","#e0c27a","#c8cdd4","#c8cdd4","#9aa3af","#f0605a",
                         "#8f99a6","#9cdcfe","#f2a66b","#53c7ff","#e0c27a","#e8a3c8"};
        for(int i=0;i<int(Style::Count);++i) p.style[i]=QColor(c[i]);
    } else {
        p.background=QColor("#ffffff"); p.text=QColor("#1f2328"); p.currentLine=QColor("#f2f5f9");
        p.selection=QColor("#cfe1f8"); p.gutter=QColor("#ffffff"); p.gutterText=QColor("#5b6472");
        p.foldMargin=QColor("#ffffff"); p.foldMarker=QColor("#6b7380"); p.braceMatch=QColor("#d8e4f2"); p.braceBad=QColor("#f6d0d0");
        p.changeModified=QColor("#1f6fd1"); p.changeAdded=QColor("#2e8b47");
        p.hintText=QColor("#4f5866"); p.hintBackground=QColor("#e6eaf0"); p.hintBorder=QColor("#cfd5de");
        p.errorHintText=QColor("#a8322b"); p.errorHintBackground=QColor("#fbe0de"); p.errorHintBorder=QColor("#efbcb8");
        p.liveHintText=QColor("#1d6b37"); p.liveHintBackground=QColor("#e3f3e8"); p.liveHintBorder=QColor("#bfe0c8");
        p.mathInk=QColor("#1f2328"); p.mathFaint=QColor("#5b6472");
        const char *c[]={"#1f2328","#3c7029","#2b6a12","#a1401a","#1f2328","#0b57b0","#8a2ea6","#08726a",
                         "#a3266b","#6e5900","#895700","#3a3f45","#3a3f45","#5b6472","#c62828",
                         "#57606a","#0550ae","#a54d00","#00639e","#895700","#a3266b"};
        for(int i=0;i<int(Style::Count);++i) p.style[i]=QColor(c[i]);
    }
    Q_UNUSED(t);
    p.bold[int(Style::SectionWord)]=true;
    p.italic[int(Style::Comment)]=p.italic[int(Style::Macro)]=p.italic[int(Style::MacroUse)]=true;
    return p;
}
}

const SyntaxPalette &syntaxPalette(Theme::Scheme scheme)
{
    static const SyntaxPalette dark=make(true), light=make(false);
    return scheme==Theme::Scheme::Dark?dark:light;
}

}

namespace Ide {

// Task 24: problem marks, the mockup's --err, --warn and --info in the dark
// scheme and darker spellings of the same hues in the light one.
QColor severityColour(Theme::Scheme scheme,int severity)
{
    const bool dark=scheme==Theme::Scheme::Dark;
    if(severity==0) return dark?QColor("#f0605a"):QColor("#c62f2a");
    if(severity==1) return dark?QColor("#e2b340"):QColor("#8a6400");
    return dark?QColor("#5fb3e6"):QColor("#1f6fa8");
}

}
