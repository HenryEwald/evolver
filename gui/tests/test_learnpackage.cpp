// D-297 Task 38: the shared tutorial file and the library folder.
#include "unit.h"
#include "learn/library.h"
#include "learn/package.h"
#include "testwritepolicy.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>

using namespace Learn;

namespace {

QJsonObject fileItem(const QString &path, const QByteArray &data)
{
    return {{"path", path}, {"size", data.size()}, {"data", QString::fromLatin1(data.toBase64())},
            {"sha256", QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex())}};
}

QJsonObject package(const QJsonArray &files, const QString &model = "cube.fe")
{
    const QJsonObject step{{"kind", "read"}, {"title", "Look"}, {"text", "Some text."}};
    const QJsonObject lesson{{"format_version", Tutorial::FormatVersion}, {"kind", "evolver-tutorial"}, {"id", "mine"}, {"title", "Mine"},
                             {"practice", QJsonObject{{"model", model}}}, {"modules", QJsonArray{"look"}}, {"library", QJsonObject{{"look", step}}}};
    return {{"format", "evtutorial"}, {"version", 1}, {"lesson", lesson}, {"files", files}};
}

QByteArray bytesOf(const QJsonObject &o) { return QJsonDocument(o).toJson(); }

QByteArray diskFile(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

int filesUnder(const QString &folder)
{
    int n = 0;
    for (QDirIterator it(folder, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories); it.hasNext(); it.next()) ++n;
    return n;
}

} // namespace

UNIT_SUITE(learnPackage)
{
    const auto cube = fileItem("cube.fe", "vertices\n1 0 0 0\n");
    QStringList problems, warnings;

    // Every bundled tutorial, through the shared file and the library.
    QTemporaryDir temp;
    const Library library(temp.filePath("library"));
    int count = 0;
    for (const auto &e : bundled().entries()) {
        Draft d, back;
        QString why;
        bool ok = d.fromLesson(e.path, &why);
        const auto bytes = Package::write(d, &problems);
        ok &= !bytes.isEmpty() && problems.isEmpty() && Package::read(bytes, &back, &problems, &warnings);
        u.check(ok && back.lesson() == d.lesson() && back.files() == d.files(), e.id + " round trip " + why + problems.join("; "));
        u.check(warnings.isEmpty(), e.id + " gives no warning " + warnings.join("; "));
        QString refused;
        u.check(!library.save(back, &refused) && refused.contains("cannot be replaced"), e.id + " does not replace the bundled one");
        ok = library.add(&back, &why);
        u.check(ok && back.lesson().value("id") == e.id + "-2" && back.undoStack()->count() == 0, e.id + " is imported under a new id " + why);
        Draft saved;
        u.check(saved.fromLesson(library.folder() + "/" + e.id + "-2/lesson.json") && saved.lesson() == back.lesson() && saved.files() == d.files(),
                e.id + " is the same on disk");
        ++count;
    }
    QStringList faults;
    u.check(count > 0 && library.list(&faults).size() == count && faults.isEmpty(), "the library lists them all " + faults.join("; "));

    // Refused, with the draft as it was.
    Draft d;
    d.setLessonField("title", "Before");
    const auto before = d.lesson();
    const auto refuse = [&](const QByteArray &bytes, const QString &expected, const QString &name) {
        const bool ok = Package::read(bytes, &d, &problems, &warnings);
        u.check(!ok && problems.join("; ").contains(expected) && warnings.isEmpty() && d.lesson() == before && d.files().isEmpty(),
                "refused " + name + ": " + problems.join("; ").left(200));
    };
    for (const char *path : {"../x", "../x.fe", "a/../../x.fe", "C:\\x", "C:\\x.fe", "C:x.fe", "/x.fe", "\\\\host\\x.fe", "..\\x.fe", "con.fe", "CON",
                             "a/nul.tar.fe", "com1.fe", "LPT9 .fe", "a//b.fe", "./a.fe", "a. /b.fe", "a./b.fe", "x.fe ", "x.fe.", "x.fe:s.fe", "a|b.fe", "a\nb.fe", ""})
        refuse(bytesOf(package({cube, fileItem(path, "x")})), pathProblem(path), QString("path \"%1\"").arg(path));
    u.check(pathProblem("../x").contains("leaves") && pathProblem("C:\\x").contains("drive letter") && pathProblem("con.fe").contains("reserved")
                && pathProblem("a/console.fe").isEmpty() && pathProblem("my drop 2.fe").isEmpty(), "the reason fits the path");
    for (const char *path : {"x.exe", "x.fe.bat", "x", "x.html"})
        refuse(bytesOf(package({cube, fileItem(path, "x")})), "type of file", path);
    for (const char *path : {"lesson.json", "sub/Lesson.JSON"})
        refuse(bytesOf(package({cube, fileItem(path, "x")})), "belongs to the tutorial itself", path);
    auto changed = [&](const char *key, const QJsonValue &value) { auto o = cube; o.insert(key, value); return bytesOf(package({o})); };
    refuse(changed("sha256", QString(64, '0')), "checksum", "a wrong checksum");
    refuse(changed("sha256", QJsonValue::Undefined), "checksum", "no checksum");
    refuse(changed("size", 3), "size", "a wrong size");
    refuse(changed("data", "%%%"), "damaged", "data that is not base64");
    refuse(changed("data", 5), "damaged", "data of the wrong type");
    refuse(bytesOf(package({cube, fileItem("CUBE.fe", "x")})), "two files", "two names that Windows takes for one");
    refuse(bytesOf(package({cube, fileItem("Cube.fe/a.fe", "x")})), "a file and a folder", "a file that is also a folder");
    QJsonArray many;
    for (int i = 0; i < 199; ++i) many.append(fileItem(QString("f%1.csv").arg(i), "1"));
    many.append(cube);
    Draft full;
    u.check(Package::read(bytesOf(package(many)), &full, &problems, &warnings) && full.files().size() == 1, "200 files are allowed, and only the named one is kept");
    many.append(fileItem("last.csv", "1"));
    refuse(bytesOf(package(many)), "201 files", "201 files");
    refuse(QByteArray(Package::MaxBytes + 1, ' '), "larger than 50 MB", "a file that is too large");
    const auto whole = bytesOf(package({cube}));
    refuse(whole.left(whole.size() / 2), "damaged or incomplete", "truncated JSON");
    refuse("", "damaged or incomplete", "an empty file");
    refuse("[]", "not a shared tutorial", "a list");
    auto top = package({cube});
    top.insert("version", 2);
    refuse(bytesOf(top), "newer version", "a newer format");
    top.remove("version");
    refuse(bytesOf(top), "format version", "no version");
    top = package({cube});
    top.remove("files");
    refuse(bytesOf(top), "list of files", "no list of files");
    top = package({cube});
    top.remove("lesson");
    refuse(bytesOf(top), "no tutorial", "no lesson");
    refuse(bytesOf(package({})), "cannot read cube.fe", "a file the lesson names and the package lacks");
    refuse(bytesOf(package({cube}, "C:/Windows/win.ini")), "cannot read", "a lesson that names a file elsewhere");
    refuse(bytesOf(package({cube}, ":/tutorials/fixtures/cube.fe")), "cannot read", "a lesson that names a resource");

    // Writing refuses what reading would.
    const auto refuseWrite = [&](const Draft &draft, const QString &expected, const QString &name) {
        u.check(Package::write(draft, &problems).isEmpty() && problems.join("; ").contains(expected), "not shared: " + name + ": " + problems.join("; ").left(200));
    };
    refuseWrite(d, "modules", "an unfinished tutorial");
    Draft own;
    u.check(Package::read(whole, &own, &problems, &warnings) && warnings.isEmpty(), "the plain package is read " + problems.join("; "));
    own.addFile("private.fe", "not named by the lesson");
    u.check(!Package::write(own).contains("private"), "a file the lesson does not name is not shared");
    own.addFile("notes.txt", "x");
    own.setLessonField("practice.model", "notes.txt");
    refuseWrite(own, "type of file", "a wrong type");
    own.addFile("aux.fe", "x");
    own.setLessonField("practice.model", "aux.fe");
    refuseWrite(own, "reserved", "a reserved name");
    own.addFile("big.fe", QByteArray(40 * 1024 * 1024, 'x'));
    own.setLessonField("practice.model", "big.fe");
    refuseWrite(own, "larger than 50 MB", "too much data");

    // Datafiles and scripts that can run other programs.
    const struct { const char *text, *found; } scripts[] = {
        {"read\nsystem \"dir\"\n", "system (line 2)"},
        {"read\r\nfoo := { SYSTEM \"dir\" }\r\n", "system (line 2)"},
        {"read\nexec \"g 5\"\n", "exec (line 2)"},
        {"parallel_exec \"g\"", "parallel_exec (line 1)"},
        {"geompipe \"x\"", "geompipe (line 1)"},
        {"list vertices | \"more\"\nsystem \"a\"; system \"b\"", "a pipe (line 1), system (line 2)"},
        {"#define RUN system\n", "system (line 1)"},
        {"if a || b then g ||| \"x\"", "a pipe (line 1)"},
        {"/* one\ntwo */ system \"x\"", "system (line 2)"},
        {"// a comment\rsystem \"x\"", "system (line 2)"},
        {"print \"a\\\" // \"; system \"x\"", "system (line 1)"},
        {"c := '\"'; system \"x\" // \"", "system (line 1)"},
        {"print \x93" "a\x94; system \"x\"", "system (line 1)"},
        {"5system \"x\"", "system (line 1)"},
        {"// system \"x\"\n/* exec \"y\" | \"more\"\n geompipe */ g 5 // | \"z\"\n", ""},
        {"print \"the system | exec\"\nif a || b then g\n", ""},
        {"my_system := 1; systems := 2; executed := 3; system_2 := 4", ""},
        {"", ""}};
    for (const auto &s : scripts)
        u.check(outsideCommands(s.text).join(", ") == s.found, QString("commands in %1: %2").arg(QString::fromLatin1(s.text).simplified(), outsideCommands(s.text).join(", ")));
    for (const char *name : {"cube.fe", "cube.DMP", "sub/cube.cmd"}) {
        Draft in;
        const bool ok = Package::read(bytesOf(package({fileItem(name, "read\nsystem \"dir\"\n")}, name)), &in, &problems, &warnings);
        u.check(ok && warnings.size() == 1 && warnings[0].startsWith(name) && warnings[0].contains("system (line 2)"), "warned: " + warnings.join("; "));
    }
    Draft quiet;
    u.check(Package::read(bytesOf(package({fileItem("cube.fe", "// system, exec | \"more\"\n")})), &quiet, &problems, &warnings) && warnings.isEmpty(),
            "a comment gives no warning");

    // The library.
    u.check(library.uniqueId("Drop on a Plate!") == "drop-on-a-plate" && library.uniqueId(QString::fromUtf8("Caf\u00e9 n\u00ba 1")) == "cafe-no-1"
                && library.uniqueId(" ... ") == "tutorial" && library.uniqueId("Design tour") == "design-tour-3"
                && library.uniqueId("CON") == "con-2" && library.uniqueId("Library") == "library-2" && library.uniqueId(QString(300, 'a')).size() == 60,
            "ids made from titles: " + library.uniqueId(QString::fromUtf8("Caf\u00e9 n\u00ba 1")) + " " + library.uniqueId("Design tour"));
    QString why;
    Draft mine;
    Package::read(whole, &mine, &problems, &warnings);
    u.check(library.add(&mine, &why) && mine.lesson().value("id") == "mine" && library.uniqueId("Mine") == "mine-2", "a free id is kept " + why);
    mine.setLessonField("title", "Mine again");
    mine.addFile("cube.fe", "changed");
    mine.addFile("unused.fe", "x");
    const QString home = library.folder() + "/mine";
    u.check(library.save(mine, &why) && diskFile(home + "/cube.fe") == "changed" && filesUnder(home) == 2
                && library.list().size() == count + 1, "a second save replaces the first and leaves nothing beside it " + why);
    {
        QFile held(home + "/cube.fe");
        held.setPermissions(QFile::ReadOwner);
        mine.setLessonField("title", "Not saved");
        mine.addFile("cube.fe", "not saved");
        const auto text = diskFile(home + "/lesson.json");
        u.check(!library.save(mine, &why) && !why.isEmpty() && diskFile(home + "/lesson.json") == text && diskFile(home + "/cube.fe") == "changed"
                    && filesUnder(home) == 2, "a save that fails changes nothing: " + why);
        held.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
    }
    for (const char *id : {"", "../mine", "a/b", "con", "library", "x.", "Design-Tour"}) {
        mine.setLessonField("id", id);
        u.check(!library.save(mine, &why) && !why.isEmpty(), QString("not saved as \"%1\": %2").arg(id, why));
    }
    Draft started;
    started.setLessonField("id", "started");
    faults.clear();
    u.check(library.save(started, &why) && library.uniqueId("Started") == "started-2" && library.list(&faults).size() == count + 1 && !faults.isEmpty(),
            "an unfinished tutorial is saved, but not listed");

    Library bin(library.folder());
    QString binned;
    bin.trash = [&](const QString &path) { binned = path; return true; };
    u.check(bin.remove("mine", &why) && binned == home, "remove sends the tutorial's folder to the bin");
    u.check(bin.remove("started", &why) && binned.endsWith("/started"), "also one that does not load");
    binned.clear();
    for (const char *id : {"", "..", "none", "design-tour", "."}) u.check(!bin.remove(id, &why) && binned.isEmpty(), QString("nothing to remove as \"%1\": %2").arg(id, why));
    bin.trash = [](const QString &) { return false; };
    u.check(!bin.remove("mine", &why) && why.contains("recycle bin") && QFileInfo::exists(home), "a refused move is reported");

    // What names the author or this computer.
    for (const auto &e : bundled().entries()) {
        Draft own;
        const bool ok = own.fromLesson(e.path);
        const auto told = personalDetails(own, {"Quentin"});
        u.check(ok && told.isEmpty(), e.id + " holds no path or name " + told.join("; "));
    }
    const auto told = [&](const QByteArray &data, const QString &path = "cube.fe") {
        Draft one;
        one.setLessonField("title", "Mine");
        one.addFile(path, data);
        one.setLessonField("practice.model", path);
        return personalDetails(one, {"Quentin"}).join("; ");
    };
    for (const char *text : {"// C:\\Users\\x\\a.fe", "read \"d:/work/a.cmd\"", "{\"p\": \"C:\\\\Users\\\\x\"}", "file:///C:/data/x", "\\\\server\\share\\a.fe",
                             "/home/ann/a.fe", "/mnt/c/data", "// by quentin", "(QUENTIN)"})
        u.check(told("vertices\n" + QByteArray(text)).startsWith("cube.fe: ") && told("vertices\n" + QByteArray(text)).endsWith("(line 2)"),
                QString("found %1: %2").arg(text, told("vertices\n" + QByteArray(text))));
    for (const char *text : {"https://example.org/x", "a/b/c", "x ? 1:/2", "\\\\ two", "quentins", "quentin2", "../home/x", "c:=/2", "1:2"})
        u.check(told(text).isEmpty(), QString("not a path or name %1: %2").arg(text, told(text)));
    u.check(told(QByteArray("\0\0C:\\ab\0", 8)).isEmpty() && told(QByteArray("\0\0C:\\Users\\x\0", 13)) == "cube.fe: C:\\Users", "binary data needs a longer path: " + told(QByteArray("\0\0C:\\Users\\x\0", 13)));
    u.check(told("vertices\n", "quentin.fe").contains("quentin.fe: quentin"), "a file's name counts");
    {
        Draft text;
        text.setLessonField("summary", "Made by Quentin.");
        u.check(personalDetails(text, {"Quentin"}).join("; ") == "The tutorial's text: Quentin", "so does the tutorial's own text");
    }

    // Test mode writes only inside its profile.
    const QString profile = TestWritePolicy::profileRoot();
    QDir().mkpath(temp.filePath("profile"));
    TestWritePolicy::setProfile(temp.filePath("profile"));
    mine.setLessonField("id", "outside");
    u.check(!library.save(mine, &why) && why.contains("Test mode") && !QFileInfo::exists(library.folder() + "/outside"), "test mode refuses a save outside its profile");
    bin.trash = [&](const QString &path) { binned = path; return true; };
    u.check(!bin.remove("mine", &why) && why.contains("Test mode") && binned.isEmpty(), "and a removal");
    const Library inside(temp.filePath("profile/library"));
    u.check(inside.save(mine, &why) && inside.list().size() == 1, "and allows both inside it " + why);
    TestWritePolicy::setProfile(profile);
}
