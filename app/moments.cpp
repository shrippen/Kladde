#include "moments.h"

#include "api.h"

#include <QCoreApplication>
#include <QLocale>

#include <cstdlib>

QString Moments::near(const QDateTime &at, const QDateTime &now)
{
    if (!at.isValid()) {
        return {};
    }
    const QLocale locale;
    const QString time = locale.toString(at.toLocalTime().time(), QLocale::ShortFormat);
    switch (kladde::daysAgo(at, now)) {
    case 0:
        return QCoreApplication::translate("Moments", "today %1").arg(time);
    case 1:
        return QCoreApplication::translate("Moments", "yesterday %1").arg(time);
    case -1:
        return QCoreApplication::translate("Moments", "tomorrow %1").arg(time);
    }
    return locale.toString(at.toLocalTime().date(), QLocale::ShortFormat);
}

QString Moments::full(const QDateTime &at, const QDateTime &now)
{
    const bool named = !at.isValid() || std::abs(kladde::daysAgo(at, now)) <= 1;
    return named ? near(at, now) : QLocale().toString(at.toLocalTime(), QLocale::ShortFormat);
}
