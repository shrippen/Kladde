#include "session.h"
#include "pkce.h"

#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>
#include <QUrlQuery>

#include <utility>

namespace kladde {

namespace {

// The two ways to sign in in the browser.
struct BrowserRoute {
    QString start;
    QString callback; // host of healthlog://…
    QString token;
    QString errorPrefix; // before the callback's ?error=…, e.g. "sso.oidc_link_required"
};

BrowserRoute routeOf(Session::Browser way)
{
    if (way == Session::Browser::Sso) {
        return {QStringLiteral("/api/auth/oidc/login"), QStringLiteral("oidc-callback"), QStringLiteral("/api/auth/oidc/native/token"),
                QStringLiteral("sso.")};
    }
    return {QStringLiteral("/api/auth/native/login"), QStringLiteral("login-callback"), QStringLiteral("/api/auth/native/token"),
            QStringLiteral("browser.")};
}

const auto UserPath = QStringLiteral("/api/auth/me");

constexpr int HttpUnauthorized = 401;
// Refresh this long before the access token runs out, not on the first 401.
constexpr qint64 RefreshMarginSecs = 60;

} // namespace

Session::Session(SecretStore *secrets, QObject *parent)
    : QObject(parent)
    , m_secrets(secrets)
    , m_nam(new QNetworkAccessManager(this))
{
}

bool Session::acceptableServer(const QUrl &url)
{
    if (!url.isValid() || url.host().isEmpty())
        return false;
    if (url.scheme() == QLatin1String("https"))
        return true;
    return url.scheme() == QLatin1String("http") && QHostAddress(url.host()).isLoopback();
}

void Session::setServer(const QUrl &server)
{
    if (server == m_server)
        return;
    // Tokens belong to one server; a new address starts signed out.
    endGeneration();
    m_server = server;
    m_verifier.clear();
    m_accessToken.clear();
    m_refreshToken.clear();
    m_accessExpires = {};
    setState(State::SignedOut);
}

QString Session::secretKey() const
{
    return QStringLiteral("refresh-token@") + m_server.toString(QUrl::RemoveUserInfo | QUrl::StripTrailingSlash);
}

void Session::setState(State state, const ApiReply &failure)
{
    setState(state, failure.error(), failure.status);
}

void Session::setState(State state, const QString &error, int status)
{
    if (error.isEmpty() && m_keychainFailed && state == State::SignedIn) {
        m_lastError = QStringLiteral("kladde.keychain");
        m_lastErrorStatus = -1;
        m_state = state;
        tellState();
        return;
    }
    m_lastError = error;
    m_lastErrorStatus = error.isEmpty() ? -1 : status;
    m_state = state;
    tellState();
}

void Session::tellState()
{
    const bool wasOpen = std::exchange(m_wasOpen, isOpen());
    Q_EMIT stateChanged();
    if (!wasOpen && isOpen()) {
        Q_EMIT opened();
    }
}

void Session::raw(const QByteArray &verb, const QString &path, const QByteArray &body, bool withToken,
                  const QByteArray &idempotencyKey, Callback done, const QUrl &server)
{
    const QUrl base = server.isEmpty() ? m_server : server;
    if (m_transport) {
        // Asynchronous like the network, so callers see the same order of events.
        QTimer::singleShot(0, this, [this, verb, path, body, done] { m_transport(verb, path, body, done); });
        return;
    }
    if (!acceptableServer(base)) {
        QTimer::singleShot(0, this, [done] {
            ApiReply r;
            r.transportError = QStringLiteral("the server address must start with https://");
            done(r);
        });
        return;
    }
    QNetworkRequest req = apiRequest(base.resolved(QUrl(path)));
    if (!m_deviceId.isEmpty())
        req.setRawHeader("X-Device-Id", m_deviceId.toUtf8());
    if (withToken && !m_accessToken.isEmpty())
        req.setRawHeader("Authorization", "Bearer " + m_accessToken.toUtf8());
    if (!idempotencyKey.isEmpty())
        req.setRawHeader("Idempotency-Key", idempotencyKey);

    QNetworkReply *reply = verb == "GET" ? m_nam->get(req) : m_nam->sendCustomRequest(req, verb, body);
    connect(reply, &QNetworkReply::finished, this, [reply, done] {
        reply->deleteLater();
        const ApiReply r = readReply(reply);
        done(r);
    });
}

void Session::nameUser(const QJsonObject &user)
{
    const QString id = user.value(QLatin1String("id")).toString();
    if (id.isEmpty()) {
        return;
    }
    m_userId = id;
    m_username = user.value(QLatin1String("username")).toString();
}

bool Session::acceptTokens(const QJsonObject &data)
{
    const QString access = data.value(QLatin1String("token")).toString();
    const QString refresh = data.value(QLatin1String("refreshToken")).toString();
    if (access.isEmpty() || refresh.isEmpty())
        return false;
    m_accessToken = access;
    m_accessExpires = QDateTime::fromString(data.value(QLatin1String("tokenExpiresAt")).toString(), Qt::ISODateWithMs);
    m_refreshToken = refresh;
    nameUser(data.value(QLatin1String("user")).toObject());
    // The old refresh token is spent now: the new one has to reach the keychain.
    m_keychainFailed = false;
    // A failure shows (stays signed in, but not across a restart). The store may answer at
    // once, before the caller's setState: keep it from being cleared there.
    m_secrets->write(secretKey(), refresh, [this, g = m_generation](bool ok) {
        if (ok || g != m_generation)
            return;
        m_keychainFailed = true;
        m_lastError = QStringLiteral("kladde.keychain");
        m_lastErrorStatus = -1;
        Q_EMIT stateChanged();
    });
    return true;
}

void Session::dropTokens()
{
    m_keychainFailed = false;
    m_verifier.clear();
    m_accessToken.clear();
    m_refreshToken.clear();
    m_accessExpires = {};
    m_secrets->remove(secretKey(), [](bool) {});
}

void Session::restore()
{
    setState(State::Restoring);
    m_secrets->read(secretKey(), [this](SecretRead result, const QString &value) {
        if (result != SecretRead::Found || value.isEmpty()) {
            setState(State::SignedOut);
            if (result != SecretRead::NoAnswer) {
                Q_EMIT foundNobody();
            }
            return;
        }
        m_refreshToken = value;
        // First the call that everything else waits for.
        refresh();
        tellState();
    });
}

void Session::login(const QString &email, const QString &password)
{
    endGeneration();
    dropTokens();
    m_mfaTicket.clear();
    setState(State::SigningIn);
    const QJsonObject body{{QStringLiteral("email"), email}, {QStringLiteral("password"), password}};
    raw("POST", QStringLiteral("/api/auth/login"), QJsonDocument(body).toJson(QJsonDocument::Compact),
        false, {}, [this, g = m_generation](const ApiReply &r) {
            if (g == m_generation)
                signIn(r);
        });
}

void Session::verifyMfa(const QString &code, const QString &method)
{
    if (m_state != State::NeedsMfa)
        return;
    setState(State::SigningIn);
    const QJsonObject body{{QStringLiteral("mfaTicket"), m_mfaTicket},
                           {QStringLiteral("method"), method},
                           {QStringLiteral("code"), code.simplified().remove(QLatin1Char(' '))}};
    raw("POST", QStringLiteral("/api/auth/mfa/verify"), QJsonDocument(body).toJson(QJsonDocument::Compact),
        false, {}, [this, g = m_generation](const ApiReply &r) {
            if (g != m_generation)
                return;
            if (r.ok() && acceptTokens(r.data().toObject())) {
                m_mfaTicket.clear();
                enter();
                return;
            }
            // A wrong code: stay at the second factor and say so.
            if (r.ok())
                setState(State::NeedsMfa, QStringLiteral("kladde.no_tokens"));
            else
                setState(State::NeedsMfa, r);
        });
}

void Session::signIn(const ApiReply &r)
{
    if (!r.ok()) {
        setState(State::SignedOut, r);
        return;
    }
    const QJsonObject meta = r.root.value(QLatin1String("meta")).toObject();
    if (meta.value(QLatin1String("mfaRequired")).toBool()) {
        m_mfaTicket = meta.value(QLatin1String("mfaTicket")).toString();
        m_mfaMethods.clear();
        for (const QJsonValue &m : meta.value(QLatin1String("methods")).toArray())
            m_mfaMethods << m.toString();
        setState(State::NeedsMfa);
        return;
    }
    if (!acceptTokens(r.data().toObject())) {
        setState(State::SignedOut, QStringLiteral("kladde.no_tokens"));
        return;
    }
    enter();
}

void Session::enter()
{
    setState(State::SignedIn);
    // The answer to a second factor or to the SSO may not name the user.
    if (m_userId.isEmpty()) {
        fetchUser();
    }
}

QUrl Session::startInBrowser(Browser way)
{
    endGeneration();
    dropTokens();
    m_mfaTicket.clear();
    // The state stays: the browser may never come back (closed, cancelled).
    m_verifier = pkceVerifier();
    m_browser = way;

    // The callback address is fixed on the server.
    const BrowserRoute route = routeOf(way);
    QUrl url = m_server.resolved(QUrl(route.start));
    QUrlQuery query;
    if (way == Browser::Sso) {
        query.addQueryItem(QStringLiteral("client"), QStringLiteral("native"));
    }
    query.addQueryItem(QStringLiteral("code_challenge"), QString::fromLatin1(pkceChallenge(m_verifier)));
    url.setQuery(query);
    return url;
}

void Session::finishInBrowser(const QUrl &callback)
{
    // Only the answer to our own start: a stray or repeated callback finds no verifier, one of
    // the other way is not what was asked for.
    const BrowserRoute route = routeOf(m_browser);
    if (m_verifier.isEmpty() || callback.host() != route.callback) {
        return;
    }
    const QByteArray verifier = std::exchange(m_verifier, {});
    const QUrlQuery query(callback);

    // e.g. ?error=oidc_link_required: the account is linked to the SSO once on the web.
    const QString error = query.queryItemValue(QStringLiteral("error"));
    if (!error.isEmpty()) {
        setState(State::SignedOut, route.errorPrefix + error);
        return;
    }

    // An account with a second factor: the ticket continues at verifyMfa.
    const QString ticket = query.queryItemValue(QStringLiteral("mfa_ticket"));
    if (!ticket.isEmpty()) {
        m_mfaTicket = ticket;
        m_mfaMethods.clear();
        setState(State::NeedsMfa);
        return;
    }

    const QString code = query.queryItemValue(QStringLiteral("code"));
    if (code.isEmpty()) {
        setState(State::SignedOut, QStringLiteral("kladde.no_tokens"));
        return;
    }
    setState(State::SigningIn);
    const QJsonObject body{{QStringLiteral("code"), code}, {QStringLiteral("codeVerifier"), QString::fromLatin1(verifier)}};
    raw("POST", route.token, QJsonDocument(body).toJson(QJsonDocument::Compact),
        false, {}, [this, g = m_generation, refused = route.errorPrefix + QStringLiteral("code_expired")](const ApiReply &r) {
            if (g != m_generation) {
                return;
            }
            // The code holds for 90 seconds; no password was asked for here.
            if (r.status == HttpUnauthorized) {
                setState(State::SignedOut, refused);
                return;
            }
            signIn(r);
        });
}

void Session::logout()
{
    // End the session on the server and spend the refresh token; the answers do not matter,
    // the tokens are gone here either way. A refresh still under way spends the token
    // itself: its answer is dropped and the token it brings revoked (finishRefresh).
    if (!m_accessToken.isEmpty())
        raw("POST", QStringLiteral("/api/auth/logout"), "{}", true, {}, [](const ApiReply &) {});

    // The store may hold a newer token than ours (Android: the background job renewed);
    // ours is spent then, and a spent one coming back revokes every token of the user.
    if (!m_refreshToken.isEmpty() && !m_refreshing) {
        m_secrets->read(secretKey(), [this, ours = m_refreshToken, server = m_server](SecretRead result, const QString &kept) {
            revoke(result == SecretRead::Found && !kept.isEmpty() ? kept : ours, server);
        });
    }
    endGeneration();
    dropTokens();
    setState(State::SignedOut);
    Q_EMIT loggedOut();
}

void Session::revoke(const QString &refreshToken, const QUrl &server)
{
    const QJsonObject body{{QStringLiteral("refreshToken"), refreshToken}, {QStringLiteral("revoke"), true}};
    raw("POST", QStringLiteral("/api/auth/refresh"), QJsonDocument(body).toJson(QJsonDocument::Compact),
        false, {}, [](const ApiReply &) {}, server);
}

void Session::endGeneration()
{
    ++m_generation;
    m_refreshing = false;
    m_askingUser = false;
    // Whoever signs in next may be somebody else.
    m_username.clear();
    m_userId.clear();
    ApiReply ended;
    ended.status = 401;
    failWaiting(std::exchange(m_waiting, {}), ended);
    Q_EMIT generationChanged();
}

void Session::failWaiting(const QList<Call> &waiting, ApiReply why)
{
    // They waited for a token, or had been refused with a 401: none was carried out.
    why.neverSent = true;
    for (const Call &c : waiting) {
        c.done(why);
    }
}

void Session::get(const QString &path, Callback done)
{
    send({"GET", path, {}, {}, std::move(done)});
}

void Session::post(const QString &path, const QJsonValue &body, Callback done, const QByteArray &idempotencyKey)
{
    const QByteArray bytes = body.isArray() ? QJsonDocument(body.toArray()).toJson(QJsonDocument::Compact)
                                            : QJsonDocument(body.toObject()).toJson(QJsonDocument::Compact);
    send({"POST", path, bytes, idempotencyKey, std::move(done)});
}

void Session::patch(const QString &path, const QJsonObject &body, Callback done)
{
    send({"PATCH", path, QJsonDocument(body).toJson(QJsonDocument::Compact), {}, std::move(done)});
}

void Session::put(const QString &path, const QJsonObject &body, Callback done)
{
    send({"PUT", path, QJsonDocument(body).toJson(QJsonDocument::Compact), {}, std::move(done)});
}

void Session::remove(const QString &path, Callback done)
{
    send({"DELETE", path, {}, {}, std::move(done)});
}

void Session::send(Call call)
{
    const bool stale = m_accessToken.isEmpty()
        || (m_accessExpires.isValid()
            && m_accessExpires.addSecs(-RefreshMarginSecs) <= QDateTime::currentDateTimeUtc());
    if (m_refreshing || (stale && !m_refreshToken.isEmpty())) {
        m_waiting << std::move(call);
        refresh();
        return;
    }
    transmit(std::move(call));
}

void Session::transmit(Call call)
{
    const QByteArray verb = call.verb;
    const QString path = call.path;
    const QByteArray body = call.body;
    const QByteArray key = call.idempotencyKey;
    raw(verb, path, body, true, key, [this, g = m_generation, call = std::move(call)](const ApiReply &r) mutable {
        // Only a call of this session may use its refresh token; an old one gets its answer.
        if (r.status == 401 && !call.retried && g == m_generation && !m_refreshToken.isEmpty()) {
            call.retried = true;
            m_waiting << std::move(call);
            refresh();
            return;
        }
        call.done(r);
        // The name is still missing (its own call failed): the server answers, ask again.
        if (r.ok() && g == m_generation && m_state == State::SignedIn && m_userId.isEmpty() && call.path != UserPath) {
            fetchUser();
        }
    });
}

void Session::refresh()
{
    if (m_refreshing)
        return;
    m_refreshing = true;
    auto done = [this, g = m_generation, server = m_server](const ApiReply &r) {
            if (g == m_generation) {
                finishRefresh(r);
                return;
            }
            // Signed out (or another server) meanwhile: never sign in again with this answer,
            // and do not leave the token it brings valid on the server.
            const QString late = r.data().toObject().value(QLatin1String("refreshToken")).toString();
            if (r.ok() && !late.isEmpty())
                revoke(late, server);
        };
    if (m_renewer) {
        m_renewer(m_accessToken, done);
        return;
    }
    const QJsonObject body{{QStringLiteral("refreshToken"), m_refreshToken}};
    raw("POST", QStringLiteral("/api/auth/refresh"), QJsonDocument(body).toJson(QJsonDocument::Compact),
        false, {}, done);
}

void Session::fetchUser()
{
    // A refresh does not name the user (restart): ask who it is.
    if (m_askingUser) {
        return;
    }
    m_askingUser = true;
    get(UserPath, [this, g = m_generation](const ApiReply &r) {
        m_askingUser = false;
        if (g != m_generation || !r.ok()) {
            return;
        }
        nameUser(r.data().toObject());
        // Nothing new, nothing said: a listener that asks again would do so without end.
        if (!m_userId.isEmpty()) {
            Q_EMIT stateChanged();
        }
    });
}

void Session::finishRefresh(const ApiReply &r)
{
    m_refreshing = false;
    QList<Call> waiting = std::exchange(m_waiting, {});

    if (r.ok() && acceptTokens(r.data().toObject())) {
        if (m_state != State::SignedIn)
            setState(State::SignedIn);
        for (Call &c : waiting)
            transmit(std::move(c));
        if (m_userId.isEmpty()) {
            fetchUser();
        }
        return;
    }

    // Only the server's no signs out. Anything else (no answer, 429, 5xx, a proxy's 404 or
    // 308, a maintenance page) never judged the token: keep it, try again with the next call.
    const bool refused = r.status == 401 || r.status == 403;
    if (!refused) {
        if (m_state == State::Restoring)
            setState(State::SignedIn, r);
    } else {
        // Refused (expired, revoked, already used): sign in again.
        dropTokens();
        setState(State::SignedOut, r);
        Q_EMIT signedOutByServer();
    }
    failWaiting(waiting, r);
}

} // namespace kladde
