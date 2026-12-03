#include "Units.h"

#include <QRegularExpression>
#include <QtMath>

namespace Units {

double toPoints(Unit unit)
{
    switch (unit) {
    case Unit::Millimetres:
        return 72.0 / 25.4;
    case Unit::Points:
        return 1.0;
    case Unit::Inches:
        return 72.0;
    case Unit::Picas:
        return 12.0;
    case Unit::Pixels:
        return 72.0 / 96.0;
    }
    return 1.0;
}

double fromPoints(double points, Unit unit)
{
    return points / toPoints(unit);
}

double pointsFrom(double value, Unit unit)
{
    return value * toPoints(unit);
}

QString suffix(Unit unit)
{
    switch (unit) {
    case Unit::Millimetres:
        return QStringLiteral("mm");
    case Unit::Points:
        return QStringLiteral("pt");
    case Unit::Inches:
        return QStringLiteral("in");
    case Unit::Picas:
        return QStringLiteral("p");
    case Unit::Pixels:
        return QStringLiteral("px");
    }
    return {};
}

QString name(Unit unit)
{
    switch (unit) {
    case Unit::Millimetres:
        return QStringLiteral("Millimetres");
    case Unit::Points:
        return QStringLiteral("Points");
    case Unit::Inches:
        return QStringLiteral("Inches");
    case Unit::Picas:
        return QStringLiteral("Picas");
    case Unit::Pixels:
        return QStringLiteral("Pixels");
    }
    return {};
}

QString token(Unit unit)
{
    return suffix(unit);
}

Unit fromToken(const QString &t, bool *ok)
{
    const QString key = t.trimmed().toLower();
    for (Unit u : all()) {
        if (token(u) == key) {
            if (ok)
                *ok = true;
            return u;
        }
    }
    // The long names, so a hand-edited file saying "millimetres" still loads.
    for (Unit u : all()) {
        if (name(u).toLower() == key) {
            if (ok)
                *ok = true;
            return u;
        }
    }
    if (ok)
        *ok = false;
    return Unit::Millimetres;
}

QList<Unit> all()
{
    return {Unit::Millimetres, Unit::Points, Unit::Inches, Unit::Picas, Unit::Pixels};
}

int decimals(Unit unit)
{
    switch (unit) {
    case Unit::Millimetres:
        return 2;
    case Unit::Points:
        return 1;
    case Unit::Inches:
        return 3;
    case Unit::Picas:
        return 0; // picas carry their remainder as points, not as a fraction
    case Unit::Pixels:
        return 0;
    }
    return 2;
}

QString format(double points, Unit unit, bool withSuffix)
{
    if (unit == Unit::Picas) {
        // 11p3 — eleven picas and three points. The sign belongs to the whole
        // measurement, so it is taken off, applied once, and put back.
        const bool negative = points < 0;
        const double abs = qAbs(points);
        int picas = int(abs / 12.0);
        double rest = abs - picas * 12.0;
        // 11.9999pt of remainder is twelve points, which is one more pica.
        if (qRound(rest * 10.0) >= 120) {
            ++picas;
            rest = 0;
        }
        const QString body = QStringLiteral("%1p%2").arg(picas).arg(rest, 0, 'f', 1);
        return (negative ? QStringLiteral("-") : QString()) + body;
    }

    const QString body = QString::number(fromPoints(points, unit), 'f', decimals(unit));
    return withSuffix ? body + QStringLiteral(" ") + suffix(unit) : body;
}

double parse(const QString &text, Unit unit, bool *ok)
{
    const QString s = text.trimmed().toLower();
    if (s.isEmpty()) {
        if (ok)
            *ok = false;
        return 0;
    }

    // Picas first: "11p3" would otherwise parse as 11 with a "p3" suffix.
    static const QRegularExpression picaRe(
        QStringLiteral("^([+-]?)(\\d*(?:\\.\\d+)?)p(\\d*(?:\\.\\d+)?)$"));
    const auto pica = picaRe.match(s);
    if (pica.hasMatch() && !(pica.captured(2).isEmpty() && pica.captured(3).isEmpty())) {
        const double picas = pica.captured(2).isEmpty() ? 0.0 : pica.captured(2).toDouble();
        const double pts = pica.captured(3).isEmpty() ? 0.0 : pica.captured(3).toDouble();
        const double value = picas * 12.0 + pts;
        if (ok)
            *ok = true;
        return pica.captured(1) == QLatin1String("-") ? -value : value;
    }

    static const QRegularExpression numRe(
        QStringLiteral("^([+-]?\\d*(?:\\.\\d+)?)\\s*([a-z\"']*)$"));
    const auto m = numRe.match(s);
    if (!m.hasMatch() || m.captured(1).isEmpty() || m.captured(1) == QLatin1String("+")
        || m.captured(1) == QLatin1String("-")) {
        if (ok)
            *ok = false;
        return 0;
    }

    const double value = m.captured(1).toDouble();
    QString unitText = m.captured(2);
    if (unitText == QLatin1String("\"") || unitText == QLatin1String("in")
        || unitText == QLatin1String("inch") || unitText == QLatin1String("inches"))
        unitText = QStringLiteral("in");
    else if (unitText == QLatin1String("'"))
        unitText = QStringLiteral("p"); // a foot mark is a pica mark in typesetting

    Unit read = unit;
    if (!unitText.isEmpty()) {
        bool known = false;
        const Unit named = fromToken(unitText, &known);
        if (!known) {
            if (ok)
                *ok = false;
            return 0;
        }
        read = named;
    }

    if (ok)
        *ok = true;
    return pointsFrom(value, read);
}

} // namespace Units
