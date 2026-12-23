#pragma once
#include <QJsonObject>
#include <optional>
class Shell;
class QWidget;
// SE-FIT B4, screen 07: resume a saved queue in private engines. Queues are
// made with case_queue_create; this panel opens, checks, resumes and stops one.
struct CaseQueueJob { QString onFailure = {}; std::optional<bool> retryOnce = {}; };
QWidget *caseQueuePanel(Shell &);
// Opens runs/<queue>/queue.json. Returns why it was refused, or an empty string.
QString openCaseQueue(Shell &, const QString &manifest);
// {queue_id, running, check}: what the panel shows.
QJsonObject caseQueueRecord(Shell &);
