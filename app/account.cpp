#include "account.h"
#include "errors.h"
#include "syncbridge.h"

#include <QDesktopServices>
#include <QJsonObject>
#include <QSettings>
#include <QUuid>

using kladde::ApiReply;
using kladde::Session;

namespace {

const auto ServerKey = QStringLiteral("server");
const auto DeviceKey = QStringLiteral("deviceId");
// The scheme HealthLog sends a sign-in in the browser back to (fixed on the server).
const auto CallbackScheme = QStringLiteral("healthlog");

// Where the browser's return reaches the app: Android routes healthlog:// to it (manifest).
// Linux has no handler yet.
#ifdef Q_OS_ANDROID
constexpr bool BrowserCallback = true;
#else
constexpr bool BrowserCallback = false;
#endif

} // namespace

Account::Account(kladde::SecretStore *secrets, SyncBridge *sync, QObject *parent)
    : QObject(parent)
    , m_session(secrets)
    , m_sync(sync)
{
    QSettings settings;
    QString device = settings.value(DeviceKey).toString();
    if (device.isEmpty()) {
        device = QUuid::createUuid().toString(QUuid::WithoutBraces);
        settings.setValue(DeviceKey, device);
    }
    m_session.setDeviceId(device);
    m_server = settings.value(ServerKey).toString();
    m_session.setServer(QUrl(m_server));

    connect(&m_session, &Session::stateChanged, this, [this] {
        if (m_session.state() == Session::State::SignedIn)
            signedIn();
        Q_EMIT stateChanged();
    });
    connect(&m_session, &Session::signedOutByServer, m_sync, &SyncBridge::forget);
    // What the check asked with the ended session failed with it.
    connect(&m_session, &Session::signedOutByServer, this, &Account::checkServer);
    connect(&m_session, &Session::loggedOut, this, &Account::checkServer);

    if (BrowserCallback) {
        QDesktopServices::setUrlHandler(CallbackScheme, this, "finishInBrowser");
    }
}

QString Account::error() const
{
    const int status = m_session.lastErrorStatus();
    const QString code = m_session.lastError();
    if (m_signingIn)
        return Errors::describeSignIn(status, code, m_session.state() == Session::State::NeedsMfa);
    return Errors::describe(status, code);
}

void Account::setServer(const QString &server)
{
    QString s = server.trimmed();
    while (s.endsWith(QLatin1Char('/')))
        s.chop(1);
    if (!s.isEmpty() && !s.contains(QLatin1String("://")))
        s.prepend(QLatin1String("https://"));
    if (s == m_server)
        return;
    m_server = s;
    QSettings().setValue(ServerKey, s);
    m_session.setServer(QUrl(s));
    setProbe(Probe::Unknown);
    Q_EMIT serverChanged();
}

void Account::restore()
{
    m_signingIn = false;
    if (!m_server.isEmpty())
        m_session.restore();
}

void Account::setProbe(Probe probe, const kladde::ServerInfo &info, const QString &error)
{
    m_probe = probe;
    m_info = info;
    m_probeError = error;
    if (probe != Probe::Reachable) {
        m_ssoLabel.clear();
        m_ssoOnly = false;
    }
    Q_EMIT probeChanged();
}

QString Account::serverTooOld() const
{
    return m_info.tooOld ? tr("Kladde needs HealthLog %1 or newer. Please update the server.").arg(kladde::OldestServer)
                         : QString();
}

void Account::checkServer()
{
    if (!Session::acceptableServer(QUrl(m_server))) {
        setProbe(Probe::Unreachable, {}, tr("The address must start with https://"));
        return;
    }
    setProbe(Probe::Checking);
    // No token needed; a HealthLog answers with its version.
    m_session.get(QStringLiteral("/api/version"), [this, server = m_server](const ApiReply &r) {
        if (server != m_server)
            return;
        const kladde::ServerInfo info = kladde::parseVersion(r.data().toObject());
        if (r.ok() && !info.version.isEmpty()) {
            setProbe(Probe::Reachable, info);
            checkSso();
        } else {
            setProbe(Probe::Unreachable, {}, r.ok() ? tr("No HealthLog at this address") : Errors::describe(r));
        }
    });
}

void Account::checkSso()
{
    // e.g. {"enabled": true, "buttonLabel": "authentik", "only": false}
    m_session.get(QStringLiteral("/api/auth/oidc/status"), [this, server = m_server](const ApiReply &r) {
        if (server != m_server || !r.ok()) {
            return;
        }
        const QJsonObject sso = r.data().toObject();
        if (!sso.value(QLatin1String("enabled")).toBool()) {
            return;
        }
        m_ssoLabel = sso.value(QLatin1String("buttonLabel")).toString();
        if (m_ssoLabel.isEmpty()) {
            m_ssoLabel = QStringLiteral("SSO");
        }
        m_ssoOnly = sso.value(QLatin1String("only")).toBool();
        Q_EMIT probeChanged();
    });
}

void Account::login(const QString &email, const QString &password)
{
    m_signingIn = true;
    m_session.login(email.trimmed(), password);
}

bool Account::hasBrowser() const
{
    return BrowserCallback;
}

void Account::loginInBrowser(Session::Browser way)
{
    // Also the only guard against a page on http, which would take the password as it is.
    if (m_probe != Probe::Reachable) {
        checkServer();
        return;
    }
    m_signingIn = true;
    QDesktopServices::openUrl(m_session.startInBrowser(way));
}

void Account::finishInBrowser(const QUrl &callback)
{
    // Qt on Android calls this on Android's UI thread; the session lives on ours.
    QMetaObject::invokeMethod(this, [this, callback] { m_session.finishInBrowser(callback); }, Qt::QueuedConnection);
}

void Account::verifyMfa(const QString &code, bool recoveryCode)
{
    m_session.verifyMfa(code, recoveryCode ? QStringLiteral("recovery") : QStringLiteral("totp"));
}

void Account::logout()
{
    m_signingIn = false;
    // The session first: it reads the refresh token the vault holds and revokes it, then
    // empties the vault (remove, endSession); forget only stops the work and drops the queue.
    m_session.logout();
    m_sync->forget();
}

void Account::signedIn()
{
    // From here on a 401 means the session ended, not a wrong password.
    const SyncBridge::Start start = m_signingIn ? SyncBridge::Start::Fresh : SyncBridge::Start::Resume;
    m_fresh = m_signingIn;
    m_signingIn = false;
    if (!m_sync->available()) {
        return;
    }

    // The sync uploads with this very session (owner 1.11.2026: no token of its own); the
    // vault keeps it. It needs where and as which device: HealthLog renews a session only
    // for the device it was signed in from.
    m_sync->configure(m_server, m_session.deviceId(), start);
}
