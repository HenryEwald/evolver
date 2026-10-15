#pragma once
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QRegularExpression>
#include <QProcess>
#include <QProcessEnvironment>
#include <cmath>
#include <limits>
#ifdef Q_OS_WIN
#include <qt_windows.h>
// Windows' legacy near annotation must not mask Unit::near.
#ifdef near
#undef near
#endif
#endif
namespace TankPhysicsCli {
struct Fixture {
    QByteArray model;
    QString commands;
};
inline QByteArray script(const QString &commands)
{
    return (commands+"q\nq\n").toUtf8();
}
inline QString sha256(const QByteArray &bytes)
{
    return QString::fromLatin1(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex());
}
inline QByteArray normalized(QByteArray bytes)
{
    // Only generated provenance/identity annotations are nondeterministic.
    if(bytes.startsWith("// evolver-fluid-design"))
        bytes.remove(0,bytes.indexOf('\n')+1);
    return QString::fromUtf8(bytes)
        .replace(QRegularExpression("@author [0-9a-f-]{36}"),"@author")
        .replace(QRegularExpression("(@author init )[0-9a-f-]{36}( step )[0-9a-f-]{36}"),"\\1UUID\\2UUID").toUtf8();
}
inline QMap<QString,Fixture> fixtures(const QByteArray &plain,const QByteArray &vanes,const QByteArray &reference,
                                     const QString &plainDriver,const QString &vaneDriver,const QString &referenceDriver)
{
    QMap<QString,Fixture> result;
    result["free-bubble"]={plain,plainDriver+"pt11_prepare()\npt11_row(0.8)\n"};
    result["containment-Bo5"]={plain,plainDriver+"pt11_max_iterations:=6000;\npt11_prepare()\npt11_set_bond(5)\npt11_row(0.8)\n"};
    for(const auto &suffix:QStringList{"Bo0","Bo03"}) {
        QString tail="pt11_prepare()\npt11_fill(0.8)\n";
        if(suffix=="Bo03")
            tail+="pt11_set_bond("+QString::number(.3,'g',17)+")\n";
        tail+="pt11_row(0.8)\npt11_fill(0.5)\npt11_row(0.5)\npt11_fill(0.3)\npt11_row(0.3)\n";
        result["generated-"+suffix]={vanes,vaneDriver+tail};
        result["reference-"+suffix]={reference,referenceDriver+tail};
        result["replay-"+suffix]={vanes,vaneDriver+tail};
    }
    return result;
}
inline bool exportFixture(const QString &directory,const QString &name,const Fixture &fixture)
{
    const auto commands=script(fixture.commands);
    for(const auto &line:commands.split('\n'))
        if(line.size()>240)
            return false;
    auto write=[&](const QString &suffix,const QByteArray &bytes) {
        QFile file(QDir(directory).filePath(name+suffix));
        return file.open(QIODevice::WriteOnly)&&file.write(bytes)==bytes.size();
    };
    const QJsonObject expected{{"format","PT11-fixture-v1"},{"model_sha256",sha256(fixture.model)},{"commands_sha256",sha256(commands)}};
    return write(".fe",fixture.model)&&write(".cmd",commands)&&write(".expected.json",QJsonDocument(expected).toJson());
}
struct Evidence {
    bool valid=false,normalExit=false;
    int exitCode=-1;
    QByteArray log;
    QString reason;
};
inline Evidence reuse(const QString &directory,const QString &name,const Fixture &fixture)
{
    // v1 receipts bind model, commands and transcript. The executed CLI hash
    // is documented separately in binary-hashes.txt, not attested by this receipt.
    Evidence result;
    auto read=[&](const QString &suffix)->QByteArray {
        QFile file(QDir(directory).filePath(name+suffix));
        return file.open(QIODevice::ReadOnly)?file.readAll():QByteArray();
    };
    const auto model=read(".fe");
    const auto commands=read(".cmd");
    result.log=read(".log");
    const auto receipt=QJsonDocument::fromJson(read(".run.json")).object();
    if(receipt["format"].toString()!="PT11-CLI-run-v1"||!receipt["normal_exit"].isBool()||!receipt["exit_code"].isDouble()) {
        result.reason="missing or malformed external CLI receipt";
        return result;
    }
    const double code=receipt["exit_code"].toDouble();
    if(!std::isfinite(code)||std::floor(code)!=code||code<std::numeric_limits<int>::min()||code>std::numeric_limits<int>::max()) {
        result.reason="external CLI receipt has an invalid exit code";
        return result;
    }
    if(model.isEmpty()||normalized(model)!=normalized(fixture.model)||commands!=script(fixture.commands)
        ||receipt["model_sha256"].toString()!=sha256(model)||receipt["commands_sha256"].toString()!=sha256(commands)
        ||receipt["log_sha256"].toString()!=sha256(result.log)) {
        result.reason="external CLI receipt or expected model/commands hash mismatch";
        return result;
    }
    result.normalExit=receipt["normal_exit"].toBool();
    result.exitCode=int(code);
    result.valid=true;
    return result;
}
inline Evidence fresh(const QString &cli,const QString &root,const QString &directory,const QString &name,const Fixture &fixture)
{
    Evidence result;
    if(!exportFixture(directory,name,fixture)) {
        result.reason="could not write bounded gate datafile/commands";
        return result;
    }
    QProcess process;
#ifdef Q_OS_WIN
    process.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *arguments) {
        arguments->flags|=CREATE_NO_WINDOW;
    });
#endif
    process.setWorkingDirectory(root);
    auto environment=QProcessEnvironment::systemEnvironment();
    environment.insert("EVOLVERPATH",QDir(root).filePath("fe")+";"+QDir(root).filePath("doc"));
    process.setProcessEnvironment(environment);
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.setStandardInputFile(QDir(directory).filePath(name+".cmd"));
    const auto log=QDir(directory).filePath(name+".log");
    process.setStandardOutputFile(log);
    process.start(cli,{"-x",QDir(directory).filePath(name+".fe")});
    if(!process.waitForStarted(10000)) {
        result.reason=process.errorString();
        return result;
    }
    // Corrected-tank V14/V15: 900 s per process; historical wall-strip
    // V9-V13 used 7200 s. Exhaustion fails, without changing acceptance bounds.
    const bool finished=process.waitForFinished(900000);
    if(!finished) {
        process.kill();
        process.waitForFinished(10000);
        result.reason="gate exceeded its frozen corrected-tank 900-second process limit";
    }
    QFile transcript(log);
    if(!transcript.open(QIODevice::ReadOnly)) {
        result.reason="could not read CLI transcript";
        return result;
    }
    result.log=transcript.readAll();
    result.exitCode=finished?process.exitCode():-1;
    result.normalExit=finished&&process.exitStatus()==QProcess::NormalExit;
    result.valid=true;
    return result;
}
}
