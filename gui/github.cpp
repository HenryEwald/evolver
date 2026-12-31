#include "github.h"
#include "appsettings.h"

#include <QApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMenu>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QProcess>
#include <QProgressDialog>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTimer>
#include <array>
#include <memory>

namespace GitHub {
namespace {
const QString repo="https://github.com/HenryEwald/evolver";
const QString feed="https://api.github.com/repos/HenryEwald/evolver/releases?per_page=100";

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
    }
};
}

Release selectRelease(const QByteArray &json,const QString &installed,QString &error)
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
        if((version.beta && !current.beta) || version.key<=best) continue;
        best=version.key;
        result={tag,{},{},0};
        error="No verifiable Windows installer is available for "+tag+".";
        const auto name="SurfaceEvolver-"+version.base+"-win64-setup.exe";
        const auto url=repo+"/releases/download/"+tag+"/"+name;
        for(const auto &value:item.value("assets").toArray()) {
            const auto asset=value.toObject();
            const auto digest=asset.value("digest").toString();
            const auto size=asset.value("size").toInteger();
            static const QRegularExpression sha(R"(^sha256:[0-9a-f]{64}\z)");
            if(asset.value("name").toString()!=name || asset.value("browser_download_url").toString()!=url
               || !sha.match(digest).hasMatch() || size<=0 || size>512*1024*1024) continue;
            result={tag,QUrl(url),QByteArray::fromHex(digest.mid(7).toLatin1()),size};
            error.clear();
            break;
        }
    }
    if(!recognized) error="GitHub returned no recognizable releases.";
    return result;
}

bool verifyInstaller(const QString &path,const Release &release)
{
    QFile file(path);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    return file.open(QIODevice::ReadOnly) && file.size()==release.size && hash.addData(&file)
           && hash.result()==release.sha256;
}

QUrl issueUrl(const QString &title,const QString &details)
{
    const auto body="Desktop v"+qApp->applicationVersion()+"\n\n"+details.trimmed();
    return QUrl::fromEncoded(repo.toUtf8()+"/issues/new?title="+QUrl::toPercentEncoding(title.trimmed())
                             +"&body="+QUrl::toPercentEncoding(body));
}

namespace {
constexpr bool checkDue(bool startup,qint64 elapsed)
{
    return startup || elapsed<0 || elapsed>=86400;
}
static_assert(checkDue(true,60) && !checkDue(false,60) && checkDue(false,86400));

class Updates : public QObject {
    QWidget *window;
    QAction *manual;
    QNetworkAccessManager network;

    QNetworkReply *get(const QUrl &url) {
        QNetworkRequest request(url);
        request.setRawHeader("User-Agent","SurfaceEvolver-Desktop");
        request.setTransferTimeout(30000);
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::NoLessSafeRedirectPolicy);
        auto reply=network.get(request);
        connect(reply,&QNetworkReply::finished,reply,&QObject::deleteLater);
        return reply;
    }

    void download(const Release &release) {
        manual->setEnabled(false);
        auto dir=std::make_shared<QTemporaryDir>(QDir::tempPath()+"/SurfaceEvolver-XXXXXX");
        auto file=std::make_shared<QFile>(dir->filePath(release.url.fileName()));
        if(!dir->isValid() || !file->open(QIODevice::WriteOnly|QIODevice::NewOnly)) {
            manual->setEnabled(true);
            QMessageBox::warning(window,"Update","Cannot create a temporary installer.");
            return;
        }
        auto progress=new QProgressDialog("Downloading "+release.tag+" from GitHub...","Cancel",0,100,window);
        progress->setAutoClose(false);
        progress->setAutoReset(false);
        progress->show();
        auto reply=get(release.url);
        reply->setReadBufferSize(256*1024);
        connect(progress,&QProgressDialog::canceled,reply,&QNetworkReply::abort);
        connect(reply,&QNetworkReply::readyRead,this,[=] {
            const auto bytes=reply->readAll();
            if(file->pos()+bytes.size()>release.size || file->write(bytes)!=bytes.size()) {
                reply->abort();
                return;
            }
            progress->setValue(int(file->pos()*100/release.size));
        });
        connect(reply,&QNetworkReply::finished,this,[=] {
            progress->hide();
            progress->deleteLater();
            manual->setEnabled(true);
            const bool complete=!reply->error() && file->pos()==release.size && file->flush();
            file->close();
            if(progress->wasCanceled()) return;
            if(!complete || !verifyInstaller(file->fileName(),release)) {
                QMessageBox::warning(window,"Update","Download failed or SHA-256 did not match. Setup will not run.");
                return;
            }
            if(QMessageBox::question(window,"Update ready",
                "Run the verified "+release.tag+" installer when you exit Surface Evolver? "
                "Save your work and close all other copies first.",QMessageBox::Yes|QMessageBox::No,
                QMessageBox::No)!=QMessageBox::Yes) return;
            manual->setText("Update ready on exit");
            manual->setEnabled(false);
            const auto path=file->fileName();
            connect(qApp,&QCoreApplication::aboutToQuit,this,[=] {
                if(verifyInstaller(path,release) && QProcess::startDetached(path,{},dir->path()))
                    dir->setAutoRemove(false);
                else QMessageBox::warning(window,"Update","Could not verify or launch setup. Check for updates again.");
            });
        });
    }

    void check(bool automatic) {
        if(!manual->isEnabled()) return;
        manual->setEnabled(false);
        manual->setText("Checking GitHub...");
        auto reply=get(QUrl(feed));
        connect(reply,&QNetworkReply::readyRead,reply,[reply] {
            if(reply->bytesAvailable()>4*1024*1024) reply->abort();
        });
        connect(reply,&QNetworkReply::finished,this,[=] {
            manual->setText("Check for Updates...");
            manual->setEnabled(true);
            QString error;
            const auto release=selectRelease(reply->readAll(),qApp->applicationVersion(),error);
            if(reply->error()) error=reply->errorString();
            if(!error.isEmpty()) {
                if(!automatic) QMessageBox::warning(window,"Update check failed",error);
                return;
            }
            if(automatic && !appSettings().value("updates/automatic",true).toBool()) return;
            appSettings().setValue("updates/lastCheck",QDateTime::currentSecsSinceEpoch());
            if(release.tag.isEmpty()) {
                if(!automatic) QMessageBox::information(window,"Updates","No newer release is available.");
                return;
            }
            if(automatic || QMessageBox::question(window,"Surface Evolver update",
                "You have v"+qApp->applicationVersion()+". Download "+release.tag+" from GitHub?",
                QMessageBox::Yes|QMessageBox::No,QMessageBox::No)==QMessageBox::Yes) download(release);
        });
    }

public:
    Updates(QMenu *help,QWidget *parent) : QObject(parent),window(parent) {
        manual=help->addAction("Check for Updates...",this,[this] { check(false); });
        manual->setObjectName("githubCheck");
        auto automatic=help->addAction("Download Updates Automatically");
        automatic->setObjectName("githubAutomatic");
        automatic->setCheckable(true);
        automatic->setChecked(appSettings().value("updates/automatic",true).toBool());
        connect(automatic,&QAction::toggled,this,[](bool on) {
            appSettings().setValue("updates/automatic",on);
        });
        if(qApp->property("interactiveStartup").toBool()) {
            auto scheduledCheck=[this,automatic](bool startup) {
                const auto elapsed=QDateTime::currentSecsSinceEpoch()-appSettings().value("updates/lastCheck").toLongLong();
                if(automatic->isChecked() && checkDue(startup,elapsed)) check(true);
            };
            QTimer::singleShot(5000,this,[scheduledCheck] { scheduledCheck(true); });
            auto daily=new QTimer(this);
            connect(daily,&QTimer::timeout,this,[scheduledCheck] { scheduledCheck(false); });
            daily->start(60*60*1000);
        }
    }
};
}

void addActions(QMenu *help,QWidget *window)
{
    new Updates(help,window);
    help->addAction("Report a Bug...",window,[window] { report(window); })->setObjectName("githubReportAction");
}
}
