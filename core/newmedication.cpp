#include "newmedication.h"

#include <QJsonArray>
#include <QStringList>

#include <algorithm>

namespace kladde {

namespace {

// HealthLog keeps "every n weeks" a second time, for its older readers, and only up to this.
constexpr int OldMostWeeks = 4;

QString clock(QTime t)
{
    return t.toString(QStringLiteral("HH:mm"));
}

// Those its rhythm uses, by time of day.
QList<QTime> timesOf(const NewMedication &m)
{
    if (m.rhythm == Rhythm::AsNeeded) {
        return {};
    }
    QList<QTime> times = m.rhythm == Rhythm::Spaced ? m.times.mid(0, 1) : m.times;
    std::sort(times.begin(), times.end());
    return times;
}

// "FREQ=WEEKLY;INTERVAL=2;BYDAY=MO,TH"
QString weeklyRule(const QList<int> &days, int everyWeeks)
{
    static const QStringList names{QStringLiteral("MO"), QStringLiteral("TU"), QStringLiteral("WE"), QStringLiteral("TH"),
                                   QStringLiteral("FR"), QStringLiteral("SA"), QStringLiteral("SU")};
    QStringList by;
    for (const int day : days) {
        by << names.value(day - 1);
    }
    const QString every = everyWeeks > 1 ? QStringLiteral(";INTERVAL=%1").arg(everyWeeks) : QString();
    return QStringLiteral("FREQ=WEEKLY%1;BYDAY=%2").arg(every, by.join(QLatin1Char(',')));
}

// The one plan of it, as HealthLog's own form sends it.
QJsonObject scheduleOf(const NewMedication &m)
{
    const QList<QTime> times = timesOf(m);
    QJsonArray clocks;
    for (const QTime &t : times) {
        clocks << clock(t);
    }
    // The older form of the times, still asked for: the first to the last, or an hour.
    const QTime end = times.size() > 1 ? times.constLast() : times.constFirst().addSecs(3600);
    QJsonObject out{{QStringLiteral("windowStart"), clocks.first()}, {QStringLiteral("windowEnd"), clock(end)}, {QStringLiteral("timesOfDay"), clocks}};

    const auto rule = QStringLiteral("rrule");
    switch (m.rhythm) {
    case Rhythm::Spaced:
        out.insert(QStringLiteral("rollingIntervalDays"), m.spacing);
        break;
    case Rhythm::Weekly: {
        QList<int> days = m.days;
        std::sort(days.begin(), days.end());
        out.insert(rule, weeklyRule(days, m.everyWeeks));
        QJsonArray old;
        for (const int day : std::as_const(days)) {
            old << day % 7; // Sunday is 0 there
        }
        out.insert(QStringLiteral("daysOfWeek"), old);
        out.insert(QStringLiteral("intervalWeeks"), std::min(m.everyWeeks, OldMostWeeks));
        break;
    }
    case Rhythm::Cyclic:
        out.insert(rule, QStringLiteral("FREQ=DAILY"));
        out.insert(QStringLiteral("scheduleType"), QStringLiteral("CYCLIC"));
        out.insert(QStringLiteral("cyclicOnWeeks"), m.weeksOn);
        out.insert(QStringLiteral("cyclicOffWeeks"), m.weeksOff);
        break;
    case Rhythm::Daily:
    case Rhythm::AsNeeded: // has no plan
        out.insert(rule, QStringLiteral("FREQ=DAILY"));
        break;
    }
    return out;
}

} // namespace

NewMedication::Fault NewMedication::fault() const
{
    if (name.isEmpty()) {
        return Fault::NameMissing;
    }
    if (dose.isEmpty()) {
        return Fault::DoseMissing;
    }
    if (rhythm == Rhythm::Weekly && days.isEmpty()) {
        return Fault::NoDay;
    }
    const QList<QTime> used = timesOf(*this);
    const bool timed = !used.isEmpty() && std::all_of(used.begin(), used.end(), [](const QTime &t) { return t.isValid(); });
    if (rhythm != Rhythm::AsNeeded && !timed) {
        return Fault::NoTime;
    }
    if (std::adjacent_find(used.begin(), used.end()) != used.end()) {
        return Fault::TimeTwice;
    }
    if (!firstDay.isValid()) {
        return Fault::FirstDayMissing;
    }
    if (lastDay.isValid() && lastDay < firstDay) {
        return Fault::EndsBeforeStart;
    }
    return Fault::None;
}

QJsonObject NewMedication::body() const
{
    QJsonObject out{{QStringLiteral("name"), name}, {QStringLiteral("dose"), dose}, {QStringLiteral("startsOn"), firstDay.toString(Qt::ISODate)}};
    if (lastDay.isValid()) {
        out.insert(QStringLiteral("endsOn"), lastDay.toString(Qt::ISODate));
    }
    if (rhythm == Rhythm::AsNeeded) {
        out.insert(QStringLiteral("asNeeded"), true);
    } else {
        out.insert(QStringLiteral("schedules"), QJsonArray{scheduleOf(*this)});
    }
    return out;
}

OutboxCall addMedicationCall(const NewMedication &medication)
{
    return {OutboxCall::Verb::Post, QStringLiteral("/api/medications"), medication.body(), OutboxCall::Known::ForADay};
}

} // namespace kladde
