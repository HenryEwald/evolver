// gui/numberdisplay.cpp: the display precision of published numbers (F2).
#include "numberdisplay.h"
#include "appsettings.h"
#include <QSettings>
#include <QRegularExpression>
#include <cmath>

namespace {
QSettings settings() { return appSettings(); }
int sessionDigits=-1;
// Digits in the mantissa, without sign, leading zeros or the exponent.
int mantissaDigits(const QString &text)
{
    QString m=text.section(QRegularExpression(QStringLiteral("[eE]")),0,0);
    int count=0; bool leading=true;
    for(const QChar c:m) {
        if(!c.isDigit()) continue;
        if(leading && c==u'0') continue;
        leading=false; ++count;
    }
    return count;
}
}

int NumberDisplay::significantDigits()
{
    if(sessionDigits>=0) return sessionDigits;
    bool ok=false;
    const int digits=settings().value("display/significantDigits",DefaultDigits).toInt(&ok);
    return ok && digits>=0 && digits<=17 ? digits : DefaultDigits;
}

void NumberDisplay::setSignificantDigits(int digits)
{
    settings().setValue("display/significantDigits",qBound(0,digits,17));
    if(sessionDigits>=0) sessionDigits=qBound(0,digits,17);
}

void NumberDisplay::setSessionDigits(int digits)
{
    sessionDigits=digits<0?-1:qBound(0,digits,17);
}

QString NumberDisplay::format(const QString &published,int digits)
{
    const QString text=published.trimmed();
    if(digits<=0 || text.isEmpty()) return published;
    bool ok=false;
    const double value=text.toDouble(&ok);
    if(!ok || !std::isfinite(value) || mantissaDigits(text)<=digits) return published;
    return QString::number(value,'g',digits);
}

QString NumberDisplay::format(const QString &published)
{
    return format(published,significantDigits());
}
