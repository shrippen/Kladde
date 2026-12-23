#include "medications.h"

#include "errors.h"
#include "modules.h"
#include "moments.h"

#include <QLocale>

#include <algorithm>

using kladde::Module;

Medications::Medications(kladde::Session *session, kladde::Cache *cache, const Modules *modules, QObject *parent)
    : QObject(parent)
    , m_cache(cache)
    , m_modules(modules)
{
    using namespace std::chrono_literals;
    m_minute.setInterval(1min);
    connect(&m_minute, &QTimer::timeout, this, &Medications::changed);

    connect(modules, &Modules::changed, this, &Medications::changed);
    connect(modules, &Modules::turnedOn, this, &Medications::reload);
    // Nothing of the last user stays on screen.
    connect(session, &kladde::Session::generationChanged, this, [this] {
        ++m_request;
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

bool Medications::available() const
{
    return m_modules->isOn(Module::Medications);
}

bool Medications::known() const
{
    const QDateTime now = m_clock();
    const QList<kladde::Dose> today = kladde::dosesOfToday(doses(), now);
    const bool named = std::all_of(today.begin(), today.end(), [this](const kladde::Dose &d) { return find(d.medication) != nullptr; });
    return m_plan.covers(now.date()) && named;
}

QList<kladde::Dose> Medications::doses() const
{
    QList<kladde::Dose> out = m_plan.doses;
    // What is paused or over must not ask to be taken; of a spaced one the plan has only some.
    out.removeIf([this](const kladde::Dose &d) {
        const kladde::Medication *m = find(d.medication);
        return m && (!m->active || m->spaced);
    });
    return out;
}

const kladde::Medication *Medications::find(const QString &id) const
{
    const auto m = std::find_if(m_list.begin(), m_list.end(), [&id](const kladde::Medication &m) { return m.id == id; });
    return m == m_list.end() ? nullptr : &*m;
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
    ask(QStringLiteral("/api/medications"), [this](const QJsonValue &data) { m_list = kladde::parseMedications(data.toArray()); });
    ask(QStringLiteral("/api/medications/resolved-slots"), [this](const QJsonValue &data) { m_plan = kladde::parseDoses(data.toObject()); });
    ask(QStringLiteral("/api/medications/compliance"), [this](const QJsonValue &data) { m_adherence = kladde::parseAdherence(data.toArray()); });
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
            take(a.reply.data());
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

QVariantList Medications::today() const
{
    const QDateTime now = m_clock();
    const QLocale locale;
    QVariantList out;
    const QList<kladde::Dose> today = kladde::dosesOfToday(doses(), now);
    for (const kladde::Dose &d : today) {
        const kladde::Medication *m = find(d.medication);
        if (!m) {
            continue; // the list is still on its way
        }
        out << QVariantMap{
            {QStringLiteral("time"), locale.toString(d.at.toLocalTime().time(), QLocale::ShortFormat)},
            {QStringLiteral("day"), kladde::daysAgo(d.at, now) == 0 ? QString() : Moments::near(d.at, now)},
            {QStringLiteral("name"), m->name},
            {QStringLiteral("amount"), m->dose},
            {QStringLiteral("state"), int(kladde::stateAt(d, now))},
            {QStringLiteral("taken"), Moments::near(d.takenAt, now)},
            {QStringLiteral("late"), d.takenLate},
        };
    }
    return out;
}

QStringList Medications::outside() const
{
    const QList<kladde::Dose> all = doses();
    QStringList out;
    for (const kladde::Medication &m : m_list) {
        if (kladde::isOutside(m, all, m_clock())) {
            out << m.name;
        }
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
            {QStringLiteral("name"), m.name},
            {QStringLiteral("amount"), m.dose},
            {QStringLiteral("active"), m.active},
            {QStringLiteral("asNeeded"), m.asNeeded},
            {QStringLiteral("next"), Moments::near(kladde::nextDose(m, all, now), now)},
            {QStringLiteral("last"), Moments::near(m.lastTakenAt, now)},
            {QStringLiteral("week"), taken.week.value_or(None)},
            {QStringLiteral("month"), taken.month.value_or(None)},
            {QStringLiteral("days"), m.daysLeft.value_or(None)},
            {QStringLiteral("doses"), m.dosesLeft.value_or(None)},
            {QStringLiteral("low"), m.runsLow},
        };
    }
    return out;
}
