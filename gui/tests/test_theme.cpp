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

#include "fluid/historymodel.h"
UNIT_SUITE(themeSelection)
{
    for (auto scheme : {Theme::Scheme::Dark, Theme::Scheme::Light}) {
        const auto &t = Theme::tokens(scheme);
        const QString s = scheme == Theme::Scheme::Dark ? "dark" : "light";
        const QColor fill = Theme::selectedFill(scheme);
        u.check(fill.alpha() == 255, s + " selected fill is opaque");
        u.check(Theme::contrast(Theme::readableOn(fill), fill) >= 4.5, s + " selected text >= 4.5:1");
        // The error state also draws a dot (Task 20), so 2:1 is the floor for the outline.
        u.check(Theme::contrast(t.error, fill) >= 2.0, s + " error outline stays visible on the selected fill");
        u.check(Theme::contrast(fill, t.panel) >= 1.2, s + " selected fill differs from panel");
    }
    u.check(Theme::contrast(QColor("#e6e9ef"), QColor("#ffd21a")) < 1.3, "audit pairing (text on yellow) is the defect VA-06 removes");
    for (int role = 0; role <= int(Fluid::Role::Obstacle); ++role) {
        const QString name = Fluid::roleIcon(Fluid::Role(role));
        u.check(!name.isEmpty() && !Theme::icon(name).isNull(), QString("history icon for role %1").arg(role));
    }
}
