#include "../shell.h"
#include "evaluator.h"
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QSpinBox>
#include <QVBoxLayout>

void Shell::showSweepDialog()
{
    if(auto existing=findChild<QDialog *>("designSweepDialog")){existing->raise();return;}
    auto dialog=new QDialog(this);dialog->setObjectName("designSweepDialog");dialog->setWindowTitle("Sweep");
    dialog->setAttribute(Qt::WA_DeleteOnClose);dialog->setWindowModality(Qt::WindowModal);
    const auto before=design;
    auto layout=new QVBoxLayout(dialog);auto form=new QFormLayout;layout->addLayout(form);
    auto body=new QComboBox;body->setObjectName("designSweepBody");
    for(const auto &f:design.features)if(!f.suppressed&&(f.role==Fluid::Role::Liquid||f.role==Fluid::Role::Gas))body->addItem(f.name,f.id);
    body->setCurrentIndex(qMax(0,body->findData(design.sweep.body)));form->addRow("Body",body);
    auto variable=new QComboBox;variable->setObjectName("designSweepVariable");variable->addItem("Fill fraction","fill");
    for(const auto &p:design.parameters)if(p.runtime)variable->addItem(p.name,p.name);
    variable->setCurrentIndex(qMax(0,variable->findData(design.sweep.variable)));form->addRow("Variable",variable);
    auto text=[&](const QString &title,const QString &name,const QString &value){auto edit=new QLineEdit(value);edit->setObjectName(name);form->addRow(title,edit);return edit;};
    auto from=text("From","designSweepFrom",design.sweep.from);
    auto to=text("To","designSweepTo",design.sweep.to);
    auto step=text("Step (positive magnitude)","designSweepStep",design.sweep.step);
    auto pushes=new QListWidget;pushes->setObjectName("designSweepPushes");pushes->setMaximumHeight(130);
    // Resolve the selected container's actual model axis, including placement.
    auto axisFor=[before](const QString &id) {
        auto candidate=before;candidate.sweep.body.clear();const auto study=Fluid::generate(candidate);
        QString label;
        for(auto it=study.bodyFeatureMembers.cbegin();it!=study.bodyFeatureMembers.cend();++it)if(it->contains(id))label=it.key();
        for(int k=0;k<study.containers.size();++k)if(study.containerBodies.value(study.containerFeatures.value(k)).contains(label))return study.containers[k].axis;
        return Fluid::Vec3{0,0,1};
    };
    const auto initialAxis=axisFor(body->currentData().toString());
    QVector<Fluid::Vec3> directions{{0,0,0},initialAxis,initialAxis*(-1),{0,1,0},{0,-1,0},{1,0,0},{-1,0,0}};
    const QStringList names{"none","+axis","-axis","+y","-y","+x","-x"};
    Fluid::Evaluator evaluator(design);
    for(int i=0;i<names.size();++i) {
        auto item=new QListWidgetItem(names[i],pushes);item->setFlags(item->flags()|Qt::ItemIsUserCheckable);
        bool checked=i==0;
        for(const auto &p:design.sweep.pushes) {
            const Fluid::Vec3 v{evaluator.value(p.x,nullptr).value_or(NAN),evaluator.value(p.y,nullptr).value_or(NAN),evaluator.value(p.z,nullptr).value_or(NAN)};
            if(Fluid::norm(v-directions[i])<1e-12)checked=true;
        }
        item->setCheckState(checked?Qt::Checked:Qt::Unchecked);
        if(i==0)item->setFlags(Qt::ItemIsSelectable); // baseline is always generated (D-192)
    }
    // Preserve custom pre-existing directions from scripts rather than erase them.
    for(const auto &p:design.sweep.pushes) {
        const Fluid::Vec3 v{evaluator.value(p.x,nullptr).value_or(NAN),evaluator.value(p.y,nullptr).value_or(NAN),evaluator.value(p.z,nullptr).value_or(NAN)};
        bool known=false;for(const auto &d:directions)known|=Fluid::norm(v-d)<1e-12;
        if(!known){directions.append(v);auto item=new QListWidgetItem("custom "+QString::number(directions.size()),pushes);item->setFlags(item->flags()|Qt::ItemIsUserCheckable);item->setCheckState(Qt::Checked);}
    }
    form->addRow("Starting pushes",pushes);
    auto bond=text("Push Bond","designSweepPushBond",design.sweep.pushBond);
    auto iterations=new QSpinBox;iterations->setObjectName("designSweepIterations");iterations->setRange(1,1000000);iterations->setValue(design.sweep.maxIterations);form->addRow("Max iterations",iterations);
    auto tolerance=text("Tolerance","designSweepTolerance",design.sweep.tolerance);
    auto hint=new QLabel("Fill is the liquid complement fraction; the selected body's target becomes (1-fill) times container volume. Pushes label acceleration directions. Each value always includes the unpushed continuation (none); checked pushes follow it. Obstacle volume is ignored. Results use engine model units.");hint->setWordWrap(true);layout->addWidget(hint);
    auto error=new QLabel;error->setObjectName("designSweepError");error->setWordWrap(true);layout->addWidget(error);
    for(auto edit:{from,to,step,bond,tolerance})connect(edit,&QLineEdit::textChanged,error,&QLabel::clear);
    auto buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);layout->addWidget(buttons);
    connect(buttons,&QDialogButtonBox::rejected,dialog,&QDialog::reject);
    connect(buttons,&QDialogButtonBox::accepted,this,[=]{
        if(!design.sameDocument(before)){error->setText("Design changed while configuring Sweep; close and reopen this dialog.");return;}
        auto after=design;auto &s=after.sweep;s.body=body->currentData().toString();s.variable=variable->currentData().toString();
        if(s.body.isEmpty()){error->setText("Choose an active Liquid or Gas body.");return;}
        s.from=from->text();s.to=to->text();s.step=step->text();s.pushBond=bond->text();s.tolerance=tolerance->text();s.maxIterations=iterations->value();s.pushes.clear();
        const auto axis=axisFor(s.body);
        auto resolved=directions;resolved[1]=axis;resolved[2]=axis*(-1);
        for(int i=1;i<pushes->count();++i)if(pushes->item(i)->checkState()==Qt::Checked) {
            const auto d=resolved[i];s.pushes.append({QString::number(d.x,'g',17),QString::number(d.y,'g',17),QString::number(d.z,'g',17)});
        }
        const auto generated=Fluid::generate(after);
        if(!generated.errors.isEmpty()){error->setText(generated.errors.join('\n'));return;}
        applyDesignEdit(after,"Configure Sweep");dialog->accept();
    });
    dialog->resize(480,650);dialog->move(mapToGlobal(rect().center())-QPoint(240,325));dialog->show();
}
