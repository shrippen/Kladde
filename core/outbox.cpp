#include "outbox.h"

#include "seal.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPointer>
#include <QSaveFile>
#include <QUuid>

#include <algorithm>
#include <utility>

#include <sys/file.h>

namespace kladde {

namespace {

using State = OutboxItem::State;

const auto KnownKey = QStringLiteral("known");
const auto UndoKey = QStringLiteral("undo");
const auto KeyEntry = QStringLiteral("outbox-key-");

constexpr QLatin1StringView UnreadableSuffix(".unreadable");
constexpr QLatin1StringView SignInSuffix(".signin");
constexpr QLatin1StringView LockSuffix(".lock");

constexpr int HttpNotFound = 404;
constexpr qint64 KeyKnownSeconds = 23 * 3600; // HealthLog's 24 hours, with a margin for its clock
constexpr qint64 ShortlySeconds = 10 * 60;
constexpr int FirstRetryMs = 30 * 1000;
constexpr int LongestRetryMs = 15 * 60 * 1000;

const QHash<OutboxCall::Verb, QString> &verbNames()
{
    static const QHash<OutboxCall::Verb, QString> names{{OutboxCall::Verb::Post, QStringLiteral("POST")},
                                                        {OutboxCall::Verb::Put, QStringLiteral("PUT")},
                                                        {OutboxCall::Verb::Patch, QStringLiteral("PATCH")},
                                                        {OutboxCall::Verb::Delete, QStringLiteral("DELETE")}};
    return names;
}

const QHash<OutboxCall::Known, QString> &knownNames()
{
    static const QHash<OutboxCall::Known, QString> names{{OutboxCall::Known::Always, QStringLiteral("always")},
                                                         {OutboxCall::Known::ForADay, QStringLiteral("forADay")},
                                                         {OutboxCall::Known::Shortly, QStringLiteral("shortly")}};
    return names;
}

QByteArray newId()
{
    return QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
}

QList<OutboxItem> parseItems(const QByteArray &plain)
{
    QList<OutboxItem> out;
    for (const QJsonValue &v : QJsonDocument::fromJson(plain).array()) {
        out << OutboxItem::fromJson(v.toObject());
    }
    return out;
}

} // namespace

bool OutboxItem::deletes() const
{
    return takingBack || std::any_of(calls.begin(), calls.end(), [](const OutboxCall &c) { return c.verb == OutboxCall::Verb::Delete; });
}

OutboxItem OutboxItem::fromJson(const QJsonObject &o)
{
    OutboxItem item;
    item.id = o.value(QLatin1String("id")).toString().toLatin1();
    for (const QJsonValue &v : o.value(QLatin1String("calls")).toArray()) {
        const QString verb = v[QLatin1String("verb")].toString();
        item.calls << OutboxCall{verbNames().key(verb), v[QLatin1String("path")].toString(), v[QLatin1String("body")],
                                  knownNames().key(v[KnownKey].toString(), OutboxCall::Known::Always),
                                  v[UndoKey].toBool() ? OutboxCall::Undo::ById : OutboxCall::Undo::None};
    }
    item.about = o.value(QLatin1String("about")).toObject();
    item.spot = o.value(QLatin1String("spot")).toString();
    item.account = o.value(QLatin1String("account")).toString();
    item.signIn = o.value(QLatin1String("signIn")).toString().toLatin1();
    item.uncertain = o.value(QLatin1String("uncertain")).toBool();
    item.takingBack = o.value(QLatin1String("takingBack")).toBool();
    item.triedAt = QDateTime::fromString(o.value(QLatin1String("triedAt")).toString(), Qt::ISODateWithMs);
    item.addedAt = QDateTime::fromString(o.value(QLatin1String("addedAt")).toString(), Qt::ISODateWithMs);
    item.state = o.value(QLatin1String("refused")).toBool() ? State::Refused : State::Waiting;
    item.problemStatus = o.value(QLatin1String("problemStatus")).toInt();
    item.problem = o.value(QLatin1String("problem")).toString();
    return item;
}

QJsonObject OutboxItem::toJson() const
{
    QJsonArray sent;
    for (const OutboxCall &call : calls) {
        sent << QJsonObject{{QStringLiteral("verb"), verbNames().value(call.verb)},
                            {QStringLiteral("path"), call.path},
                            {QStringLiteral("body"), call.body},
                            {KnownKey, knownNames().value(call.known)},
                            {UndoKey, call.undo == OutboxCall::Undo::ById}};
    }
    return {
        {QStringLiteral("id"), QString::fromLatin1(id)},
        {QStringLiteral("calls"), sent},
        {QStringLiteral("about"), about},
        {QStringLiteral("spot"), spot},
        {QStringLiteral("account"), account},
        {QStringLiteral("signIn"), QString::fromLatin1(signIn)},
        {QStringLiteral("uncertain"), uncertain},
        {QStringLiteral("takingBack"), takingBack},
        {QStringLiteral("triedAt"), triedAt.toUTC().toString(Qt::ISODateWithMs)},
        {QStringLiteral("addedAt"), addedAt.toUTC().toString(Qt::ISODateWithMs)},
        {QStringLiteral("refused"), state == State::Refused},
        {QStringLiteral("problemStatus"), problemStatus},
        {QStringLiteral("problem"), problem},
    };
}

bool OutboxItem::undoneThere() const
{
    return ours && uncertain && !takingBack && state == State::Waiting && calls.size() == 1 && calls.first().undo == OutboxCall::Undo::ById;
}

Outbox::Outbox(Session *session, SecretStore *secrets, const QString &file, QObject *parent)
    : QObject(parent)
    , m_session(session)
    , m_secrets(secrets)
    , m_file(file)
{
    m_retry.setSingleShot(true);
    m_retry.setInterval(FirstRetryMs);
    connect(&m_retry, &QTimer::timeout, this, [this] {
        const int next = std::min(m_retry.interval() * 2, LongestRetryMs);
        resume();
        m_retry.setInterval(next);
    });
    m_askAgain.setSingleShot(true);
    m_askAgain.setInterval(FirstRetryMs);
    connect(&m_askAgain, &QTimer::timeout, this, [this] {
        m_askAgain.setInterval(std::min(m_askAgain.interval() * 2, LongestRetryMs));
        // Without anything to keep, no prompt out of the blue.
        if (locked() || !m_items.isEmpty()) {
            open();
        }
    });

    connect(session, &Session::generationChanged, this, &Outbox::sessionChanged);
    connect(session, &Session::stateChanged, this, &Outbox::learnAccount);
    // The user signed out: nothing of theirs stays (NF-02); the app asks before.
    connect(session, &Session::loggedOut, this, &Outbox::clear);

    QFile signIn(m_file + SignInSuffix);
    if (!m_file.isEmpty() && signIn.open(QIODevice::ReadOnly)) {
        m_signIn = signIn.readAll();
    }
    if (m_signIn.isEmpty()) {
        newSignIn();
    }
    open();
}

// ── On disk ──

// Two windows on the desktop: the second would write over what the first one keeps. The
// system frees the lock with the process, however it ends; QLockFile compares process
// numbers, which mean nothing in a Flatpak and little on Android.
bool Outbox::lock()
{
    if (m_lock.isOpen()) {
        return true;
    }
    m_lock.setFileName(m_file + LockSuffix);
    if (!m_lock.open(QIODevice::WriteOnly)) {
        return false;
    }
    if (::flock(m_lock.handle(), LOCK_EX | LOCK_NB) != 0) {
        m_lock.close();
        return false;
    }
    return true;
}

void Outbox::open()
{
    if (m_file.isEmpty() || !m_key.isEmpty() || m_opening) {
        return;
    }
    if (!lock()) {
        return;
    }

    m_opening = true;
    m_keyName = keyName(m_file);
    if (m_keyName.isEmpty()) {
        startAnew();
        return;
    }
    m_secrets->read(keyEntry(m_keyName), [self = QPointer(this)](SecretRead result, const QString &value) {
        if (self) {
            self->unlock(result, QByteArray::fromBase64(value.toLatin1()));
        }
    });
}

QString Outbox::keyEntry(const QByteArray &name) const
{
    return KeyEntry + QString::fromLatin1(name);
}

QByteArray Outbox::keyName(const QString &file) const
{
    QFile in(file);
    return in.open(QIODevice::ReadOnly) ? in.readLine().trimmed() : QByteArray();
}

// The sealed queue, empty when nothing waits.
QByteArray Outbox::contents(const QString &file) const
{
    QFile in(file);
    if (!in.open(QIODevice::ReadOnly)) {
        return {};
    }
    in.readLine();
    return in.readAll();
}

void Outbox::unlock(SecretRead result, const QByteArray &key)
{
    setSilent(result == SecretRead::NoAnswer);
    if (m_silent) {
        m_opening = false;
        Q_EMIT changed();
        return;
    }
    if (result == SecretRead::Found && key.size() == SealKeyBytes) {
        m_opening = false;
        m_key = key;
        load();
        return;
    }
    setAside();
    startAnew();
}

void Outbox::setSilent(bool silent)
{
    m_silent = silent;
    if (silent) {
        m_askAgain.start();
        return;
    }
    m_askAgain.stop();
    m_askAgain.setInterval(FirstRetryMs);
}

void Outbox::startAnew()
{
    const QByteArray fresh = newSealKey();
    m_keyName = newId();
    m_secrets->write(keyEntry(m_keyName), QString::fromLatin1(fresh.toBase64()), [self = QPointer(this), fresh](bool ok) {
        if (!self) {
            return;
        }
        self->m_opening = false;
        self->setSilent(!ok);
        if (ok) {
            self->m_key = fresh;
            self->load();
        }
        Q_EMIT self->changed();
    });
}

void Outbox::setAside()
{
    if (contents(m_file).isEmpty()) {
        QFile::remove(m_file);
        return;
    }
    QFile::rename(m_file, m_file + QLatin1Char('.') + QString::fromLatin1(keyName(m_file)) + UnreadableSuffix);
}

QStringList Outbox::asides() const
{
    if (m_file.isEmpty()) {
        return {};
    }
    const QFileInfo queue(m_file);
    QStringList out;
    const QStringList names = queue.dir().entryList({queue.fileName() + QStringLiteral(".*") + UnreadableSuffix}, QDir::Files);
    for (const QString &name : names) {
        out << queue.dir().filePath(name);
    }
    return out;
}

// Its key may be there again: the prompt was only cancelled last time.
void Outbox::recover(const QString &file)
{
    const QByteArray name = keyName(file);
    m_secrets->read(keyEntry(name), [this, self = QPointer(this), file, name](SecretRead result, const QString &value) {
        if (!self || result != SecretRead::Found || !QFile::exists(file)) {
            return;
        }
        const std::optional<QByteArray> plain = unseal(QByteArray::fromBase64(value.toLatin1()), contents(file));
        if (!plain) {
            return;
        }
        QList<OutboxItem> before = parseItems(*plain);
        // After a crash just before the file went they are in both.
        before.removeIf([this](const OutboxItem &i) { return find(i.id) != nullptr; });
        m_items = before + m_items;
        assign();
        save();
        // Only once they are safe in the queue of today.
        if (!m_writeFailed) {
            QFile::remove(file);
            m_secrets->remove(keyEntry(name), [](bool) {});
        }
        Q_EMIT changed();
        flush();
    });
}

bool Outbox::locked() const
{
    return m_key.isEmpty() && !m_file.isEmpty() && !contents(m_file).isEmpty();
}

bool Outbox::lost() const
{
    return !asides().isEmpty();
}

void Outbox::discardLost()
{
    for (const QString &file : asides()) {
        m_secrets->remove(keyEntry(keyName(file)), [](bool) {});
        QFile::remove(file);
    }
    Q_EMIT changed();
}

void Outbox::clear()
{
    m_items.clear();
    discardLost();
    if (m_key.isEmpty()) {
        QFile::remove(m_file);
    }
    save();
    Q_EMIT changed();
}

void Outbox::load()
{
    const QByteArray sealed = contents(m_file);
    if (!sealed.isEmpty()) {
        const std::optional<QByteArray> plain = unseal(m_key, sealed);
        if (!plain) {
            // Damaged: it keeps its key, the new queue gets another.
            m_key.clear();
            m_opening = true;
            setAside();
            startAnew();
            return;
        }
        // What was entered while the keychain was asked comes after.
        m_items = parseItems(*plain) + m_items;
    }
    assign();
    save();
    Q_EMIT changed();
    for (const QString &file : asides()) {
        recover(file);
    }
    flush();
}

void Outbox::save()
{
    if (m_key.isEmpty()) {
        return;
    }

    QByteArray sealed;
    if (!m_items.isEmpty()) {
        QJsonArray items;
        for (const OutboxItem &item : std::as_const(m_items)) {
            items << item.toJson();
        }
        sealed = seal(m_key, QJsonDocument(items).toJson(QJsonDocument::Compact));
    }
    const QByteArray all = m_keyName + '\n' + sealed;

    // Whole or not at all: a crash while writing leaves the last queue.
    QSaveFile file(m_file);
    m_writeFailed = (sealed.isEmpty() && !m_items.isEmpty()) || !file.open(QIODevice::WriteOnly) || file.write(all) != all.size()
        || !file.commit();
}

// ── Whose entries ──

QString Outbox::account() const
{
    // The id, not the name: an admin can rename a user.
    const QString id = m_session->userId();
    return id.isEmpty() ? QString() : m_session->server().toString() + QLatin1Char(' ') + id;
}

void Outbox::newSignIn()
{
    m_signIn = newId();
    if (m_file.isEmpty()) {
        return;
    }
    // Not writable: better no number than the last one, which would be somebody else's.
    const QString name = m_file + SignInSuffix;
    QFile::remove(name);
    QSaveFile file(name);
    if (file.open(QIODevice::WriteOnly)) {
        file.write(m_signIn);
        file.commit();
    }
}

void Outbox::sessionChanged()
{
    newSignIn();
    m_sending = false;
    for (OutboxItem &item : m_items) {
        if (item.state == State::Sending) {
            item.state = State::Waiting;
        }
    }
    Q_EMIT changed();
}

void Outbox::learnAccount()
{
    if (m_session->state() != Session::State::SignedIn) {
        return;
    }
    assign();
    save();
    Q_EMIT changed();
    flush();
}

void Outbox::assign()
{
    const QString mine = account();
    for (OutboxItem &item : m_items) {
        if (item.account.isEmpty() && item.signIn == m_signIn) {
            item.account = mine;
        }
    }
}

// ── What waits ──

QList<OutboxItem> Outbox::items() const
{
    QList<OutboxItem> out = m_items;
    const QString mine = account();
    for (OutboxItem &item : out) {
        item.ours = item.signIn == m_signIn || (!mine.isEmpty() && item.account == mine);
        if (item.account.isEmpty() && item.signIn != m_signIn) {
            item.state = State::Unassigned;
        } else if (!mine.isEmpty() && !item.account.isEmpty() && item.account != mine) {
            item.state = State::Foreign;
        } else if (hasAged(item)) {
            item.state = isOld(item) ? State::Old : State::Unsure;
        }
    }
    return out;
}

OutboxItem *Outbox::find(const QByteArray &id)
{
    const auto it = std::find_if(m_items.begin(), m_items.end(), [&](const OutboxItem &i) { return i.id == id; });
    return it == m_items.end() ? nullptr : &*it;
}

void Outbox::add(const QList<OutboxCall> &calls, const QJsonObject &about, const QString &spot)
{
    OutboxItem item;
    item.id = newId();
    item.calls = calls;
    item.about = about;
    item.spot = spot;
    item.account = account();
    item.signIn = m_signIn;
    item.addedAt = m_clock();
    m_items << item;
    save();
    Q_EMIT changed();
    m_retry.setInterval(FirstRetryMs);
    flush();
}

void Outbox::discard(const QByteArray &id)
{
    OutboxItem *item = find(id);
    if (!item || item->state == State::Sending) {
        return;
    }
    const QList<OutboxItem> all = items();
    if (std::any_of(all.begin(), all.end(), [&id](const OutboxItem &i) { return i.id == id && i.undoneThere(); })) {
        item->takingBack = true;
        save();
        Q_EMIT changed();
        flush();
        return;
    }
    const OutboxItem gone = *item;
    m_items.removeIf([&id](const OutboxItem &i) { return i.id == id; });
    save();
    Q_EMIT discarded(gone);
    Q_EMIT changed();
}

void Outbox::retry(const QByteArray &id)
{
    OutboxItem *item = find(id);
    const bool unassigned = item && item->account.isEmpty() && item->signIn != m_signIn;
    if (!item || item->takingBack || (item->state != State::Refused && !unassigned && !hasAged(*item))) {
        return;
    }
    if (unassigned) {
        item->account = account();
        item->signIn = m_signIn;
    }
    // The answer to the new key says nothing of the first try: nothing to delete that one by.
    if (item->uncertain && item->calls.value(0).known == OutboxCall::Known::ForADay) {
        item->calls.first().undo = OutboxCall::Undo::None;
    }
    item->id = newId();
    item->triedAt = {};
    item->addedAt = m_clock();
    item->state = State::Waiting;
    save();
    Q_EMIT changed();
    flush();
}

// ── Sending ──

void Outbox::resume()
{
    if (!m_askAgain.isActive()) {
        open();
    }
    send();
}

void Outbox::flush()
{
    open();
    send();
}

void Outbox::tellAged()
{
    QSet<QByteArray> aged;
    for (const OutboxItem &item : std::as_const(m_items)) {
        if (hasAged(item)) {
            aged << item.id;
        }
    }
    if (std::exchange(m_aged, aged) != aged) {
        Q_EMIT changed();
    }
}

void Outbox::send()
{
    tellAged();
    if (m_sending || m_session->state() != Session::State::SignedIn) {
        return;
    }
    m_retry.stop();
    m_passed.clear();
    if (account().isEmpty() && !m_items.isEmpty()) {
        // Nobody has said yet who this is: any call that works brings the name (learnAccount).
        m_session->get(QStringLiteral("/api/version"), [](const ApiReply &) {});
    }
    sendNext();
}

void Outbox::sendNext()
{
    const QString mine = account();
    const auto next = std::find_if(m_items.begin(), m_items.end(), [&](const OutboxItem &i) {
        return i.state == State::Waiting && i.account == mine && !mine.isEmpty() && !m_passed.contains(i.id) && !isHeld(i) && !hasAged(i);
    });
    if (next == m_items.end()) {
        later();
        return;
    }

    // Noted before it goes: after a crash nobody knows whether it arrived.
    const bool wasUncertain = std::exchange(next->uncertain, true);
    if (!wasUncertain || !next->triedAt.isValid()) {
        next->triedAt = m_clock();
    }
    next->state = State::Sending;
    m_sending = true;
    save();
    Q_EMIT changed();
    transmit(next->calls.value(0), next->id, [this, self = QPointer(this), id = next->id, wasUncertain, g = m_session->generation()](const ApiReply &r) {
        if (self && g == m_session->generation()) {
            settle(id, r, wasUncertain);
        }
    });
}

bool Outbox::isHeld(const OutboxItem &item) const
{
    // A POST adds something new, whatever went before. Only a deletion at its spot goes first:
    // sent once more after it, it would take the new one; and so for a restoration before a
    // deletion.
    QSet<QString> places;
    for (const OutboxCall &call : item.calls) {
        if (call.verb != OutboxCall::Verb::Post) {
            places << call.path;
        }
    }
    for (const OutboxItem &earlier : m_items) {
        if (earlier.id == item.id) {
            break;
        }
        const bool same = std::any_of(earlier.calls.begin(), earlier.calls.end(), [&](const OutboxCall &c) {
            return places.contains(c.path);
        });
        const bool there = !item.spot.isEmpty() && earlier.spot == item.spot && (earlier.deletes() || item.deletes());
        if ((same || there) && earlier.state == State::Waiting && earlier.account == item.account && !isOld(earlier)) {
            return true;
        }
    }
    return false;
}

bool Outbox::isUnsure(const OutboxItem &item) const
{
    if (item.state != State::Waiting || !item.uncertain || !item.triedAt.isValid() || item.calls.value(0).known != OutboxCall::Known::ForADay) {
        return false;
    }
    // A clock set back tells nothing either.
    const qint64 ago = item.triedAt.secsTo(m_clock());
    return ago < 0 || ago > KeyKnownSeconds;
}

bool Outbox::isOld(const OutboxItem &item) const
{
    if (item.state != State::Waiting || item.calls.value(0).known != OutboxCall::Known::Shortly) {
        return false;
    }
    const qint64 ago = item.addedAt.secsTo(m_clock());
    return !item.addedAt.isValid() || ago < 0 || ago > ShortlySeconds;
}

void Outbox::transmit(const OutboxCall &call, const QByteArray &id, const Session::Callback &done)
{
    switch (call.verb) {
    case OutboxCall::Verb::Post:
        m_session->post(call.path, call.body, done, id);
        return;
    case OutboxCall::Verb::Put:
        m_session->put(call.path, call.body.toObject(), done);
        return;
    case OutboxCall::Verb::Patch:
        m_session->patch(call.path, call.body.toObject(), done);
        return;
    case OutboxCall::Verb::Delete:
        m_session->remove(call.path, done);
        return;
    }
}

void Outbox::settle(const QByteArray &id, const ApiReply &reply, bool wasUncertain)
{
    m_sending = false;
    OutboxItem *item = find(id);
    if (!item) {
        return;
    }

    Run run = Run::GoesOn;
    const bool gone = reply.status == HttpNotFound && item->calls.value(0).verb == OutboxCall::Verb::Delete;
    const Verdict verdict = reply.verdict() == Verdict::Refused && gone ? Verdict::Done : reply.verdict();
    if (verdict == Verdict::Done && item->takingBack) {
        item->calls << undoing(item->calls.first(), reply);
    }
    OutboxItem tried = *item;
    const bool more = item->calls.size() > 1;
    if (verdict == Verdict::Done && more) {
        item->calls.removeFirst();
        item->state = State::Waiting;
        item->uncertain = true; // a part of it is there
    } else if (verdict == Verdict::Done) {
        m_items.removeIf([&](const OutboxItem &i) { return i.id == id; });
        m_retry.setInterval(FirstRetryMs);
    } else {
        item->problemStatus = reply.status;
        item->problem = reply.error();
        if (verdict == Verdict::Refused) {
            item->state = State::Refused;
            item->uncertain = wasUncertain;
        } else {
            run = postpone(*item, reply, wasUncertain);
        }
        tried = *item;
    }
    save();
    Q_EMIT changed();
    if (verdict == Verdict::Done && !more) {
        Q_EMIT sent(tried);
    }
    if (verdict == Verdict::Refused) {
        Q_EMIT refused(tried);
    }

    if (run == Run::GoesOn) {
        sendNext();
    } else {
        later();
    }
}

QList<OutboxCall> Outbox::undoing(const OutboxCall &call, const ApiReply &reply)
{
    QList<OutboxCall> out;
    if (call.undo != OutboxCall::Undo::ById) {
        return out;
    }
    // One entry, or a list of them (systolic, diastolic, pulse).
    const QJsonValue data = reply.root.value(QLatin1String("data"));
    const QJsonArray added = data.isArray() ? data.toArray() : QJsonArray{data};
    for (const QJsonValue &entry : added) {
        const QString id = entry[QLatin1String("id")].toString();
        if (!id.isEmpty()) {
            out << OutboxCall{OutboxCall::Verb::Delete, call.path + QLatin1Char('/') + id, {}};
        }
    }
    return out;
}

Outbox::Run Outbox::postpone(OutboxItem &item, const ApiReply &reply, bool wasUncertain)
{
    item.state = State::Waiting;
    item.uncertain = wasUncertain || !reply.neverSent;
    m_passed << item.id;
    // A server error may be about this one entry; without an answer to it (also when only
    // the session could not be renewed) the others fare no better.
    constexpr int HttpServerError = 500;
    return !reply.neverSent && reply.status >= HttpServerError ? Run::GoesOn : Run::Stops;
}

void Outbox::later()
{
    const bool waits = std::any_of(m_items.begin(), m_items.end(), [this](const OutboxItem &i) { return i.state == State::Waiting && !hasAged(i); });
    if (waits) {
        m_retry.start();
    }
}

} // namespace kladde
