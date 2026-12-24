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

#include <functional>

namespace kladde {

// One request of an entry.
struct OutboxCall {
    enum class Verb { Post, Put, Patch, Delete };
    // How long it can be sent as it is, also twice.
    enum class Known {
        Always, // HealthLog knows it again by the entry itself
        ForADay, // only by the Idempotency-Key, which HealthLog forgets after 24 hours
        Shortly, // it is about now: how much there is, or what HealthLog dates to its arrival
    };

    Verb verb = Verb::Post;
    QString path;
    QJsonValue body;
    Known known = Known::Always;
    // Whether the answer names what it added, so that this can be deleted again: `path`/id.
    enum class Undo { None, ById };
    Undo undo = Undo::None;
};

// One thing the user entered, changed or deleted that is not in HealthLog yet.
struct OutboxItem {
    enum class State {
        Waiting, // goes with the next run
        Sending,
        Refused, // HealthLog said no: the user decides
        Foreign, // entered in another account, never sent to this one
        Unassigned, // entered in an earlier sign-in that never got a name: the user decides
        Unsure, // HealthLog may have it, and would add it twice by now: the user decides
        Old, // no longer sure to be true (OutboxCall::Known::Shortly): the user decides
    };

    QByteArray id; // also its Idempotency-Key: sent twice, HealthLog keeps it once (OutboxCall::Known)
    // Sent one after the other, the first one goes from here when it is through. Only a single
    // POST: HealthLog knows it by the key again, the others may be sent twice. A dose corrected
    // twice can come back as "not found": it has moved to another entry (Outbox::refused).
    QList<OutboxCall> calls;
    QJsonObject about; // what the app shows of it; Outbox only keeps it
    // Where HealthLog keeps one entry only (spotOf), e.g. "measurement 2001-03-05T06:30:00.000Z";
    // empty: anywhere. It may give a new entry the id of the deleted one of the same spot.
    QString spot;
    State state = State::Waiting;
    // Surely of the account signed in; not while HealthLog has yet to say who that is.
    bool ours = false;
    // A try whose answer never came: HealthLog may have it already.
    bool uncertain = false;
    // The user took it back although HealthLog may have it (Outbox::discard).
    bool takingBack = false;
    // The last answer that was not a yes (Errors::describe); empty before the first.
    int problemStatus = 0;
    QString problem;

    // Taken back (Outbox::discard), HealthLog deletes it too. Of an item as Outbox::items() has it.
    bool undoneThere() const;

    static OutboxItem fromJson(const QJsonObject &o);
    QJsonObject toJson() const;

private:
    friend class Outbox;
    bool deletes() const;
    // Whose entry it is. Empty until the server has named the user; until then the sign-in
    // it was entered in counts.
    QString account;
    QByteArray signIn;
    QDateTime triedAt; // the first try under this id
    QDateTime addedAt; // when the user said it, or said it again
};

// What the user enters goes here first and counts at once (Lastenheft LF-25). It is kept
// encrypted on disk and sent in order as soon as the server answers.
//
//   add ─► Waiting ─► Sending ─► in HealthLog: gone from here
//             ▲          │ no answer, 5xx, 429: later (30 s, 1 min … 15 min, app opened)
//             └──────────┤
//          retry ◄── Refused (e.g. 422) ──► discard
//
// A new medication, a pack or a side effect without an answer for 23 hours (OutboxCall::Known::ForADay):
//
//          retry ◄── Unsure ──► discard
//
// What is only true for a while (Known::Shortly), after ten minutes here:
//
//          retry ◄── Old ──► discard
//
// Nothing is sent before the server has said in this start who is signed in: an entry goes
// only to the account it was entered in.
//
// Files: `file` (first line: the name of its key; then, while something waits, the sealed
// queue), .signin (which sign-in this is, a random number), .lock (one running Kladde
// writes), .<key name>.unreadable (a queue whose key was not to be had: tried at every start).
//
// Every queue has a key of its own and no key is ever written over: "no such key" may only
// mean that the user cancelled the keychain's prompt (libsecret).
class Outbox : public QObject
{
    Q_OBJECT
public:
    // The key in `secrets`, the queue in `file`; without a file in memory only (demo).
    Outbox(Session *session, SecretStore *secrets, const QString &file, QObject *parent = nullptr);

    QList<OutboxItem> items() const;
    // Whether what waits survives a restart: not while the keychain or the disk refuses.
    bool kept() const { return m_file.isEmpty() || (!m_key.isEmpty() && !m_writeFailed); }
    // Entries of an earlier start lie here and are not read: the keychain is still being
    // asked or does not answer, or another running Kladde holds them.
    bool locked() const;
    // The keychain did not answer when it was last asked.
    bool silent() const { return m_silent; }
    // A queue lies aside because its key was not found or it is damaged.
    bool lost() const;
    // Deletes it for good.
    void discardLost();

    void add(const QList<OutboxCall> &calls, const QJsonObject &about, const QString &spot = {});
    // Takes it back; not while it is being sent. If HealthLog may have it already, it is sent
    // once more under its id, which only brings the answer again, and then deleted there:
    //
    //   discard ─► takingBack: POST again ─► 201 with its id ─► DELETE path/id ─► gone from here
    //
    // Discarded once more, it only goes from here.
    void discard(const QByteArray &id);
    // A refused one once more, as a new request: HealthLog remembers its no for the old id.
    // An unassigned one becomes the signed-in user's, an unsure one goes although it may be there.
    void retry(const QByteArray &id);
    // Sends what waits, now.
    void flush();
    // The app is in front again: as flush, but a silent keychain keeps its pause (it may
    // have been its own prompt that was closed).
    void resume();

    void setClock(const std::function<QDateTime()> &clock) { m_clock = clock; }

Q_SIGNALS:
    void changed();
    // One more is in HealthLog.
    void sent(const kladde::OutboxItem &item);
    // HealthLog said no to this one.
    void refused(const kladde::OutboxItem &item);
    // Taken back by the user. `uncertain`: HealthLog may have it all the same.
    void discarded(const kladde::OutboxItem &item);

private:
    enum class Run { GoesOn, Stops };

    bool lock();
    void open();
    QString keyEntry(const QByteArray &name) const;
    QByteArray keyName(const QString &file) const;
    QByteArray contents(const QString &file) const;
    QStringList asides() const;
    void recover(const QString &file);
    void unlock(SecretRead result, const QByteArray &key);
    void startAnew();
    void setSilent(bool silent);
    void load();
    void save();
    void setAside();
    void clear();

    void newSignIn();
    void sessionChanged();
    void learnAccount();
    void assign();
    QString account() const;
    void send();
    // The clock alone makes an entry unsure or old: the pages hear of it here.
    void tellAged();
    void sendNext();
    // An earlier write to the same place still waits, or one to the same spot where either of the
    // two deletes: this one must not overtake it. Not an old one: it may never go.
    bool isHeld(const OutboxItem &item) const;
    // It may be in HealthLog, which no longer knows it again (OutboxCall::Known).
    bool isUnsure(const OutboxItem &item) const;
    // It says how something stood a while ago (OutboxCall::Known::Shortly).
    bool isOld(const OutboxItem &item) const;
    // Either: it does not go before the user has said so.
    bool hasAged(const OutboxItem &item) const { return isUnsure(item) || isOld(item); }
    void transmit(const OutboxCall &call, const QByteArray &id, const Session::Callback &done);
    void settle(const QByteArray &id, const ApiReply &reply, bool wasUncertain);
    // The calls that delete what the answer to a call says it added.
    static QList<OutboxCall> undoing(const OutboxCall &call, const ApiReply &reply);
    Run postpone(OutboxItem &item, const ApiReply &reply, bool wasUncertain);
    void later();
    OutboxItem *find(const QByteArray &id);

    Session *m_session;
    SecretStore *m_secrets;
    QString m_file;
    QByteArray m_key;
    QByteArray m_keyName;
    bool m_opening = false;
    bool m_silent = false;
    bool m_writeFailed = false;
    QFile m_lock; // open while this Kladde holds the queue

    std::function<QDateTime()> m_clock = [] { return QDateTime::currentDateTimeUtc(); };
    QList<OutboxItem> m_items;
    QByteArray m_signIn;
    QSet<QByteArray> m_passed; // tried in this run, wait for the next
    bool m_sending = false;
    QSet<QByteArray> m_aged; // as last told
    QTimer m_retry{this};
    // The pause of a keychain that did not answer; apart from the server's.
    QTimer m_askAgain{this};
};

} // namespace kladde
