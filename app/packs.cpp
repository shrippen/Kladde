#include "packs.h"

#include "entry.h"
#include "errors.h"

#include <QLocale>

#include <algorithm>
#include <cmath>

using kladde::Pack;
using kladde::PackChange;

namespace {

QString shown(const std::optional<double> &units)
{
    return units ? kladde::unitsText(*units) : QString();
}

// NaN: no number.
double typed(const QString &units)
{
    const auto key = QStringLiteral("units");
    return Entry::numbers({{key, units}}).value(key, std::nan(""));
}

// The medication whose supply an entry of the queue changes: a dose is taken off it too.
QString medicationOf(const kladde::OutboxItem &item)
{
    if (const auto pack = EnteredPack::fromJson(item.about)) {
        return pack->change.medication;
    }
    const auto dose = EnteredDose::fromJson(item.about);
    return dose ? dose->intake.medication : QString();
}

} // namespace

Packs::Packs(kladde::Session *session, kladde::Cache *cache, kladde::Outbox *outbox, QObject *parent)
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
    connect(outbox, &kladde::Outbox::changed, this, &Packs::changed);
    const auto reload = [this](const kladde::OutboxItem &item) {
        if (!m_medication.isEmpty() && medicationOf(item) == m_medication) {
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

void Packs::clear()
{
    ++m_request;
    m_packs.clear();
    m_known = false;
    m_asked = 0;
    m_keptAt = {};
    m_loading = false;
    m_error.clear();
}

void Packs::open(const QString &medication, const QString &name)
{
    clear();
    m_medication = medication;
    m_name = name;
    Q_EMIT opened();
    fetch();
}

void Packs::fetch()
{
    m_loading = true;
    Q_EMIT changed();
    m_cache->get(kladde::packsPath(m_medication), [this, request = ++m_request](const kladde::Cache::Answer &answer) {
        if (request == m_request) {
            take(answer);
        }
    });
}

void Packs::take(const kladde::Cache::Answer &answer)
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
    m_packs = kladde::parsePacks(answer.reply.data().toObject());
    m_known = true;
    m_asked = answer.asked;
    m_keptAt = answer.keptAt;
    m_error.clear();
    Q_EMIT changed();
}

QString Packs::error() const
{
    return m_error.isEmpty() || !m_keptAt.isValid() ? m_error : Errors::describeKept(m_error, m_keptAt);
}

QList<Pack> Packs::current() const
{
    QList<Pack> out = m_packs;
    const QList<Pending::Pack> pending = m_pending.packs(m_asked);
    for (const Pending::Pack &p : pending) {
        if (p.entered.change.medication == m_medication) {
            out = kladde::withPackChange(out, p.entered.change, p.state == Pending::State::Waits);
        }
    }
    return out;
}

QVariantList Packs::rows() const
{
    QVariantList out;
    const QList<Pack> all = current();
    for (const Pack &p : all) {
        out << QVariantMap{
            {QStringLiteral("id"), p.id},
            {QStringLiteral("kind"), int(p.kind)},
            {QStringLiteral("state"), int(p.state)},
            {QStringLiteral("left"), shown(p.left)},
            {QStringLiteral("size"), shown(p.size)},
            {QStringLiteral("until"), p.until.isValid() ? QLocale().toString(p.until, QLocale::ShortFormat) : QString()},
            {QStringLiteral("over"), p.isOver(m_clock().date())},
            {QStringLiteral("waits"), p.waits},
        };
    }
    return out;
}

QString Packs::left() const
{
    return m_known ? shown(kladde::unitsLeft(current())) : QString();
}

std::optional<Pack> Packs::find(const QString &id) const
{
    const QList<Pack> all = current();
    const auto it = std::find_if(all.begin(), all.end(), [&id](const Pack &p) { return !id.isEmpty() && p.id == id; });
    return it == all.end() ? std::nullopt : std::optional(*it);
}

QString Packs::faultOf(const PackChange &change, const std::optional<double> &size) const
{
    if (std::isnan(change.units)) {
        return tr("This is not a number.");
    }
    switch (change.fault(size)) {
    case PackChange::Fault::Count:
        return change.what == PackChange::What::New ? tr("A new pack holds at least 1.") : tr("Less than none is not possible.");
    case PackChange::Fault::TooMany:
        return size ? tr("The pack holds %1. Add another one for more.").arg(shown(size)) : tr("HealthLog takes at most 1000 in one pack.");
    case PackChange::Fault::None:
        break;
    }
    return {};
}

QString Packs::addFault(const QString &units) const
{
    return faultOf({m_medication, PackChange::What::New, {}, {}, typed(units), {}}, {});
}

bool Packs::add(kladde::PackKind kind, const QString &units, const QVariant &until)
{
    if (m_medication.isEmpty() || !addFault(units).isEmpty()) {
        return false;
    }
    queue({m_medication, PackChange::What::New, {}, kind, typed(units), until.toDateTime().toLocalTime().date()});
    return true;
}

QString Packs::countFault(const QString &id, const QString &units) const
{
    const std::optional<Pack> pack = find(id);
    if (!pack) {
        return tr("This pack is no longer in HealthLog.");
    }
    return faultOf({m_medication, PackChange::What::Count, id, {}, typed(units), {}}, pack->size);
}

bool Packs::count(const QString &id, const QString &units)
{
    if (!countFault(id, units).isEmpty()) {
        return false;
    }
    queue({m_medication, PackChange::What::Count, id, {}, typed(units), {}});
    return true;
}

bool Packs::remove(const QString &id)
{
    if (!find(id)) {
        return false;
    }
    queue({m_medication, PackChange::What::Deletion, id, {}, 0, {}});
    return true;
}

void Packs::queue(const PackChange &change)
{
    // An earlier count of the same pack says nothing any more.
    const bool counted = change.what == PackChange::What::Count;
    const QList<kladde::OutboxItem> items = m_outbox->items();
    for (const kladde::OutboxItem &item : items) {
        const auto earlier = EnteredPack::fromJson(item.about);
        if (counted && earlier && item.ours && earlier->change.what == PackChange::What::Count && earlier->change.pack == change.pack) {
            m_outbox->discard(item.id);
        }
    }
    m_outbox->add({kladde::packCall(change)}, EnteredPack{change, m_name, m_clock()}.toJson());
}
