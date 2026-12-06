// Editor workspace (D-238): see breadcrumbbar.h.
#include "theme.h"
#include "ide/breadcrumbbar.h"
#include "ide/popupstyle.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QToolButton>

namespace Ide {

BreadcrumbBar::BreadcrumbBar(QWidget *parent) : QWidget(parent)
{
    setObjectName("ideBreadcrumbs");
    auto outer=new QHBoxLayout(this); outer->setContentsMargins(8,1,10,1); outer->setSpacing(0);
    row=new QHBoxLayout; row->setContentsMargins(0,0,0,0); row->setSpacing(2);
    outer->addLayout(row); outer->addStretch();
    shapeLabel=new QLabel; shapeLabel->setObjectName("ideBreadcrumbShape"); shapeLabel->setEnabled(false);
    outer->addWidget(shapeLabel);
}

QStringList BreadcrumbBar::texts() const { return shown; }

void BreadcrumbBar::setPath(const QStringList &files,int file,const QVector<Crumb> &crumbs,const QString &shape)
{
    shapeLabel->setText(shape);
    QStringList now; now<<files.value(file);
    for(const auto &c:crumbs) now<<c.text;
    QString k=now.join(u'\x1f')+u'\x1e'+files.join(u'\x1f');
    for(const auto &c:crumbs) k+=QString::number(c.siblings.size())+u',';
    if(k==key) return;
    key=k; shown=now;
    while(auto item=row->takeAt(0)) { delete item->widget(); delete item; }
    auto crumb=[&](const QString &text,bool last,const std::function<void(QMenu *)> &fill) {
        auto b=new QToolButton; b->setText(text); b->setAutoRaise(true);
        b->setObjectName("ideCrumb"); b->setPopupMode(QToolButton::InstantPopup);
        QFont f=b->font(); f.setPointSizeF(qMax(7.5,f.pointSizeF()-0.5)); f.setBold(last); b->setFont(f);
        b->setProperty("compact",true);   // D-253: a quiet, compact help button; the app sheet hides the menu arrow
        Theme::setRole(b,"help");
        auto menu=new QMenu(b);
        QObject::connect(menu,&QMenu::aboutToShow,b,[this,menu,fill] { menu->setStyleSheet(menuStyleSheet(dark)); menu->clear(); fill(menu); });
        b->setMenu(menu);
        row->addWidget(b);
    };
    auto separator=[&] {
        auto s=new QLabel(QString(QChar(0x203A))); s->setEnabled(false); row->addWidget(s);
    };
    crumb(files.value(file),crumbs.isEmpty(),[this,files](QMenu *m) {
        for(int i=0;i<files.size();++i) m->addAction(files[i],m,[this,i] { if(fileChosen) fileChosen(i); });
    });
    for(int i=0;i<crumbs.size();++i) {
        separator();
        const auto siblings=crumbs[i].siblings;
        crumb(crumbs[i].text,i==crumbs.size()-1,[this,siblings](QMenu *m) {
            for(const auto &s:siblings) {
                const int line=s.second.first, column=s.second.second;
                m->addAction(s.first,m,[this,line,column] { if(jump) jump(line,column); });
            }
        });
    }
}

}
