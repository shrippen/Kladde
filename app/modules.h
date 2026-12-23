#pragma once

#include "api.h"
#include "cache.h"
#include "session.h"

#include <QObject>
#include <QVariantList>

// HealthLog's modules (Lastenheft LF-07): what is off on the server is missing here, and the
// switches for it. The account's setting, so a change counts on the web and on every device.
//
// Until the server has answered, now or in an earlier start, every module counts as on: nothing
// vanishes without its word.
class Modules : public QObject
{
    Q_OBJECT
    // One map per module: module (kladde::Module), key ("sleep"), on.
    Q_PROPERTY(QVariantList list READ list NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
public:
    Modules(kladde::Session *session, kladde::Cache *cache, QObject *parent = nullptr);

    QVariantList list() const;
    bool busy() const { return m_busy; }
    QString error() const { return m_error; }

    bool isOn(kladde::Module module) const { return !m_off.contains(module); }
    // Whether a metric's module is on ("sleep"); true for one without a module ("weight").
    // Likewise for an entry by hand.
    bool shows(const QString &metricKind) const;
    bool shows(kladde::EntryKind kind) const;

    Q_INVOKABLE void reload();
    Q_INVOKABLE void turnOn(kladde::Module module) { set(module, kladde::ModuleState::On); }
    Q_INVOKABLE void turnOff(kladde::Module module) { set(module, kladde::ModuleState::Off); }

Q_SIGNALS:
    void changed();
    // The server has a module on again it had left out so far: its values are worth asking for.
    void turnedOn();

private:
    void set(kladde::Module module, kladde::ModuleState state);
    void take(const kladde::Cache::Answer &answer);

    kladde::Session *m_session;
    kladde::Cache *m_cache;
    QSet<kladde::Module> m_off;
    int m_request = 0; // the newest call; an answer to an older one is dropped
    bool m_busy = false;
    QString m_error;
};
