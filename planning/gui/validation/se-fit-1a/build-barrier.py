"""Build a private barrier host from a current MinGW build-mcp, in a disposable directory."""
from pathlib import Path
import subprocess
import sys

root = Path(__file__).resolve().parents[4]
build = root / "build-mcp/gui"
target = build / "CMakeFiles/evolver-mcp.dir"
out = Path.cwd()
if not (out / "bin/evolver-engine.exe").is_file() or (out / ".git").exists():
    sys.exit("Use a private test directory with a staged engine")
source = (root / "gui/mcp/tools_sweep.cpp").read_text()
# Keep the real job, cancellation handler and publication callback. Only
# defer the continuation until the client has submitted Stop.
for anchor, replacement in [
    ("    bool live() const", """
    void barrier(QString name, std::function<void()> resume) {
        if (name=="cleanup" && !qgetenv("FIT_REPEAT").isEmpty()) {
            auto duplicate=resume;
            resume();
            duplicate();
            QFile trace(QString::fromUtf8(qgetenv("FIT_REPEAT")));
            if (trace.open(QIODevice::Append)) trace.write("x");
            return;
        }
        if (point != (name=="cleanup" ? 0 : 1) || qgetenv("FIT_STOP")!=name.toUtf8()) {
            resume();
            return;
        }
        job.setProgress(point,plan.points.size(),"Barrier "+name);
        auto poll=new QTimer(owner.data());
        QObject::connect(poll,&QTimer::timeout,poll,[self=shared_from_this(),poll,resume] {
            if (!self->cancelled()) return;
            poll->stop();
            poll->deleteLater();
            if (self->live()) resume();
        });
        poll->start(10);
    }
    bool live() const"""),
    ("close(publish);", 'close([self,publish] { self->barrier("cleanup",publish); });'),
    ("if(self->take(ticket)) self->next();", 'if(self->take(ticket)) self->barrier("late",[self] { self->next(); });')
]:
    assert source.count(anchor) == 1, anchor
    source = source.replace(anchor, replacement)
cpp = out / "barrier.cpp"
cpp.write_text(source)
flags = [arg for line in (target / "flags.make").read_text().splitlines()
         if line.startswith("CXX_") for arg in line.split()[2:]]
obj = out / "barrier.obj"
subprocess.run(["c++", *flags, "-I" + str(root / "gui/mcp"), "-c", cpp, "-o", obj],
               cwd=build, check=True)
objects = (target / "objects1.rsp").read_text()
original = "CMakeFiles/evolver-mcp.dir/mcp/tools_sweep.cpp.obj"
assert objects.count(original) == 1
rsp = out / "barrier.rsp"
rsp.write_text(objects.replace(original, obj.as_posix()))
subprocess.run(["c++", "@" + str(rsp), "@CMakeFiles/evolver-mcp.dir/linkLibs.rsp",
                "-o", out / "bin/barrier.exe"], cwd=build, check=True)
