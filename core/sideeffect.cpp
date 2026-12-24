#include "sideeffect.h"

#include <QJsonArray>

#include <algorithm>
#include <utility>

namespace kladde {

namespace {

const QList<std::pair<Symptom, QString>> &symptomNames()
{
    static const QList<std::pair<Symptom, QString>> names{
        {Symptom::Nausea, QStringLiteral("NAUSEA")},
        {Symptom::Vomiting, QStringLiteral("VOMITING")},
        {Symptom::Diarrhea, QStringLiteral("DIARRHEA")},
        {Symptom::Constipation, QStringLiteral("CONSTIPATION")},
        {Symptom::AbdominalPain, QStringLiteral("ABDOMINAL_PAIN")},
        {Symptom::LowSugar, QStringLiteral("HYPOGLYCEMIA_SYMPTOMS")},
        {Symptom::Dehydration, QStringLiteral("DEHYDRATION")},
        {Symptom::NoAppetite, QStringLiteral("ANOREXIA")},
        {Symptom::ElectrolyteFatigue, QStringLiteral("ELECTROLYTE_FATIGUE")},
        {Symptom::InjectionRedness, QStringLiteral("INJECTION_REDNESS")},
        {Symptom::InjectionSwelling, QStringLiteral("INJECTION_SWELLING")},
        {Symptom::InjectionBruise, QStringLiteral("INJECTION_BRUISING")},
        {Symptom::InjectionHardening, QStringLiteral("INJECTION_INDURATION")},
        {Symptom::BrainFog, QStringLiteral("BRAIN_FOG")},
        {Symptom::Dizziness, QStringLiteral("DIZZINESS")},
        {Symptom::Headache, QStringLiteral("HEADACHE")},
        {Symptom::LowMood, QStringLiteral("LOW_MOOD")},
        {Symptom::LowEnergy, QStringLiteral("LOW_ENERGY")},
        {Symptom::EarlyFullness, QStringLiteral("EARLY_SATIETY")},
        {Symptom::SlowStomach, QStringLiteral("GASTROPARESIS_LIKE")},
        {Symptom::ChangedTaste, QStringLiteral("DYSGEUSIA")},
        {Symptom::GallbladderPain, QStringLiteral("GALLBLADDER_DISCOMFORT")},
    };
    return names;
}

} // namespace

QList<Symptom> symptoms()
{
    QList<Symptom> out;
    for (const auto &[symptom, name] : symptomNames()) {
        out << symptom;
    }
    return out;
}

QString nameOf(Symptom symptom)
{
    for (const auto &[known, name] : symptomNames()) {
        if (known == symptom) {
            return name;
        }
    }
    return {};
}

Symptom symptomOf(const QString &name)
{
    for (const auto &[symptom, known] : symptomNames()) {
        if (known == name) {
            return symptom;
        }
    }
    return Symptom::OtherSymptom;
}

QString sideEffectsPath(const QString &medication)
{
    return QStringLiteral("/api/medications/%1/side-effects").arg(medication);
}

QList<SideEffect> parseSideEffects(const QJsonObject &data)
{
    QList<SideEffect> out;
    const QJsonArray items = data.value(QLatin1String("items")).toArray();
    for (const QJsonValue &item : items) {
        out << SideEffect{item[QLatin1String("id")].toString(), symptomOf(item[QLatin1String("entry")].toString()), item[QLatin1String("severity")].toInt(),
                          QDateTime::fromString(item[QLatin1String("occurredAt")].toString(), Qt::ISODateWithMs), item[QLatin1String("notes")].toString()};
    }
    return out;
}

SideEffectChange::Fault SideEffectChange::fault() const
{
    if (what == What::Deletion) {
        return Fault::None;
    }
    if (effect.symptom == Symptom::OtherSymptom) {
        return Fault::Symptom;
    }
    if (effect.severity < 1 || effect.severity > MostSevere) {
        return Fault::Severity;
    }
    return effect.note.size() > LongestEffectNote ? Fault::Note : Fault::None;
}

OutboxCall sideEffectCall(const SideEffectChange &change)
{
    const QString path = sideEffectsPath(change.medication);
    if (change.what == SideEffectChange::What::Deletion) {
        return {OutboxCall::Verb::Delete, path + QLatin1Char('/') + change.effect.id, {}};
    }
    QJsonObject body{{QStringLiteral("entry"), nameOf(change.effect.symptom)}, {QStringLiteral("severity"), change.effect.severity},
                     {QStringLiteral("occurredAt"), utc(change.effect.at)}};
    if (!change.effect.note.isEmpty()) {
        body.insert(QStringLiteral("notes"), change.effect.note);
    }
    return {OutboxCall::Verb::Post, path, body, OutboxCall::Known::ForADay, OutboxCall::Undo::ById};
}

QList<SideEffect> withSideEffectChange(QList<SideEffect> effects, const SideEffectChange &change, bool waits)
{
    if (change.what == SideEffectChange::What::Deletion) {
        effects.removeIf([&change](const SideEffect &e) { return e.id == change.effect.id; });
        return effects;
    }
    SideEffect added = change.effect;
    added.waits = waits;
    effects << added;
    std::stable_sort(effects.begin(), effects.end(), [](const SideEffect &a, const SideEffect &b) { return a.at > b.at; });
    return effects;
}

} // namespace kladde
