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
    const QByteArray commentedUser = QByteArray(user)
        .replace("vertices\n", "vertices /* cube vertices */ // note\n")
        .replace("edges\n", "edges  /* given by endpoints and attribute */\n")
        .replace("faces\n", "faces /* given by oriented edge loop */\n")
        .replace("bodies\n", "bodies /* one body, defined by its oriented faces */\n");
    u.check(sections(commentedUser).size() == 6, "cube-style section comments and mixed comments keep six sections");
    QStringList commentedProblems;
    const auto commentedFile = writeDesignFile(commentedUser, generated, nullptr, &commentedProblems);
    for (Section section : {Section::Vertices, Section::Edges, Section::Faces, Section::Bodies}) {
        const auto marker = "// >>> design " + sectionName(section) + "\n";
        const auto next = sectionName(Section(int(section) + 1));
        const int begin = commentedFile.indexOf(marker);
        const int end = commentedFile.indexOf("\n" + next);
        u.check(begin >= 0 && begin < end && !commentedFile.contains("// >>> design " + sectionName(section) + " new\n"), "commented " + QString::fromLatin1(sectionName(section)) + " splices before the next existing section");
    }
    u.check(readDesignFile(commentedFile).userText == commentedUser, "commented section splicing preserves original user bytes on read roundtrip");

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
    u.check(file != user && file.size() > user.size(), "the generated blocks were actually written");
    const int vertexBlock = file.indexOf("// >>> design vertices\n");
    u.check(vertexBlock > file.indexOf("\nvertices\n") && vertexBlock < file.indexOf("\nedges\n"), "the vertex block sits at the end of the user's vertices section");

    FluidDesign d = FluidDesign::empty();
    d.name = "close */ comment";
    const QByteArray withDesign = writeDesignFile(user, generated, &d, &problems);
    const DesignFile back = readDesignFile(withDesign);
    u.check(back.design && back.design->name == "close */ comment", "embedded design round-trips, including */");
    u.check(writeDesignFile(back.userText, generated, &*back.design, &problems) == withDesign, "write is idempotent");

    const QByteArray plain = "vertices\n1 0 0 0\n";
    const DesignFile opened = readDesignFile(plain);
    u.check(opened.userText == plain && !opened.design, "a plain datafile is all user text");
    u.check(writeDesignFile(plain, generated, nullptr, &problems) != plain, "generated text is added to a plain datafile");

    const QByteArray headerOnly = "// nothing yet\n";
    const QByteArray created = writeDesignFile(headerOnly, generated, nullptr, &problems);
    u.check(created.contains("// >>> design vertices new\nvertices\n"), "a missing section is created inside its block");
    u.check(readDesignFile(created).userText == headerOnly, "created sections leave no trace in the user text");

    const QByteArray noNewline = "vertices\n1 0 0 0";
    const QByteArray joined = writeDesignFile(noNewline, generated, &d, &problems);
    u.check(readDesignFile(joined).userText == noNewline, "a file without a final newline round-trips");
    u.check(joined.contains("// >>> design vertices joined\n"), "the section block carries joined when it follows a missing newline");
    u.check(joined.contains("\n/* evolver-design 1\n"), "the design block after a section block is not joined");
    const QByteArray designOnly = writeDesignFile(noNewline, "", &d, &problems);
    u.check(designOnly.contains("/* evolver-design 1 joined\n"), "the design block joins on its own");
    const DesignFile designOnlyBack = readDesignFile(designOnly);
    u.check(designOnlyBack.userText == noNewline && designOnlyBack.design, "a lone joined design block is removed byte for byte");

    const QByteArray crlfUser = QByteArray(user).replace("\n", "\r\n").replace("faces", "FACETS");
    const QByteArray crlfFile = writeDesignFile(crlfUser, generated, nullptr, &problems);
    u.check(readDesignFile(crlfFile).userText == crlfUser, "CRLF user text survives");
    u.check(crlfFile.count("FACETS\r\n") == 1 && !crlfFile.contains("// >>> design faces new"), "no second faces keyword is created");
    const int facesBlock = crlfFile.indexOf("// >>> design faces\n");
    u.check(facesBlock > crlfFile.indexOf("FACETS\r\n") && facesBlock < crlfFile.indexOf("bodies\r\n"), "the faces block lands inside the FACETS section");

    const auto locked = generatedRanges(withDesign);
    bool covers = !locked.isEmpty();
    for (const auto &range : locked) {
        const QByteArray part = withDesign.mid(range.begin, range.end - range.begin);
        covers &= part.startsWith("// >>> design") || part.startsWith("/* evolver-design");
    }
    u.check(covers, "locked ranges are exactly the blocks and the design block");
    u.check(writeDesignFile("", "", nullptr, &problems).isEmpty(), "an empty Untitled.fe writes nothing");
    u.check(writeDesignFile("", generated, nullptr, &problems).contains("// >>> design vertices new\n"), "an empty Untitled.fe receives the generated sections");

    const QByteArray corrupt = user + "/* evolver-design 1\n{ not json\n*/\n";
    const DesignFile bad = readDesignFile(corrupt);
    u.check(bad.userText == corrupt && !bad.design && !bad.problems.isEmpty(), "an unreadable design block stays in the user text and is reported");
    QStringList writeProblems;
    const QByteArray rewritten = writeDesignFile(bad.userText, "", &d, &writeProblems);
    u.check(rewritten.count("/* evolver-design") == 1 && rewritten == corrupt, "no second design block is written over an unreadable one");
    u.check(!writeProblems.isEmpty(), "the refused design block is reported");

    const QByteArray corruptBlock = "/* evolver-design 1\n{ not json\n*/\n";
    const QByteArray besideCorrupt = writeDesignFile(corrupt, generated, nullptr, &problems);
    u.check(besideCorrupt.endsWith(corruptBlock), "section blocks go before an unreadable design block, which stays last");
    u.check(besideCorrupt.contains("// >>> design read\n"), "the generated read block was written");
    u.check(readDesignFile(besideCorrupt).userText == corrupt, "user text with an unreadable block survives byte for byte");
    int sectionBlocks = 0;
    int lockedBlocks = 0;
    int from = 0;
    while ((from = besideCorrupt.indexOf("// >>> design ", from)) >= 0) {
        ++sectionBlocks;
        ++from;
    }
    for (const auto &range : generatedRanges(besideCorrupt))
        if (besideCorrupt.mid(range.begin, range.end - range.begin).startsWith("// >>> design "))
            ++lockedBlocks;
    u.check(sectionBlocks >= 4 && lockedBlocks == sectionBlocks, "every generated section block is locked beside an unreadable design block");

    const QByteArray unlinked = unlinkedText(withDesign);
    u.check(unlinked.contains("1001 0 0 0 constraint 1001") && !unlinked.contains("// >>> design") && !unlinked.contains("/* evolver-design"), "unlinking keeps the generated content and drops the markers and the design block");
    const QByteArray unclosed = user + "/* evolver-design 1\n{ \"name\": 1\nvertices tail\n";
    u.check(unlinkedText(unclosed) == unclosed, "an unclosed design block keeps all the text after it");

    const int vertexMarker = withDesign.indexOf("// >>> design vertices\n");
    u.check(sameGeneratedBlocks(withDesign, QByteArray(withDesign).insert(0, "// note\n")), "an edit in the user text keeps the blocks");
    u.check(sameGeneratedBlocks(withDesign, QByteArray(withDesign).insert(vertexMarker, "\n")), "a blank line before a block keeps it");
    const QByteArray lineAbove = QByteArray(withDesign).insert(vertexMarker, "abc\n");
    u.check(!sameGeneratedBlocks(lineAbove, QByteArray(lineAbove).remove(vertexMarker + 3, 1)), "joining the line above onto a block marker changes the blocks");
    u.check(!sameGeneratedBlocks(withDesign, QByteArray(withDesign).replace("1001 0 0 0", "1001 9 0 0")), "an edit inside a block changes the blocks");
    const int designMarker = withDesign.indexOf("/* evolver-design 1");
    u.check(!sameGeneratedBlocks(withDesign, QByteArray(withDesign).insert(designMarker, "x")), "text typed before the design block opener changes the blocks");
}

// FIX-507: the refusal and the renaming use one list, nameCollisions().
UNIT_SUITE(datafileNames)
{
    const QByteArray made = "PARAMETER theta = 60\nvertices\nread\n// ang of the wall\nprocedure fluid_report () {\n local ang, mean;\n"
                            " ang := 1; mean := 2;\n printf \"ang %g\\n\", ang;\n}\n";
    QStringList problems;
    const QByteArray mine = "read\nprocedure tilt () {\n  local ang;\n  ang := 3;\n  print ang;\n}\n";
    const auto file = writeDesignFile(mine, made, nullptr, &problems);
    u.check(problems.isEmpty(), "a name local to the generated procedures is no problem: " + problems.join("; "));
    u.check(file.contains("local ang_d, mean;") && file.contains(" ang_d := 1;") && file.contains("\\n\", ang_d;"), "the generated text uses the new name");
    u.check(file.contains("printf \"ang %g") && file.contains("// ang of the wall"), "printed text and comments stay");
    u.check(readDesignFile(file).userText == mine, "the user's text stays");
    u.check(renameNotes(made, mine).join(' ').contains("ang_d"), "a note names the new name");
    u.check(nameCollisions(made, "read\nprocedure p () {\n local ang;\n if 1 then { ang := 2; }\n}\n").isEmpty(), "a user's local hides the generated name");
    for (const QByteArray &own : {QByteArray("PARAMETER Theta = 5\n"), QByteArray("read\ntheta := 5\n"), QByteArray("read\nprocedure fluid_report () { print 1; }\n")}) {
        problems.clear();
        writeDesignFile(own, made, nullptr, &problems);
        u.check(problems.size() == 1 && problems[0].contains("Use another name in your own text") && renameNotes(made, own).isEmpty(),
                "a name of the model is refused, with the word to change: " + problems.join("; "));
    }
}
