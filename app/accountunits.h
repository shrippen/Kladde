#pragma once

#include "cache.h"
#include "session.h"
#include "units.h"

#include <QJsonObject>
#include <QObject>

// The units the account reads its values in, as set in HealthLog (Lastenheft LF-33). Until the
// server has answered, now or in an earlier start: kg and mg/dL.
class AccountUnits : public QObject
{
    Q_OBJECT
public:
    AccountUnits(kladde::Session *session, kladde::Cache *cache, QObject *parent = nullptr);

    const kladde::Units &current() const { return m_units; }
    void reload();
    // The app is in front again: asks once more for what did not come.
    void resume();

Q_SIGNALS:
    void changed();

private:
    void set(const kladde::Units &units);

    kladde::Cache *m_cache;
    QJsonObject m_answers; // each unit has a path of its own
    kladde::Units m_units;
    bool m_failed = false; // the newest call had no answer for one of them
    int m_request = 0; // the newest call; an answer to an older one is dropped
};
