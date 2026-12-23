#pragma once
#include <QJsonArray>
#include <QJsonObject>
class Shell;
class QWidget;
struct LimitSearchJob { QJsonObject arguments; };
// Screen 04 Run family: limit_family_find arguments without the design.
// B3: with a recorded family and case, the job is a new cold branch at that gap.
struct LimitFamilyJob { QJsonObject arguments; QString family = {}, caseKey = {}; };
// Last family job state and result in this window (empty before a run).
QJsonObject limitFamilyRecord(Shell &);
// Before solved dumps were saved, only the input and commands were hashed.
// A present but empty hash must never downgrade the record to that format.
template<class Hash>
bool verifyLimitArtifacts(const QJsonObject &provenance, Hash hash)
{
    auto matches=[&](const QString &field,const QString &file){
        const auto expected=provenance[field].toString();
        return !expected.isEmpty()&&expected==hash(file);
    };
    return matches("datafile_sha256","model.fe")&&matches("commands_sha256","run.cmd")
        &&(!provenance.contains("dump_sha256")||matches("dump_sha256","solved.dmp"));
}
QWidget *limitSearchPanel(Shell &);
QWidget *limitSearchResults(Shell &, QWidget *ordinaryReport);
// Live search settings, interval and attempt rows (monitor Copy as JSON).
QJsonObject limitLiveRecord(Shell &);
// Recorded attempts of the current result as CSV (screen 03 Export CSV).
QString limitSearchCsv(Shell &);
// Worker events observed during the current search (screen 02 timeline).
QJsonArray limitTimeline(Shell &);
QJsonObject limitSearchEvidence(Shell &);
bool loadLimitSearchVerificationRecord(Shell &,const QString &file,const QString &digest);
class Engine;
Engine *limitSearchVerificationWorker(Shell &);
class Viewport;
class QPainter;
void paintLimitPreview(const Viewport &, QPainter &);
