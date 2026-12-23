#pragma once

#include "api.h"
#include "session.h"

#include <QObject>
#include <QStringList>

class SyncBridge;

// The HealthLog account as QML sees it: where the server is, whether it answers, the
// sign-in (in the browser, with password and second factor) and the sign-out. The session's tokens never
// reach QML.
//
// The background sync uploads with this session (owner 1.11.2026: no token of its own). On
// Android the sync module keeps the session's tokens (SessionVault) and renews them for both.
class Account : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString server READ server WRITE setServer NOTIFY serverChanged)
    Q_PROPERTY(kladde::Session::State state READ state NOTIFY stateChanged)
    // The four tabs: signed in, or as at the last start until the server says otherwise.
    Q_PROPERTY(bool open READ isOpen NOTIFY stateChanged)
    // Signed in by hand in this run of the app, not kept from the last: the setup goes on.
    Q_PROPERTY(bool fresh READ fresh NOTIFY stateChanged)
    Q_PROPERTY(QString username READ username NOTIFY stateChanged)
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)
    Q_PROPERTY(bool recoveryAllowed READ recoveryAllowed NOTIFY stateChanged)
    Q_PROPERTY(Probe probe READ probe NOTIFY probeChanged)
    Q_PROPERTY(QString serverVersion READ serverVersion NOTIFY probeChanged)
    // What to say about a server Kladde is too new for; empty when it is fine.
    Q_PROPERTY(QString serverTooOld READ serverTooOld NOTIFY probeChanged)
    Q_PROPERTY(QString probeError READ probeError NOTIFY probeChanged)
    // The server's SSO button text ("authentik"), empty where there is no SSO sign-in.
    Q_PROPERTY(QString ssoLabel READ ssoLabel NOTIFY probeChanged)
    // The server takes no password: its own page has no way back to an app.
    Q_PROPERTY(bool ssoOnly READ ssoOnly NOTIFY probeChanged)
    // A sign-in in the browser finds back to Kladde on this device.
    Q_PROPERTY(bool hasBrowser READ hasBrowser CONSTANT)
public:
    enum class Probe { Unknown, Checking, Reachable, Unreachable };
    Q_ENUM(Probe)

    Account(kladde::SecretStore *secrets, SyncBridge *sync, QObject *parent = nullptr);

    kladde::Session *session() { return &m_session; }

    QString server() const { return m_server; }
    void setServer(const QString &server);
    kladde::Session::State state() const { return m_session.state(); }
    bool isOpen() const { return m_session.isOpen(); }
    bool fresh() const { return m_fresh; }
    QString username() const { return m_session.username(); }
    QString error() const;
    bool recoveryAllowed() const { return m_session.mfaMethods().contains(QLatin1String("recovery")); }
    Probe probe() const { return m_probe; }
    QString serverVersion() const { return m_info.version; }
    QString serverTooOld() const;
    QString probeError() const { return m_probeError; }
    QString ssoLabel() const { return m_ssoLabel; }
    bool ssoOnly() const { return m_ssoOnly; }
    bool hasBrowser() const;

    // Keeps the session of the last start, if the keychain still has it.
    void restore();

    Q_INVOKABLE void checkServer();
    Q_INVOKABLE void login(const QString &email, const QString &password);
    // Opens the server's sign-in page (passkeys work there) or its SSO in the browser; both
    // come back on healthlog://. A server not checked yet is checked first, nothing opens.
    Q_INVOKABLE void loginInBrowser(kladde::Session::Browser way);
    Q_INVOKABLE void verifyMfa(const QString &code, bool recoveryCode);
    Q_INVOKABLE void logout();

Q_SIGNALS:
    void serverChanged();
    void stateChanged();
    void probeChanged();

private Q_SLOTS:
    // QDesktopServices hands it the healthlog:// address the browser opened.
    void finishInBrowser(const QUrl &callback);

private:
    void checkSso();
    void setProbe(Probe probe, const kladde::ServerInfo &info = {}, const QString &error = {});
    void signedIn();

    kladde::Session m_session;
    SyncBridge *m_sync;
    QString m_server;
    Probe m_probe = Probe::Unknown;
    kladde::ServerInfo m_info;
    QString m_probeError;
    QString m_ssoLabel;
    bool m_ssoOnly = false;
    // A sign-in with password or code is under way: a 401 means wrong input, not an ended session.
    bool m_signingIn = false;
    bool m_fresh = false;
};
