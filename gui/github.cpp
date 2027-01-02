#include "github.h"
#include "update/updates.h"

#include <QApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMenu>
#include <QRegularExpression>
#include <array>

namespace GitHub {
namespace {
const QString repo="https://github.com/HenryEwald/evolver";

struct Version {
    QString base;
    std::array<int,5> key{};
    bool beta=false;
    explicit Version(const QString &tag) {
        static const QRegularExpression pattern(
            R"(^v(([0-9]{1,6})\.([0-9]{1,6})([a-z])?)(?:-beta\.([1-9][0-9]{0,5}))?\z)");
        const auto m=pattern.match(tag);
        if(!m.hasMatch()) return;
        base=m.captured(1);
        beta=!m.captured(5).isEmpty();
        key={m.captured(2).toInt(),m.captured(3).toInt(),m.captured(4).isEmpty()?0:m.captured(4).at(0).unicode(),
             beta?0:1,m.captured(5).toInt()};
        // D-317: releases before Beta 2.0 carried the engine's number, 2.70a.
        // They are the 1.x line, older than 2.0.
        if(base=="2.70a") key[0]=1;
    }
};
}

bool newer(const QString &version,const QString &than)
{
    const Version a("v"+version),b("v"+than);
    return !a.base.isEmpty() && !b.base.isEmpty() && a.key>b.key;
}

bool isBeta(const QString &version) { return Version("v"+version).beta; }

Release selectRelease(const QByteArray &json,const QString &installed,bool betas,QString &error,const QString &site)
{
    const Version current("v"+installed);
    auto best=current.key;
    const auto releases=QJsonDocument::fromJson(json).array();
    Release result;
    bool recognized=false;
    error.clear();
    for(const auto &entry:releases) {
        const auto item=entry.toObject();
        const auto tag=item.value("tag_name").toString();
        const Version version(tag);
        if(current.base.isEmpty() || version.base.isEmpty() || item.value("draft").toBool(true)
           || !item.value("prerelease").isBool() || item.value("prerelease").toBool()!=version.beta)
            continue;
        recognized=true;
        if((version.beta && !betas) || version.key<=best) continue;
        best=version.key;
        result={};
        result.tag=tag;
        result.page=QUrl(site+"/releases/tag/"+tag);
        result.notes=item.value("body").toString().left(64*1024);
        error="No verifiable update package is available for "+tag+".";
        const auto name="SurfaceEvolver-"+version.base+"-win64-update.evup";
        const auto url=site+"/releases/download/"+tag+"/"+name;
        for(const auto &value:item.value("assets").toArray()) {
            const auto asset=value.toObject();
            const auto digest=asset.value("digest").toString();
            const auto size=asset.value("size").toInteger();
            static const QRegularExpression sha(R"(^sha256:[0-9a-f]{64}\z)");
            if(asset.value("name").toString()!=name || asset.value("browser_download_url").toString()!=url
               || !sha.match(digest).hasMatch() || size<=0 || size>512*1024*1024) continue;
            result.url=QUrl(url); result.sha256=QByteArray::fromHex(digest.mid(7).toLatin1()); result.size=size;
            error.clear();
            break;
        }
    }
    if(!recognized) error="GitHub returned no recognizable releases.";
    return result;
}

QUrl issueUrl(const QString &title,const QString &details)
{
    const auto body="Desktop v"+qApp->applicationVersion()+"\n\n"+details.trimmed();
    return QUrl::fromEncoded(repo.toUtf8()+"/issues/new?title="+QUrl::toPercentEncoding(title.trimmed())
                             +"&body="+QUrl::toPercentEncoding(body));
}

void addActions(QMenu *help,QWidget *window)
{
    Update::addActions(help,window);
    help->addAction("Report a Bug...",window,[window] { report(window); })->setObjectName("githubReportAction");
}
}
