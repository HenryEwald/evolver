#pragma once
#include "workspace.h"
#include "../fluid/interface.h"
#include "../fluid/generator.h"
namespace Mcp {
using InterfaceReply = std::function<void(Fluid::InterfaceInput, QString why)>;
// Reads the facets of the body that `feature` generated and the vertex
// coordinates with one read-only engine command that prints them to `path`,
// at the current generation; coordinates are model units, and the profile is
// the host prism scaled by 1/L0. Element pages are not used: their budget
// leaves room for about one facet per page on a refined mesh. Fails (why)
// when the model or design moves, the body is missing, cancellation is
// requested, or the file is incomplete.
void acquireInterface(Workspace &, const Fluid::FluidDesign &, const Fluid::GeneratedStudy &,
                      const Fluid::Id &feature, std::function<bool()> cancelled,
                      const QString &path, InterfaceReply);
// The engine command acquireInterface sends for body ordinal `body`, and the
// same listing without its redirect (the GUI's Results wraps its own).
QString interfaceCommand(const QString &body, const QString &path);
QString interfaceListing(const QString &body);
// Parses the file interfaceCommand writes into facets of `body` (back-side
// facets reversed so boundary directions agree) and their vertices.
bool parseInterfaceFile(const QByteArray &text, Fluid::InterfaceInput &, QString *why);
}
