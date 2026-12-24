#include "monthpage.h"

#include <QLocale>

QString MonthPage::title() const
{
    return QLocale().standaloneMonthName(month()) + QLatin1Char(' ') + QString::number(year());
}
