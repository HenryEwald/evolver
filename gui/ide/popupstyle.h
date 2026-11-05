#pragma once
// Editor workspace (D-238, U-3): the mockup's search and popup classes as
// Qt colours and style sheets, shared by the find bar, the project search
// (card G) and Go to anything (card H). Dark values are the mockup's CSS
// (.field, .inp, .tog, .res, .pop, .it, .tag, .tg-*); light values are the
// same roles on the light theme.
#include <QColor>
#include <QPair>
#include <QString>

namespace Ide {

struct PopupPalette {
    QColor panel, popup, popupBorder, line, text, dim, faint, white, accent, selected;
    QColor inputBack, inputBorder, toggleOnBack, toggleOnText;
    QColor oldBack, oldText, newBack, newText;
};

inline PopupPalette popupPalette(bool dark)
{
    if(dark) return {QColor("#252a31"),QColor("#252b33"),QColor("#46505d"),QColor("#363d47"),QColor("#d5dae1"),
                     QColor("#8a93a0"),QColor("#5d6672"),QColor("#ffffff"),QColor("#4c9be8"),QColor("#2f4f78"),
                     QColor("#1b1f24"),QColor("#46505d"),QColor("#24405f"),QColor("#ffffff"),
                     QColor("#4a2a2a"),QColor("#f1a5a0"),QColor("#23402b"),QColor("#a6e3b5")};
    return {QColor("#f3f5f8"),QColor("#ffffff"),QColor("#b8c0cc"),QColor("#d8dde4"),QColor("#2b3036"),
            QColor("#6b7380"),QColor("#8a93a0"),QColor("#1b1f24"),QColor("#1f6fd1"),QColor("#cfe3fb"),
            QColor("#ffffff"),QColor("#b8c0cc"),QColor("#dbe9fb"),QColor("#10325c"),
            QColor("#fbe0de"),QColor("#a8322b"),QColor("#ddf3e2"),QColor("#1f6b35")};
}

// .inp and .tog, for QLineEdit and checkable QToolButton children of `root`.
inline QString fieldStyleSheet(const QString &root,bool dark)
{
    const PopupPalette p=popupPalette(dark);
    return QString("#%1 { background: %2; }"
                   "#%1 QLineEdit { background: %3; border: 1px solid %4; border-radius: 3px; padding: 3px 7px;"
                   " font-family: 'Cascadia Code','Cascadia Mono',Consolas,monospace; font-size: 12.5px; color: %5;"
                   " selection-background-color: %10; }"
                   "#%1 QLineEdit:focus { border-color: %6; }"
                   "#%1 QToolButton { border: 1px solid %4; border-radius: 3px; padding: 1px 6px;"
                   " font-family: 'Cascadia Code','Cascadia Mono',Consolas,monospace; font-size: 11px; color: %7; background: transparent; }"
                   "#%1 QToolButton:checked { border-color: %6; color: %8; background: %9; }"
                   "#%1 QToolButton:hover { border-color: %6; }"
                   "#%1 QLabel { color: %7; font-size: 12px; }")
        .arg(root,p.panel.name(),p.inputBack.name(),p.inputBorder.name(),p.text.name(),p.accent.name(),
             p.dim.name(),p.toggleOnText.name(),p.toggleOnBack.name())
        .arg(p.selected.name());
}

// .tag .tg-e/-f/-v/-b: element families get their colours, anything else the plain tag.
inline QPair<QColor,QColor> tagColoursFor(const QString &family,bool dark)
{
    auto pick=[&](const char *db,const char *dt,const char *lb,const char *lt) {
        return dark?QPair<QColor,QColor>(QColor(db),QColor(dt)):QPair<QColor,QColor>(QColor(lb),QColor(lt)); };
    if(family==u"edge") return pick("#24435a","#9cdcfe","#dbeefc","#0b5a8a");
    if(family==u"face" || family==u"facet") return pick("#4a3524","#f2a66b","#fbe6d6","#8a4a12");
    if(family==u"vertex") return pick("#2f4523","#9fd36b","#e2f2d6","#3c6a14");
    if(family==u"body") return pick("#42284a","#d98ee6","#f3e0f6","#7a2e8a");
    return pick("#333344","#cfd6e0","#e6e8ee","#3a3f45");
}

}
