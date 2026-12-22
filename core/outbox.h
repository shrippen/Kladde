#pragma once

#include "http.h"
#include "secretstore.h"
#include "session.h"

#include <QDateTime>
#include <QJsonObject>
#include <QJsonValue>
#include <QFile>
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
        Unassigned, // entered in an earlier sign-in that never got a name: the user decides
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
    // Whose entry it is. Empty until the server has named the user; until then the sign-in
    // it was entered in counts.
    QString account;
    QByteArray signIn;
};

// What the user enters goes here first and counts at once (Lastenheft LF-25). It is kept
// encrypted on disk and sent in order as soon as the server answers.
//
//   add ─► Waiting ─► Sending ─► in HealthLog: gone from here
//             ▲          │ no answer, 5xx, 429: later (30 s, 1 min … 15 min, app opened)
//             └──────────┤
//          retry ◄── Refused (e.g. 422) ──► discard
//
// Nothing is sent before the server has said in this start who is signed in: an entry goes
// only to the account it was entered in.
//
// Files: `file` (sealed, only while something waits), .signin (which sign-in this is, a
// random number), .lock (one running Kladde writes), .unreadable (a queue whose key is gone).
class Outbox : public QObject
{
    Q_OBJECT
public:
    // The key in `secrets`, the queue in `file`; without a file in memory only (demo).
    Outbox(Session *session, SecretStore *secrets, const QString &file, QObject *parent = nullptr);

    QList<OutboxItem> items() const;
    // Whether what waits survives a restart: not while the keychain or the disk refuses.
    bool kept() const { return m_file.isEmpty() || (!m_key.isEmpty() && !m_writeFailed); }
    // Entries of an earlier start lie here, but the keychain does not give the key now.
    bool locked() const;
    // A queue could not be read any more, its key is gone; until the user has seen it.
    bool lost() const;
    void dismissLost();

    void add(const QString &path, const QJsonValue &body, const QJsonObject &about);
    // Takes it back; not while it is being sent.
    void discard(const QByteArray &id);
    // A refused one once more, as a new request: HealthLog remembers its no for the old id.
    // An unassigned one becomes the signed-in user's.
    void retry(const QByteArray &id);
    // Sends what waits, now.
    void flush();

Q_SIGNALS:
    void changed();
    // One more is in HealthLog.
    void sent();

private:
    enum class Run { GoesOn, Stops };

    bool lock();
    void open();
    void unlock(SecretRead result, const QByteArray &key);
    void createKey();
    void load();
    void save();
    void setAside();
    void clear();

    void newSignIn();
    void sessionChanged();
    void learnAccount();
    void assign();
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
    QFile m_lock; // open while this Kladde holds the queue

    QList<OutboxItem> m_items;
    QByteArray m_signIn;
    QSet<QByteArray> m_passed; // tried in this run, wait for the next
    bool m_sending = false;
    QTimer m_retry;
};

} // namespace kladde
