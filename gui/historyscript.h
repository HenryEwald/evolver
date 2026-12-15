#pragma once
#include "commandhistory.h"
#include <QStringList>
#include <QHash>
#include <functional>

namespace CommandHistory {
inline QString normalized(QString text)
{
    return text.replace("\r\n","\n").replace('\r','\n');
}

// CLI input has a short line buffer. Keep even long diagnostic comments
// short enough that a continuation cannot turn back into command text.
inline void comment(QStringList &out,const QString &prefix,const QString &text)
{
    for(const auto &line:normalized(text).split('\n')) {
        QString part=prefix;
        int bytes=prefix.toUtf8().size();
        for(QChar c:line) {
            if(bytes>=170 && !c.isLowSurrogate()) {
                out<<part;
                part="// ";
                bytes=3;
            }
            part+=c;
            bytes+=c.unicode()<128?1:3;
        }
        out<<part;
    }
}

inline QStringList script(const QList<Record> &records,const QString &session,
                          QString model,const QStringList &options,
                          const std::function<QString(const Record &)> &program={})
{
    QStringList body,audit,header;
    QHash<int,QList<int>> groups;
    int start=0;
    for(int i=0;i<records.size();++i) {
        const auto &r=records.at(i);
        groups[r.group].append(i);
        if(r.session==session && !r.disposable && r.replay==Replay::StartingModel &&
           r.outcome=="ok" && r.boundary=="READY_MAIN") start=i;
    }
    bool partial=false,blocked=false;
    int inputs=0;
    for(int i=0;i<records.size();++i) {
        const auto &r=records.at(i);
        const auto group=groups.value(r.group);
        if(group.first()!=i) continue;
        QString reason;
        if(r.disposable) reason="private engine";
        else if(session.isEmpty() || r.session!=session) reason="previous engine";
        else if(i<start) reason="previous model segment";
        else if(r.replay==Replay::Audit) reason="audit only";
        else if(blocked) reason="after unsupported dependency";
        else if(r.dependency==Dependency::PrivateModel || r.dependency==Dependency::Results) {
            blocked=true;
            reason=r.dependency==Dependency::PrivateModel?"temporary History model":"temporary Results output";
            if(r.replay==Replay::StartingModel) model.clear();
        }
        else if(r.outcome!="ok" || r.boundary!="READY_MAIN") {
            reason=r.outcome=="error"?"the engine reported an error":
                   r.outcome=="sent"?"pending":r.outcome=="ok"?"left model":"unfinished or cancelled";
            partial=true;
            if(r.boundary=="NO_MODEL") model.clear();
        } else if(r.replay==Replay::StartingModel) {
            if(group.size()==1) model=r.command;
            else model.clear();
            reason="startup input";
        } else if(model.isEmpty()) reason="unknown starting model";
        else if(r.replay!=Replay::Command || r.group!=r.id) reason="unmatched answer";
        else for(int j:group) {
            const auto &a=records.at(j);
            if(a.disposable || a.session!=session || a.outcome!="ok" || a.boundary!="READY_MAIN" ||
               a.execution!=r.execution || (i!=j && a.replay!=Replay::Answer)) {
                reason="incomplete execution";
                partial=true;
                break;
            }
        }
        QString replacement;
        if(reason.isEmpty() && r.dependency==Dependency::Program) {
            if(program) replacement=program(r);
            if(replacement.isEmpty()) {
                blocked=true;
                reason="generated program cannot be relocated";
            } else {
                comment(audit,"// Original program command: ",r.command);
                comment(audit,"// SHA256 "+QString::fromLatin1(r.sha256)+" ",replacement);
            }
        }
        // Keep audit comments outside prompt exchanges. Even a blank answer
        // is significant, and the CLI can consume comments as answers.
        for(int j:group) {
            const auto &a=records.at(j);
            if(reason.isEmpty()) {
                body<<normalized(j==i && !replacement.isEmpty()?replacement:a.command);
                ++inputs;
            } else comment(audit,"// [not replayed: "+reason+"] ",a.command);
        }
    }
    if(model.isEmpty()) {
        header<<"// Audit only. No known starting model for this segment.";
        for(const auto &line:body) comment(audit,"// ",line);
        body.clear();
        inputs=0;
    } else {
        header<<"// Run with evolver -f <this file> <starting model>.";
        comment(header,"// Model: ",model);
    }
    if(!options.isEmpty()) comment(header,"// Engine options: ",options.join(' '));
    if(blocked) header<<"// Replay stops at the first unsupported temporary dependency. See audit below.";
    if(partial) header<<"// Partial replay. Failed or stopped work can change the model."
                      <<"// The engine does not roll back those changes. Results may differ.";
    header<<"// Applied input rows: "+QString::number(inputs);
    return header+audit+body;
}
}
