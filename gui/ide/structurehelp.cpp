// Editor workspace (D-238): see structurehelp.h.
#include "ide/structurehelp.h"

#include <QFontDatabase>
#include <QLabel>
#include <QVBoxLayout>

namespace Ide {

StructureHelp::StructureHelp(QWidget *viewport) : QFrame(viewport)
{
    setObjectName("ideStructureHelp");
    setFocusPolicy(Qt::NoFocus);
    auto l=new QVBoxLayout(this); l->setContentsMargins(10,8,10,8); l->setSpacing(4);
    title=new QLabel; title->setObjectName("ideStructureTitle");
    QFont mono=QFontDatabase::systemFont(QFontDatabase::FixedFont); title->setFont(mono);
    help=new QLabel; help->setWordWrap(true); help->setObjectName("ideStructureText");
    parts=new QLabel; parts->setObjectName("ideStructureParts"); parts->setTextFormat(Qt::RichText);
    l->addWidget(title); l->addWidget(help); l->addWidget(parts);
    setFixedWidth(380);
    hide();
}

QString StructureHelp::checklist() const { return plain; }

void StructureHelp::showShape(const BlockShape &shape,QPoint topLeft,bool dark)
{
    if(!shape.valid) { hide(); return; }
    setStyleSheet(dark?"#ideStructureHelp { background: #252b33; border: 1px solid #46505d; border-radius: 5px; }"
                       "#ideStructureTitle { color: #6aa9f0; } #ideStructureText { color: #b9c1cb; }"
                      :"#ideStructureHelp { background: #ffffff; border: 1px solid #b8c0cc; border-radius: 5px; }"
                       "#ideStructureTitle { color: #0b57b0; } #ideStructureText { color: #3a3f45; }");
    title->setText(shape.title);
    help->setText(shape.help);
    const QString ok=dark?"#62c07a":"#2e8b47", no=dark?"#8d97a3":"#6b7380";
    QStringList rich, flat;
    for(const auto &p:shape.parts) {
        const QString mark=p.present?QString(QChar(0x2713)):QString(QChar(0x25CB));
        rich<<QString("<span style='color:%1'>%2</span>&nbsp;%3").arg(p.present?ok:no,mark,p.name.toHtmlEscaped());
        flat<<mark+p.name;
    }
    plain=flat.join(u' ');
    parts->setText(rich.join("&nbsp;&nbsp;&nbsp;"));
    adjustSize();
    QPoint at=topLeft;
    const QWidget *vp=parentWidget();
    if(at.y()+height()>vp->height()) at.setY(qMax(0,vp->height()-height()));
    if(at.x()+width()>vp->width()) at.setX(qMax(0,vp->width()-width()));
    move(at); show(); raise();
}

}
