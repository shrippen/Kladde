#include "medications.h"

#include "errors.h"
#include "modules.h"
#include "moments.h"

#include <QLocale>
#include <QUuid>

#include <algorithm>

using kladde::DoseState;
using kladde::Intake;
using kladde::Module;

Medications::Medications(kladde::Session *session, kladde::Cache *cache, const Modules *modules, kladde::Outbox *outbox, QObject *parent)
    : QObject(parent)
    , m_cache(cache)
    , m_modules(modules)
    , m_outbox(outbox)
    , m_pending(outbox)
{
    using namespace std::chrono_literals;
    m_minute.setInterval(1min);
    connect(&m_minute, &QTimer::timeout, this, &Medications::tick);

    connect(modules, &Modules::changed, this, &Medications::changed);
    connect(modules, &Modules::turnedOn, this, &Medications::reload);
    connect(outbox, &kladde::Outbox::changed, this, &Medications::changed);
    connect(outbox, &kladde::Outbox::sent, this, [this](const kladde::OutboxItem &item) {
        if (EnteredDose::fromJson(item.about)) {
            m_pending.sent(item);
            reload();
        }
    });
    // Nothing of the last user stays on screen.
    connect(session, &kladde::Session::generationChanged, this, [this] {
        ++m_request;
        m_pending.clear();
        m_list.clear();
        m_plan = {};
        m_adherence.clear();
        m_loadedAt = {};
        m_error.clear();
        m_open = 0;
        m_minute.stop();
        Q_EMIT changed();
    });
    connect(session, &kladde::Session::opened, this, &Medications::reload);
}

// Only what reads differently now is told: a page redraws its rows with every change.
void Medications::tick()
{
    const QVariantList now{today(), list(), known()};
    if (now != m_lastTick) {
        m_lastTick = now;
        Q_EMIT changed();
    }
}

bool Medications::available() const
{
    return m_modules->isOn(Module::Medications);
}

bool Medications::known() const
{
    return m_plan.covers(m_clock().date());
}

void Medications::reload()
{
    if (!available()) {
        return;
    }
    ++m_request;
    m_open = 0;
    m_error.clear();
    m_loadedAt = {};
    ask(QStringLiteral("/api/medications"), [this](const kladde::Cache::Answer &a) {
        m_list = kladde::parseMedications(a.reply.data().toArray());
        m_listAsked = a.asked;
    });
    ask(QStringLiteral("/api/medications/resolved-slots"), [this](const kladde::Cache::Answer &a) {
        m_plan = kladde::parseDoses(a.reply.data().toObject());
        m_dosesAsked = a.asked;
    });
    ask(QStringLiteral("/api/medications/compliance"), [this](const kladde::Cache::Answer &a) {
        m_adherence = kladde::parseAdherence(a.reply.data().toArray());
    });
    m_minute.start();
    Q_EMIT changed();
}

void Medications::ask(const QString &path, const Take &take)
{
    ++m_open;
    m_cache->get(path, [this, take, request = m_request](const kladde::Cache::Answer &a) {
        if (request != m_request) {
            return;
        }
        const bool kept = a.keptAt.isValid();
        if (kept) {
            m_loadedAt = m_loadedAt.isValid() ? std::min(m_loadedAt, a.keptAt) : a.keptAt;
        } else {
            --m_open;
        }
        if (a.reply.ok()) {
            take(a);
        } else {
            m_error = Errors::describe(a.reply);
        }
        Q_EMIT changed();
    });
}

QString Medications::error() const
{
    return m_error.isEmpty() || !m_loadedAt.isValid() ? m_error : Errors::describeKept(m_error, m_loadedAt);
}

void Medications::take(const QString &id, const QString &slot)
{
    record(id, slot, Intake::What::Taken, m_clock());
}

void Medications::takeAt(const QString &id, const QString &slot, int hour, int minute)
{
    record(id, slot, Intake::What::Taken, kladde::lastTimeAt(QTime(hour, minute), m_clock()));
}

void Medications::skip(const QString &id, const QString &slot)
{
    record(id, slot, Intake::What::Skipped, m_clock());
}

void Medications::record(const QString &id, const QString &slot, Intake::What what, const QDateTime &at)
{
    const auto m = std::find_if(m_list.begin(), m_list.end(), [&id](const kladde::Medication &m) { return m.id == id; });
    if (m == m_list.end() || !at.isValid()) {
        return;
    }
    Intake intake{id, {}, {}, at, what};
    if (!slot.isEmpty()) {
        const QList<kladde::Dose> all = doses();
        const auto d = std::find_if(all.begin(), all.end(), [&](const kladde::Dose &d) { return d.medication == id && kladde::utc(d.at) == slot; });
        // Tapped twice, or taken elsewhere in between.
        if (d == all.end() || !kladde::canRecord(*d, m_clock())) {
            return;
        }
        intake.slot = d->at;
        intake.dueAt = d->dueAt;
    }
    const QString key = QUuid::createUuid().toString(QUuid::WithoutBraces);
    m_outbox->add({kladde::intakeCall(intake, key)}, EnteredDose{intake, (m->name + QLatin1Char(' ') + m->dose).trimmed()}.toJson());
}

QList<kladde::Dose> Medications::doses() const
{
    QList<kladde::Dose> out;
    const QList<Pending::Dose> pending = m_pending.doses(m_dosesAsked);
    for (kladde::Dose d : m_plan.doses) {
        for (const Pending::Dose &p : pending) {
            const Intake &intake = p.entered.intake;
            if (intake.medication != d.medication || intake.slot != d.at) {
                continue;
            }
            const bool taken = intake.what == Intake::What::Taken;
            d.state = taken ? DoseState::Taken : DoseState::Skipped;
            d.takenAt = taken ? intake.at : QDateTime();
            d.takenLate = taken && d.overdueSince.isValid() && intake.at > d.overdueSince;
            d.waits = p.state == Pending::State::Waits;
        }
        out << d;
    }
    return out;
}

QDateTime Medications::lastOf(const kladde::Medication &medication) const
{
    QDateTime last = medication.lastTakenAt;
    const QList<Pending::Dose> pending = m_pending.doses(m_listAsked);
    for (const Pending::Dose &p : pending) {
        const Intake &intake = p.entered.intake;
        if (intake.medication == medication.id && intake.what == Intake::What::Taken && (!last.isValid() || intake.at > last)) {
            last = intake.at;
        }
    }
    return last;
}

QVariantList Medications::today() const
{
    const QDateTime now = m_clock();
    const QLocale locale;
    QVariantList out;
    const QList<kladde::Dose> all = doses();
    for (const kladde::Dose &d : all) {
        if (!kladde::standsToday(d, now)) {
            continue;
        }
        const auto m = std::find_if(m_list.begin(), m_list.end(), [&d](const kladde::Medication &m) { return m.id == d.medication; });
        if (m == m_list.end()) {
            continue; // the list is still on its way
        }
        out << QVariantMap{
            {QStringLiteral("id"), d.medication},
            {QStringLiteral("slot"), kladde::utc(d.at)},
            {QStringLiteral("time"), locale.toString(d.at.toLocalTime().time(), QLocale::ShortFormat)},
            {QStringLiteral("day"), kladde::daysAgo(d.at, now) == 0 ? QString() : Moments::near(d.at, now)},
            {QStringLiteral("name"), m->name},
            {QStringLiteral("amount"), m->dose},
            {QStringLiteral("state"), int(kladde::stateAt(d, now))},
            {QStringLiteral("taken"), Moments::near(d.takenAt, now)},
            {QStringLiteral("late"), d.takenLate},
            {QStringLiteral("waits"), d.waits},
            {QStringLiteral("open"), kladde::canRecord(d, now)},
        };
    }
    return out;
}

QVariantList Medications::list() const
{
    constexpr int None = -1;
    const QDateTime now = m_clock();
    const QList<kladde::Dose> all = doses();
    QVariantList out;
    for (const kladde::Medication &m : m_list) {
        const kladde::Adherence taken = m_adherence.value(m.id);
        out << QVariantMap{
            {QStringLiteral("id"), m.id},
            {QStringLiteral("name"), m.name},
            {QStringLiteral("amount"), m.dose},
            {QStringLiteral("active"), m.active},
            {QStringLiteral("asNeeded"), m.asNeeded},
            {QStringLiteral("takable"), m.asNeeded && m.takesIntake},
            {QStringLiteral("next"), Moments::near(kladde::nextDose(m, all, now), now)},
            {QStringLiteral("last"), Moments::near(lastOf(m), now)},
            {QStringLiteral("week"), taken.week.value_or(None)},
            {QStringLiteral("month"), taken.month.value_or(None)},
            {QStringLiteral("days"), m.daysLeft.value_or(None)},
            {QStringLiteral("doses"), m.dosesLeft.value_or(None)},
            {QStringLiteral("low"), m.runsLow},
        };
    }
    return out;
}
