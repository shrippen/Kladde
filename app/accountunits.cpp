#include "accountunits.h"

namespace {

const QStringList Paths{QStringLiteral("/api/auth/me/unit-preference"), QStringLiteral("/api/auth/me/glucose-unit")};

} // namespace

AccountUnits::AccountUnits(kladde::Session *session, kladde::Cache *cache, QObject *parent)
    : QObject(parent)
    , m_cache(cache)
{
    // Another user, another choice.
    connect(session, &kladde::Session::generationChanged, this, [this] {
        ++m_request;
        m_answers = {};
        set({});
    });
    connect(session, &kladde::Session::opened, this, &AccountUnits::reload);
}

void AccountUnits::reload()
{
    ++m_request;
    for (const QString &path : Paths) {
        m_cache->get(path, [this, request = m_request](const kladde::Cache::Answer &answer) {
            // Without an answer the last one holds.
            if (request != m_request || !answer.reply.ok()) {
                return;
            }
            const QJsonObject data = answer.reply.data().toObject();
            for (auto it = data.begin(); it != data.end(); ++it) {
                m_answers.insert(it.key(), it.value());
            }
            set(kladde::parseUnits(m_answers));
        });
    }
}

void AccountUnits::set(const kladde::Units &units)
{
    if (units == m_units) {
        return;
    }
    m_units = units;
    Q_EMIT changed();
}
