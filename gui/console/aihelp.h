#pragma once
// D-221: optional AI answers for `help <question>` in the console.  The GUI
// sends the question, matching doc/evhelp.txt entries, the published state
// and the end of the transcript to the Gemini API, and prints the answer as
// labelled local text.  Nothing it returns is sent to the engine; a suggested
// command is only offered on the command line for the user to accept.
#include <QObject>
#include <QPointer>
#include <QNetworkReply>
#include <functional>

class QNetworkAccessManager;


class AiHelp : public QObject
{
public:
    explicit AiHelp(QObject *parent=nullptr);

    // GEMINI_API_KEY in the environment, else the per-user setting.  Never
    // stored in the repository, a datafile or the transcript.
    static QString apiKey();
    static void setApiKey(const QString &key);
    static QString model();      // EVOLVER_AI_MODEL, default gemini-3.1-flash-lite
    static QString endpoint();   // EVOLVER_AI_ENDPOINT overrides (verification server)

    bool busy() const { return reply; }
    void cancel();
    // done(answer, error): exactly one is non-empty.
    void ask(const QString &system,const QString &user,
             std::function<void(const QString &,const QString &)> done);
    QByteArray lastRequest() const { return sent; }

private:
    QNetworkAccessManager *network;
    QPointer<QNetworkReply> reply;
    QByteArray sent;
};
