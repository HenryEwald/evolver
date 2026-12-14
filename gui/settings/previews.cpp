// gui/settings/previews.cpp: D-275 Task 20, the visual indicators beside setting rows.
#include "settings/previews.h"
#include "settings/settingsstore.h"
#include "navigation.h"
#include "numberdisplay.h"

#include <QButtonGroup>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QSignalBlocker>
#include <QToolButton>
#include <QVBoxLayout>

using namespace Settings;

namespace {

// A preview that shows the stored value, or the candidate the row's list
// highlights, and follows the store.
class ChoicePreview : public QWidget
{
public:
    ChoicePreview(const Spec &spec,SettingsStore &store,QWidget *parent)
        : QWidget(parent),spec(spec),store(&store)
    {
        connect(&store,&SettingsStore::changed,this,[this](const QString &key,const QVariant &) {
            if(key!=this->spec.key) return;
            candidate=QVariant();
            showValue();
        });
    }
    void setCandidate(const QVariant &value) { candidate=value;showValue(); }
    QVariant stored() const { return store->value(spec.key); }
    QString shown() const { return (candidate.isValid()?candidate:stored()).toString(); }

protected:
    virtual void showValue() { update(); }
    Spec spec;
    SettingsStore *store;
    QVariant candidate;
};

// Three mini windows, one per choice (System, Dark, Light), each a title
// strip, a side panel and a viewport square in that scheme's tokens. System
// shows Dark and Light split on the diagonal.
class ThemeSwatch : public ChoicePreview
{
public:
    static constexpr int tileW=64,tileH=44,gap=12,labelH=18;
    ThemeSwatch(const Spec &spec,SettingsStore &store,QWidget *parent) : ChoicePreview(spec,store,parent)
    {
        setObjectName("previewTheme");
        setAccessibleName(spec.title+" preview");
        setCursor(Qt::PointingHandCursor);
        setFixedSize(int(spec.choices.size())*(tileW+gap)+4,tileH+labelH+8);
    }

protected:
    QRect tile(int i) const { return QRect(4+i*(tileW+gap),4,tileW,tileH); }

    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const auto &now=Theme::tokens(Theme::current());
        const QString current=shown();
        for(int i=0;i<spec.choices.size();++i) {
            const auto &choice=spec.choices.at(i);
            const QRect r=tile(i);
            if(choice.value=="light") drawWindow(p,r,Theme::tokens(Theme::Scheme::Light));
            else if(choice.value=="dark") drawWindow(p,r,Theme::tokens(Theme::Scheme::Dark));
            else {
                QPainterPath upper;
                upper.moveTo(r.topLeft());upper.lineTo(r.topRight());upper.lineTo(r.bottomLeft());upper.closeSubpath();
                p.save();p.setClipPath(upper);drawWindow(p,r,Theme::tokens(Theme::Scheme::Dark));p.restore();
                QPainterPath lower;
                lower.moveTo(r.topRight());lower.lineTo(r.bottomRight());lower.lineTo(r.bottomLeft());lower.closeSubpath();
                p.save();p.setClipPath(lower);drawWindow(p,r,Theme::tokens(Theme::Scheme::Light));p.restore();
            }
            p.setBrush(Qt::NoBrush);
            if(choice.value==current) {
                p.setPen(QPen(now.accent,2));
                p.drawRoundedRect(QRectF(r).adjusted(-2,-2,2,2),5,5);
            } else {
                p.setPen(QPen(now.border,1));
                p.drawRoundedRect(QRectF(r).adjusted(-0.5,-0.5,0.5,0.5),4,4);
            }
            p.setPen(choice.value==current?now.text:now.mutedText);
            p.drawText(QRect(r.left()-gap/2,r.bottom()+4,tileW+gap,labelH),Qt::AlignCenter,choice.label);
        }
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        for(int i=0;i<spec.choices.size();++i)
            if(tile(i).adjusted(-2,-2,2,2+labelH).contains(event->position().toPoint())) {
                store->setValue(spec.key,spec.choices.at(i).value,"you");
                return;
            }
        ChoicePreview::mousePressEvent(event);
    }

private:
    static void drawWindow(QPainter &p,const QRect &r,const Theme::Tokens &t)
    {
        QPainterPath frame;
        frame.addRoundedRect(QRectF(r),4,4);
        p.save();
        p.setClipPath(frame,Qt::IntersectClip);
        p.fillRect(r,t.window);
        p.fillRect(QRect(r.left(),r.top(),r.width(),8),t.raised);
        p.fillRect(QRect(r.left()+r.width()-14,r.top()+3,8,2),t.mutedText);
        const QRect side(r.left(),r.top()+8,16,r.height()-8);
        p.fillRect(side,t.panel);
        p.fillRect(QRect(side.left()+3,side.top()+5,10,2),t.mutedText);
        p.fillRect(QRect(side.left()+3,side.top()+10,10,2),t.accent);
        p.fillRect(QRect(side.left()+3,side.top()+15,10,2),t.mutedText);
        const QRect view(side.right()+5,r.top()+12,r.width()-26,r.height()-16);
        QLinearGradient sky(view.topLeft(),view.bottomLeft());
        sky.setColorAt(0,t.viewportTop);
        sky.setColorAt(1,t.viewportBottom);
        p.fillRect(view,sky);
        p.setPen(QPen(t.border,1));
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(view).adjusted(0.5,0.5,-0.5,-0.5));
        p.restore();
    }
};

// "Now" at the stored digits, "With this" at the candidate digits, in the
// monospace font.
class NumberSample : public ChoicePreview
{
public:
    NumberSample(const Spec &spec,SettingsStore &store,QWidget *parent) : ChoicePreview(spec,store,parent)
    {
        setObjectName("previewNumber");
        setAccessibleName(spec.title+" preview");
        auto layout=new QVBoxLayout(this);
        layout->setContentsMargins(0,0,0,0);
        layout->setSpacing(1);
        const QFont mono=QFontDatabase::systemFont(QFontDatabase::FixedFont);
        for(auto **label : {&now,&with}) {
            *label=new QLabel;
            (*label)->setFont(mono);
            (*label)->setTextFormat(Qt::PlainText);
            layout->addWidget(*label);
        }
        now->setObjectName("previewNumberNow");
        with->setObjectName("previewNumberWith");
        showValue();
    }

protected:
    void showValue() override
    {
        now->setText(QString("%1%2").arg("Now",-11).arg(numberSampleLine(stored().toString().toInt())));
        with->setText(QString("%1%2").arg("With this",-11).arg(numberSampleLine(shown().toInt())));
    }

private:
    QLabel *now=nullptr,*with=nullptr;
};

// Segmented buttons, each choice's icon with its label underneath.
class ImageChoice : public ChoicePreview
{
public:
    ImageChoice(const Spec &spec,SettingsStore &store,QWidget *parent) : ChoicePreview(spec,store,parent)
    {
        QString suffix=spec.key;
        suffix.replace('/','_').replace('.','_');   // as SettingRow::objectSuffix
        setObjectName("previewImageChoice_"+suffix);
        setAccessibleName(spec.title);
        auto layout=new QHBoxLayout(this);
        layout->setContentsMargins(0,0,0,0);
        layout->setSpacing(2);
        group=new QButtonGroup(this);
        group->setExclusive(true);
        for(const auto &choice : spec.choices) {
            auto button=new QToolButton;
            button->setObjectName("previewChoice_"+choice.value);
            button->setText(choice.label);
            button->setCheckable(true);
            button->setMinimumWidth(72);
            button->setProperty("choiceValue",choice.value);
            button->setAccessibleName(spec.title+": "+choice.label);
            button->setAutoRaise(true);
            Theme::themed(button,choice.icon.isEmpty()?spec.icon:choice.icon);
            button->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
            button->setIconSize(QSize(28,28));
            button->setMinimumHeight(28+button->fontMetrics().height()+16);
            group->addButton(button);
            layout->addWidget(button);
            const QString value=choice.value;
            connect(button,&QToolButton::clicked,this,[this,value] { this->store->setValue(this->spec.key,value,"you"); });
        }
        showValue();
    }

protected:
    void showValue() override
    {
        const QString current=shown();
        for(auto *button : group->buttons()) {
            const QSignalBlocker block(button);
            button->setChecked(button->property("choiceValue").toString()==current);
        }
    }

private:
    QButtonGroup *group=nullptr;
};

// A three-button mouse beside what each button and the wheel do in the
// candidate preset.
class MouseMap : public ChoicePreview
{
public:
    MouseMap(const Spec &spec,SettingsStore &store,QWidget *parent) : ChoicePreview(spec,store,parent)
    {
        setObjectName("previewMouse");
        setAccessibleName(spec.title+" preview");
        setMinimumSize(460,96);
        showValue();
    }
    QSize sizeHint() const override { return QSize(460,96); }

protected:
    void showValue() override
    {
        const auto preset=mousePreset(shown());
        QStringList lines;
        for(const auto &[name,button] : buttons()) lines<<name+": "+mouseBindings(preset,button).join(", ");
        setAccessibleDescription(lines.join(". "));
        update();
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const auto &t=Theme::tokens(Theme::current());
        const QRectF body(6,4,54,86);
        p.setPen(QPen(t.border,1.2));
        p.setBrush(t.raised);
        p.drawRoundedRect(body,24,24);
        const double split=body.top()+34;
        p.drawLine(QPointF(body.left()+3,split),QPointF(body.right()-3,split));
        p.drawLine(QPointF(body.center().x(),body.top()+1),QPointF(body.center().x(),split));
        p.setPen(Qt::NoPen);
        p.setBrush(t.accent);
        p.drawRoundedRect(QRectF(body.center().x()-4,body.top()+10,8,16),4,4);

        const auto preset=mousePreset(shown());
        const QFontMetrics metrics(font());
        int nameWidth=0;
        for(const auto &[name,button] : buttons()) nameWidth=qMax(nameWidth,metrics.horizontalAdvance(name));
        int y=4;
        for(const auto &[name,button] : buttons()) {
            const QRect row(74,y,width()-78,20);
            p.setPen(t.mutedText);
            p.drawText(row,Qt::AlignLeft|Qt::AlignVCenter,name);
            p.setPen(t.text);
            p.drawText(row.adjusted(nameWidth+12,0,0,0),Qt::AlignLeft|Qt::AlignVCenter,
                       metrics.elidedText(mouseBindings(preset,button).join(" · "),Qt::ElideRight,row.width()-nameWidth-12));
            y+=22;
        }
    }

private:
    static QList<QPair<QString,Qt::MouseButton>> buttons()
    {
        return {{"Left",Qt::LeftButton},{"Middle",Qt::MiddleButton},{"Right",Qt::RightButton},{"Wheel",Qt::NoButton}};
    }
};

QString gestureName(Navigation::Gesture g)
{
    using G=Navigation::Gesture;
    switch(g) {
    case G::Select: return "Select";
    case G::Orbit: return "Orbit";
    case G::Pan: return "Pan";
    case G::Zoom: return "Zoom";
    case G::BoxZoom: return "Box zoom";
    case G::ContextMenu: return "Menu";
    case G::None: break;
    }
    return QString();
}

} // namespace

QWidget *Settings::makePreview(const Spec &spec,SettingsStore &store,QWidget *parent)
{
    switch(spec.preview) {
    case Preview::ThemeSwatch: return new ThemeSwatch(spec,store,parent);
    case Preview::NumberSample: return new NumberSample(spec,store,parent);
    case Preview::ImageChoice: return new ImageChoice(spec,store,parent);
    case Preview::MouseMap: return new MouseMap(spec,store,parent);
    case Preview::MotionSwatch: {
        auto swatch=new MotionSwatch(parent);
        const QString key=spec.key;
        auto follow=[swatch](const QVariant &value) {
            swatch->setPreviewMode(Motion::resolve(value.toString(),Motion::platformDefault()));
        };
        follow(store.value(key));
        QObject::connect(&store,&SettingsStore::changed,swatch,[follow,key](const QString &k,const QVariant &v) {
            if(k==key) follow(v);
        });
        swatch->setProperty("settingKey",key);
        swatch->setProperty("settingsStore",QVariant::fromValue<QObject *>(&store));
        return swatch;
    }
    case Preview::None:
    case Preview::SolverSketch: break;
    }
    return nullptr;
}

void Settings::setCandidate(QWidget *preview,const QVariant &value)
{
    if(auto *choice=dynamic_cast<ChoicePreview *>(preview)) { choice->setCandidate(value);return; }
    if(auto *swatch=dynamic_cast<MotionSwatch *>(preview)) {
        // A swatch carries its row's key and store; an invalid value returns to the stored mode.
        QVariant shown=value;
        auto *store=qobject_cast<SettingsStore *>(swatch->property("settingsStore").value<QObject *>());
        if(!shown.isValid() && store) shown=store->value(swatch->property("settingKey").toString());
        if(shown.isValid()) swatch->setPreviewMode(Motion::resolve(shown.toString(),Motion::platformDefault()));
    }
}

QString Settings::numberSampleValue() { return QStringLiteral("4.21473829136518"); }

QString Settings::numberSampleLine(int digits)
{
    return digits<=0?numberSampleValue():NumberDisplay::format(numberSampleValue(),digits);
}

ViewPresentation::NavPreset Settings::mousePreset(const QString &value)
{
    using P=ViewPresentation::NavPreset;
    return value=="fusion"?P::Fusion:value=="ansys"?P::Ansys:P::Evolver;
}

QStringList Settings::mouseBindings(ViewPresentation::NavPreset preset,Qt::MouseButton button)
{
    if(button==Qt::NoButton) return {"Scroll: Zoom"};
    QStringList lines;
    const QList<QPair<Qt::KeyboardModifiers,QString>> modifiers={
        {Qt::NoModifier,"Drag"},{Qt::ShiftModifier,"Shift+drag"},{Qt::ControlModifier,"Ctrl+drag"}};
    for(const auto &[modifier,label] : modifiers) {
        const QString name=gestureName(Navigation::classifyDrag(preset,button,modifier));
        if(!name.isEmpty()) lines<<label+": "+name;
    }
    const QString click=gestureName(Navigation::classifyClick(preset,button));
    if(!click.isEmpty()) lines<<"Click: "+click;
    if(lines.isEmpty()) lines<<"Not used";
    return lines;
}

QList<QPair<QColor,QColor>> Settings::previewTextPairs(Theme::Scheme scheme)
{
    const auto &t=Theme::tokens(scheme);
    // Labels sit on the row (window) or a page panel.
    return {{t.text,t.window},{t.mutedText,t.window},{t.text,t.panel},{t.mutedText,t.panel}};
}

// MotionSwatch, moved unchanged from appearancedialog.cpp.
MotionSwatch::MotionSwatch(QWidget *parent) : QWidget(parent)
{
    setObjectName("interfaceMotionPreview");
    setAccessibleName("Interface motion preview");
    setFixedSize(180, 36);
    tick.setInterval(1400);
    connect(&tick, &QTimer::timeout, this, [this] { step(); });
    tick.start();
}

void MotionSwatch::setPreviewMode(Motion::Mode m) { previewMode = m; step(); }

void MotionSwatch::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const auto t = Theme::tokens(Theme::current());
    const QRectF slot0(4, 6, 80, 24), slot1(96, 6, 80, 24);
    p.setPen(QPen(t.border, 1));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(slot0, 6, 6);
    p.drawRoundedRect(slot1, 6, 6);
    QColor fill = t.accent;
    fill.setAlphaF(alpha);
    p.setPen(Qt::NoPen);
    p.setBrush(fill);
    p.drawRoundedRect(slot0.translated((slot1.left() - slot0.left()) * x, 0), 6, 6);
}

void MotionSwatch::step()
{
    on = !on;
    const double to = on ? 1 : 0;
    const int move = Motion::durationFor(previewMode, Motion::Standard, true, Motion::scale());
    const int fade = Motion::durationFor(previewMode, Motion::Standard, false, Motion::scale());
    QPointer<MotionSwatch> self(this);
    if (move > 0) {
        Motion::animate(this, "x", x, to, move, Motion::inOut(), [self](const QVariant &v) { if (self) { self->x = v.toDouble(); self->update(); } });
    } else {
        Motion::animate(this, "x", x, to, 0, Motion::inOut(), [self](const QVariant &v) { if (self) { self->x = v.toDouble(); self->update(); } });
        Motion::animate(this, "alpha", 0.25, 1.0, fade, Motion::out(), [self](const QVariant &v) { if (self) { self->alpha = v.toDouble(); self->update(); } });
    }
}
