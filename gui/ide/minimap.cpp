// Editor workspace (D-238): the minimap of plan 5.1 and the mockup's `.mini`.
#include "ide/minimap.h"
#include "ide/feeditor.h"
#include "ide/felexer.h"

#include <QMouseEvent>
#include <algorithm>
#include <QPainter>
#include <QScrollBar>

namespace Ide {

namespace {
using SB=QsciScintillaBase;
constexpr double LinePitch=6.0;      // the mockup's bar spacing
constexpr int BarLeft=8, BarMax=46;

// The dominant class of a lexed line: element rows by section (vertex rows
// are coordinates, the others references, as FeStyler colours them), else
// the token kind with the most characters.
Minimap::Bar barOf(const QString &text,const LexedLine &l)
{
    Minimap::Bar bar; bar.length=int(text.trimmed().size());
    if(l.rowStart && FeLexer::isElementRegion(l.end.region)) {
        bar.style=l.end.region==Region::Vertices?Style::Number:Style::Reference;
        if(l.end.region!=Region::Vertices) {
            for(int i=0;i+1<l.tokens.size();++i)
                if(l.tokens[i].kind==Tok::Operator && text.mid(l.tokens[i].begin,1)==u"-" && l.tokens[i+1].kind==Tok::Number) {
                    bar.style=Style::NegativeReference; break;
                }
        }
        return bar;
    }
    int count[int(Style::Count)]={};
    for(const auto &t:l.tokens) {
        if(t.kind==Tok::Space || t.kind==Tok::Bracket || t.kind==Tok::Operator) continue;
        count[int(styleOf(t.kind))]+=t.length;
    }
    int best=0;
    for(int s=1;s<int(Style::Count);++s) if(count[s]>count[best]) best=s;
    bar.style=Style(best);
    if(l.sectionLine) bar.style=Style::SectionWord;
    return bar;
}
}

Minimap::Minimap(QWidget *parent) : QWidget(parent)
{
    setObjectName("ideMinimap");
    setFixedWidth(62);
    setCursor(Qt::PointingHandCursor);
    rebuild.setSingleShot(true); rebuild.setInterval(150);
    connect(&rebuild,&QTimer::timeout,this,[this] { rebuildBars(); });
}

void Minimap::setEditor(FeEditor *e)
{
    if(view==e) return;
    disconnect(textConnection); disconnect(scrollConnection);
    view=e; marks.clear();
    if(view) {
        textConnection=connect(view,&QsciScintilla::textChanged,this,[this] { rebuild.start(); });
        scrollConnection=connect(view->verticalScrollBar(),&QScrollBar::valueChanged,this,[this] { update(); });
    }
    rebuildBars();
}

void Minimap::setScheme(Theme::Scheme s) { scheme=s; update(); }

void Minimap::setProblems(const QVector<QPair<int,int>> &m) { marks=m; update(); }

void Minimap::rebuildBars()
{
    lineBars.clear();
    if(view) {
        const bool script=view->styler()->isScript();
        FeLexer lexer(script);
        LineState state=lexer.initialState();
        const QStringList lines=view->text().split(u'\n');
        lineBars.reserve(lines.size());
        for(QString line:lines) {
            if(line.endsWith(u'\r')) line.chop(1);
            const LexedLine l=lexer.lexLine(line,state);
            state=l.end;
            lineBars.append(barOf(line,l));
        }
    }
    update();
}

double Minimap::pitch() const
{
    if(lineBars.isEmpty()) return LinePitch;
    return qMin(LinePitch,double(height()-8)/lineBars.size());
}

int Minimap::lineAt(int y) const
{
    if(lineBars.isEmpty()) return 0;
    return qBound(0,int((y-4)/pitch()),int(lineBars.size())-1);
}

QRect Minimap::viewWindow() const
{
    if(!view) return {};
    const long first=view->SendScintilla(SB::SCI_GETFIRSTVISIBLELINE);
    const long onScreen=view->SendScintilla(SB::SCI_LINESONSCREEN);
    const long top=view->SendScintilla(SB::SCI_DOCLINEFROMVISIBLE,first);
    const long bottom=view->SendScintilla(SB::SCI_DOCLINEFROMVISIBLE,first+onScreen);
    const double p=pitch();
    const int y=4+int(top*p), h=qMax(6,int((qMax(bottom,top+1)-top)*p));
    return QRect(0,y,width(),qMin(h,height()-y));
}

void Minimap::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    const auto &pal=syntaxPalette(scheme);
    const bool dark=scheme==Theme::Scheme::Dark;
    painter.fillRect(rect(),dark?QColor("#1b1f24"):pal.gutter);
    painter.setPen(dark?QColor("#2b3139"):pal.gutterText.lighter(160));
    painter.drawLine(0,0,0,height());
    if(!view) return;
    const QRect window=viewWindow();
    painter.fillRect(window,dark?QColor(255,255,255,15):QColor(0,0,0,15));
    painter.setPen(dark?QColor("#39414c"):QColor("#b8c0cc"));
    painter.drawRect(window.adjusted(0,0,-1,-1));
    // One bar per line; lines that land on the same pixel row draw once.
    const double p=pitch();
    const int barHeight=p>=4?3:qMax(1,int(p));
    int lastY=-1;
    for(int i=0;i<lineBars.size();++i) {
        const auto &b=lineBars[i];
        if(b.length==0 || b.style==Style::Default) continue;
        const int y=4+int(i*p);
        if(y==lastY) continue;
        lastY=y;
        QColor c=pal.style[int(b.style)]; c.setAlphaF(0.7);
        painter.fillRect(BarLeft,y,qBound(4,b.length,BarMax),barHeight,c);
    }
    // Problem dots at the right edge, worst last so it stays on top.
    auto sorted=marks;
    std::sort(sorted.begin(),sorted.end(),[](const auto &a,const auto &b) { return a.second>b.second; });
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    for(const auto &[line,severity]:sorted) {
        if(line<0 || line>=lineBars.size()) continue;
        painter.setBrush(severityColour(scheme,severity));
        painter.drawEllipse(QPointF(width()-7,4+line*p+1.5),2.5,2.5);
    }
}

void Minimap::scrollTo(int y)
{
    if(!view || lineBars.isEmpty()) return;
    const long line=lineAt(y);
    const long visible=view->SendScintilla(SB::SCI_VISIBLEFROMDOCLINE,line);
    const long onScreen=view->SendScintilla(SB::SCI_LINESONSCREEN);
    view->SendScintilla(SB::SCI_SETFIRSTVISIBLELINE,qMax(0L,visible-onScreen/2));
    update();
}

void Minimap::mousePressEvent(QMouseEvent *e) { if(e->button()==Qt::LeftButton) scrollTo(int(e->position().y())); }

void Minimap::mouseMoveEvent(QMouseEvent *e) { if(e->buttons() & Qt::LeftButton) scrollTo(int(e->position().y())); }

}
