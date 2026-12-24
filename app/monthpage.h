#pragma once

#include <QDate>
#include <QString>

// The month a calendar shows. It ends with this month: nothing is recorded ahead.
class MonthPage
{
public:
    MonthPage() = default;
    // The month of this day.
    explicit MonthPage(const QDate &day) : m_first(day.year(), day.month(), 1) {}

    QDate first() const { return m_first; }
    int year() const { return m_first.year(); }
    int month() const { return m_first.month(); }
    // "March 2001"
    QString title() const;
    // The day of the month it is today; 0: another month.
    int dayOf(const QDate &today) const { return holds(today) ? today.day() : 0; }
    bool holds(const QDate &day) const { return day.year() == m_first.year() && day.month() == m_first.month(); }
    bool hasNext(const QDate &today) const { return m_first.isValid() && m_first.addMonths(1) <= today; }

    MonthPage previous() const { return MonthPage(m_first.addMonths(-1)); }
    MonthPage next() const { return MonthPage(m_first.addMonths(1)); }

private:
    QDate m_first;
};
