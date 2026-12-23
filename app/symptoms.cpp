#include "symptoms.h"

#include "sideeffect.h"

#include <QCoreApplication>
#include <QHash>

using kladde::Symptom;

QString Symptoms::word(Symptom symptom)
{
    // Translated when asked for: the table is made once.
    static const QHash<Symptom, const char *> words{
        {Symptom::Nausea, QT_TRANSLATE_NOOP("Symptoms", "Nausea")},
        {Symptom::Vomiting, QT_TRANSLATE_NOOP("Symptoms", "Vomiting")},
        {Symptom::Diarrhea, QT_TRANSLATE_NOOP("Symptoms", "Diarrhoea")},
        {Symptom::Constipation, QT_TRANSLATE_NOOP("Symptoms", "Constipation")},
        {Symptom::AbdominalPain, QT_TRANSLATE_NOOP("Symptoms", "Abdominal pain")},
        {Symptom::LowSugar, QT_TRANSLATE_NOOP("Symptoms", "Signs of low blood sugar")},
        {Symptom::Dehydration, QT_TRANSLATE_NOOP("Symptoms", "Dehydration")},
        {Symptom::NoAppetite, QT_TRANSLATE_NOOP("Symptoms", "Loss of appetite")},
        {Symptom::ElectrolyteFatigue, QT_TRANSLATE_NOOP("Symptoms", "Tiredness from lack of salts")},
        {Symptom::InjectionRedness, QT_TRANSLATE_NOOP("Symptoms", "Redness at the injection site")},
        {Symptom::InjectionSwelling, QT_TRANSLATE_NOOP("Symptoms", "Swelling at the injection site")},
        {Symptom::InjectionBruise, QT_TRANSLATE_NOOP("Symptoms", "Bruise at the injection site")},
        {Symptom::InjectionHardening, QT_TRANSLATE_NOOP("Symptoms", "Hardening at the injection site")},
        {Symptom::BrainFog, QT_TRANSLATE_NOOP("Symptoms", "Trouble concentrating")},
        {Symptom::Dizziness, QT_TRANSLATE_NOOP("Symptoms", "Dizziness")},
        {Symptom::Headache, QT_TRANSLATE_NOOP("Symptoms", "Headache")},
        {Symptom::LowMood, QT_TRANSLATE_NOOP("Symptoms", "Low mood")},
        {Symptom::LowEnergy, QT_TRANSLATE_NOOP("Symptoms", "Lack of energy")},
        {Symptom::EarlyFullness, QT_TRANSLATE_NOOP("Symptoms", "Full after little food")},
        {Symptom::SlowStomach, QT_TRANSLATE_NOOP("Symptoms", "Food stays long in the stomach")},
        {Symptom::ChangedTaste, QT_TRANSLATE_NOOP("Symptoms", "Changed taste")},
        {Symptom::GallbladderPain, QT_TRANSLATE_NOOP("Symptoms", "Gallbladder trouble")},
        {Symptom::OtherSymptom, QT_TRANSLATE_NOOP("Symptoms", "Other side effect")},
    };
    return QCoreApplication::translate("Symptoms", words.value(symptom));
}

QString Symptoms::severity(int level)
{
    static const char *const words[kladde::MostSevere] = {QT_TRANSLATE_NOOP("Symptoms", "mild"), QT_TRANSLATE_NOOP("Symptoms", "medium"), QT_TRANSLATE_NOOP("Symptoms", "marked"),
                                                          QT_TRANSLATE_NOOP("Symptoms", "severe"), QT_TRANSLATE_NOOP("Symptoms", "extreme")};
    return level < 1 || level > kladde::MostSevere ? QString() : QCoreApplication::translate("Symptoms", words[level - 1]);
}
