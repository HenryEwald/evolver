#pragma once
#include <QMap>
#include <QVector>
#include <QStringList>
#include <utility>
namespace Fluid {
// Sparse polynomial in n variables, exponent vector -> coefficient.
struct Poly {
    int n = 0;
    QMap<QVector<int>, double> terms;
    static Poly zero(int n); static Poly constant(int n, double c); static Poly var(int n, int i);
    Poly operator+(const Poly &) const; Poly operator-(const Poly &) const;
    Poly operator*(const Poly &) const; Poly operator*(double) const;
    Poly integrate(int i) const;                         // antiderivative in variable i, zero constant
    Poly compose(const QVector<Poly> &replacement) const; // variable i -> replacement[i] (all with the same n)
    Poly reducePower(int i, int power, const Poly &by) const;   // v_i^power -> by (e.g. F^2 -> R^2 - s^2)
    double evaluate(const QVector<double> &at) const;
    QString text(const QStringList &names) const;        // "+1.5*x^2*y ..." with %.17g, "0" when empty
    void prune(double tolerance = 0);                    // drop |c| <= tolerance
};
// Trigonometric polynomial in phi with Poly coefficients: sum over m >= 0 of c_m cos(m phi) + s_m sin(m phi).
struct TrigPoly {
    int n = 0;
    QMap<int, std::pair<Poly, Poly>> modes;               // m -> (cos coefficient, sin coefficient)
    static TrigPoly constant(const Poly &); static TrigPoly cosPhi(int n); static TrigPoly sinPhi(int n);
    TrigPoly operator+(const TrigPoly &) const; TrigPoly operator*(const TrigPoly &) const;   // product to sum
    TrigPoly operator*(const Poly &) const;
    Poly mean() const;                                    // mode 0 cosine coefficient
    TrigPoly zeroMeanIntegral() const;                    // integral over phi of the m > 0 part
};
}
