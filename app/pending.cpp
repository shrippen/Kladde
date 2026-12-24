#include "pending.h"

#include <QMetaEnum>

#include <algorithm>

using kladde::EntryKind;
using kladde::OutboxItem;

namespace {

const auto KindKey = QStringLiteral("kind");
const auto ValuesKey = QStringLiteral("values");
const auto AtKey = QStringLiteral("at");
const auto WhatKey = QStringLiteral("what");
const auto IdKey = QStringLiteral("id");
const auto WasKey = QStringLiteral("was");
const auto KeptKey = QStringLiteral("kept");
const auto NoteKey = QStringLiteral("note");
const auto MedicationKey = QStringLiteral("medication");
const auto NameKey = QStringLiteral("name");
const auto SlotKey = QStringLiteral("slot");
const auto SkippedKey = QStringLiteral("skipped");
const auto ChangedKey = QStringLiteral("changed");
const auto BodyKey = QStringLiteral("body");
const auto SupplyKey = QStringLiteral("supply");
const auto UnitsKey = QStringLiteral("units");
const auto UntilKey = QStringLiteral("until");
const auto SideEffectKey = QStringLiteral("sideEffect");
const auto SymptomKey = QStringLiteral("symptom");
const auto SeverityKey = QStringLiteral("severity");
const auto ReminderKey = QStringLiteral("reminder");

const QHash<Entered::What, QString> &whatNames()
{
    static const QHash<Entered::What, QString> names{{Entered::What::Change, QStringLiteral("change")},
                                                     {Entered::What::Deletion, QStringLiteral("delete")},
                                                     {Entered::What::Restoration, QStringLiteral("restore")}};
    return names;
}

const QHash<kladde::PackChange::What, QString> &packNames()
{
    using What = kladde::PackChange::What;
    static const QHash<What, QString> names{{What::Count, QStringLiteral("count")}, {What::Deletion, QStringLiteral("delete")}};
    return names;
}

const QHash<kladde::ReminderChange::What, QString> &reminderNames()
{
    using What = kladde::ReminderChange::What;
    static const QHash<What, QString> names{{What::Done, QStringLiteral("done")}, {What::Skipped, QStringLiteral("skipped")}, {What::Later, QStringLiteral("later")}};
    return names;
}

QDateTime moment(const QJsonValue &v)
{
    return QDateTime::fromString(v.toString(), Qt::ISODateWithMs);
}

QMetaEnum kindNames()
{
    return QMetaEnum::fromType<EntryKind>();
}

} // namespace

QString Entered::nameOf(EntryKind kind)
{
    return QString::fromLatin1(kindNames().valueToKey(int(kind)));
}

std::optional<Entered> Entered::fromJson(const QJsonObject &about)
{
    if (about.contains(MedicationKey) || about.contains(ChangedKey) || about.contains(SupplyKey) || about.contains(SideEffectKey)
        || about.contains(ReminderKey)) {
        return {};
    }
    Entered out;
    out.kind = EntryKind(kindNames().keyToValue(about.value(KindKey).toString().toLatin1().constData()));
    out.at = moment(about.value(AtKey));
    out.what = whatNames().key(about.value(WhatKey).toString(), What::New);
    out.id = about.value(IdKey).toString();
    out.was = moment(about.value(WasKey));
    out.note = about.value(NoteKey).toString();
    const QJsonObject values = about.value(ValuesKey).toObject();
    for (auto it = values.begin(); it != values.end(); ++it) {
        out.values.insert(it.key(), it.value().toDouble());
    }
    return out;
}

QJsonObject Entered::toJson() const
{
    QJsonObject shown;
    for (auto it = values.begin(); it != values.end(); ++it) {
        shown.insert(it.key(), it.value());
    }
    QJsonObject out{{KindKey, nameOf(kind)}, {ValuesKey, shown}, {AtKey, kladde::utc(at)}};
    if (what != What::New) {
        out.insert(WhatKey, whatNames().value(what));
        out.insert(IdKey, id);
        out.insert(WasKey, kladde::utc(was));
        out.insert(NoteKey, note);
    }
    return out;
}

std::optional<EnteredDose> EnteredDose::fromJson(const QJsonObject &about)
{
    if (!about.contains(MedicationKey)) {
        return {};
    }
    EnteredDose out;
    out.name = about.value(NameKey).toString();
    out.intake.medication = about.value(MedicationKey).toString();
    out.intake.slot = moment(about.value(SlotKey));
    out.intake.at = moment(about.value(AtKey));
    out.intake.what = about.value(SkippedKey).toBool() ? kladde::Intake::What::Skipped : kladde::Intake::What::Taken;
    out.what = whatNames().key(about.value(WhatKey).toString(), Entered::What::New);
    out.id = about.value(IdKey).toString();
    out.was = moment(about.value(WasKey));
    out.intake.kept = about.value(KeptKey).toBool();
    return out;
}

QJsonObject EnteredDose::toJson() const
{
    QJsonObject out{{MedicationKey, intake.medication}, {NameKey, name}, {AtKey, kladde::utc(intake.at)}};
    if (intake.slot.isValid()) {
        out.insert(SlotKey, kladde::utc(intake.slot));
    }
    if (intake.what == kladde::Intake::What::Skipped) {
        out.insert(SkippedKey, true);
    }
    if (what != Entered::What::New) {
        out.insert(WhatKey, whatNames().value(what));
        out.insert(IdKey, id);
        out.insert(WasKey, kladde::utc(was));
    }
    if (intake.kept) {
        out.insert(KeptKey, true);
    }
    return out;
}

std::optional<EnteredMedication> EnteredMedication::fromJson(const QJsonObject &about)
{
    if (!about.contains(ChangedKey)) {
        return {};
    }
    return EnteredMedication{kladde::MedicationChange::fromBody(about.value(ChangedKey).toString(), about.value(BodyKey).toObject()),
                             about.value(NameKey).toString(), moment(about.value(AtKey))};
}

QJsonObject EnteredMedication::toJson() const
{
    return {{ChangedKey, change.medication}, {NameKey, name}, {BodyKey, change.body()}, {AtKey, kladde::utc(at)}};
}

std::optional<EnteredPack> EnteredPack::fromJson(const QJsonObject &about)
{
    if (!about.contains(SupplyKey)) {
        return {};
    }
    kladde::PackChange change;
    change.medication = about.value(SupplyKey).toString();
    change.what = packNames().key(about.value(WhatKey).toString(), kladde::PackChange::What::New);
    change.pack = about.value(IdKey).toString();
    change.kind = kladde::packKind(about.value(KindKey).toString());
    change.units = about.value(UnitsKey).toDouble();
    change.until = QDate::fromString(about.value(UntilKey).toString(), Qt::ISODate);
    return EnteredPack{change, about.value(NameKey).toString(), moment(about.value(AtKey))};
}

QJsonObject EnteredPack::toJson() const
{
    QJsonObject out{{SupplyKey, change.medication}, {NameKey, name}, {KindKey, kladde::nameOf(change.kind)}, {UnitsKey, change.units}, {AtKey, kladde::utc(at)}};
    if (change.until.isValid()) {
        out.insert(UntilKey, change.until.toString(Qt::ISODate));
    }
    if (change.what != kladde::PackChange::What::New) {
        out.insert(WhatKey, packNames().value(change.what));
        out.insert(IdKey, change.pack);
    }
    return out;
}

std::optional<EnteredSideEffect> EnteredSideEffect::fromJson(const QJsonObject &about)
{
    if (!about.contains(SideEffectKey)) {
        return {};
    }
    const bool deleted = about.contains(WhatKey);
    return EnteredSideEffect{{about.value(SideEffectKey).toString(), deleted ? kladde::SideEffectChange::What::Deletion : kladde::SideEffectChange::What::New,
                              {about.value(IdKey).toString(), kladde::symptomOf(about.value(SymptomKey).toString()), about.value(SeverityKey).toInt(),
                               moment(about.value(AtKey)), about.value(NoteKey).toString()}},
                             about.value(NameKey).toString()};
}

QJsonObject EnteredSideEffect::toJson() const
{
    const kladde::SideEffect &e = change.effect;
    QJsonObject out{{SideEffectKey, change.medication}, {NameKey, name}, {SymptomKey, kladde::nameOf(e.symptom)}, {SeverityKey, e.severity},
                    {AtKey, kladde::utc(e.at)}, {NoteKey, e.note}};
    if (change.what == kladde::SideEffectChange::What::Deletion) {
        out.insert(WhatKey, whatNames().value(Entered::What::Deletion));
        out.insert(IdKey, e.id);
    }
    return out;
}

std::optional<EnteredReminder> EnteredReminder::fromJson(const QJsonObject &about)
{
    if (!about.contains(ReminderKey)) {
        return {};
    }
    const auto what = reminderNames().key(about.value(WhatKey).toString(), kladde::ReminderChange::What::Done);
    return EnteredReminder{{about.value(ReminderKey).toString(), what, QDate::fromString(about.value(UntilKey).toString(), Qt::ISODate)},
                           about.value(NameKey).toString(), moment(about.value(AtKey))};
}

QJsonObject EnteredReminder::toJson() const
{
    return {{ReminderKey, change.reminder}, {NameKey, name}, {WhatKey, reminderNames().value(change.what)}, {UntilKey, change.until.toString(Qt::ISODate)}, {AtKey, kladde::utc(at)}};
}

QList<Pending::About> Pending::abouts(quint64 asked) const
{
    QList<About> out;
    for (const Sent &sent : m_sent) {
        if (sent.at > asked) {
            out << About{sent.item.about, State::Sent};
        }
    }
    const QList<OutboxItem> items = m_outbox->items();
    for (const OutboxItem &item : items) {
        const bool goes = item.state == OutboxItem::State::Waiting || item.state == OutboxItem::State::Sending;
        if (goes && item.ours && !item.takingBack) {
            out << About{item.about, State::Waits};
        }
    }
    return out;
}

QList<Pending::Item> Pending::items(quint64 asked) const
{
    QList<Item> out;
    const QList<About> all = abouts(asked);
    for (const About &a : all) {
        if (const auto entered = Entered::fromJson(a.about)) {
            out << Item{*entered, a.state};
        }
    }
    return out;
}

QList<Pending::Dose> Pending::doses(quint64 asked) const
{
    QList<Dose> out;
    const QList<About> all = abouts(asked);
    for (const About &a : all) {
        if (const auto entered = EnteredDose::fromJson(a.about)) {
            out << Dose{*entered, a.state};
        }
    }
    return out;
}

QList<Pending::Medication> Pending::medications(quint64 asked) const
{
    QList<Medication> out;
    const QList<About> all = abouts(asked);
    for (const About &a : all) {
        if (const auto entered = EnteredMedication::fromJson(a.about)) {
            out << Medication{*entered, a.state};
        }
    }
    return out;
}

QList<Pending::Pack> Pending::packs(quint64 asked) const
{
    QList<Pack> out;
    const QList<About> all = abouts(asked);
    for (const About &a : all) {
        if (const auto entered = EnteredPack::fromJson(a.about)) {
            out << Pack{*entered, a.state};
        }
    }
    return out;
}

QList<Pending::SideEffect> Pending::sideEffects(quint64 asked) const
{
    QList<SideEffect> out;
    const QList<About> all = abouts(asked);
    for (const About &a : all) {
        if (const auto entered = EnteredSideEffect::fromJson(a.about)) {
            out << SideEffect{*entered, a.state};
        }
    }
    return out;
}

QList<kladde::ReminderChange> Pending::reminders(quint64 asked) const
{
    QList<kladde::ReminderChange> out;
    const QList<About> all = abouts(asked);
    for (const About &a : all) {
        if (const auto entered = EnteredReminder::fromJson(a.about)) {
            out << entered->change;
        }
    }
    return out;
}

QList<Pending::Value> Pending::values(quint64 asked) const
{
    QList<Value> out;
    const QList<Item> all = items(asked);
    for (const Item &item : all) {
        // What it was before goes: changed again, or deleted.
        if (item.entered.what != Entered::What::New) {
            out.removeIf([&item](const Value &v) { return v.id == item.entered.id; });
        }
        if (item.entered.what == Entered::What::Deletion || item.entered.what == Entered::What::Restoration) {
            continue;
        }
        for (const kladde::MetricValue &metric : kladde::metricValues(item.entered.kind, item.entered.values)) {
            out << Value{metric, item.entered.at, item.state, item.entered.id};
        }
    }
    std::stable_sort(out.begin(), out.end(), [](const Value &a, const Value &b) { return a.at < b.at; });
    return out;
}
