#include "outbox.h"

#include "seal.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPointer>
#include <QSaveFile>
#include <QUuid>

#include <algorithm>
#include <utility>

namespace kladde {

namespace {

using State = OutboxItem::State;

const auto KeyName = QStringLiteral("outbox-key");
// Entered before the account had a name, then signed out: nobody's any more.
const auto NobodysAccount = QStringLiteral("?");

constexpr QLatin1StringView UnreadableSuffix(".unreadable");

constexpr int FirstRetryMs = 30 * 1000;
constexpr int LongestRetryMs = 15 * 60 * 1000;

QByteArray newId()
{
    return QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
}

} // namespace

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
        flush();
        m_retry.setInterval(next);
    });

    connect(session, &Session::generationChanged, this, &Outbox::sessionChanged);
    connect(session, &Session::stateChanged, this, &Outbox::learnAccount);
    // The user signed out: nothing of theirs stays (NF-02); the app asks before.
    connect(session, &Session::loggedOut, this, [this] {
        m_items.clear();
        m_account.clear();
        m_lost = false;
        QFile::remove(m_file);
        QFile::remove(m_file + UnreadableSuffix);
        Q_EMIT changed();
    });
    open();
}

// ── On disk ──

void Outbox::open()
{
    if (m_file.isEmpty() || !m_key.isEmpty() || m_opening) {
        return;
    }
    m_opening = true;
    m_secrets->read(KeyName, [self = QPointer(this)](bool ok, const QString &value) {
        if (self) {
            self->unlock(ok ? QByteArray::fromBase64(value.toLatin1()) : QByteArray());
        }
    });
}

void Outbox::unlock(const QByteArray &key)
{
    if (key.size() == SealKeyBytes) {
        m_opening = false;
        m_key = key;
        load();
        return;
    }

    // No key but a queue: the keychain did not answer. A new key would make the queue
    // unreadable for good, so it stays as it is and the next run asks again.
    if (QFile::exists(m_file)) {
        m_opening = false;
        Q_EMIT changed();
        return;
    }

    const QByteArray fresh = newSealKey();
    m_secrets->write(KeyName, QString::fromLatin1(fresh.toBase64()), [self = QPointer(this), fresh](bool ok) {
        if (!self) {
            return;
        }
        self->m_opening = false;
        if (ok) {
            self->m_key = fresh;
            self->save();
        }
        Q_EMIT self->changed();
    });
}

void Outbox::load()
{
    QFile file(m_file);
    if (file.open(QIODevice::ReadOnly)) {
        const std::optional<QByteArray> plain = unseal(m_key, file.readAll());
        file.close();
        const QJsonObject root = QJsonDocument::fromJson(plain.value_or(QByteArray())).object();
        if (root.isEmpty()) {
            // Not readable with its own key: put aside and said, not overwritten in silence.
            m_lost = true;
            QFile::remove(m_file + UnreadableSuffix);
            QFile::rename(m_file, m_file + UnreadableSuffix);
        }

        QList<OutboxItem> before;
        for (const QJsonValue &v : root.value(QLatin1String("items")).toArray()) {
            const QJsonObject o = v.toObject();
            OutboxItem item;
            item.id = o.value(QLatin1String("id")).toString().toLatin1();
            item.path = o.value(QLatin1String("path")).toString();
            item.body = o.value(QLatin1String("body"));
            item.about = o.value(QLatin1String("about")).toObject();
            item.account = o.value(QLatin1String("account")).toString();
            item.uncertain = o.value(QLatin1String("uncertain")).toBool();
            item.state = o.value(QLatin1String("refused")).toBool() ? State::Refused : State::Waiting;
            item.problemStatus = o.value(QLatin1String("problemStatus")).toInt();
            item.problem = o.value(QLatin1String("problem")).toString();
            before << item;
        }
        // What was entered while the keychain was asked comes after.
        m_items = before + m_items;
        if (m_account.isEmpty()) {
            m_account = root.value(QLatin1String("account")).toString();
        }
    }
    if (!m_items.isEmpty()) {
        save();
    }
    Q_EMIT changed();
    flush();
}

void Outbox::save()
{
    if (m_key.isEmpty()) {
        return;
    }
    QJsonArray items;
    for (const OutboxItem &item : std::as_const(m_items)) {
        items << QJsonObject{
            {QStringLiteral("id"), QString::fromLatin1(item.id)},
            {QStringLiteral("path"), item.path},
            {QStringLiteral("body"), item.body},
            {QStringLiteral("about"), item.about},
            {QStringLiteral("account"), item.account},
            {QStringLiteral("uncertain"), item.uncertain},
            {QStringLiteral("refused"), item.state == State::Refused},
            {QStringLiteral("problemStatus"), item.problemStatus},
            {QStringLiteral("problem"), item.problem},
        };
    }
    const QJsonObject root{{QStringLiteral("account"), m_account}, {QStringLiteral("items"), items}};
    const QByteArray sealed = seal(m_key, QJsonDocument(root).toJson(QJsonDocument::Compact));

    // Whole or not at all: a crash while writing leaves the last queue.
    QSaveFile file(m_file);
    m_writeFailed = sealed.isEmpty() || !file.open(QIODevice::WriteOnly) || file.write(sealed) != sealed.size()
        || !file.commit();
}

// ── Whose entries ──

QString Outbox::account() const
{
    if (!m_session->username().isEmpty()) {
        return m_session->server().toString() + QLatin1Char(' ') + m_session->username();
    }
    return m_sameSession ? m_account : QString();
}

void Outbox::sessionChanged()
{
    m_sameSession = false;
    m_sending = false;
    for (OutboxItem &item : m_items) {
        if (item.state == State::Sending) {
            item.state = State::Waiting;
        }
        if (item.account.isEmpty()) {
            item.account = NobodysAccount;
        }
    }
    save();
    Q_EMIT changed();
}

void Outbox::learnAccount()
{
    if (m_session->state() != Session::State::SignedIn) {
        return;
    }
    const QString now = account();
    if (!now.isEmpty() && now != m_account) {
        m_account = now;
        save();
    }
    m_sameSession = m_sameSession || !now.isEmpty();

    // Entered before the server had said who this is.
    for (OutboxItem &item : m_items) {
        if (item.account.isEmpty()) {
            item.account = now;
        }
    }
    Q_EMIT changed();
    flush();
}

// ── What waits ──

QList<OutboxItem> Outbox::items() const
{
    QList<OutboxItem> out = m_items;
    const QString mine = account();
    for (OutboxItem &item : out) {
        if (!mine.isEmpty() && !item.account.isEmpty() && item.account != mine) {
            item.state = State::Foreign;
        }
    }
    return out;
}

OutboxItem *Outbox::find(const QByteArray &id)
{
    const auto it = std::find_if(m_items.begin(), m_items.end(), [&](const OutboxItem &i) { return i.id == id; });
    return it == m_items.end() ? nullptr : &*it;
}

void Outbox::add(const QString &path, const QJsonValue &body, const QJsonObject &about)
{
    OutboxItem item;
    item.id = newId();
    item.path = path;
    item.body = body;
    item.about = about;
    item.account = account();
    m_items << item;
    save();
    Q_EMIT changed();
    m_retry.setInterval(FirstRetryMs);
    flush();
}

void Outbox::discard(const QByteArray &id)
{
    const auto gone = m_items.removeIf([&](const OutboxItem &i) { return i.id == id && i.state != State::Sending; });
    if (gone > 0) {
        save();
        Q_EMIT changed();
    }
}

void Outbox::retry(const QByteArray &id)
{
    OutboxItem *item = find(id);
    if (!item || item->state != State::Refused) {
        return;
    }
    item->id = newId();
    item->state = State::Waiting;
    save();
    Q_EMIT changed();
    flush();
}

// ── Sending ──

void Outbox::flush()
{
    open();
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
        return i.state == State::Waiting && i.account == mine && !mine.isEmpty() && !m_passed.contains(i.id);
    });
    if (next == m_items.end()) {
        later();
        return;
    }

    // Noted before it goes: after a crash nobody knows whether it arrived.
    const bool wasUncertain = std::exchange(next->uncertain, true);
    next->state = State::Sending;
    m_sending = true;
    save();
    Q_EMIT changed();
    m_session->post(next->path, next->body,
                    [this, self = QPointer(this), id = next->id, wasUncertain, g = m_session->generation()](const ApiReply &r) {
                        if (self && g == m_session->generation()) {
                            settle(id, r, wasUncertain);
                        }
                    },
                    next->id);
}

void Outbox::settle(const QByteArray &id, const ApiReply &reply, bool wasUncertain)
{
    m_sending = false;
    OutboxItem *item = find(id);
    if (!item) {
        return;
    }

    Run run = Run::GoesOn;
    const Verdict verdict = reply.verdict();
    if (verdict == Verdict::Done) {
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
    }
    save();
    Q_EMIT changed();
    if (verdict == Verdict::Done) {
        Q_EMIT sent();
    }

    if (run == Run::GoesOn) {
        sendNext();
    } else {
        later();
    }
}

Outbox::Run Outbox::postpone(OutboxItem &item, const ApiReply &reply, bool wasUncertain)
{
    item.state = State::Waiting;
    item.uncertain = wasUncertain || !reply.neverSent;
    m_passed << item.id;
    // A server error may be about this one entry; without an answer the others fare no better.
    constexpr int HttpServerError = 500;
    return reply.status >= HttpServerError ? Run::GoesOn : Run::Stops;
}

void Outbox::later()
{
    const bool waits = std::any_of(m_items.begin(), m_items.end(), [](const OutboxItem &i) { return i.state == State::Waiting; });
    if (waits) {
        m_retry.start();
    }
}

} // namespace kladde
