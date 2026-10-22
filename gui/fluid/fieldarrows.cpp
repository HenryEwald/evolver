#include "accelerationpanel.h"
#include "../shell.h"
#include "../theme.h"
#include "evaluator.h"
#include "orbit.h"
#include "vecmath.h"
#include <QPainter>
#include <QWidget>
namespace Fluid {
namespace {
class FieldArrows:public QWidget {
    Shell &shell;
public:
    explicit FieldArrows(Shell &s):QWidget(s.viewportCentre),shell(s) {
        setObjectName("accelerationFieldOverlay");setAttribute(Qt::WA_TransparentForMouseEvents);hide();
    }
    QSize sizeHint() const override { return {300,126}; }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing); const auto &t=Theme::tokens(Theme::current());
        p.setPen(t.border);p.setBrush(t.panel);p.drawRoundedRect(rect().adjusted(1,1,-1,-1),6,6);p.setPen(t.text);
        p.drawText(10,20,"Field (display only)");
        const auto &d=shell.design; const auto &a=d.acceleration;
        const auto model=a.model.isEmpty()?(d.gravity.enabled?QString("uniform"):QString("off")):a.model;
        p.drawText(10,39,model+"; radial / normal");
        Evaluator e(d);QString why;
        auto v=[&](const Vec3Expr &v) { return Vec3{e.value(v.x,&why).value_or(NAN),e.value(v.y,&why).value_or(NAN),e.value(v.z,&why).value_or(NAN)}; };
        const auto axis=unit(v(a.axis)),normal=unit(v(a.normal)),g=unit(v(d.gravity.direction));
        double mu=0,radius=0;for(const auto &b:orbitBodies())if(b.name==a.body){mu=b.mu;radius=b.radius;}
        auto number=[&](const QString &s){return e.value(s,&why).value_or(NAN);};
        if(!a.mu.isEmpty())mu=number(a.mu);
        if(!a.bodyRadius.isEmpty())radius=number(a.bodyRadius);
        const double omega=a.omega.isEmpty()?orbitOmega(mu,radius,number(a.altitude)):number(a.omega);
        const double load=number(d.units.system=="dimensionless"&&!d.gravity.bond.isEmpty()?d.gravity.bond:d.gravity.magnitude);
        auto arrow=[&](QPointF start,QPointF vector,const QColor &colour) {
            const double n=std::hypot(vector.x(),vector.y());if(!std::isfinite(n)||n<1e-12)return;
            const auto delta=vector*(15/n),end=start+delta;const QPointF side(-delta.y()/4,delta.x()/4);
            p.setPen(QPen(colour,2));p.drawLine(start,end);p.drawLine(end,end-delta*.3+side);p.drawLine(end,end-delta*.3-side);
        };
        // Independent layers: no schematic sum is presented as a physical result.
        for(int i=-1;i<=1;++i)for(int j=-1;j<=1;++j) {
            QPointF at(width()/2+i*qMin(50,width()/5),84+j*20);
            if((model=="gradient"||model=="both")&&omega>0&&std::isfinite(omega)) arrow(at,{(a.coefficient=="published"?6.:3.)*i,a.tidal=="full"?-double(j):0},t.accent);
            if((model=="uniform"||model=="both")&&d.gravity.enabled&&load!=0&&std::isfinite(load)) arrow(at+QPointF(-18,0),{dot(g,axis)*(load<0?-1:1),dot(g,normal)*(load<0?-1:1)},t.mutedText);
        }
        p.setPen(t.mutedText);p.drawText(10,120,"Gray U; accent GG; unit");
    }
};
}
QWidget *fieldArrowOverlay(Shell &shell)
{
    auto widget=shell.viewportCentre->findChild<QWidget *>("accelerationFieldOverlay");
    if(!widget)widget=new FieldArrows(shell);
    widget->setVisible(shell.designMode&&shell.property("accelerationArrows").toBool());widget->update();return widget;
}
}
