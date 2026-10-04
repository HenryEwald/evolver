#include "unit.h"
#include "theme.h"
UNIT_SUITE(themeContrast)
{
    u.near(Theme::contrast(Qt::black, Qt::white), 21.0, 1e-9, "black on white is 21:1");
    for (auto scheme : {Theme::Scheme::Dark, Theme::Scheme::Light}) {
        const auto &t = Theme::tokens(scheme);
        const QString s = scheme == Theme::Scheme::Dark ? "dark" : "light";
        u.check(Theme::contrast(t.text, t.panel) >= 4.5, s + " text on panel >= 4.5");
        u.check(Theme::contrast(t.mutedText, t.panel) >= 4.5, s + " muted text on panel >= 4.5");
        u.check(Theme::contrast(t.text, t.window) >= 4.5, s + " text on window >= 4.5");
    }
}
