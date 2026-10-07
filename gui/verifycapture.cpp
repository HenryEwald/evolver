#include "verifycapture.h"
#include <QPixmap>
#include <QWidget>
namespace Verify {
bool captureWindow(QWidget *window, const QDir &directory, const QString &stem)
{
    const QPixmap picture = window->grab();
    return !picture.isNull() && picture.save(directory.filePath(stem + ".png"));
}

Share viewportShare(const QWidget *window, const QWidget *viewport)
{
    Share share;
    const QSize w = window->size();
    const QSize v = viewport->size();
    if (w.width() <= 0 || w.height() <= 0)
        return share;
    share.height = double(v.height()) / w.height();
    share.area = double(v.width()) * v.height() / (double(w.width()) * w.height());
    return share;
}
}
