#pragma once

#include "api.h"
#include "outbox.h"

#include <QDateTime>
#include <QJsonObject>
#include <QList>
#include <QString>

namespace kladde {

constexpr int MostSevere = 5; // from 1, mild
constexpr int LongestEffectNote = 280; // characters

// What a medication was noticed to do (Lastenheft LF-56). HealthLog cannot change one, only
// delete it.
struct SideEffect {
    QString id; // empty: not in HealthLog yet
    Symptom symptom = Symptom::OtherSymptom;
    int severity = 0; // 1 to MostSevere
    QDateTime at;
    QString note;
    bool waits = false; // said here, not in HealthLog yet
};

// GET /api/medications/{id}/side-effects: the latest first, as many as HealthLog gives at once.
QString sideEffectsPath(const QString &medication);
QList<SideEffect> parseSideEffects(const QJsonObject &data);

// One noted or deleted by the user.
struct SideEffectChange {
    enum class What { New, Deletion };
    enum class Fault { None, Symptom, Severity, Note };

    QString medication; // its id
    What what = What::New;
    SideEffect effect;

    // Why HealthLog would refuse it.
    Fault fault() const;
};

OutboxCall sideEffectCall(const SideEffectChange &change);
// The list with this one said of it; `waits`: HealthLog does not have it yet.
QList<SideEffect> withSideEffectChange(QList<SideEffect> effects, const SideEffectChange &change, bool waits);

// Those that can be noted, in HealthLog's order: stomach, metabolism, injection site, head, GLP-1.
QList<Symptom> symptoms();
// "NAUSEA", as HealthLog writes it; one it adds later is OtherSymptom.
QString nameOf(Symptom symptom);
Symptom symptomOf(const QString &name);

} // namespace kladde
