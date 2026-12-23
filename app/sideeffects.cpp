#include "sideeffects.h"

#include "errors.h"
#include "moments.h"
#include "symptoms.h"

#include <algorithm>

using kladde::SideEffect;
using kladde::SideEffectChange;

namespace {

constexpr int AtOnce = 200; // the most HealthLog gives

} // namespace

SideEffects::SideEffects(kladde::Session *session, kladde::Cache *cache, kladde::Outbox *outbox, QObject *parent)
    : QObject(parent)
    , m_cache(cache)
    , m_outbox(outbox)
    , m_pending(outbox)
{
    // Another user or none.
    connect(session, &kladde::Session::generationChanged, this, [this] {
        m_pending.clear();
        clear();
        m_medication.clear();
        Q_EMIT changed();
    });
    connect(outbox, &kladde::Outbox::changed, this, &SideEffects::changed);
    const auto reload = [this](const kladde::OutboxItem &item) {
        const auto entered = EnteredSideEffect::fromJson(item.about);
        if (!m_medication.isEmpty() && entered && entered->change.medication == m_medication) {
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

void SideEffects::clear()
{
    ++m_request;
    m_effects.clear();
    m_more = false;
    m_asked = 0;
    m_keptAt = {};
    m_loading = false;
    m_error.clear();
}

void SideEffects::open(const QString &medication, const QString &name)
{
    clear();
    m_medication = medication;
    m_name = name;
    Q_EMIT opened();
    fetch();
}

void SideEffects::fetch()
{
    m_loading = true;
    Q_EMIT changed();
    m_cache->get(kladde::sideEffectsPath(m_medication) + QStringLiteral("?limit=%1").arg(AtOnce), [this, request = ++m_request](const kladde::Cache::Answer &answer) {
        if (request == m_request) {
            take(answer);
        }
    });
}

void SideEffects::take(const kladde::Cache::Answer &answer)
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
    m_effects = kladde::parseSideEffects(answer.reply.data().toObject());
    m_more = answer.reply.root[QLatin1String("meta")][QLatin1String("truncated")].toBool();
    m_asked = answer.asked;
    m_keptAt = answer.keptAt;
    m_error.clear();
    Q_EMIT changed();
}

QString SideEffects::error() const
{
    return m_error.isEmpty() || !m_keptAt.isValid() ? m_error : Errors::describeKept(m_error, m_keptAt);
}

QList<SideEffect> SideEffects::current() const
{
    QList<SideEffect> out = m_effects;
    const QList<Pending::SideEffect> pending = m_pending.sideEffects(m_asked);
    for (const Pending::SideEffect &p : pending) {
        if (p.entered.change.medication == m_medication) {
            out = kladde::withSideEffectChange(out, p.entered.change, p.state == Pending::State::Waits);
        }
    }
    return out;
}

QVariantList SideEffects::rows() const
{
    QVariantList out;
    const QDateTime now = m_clock();
    const QList<SideEffect> all = current();
    for (const SideEffect &e : all) {
        out << QVariantMap{
            {QStringLiteral("id"), e.id},
            {QStringLiteral("symptom"), Symptoms::word(e.symptom)},
            {QStringLiteral("severity"), Symptoms::severity(e.severity)},
            {QStringLiteral("when"), Moments::full(e.at, now)},
            {QStringLiteral("note"), e.note},
            {QStringLiteral("waits"), e.waits},
        };
    }
    return out;
}

QVariantList SideEffects::symptoms()
{
    QVariantList out;
    const QList<kladde::Symptom> all = kladde::symptoms();
    for (const kladde::Symptom s : all) {
        out << QVariantMap{{QStringLiteral("value"), int(s)}, {QStringLiteral("text"), Symptoms::word(s)}};
    }
    return out;
}

QStringList SideEffects::severities()
{
    QStringList out;
    for (int level = 0; level <= kladde::MostSevere; ++level) {
        out << Symptoms::severity(level);
    }
    return out;
}

QString SideEffects::fault(kladde::Symptom symptom, int severity, const QDateTime &at, const QString &note) const
{
    switch (SideEffectChange{m_medication, SideEffectChange::What::New, {{}, symptom, severity, at, note.trimmed()}}.fault()) {
    case SideEffectChange::Fault::Symptom:
        return tr("Choose what you noticed.");
    case SideEffectChange::Fault::Severity:
        return tr("Choose how strong it was.");
    case SideEffectChange::Fault::Note:
        return tr("HealthLog takes at most %1 characters as a note.").arg(longestNote());
    case SideEffectChange::Fault::None:
        break;
    }
    return at.isValid() && at <= m_clock() ? QString() : tr("This time has not come yet.");
}

bool SideEffects::add(kladde::Symptom symptom, int severity, const QDateTime &at, const QString &note)
{
    if (m_medication.isEmpty() || !fault(symptom, severity, at, note).isEmpty()) {
        return false;
    }
    queue({m_medication, SideEffectChange::What::New, {{}, symptom, severity, at, note.trimmed()}});
    return true;
}

bool SideEffects::remove(const QString &id)
{
    const QList<SideEffect> all = current();
    const auto it = std::find_if(all.begin(), all.end(), [&id](const SideEffect &e) { return !id.isEmpty() && e.id == id; });
    if (it == all.end()) {
        return false;
    }
    queue({m_medication, SideEffectChange::What::Deletion, *it});
    return true;
}

void SideEffects::queue(const SideEffectChange &change)
{
    m_outbox->add({kladde::sideEffectCall(change)}, EnteredSideEffect{change, m_name}.toJson());
}
