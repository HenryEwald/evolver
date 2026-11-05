// Editor workspace (D-238): see hovercard.h. Layout and colours follow the
// mockup's .hover, .hh, .hb, .hf and .k classes.
#include "ide/hovercard.h"

#include <QEnterEvent>
#include <QLabel>
#include <QVBoxLayout>

namespace Ide {

HoverCard::HoverCard(QWidget *viewport) : QFrame(viewport)
{
    setObjectName("ideHover");
    setFocusPolicy(Qt::NoFocus);
    auto l=new QVBoxLayout(this); l->setContentsMargins(0,0,0,0); l->setSpacing(0);
    header=new QLabel; header->setObjectName("ideHoverHeader"); header->setTextFormat(Qt::RichText);
    body=new QLabel; body->setObjectName("ideHoverBody"); body->setTextFormat(Qt::RichText); body->setWordWrap(true);
    footer=new QLabel; footer->setObjectName("ideHoverFooter"); footer->setTextFormat(Qt::RichText);
    for(auto *w:{header,body,footer}) { w->setMargin(8); w->setFocusPolicy(Qt::NoFocus); l->addWidget(w); }
    setFixedWidth(440);
    hide();
}

void HoverCard::enterEvent(QEnterEvent *) { if(pointerInside) pointerInside(true); }
void HoverCard::leaveEvent(QEvent *) { if(pointerInside) pointerInside(false); }

void HoverCard::showRecord(const HoverRecord &h,QPoint anchor,bool dark)
{
    current=h;
    if(!h.valid) { hide(); return; }
    const QString dim=dark?"#8a93a0":"#6b7380", ok=dark?"#62c07a":"#2e8b47", bad=dark?"#f0605a":"#c62828",
                  warn=dark?"#e2b340":"#8a6100", accent=dark?"#4c9be8":"#1f6fd1", title=dark?"#d98ee6":"#8a2ea6";
    setStyleSheet(dark?"#ideHover { background: #252b33; border: 1px solid #6b7686; border-radius: 6px; }"
                       "#ideHoverHeader { border-bottom: 1px solid #39414c; } #ideHoverBody { color: #c3cad3; }"
                       "#ideHoverFooter { border-top: 1px solid #39414c; }"
                      :"#ideHover { background: #ffffff; border: 1px solid #9aa4b2; border-radius: 6px; }"
                       "#ideHoverHeader { border-bottom: 1px solid #d8dde4; } #ideHoverBody { color: #2b3036; }"
                       "#ideHoverFooter { border-top: 1px solid #d8dde4; }");
    const QString first=h.title.section(u' ',0,0), rest=h.title.section(u' ',1);
    header->setText(QString("<span style='font-family:Consolas,monospace'><span style='color:%1'>%2</span> %3</span>"
                            "&nbsp;&nbsp;<span style='color:%4'>%5</span>")
                        .arg(title,first.toHtmlEscaped(),rest.toHtmlEscaped(),dim,h.subtitle.toHtmlEscaped()));
    QString rows="<table cellspacing='0' cellpadding='1'>";
    for(const auto &r:h.rows) {
        QString value=r.value.toHtmlEscaped();
        if(r.state==1) value+=QString(" <span style='color:%1'>&#10003;</span>").arg(ok);
        else if(r.state==-1) value=QString("<span style='color:%1'>%2</span>").arg(bad,value);
        else if(r.state==2) value=QString("<span style='color:%1'>&#9888; %2</span>").arg(warn,value);
        rows+=r.label.isEmpty()?QString("<tr><td colspan='2'>%1</td></tr>").arg(value):
              QString("<tr><td style='color:%1;padding-right:10px'>%2</td><td>%3</td></tr>").arg(dim,r.label.toHtmlEscaped(),value);
    }
    body->setText(rows+"</table>");
    QStringList actions;
    for(const auto &a:h.footerActions) {
        const QString name=a.section(u'|',0,0), key=a.section(u'|',1);
        actions<<QString("<span style='color:%1'>%2</span> <span style='color:%3;border:1px solid %3'>&nbsp;%4&nbsp;</span>")
                     .arg(accent,name.toHtmlEscaped(),dim,key.toHtmlEscaped());
    }
    footer->setText(actions.join("&nbsp;&nbsp;&nbsp;&nbsp;"));
    footer->setVisible(!actions.isEmpty());
    adjustSize();
    QPoint at=anchor;
    const QWidget *vp=parentWidget();
    if(at.y()+height()>vp->height()) at.setY(qMax(0,anchor.y()-height()-24));
    if(at.x()+width()>vp->width()) at.setX(qMax(0,vp->width()-width()));
    move(at); show(); raise();
}

}
