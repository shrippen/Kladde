#include "http.h"

#include <QCoreApplication>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>

namespace kladde {

namespace {

constexpr int TransferTimeoutMs = 30000;

constexpr int HttpBadRequest = 400;
constexpr int HttpUnauthorized = 401;
constexpr int HttpRequestTimeout = 408;
constexpr int HttpConflict = 409;
constexpr int HttpTooManyRequests = 429;
constexpr int HttpServerError = 500;

// Failures before a byte of the request went out.
bool failedToConnect(QNetworkReply::NetworkError error)
{
    switch (error) {
    case QNetworkReply::ConnectionRefusedError:
    case QNetworkReply::HostNotFoundError:
    case QNetworkReply::SslHandshakeFailedError:
    case QNetworkReply::TemporaryNetworkFailureError:
    case QNetworkReply::ProxyConnectionRefusedError:
    case QNetworkReply::ProxyNotFoundError:
        return true;
    default:
        return false;
    }
}

// e.g. "Kladde/0.1.0"
QString userAgent()
{
    const QString version = QCoreApplication::applicationVersion();
    return version.isEmpty() ? QStringLiteral("Kladde") : QStringLiteral("Kladde/") + version;
}

} // namespace

QString ApiReply::error() const
{
    const QString code = root.value(QLatin1String("meta")).toObject()
                             .value(QLatin1String("errorCode")).toString();
    if (!code.isEmpty())
        return code;
    const QJsonValue e = root.value(QLatin1String("error"));
    if (e.isString() && !e.toString().isEmpty())
        return e.toString();
    if (e.isObject() && !e.toObject().value(QLatin1String("message")).toString().isEmpty())
        return e.toObject().value(QLatin1String("message")).toString();
    if (status == 0)
        return transportError.isEmpty() ? QStringLiteral("no connection") : transportError;
    return QStringLiteral("HTTP %1").arg(status);
}

Verdict ApiReply::verdict() const
{
    if (neverSent) {
        return Verdict::Later;
    }
    // A login page of a Wi-Fi answers 200 too, but not with HealthLog's envelope.
    if (ok()) {
        return root.contains(QLatin1String("data")) ? Verdict::Done : Verdict::Later;
    }
    // e.g. a proxy's own 404 while HealthLog restarts
    const bool fromHealthLog = root.contains(QLatin1String("error"));
    if (!fromHealthLog || status < HttpBadRequest || status >= HttpServerError) {
        return Verdict::Later;
    }
    // 409 without a code: the same request is still being worked on.
    const bool named = root.value(QLatin1String("meta")).toObject().contains(QLatin1String("errorCode"));
    if (status == HttpConflict && !named) {
        return Verdict::Later;
    }
    const bool passes = status == HttpUnauthorized || status == HttpRequestTimeout || status == HttpTooManyRequests;
    return passes ? Verdict::Later : Verdict::Refused;
}

ApiReply ApiReply::trusted() const
{
    return ok() && verdict() != Verdict::Done ? ApiReply() : *this;
}

QNetworkRequest apiRequest(const QUrl &url)
{
    QNetworkRequest req(url);
    req.setTransferTimeout(TransferTimeoutMs);
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    req.setRawHeader("Accept", "application/json");
    req.setRawHeader("X-Client-Type", "native");
    // Not Qt's "Mozilla/5.0" and no cookies: HealthLog takes either for a browser and
    // gives it no refresh token.
    req.setHeader(QNetworkRequest::UserAgentHeader, userAgent());
    req.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    req.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    return req;
}

ApiReply readReply(QNetworkReply *reply)
{
    ApiReply r;
    r.status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    r.root = QJsonDocument::fromJson(reply->readAll()).object();
    if (r.status == 0) {
        r.transportError = reply->errorString();
        r.neverSent = failedToConnect(reply->error());
    }
    return r;
}

} // namespace kladde
