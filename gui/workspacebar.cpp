// gui/workspacebar.cpp
// D-244: the fixed Evolve / Editor / Design bar and the live model's name.
#include "workspacebar.h"
#include "motionwidgets.h"
#include "theme.h"
#include <QIcon>
#include <QPainter>
#include <QPixmap>
#include <QAccessible>
#include <QApplication>
#include <QButtonGroup>
#include <QClipboard>
#include <QEvent>
#include <QFocusEvent>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QToolButton>
#include <QToolTip>

ElidedLabel::ElidedLabel(QWidget *parent)
    : QLabel(parent)
{
    setFocusPolicy(Qt::TabFocus);
    setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Preferred);
    setTextFormat(Qt::PlainText);
}

void ElidedLabel::setFullText(const QString &text,const QString &detail)
{
    if(text==full && detail==about) return;
    full=text; about=detail;
    setToolTip(detail.isEmpty()?text:detail);
    setAccessibleName(text);
    setAccessibleDescription(detail);
    updateGeometry();
    elide();
}

// QLabel's own hint for the shown text, widened to the full text, so frame,
// margins and style-sheet borders are counted once.
QSize ElidedLabel::sizeHint() const
{
    QSize hint=QLabel::sizeHint();
    hint.setWidth(hint.width()-fontMetrics().horizontalAdvance(text())+fontMetrics().horizontalAdvance(full)+1);
    return hint;
}

QSize ElidedLabel::minimumSizeHint() const
{
    // Long names elide before any workspace button is squeezed.
    QSize hint=QLabel::minimumSizeHint();
    hint.setWidth(hint.width()-fontMetrics().horizontalAdvance(text())+fontMetrics().horizontalAdvance(QStringLiteral("M…M")));
    return hint;
}

void ElidedLabel::resizeEvent(QResizeEvent *event)
{
    QLabel::resizeEvent(event);
    elide();
}

void ElidedLabel::elide()
{
    const QString shown=fontMetrics().elidedText(full,Qt::ElideMiddle,qMax(0,contentsRect().width()-1));
    if(shown!=text()) QLabel::setText(shown);
}

void ElidedLabel::focusInEvent(QFocusEvent *event)
{
    QLabel::focusInEvent(event);
    // Keyboard users get the full path the tooltip gives a mouse.
    if(event->reason()==Qt::TabFocusReason || event->reason()==Qt::BacktabFocusReason)
        QToolTip::showText(mapToGlobal(QPoint(0,height())),toolTip(),this);
}

void ElidedLabel::keyPressEvent(QKeyEvent *event)
{
    if(event->matches(QKeySequence::Copy)) {
        QApplication::clipboard()->setText(about.isEmpty()?full:about);
        return;
    }
    QLabel::keyPressEvent(event);
}

WorkspaceBar::WorkspaceBar(QWidget *parent)
    : QWidget(parent)
{
    setObjectName("workspaceBar");
    setAttribute(Qt::WA_StyledBackground);
    setAccessibleName("Workspace");
    auto layout=new QHBoxLayout(this);
    layout->setContentsMargins(8,3,8,3);
    layout->setSpacing(3);
    auto brand=new QLabel(this);
    brand->setObjectName("workspaceBrand");
    brand->setAccessibleName("Surface Evolver");
    brand->setPixmap(QApplication::windowIcon().pixmap(QSize(22,22),devicePixelRatioF()));
    layout->addWidget(brand);
    auto group=new QButtonGroup(this);
    group->setExclusive(true);
    static const char *objectNames[3]={"workspaceEvolve","workspaceEditor","workspaceDesign"};
    const auto labels=names();
    for(int i=0;i<3;++i) {
        auto button=new QToolButton(this);
        button->setObjectName(objectNames[i]);
        button->setProperty("workspaceButton",true);
        button->setText(labels[i]);
        button->setCheckable(true);
        button->setAutoRaise(true);
        button->setFocusPolicy(Qt::TabFocus);
        button->setToolButtonStyle(Qt::ToolButtonTextOnly);
        button->setAccessibleName(labels[i]+" workspace");
        button->setToolTip(labels[i]+" workspace");
        button->installEventFilter(this);
        group->addButton(button,i);
        layout->addWidget(button);
        buttons[i]=button;
        connect(button,&QToolButton::clicked,this,[this,i] {
            // The bar shows the shell's state, so it stays on the current
            // button until the shell has switched.
            setCurrent(shown);
            if(chosen) chosen(i);
        });
    }
    chip=new QToolButton(this);
    chip->setObjectName("workspaceLessonChip");
    chip->setAutoRaise(true);
    chip->setFocusPolicy(Qt::TabFocus);
    chip->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    chip->hide();
    connect(chip,&QToolButton::clicked,this,[this] { if(lessonChipClicked) lessonChipClicked(); });
    modelRow=new QWidget(this);
    modelRow->setObjectName("workspaceLiveModelRow");
    auto modelLayout=new QHBoxLayout(modelRow);
    modelLayout->setContentsMargins(6,0,6,0);
    auto fileIcon=new QLabel(modelRow);
    fileIcon->setProperty("themeIcon","file-text");
    fileIcon->setPixmap(Theme::icon("file-text").pixmap(16,16));
    modelLayout->addWidget(fileIcon);
    caption=new QLabel("Live model",modelRow);
    caption->setObjectName("workspaceLiveCaption");
    caption->setProperty("mutedText",true);
    modelLayout->addWidget(caption);
    model=new ElidedLabel(modelRow);
    model->setObjectName("workspaceLiveModel");
    QFont bold=model->font(); bold.setBold(true); model->setFont(bold);
    caption->setBuddy(model);
    modelLayout->addWidget(model);
    pill=new SelectionIndicator(this,SelectionIndicator::Shape::Pill,"workspacePill");
    setLiveModel("No live model","The engine holds no model");
    setCurrent(0);
    fitButtons();
}

void WorkspaceBar::setLessonChip(const QString &title,int done,int total,bool visible)
{
    chip->setVisible(visible);
    if(!visible) return;
    const QString shortTitle=title.size()>24?title.left(23)+QString::fromUtf8("\u2026"):title;
    chip->setText(QString("%1 \u00B7 %2/%3").arg(shortTitle).arg(done).arg(total));
    chip->setToolTip(QString("%1: %2 of %3 steps done. Click for the lesson map.").arg(title).arg(done).arg(total));
    chip->setAccessibleName(QString("Lesson %1, %2 of %3 steps done").arg(title).arg(done).arg(total));
    // The progress ring, drawn in the palette's accent at the button's DPR.
    const int side=chip->fontMetrics().height();
    const qreal dpr=chip->devicePixelRatioF();
    QPixmap ring(QSize(side,side)*dpr);
    ring.setDevicePixelRatio(dpr);
    ring.fill(Qt::transparent);
    QPainter p(&ring);
    p.setRenderHint(QPainter::Antialiasing);
    QColor track=palette().color(QPalette::WindowText);
    track.setAlphaF(0.25);
    const QRectF r(1.5,1.5,side-3,side-3);
    p.setPen(QPen(track,2.5));
    p.drawEllipse(r);
    p.setPen(QPen(palette().color(QPalette::Highlight),2.5,Qt::SolidLine,Qt::RoundCap));
    if(total>0 && done>0) p.drawArc(r,90*16,-int(360.0*16*qMin(done,total)/total));
    p.end();
    chip->setIcon(QIcon(ring));
    chip->setIconSize(QSize(side,side));
}

QToolButton *WorkspaceBar::button(int index) const
{
    return index>=0 && index<3?buttons[index]:nullptr;
}

void WorkspaceBar::setCurrent(int index)
{
    if(index<0 || index>2) return;
    const bool changed=index!=shown;
    const int previous=shown;
    shown=index;
    for(int i=0;i<3;++i) {
        const QSignalBlocker block(buttons[i]);
        buttons[i]->setChecked(i==index);
    }
    if(changed && pill) {
        // D-252 S1: Standard, in-out, from wherever the pill is now.
        pill->tint=Theme::selectedFill(Theme::current());
        pill->travel(buttons[previous],buttons[index]);
    }
    if(changed) {
        QAccessibleEvent event(buttons[index],QAccessible::Selection);
        QAccessible::updateAccessibility(&event);
    }
}

void WorkspaceBar::setDesignDirty(bool dirty)
{
    if(dirty==designDirty) return;
    designDirty=dirty;
    // The title-bar convention the workspace selector used before D-244.
    buttons[2]->setText(dirty?"Design *":"Design");
    buttons[2]->setAccessibleName(dirty?"Design workspace, unsaved changes":"Design workspace");
    buttons[2]->setToolTip(dirty?"Design workspace - the design has unsaved changes":"Design workspace");
}

void WorkspaceBar::setLiveModel(const QString &name,const QString &detail)
{
    model->setFullText(name,detail);
    caption->setAccessibleName("Live model");
}

// Equal widths that fit the widest label, the Design marker included, so the
// buttons never move when the marker or the workspace changes.
void WorkspaceBar::fitButtons()
{
    int width=0;
    for(int i=0;i<3;++i) {
        const QString saved=buttons[i]->text();
        for(const QString &text:{saved,i==2?QStringLiteral("Design *"):saved}) {
            buttons[i]->setText(text);
            buttons[i]->setMinimumWidth(0); buttons[i]->setMaximumWidth(QWIDGETSIZE_MAX);
            width=qMax(width,buttons[i]->sizeHint().width());
        }
        buttons[i]->setText(saved);
    }
    width+=4;
    for(auto button:buttons) button->setFixedWidth(width);
}

void WorkspaceBar::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if(event->type()==QEvent::FontChange || event->type()==QEvent::StyleChange) fitButtons();
}

// Tab enters the bar; the arrow keys, Home and End move between its buttons;
// Enter, Return and Space choose the focused one.
bool WorkspaceBar::eventFilter(QObject *object,QEvent *event)
{
    if(event->type()!=QEvent::KeyPress) return QWidget::eventFilter(object,event);
    auto key=static_cast<QKeyEvent *>(event);
    int at=-1;
    for(int i=0;i<3;++i) if(object==buttons[i]) at=i;
    if(at<0 || key->modifiers()&~(Qt::KeypadModifier)) return QWidget::eventFilter(object,event);
    int next=-1;
    switch(key->key()) {
    case Qt::Key_Left: case Qt::Key_Up: next=(at+2)%3; break;
    case Qt::Key_Right: case Qt::Key_Down: next=(at+1)%3; break;
    case Qt::Key_Home: next=0; break;
    case Qt::Key_End: next=2; break;
    case Qt::Key_Return: case Qt::Key_Enter: buttons[at]->click(); return true;
    default: return QWidget::eventFilter(object,event);
    }
    buttons[next]->setFocus(Qt::TabFocusReason);
    return true;
}
