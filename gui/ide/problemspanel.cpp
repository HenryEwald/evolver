// Editor workspace Task 24 (D-238): see problemspanel.h. A row reads
// "✖  mound.fe:46:10  message  💡 fix  source" as in the mockup.
#include "theme.h"
#include "ide/problemspanel.h"
#include "responsive.h"
#include "ide/festylerpalette.h"
#include "ide/popupstyle.h"

#include <QFontDatabase>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMenu>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace Ide {
namespace {
enum Column { ColSeverity, ColLocation, ColMessage, ColFix, ColOrigin };
const char *glyph(int severity) { return severity==0?"✖":severity==1?"⚠":"ⓘ"; }
}

ProblemsPanel::ProblemsPanel(QWidget *parent) : QWidget(parent)
{
    setObjectName("ideProblems");
    auto l=new QVBoxLayout(this); l->setContentsMargins(0,0,0,0); l->setSpacing(0);
    // The mockup's filter row: severities, then sources.
    // D-253: the two groups wrap as units in a flow row, so the segment
    // buttons do not set the Editor's minimum width.
    auto bar=new FlowLayout(nullptr,12); bar->setContentsMargins(10,2,10,2);
    QHBoxLayout *group=nullptr;
    auto add=[&](const QString &label,const QString &name) {
        if(!label.isEmpty()) {
            auto box=new QWidget; group=new QHBoxLayout(box); group->setContentsMargins(0,0,0,0); group->setSpacing(4);
            bar->addWidget(box);
        }
        auto b=new QToolButton; b->setObjectName("ideProblemsFilter_"+name); b->setText(name);
        b->setCheckable(true); b->setChecked(true);
        Theme::setRole(b,"segment");
        // Critique F14: filter toggles read as toggles (filled when on).
        b->setProperty("pill",true);
        connect(b,&QToolButton::toggled,this,[this] { refresh(); });
        if(!label.isEmpty()) { auto t=new QLabel(label); t->setEnabled(false); group->addWidget(t); }
        group->addWidget(b); toggles.insert(name,b);
    };
    add("Filter:","errors"); add({},"warnings"); add({},"info");
    add("Source:","local"); add({},"engine");
    l->addLayout(bar);
    view=new QTreeWidget; view->setObjectName("ideProblemsTree"); view->setColumnCount(5);
    view->header()->hide(); view->setRootIsDecorated(false); view->setFrameShape(QFrame::NoFrame);
    view->setUniformRowHeights(true); view->setAllColumnsShowFocus(true);
    view->header()->setStretchLastSection(false);
    view->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
    view->header()->setSectionResizeMode(ColMessage,QHeaderView::Stretch);
    view->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(view,&QTreeWidget::itemActivated,this,[this](QTreeWidgetItem *item,int) {
        const int row=view->indexOfTopLevelItem(item);
        if(row>=0 && row<visible.size() && activated) activated(visible[row]);
    });
    connect(view,&QTreeWidget::itemClicked,this,[this](QTreeWidgetItem *item,int column) {
        const int row=view->indexOfTopLevelItem(item);
        if(column==ColFix && row>=0 && row<visible.size() && !visible[row].fixes.isEmpty() && fixRequested)
            fixRequested(visible[row],0);
    });
    connect(view,&QTreeWidget::customContextMenuRequested,this,[this](const QPoint &at) {
        const int row=view->indexOfTopLevelItem(view->itemAt(at));
        if(row<0 || row>=visible.size()) return;
        const Problem p=visible[row];
        const auto guide=fixGuide?fixGuide(p.message):std::function<void()>();
        if(p.fixes.isEmpty() && !guide) return;
        QMenu menu; menu.setStyleSheet(menuStyleSheet(scheme==Theme::Scheme::Dark));
        for(int f=0;f<p.fixes.size();++f)
            menu.addAction(p.fixes[f].first,this,[this,p,f] { if(fixRequested) fixRequested(p,f); });
        if(guide) menu.addAction("Fix guide",this,guide);
        menu.exec(view->viewport()->mapToGlobal(at));
    });
    l->addWidget(view,1);
}

QToolButton *ProblemsPanel::filterButton(const QString &name) const { return toggles.value(name); }

void ProblemsPanel::setProblems(const QString &fileName,const QVector<Problem> &problems)
{
    file=fileName; all=problems;
    refresh();
}

void ProblemsPanel::applyTheme(Theme::Scheme s) { scheme=s; refresh(); }

void ProblemsPanel::refresh()
{
    unsigned severities=0, sources=0;
    if(toggles.value("errors")->isChecked()) severities|=1u<<LintError;
    if(toggles.value("warnings")->isChecked()) severities|=1u<<LintWarning;
    if(toggles.value("info")->isChecked()) severities|=1u<<LintInfo;
    if(toggles.value("local")->isChecked()) sources|=SourceLocal;
    if(toggles.value("engine")->isChecked()) sources|=SourceEngine;
    visible=filterProblems(all,severities,sources);
    view->clear();
    const QColor dim=palette().color(QPalette::Disabled,QPalette::Text);
    for(const auto &p:visible) {
        // An engine row names its line only; a local row its line and column.
        QString where=file;
        if(p.range.line>=0) where+=QString(":%1").arg(p.range.line+1)+(p.source==SourceLocal?QString(":%1").arg(p.range.column+1):QString());
        QString fix;
        if(!p.fixes.isEmpty()) fix=p.fixes[0].second.isEmpty()?p.fixes[0].first:QString::fromUtf8("💡 ")+p.fixes[0].first;
        if(p.fixes.size()>1) fix+=QString::fromUtf8(" (+%1)").arg(p.fixes.size()-1);
        auto item=new QTreeWidgetItem(view,{QString::fromUtf8(glyph(p.severity)),where,p.message,fix,p.origin});
        item->setForeground(ColSeverity,severityColour(scheme,p.severity));
        item->setForeground(ColLocation,dim);
        item->setForeground(ColOrigin,dim);
        item->setForeground(ColFix,severityColour(scheme,LintInfo));
        item->setToolTip(ColMessage,fixGuide && fixGuide(p.message)?p.message+"\nRight-click for its fix guide.":p.message);
        if(!p.code.isEmpty()) item->setToolTip(ColOrigin,p.code);
    }
}

EngineOutputView::EngineOutputView(QWidget *parent) : QPlainTextEdit(parent)
{
    setObjectName("ideEngineOutput");
    setReadOnly(true); setFrameShape(QFrame::NoFrame);
    setLineWrapMode(QPlainTextEdit::NoWrap);
    setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    setPlaceholderText("The preview engine's output appears here after a check (Ctrl+Shift+V validates now).");
}

void EngineOutputView::setOutput(const QString &heading,const QByteArray &out,const QByteArray &err)
{
    title=heading; outText=QString::fromUtf8(out); errText=QString::fromUtf8(err);
    render();
}

void EngineOutputView::applyTheme(Theme::Scheme s) { scheme=s; render(); }

void EngineOutputView::render()
{
    clear();
    if(title.isEmpty() && outText.isEmpty() && errText.isEmpty()) return;
    QTextCursor c(document());
    QTextCharFormat head; head.setForeground(palette().color(QPalette::Disabled,QPalette::Text));
    QTextCharFormat normal; normal.setForeground(palette().color(QPalette::Text));
    QTextCharFormat error; error.setForeground(severityColour(scheme,LintError));
    if(!title.isEmpty()) c.insertText(title+u'\n',head);
    c.insertText(outText,normal);
    if(!errText.isEmpty()) c.insertText(errText,error);
    moveCursor(QTextCursor::Start);
}

}
