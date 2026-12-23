#pragma once

#include "http.h"
#include "secretstore.h"

#include <QDateTime>
#include <QJsonObject>
#include <QJsonValue>
#include <QList>
#include <QObject>
#include <QUrl>

#include <functional>

class QNetworkAccessManager;

namespace kladde {

// A signed-in user of one HealthLog instance, as the native apps do it (X-Client-Type:
// native): password login, second factor, a short-lived access token and a one-time
// refresh token that rotates on every use.
//
//   login ──▶ (NeedsMfa ──verifyMfa──▶) SignedIn ──logout──▶ SignedOut
//   startInBrowser ─ browser ─▶ finishInBrowser(healthlog://login-callback?code=…) ─▶ SignedIn
//                                              (SSO: ?mfa_ticket=…) ─▶ NeedsMfa
//   restore: refresh token from the keychain ──refresh──▶ SignedIn | SignedOut
//
// Every call goes through send(): an access token close to expiry is refreshed first, a
// 401 refreshes once and repeats the call. Only one refresh runs at a time; calls arriving
// meanwhile wait for it (the refresh token is single-use, two refreshes would sign out).
class Session : public QObject
{
    Q_OBJECT
public:
    enum class State { SignedOut, Restoring, SigningIn, NeedsMfa, SignedIn };
    Q_ENUM(State)

    using Callback = std::function<void(const ApiReply &)>;
    // Answers a request without the network (the demo build); verb, path with query, body.
    using Transport = std::function<void(const QByteArray &, const QString &, const QByteArray &, Callback)>;

    explicit Session(SecretStore *secrets, QObject *parent = nullptr);

    // https only; plain http is accepted for the loopback address (tests).
    static bool acceptableServer(const QUrl &url);

    void setServer(const QUrl &server);
    QUrl server() const { return m_server; }
    void setDeviceId(const QString &id) { m_deviceId = id; }
    QString deviceId() const { return m_deviceId; }
    void setTransport(Transport transport) { m_transport = std::move(transport); }
    // Renews the session in place of POST /api/auth/refresh and answers like it. Android: the
    // sync module keeps the token pair for the app and the background job, so the single-use
    // refresh token is never spent twice. Gets the access token that was refused (or empty).
    using Renewer = std::function<void(const QString &stale, Callback)>;
    void setRenewer(Renewer renewer) { m_renewer = std::move(renewer); }

    State state() const { return m_state; }
    // Somebody is at home: signed in, or known from the last start while the server has yet to
    // say so. What is kept can be shown; calls wait for the answer.
    bool isOpen() const { return m_state == State::SignedIn || (m_state == State::Restoring && !m_refreshToken.isEmpty()); }
    // Counts sign-ins, sign-outs and server changes: an answer that arrives after one
    // belongs to a session that is gone. Callers compare it before using an answer
    // (generationChanged: drop what is under way).
    quint64 generation() const { return m_generation; }
    QString username() const { return m_username; }
    // Stays when the user is renamed; empty until the server has said it.
    QString userId() const { return m_userId; }
    QStringList mfaMethods() const { return m_mfaMethods; }
    // The last problem as an error code (the server's meta.errorCode, kladde.no_tokens,
    // kladde.keychain) or text, with the HTTP status (0: no answer, -1: not from the server).
    QString lastError() const { return m_lastError; }
    int lastErrorStatus() const { return m_lastErrorStatus; }

    void restore();
    void login(const QString &email, const QString &password);
    void verifyMfa(const QString &code, const QString &method = QStringLiteral("totp"));
    // HealthLog's own sign-in page (password, passkey, second factor), or its SSO (OIDC).
    enum class Browser { Page, Sso };
    Q_ENUM(Browser)
    // Returns the address to open. The browser comes back on healthlog://login-callback or
    // healthlog://oidc-callback, which goes to finishInBrowser.
    QUrl startInBrowser(Browser way);
    void finishInBrowser(const QUrl &callback);
    void logout();

    void get(const QString &path, Callback done);
    // idempotencyKey: sent as Idempotency-Key when not empty (entries a user typed in).
    void post(const QString &path, const QJsonValue &body, Callback done,
              const QByteArray &idempotencyKey = {});
    void patch(const QString &path, const QJsonObject &body, Callback done);
    void put(const QString &path, const QJsonObject &body, Callback done);
    void remove(const QString &path, Callback done);

Q_SIGNALS:
    void stateChanged();
    // isOpen became true.
    void opened();
    // restore() found no sign-in; not where the keychain only did not answer.
    void foundNobody();
    // The refresh token was refused: the user has to sign in again.
    void signedOutByServer();
    // The user signed out (logout), after generationChanged.
    void loggedOut();
    // Signed in, out or to another server: answers still under way are stale.
    void generationChanged();

private:
    struct Call {
        QByteArray verb;
        QString path;
        QByteArray body;
        QByteArray idempotencyKey;
        Callback done;
        bool retried = false;
    };

    void send(Call call);
    void transmit(Call call);
    void refresh();
    void fetchUser();
    static void failWaiting(const QList<Call> &waiting, ApiReply why);
    void finishRefresh(const ApiReply &reply);
    // At `server`: the one the token belongs to, maybe no longer ours.
    void revoke(const QString &refreshToken, const QUrl &server);
    void endGeneration();
    void signIn(const ApiReply &reply);
    void enter();
    void nameUser(const QJsonObject &user);
    bool acceptTokens(const QJsonObject &data);
    void dropTokens();
    void setState(State state, const QString &error = {}, int status = -1);
    void setState(State state, const ApiReply &failure);
    void tellState();
    // `server`: another than ours (a revoke after the user switched); empty is ours.
    void raw(const QByteArray &verb, const QString &path, const QByteArray &body, bool withToken,
             const QByteArray &idempotencyKey, Callback done, const QUrl &server = {});
    QString secretKey() const;

    SecretStore *m_secrets;
    QNetworkAccessManager *m_nam;
    Transport m_transport;
    QUrl m_server;
    QString m_deviceId;
    State m_state = State::SignedOut;
    bool m_wasOpen = false;
    QString m_username;
    QString m_userId;
    QStringList m_mfaMethods;
    QString m_mfaTicket;
    Renewer m_renewer;
    QByteArray m_verifier; // PKCE verifier of the sign-in under way in the browser, single-use
    Browser m_browser = Browser::Page; // which one that is
    QString m_lastError;
    int m_lastErrorStatus = -1;

    QString m_accessToken;
    QDateTime m_accessExpires;
    QString m_refreshToken;
    bool m_refreshing = false;
    bool m_askingUser = false;
    bool m_keychainFailed = false; // the last refresh token did not reach the keychain
    quint64 m_generation = 0;
    QList<Call> m_waiting;
};

} // namespace kladde
