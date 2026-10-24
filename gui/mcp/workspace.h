#pragma once
#include "../fluid/fluiddesign.h"
#include <QObject>
#include <functional>
#include <memory>
namespace Fluid { struct GeneratedStudy; }
namespace Mcp {
struct CommandOutcome { bool ok=false; QString outcome,stdoutText,stderrText,error; qint64 revision=-1; };
struct ViewCapture { QByteArray png; QJsonObject metadata; QString error; };
class Workspace:public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    virtual QString id() const=0;
    virtual QString kind() const=0;
    virtual bool busy() const=0;
    virtual qint64 revision() const { return -1; }
    virtual qint64 generation() const { return -1; }
    virtual QString engineBuild() const { return {}; }
    virtual QString error() const { return {}; }
    virtual void submit(const QString &,const QString &,std::function<void(CommandOutcome)>)=0;
    virtual void queryState(std::function<void(QJsonObject,QString)>)=0;
    virtual void queryElements(const QJsonObject &,std::function<void(QJsonObject,QString)>)=0;
    virtual void cancel()=0;
    virtual QJsonObject capabilities() const=0;
    virtual bool loadModel(const QString &,QString *)=0;
    virtual std::optional<Fluid::FluidDesign> design() const=0;
    virtual bool replaceDesign(const Fluid::FluidDesign &,const QString &,QString *)=0;
    virtual QString transcriptPath() const=0;
    // Display evidence only. QtCore hosts never synthesize a renderer.
    virtual ViewCapture captureView(const QString &,bool) { return {{},{},"Viewport capture requires a consented attached GUI session"}; }
    virtual void rememberCapturedView(const QJsonObject &) {}
    // Metadata of the exact applied bytes; consumers must recheck generation
    // and document identity before combining analytic walls with engine pages.
    std::shared_ptr<const Fluid::GeneratedStudy> appliedStudy;
    std::optional<Fluid::FluidDesign> appliedDesign;
    qint64 appliedGeneration=-1;
signals:
    void boundaryPublished(qint64 revision);
};
}
