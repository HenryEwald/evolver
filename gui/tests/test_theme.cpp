#include "unit.h"
#include "theme.h"
#include "actions.h"
#include "ribbonmodel.h"
#include <QFile>
UNIT_SUITE(themeContrast)
{
    u.near(Theme::contrast(Qt::black, Qt::white), 21.0, 1e-9, "black on white is 21:1");
    for (auto scheme : {Theme::Scheme::Dark, Theme::Scheme::Light}) {
        const auto &t = Theme::tokens(scheme);
        const QString s = scheme == Theme::Scheme::Dark ? "dark" : "light";
        u.check(Theme::contrast(t.text, t.panel) >= 4.5, s + " text on panel >= 4.5");
        u.check(Theme::contrast(t.mutedText, t.panel) >= 4.5, s + " muted text on panel >= 4.5");
        u.check(Theme::contrast(t.text, t.window) >= 4.5, s + " text on window >= 4.5");
        u.check(Theme::contrast(t.finish, t.panel) >= 4.5, s + " valid-state text on panel >= 4.5");
    }
    // RD-19: every ribbon icon resolves to an Evolver SVG, and accents survive recolouring.
    for (const RibbonTab &tab : Ribbon::build(Actions::all()))
        for (const RibbonGroup &group : tab.groups)
            for (const QString &id : group.actionIds) {
                const QString name = Actions::find(id)->icon;
                u.check(QFile::exists(":/icons/evolver/" + name + ".svg"), "icon file " + name);
                u.check(!Theme::icon(name).isNull(), "icon renders " + name);
            }
    for (const char *name : {"ev-save", "ev-undo", "ev-redo", "ev-search", "ev-document", "ev-origin", "ev-c-fix", "ev-dimension"})
        u.check(QFile::exists(QString(":/icons/evolver/") + name + ".svg"), QString("icon file ") + name);
    QFile liquid(":/icons/evolver/ev-liquid.svg");
    u.check(liquid.open(QIODevice::ReadOnly) && liquid.readAll().contains("#5aa9ff"), "liquid accent is a fixed colour");
}
