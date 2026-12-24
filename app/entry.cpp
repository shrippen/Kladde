#include "entry.h"

#include "api.h"
#include "errors.h"
#include "modules.h"
#include "pending.h"
#include "readings.h"
#include "symptoms.h"

#include <QJsonArray>
#include <QLocale>

#include <algorithm>

using kladde::EntryKind;
using kladde::OutboxItem;
using Known = kladde::OutboxCall::Known;
using Undo = kladde::OutboxCall::Undo;
using Verb = kladde::OutboxCall::Verb;

namespace {

const auto RecentKey = QStringLiteral("entry/recent");
const auto KindsKey = QStringLiteral("kinds");
constexpr int HttpNotFound = 404;
constexpr int HttpUnprocessable = 422;
constexpr int HttpConflict = 409;

Entry::State shown(OutboxItem::State state)
{
    switch (state) {
    case OutboxItem::State::Sending:
        return Entry::Sending;
    case OutboxItem::State::Refused:
        return Entry::Refused;
    case OutboxItem::State::Foreign:
        return Entry::Foreign;
    case OutboxItem::State::Unassigned:
        return Entry::Unassigned;
    case OutboxItem::State::Unsure:
        return Entry::Unsure;
    case OutboxItem::State::Old:
        return Entry::Old;
    case OutboxItem::State::Waiting:
        break;
    }
    return Entry::Waiting;
}

QString problem(const Entered &entered, const OutboxItem &item)
{
    if (entered.what != Entered::What::New && item.problemStatus == HttpNotFound) {
        return Entry::tr("The entry is no longer in HealthLog.");
    }
    // One taken back is not to be entered at another minute.
    if (item.takingBack && item.problemStatus == HttpConflict) {
        return Entry::tr("It already has an entry for this time, maybe this very one.");
    }
    return Errors::describe(item.problemStatus, item.problem);
}

QString problem(const EnteredDose &dose, const OutboxItem &item)
{
    // Its first try may have moved the dose to another entry there.
    if (dose.what == Entered::What::Change && item.problemStatus == HttpNotFound && item.uncertain) {
        return Entry::tr("HealthLog may have it already: look at the recorded doses, then discard this.");
    }
    if (dose.what != Entered::What::New && item.problemStatus == HttpNotFound) {
        return Entry::tr("The entry is no longer in HealthLog.");
    }
    if (item.problemStatus == HttpNotFound) {
        return Entry::tr("The medication is no longer in HealthLog.");
    }
    return Errors::describe(item.problemStatus, item.problem);
}

QString problem(const OutboxItem &item)
{
    return item.problemStatus == HttpNotFound ? Entry::tr("The medication is no longer in HealthLog.") : Errors::describe(item.problemStatus, item.problem);
}

QString problem(const EnteredPack &pack, const OutboxItem &item)
{
    if (pack.change.what != kladde::PackChange::What::New && item.problemStatus == HttpNotFound) {
        return Entry::tr("The pack is no longer in HealthLog.");
    }
    return problem(item);
}

QString wordsOf(const kladde::PackChange &change)
{
    const QString units = kladde::unitsText(change.units);
    switch (change.what) {
    case kladde::PackChange::What::New:
        return Entry::tr("new pack of %1").arg(units);
    case kladde::PackChange::What::Count:
        return Entry::tr("%1 left in the pack").arg(units);
    case kladde::PackChange::What::Deletion:
        break;
    }
    return Entry::tr("delete a pack");
}

// "Nausea, mild"
QString wordsOf(const kladde::SideEffectChange &change)
{
    const QString word = Symptoms::word(change.effect.symptom);
    if (change.what == kladde::SideEffectChange::What::Deletion) {
        return Entry::tr("delete the side effect: %1").arg(word);
    }
    return Entry::tr("side effect: %1, %2").arg(word, Symptoms::severity(change.effect.severity));
}

// "later: 06.03.2001"
QString wordsOf(const kladde::ReminderChange &change)
{
    switch (change.what) {
    case kladde::ReminderChange::What::Done:
        return Entry::tr("done");
    case kladde::ReminderChange::What::Skipped:
        return Entry::tr("skipped");
    case kladde::ReminderChange::What::Later:
        break;
    }
    return Entry::tr("later: %1").arg(QLocale().toString(change.until, QLocale::ShortFormat));
}

// "new name: Ramipril, paused"
QString wordsOf(const kladde::MedicationChange &change)
{
    QStringList out;
    if (change.name) {
        out << Entry::tr("new name: %1").arg(*change.name);
    }
    if (change.dose) {
        out << Entry::tr("new dose: %1").arg(*change.dose);
    }
    if (change.run) {
        out << (*change.run == kladde::MedicationChange::Run::Paused ? Entry::tr("pause") : Entry::tr("resume"));
    }
    if (change.lastDay) {
        out << (change.lastDay->isValid() ? Entry::tr("last day: %1").arg(QLocale().toString(*change.lastDay, QLocale::ShortFormat)) : Entry::tr("no last day"));
    }
    if (change.plan) {
        out << Entry::tr("new plan");
    }
    return out.join(QStringLiteral(", "));
}

// What a row says of a reminder or of a change to a medication, its supply or its side effects; empty: the item is something else.
QVariantMap changeOf(const OutboxItem &item)
{
    const auto row = [](const QString &medication, const QString &change, const QDateTime &at, const QString &note) {
        return QVariantMap{{QStringLiteral("medication"), medication}, {QStringLiteral("change"), change}, {QStringLiteral("at"), at}, {QStringLiteral("note"), note}};
    };
    if (const auto pack = EnteredPack::fromJson(item.about)) {
        return row(pack->name, wordsOf(pack->change), pack->at, problem(*pack, item));
    }
    if (const auto effect = EnteredSideEffect::fromJson(item.about)) {
        return row(effect->name, wordsOf(effect->change), effect->change.effect.at, problem(item));
    }
    if (const auto reminder = EnteredReminder::fromJson(item.about)) {
        QString note = Errors::describe(item.problemStatus, item.problem);
        if (item.problemStatus == HttpNotFound) {
            note = Entry::tr("The reminder is no longer in HealthLog.");
        } else if (item.problemStatus == HttpUnprocessable && reminder->change.what == kladde::ReminderChange::What::Later) {
            note = Entry::tr("That day is here already.");
        }
        QVariantMap out = row(reminder->name, wordsOf(reminder->change), reminder->at, note);
        out.insert(QStringLiteral("reminder"), true);
        return out;
    }
    if (const auto medication = EnteredMedication::fromJson(item.about)) {
        const QString change = medication->isNew() ? Entry::tr("new, %1").arg(medication->change.dose.value_or(QString())) : wordsOf(medication->change);
        return row(medication->name, change, medication->at, problem(item));
    }
    return {};
}

} // namespace

QHash<QString, double> Entry::numbers(const QVariantMap &values)
{
    QHash<QString, double> out;
    for (auto it = values.begin(); it != values.end(); ++it) {
        bool ok = false;
        // Typed text with either decimal mark (72,4 or 72.4).
        const double v = it.value().toString().trimmed().replace(QLatin1Char(','), QLatin1Char('.')).toDouble(&ok);
        if (ok)
            out.insert(it.key(), v);
    }
    return out;
}

Entry::Entry(kladde::Outbox *outbox, const Modules *modules, const AccountUnits *units, kladde::Cache *cache, QObject *parent)
    : QObject(parent)
    , m_outbox(outbox)
    , m_modules(modules)
    , m_units(units)
    , m_cache(cache)
{
    connect(modules, &Modules::changed, this, &Entry::kindsChanged);
    connect(cache, &kladde::Cache::replaced, this, &Entry::recall);
    recall();
    connect(outbox, &kladde::Outbox::changed, this, &Entry::openChanged);
    connect(units, &AccountUnits::changed, this, [this] {
        Q_EMIT unitsChanged();
        Q_EMIT openChanged();
    });
}

QVariantList Entry::open() const
{
    QVariantList out;
    const QList<OutboxItem> items = m_outbox->items();
    for (const OutboxItem &item : items) {
        QVariantMap row{
            {QStringLiteral("id"), QString::fromLatin1(item.id)},
            {QStringLiteral("state"), int(shown(item.state))},
            {QStringLiteral("certain"), !item.uncertain},
            {QStringLiteral("takingBack"), item.takingBack},
            {QStringLiteral("undoneThere"), item.undoneThere()},
        };
        if (const auto dose = EnteredDose::fromJson(item.about)) {
            row.insert(QStringLiteral("dose"), dose->name);
            row.insert(QStringLiteral("what"), int(dose->what));
            row.insert(QStringLiteral("skipped"), dose->intake.what == kladde::Intake::What::Skipped);
            row.insert(QStringLiteral("at"), dose->intake.at);
            row.insert(QStringLiteral("note"), problem(*dose, item));
        } else if (const QVariantMap change = changeOf(item); !change.isEmpty()) {
            row.insert(change);
        } else if (const auto entered = Entered::fromJson(item.about)) {
            row.insert(QStringLiteral("kind"), int(entered->kind));
            row.insert(QStringLiteral("what"), int(entered->what));
            row.insert(QStringLiteral("value"), kladde::entryText(entered->kind, kladde::shownValues(entered->kind, entered->values, m_units->current())));
            row.insert(QStringLiteral("at"), entered->at);
            row.insert(QStringLiteral("note"), problem(*entered, item));
        }
        out << row;
    }
    return out;
}

int Entry::count(QList<State> states) const
{
    const QList<OutboxItem> items = m_outbox->items();
    return int(std::count_if(items.begin(), items.end(), [&](const OutboxItem &i) { return states.contains(shown(i.state)); }));
}

int Entry::waiting() const
{
    return count({Waiting});
}

int Entry::refused() const
{
    return count({Refused});
}

int Entry::undecided() const
{
    return count({Foreign, Unassigned, Unsure, Old});
}

QString Entry::warning() const
{
    // What would be lost stands first and is never hidden by the rest.
    QStringList out;
    if (!m_outbox->kept() && !m_outbox->items().isEmpty()) {
        out << tr("What waits here is lost when Kladde closes: the system keychain or the storage did not answer, or Kladde runs twice.");
    }
    if (m_outbox->lost()) {
        out << tr("Entries of an earlier start cannot be read: the system keychain has no key for them. Kladde tries again at every start.");
    }
    if (m_outbox->locked() && m_outbox->silent()) {
        out << tr("Entries of an earlier start wait here, but the system keychain does not give their key right now. Kladde keeps asking.");
    }
    return out.join(QLatin1Char(' '));
}

QList<kladde::EntryKind> Entry::kinds() const
{
    QList<kladde::EntryKind> out = kladde::entryKinds();
    out.removeIf([this](kladde::EntryKind kind) { return !m_modules->shows(kind); });
    std::stable_sort(out.begin(), out.end(), [this](kladde::EntryKind a, kladde::EntryKind b) { return rank(a) < rank(b); });
    return out;
}

QVariantMap Entry::units() const
{
    QVariantMap out;
    const QList<EntryKind> all = kladde::entryKinds();
    for (EntryKind kind : all) {
        out.insert(QString::number(int(kind)), kladde::scaleOf(kladde::unitOf(kind), m_units->current()).unit);
    }
    return out;
}

QHash<QString, double> Entry::stored(EntryKind kind, const QVariantMap &values) const
{
    return kladde::storedValues(kind, numbers(values), m_units->current());
}

QStringList Entry::typedFields(EntryKind kind) const
{
    QStringList out;
    const QList<kladde::EntryField> fields = kladde::entryFields(kind);
    for (const kladde::EntryField &f : fields) {
        if (!f.chosen) {
            out << f.name;
        }
    }
    return out;
}

QStringList Entry::invalidFields(kladde::EntryKind kind, const QVariantMap &values) const
{
    return kladde::validateEntry(kind, stored(kind, values));
}

QString Entry::range(kladde::EntryKind kind, const QString &field) const
{
    const QLocale locale;
    for (const kladde::EntryField &f : kladde::entryFields(kind)) {
        if (f.name != field) {
            continue;
        }
        const kladde::EntryField shown = kladde::shownLimits(kind, f, m_units->current());
        return QStringLiteral("%1 – %2").arg(locale.toString(shown.min), locale.toString(shown.max));
    }
    return {};
}

void Entry::save(kladde::EntryKind kind, const QVariantMap &values, const QDateTime &at, const QString &note)
{
    const QHash<QString, double> v = stored(kind, values);
    if (!kladde::validateEntry(kind, v).isEmpty())
        return;

    const QJsonObject about = Entered{kind, v, at}.toJson();
    const QString spot = kladde::spotOf(kind, at);

    if (kind == EntryKind::Mood) {
        m_outbox->add({{Verb::Post, QStringLiteral("/api/mood-entries"),
                        kladde::moodBody(qRound(v.value(QStringLiteral("value"))), at, note.trimmed()), Known::Always, Undo::ById}}, about, spot);
    } else {
        const QList<QJsonObject> bodies = kladde::measurementBodies(kind, v, at, note.trimmed());
        QJsonArray array;
        for (const QJsonObject &b : bodies)
            array << b;
        m_outbox->add({{Verb::Post, QStringLiteral("/api/measurements"), bodies.size() == 1 ? QJsonValue(bodies.first()) : QJsonValue(array), Known::Always, Undo::ById}}, about, spot);
    }
    remember(kind);
    Q_EMIT saved();
}

qsizetype Entry::rank(kladde::EntryKind kind) const
{
    const qsizetype place = m_recent.indexOf(Entered::nameOf(kind));
    return place < 0 ? m_recent.size() : place;
}

void Entry::recall()
{
    m_recent.clear();
    if (const auto kept = m_cache->kept(RecentKey)) {
        for (const QJsonValue &name : kept->reply.data()[KindsKey].toArray()) {
            m_recent << name.toString();
        }
    }
    Q_EMIT kindsChanged();
}

void Entry::remember(kladde::EntryKind kind)
{
    const QString name = Entered::nameOf(kind);
    if (m_recent.value(0) == name) {
        return;
    }
    m_recent.removeAll(name);
    m_recent.prepend(name);
    m_cache->put(RecentKey, {{KindsKey, QJsonArray::fromStringList(m_recent)}});
    Q_EMIT kindsChanged();
}

void Entry::discard(const QString &id)
{
    m_outbox->discard(id.toLatin1());
}

void Entry::retry(const QString &id)
{
    m_outbox->retry(id.toLatin1());
}
