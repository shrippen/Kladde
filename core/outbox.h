#pragma once

#include "http.h"
#include "secretstore.h"
#include "session.h"

#include <QDateTime>
#include <QJsonObject>
#include <QJsonValue>
#include <QList>
#include <QObject>
#include <QSet>
#include <QTimer>

namespace kladde {

// One thing the user entered that is not in HealthLog yet.
struct OutboxItem {
    enum class State {
        Waiting, // goes with the next run
        Sending,
        Refused, // HealthLog said no: the user decides
        Foreign, // entered in another account, never sent to this one
    };

    QByteArray id; // also its Idempotency-Key: sent twice, HealthLog keeps it once
    QString path;
    QJsonValue body;
    QJsonObject about; // what the app shows of it; Outbox only keeps it
    State state = State::Waiting;
    // A try whose answer never came: HealthLog may have it already.
    bool uncertain = false;
    // The last answer that was not a yes (Errors::describe); empty before the first.
    int problemStatus = 0;
    QString problem;

private:
    friend class Outbox;
    QString account; // whose entry it is
};

// What the user enters goes here first and counts at once (Lastenheft LF-25). It is kept
// encrypted on disk and sent in order as soon as the server answers.
//
//   add ─► Waiting ─► Sending ─► in HealthLog: gone from here
//             ▲          │ no answer, 5xx, 429: later (30 s, 1 min … 15 min, app opened)
//             └──────────┤
//          retry ◄── Refused (e.g. 422) ──► discard
class Outbox : public QObject
{
    Q_OBJECT
public:
    // The key in `secrets`, the queue in `file`; without a file in memory only (demo).
    Outbox(Session *session, SecretStore *secrets, const QString &file, QObject *parent = nullptr);

    QList<OutboxItem> items() const;
    // Whether what waits survives a restart: not while the keychain or the disk refuses.
    bool kept() const { return m_file.isEmpty() || (!m_key.isEmpty() && !m_writeFailed); }
    // A queue of an earlier start could not be read any more (its key is gone).
    bool lost() const { return m_lost; }

    void add(const QString &path, const QJsonValue &body, const QJsonObject &about);
    // Takes it back; not while it is being sent.
    void discard(const QByteArray &id);
    // A refused one once more, as a new request: HealthLog remembers its no for the old id.
    void retry(const QByteArray &id);
    // Sends what waits, now.
    void flush();

Q_SIGNALS:
    void changed();
    // One more is in HealthLog.
    void sent();

private:
    enum class Run { GoesOn, Stops };

    void open();
    void unlock(const QByteArray &key);
    void load();
    void save();

    void sessionChanged();
    void learnAccount();
    QString account() const;
    void sendNext();
    void settle(const QByteArray &id, const ApiReply &reply, bool wasUncertain);
    Run postpone(OutboxItem &item, const ApiReply &reply, bool wasUncertain);
    void later();
    OutboxItem *find(const QByteArray &id);

    Session *m_session;
    SecretStore *m_secrets;
    QString m_file;
    QByteArray m_key;
    bool m_opening = false;
    bool m_writeFailed = false;
    bool m_lost = false;

    QList<OutboxItem> m_items;
    QString m_account; // the last one known, kept: offline the session cannot name it
    bool m_sameSession = true; // no sign-in or sign-out since m_account was known
    QSet<QByteArray> m_passed; // tried in this run, wait for the next
    bool m_sending = false;
    QTimer m_retry;
};

} // namespace kladde
