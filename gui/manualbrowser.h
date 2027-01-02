#pragma once
#include <QUrl>

class QLabel;

namespace ManualBrowser {
bool open(const QUrl &url = {});
void bind(QLabel *label);
}
