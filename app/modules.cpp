#include "modules.h"

#include "errors.h"

#include <QJsonObject>

using kladde::ApiReply;
using kladde::Session;

namespace {

const auto Path = QStringLiteral("/api/auth/me/modules");

} // namespace

Modules::Modules(Session *session, QObject *parent)
    : QObject(parent)
    , m_session(session)
{
    // Another user, another choice: the last one's goes, and so does an answer under way.
    connect(session, &Session::generationChanged, this, [this] {
        ++m_request;
        m_off.clear();
        m_busy = false;
        m_error.clear();
        Q_EMIT changed();
    });
    connect(session, &Session::stateChanged, this, [this] {
        if (m_session->state() == Session::State::SignedIn)
            reload();
    });
}

QVariantList Modules::list() const
{
    QVariantList out;
    for (kladde::Module m : kladde::allModules()) {
        out << QVariantMap{
            {QStringLiteral("module"), QVariant::fromValue(m)},
            {QStringLiteral("key"), kladde::moduleKey(m)},
            {QStringLiteral("on"), isOn(m)},
        };
    }
    return out;
}

bool Modules::shows(const QString &metricKind) const
{
    const auto module = kladde::moduleOf(metricKind);
    return !module || isOn(*module);
}

bool Modules::shows(kladde::EntryKind kind) const
{
    const auto module = kladde::moduleOf(kind);
    return !module || isOn(*module);
}

void Modules::reload()
{
    // A change under way brings the new state itself.
    if (m_busy)
        return;
    m_session->get(Path, [this, request = ++m_request](const ApiReply &r) {
        if (request == m_request)
            take(r);
    });
}

void Modules::set(kladde::Module module, kladde::ModuleState state)
{
    if (m_busy)
        return;
    m_busy = true;
    Q_EMIT changed();
    m_session->patch(Path, kladde::moduleBody(module, state), [=, this, request = ++m_request](const ApiReply &r) {
        if (request != m_request)
            return;
        m_busy = false;
        take(r);
        if (r.ok() && isOn(module) != (state == kladde::ModuleState::On)) {
            m_error = tr("HealthLog did not change this. The server's operator may have switched the module off.");
            Q_EMIT changed();
        }
    });
}

void Modules::take(const ApiReply &reply)
{
    const QSet<kladde::Module> before = m_off;
    if (reply.ok()) {
        m_off = kladde::parseModulesOff(reply.data().toObject());
        m_error.clear();
    } else {
        m_error = Errors::describe(reply);
    }
    // Also after a refusal: the switch in the list goes back to what holds.
    Q_EMIT changed();
    if (!m_off.contains(before)) {
        Q_EMIT turnedOn();
    }
}
