#pragma once
#include "ide/fegoto.h"
#include <QDateTime>
#include <QFileInfo>
#include <QDirIterator>
#include <QHash>

namespace Ide {
struct ProjectIndex {
    using Stamp=QPair<QDateTime,qint64>;
    using Sources=QHash<QString,Stamp>;
    using Results=QHash<QString,QVector<GoToCandidate>>;
    struct Scan {
        QString root;
        quint64 generation=0;
        Sources files;
    } current;
    Results entries;
    bool pending=false;

    static QStringList paths(const QString &root)
    {
        QStringList out;
        if(root.isEmpty()) return out;
        QDirIterator it(root,{"*.fe","*.cmd"},QDir::Files,QDirIterator::Subdirectories);
        while(it.hasNext() && out.size()<500) out<<QFileInfo(it.next()).absoluteFilePath();
        out.sort(Qt::CaseInsensitive);
        return out;
    }
    static Stamp stamp(const QString &path)
    {
        const QFileInfo info(path);
        return {info.lastModified(),info.size()};
    }
    bool begin(const QString &root,const Sources &files)
    {
        if(current.root==root && current.files==files &&
           (pending || entries.size()==files.size())) return false;
        if(current.root!=root) entries.clear();
        for(auto it=entries.begin();it!=entries.end();)
            if(!files.contains(it.key()) || files.value(it.key())!=current.files.value(it.key()))
                it=entries.erase(it);
            else ++it;
        current={root,current.generation+1,files};
        pending=entries.size()!=files.size();
        return true;
    }
    bool finish(const Scan &scan,const Results &built,const Sources &live)
    {
        if(!pending || scan.generation!=current.generation || scan.root!=current.root) return false;
        pending=false;
        for(auto it=built.cbegin();it!=built.cend();++it)
            if(current.files.contains(it.key()) && live.value(it.key())==current.files.value(it.key()))
                entries.insert(it.key(),it.value());
        return true;
    }
};
}
