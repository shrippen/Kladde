#pragma once

#include "api.h"
#include "outbox.h"

#include <QDate>
#include <QJsonObject>
#include <QList>
#include <QString>

#include <optional>

namespace kladde {

// One pack of a medication's supply (Lastenheft LF-55). HealthLog takes every dose off the open
// one, opens the next and says when one has expired.
struct Pack {
    QString id; // empty: not in HealthLog yet
    PackKind kind = PackKind::OtherPack;
    PackState state = PackState::Unopened;
    // In units, tablets or puffs; none: HealthLog does not know.
    std::optional<double> left;
    std::optional<double> size;
    QDate until; // the day it expires; invalid: unknown
    bool waits = false; // said here, not in HealthLog yet

    // Its day is over, though HealthLog goes on counting one never opened.
    bool isOver(const QDate &today) const { return state == PackState::Expired || (until.isValid() && until <= today); }
};

// GET /api/medications/{id}/inventory: the ones in use first, those used up last.
QString packsPath(const QString &medication);
QList<Pack> parsePacks(const QJsonObject &data);

// What the user says of the supply.
struct PackChange {
    enum class What {
        New,
        Count, // counted anew: so many are left
        Deletion,
    };
    enum class Fault { None, Count, TooMany };

    QString medication; // its id
    What what = What::New;
    QString pack; // its id; empty: a new one
    PackKind kind = PackKind::OtherPack; // of a new one, as `until`
    double units = 0; // in a new one, or left
    QDate until;

    // Why HealthLog would refuse it. `size`: of the pack counted, which holds no more.
    Fault fault(const std::optional<double> &size = {}) const;
};

OutboxCall packCall(const PackChange &change);
// The packs with this one said of them; `waits`: HealthLog does not have it yet.
QList<Pack> withPackChange(QList<Pack> packs, const PackChange &change, bool waits);

// The units HealthLog counts for the days it lasts: not those of an expired or used up pack. None:
// of one of them the count is unknown.
std::optional<double> unitsLeft(const QList<Pack> &packs);

// "19" or "29,5", as the user can type it too.
QString unitsText(double units);

// "BLISTER", as HealthLog writes it.
QString nameOf(PackKind kind);
PackKind packKind(const QString &name);

} // namespace kladde
