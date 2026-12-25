#include "theme.h"
#include "figurespanel.h"
#include "shell.h"
#include "engine.h"
#include "mcp/policy.h"
#include <QComboBox>
#include <QBuffer>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGroupBox>
#include <QHeaderView>
#include <QImageReader>
#include <QJsonDocument>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include "testwritepolicy.h"
#include <QSplitter>
#include <QTableWidget>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>
namespace {
class FigureImage:public QLabel {
public:
    QPixmap original;
    void showImage(const QImage &image) {original=QPixmap::fromImage(image);resizePreview();}
protected:
    void resizeEvent(QResizeEvent *event) override {QLabel::resizeEvent(event);resizePreview();}
private:
    void resizePreview(){if(!original.isNull())setPixmap(original.scaled(size(),Qt::KeepAspectRatio,Qt::SmoothTransformation));}
};
QByteArray read(const QString &path) {QFile f(path);return !path.isEmpty()&&f.open(QIODevice::ReadOnly)&&f.size()<=16*1024*1024?f.readAll():QByteArray();}
QByteArray digest(const QByteArray &bytes) {return QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex();}
QString value(const QJsonValue &v) {return v.isObject()?QString::fromUtf8(QJsonDocument(v.toObject()).toJson(QJsonDocument::Compact)):v.toVariant().toString();}
}
FiguresPanel::FiguresPanel(Shell &s,QString project,QString target):QWidget(&s),shell(s),root(project),id(target)
{
    setObjectName("figuresPanel");auto layout=new QVBoxLayout(this);auto panes=new QSplitter;layout->addWidget(panes,1);
    auto pane=[&](QString title,QString name){auto box=new QGroupBox(title);auto content=new QVBoxLayout(box);auto label=new FigureImage;label->setObjectName(name);label->setAlignment(Qt::AlignCenter);label->setMinimumSize(80,120);label->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Expanding);content->addWidget(label);panes->addWidget(box);return label;};
    published=pane("Published crop","figurePublished");overlay=pane("Trace overlay","figureOverlay");replication=pane("Replication","figureReplication");
    summary=new QLabel;summary->setTextFormat(Qt::PlainText);summary->setWordWrap(true);layout->addWidget(summary);
    message=new QLabel;message->setObjectName("figureMessage");message->setTextFormat(Qt::PlainText);message->setWordWrap(true);layout->addWidget(message);
    // D-253: Approve is the panel's one filled action; Reject discards.
    auto button=[&](QString title,QString name,auto callback){auto b=new QPushButton(title);b->setObjectName(name);layout->addWidget(b,0,Qt::AlignLeft);connect(b,&QPushButton::clicked,this,callback);
        Theme::setRole(b,name=="figureApprove"?"primary":name=="figureReject"?"caution":"command",name=="figureApprove"?"check":name=="figureReject"?"x":name=="figureCapture"?"camera":"pen-line");};
    button("Approve trace","figureApprove",[this]{approve(true);});button("Reject trace","figureReject",[this]{approve(false);});
    button("Edit calibration…","figureCalibration",[this]{if(!approve(false))return;const auto file=path("figures/"+id+"/calibration.json");if(!file.isEmpty())QDesktopServices::openUrl(QUrl::fromLocalFile(file));});
    views=new QComboBox;views->setObjectName("figureSavedView");for(const auto &view:shell.viewport->presentation.views)views->addItem(view.name);layout->addWidget(views);
    button("Capture replication with saved view","figureCapture",[this]{capture();});
    metrics=new QTableWidget;metrics->setObjectName("figureMetrics");metrics->setColumnCount(2);metrics->setHorizontalHeaderLabels({"Metric","Recorded value"});metrics->setEditTriggers(QAbstractItemView::NoEditTriggers);metrics->horizontalHeader()->setStretchLastSection(true);layout->addWidget(metrics);reload();
}
QString FiguresPanel::path(const QString &relative,bool write) const
{
    Mcp::Policy policy;policy.addRoot(root,write);const auto file=QDir(root).filePath(relative);QString why;return (write?policy.canWrite(file,&why):policy.canRead(file,&why))?file:QString();
}
void FiguresPanel::reload()
{
    shownTrace=read(path("figures/"+id+"/trace.csv"));shownCalibration=read(path("figures/"+id+"/calibration.json"));shownOverlay=read(path("figures/"+id+"/overlay.png"));shownCrop=read(path("figures/"+id+"/published.png"));
    auto image=[&](QLabel *label,const QByteArray &bytes){auto preview=static_cast<FigureImage *>(label);preview->original={};QBuffer buffer;buffer.setData(bytes);buffer.open(QIODevice::ReadOnly);QImageReader reader(&buffer);const auto size=reader.size();if(!size.isValid()||qint64(size.width())*size.height()>100000000){label->setText("Image unavailable");return;}reader.setScaledSize(size.scaled(1024,768,Qt::KeepAspectRatio));const auto result=reader.read();if(result.isNull())label->setText("Cannot decode image");else preview->showImage(result);};
    image(published,shownCrop);image(overlay,shownOverlay);image(replication,read(path("figures/"+id+"/replication.png")));
    const auto calibration=QJsonDocument::fromJson(shownCalibration).object();const auto metadata=calibration["trace_metadata"].toObject();summary->setText("Target "+id+"\nCalibration: x "+value(calibration["x"])+"; y "+value(calibration["y"])+"\nCheck against text: "+value(metadata["text_reference"])+"; traced value "+value(metadata["reference_value"])+"; error "+value(metadata["reference_error"]));
    QString why;const auto project=Research::loadProject(root,&why);metrics->setRowCount(0);if(!project){message->setText(why);return;}
    for(const auto &t:project->targets)if(t.id==id){auto data=QJsonDocument::fromJson(read(path(t.result))).object()["metrics"].toObject();for(auto it=data.begin();it!=data.end();++it){const int row=metrics->rowCount();metrics->insertRow(row);metrics->setItem(row,0,new QTableWidgetItem(it.key()));metrics->setItem(row,1,new QTableWidgetItem(value(it.value())));}const bool valid=t.trace["sha256"].toString()==QString::fromLatin1(digest(shownTrace))&&t.trace["calibration_sha256"].toString()==QString::fromLatin1(digest(shownCalibration))&&t.trace["overlay_sha256"].toString()==QString::fromLatin1(digest(shownOverlay))&&t.trace["crop_sha256"].toString()==QString::fromLatin1(digest(shownCrop));message->setText(t.trace["approved_by"].toString().isEmpty()?"Trace approval pending":valid?"Approved by "+t.trace["approved_by"].toString()+" at "+t.trace["approved_at"].toString():"Files changed since approval; review again");}
}
bool FiguresPanel::approve(bool accepted)
{
    QString why;auto project=Research::loadProject(root,&why);
    if(!project){message->setText(why);return false;}
    if(accepted&&(shownTrace.isEmpty()||shownOverlay.isEmpty()||shownCrop.isEmpty()||!QJsonDocument::fromJson(shownCalibration).isObject()||overlay->pixmap().isNull()||published->pixmap().isNull())){message->setText("Trace, valid calibration, published crop and overlay are required before approval (16 MiB per file).");return false;}
    if(accepted&&(read(path("figures/"+id+"/trace.csv"))!=shownTrace||read(path("figures/"+id+"/calibration.json"))!=shownCalibration||read(path("figures/"+id+"/overlay.png"))!=shownOverlay||read(path("figures/"+id+"/published.png"))!=shownCrop)){message->setText("Files changed while displayed; reopen Figures and review again.");return false;}
    for(auto &t:project->targets)if(t.id==id) {
        t.trace.remove("approved_by");t.trace.remove("approved_at");
        if(accepted) {
            t.trace["approved_by"]=qEnvironmentVariable("USERNAME",qEnvironmentVariable("USER","user"));
            t.trace["approved_at"]=QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
            t.trace["sha256"]=QString::fromLatin1(digest(shownTrace));
            t.trace["calibration_sha256"]=QString::fromLatin1(digest(shownCalibration));
            t.trace["overlay_sha256"]=QString::fromLatin1(digest(shownOverlay));
            t.trace["crop_sha256"]=QString::fromLatin1(digest(shownCrop));
            t.trace.remove("rejected_at");
        } else t.trace["rejected_at"]=QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
        if(!Research::saveProject(*project,&why)){message->setText(why);return false;}
        reload();return true;
    }
    message->setText("Target no longer exists");return false;
}
void FiguresPanel::capture()
{
    if(capturing)return;
    const auto name=views->currentText();std::optional<NamedView> selected;for(const auto &view:shell.viewport->presentation.views)if(view.name==name)selected=view;
    if(!selected){message->setText("Save a viewport view before capturing a figure.");return;}
    if(selected->dimension!=shell.viewport->camera.dimension||selected->view.size()!=selected->dimension*selected->dimension){message->setText("Saved view is incompatible with this viewport");return;}
    const auto file=path("figures/"+id+"/replication.png",true),sidecar=path("figures/"+id+"/replication.png.json",true);
    if(file.isEmpty()||sidecar.isEmpty()){message->setText("Figure path is outside the project");return;}
    QString refusal;
    if(TestWritePolicy::writeRefused(file,&refusal) || TestWritePolicy::writeRefused(sidecar,&refusal)) {
        message->setText(refusal); return;
    }
    const bool overwrite=QFile::exists(file)||QFile::exists(sidecar);
    if(overwrite&&QMessageBox::question(this,"Replace replication figure?","Replace the replication image and its saved-view record?")!=QMessageBox::Yes)return;
    capturing=true;QDir().mkpath(QFileInfo(file).absolutePath());shell.viewport->restoreView(*selected);auto timer=new QTimer(this);timer->setInterval(50);const auto started=QDateTime::currentMSecsSinceEpoch();
    connect(timer,&QTimer::timeout,this,[this,timer,started,file,sidecar,selected,overwrite]{
        if(shell.viewport->navigation.animating()){if(QDateTime::currentMSecsSinceEpoch()-started>5000){timer->stop();timer->deleteLater();capturing=false;message->setText("Saved view did not settle; capture refused");}return;}
        timer->stop();timer->deleteLater();capturing=false;
        if(!overwrite&&(QFile::exists(file)||QFile::exists(sidecar))){message->setText("Capture files appeared while waiting; review before replacing them.");return;}
        const auto &actual=shell.viewport->camera;
        if(actual.dimension!=selected->dimension||actual.view.size()!=selected->view.size()){message->setText("Viewport changed before capture");return;}
        for(int i=0;i<actual.view.size();++i)if(!std::isfinite(actual.view[i])||std::fabs(actual.view[i]-selected->view[i])>1e-10*std::max(1.0,std::fabs(selected->view[i]))){message->setText("Viewport moved away from the saved view; capture refused");return;}
        QJsonArray matrix;for(auto v:actual.view)matrix.append(v);
        const QJsonObject record{{"target",id},{"saved_view",selected->name},{"dimension",selected->dimension},{"matrix",matrix},{"workspace",shell.designMode?"design":"simulation"},{"design_sha256",shell.design.sha256Hex()},{"display_only",true},{"captured_at",QDateTime::currentDateTimeUtc().toString(Qt::ISODate)}};
        QString refusal;
        if(TestWritePolicy::writeRefused(sidecar,&refusal)) { message->setText(refusal); return; }
        // FIX-404: the record is path.json, and an earlier pair stays whole when either file cannot be replaced.
        if(!shell.saveViewportImage(file,QJsonDocument(record).toJson())) { message->setText("Cannot save the figure and its record. The earlier files are unchanged."); return; }
        reload();
    });timer->start();
}
