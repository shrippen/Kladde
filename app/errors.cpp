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
    // measurement.duplicate_timestamp, mood.duplicate_timestamp
    if (code.endsWith(QLatin1String("duplicate_timestamp")))
        return tr("HealthLog already has a value for this time, maybe this very one.");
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
