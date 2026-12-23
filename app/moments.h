#pragma once

#include <QDateTime>
#include <QString>

// When something was or will be, in words.
namespace Moments {

// "today 07:30", "yesterday 21:10", "tomorrow 08:00", else the date; empty for no moment.
QString near(const QDateTime &at, const QDateTime &now);
// The same, and the date with its time.
QString full(const QDateTime &at, const QDateTime &now);

} // namespace Moments
