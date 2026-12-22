#pragma once

#include "homelayout.h"
#include "session.h"

#include <QHash>
#include <QObject>
#include <QVariantMap>

// How the tiles of Home stand (Lastenheft LF-41): order and choice are the account's, shared with
// HealthLog's web page; the sizes are this device's.
//
// A change shows at once and is sent by save(), all in one. Until HealthLog has it, it stays on
// screen; `error` says when it did not go through.
class Arrangement : public QObject
{
    Q_OBJECT
    // Kinds of metrics ("weight"), the hidden ones included. Empty until HealthLog has answered.
    Q_PROPERTY(QStringList order READ order NOTIFY changed)
    Q_PROPERTY(QStringList hidden READ hidden NOTIFY changed)
    // Kind → KanteBento.Size, where one was chosen.
    Q_PROPERTY(QVariantMap sizes READ sizes NOTIFY sizesChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
public:
    explicit Arrangement(kladde::Session *session, QObject *parent = nullptr);

    QStringList order() const { return wanted().kinds(); }
    QStringList hidden() const { return wanted().hidden(); }
    QVariantMap sizes() const { return m_sizes; }
    bool busy() const { return m_busy; }
    QString error() const { return m_error; }

    Q_INVOKABLE void reload();
    Q_INVOKABLE void setOrder(const QStringList &kinds);
    Q_INVOKABLE void hide(const QString &kind);
    Q_INVOKABLE void show(const QString &kind);
    Q_INVOKABLE void setSize(const QString &kind, int size);
    Q_INVOKABLE void save();

Q_SIGNALS:
    void changed();
    void sizesChanged();

private:
    enum class Retry { Yes, No };

    kladde::HomeLayout wanted() const;
    void setTile(const QString &kind, kladde::HomeLayout::Tile tile);
    void readThenPut();
    void put(Retry onConflict);
    void fail(const kladde::ApiReply &reply);

    kladde::Session *m_session;
    kladde::HomeLayout m_layout; // the server's
    // What the user changed since, laid over it: also over a newer one.
    QStringList m_order;
    QHash<QString, kladde::HomeLayout::Tile> m_tiles;
    QVariantMap m_sizes;
    int m_request = 0; // the newest call; an answer to an older one is dropped
    bool m_busy = false;
    QString m_error;
};
