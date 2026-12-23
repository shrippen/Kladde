#include "dosecalendar.h"

#include "errors.h"
#include "moments.h"

#include <QLocale>

#include <algorithm>

using kladde::DoseState;
using kladde::PastDose;

namespace {

// How it stands only HealthLog knows.
PastDose unsure(const PastDose &dose, bool waits)
{
    return {dose.id, dose.at, dose.planned, DoseState::Unsure, {}, false, waits};
}

// A dose of its own from what the user said: planned, or as needed.
PastDose said(const EnteredDose &entered)
{
    const kladde::Intake &intake = entered.intake;
    const bool taken = intake.what == kladde::Intake::What::Taken;
    PastDose d;
    d.id = entered.id;
    d.planned = intake.slot.isValid();
    d.at = d.planned ? intake.slot : intake.at;
    d.state = taken ? DoseState::Taken : DoseState::Skipped;
    d.takenAt = taken ? intake.at : QDateTime();
    return d;
}

// The furthest before a dose that counts as it here; HealthLog names no window in the month.
constexpr qint64 AheadSeconds = 6 * 3600;

// Corrected to this time it can belong to the planned dose before it or the next one soon: which
// one, only HealthLog knows (LF-51). `loadedTo`: past it other doses may lie between.
void leaveUnsure(QList<PastDose> &doses, const QDateTime &time, const QDateTime &loadedTo, bool waits)
{
    PastDose *before = nullptr;
    for (PastDose &d : doses) {
        if (!d.planned) {
            continue;
        }
        if (d.at > time && time.secsTo(d.at) <= AheadSeconds) {
            d = unsure(d, waits);
        } else if (d.at <= time && (!before || d.at > before->at)) {
            before = &d;
        }
    }
    if (before && time < loadedTo) {
        *before = unsure(*before, waits);
    }
}

// What is said of a dose and HealthLog has not answered yet.
void apply(QList<PastDose> &doses, const EnteredDose &entered, bool waits)
{
    const QDateTime slot = entered.intake.slot;
    const bool isNew = entered.what == Entered::What::New;
    const auto dose = std::find_if(doses.begin(), doses.end(), [&](const PastDose &d) {
        return isNew ? d.planned && slot.isValid() && d.at == slot : !d.id.isEmpty() && d.id == entered.id;
    });
    PastDose now = said(entered);
    now.waits = waits;
    if (dose == doses.end()) {
        if (isNew) {
            doses << now;
        }
        return;
    }
    // One beside the plan is gone; of a planned one only HealthLog knows what it is then.
    if (entered.what == Entered::What::Deletion && !dose->planned) {
        doses.erase(dose);
        return;
    }
    if (entered.what == Entered::What::Deletion || entered.unsure()) {
        *dose = unsure(*dose, waits);
        return;
    }
    *dose = now;
}

// The worst first; -1: no mark.
int rank(const PastDose &dose)
{
    switch (dose.state) {
    case DoseState::Missed:
        return 0;
    case DoseState::Unsure:
        return 1;
    case DoseState::Skipped:
        return 3;
    case DoseState::Taken:
        return dose.late ? 2 : 4;
    default:
        return -1;
    }
}

} // namespace

DoseCalendar::DoseCalendar(kladde::Session *session, kladde::Cache *cache, kladde::Outbox *outbox, QObject *parent)
    : QObject(parent)
    , m_cache(cache)
    , m_pending(outbox)
{
    // Another user or none.
    connect(session, &kladde::Session::generationChanged, this, [this] {
        m_pending.clear();
        clear();
        m_medication.clear();
        Q_EMIT changed();
    });
    connect(outbox, &kladde::Outbox::changed, this, &DoseCalendar::changed);
    const auto reload = [this](const kladde::OutboxItem &item) {
        const auto dose = EnteredDose::fromJson(item.about);
        if (!m_medication.isEmpty() && dose && dose->intake.medication == m_medication) {
            fetch();
        }
    };
    connect(outbox, &kladde::Outbox::sent, this, [this, reload](const kladde::OutboxItem &item) {
        m_pending.sent(item);
        reload(item);
    });
    // HealthLog may have it all the same, from a try whose answer was lost.
    connect(outbox, &kladde::Outbox::refused, this, reload);
    connect(outbox, &kladde::Outbox::discarded, this, reload);
}

void DoseCalendar::clear()
{
    ++m_request;
    m_doses.clear();
    m_asked = 0;
    m_keptAt = {};
    m_loading = false;
    m_error.clear();
}

void DoseCalendar::open(const QString &medication)
{
    m_medication = medication;
    const QDate today = m_clock().date();
    show({today.year(), today.month(), 1});
}

void DoseCalendar::show(const QDate &first)
{
    clear();
    m_first = first;
    m_day = today();
    fetch();
}

void DoseCalendar::choose(int day)
{
    m_day = day;
    Q_EMIT changed();
}

void DoseCalendar::previous()
{
    show(m_first.addMonths(-1));
}

void DoseCalendar::next()
{
    if (hasNext()) {
        show(m_first.addMonths(1));
    }
}

bool DoseCalendar::hasNext() const
{
    return m_first.isValid() && m_first.addMonths(1) <= m_clock().date();
}

int DoseCalendar::today() const
{
    const QDate today = m_clock().date();
    return today.year() == m_first.year() && today.month() == m_first.month() ? today.day() : 0;
}

QString DoseCalendar::title() const
{
    return QLocale().standaloneMonthName(m_first.month()) + QLatin1Char(' ') + QString::number(m_first.year());
}

void DoseCalendar::fetch()
{
    m_loading = true;
    Q_EMIT changed();
    m_cache->get(kladde::doseHistoryPath(m_medication, m_first), [this, request = ++m_request](const kladde::Cache::Answer &answer) {
        if (request == m_request) {
            take(answer);
        }
    });
}

void DoseCalendar::take(const kladde::Cache::Answer &answer)
{
    const bool kept = answer.keptAt.isValid();
    if (!kept) {
        m_loading = false;
    }
    if (!answer.reply.ok()) {
        m_error = Errors::describe(answer.reply);
        Q_EMIT changed();
        return;
    }
    m_doses = kladde::parseDoseHistory(answer.reply.data().toObject());
    m_asked = answer.asked;
    m_keptAt = answer.keptAt;
    m_error.clear();
    Q_EMIT changed();
}

QString DoseCalendar::error() const
{
    return m_error.isEmpty() || !m_keptAt.isValid() ? m_error : Errors::describeKept(m_error, m_keptAt);
}

// Those of this month: HealthLog adds one taken ahead of a slot after it.
QList<PastDose> DoseCalendar::current() const
{
    QList<PastDose> out = m_doses;
    const QList<Pending::Dose> pending = m_pending.doses(m_asked);
    for (const Pending::Dose &p : pending) {
        if (p.entered.intake.medication == m_medication) {
            const bool waits = p.state == Pending::State::Waits;
            apply(out, p.entered, waits);
            if (p.entered.unsure()) {
                leaveUnsure(out, p.entered.intake.at, m_first.addMonths(1).startOfDay(), waits);
            }
        }
    }
    out.removeIf([this](const PastDose &d) { return d.day().year() != m_first.year() || d.day().month() != m_first.month(); });
    std::stable_sort(out.begin(), out.end(), [](const PastDose &a, const PastDose &b) { return a.at < b.at; });
    return out;
}

QVariantMap DoseCalendar::marks() const
{
    QMap<int, QMap<int, int>> byDay; // day, rank, state
    const QList<PastDose> doses = current();
    for (const PastDose &d : doses) {
        if (const int place = rank(d); place >= 0) {
            byDay[d.day().day()].insert(place, int(d.late ? DoseState::Overdue : d.state));
        }
    }

    QVariantMap out;
    for (auto it = byDay.cbegin(); it != byDay.cend(); ++it) {
        QVariantList states;
        for (const int state : it.value()) {
            states << state;
        }
        out.insert(QString::number(it.key()), states);
    }
    return out;
}

QVariantList DoseCalendar::rows() const
{
    QVariantList out;
    const QDateTime now = m_clock();
    const QList<PastDose> doses = current();
    for (const PastDose &d : doses) {
        if (d.day().day() != m_day) {
            continue;
        }
        out << QVariantMap{
            {QStringLiteral("time"), QLocale().toString(d.at.toLocalTime().time(), QLocale::ShortFormat)},
            {QStringLiteral("planned"), d.planned},
            {QStringLiteral("state"), int(d.state)},
            {QStringLiteral("taken"), Moments::full(d.takenAt, now)},
            {QStringLiteral("late"), d.late},
            {QStringLiteral("open"), d.state == DoseState::Upcoming && d.at <= now},
            {QStringLiteral("waits"), d.waits},
        };
    }
    return out;
}
