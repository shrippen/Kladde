#include "cache.h"

#include "seal.h"

#include <QFile>
#include <QJsonDocument>
#include <QPointer>
#include <QSaveFile>

#include <utility>

namespace kladde {

namespace {

const auto KeyEntry = QStringLiteral("cache-key");

} // namespace

Cache::Cache(Session *session, SecretStore *secrets, const QString &file, QObject *parent)
    : QObject(parent)
    , m_session(session)
    , m_secrets(secrets)
    , m_file(file)
{
    // Another sign-in, or none: what was the last user's goes (NF-02).
    connect(session, &Session::generationChanged, this, &Cache::clear);
    connect(session, &Session::signedOutByServer, this, &Cache::clear);
    // Refused in a background run.
    connect(session, &Session::foundNobody, this, &Cache::clear);
    open();
}

void Cache::open()
{
    if (m_file.isEmpty()) {
        return;
    }
    m_opening = true;
    m_secrets->read(KeyEntry, [self = QPointer(this)](SecretRead result, const QString &value) {
        if (!self) {
            return;
        }
        self->m_opening = false;
        const QByteArray key = QByteArray::fromBase64(value.toLatin1());
        if (result == SecretRead::Found && key.size() == SealKeyBytes) {
            self->load(key);
        } else if (result != SecretRead::NoAnswer) {
            self->startAnew();
        }
        self->m_waiting.clear();
    });
}

// The answers of this start are newer than the file's.
void Cache::load(const QByteArray &key)
{
    m_key = key;
    QFile file(m_file);
    const std::optional<QByteArray> plain = file.open(QIODevice::ReadOnly) ? unseal(m_key, file.readAll()) : std::nullopt;
    const QJsonObject all = QJsonDocument::fromJson(plain.value_or(QByteArray())).object();
    for (auto it = all.begin(); it != all.end(); ++it) {
        const QJsonObject entry = it.value().toObject();
        const QDateTime at = QDateTime::fromString(entry.value(QLatin1String("at")).toString(), Qt::ISODateWithMs);
        if (at.isValid() && !m_entries.contains(it.key())) {
            m_entries.insert(it.key(), {at, entry.value(QLatin1String("data")).toObject()});
        }
    }
    save();
    Q_EMIT replaced();
    for (const Waiting &w : std::exchange(m_waiting, {})) {
        if (const auto answer = kept(w.path)) {
            w.done(*answer);
        }
    }
}

// No key, or no longer: the file is of no use without it.
void Cache::startAnew()
{
    const QByteArray fresh = newSealKey();
    m_secrets->write(KeyEntry, QString::fromLatin1(fresh.toBase64()), [self = QPointer(this), fresh](bool ok) {
        if (self && ok) {
            self->m_key = fresh;
            self->save();
        }
    });
}

quint64 Cache::moment()
{
    static quint64 last = 0;
    return ++last;
}

void Cache::get(const QString &path, const Done &done)
{
    if (m_opening) {
        m_waiting << Waiting{++m_asked, path, done};
    }
    if (const auto answer = kept(path)) {
        done(*answer);
    }

    m_session->get(path, [this, self = QPointer(this), path, done, id = m_asked, epoch = m_epoch,
                          asked = moment()](const ApiReply &r) {
        const ApiReply reply = r.trusted();
        if (self && reply.ok() && epoch == m_epoch) {
            m_waiting.removeIf([id](const Waiting &w) { return w.id == id; });
            store(path, reply, asked);
        }
        done({reply, {}, asked});
    });
}

void Cache::keep(const QString &path, const ApiReply &reply)
{
    if (m_session->isOpen() && reply.trusted().ok()) {
        store(path, reply, moment());
    }
}

void Cache::put(const QString &name, const QJsonObject &data)
{
    m_entries.insert(name, {QDateTime::currentDateTimeUtc(), data});
    save();
}

void Cache::store(const QString &path, const ApiReply &reply, quint64 asked)
{
    m_entries.insert(path, {QDateTime::currentDateTimeUtc(), reply.data().toObject(), asked});
    save();
}

std::optional<Cache::Answer> Cache::kept(const QString &path) const
{
    const auto entry = m_entries.constFind(path);
    if (entry == m_entries.cend()) {
        return {};
    }
    constexpr int HttpOk = 200;
    ApiReply reply;
    reply.status = HttpOk;
    reply.root = {{QStringLiteral("data"), entry->data}};
    return Answer{reply, entry->at, entry->asked};
}

void Cache::save()
{
    if (m_key.isEmpty() || m_entries.isEmpty()) {
        return;
    }
    QJsonObject all;
    for (auto it = m_entries.cbegin(); it != m_entries.cend(); ++it) {
        all.insert(it.key(), QJsonObject{{QStringLiteral("at"), it->at.toString(Qt::ISODateWithMs)}, {QStringLiteral("data"), it->data}});
    }
    // Whole or not at all. A full disk costs the kept values, nothing else.
    QSaveFile file(m_file);
    if (file.open(QIODevice::WriteOnly)) {
        file.write(seal(m_key, QJsonDocument(all).toJson(QJsonDocument::Compact)));
        file.commit();
    }
}

void Cache::clear()
{
    ++m_epoch;
    m_entries.clear();
    m_waiting.clear();
    if (!m_file.isEmpty()) {
        QFile::remove(m_file);
    }
    Q_EMIT replaced();
}

} // namespace kladde
