// D-297 Task 11: the level badge.
#include "unit.h"
#include "learn/levelbadge.h"
#include "theme.h"
#include "tutorial/lesson.h"

#include <QImage>

using namespace Learn;

UNIT_SUITE(learnLevelBadge)
{
    const QStringList words = {"Basic", "Intermediate", "Advanced"};
    const QStringList meanings = {"No earlier knowledge needed.", "You can run a model and read its energy.",
                                  "You know the theory, or can read a datafile."};
    const auto names = Tutorial::levelNames();
    u.check(names.size() == 3, "three levels");
    for (auto scheme : {Theme::Scheme::Dark, Theme::Scheme::Light}) {
        Theme::setOverride(scheme);
        const auto &t = Theme::tokens(scheme);
        const QColor inks[] = {t.level1, t.level2, t.level3};
        for (int i = 0; i < 3; ++i) {
            const QString name = names.value(i);
            LevelBadge badge(name);
            u.check(badge.level() == i + 1 && badge.accessibleName() == words[i] && badge.toolTip() == meanings[i],
                    name + " says its word and meaning");
            const int wide = badge.sizeHint().width();
            badge.setCompact(true);
            u.check(badge.sizeHint().width() < wide && badge.accessibleName() == words[i]
                        && badge.toolTip() == words[i] + ": " + meanings[i],
                    name + " compact hides the word and keeps it in the tooltip and accessible name");

            // The middle of each bar: filled ones show the level colour, the others the ground.
            badge.resize(badge.sizeHint());
            QImage image(badge.size() * 4, QImage::Format_ARGB32_Premultiplied);
            image.setDevicePixelRatio(4);
            image.fill(t.panel);
            badge.render(&image, QPoint(), QRegion(), QWidget::RenderFlags());
            int filled = 0, hollow = 0;
            for (const QPoint &p : {QPoint(10, 45), QPoint(30, 38), QPoint(50, 29)}) {
                filled += image.pixelColor(p) == inks[i];
                hollow += image.pixelColor(p) == t.panel;
            }
            u.check(filled == i + 1 && hollow == 2 - i, QString("%1 fills %2 bars").arg(name).arg(i + 1));
        }
    }
    Theme::setOverride(std::nullopt);
    LevelBadge none;
    u.check(none.level() == 0 && none.sizeHint() == QSize(0, 0) && none.toolTip().isEmpty() && none.accessibleName().isEmpty(),
            "a lesson without a level has an empty badge");
    none.setLevel("advanced");
    u.check(none.level() == 3 && none.sizeHint().width() > 0, "the level can be set later");
    for (const char *icon : {"plus", "wrench", "route", "download", "upload", "circle-stop", "trash-2", "undo-2"})
        u.check(!Theme::icon(icon).isNull(), QString("Learn icon ") + icon);
}
