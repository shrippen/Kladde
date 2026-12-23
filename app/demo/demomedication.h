#pragma once

#include <QDateTime>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>

#include <functional>

// Medication of the demo's HealthLog, from `health.medication` of the world. How a dose stands
// is written there, so a picture shows the same at every hour; what is recorded during the demo
// lies over it.
class DemoMedication
{
public:
    // Reads the world's times, "@date+0 08:00".
    using When = std::function<QDateTime(const QString &)>;

    DemoMedication(const QJsonArray &list, const When &when);

    // The answer's data for a path below /api/medications.
    QJsonValue answer(const QByteArray &verb, const QString &route, const QJsonObject &request);

private:
    QJsonArray list() const;
    QJsonArray schedules(const QJsonObject &medication) const;
    QJsonObject doses() const;
    QJsonObject takes(const QString &id) const;
    QJsonObject history(const QString &id) const;
    QJsonValue look(const QString &route) const;
    QJsonValue supply(const QByteArray &verb, const QString &route, const QJsonObject &request);
    QJsonValue effects(const QByteArray &verb, const QString &route, const QJsonObject &request);
    QJsonArray compliance() const;
    QJsonObject slot(const QString &id, const QJsonObject &dose) const;
    QString moment(const QJsonValue &text) const; // empty: none
    QString lastTaken(const QJsonObject &medication) const;
    QString nextDue(const QJsonObject &medication) const;

    QJsonArray m_list;
    When m_when;
    // The request that recorded a dose, by medication and slot; as needed: without a slot.
    QHash<QString, QJsonObject> m_recorded;
    QHash<QString, QJsonObject> m_changed; // by medication, what a PUT set
    QHash<QString, QJsonArray> m_packs; // by medication
    QHash<QString, QJsonArray> m_effects; // side effects, by medication
    int m_effectsNoted = 0;
};
