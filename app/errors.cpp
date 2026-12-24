#include "errors.h"

#include <QCoreApplication>
#include <QLocale>

namespace Errors {

namespace {

// Session's codes for the ?error=… of a sign-in in the browser: the SSO's and the page's.
constexpr QLatin1StringView SsoPrefix("sso.");
constexpr QLatin1StringView PagePrefix("browser.");

QString describeBrowser(const QString &code)
{
    auto tr = [](const char *text) { return QCoreApplication::translate("Errors", text); };
    if (code == QLatin1String("sso.oidc_link_required")) {
        return tr("Link this account with the SSO once in HealthLog's web app (sign in there with the password), then try again.");
    }
    if (code.endsWith(QLatin1String(".code_expired"))) {
        return tr("The way back from the browser took too long. Please try again.");
    }
    if (code.startsWith(SsoPrefix)) {
        return tr("The SSO sign-in did not work (%1).").arg(code.mid(SsoPrefix.size()));
    }
    if (code == QLatin1String("browser.rate_limited")) {
        return tr("Too many attempts. Please wait a moment.");
    }
    return tr("The sign-in in the browser did not work (%1). Please try again.").arg(code.mid(PagePrefix.size()));
}

// The sync's codes (android/sync, SyncError.kt): name|field|…, the last field takes the rest.
constexpr QChar Separator(u'|');

constexpr int Unauthorized = 401;
constexpr int Forbidden = 403;
constexpr int Conflict = 409; // HealthLog still works on the same batch
constexpr int Unprocessable = 422;
constexpr int TooMany = 429;
constexpr int ServerError = 500;

// An answer of HealthLog to the upload; `code` is its errorCode, maybe empty.
QString describeUpload(int status, const QString &code)
{
    auto tr = [](const char *text) { return QCoreApplication::translate("Errors", text); };
    const QString known = code.isEmpty() ? QStringLiteral("HTTP %1").arg(status) : code;
    // describe's own sentences for these; it wants a code, which tells nothing more here.
    if (status == Unauthorized || status >= ServerError) {
        return describe(status, known);
    }
    // Without HealthLog's code a proxy or another server may have answered.
    const bool byHealthLog = !code.isEmpty();
    switch (status) {
    case Forbidden:
        if (!byHealthLog) {
            break;
        }
        return tr("HealthLog does not let this account upload (%1). Check the account's rights in HealthLog.").arg(known);
    case Conflict:
        return tr("HealthLog is still busy with the last upload. Kladde tries again by itself.");
    case Unprocessable:
        return tr("HealthLog refused some values (%1). They are not sent again.").arg(known);
    case TooMany:
        return tr("HealthLog is asked too often. Kladde tries again by itself.");
    default:
        break;
    }
    if (byHealthLog) {
        return tr("HealthLog refused the upload (%1). What was read waits here.").arg(code);
    }
    return tr("The server refused the upload. Something other than HealthLog may have answered (HTTP %1).").arg(status);
}

// measurement.duplicate_timestamp, mood.duplicate_timestamp
QString describeTaken(const QString &code)
{
    auto tr = [](const char *text) { return QCoreApplication::translate("Errors", text); };
    // A deleted mood holds its minute there until HealthLog clears it away for good. It can also be this one, sent again after a lost answer.
    if (code == QLatin1String("mood.duplicate_timestamp")) {
        return tr("HealthLog already has a mood for this minute: maybe this very one, maybe another or a deleted one. If this one is not under “Earlier entries”, choose another minute.");
    }
    return tr("HealthLog already has a value for this time, maybe this very one.");
}

} // namespace

QString describe(int status, const QString &code)
{
    auto tr = [](const char *text) { return QCoreApplication::translate("Errors", text); };
    if (code.isEmpty())
        return {};
    if (code == QLatin1String("kladde.keychain"))
        return tr("The sign-in is not kept for the next start: the system keychain did not answer.");
    if (code == QLatin1String("kladde.no_tokens"))
        return tr("The server answered without a sign-in.");
    if (code.startsWith(SsoPrefix) || code.startsWith(PagePrefix))
        return describeBrowser(code);
    if (status == 0)
        return tr("No connection to the server.");
    if (code.startsWith(QLatin1String("auth.mfa")))
        return tr("The code is not right or has expired.");
    if (code.endsWith(QLatin1String("duplicate_timestamp"))) {
        return describeTaken(code);
    }
    if (code.startsWith(QLatin1String("auth.refresh")))
        return tr("The sign-in has ended. Please sign in again.");
    switch (status) {
    case 401:
        // Anywhere but at the sign-in itself (describeSignIn): the session is gone.
        return tr("The sign-in has ended. Please sign in again.");
    case 403:
        return tr("This account may not do that (%1).").arg(code);
    case 404:
        return tr("Not found at this address. Is it a HealthLog?");
    case 429:
        return tr("Too many attempts. Please wait a moment.");
    default:
        break;
    }
    if (status >= 500)
        return tr("The server has a problem (HTTP %1). Please try again later.").arg(status);
    return tr("Error: %1").arg(code);
}

QString describeSync(const QString &error)
{
    auto tr = [](const char *text) { return QCoreApplication::translate("Errors", text); };
    const QString name = error.section(Separator, 0, 0);
    const QString first = error.section(Separator, 1, 1);
    const QString rest = error.section(Separator, 1);
    // An exception's name, without its message.
    const QString exception = rest.section(u':', 0, 0);

    if (name == QLatin1String("sync.offline")) {
        return tr("No connection to the server. Kladde tries again by itself.");
    }
    if (name == QLatin1String("sync.certificate")) {
        return tr("The server's certificate is not accepted. Check whether it has expired or is not trusted by this phone.");
    }
    if (name == QLatin1String("sync.http")) {
        return describeUpload(first.toInt(), error.section(Separator, 2));
    }
    if (name == QLatin1String("sync.permission")) {
        return tr("Kladde may not read everything it needs from Health Connect. Allow it in Health Connect's settings.");
    }
    if (name == QLatin1String("sync.health_connect")) {
        return tr("Health Connect could not be read. Kladde tries again at the next sync. (%1)").arg(exception);
    }
    if (name == QLatin1String("sync.keystore")) {
        return tr("Android's key store did not work. Kladde tries again at the next sync; if this stays, restart the phone. (%1)")
            .arg(exception);
    }
    if (name == QLatin1String("sync.queue_lost")) {
        return tr("Android lost the key of the waiting values. The next sync reads the last days again; older waiting values are lost.");
    }
    if (name == QLatin1String("sync.too_old")) {
        //: %1: the server's version, %2: the oldest one Kladde works with
        return tr("HealthLog %1 is too old. Update the server to %2 or newer; what was read waits here.")
            .arg(first, error.section(Separator, 2));
    }
    if (name == QLatin1String("sync.waiting")) {
        return tr("The upload is waiting to be tried again. Kladde does that by itself.");
    }
    if (name == QLatin1String("sync.entries_failed")) {
        return tr("Values HealthLog could not save: %1. Kladde sends them again by itself.").arg(rest);
    }
    return error;
}

QString describeKept(const QString &problem, const QDateTime &keptAt)
{
    //: %1: "No connection to the server.", %2: date and time
    return QCoreApplication::translate("Errors", "%1 As of %2.").arg(problem, QLocale().toString(keptAt.toLocalTime(), QLocale::ShortFormat));
}

QString describeSignIn(int status, const QString &code, bool secondFactor)
{
    // HealthLog names a wrong password too (auth.invalid_credentials): only a wrong code
    // has a text of its own.
    if (status != 401 || code.startsWith(QLatin1String("auth.mfa")))
        return describe(status, code);
    // HealthLog may refuse a wrong second-factor code with a plain 401 as well.
    if (secondFactor)
        return describe(status, QStringLiteral("auth.mfa"));
    return QCoreApplication::translate("Errors", "Not accepted: the e-mail, user name or password is not right.");
}

} // namespace Errors
