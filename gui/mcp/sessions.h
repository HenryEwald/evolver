#pragma once
#include "enginepool.h"
#include "toolregistry.h"
#include <QMap>
#include <QPointer>
namespace Mcp {
std::optional<Fluid::FluidDesign> readDesignDocument(const QString &path,const QByteArray &bytes,QString *error);
class SessionManager:public QObject {
public:
    SessionManager(EnginePool &pool,Policy &policy,QString project,QObject *parent=nullptr);
    Workspace *find(const QString &id) const;
    QString addWorkspace(Workspace *,const QString &name={});
    bool close(const QString &id);
    QJsonArray listJson() const;
    void open(const QJsonObject &,ToolContext,ToolReply);
    void record(const QString &id,const QJsonObject &entry);
    QJsonArray history(const QString &id,int last) const;
    Policy &policy; QString project,clientName="unknown";
    std::function<void(const QString &tool,const QString &session,double seconds)> charge;
    bool usageRecorded=true;
    std::function<double()> remainingSeconds;
private:
    EnginePool &pool; int next=1;
    QMap<QString,QPointer<Workspace>> workspaces;
    QMap<QString,QJsonArray> histories;
};
void registerSessionTools(ToolRegistry &,SessionManager &);
}
