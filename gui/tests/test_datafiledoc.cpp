// gui/tests/test_datafiledoc.cpp
#include "unit.h"
#include "fluid/datafiledoc.h"
using namespace Fluid;

static const QByteArray user =
    "// a user datafile\n"
    "PARAMETER theta_wall = 30\n"
    "constraint 1\nformula: z = 0\n\n"
    "vertices\n1 0 0 0\n2 1 0 0 constraint 1\n\n"
    "edges\n1 1 2\n\n"
    "faces\n\n"
    "bodies\n\n"
    "read\nprint total_energy\n";

static const QByteArray generated =
    "// evolver-fluid-design abc sha256 0123\n"
    "PARAMETER theta_wall = 60\n"
    "constraint 1 nonnegative\nformula: z = 0\n"
    "vertices\n1 0 0 0 constraint 1\n2 1 0 0\n3 0 1 0\n"
    "edges\n1 1 2 constraint 1\n2 2 3\n3 3 1\n"
    "faces\n1 1 2 -3 tension 1\n"
    "bodies\n1 1 volume 0.5\n"
    "read\nfluid_solve := { g 10 }\n";

UNIT_SUITE(datafileDoc)
{
    const auto spans = sections(user);
    u.check(spans.size() == 6 && spans[0].section == Section::Header && spans[5].section == Section::Read, "six sections in order");
    u.check(spans[1].keywordAt == user.indexOf("vertices"), "vertices keyword offset");
    const QByteArray crlf = QByteArray(user).replace("\n", "\r\n").replace("faces", "FACETS");
    u.check(sections(crlf).size() == 6, "CRLF and upper-case FACETS are sections");
    u.check(sections("read\nvertices\n").size() == 2, "nothing after read is a keyword");

    const IdOffsets o = offsetsFor(user);
    u.check(o.vertex == 1000 && o.edge == 1000 && o.constraint == 1000 && o.face == 0 && o.body == 0, "offsets above the user's ids; 0 when none");

    const QByteArray shifted = offsetIds(generated, o);
    u.check(shifted.contains("constraint 1001 nonnegative"), "constraint declaration shifted");
    u.check(shifted.contains("\n1001 0 0 0 constraint 1001\n"), "vertex id and its constraint shifted; coordinates untouched");
    u.check(shifted.contains("\n1001 1001 1002 constraint 1001\n"), "edge id, vertex refs and constraint shifted");
    u.check(shifted.contains("\n1 1001 1002 -1003 tension 1\n"), "face edge refs shifted with signs kept; face id offset 0");
    u.check(shifted.contains("\n1 1 volume 0.5\n"), "body line unchanged with zero offsets");
    u.check(shifted.contains("fluid_solve := { g 10 }"), "read section unchanged");
    u.check(offsetIds(QByteArray(generated).replace("\n", "\r\n"), o).contains("\r\n1001 0 0 0 constraint 1001\r\n"), "CRLF kept");
    QStringList problems;
    const QByteArray file = writeDesignFile(user, generated, nullptr, &problems);
    u.check(problems.join('\n').contains("theta_wall_d"), "colliding parameter renamed and reported");
    u.check(file.contains("// >>> design vertices\n") && file.contains("// <<< design vertices\n"), "vertex block marked");
    u.check(!file.contains("evolver-fluid-design abc"), "the generator's provenance line is not spliced");
    u.check(readDesignFile(file).userText == user, "user text survives byte for byte");

    FluidDesign d = FluidDesign::empty();
    d.name = "close */ comment";
    const QByteArray withDesign = writeDesignFile(user, generated, &d, &problems);
    const DesignFile back = readDesignFile(withDesign);
    u.check(back.design && back.design->name == "close */ comment", "embedded design round-trips, including */");
    u.check(writeDesignFile(back.userText, generated, &*back.design, &problems) == withDesign, "write is idempotent");

    const QByteArray plain = "vertices\n1 0 0 0\n";
    const DesignFile opened = readDesignFile(plain);
    u.check(opened.userText == plain && !opened.design, "a plain datafile is all user text");

    const QByteArray headerOnly = "// nothing yet\n";
    const QByteArray created = writeDesignFile(headerOnly, generated, nullptr, &problems);
    u.check(created.contains("// >>> design vertices new\nvertices\n"), "a missing section is created inside its block");
    u.check(readDesignFile(created).userText == headerOnly, "created sections leave no trace in the user text");

    const QByteArray noNewline = "vertices\n1 0 0 0";
    const QByteArray joined = writeDesignFile(noNewline, generated, &d, &problems);
    u.check(readDesignFile(joined).userText == noNewline, "a file without a final newline round-trips");

    const QByteArray crlfUser = QByteArray(user).replace("\n", "\r\n").replace("faces", "FACETS");
    u.check(readDesignFile(writeDesignFile(crlfUser, generated, nullptr, &problems)).userText == crlfUser, "CRLF user text survives");

    const auto locked = generatedRanges(withDesign);
    bool covers = !locked.isEmpty();
    for (const auto &range : locked) {
        const QByteArray part = withDesign.mid(range.begin, range.end - range.begin);
        covers &= part.startsWith("// >>> design") || part.startsWith("/* evolver-design");
    }
    u.check(covers, "locked ranges are exactly the blocks and the design block");
    u.check(writeDesignFile("", "", nullptr, &problems).isEmpty(), "an empty Untitled.fe writes nothing");
}
