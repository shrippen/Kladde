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

    // Read from the server. Saving an unread one would hide all it does not name.
    bool isRead() const { return m_read; }
    // The kinds of the metrics ("bloodPressure") in the order of their tiles, hidden ones too.
    QStringList kinds() const;
    QStringList hidden() const;

    // These kinds take the places they have among them in this order; all others stay.
    //   weight, bp, medications, pulse  with (pulse, weight, bp)  →  pulse, weight, medications, bp
    void setOrder(const QStringList &kinds);
    void setTile(const QString &kind, Tile tile);

    // What PUT takes.
    QJsonObject body() const;

private:
    qsizetype indexOf(const QString &kind) const;
    qsizetype ensure(const QString &kind);

    QJsonArray m_widgets; // in their order
    QString m_token;
    bool m_read = false;
};

} // namespace kladde
