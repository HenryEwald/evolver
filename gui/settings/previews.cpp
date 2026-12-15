// gui/settings/previews.cpp: D-275 Task 20, the visual indicators beside setting rows.
#include "settings/previews.h"
#include "settings/settingsstore.h"
#include "navigation.h"
#include "numberdisplay.h"

#include <QApplication>
#include <QButtonGroup>
#include <QKeyEvent>
#include <QFontDatabase>
#include <QHash>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QSignalBlocker>
#include <QToolButton>
#include <QVBoxLayout>
#include <cmath>

using namespace Settings;

namespace {

// A preview that shows the stored value, or the candidate the row's list
// highlights, and follows the store.
class ChoicePreview : public QWidget
{
public:
    ChoicePreview(const Spec &spec,SettingsStore &store,QWidget *parent)
        : QWidget(parent),spec(spec),store(&store),hoverer(new HoverPreviewer(spec,store,this))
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
    HoverPreviewer *hoverer;    // Task 22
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
        setMouseTracking(true);     // Task 22: hover a tile to preview it
        showValue();
    }

protected:
    // Task 31: the description names the tiles and the one shown as chosen.
    void showValue() override
    {
        QStringList labels;
        QString chosen;
        for(const auto &choice : spec.choices) {
            labels<<choice.label;
            if(choice.value==shown()) chosen=choice.label;
        }
        setAccessibleDescription("Sample windows for "+labels.join(", ")+(chosen.isEmpty()?QString():". Shown: "+chosen));
        update();
    }
    QRect tile(int i) const { return QRect(4+i*(tileW+gap),4,tileW,tileH); }
    int tileAt(const QPoint &at) const
    {
        for(int i=0;i<spec.choices.size();++i)
            if(tile(i).adjusted(-2,-2,2,2+labelH).contains(at)) return i;
        return -1;
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        const int i=tileAt(event->position().toPoint());
        if(i!=hovered) {
            hovered=i;
            if(i>=0) hoverer->hover(spec.choices.at(i).value); else hoverer->leave();
        }
        ChoicePreview::mouseMoveEvent(event);
    }

    void leaveEvent(QEvent *event) override
    {
        hovered=-1;
        hoverer->leave();
        ChoicePreview::leaveEvent(event);
    }

    int hovered=-1;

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
                hoverer->leave();   // the write ended the preview; stop a pending one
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
        setAccessibleDescription("Now "+now->text().mid(11).trimmed()+". With this "+with->text().mid(11).trimmed());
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
        setAccessibleDescription(spec.summary);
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
            hoverer->watch(button,[value] { return QVariant(value); });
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

// Task 21: a painted sketch of what a solver or topology switch does,
// 120 x 56. Static in Reduced and Off; in Full a short loop draws the
// sketch in and holds it (Motion::loops). The accessible description is the
// row summary.
class SolverSketch : public QWidget
{
public:
    SolverSketch(const Spec &spec,SettingsStore &store,QWidget *parent)
        : QWidget(parent),spec(spec),store(&store),kind(solverSketchKind(spec))
    {
        QString suffix=spec.key;
        suffix.replace('/','_').replace('.','_');   // as SettingRow::objectSuffix
        setObjectName("previewSolver_"+suffix);
        setAccessibleName(spec.title+" sketch");
        setAccessibleDescription(spec.summary);
        setToolTip(spec.summary);
        setFixedSize(120,56);
        connect(&store,&SettingsStore::changed,this,[this](const QString &key,const QVariant &) {
            if(key==this->spec.key) update();
        });
    }
    double phase() const { return shownPhase; }

protected:
    void showEvent(QShowEvent *event) override { QWidget::showEvent(event);running=true;loop(); }
    void hideEvent(QHideEvent *event) override
    {
        running=false;
        Motion::finish(this,"phase");
        QWidget::hideEvent(event);
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const auto &t=Theme::tokens(Theme::current());
        p.setPen(QPen(t.border,1));
        p.setBrush(t.panel);
        p.drawRoundedRect(QRectF(rect()).adjusted(0.5,0.5,-0.5,-0.5),5,5);
        p.setBrush(Qt::NoBrush);
        // The last fifth of the loop holds the finished sketch.
        const double f=qBound(0.0,shownPhase*1.25,1.0);
        if(kind=="cg" || kind=="ribiere") drawGradient(p,t,f,kind=="ribiere");
        else if(kind=="check_increase") drawCheckIncrease(p,t,f);
        else if(kind=="area_normalization") drawNormalization(p,t,f);
        else if(kind=="jiggle") drawJiggle(p,t,f);
        else if(kind=="runge_kutta") drawRungeKutta(p,t,f);
        else if(kind=="diffusion") drawDiffusion(p,t,f);
        else if(kind=="autopop") drawAutopop(p,t,f);
        else if(kind=="autochop") drawAutochop(p,t,f);
    }

private:
    void loop()
    {
        QPointer<SolverSketch> self(this);
        if(!running || !Motion::loops()) {
            shownPhase=1;
            update();
            return;
        }
        // Three Flash lengths: about two seconds in Full at scale 1.
        Motion::animate(this,"phase",0.0,1.0,3*Motion::duration(Motion::Flash),QEasingCurve(QEasingCurve::Linear),
                        [self](const QVariant &v) { if(self) { self->shownPhase=v.toDouble();self->update(); } },
                        [self] { if(self) QTimer::singleShot(0,self,[self] { if(self) self->loop(); }); });
    }

    static QFont smallFont(const QWidget *w)
    {
        QFont font=w->font();
        font.setPointSizeF(qMax(6.5,font.pointSizeF()*0.75));
        return font;
    }

    // The polyline up to fraction f of its length.
    static void drawPartial(QPainter &p,const QList<QPointF> &points,double f)
    {
        double total=0;
        for(int i=1;i<points.size();++i) total+=QLineF(points[i-1],points[i]).length();
        double left=total*f;
        QPainterPath path(points.first());
        for(int i=1;i<points.size() && left>0;++i) {
            QLineF segment(points[i-1],points[i]);
            if(segment.length()<=left) { path.lineTo(points[i]);left-=segment.length(); }
            else { path.lineTo(segment.pointAt(left/segment.length()));left=0; }
        }
        p.strokePath(path,p.pen());
    }

    static void arrow(QPainter &p,const QPointF &from,const QPointF &to,const QColor &color,double width=1.4)
    {
        p.setPen(QPen(color,width,Qt::SolidLine,Qt::RoundCap));
        p.drawLine(from,to);
        QLineF back(to,from);
        if(back.length()<3) return;
        const double size=qMin(4.0,back.length()*0.5);
        QLineF wing=back;wing.setLength(size);
        wing.setAngle(back.angle()+30);p.drawLine(wing);
        wing.setAngle(back.angle()-30);p.drawLine(wing);
    }

    static void dot(QPainter &p,const QPointF &at,const QColor &color,double radius=2.2)
    {
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawEllipse(at,radius,radius);
        p.setBrush(Qt::NoBrush);
    }

    // A smooth path through the points (Catmull-Rom as cubics).
    static QPainterPath smooth(const QList<QPointF> &q)
    {
        QPainterPath path(q.first());
        for(int i=0;i+1<q.size();++i) {
            const QPointF p0=q[qMax(0,i-1)],p1=q[i],p2=q[i+1],p3=q[qMin(int(q.size())-1,i+2)];
            path.cubicTo(p1+(p2-p0)/6,p2-(p3-p1)/6,p2);
        }
        return path;
    }

    // Elliptic contours; steepest descent zig-zags (muted) while conjugate
    // gradient reaches the centre in two steps (accent).
    void drawGradient(QPainter &p,const Theme::Tokens &t,double f,bool ribiere) const
    {
        const QPointF centre(82,28);
        p.save();
        p.translate(centre);
        p.rotate(-18);
        p.setPen(QPen(t.border,1));
        p.setBrush(Qt::NoBrush);
        for(const auto &[a,b] : {std::pair{42.0,17.0},std::pair{29.0,11.5},std::pair{16.0,6.5}}) p.drawEllipse(QPointF(),a,b);
        p.restore();
        const QPointF start(14,20);
        p.setPen(QPen(t.mutedText,1.1,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        drawPartial(p,{start,{30,42},{44,18},{57,39},{66,22},{75,34},centre},f);
        const QPointF middle=ribiere?QPointF(56,46):QPointF(60,42);
        p.setPen(QPen(t.accent,1.8,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        drawPartial(p,{start,middle,centre},f);
        dot(p,start,t.text);
        if(f>=1) dot(p,centre,t.accent,2.6);
        if(ribiere) {
            p.setFont(smallFont(this));
            p.setPen(t.text);
            p.drawText(QRectF(62,40,30,14),Qt::AlignLeft|Qt::AlignVCenter,"PR");
        }
    }

    // An energy curve with downhill steps kept and the uphill one crossed out.
    void drawCheckIncrease(QPainter &p,const Theme::Tokens &t,double f) const
    {
        const QList<QPointF> curve={{8,8},{24,20},{40,34},{52,30},{64,14},{80,30},{96,44},{112,48}};
        p.setPen(QPen(t.mutedText,1.2));
        p.setBrush(Qt::NoBrush);
        p.drawPath(smooth(curve));
        const QPointF a(24,20),b(40,34),up(64,14),down(96,44);
        dot(p,a,t.text);
        if(f>0.05) arrow(p,a,QLineF(a,b).pointAt(qMin(1.0,f/0.3)),t.accent);
        if(f>0.3) { dot(p,b,t.text);arrow(p,b,QLineF(b,up).pointAt(qMin(1.0,(f-0.3)/0.3)),t.mutedText); }
        if(f>0.6) {
            const QPointF mid=QLineF(b,up).pointAt(0.55);
            p.setPen(QPen(t.cautionText,1.8,Qt::SolidLine,Qt::RoundCap));
            p.drawLine(mid+QPointF(-4,-4),mid+QPointF(4,4));
            p.drawLine(mid+QPointF(-4,4),mid+QPointF(4,-4));
        }
        if(f>0.7) arrow(p,b,QLineF(b,down).pointAt(qMin(1.0,(f-0.7)/0.3)),t.accent);
        if(f>=1) dot(p,down,t.accent,2.6);
    }

    // Normals of equal length (on) beside normals scaled by the area around
    // each vertex (off). The half matching the stored value is in accent.
    void drawNormalization(QPainter &p,const Theme::Tokens &t,double f) const
    {
        const bool on=store->value(spec.key).toBool();
        p.setPen(QPen(t.border,1));
        p.drawLine(QPointF(60,6),QPointF(60,50));
        p.setFont(smallFont(this));
        for(int half=0;half<2;++half) {
            const bool active=(half==0)==on;
            const QColor ink=active?t.accent:t.mutedText;
            const double x0=half*60;
            const QList<double> xs=half==0?QList<double>{8,22,36,50}:QList<double>{8,14,32,52};
            QList<QPointF> points;
            for(double x : xs) points<<QPointF(x0+x,40-8*std::sin((x-8)/42*3.14159));
            p.setPen(QPen(t.mutedText,1.2));
            p.drawPath(smooth(points));
            for(int i=0;i<points.size();++i) {
                const QPointF prev=points[qMax(0,i-1)],next=points[qMin(int(points.size())-1,i+1)];
                QLineF normal(points[i],points[i]+QPointF((next-prev).y(),-(next-prev).x()));
                double length=14;
                if(half==1) length=qBound(4.0,QLineF(prev,next).length()*0.6,22.0);
                normal.setLength(qMax(0.5,length*f));
                arrow(p,normal.p1(),normal.p2(),ink,1.3);
                dot(p,points[i],t.text,1.6);
            }
            p.setPen(active?t.text:t.mutedText);
            p.drawText(QRectF(x0+2,42,56,13),Qt::AlignCenter,half==0?"On":"Off");
        }
    }

    // A vertex with small random displacement arrows.
    void drawJiggle(QPainter &p,const Theme::Tokens &t,double f) const
    {
        const QPointF v(60,28);
        p.setPen(QPen(t.mutedText,1.2));
        for(const QPointF &n : {QPointF(22,10),QPointF(28,48),QPointF(96,8),QPointF(102,44),QPointF(60,52)}) p.drawLine(v,n);
        // Fixed pseudo-random directions and lengths, so captures repeat.
        const QList<QPair<double,double>> moves={{20,12},{95,8},{160,13},{230,9},{300,11},{345,7}};
        const int shown=qBound(0,int(std::ceil(f*moves.size())),int(moves.size()));
        for(int i=0;i<shown;++i) {
            QLineF move(v,v+QPointF(1,0));
            move.setAngle(moves[i].first);
            move.setLength(moves[i].second);
            arrow(p,v,move.p2(),t.accent,1.3);
        }
        dot(p,v,t.text,2.8);
    }

    // A curved path; one step evaluates the motion at four points.
    void drawRungeKutta(QPainter &p,const Theme::Tokens &t,double f) const
    {
        const QList<QPointF> curve={{8,46},{30,40},{52,30},{74,18},{96,11},{112,9}};
        p.setPen(QPen(t.mutedText,1.2));
        p.drawPath(smooth(curve));
        const QPointF a(30,40),b(74,18);
        arrow(p,a,b,t.accent,1.6);
        dot(p,a,t.text);
        dot(p,b,t.text);
        // k1 at the start, k2 and k3 at the middle, k4 at the end, set off the chord.
        const QList<QPointF> stages={{36,30},{48,22},{56,36},{68,10}};
        const int shown=qBound(0,int(std::ceil(f*stages.size())),int(stages.size()));
        for(int i=0;i<shown;++i) dot(p,stages[i],t.accent,2.2);
    }

    // Two bodies sharing a wall; gas crosses it from the higher pressure.
    void drawDiffusion(QPainter &p,const Theme::Tokens &t,double f) const
    {
        QColor high=t.accent;high.setAlphaF(0.22);
        QColor low=t.accent;low.setAlphaF(0.08);
        const QRectF left(8,8,52,40),right(60,8,52,40);
        p.setPen(Qt::NoPen);
        p.setBrush(high);p.drawRoundedRect(left,4,4);
        p.setBrush(low);p.drawRoundedRect(right,4,4);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(t.mutedText,1.2));
        p.drawRoundedRect(left.united(right),4,4);
        p.setPen(QPen(t.text,1.6));
        p.drawLine(QPointF(60,8),QPointF(60,48));
        const double shift=(f-0.5)*10;
        for(double y : {18.0,28.0,38.0}) arrow(p,QPointF(48+shift,y),QPointF(70+shift,y),t.accent,1.4);
    }

    // A short edge collapsing to one vertex.
    void drawAutopop(QPainter &p,const Theme::Tokens &t,double f) const
    {
        auto star=[&](const QPointF &c,double half,const QColor &edge) {
            const QPointF l=c-QPointF(half,0),r=c+QPointF(half,0);
            p.setPen(QPen(t.mutedText,1.2));
            p.drawLine(l,c+QPointF(-18,-16));p.drawLine(l,c+QPointF(-18,16));
            p.drawLine(r,c+QPointF(18,-16));p.drawLine(r,c+QPointF(18,16));
            if(half>0.3) { p.setPen(QPen(edge,2.2,Qt::SolidLine,Qt::RoundCap));p.drawLine(l,r); }
            dot(p,l,t.text);dot(p,r,t.text);
        };
        star(QPointF(28,28),6,t.accent);
        arrow(p,QPointF(52,28),QPointF(68,28),t.mutedText,1.2);
        star(QPointF(92,28),6*(1-f),t.accent);
        if(f>=1) dot(p,QPointF(92,28),t.accent,2.8);
    }

    // A long edge split at its middle.
    void drawAutochop(QPainter &p,const Theme::Tokens &t,double f) const
    {
        const QPointF a(8,36),b(50,20),c(72,36),d(114,20);
        p.setPen(QPen(t.accent,2.2,Qt::SolidLine,Qt::RoundCap));
        p.drawLine(a,b);
        dot(p,a,t.text);dot(p,b,t.text);

        arrow(p,QPointF(54,30),QPointF(66,30),t.mutedText,1.2);
        p.setPen(QPen(t.accent,2.2,Qt::SolidLine,Qt::RoundCap));
        p.drawLine(c,d);
        dot(p,c,t.text);dot(p,d,t.text);
        if(f>0.3) dot(p,QLineF(c,d).pointAt(0.5),t.accent,2.6*qMin(1.0,(f-0.3)/0.4));
    }

    Spec spec;
    SettingsStore *store;
    QString kind;
    double shownPhase=1;
    bool running=false;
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
    case Preview::None: break;
    case Preview::SolverSketch:
        if(!solverSketchKind(spec).isEmpty()) return new SolverSketch(spec,store,parent);
        break;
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

QList<QPair<QColor,QColor>> Settings::windowTextPairs(Theme::Scheme scheme)
{
    const auto &t=Theme::tokens(scheme);
    const QColor fill=Theme::selectedFill(scheme);
    // Window and Base are window and panel; AlternateBase (the command chip)
    // is raised; PlaceholderText (summaries, "Also on", history notes) is
    // mutedText; Link (the no-match link) is accent.
    return {{t.text,t.window},{t.mutedText,t.window},{t.text,t.panel},{t.mutedText,t.panel},
            {t.text,t.raised},{Theme::readableOn(fill),fill},{t.accent,t.window}};
}

// MotionSwatch, moved unchanged from appearancedialog.cpp.
MotionSwatch::MotionSwatch(QWidget *parent) : QWidget(parent)
{
    setObjectName("interfaceMotionPreview");
    setAccessibleName("Interface motion preview");
    setAccessibleDescription("A block moves between two slots at the chosen motion level");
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

QString Settings::solverSketchKind(const Spec &spec)
{
    static const QHash<QString,QString> kinds={
        {"solver.conjugate_gradient","cg"},{"solver.ribiere","ribiere"},{"solver.check_increase","check_increase"},
        {"solver.area_normalization","area_normalization"},{"solver.jiggle","jiggle"},
        {"solver.runge_kutta","runge_kutta"},{"solver.diffusion","diffusion"},
        {"topology_settings.autopop","autopop"},{"topology_settings.autochop","autochop"}};
    return kinds.value(spec.statePath);
}

namespace {
bool hoverForced=false;
} // namespace

bool Settings::hoverPreviewEnabled(const SettingsStore &store)
{
    return hoverForced || (Motion::mode()!=Motion::Mode::Off && !store.verification());
}

void Settings::setHoverPreviewForced(bool on) { hoverForced=on; }

HoverPreviewer::HoverPreviewer(const Spec &spec,SettingsStore &store,QObject *parent)
    : QObject(parent),spec(spec),store(&store)
{
    delay.setSingleShot(true);
    delay.setInterval(hoverDelayMs);
    connect(&delay,&QTimer::timeout,this,[this] { fire(); });
}

HoverPreviewer::~HoverPreviewer()
{
    if(previewing()) store->endPreview();
    if(escWatch) qApp->removeEventFilter(this);
}

void HoverPreviewer::watch(QWidget *widget,std::function<QVariant()> candidate)
{
    widget->installEventFilter(this);
    watched.insert(widget,std::move(candidate));
    connect(widget,&QObject::destroyed,this,[this](QObject *gone) { watched.remove(gone); });
}

void HoverPreviewer::hover(const QVariant &candidate)
{
    if(!store || !spec.hoverPreview || spec.scope==Scope::Engine) return;
    pending=candidate;
    delay.start();
}

void HoverPreviewer::leave()
{
    delay.stop();
    pending=QVariant();
    if(previewing()) store->endPreview();
    if(escWatch) { qApp->removeEventFilter(this);escWatch=false; }
}

bool HoverPreviewer::previewing() const
{
    return escWatch && store && store->previewKey()==spec.key;
}

void HoverPreviewer::fire()
{
    if(!store || !pending.isValid() || !hoverPreviewEnabled(*store)) return;
    if(!store->preview(spec.key,pending)) return;
    // Esc anywhere ends the preview while it lasts.
    if(!escWatch) { qApp->installEventFilter(this);escWatch=true; }
}

bool HoverPreviewer::eventFilter(QObject *object,QEvent *event)
{
    switch(event->type()) {
    case QEvent::Enter:
        if(auto it=watched.constFind(object);it!=watched.constEnd()) hover(it.value()());
        break;
    case QEvent::Leave:
        if(watched.contains(object)) leave();
        break;
    case QEvent::KeyPress:
        if(escWatch && static_cast<QKeyEvent *>(event)->key()==Qt::Key_Escape) { const bool was=previewing();leave();if(was) return true; }
        break;
    case QEvent::MouseButtonPress:
        // A click commits; the store ends the preview when it writes.
        if(watched.contains(object)) delay.stop();
        break;
    default:
        break;
    }
    return QObject::eventFilter(object,event);
}
