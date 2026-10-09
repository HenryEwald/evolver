// gui/fluid/revolvedprofile.h
#pragma once
#include "profiles.h"
#include <QPair>
#include <optional>

namespace Fluid {
// R6: a wall face of revolution about the axis rho = 0. The profile chain
// (lines, arcs, splines) is read in (s, rho) = (sketch x, sketch y): s is
// axial and rho is radial. Each piece has s(t), rho(t) and their derivatives
// on t in [0, 1] (a spline piece is parameterised over the whole segment).
class RevolvedProfile {
public:
    // The chain must be contiguous (end of one piece is the start of the next)
    // and stay on rho >= 0. Otherwise nothing is returned and `errors` says why.
    static std::optional<RevolvedProfile> make(const QVector<ProfileSegment> &chain, QStringList *errors);
    int pieceCount() const { return m_pieces.size(); }
    const ProfileSegment &piece(int i) const { return m_pieces[i]; }
    double s(int i, double t) const;
    double rho(int i, double t) const;
    double dsdt(int i, double t) const;
    double drhodt(int i, double t) const;
    // s never turns back: ds/dt keeps one sign over the whole chain.
    bool monotoneInS() const { return m_monotone; }
    // [smin, smax] of the chain; the range rho(s) is defined on when monotone.
    QPair<double, double> wettedRange() const { return m_range; }
    // rho at axial position s, solved piece by piece to 1e-12 in s; none when
    // the chain is not monotone in s or s is outside the wetted range.
    std::optional<double> rhoAtS(double target) const;
    // d rho / d s = (d rho/dt) / (d s/dt) at the same position.
    std::optional<double> slopeAtS(double target) const;
private:
    std::optional<QPair<int, double>> locate(double target) const;
    QVector<ProfileSegment> m_pieces;
    bool m_monotone = false;
    QPair<double, double> m_range;
};
}
