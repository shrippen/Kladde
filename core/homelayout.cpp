#include "homelayout.h"

#include <QHash>
#include <QList>

#include <algorithm>

namespace kladde {

namespace {

constexpr int LayoutVersion = 1;

// Where a tile is named otherwise than its metric.
const QHash<QString, QString> WidgetOfKind{
    {QStringLiteral("bloodPressure"), QStringLiteral("bp")},
    {QStringLiteral("heartRateVariability"), QStringLiteral("hrv")},
};

QString widgetOf(const QString &kind)
{
    return WidgetOfKind.value(kind, kind);
}

QString kindOf(const QJsonValue &widget)
{
    const QString id = widget.toObject().value(QLatin1String("id")).toString();
    return WidgetOfKind.key(id, id);
}

// `visible` is the chart on the web; it counts where the tile has no word of its own.
bool isShown(const QJsonObject &widget)
{
    return widget.value(QLatin1String("tileVisible")).toBool(widget.value(QLatin1String("visible")).toBool());
}

int orderOf(const QJsonObject &widget)
{
    return widget.value(QLatin1String("order")).toInt();
}

} // namespace

HomeLayout HomeLayout::parse(const QJsonObject &data)
{
    HomeLayout out;
    const QJsonValue widgets = data.value(QLatin1String("widgets"));
    out.m_read = widgets.isArray();
    out.m_token = data.value(QLatin1String("updatedAt")).toString();

    QList<QJsonObject> sorted;
    for (const QJsonValue &w : widgets.toArray()) {
        sorted << w.toObject();
    }
    std::stable_sort(sorted.begin(), sorted.end(),
                     [](const QJsonObject &a, const QJsonObject &b) { return orderOf(a) < orderOf(b); });
    for (const QJsonObject &w : std::as_const(sorted)) {
        out.m_widgets << w;
    }
    return out;
}

QStringList HomeLayout::kinds() const
{
    QStringList out;
    for (const QJsonValue &w : m_widgets) {
        out << kindOf(w);
    }
    return out;
}

QStringList HomeLayout::hidden() const
{
    QStringList out;
    for (const QJsonValue &w : m_widgets) {
        if (!isShown(w.toObject())) {
            out << kindOf(w);
        }
    }
    return out;
}

void HomeLayout::setOrder(const QStringList &kinds)
{
    QList<qsizetype> places;
    QJsonArray moved;
    for (const QString &kind : kinds) {
        const qsizetype i = ensure(kind);
        places << i;
        moved << m_widgets.at(i);
    }
    std::sort(places.begin(), places.end());
    for (qsizetype i = 0; i < places.size(); ++i) {
        m_widgets.replace(places.at(i), moved.at(i));
    }
}

void HomeLayout::setTile(const QString &kind, Tile tile)
{
    const qsizetype i = ensure(kind);
    QJsonObject widget = m_widgets.at(i).toObject();
    widget.insert(QStringLiteral("tileVisible"), tile == Tile::Shown);
    m_widgets.replace(i, widget);
}

QJsonObject HomeLayout::body() const
{
    QJsonArray widgets;
    for (const QJsonValue &w : m_widgets) {
        QJsonObject widget = w.toObject();
        widget.insert(QStringLiteral("order"), int(widgets.size()));
        widgets << widget;
    }
    QJsonObject out{{QStringLiteral("version"), LayoutVersion}, {QStringLiteral("widgets"), widgets}};
    if (!m_token.isEmpty()) {
        out.insert(QStringLiteral("baseUpdatedAt"), m_token);
    }
    return out;
}

qsizetype HomeLayout::indexOf(const QString &kind) const
{
    return kinds().indexOf(kind);
}

// HealthLog names a tile its web page does not have (BMI) only once an app has sent it.
qsizetype HomeLayout::ensure(const QString &kind)
{
    const qsizetype i = indexOf(kind);
    if (i >= 0) {
        return i;
    }
    m_widgets << QJsonObject{{QStringLiteral("id"), widgetOf(kind)},
                             {QStringLiteral("visible"), false},
                             {QStringLiteral("tileVisible"), true}};
    return m_widgets.size() - 1;
}

} // namespace kladde
