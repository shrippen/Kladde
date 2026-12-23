#pragma once

#include "secretstore.h"
#include "session.h"

#include <QDateTime>
#include <QHash>
#include <QJsonObject>
#include <QObject>

#include <functional>
#include <optional>

namespace kladde {

// What HealthLog answered last, so the app has something to show without a connection
// (Lastenheft LF-26). Whole answers by their path; who asks reads both the same way.
//
//   get(path) ─► kept answer, at once ─► HealthLog's answer (kept from then on) or its failure
//
// Beside them what the app itself notes about its user (which kinds were logged last).
//
// One file, encrypted (core/seal), its key in the keychain. It belongs to one sign-in: signing
// out or in deletes it. Nothing here is worth a prompt or an error: without the keychain it
// lasts until the app closes, a file that cannot be read is written anew.
class Cache : public QObject
{
    Q_OBJECT
public:
    struct Answer {
        ApiReply reply;
        QDateTime keptAt; // when HealthLog said so; invalid: this is its answer now
        quint64 asked = 0; // moment() of the question; what HealthLog took later is not in it
    };
    using Done = std::function<void(const Answer &)>;

    // Counts up with every call, from 1 at each start: what came first, whatever the clock says.
    static quint64 moment();

    // Without a file in memory only (demo).
    Cache(Session *session, SecretStore *secrets, const QString &file, QObject *parent = nullptr);

    // Calls `done` for the kept answer, if there is one, and for HealthLog's. The kept one comes
    // first; while the keychain is still asked for the key it may follow a failure, never a good
    // answer. A sign-in page of a Wi-Fi counts as no connection.
    void get(const QString &path, const Done &done);

    // The kept answer alone; to a question that follows from another kept one.
    std::optional<Answer> kept(const QString &path) const;
    // An answer that came another way (a PUT that says how it stands now).
    void keep(const QString &path, const ApiReply &reply);
    // Something of the app's own, by a name that is no path.
    void put(const QString &name, const QJsonObject &data);

Q_SIGNALS:
    // The file was read or everything deleted.
    void replaced();

private:
    struct Entry {
        QDateTime at;
        QJsonObject data;
        quint64 asked = 0; // 0: in an earlier start
    };
    // A question without a good answer yet, while the file is being opened.
    struct Waiting {
        quint64 id = 0;
        QString path;
        Done done;
    };

    void open();
    void load(const QByteArray &key);
    void startAnew();
    void store(const QString &path, const ApiReply &reply, quint64 asked);
    void save();
    void clear();

    Session *m_session;
    SecretStore *m_secrets;
    QString m_file;
    QByteArray m_key;
    QHash<QString, Entry> m_entries;
    QList<Waiting> m_waiting;
    int m_epoch = 0; // counts what was cleared; an answer asked for before is not kept
    bool m_opening = false;
    quint64 m_asked = 0;
};

} // namespace kladde
