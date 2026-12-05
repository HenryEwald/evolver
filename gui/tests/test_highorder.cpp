// Plan 2026-12-05 step 3 (R0): the element orders the Design page offers
// must load as written. Quadratic and Lagrange symmetric content needs named
// quantities at load (ERROR 1038, src/filmq.c), so the generator sets the
// everything_quantities model setting, which the authoring model emits,
// serializes, imports and compares like symmetric_content. Engine loading
// without -q is a CLI gate (planning/fluid/validation/2026-12-05-step-3).
#include "unit.h"
#include "fluid/generator.h"
#include "fluid/datafiledoc.h"
#include "authoring/modeldocument.h"
#include "authoring/sourceimport.h"
#include <QFile>

UNIT_SUITE(highOrderHeader)
{
    using namespace Fluid;
    QFile file(":/fluid/templates/05-plate-bridge.fe");
    u.check(file.open(QIODevice::ReadOnly),"plate bridge template opens");
    const auto design=readDesignFile(file.readAll()).design;
    u.check(design.has_value(),"plate bridge template parses");
    if(!design) return;
    auto headerLines=[](const QByteArray &text) {
        QByteArrayList lines;
        for(const auto &line:text.split('\n')) {
            const auto bare=line.split('/').first().trimmed();
            if(bare=="symmetric_content"||bare=="everything_quantities") lines<<bare;
        }
        return lines;
    };
    for(const QString order:{"linear","quadratic","lagrange"}) {
        auto d=*design; d.mesh.order=order;
        const auto study=generate(d);
        u.check(study.errors.isEmpty(),order+" design generates: "+study.errors.join("; "));
        const bool high=order!="linear";
        u.check(study.model.settings.everythingQuantities==high,order+" sets everything_quantities only above linear");
        u.check(study.model.settings.order==order,order+" order kept");
        const auto text=emitDatafile(study);
        const auto lines=headerLines(text);
        u.check(lines==(high?QByteArrayList{"symmetric_content","everything_quantities"}:QByteArrayList{"symmetric_content"}),
                order+" header lines: "+QString::fromLatin1(lines.join(',')));
        if(order=="lagrange") u.check(text.contains("\nlagrange_order 2"),"lagrange order 2 emitted");
        if(order=="quadratic") u.check(text.contains("\nquadratic"),"quadratic keyword emitted");
        // The setting survives the model JSON and a source import.
        const auto json=study.model.serialize();
        const auto back=Authoring::ModelDocument::deserialize(json,nullptr);
        u.check(back&&back->settings.everythingQuantities==high,order+" model JSON round trip");
        u.check(json.contains("\"everything_quantities\"")==high,order+" JSON key only when set");
        const auto imported=Authoring::SourceDocument::importRoot(study.model.emitCanonical().source);
        u.check(imported.hasValidDocument(),order+" emitted model imports");
        u.check(imported.document().settings.everythingQuantities==high,order+" import reads the header switch");
        u.check(headerLines(imported.document().emitCanonical().source)==headerLines(study.model.emitCanonical().source),
                order+" import then emit keeps the header lines");
    }
    // A plain source with the keyword: imported as the setting, not opaque.
    const QByteArray source="everything_quantities\n\nvertices\n1 0 0 0\n2 1 0 0\n\nedges\n1 1 2\n";
    const auto plain=Authoring::SourceDocument::importRoot(source);
    u.check(plain.hasValidDocument()&&plain.document().settings.everythingQuantities,"keyword line imports as the setting");
    Authoring::ModelSettings a,b; b.everythingQuantities=true;
    u.check(!(a.everythingQuantities==b.everythingQuantities),"settings differ when only the switch differs");
}
