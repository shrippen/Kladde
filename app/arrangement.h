#pragma once

#include "cache.h"
#include "homelayout.h"
#include "session.h"

#include <QHash>
#include <QObject>
#include <QVariantMap>

#include <functional>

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
    // HealthLog has answered, or not at all: before that a tile could be shown and vanish.
    Q_PROPERTY(bool settled READ settled NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
public:
    Arrangement(kladde::Session *session, kladde::Cache *cache, QObject *parent = nullptr);

    QStringList order() const { return wanted().kinds(); }
    QStringList hidden() const { return wanted().hidden(); }
    QVariantMap sizes() const { return m_sizes; }
    bool settled() const { return m_settled; }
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
    // To show the tiles a kept answer does; to save only HealthLog's own.
    enum class From { Cache, Server };
    using Tiles = QHash<QString, kladde::HomeLayout::Tile>;

    // The layout as the web shows it; unread if anything of it is missing.
    using Read = std::function<void(const kladde::HomeLayout &, const kladde::ApiReply &, From)>;

    kladde::HomeLayout wanted() const;
    void ask(From from, const kladde::Cache::Done &done);
    void read(From from, Read done);
    void forget(const QStringList &order, const Tiles &tiles);
    void setTile(const QString &kind, kladde::HomeLayout::Tile tile);
    void readThenPut();
    void put(Retry onConflict);
    void fail(const kladde::ApiReply &reply);

    kladde::Session *m_session;
    kladde::Cache *m_cache;
    kladde::HomeLayout m_layout; // the server's
    From m_from = From::Cache; // of m_layout: a kept one may be days old
    // What the user changed since, laid over it: also over a newer one.
    QStringList m_order;
    Tiles m_tiles;
    QVariantMap m_sizes;
    int m_request = 0; // the newest call; an answer to an older one is dropped
    bool m_settled = false;
    bool m_busy = false;
    bool m_again = false; // save() came while busy
    QString m_error;
};
