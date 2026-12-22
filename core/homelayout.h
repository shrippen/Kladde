#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QStringList>

namespace kladde {

// Which tiles HealthLog's start page has and in which order (Lastenheft LF-41), shared with the
// web: GET and PUT /api/dashboard/widgets.
//
//   widgets   [{id: "bp", tileVisible: true, visible: true, order: 1, pinned…}, …], also those the
//             app has no tile for; what is not ours is sent back as it came
//   token     the revision this was read at; a save of an older one is refused (409)
class HomeLayout
{
public:
    enum class Tile { Hidden, Shown };

    static HomeLayout parse(const QJsonObject &data);

    // The tiles may be the default set, which only the snapshot names.
    bool mayBeDefault() const { return m_read && !m_chosen; }
    // `data` of the snapshot. `tiles.defaultTiles`: at most six ids, all others are off. null: the
    // user has chosen.
    void setDefault(const QJsonObject &snapshot);

    // Read from the server. Saving an unread one would hide all it does not name.
    bool isRead() const { return m_read; }
    // The kinds of the metrics ("bloodPressure") in the order of their tiles, hidden ones too.
    QStringList kinds() const;
    QStringList hidden() const;

    // These kinds take the places they have among them in this order; all others stay.
    //   weight, bp, medications, pulse  with (pulse, weight, bp)  →  pulse, weight, medications, bp
    void setOrder(const QStringList &kinds);
    void setTile(const QString &kind, Tile tile);

    // What PUT takes, for a layout the user has changed.
    QJsonObject body() const;

private:
    qsizetype indexOf(const QString &kind) const;
    qsizetype ensure(const QString &kind);

    QJsonArray m_widgets; // in their order
    QString m_token;
    bool m_read = false;
    bool m_chosen = false; // the user has said which tiles
};

} // namespace kladde
