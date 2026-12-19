#pragma once
#include "toolregistry.h"
namespace Fluid { struct GeneratedStudy; }
namespace Mcp {
QJsonObject bodyMomentTable(const Fluid::GeneratedStudy &,const QJsonObject &,bool full,bool dimensionless);
class SessionManager; class EnginePool; class JobManager; class Workspace;
void awaitStudyReady(SessionManager &,Workspace *,ToolContext,std::function<void(QString)>);
bool writeStudyFile(SessionManager &,const QString &,const QByteArray &,bool overwrite,QString *error,const QString &budgetRoot={});
// T5: one budget enumeration for the group; see storeGroup in tools_study.cpp.
struct StudyWrite { QString path; QByteArray bytes; };
bool writeStudyFiles(SessionManager &,const QList<StudyWrite> &,bool overwrite,QString *error,const QString &budgetRoot={});
class RunStore; struct RunRecord;
struct StudyReceipt { QString statusHash,resultHash; };
ToolResult recordStudyRun(SessionManager &,RunStore &,RunRecord,const QString &key,const QString &transcript,const QJsonObject &state,ToolResult,double elapsed,StudyReceipt *receipt=nullptr);
void registerStudyTools(ToolRegistry &,SessionManager &,EnginePool &,JobManager &);
}
