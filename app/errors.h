#pragma once

#include "session.h"

#include <QDateTime>
#include <QString>

// What went wrong, in words for people and in the app's language. HealthLog sends error
// codes (meta.errorCode) meant for its own bundle; the app names the cases itself, mostly
// by HTTP status, and shows the code only where it knows no better.
namespace Errors {

// status: HTTP status, 0 for no answer, -1 for a problem of the app itself.
QString describe(int status, const QString &code);
inline QString describe(const kladde::ApiReply &r) { return describe(r.status, r.error()); }
// The same, where values of an earlier time are shown all the same.
QString describeKept(const QString &problem, const QDateTime &keptAt);
// The answer to a sign-in (password or second factor): there a 401 means wrong input.
QString describeSignIn(int status, const QString &code, bool secondFactor);
// The background sync's lastError: a code of SyncError.kt ("sync.http|401|auth.expired").
// Anything else (an earlier version's text) stays as it is.
QString describeSync(const QString &error);

} // namespace Errors
