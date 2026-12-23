#pragma once

#include "session.h"

#include <QDebug>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QUrl>

#include <algorithm>

// Finds its way in a page of the app.

// The QML of a page, straight from the sources (Kante next to it).
inline QUrl page(const char *name)
{
    return QUrl::fromLocalFile(QStringLiteral(KLADDE_QML "/") + QLatin1String(name));
}

// Every item below `root` in the visual tree (a Repeater's items have no QObject parent).
inline QList<QQuickItem *> itemsBelow(QQuickItem *root)
{
    QList<QQuickItem *> out;
    for (QQuickItem *child : root->childItems()) {
        out << child << itemsBelow(child);
    }
    return out;
}

// The first one of a QML type.
inline QQuickItem *firstBelow(QQuickItem *root, const char *type)
{
    const auto items = itemsBelow(root);
    const auto it = std::find_if(items.begin(), items.end(), [&](QQuickItem *i) { return QByteArray(i->metaObject()->className()).startsWith(type); });
    return it == items.end() ? nullptr : *it;
}

inline QQuickItem *tileBelow(QQuickItem *root, const char *key)
{
    for (QQuickItem *i : itemsBelow(root)) {
        if (QByteArray(i->metaObject()->className()).startsWith("KanteBentoTile") && i->property("key").toString() == QLatin1String(key)) {
            return i;
        }
    }
    return nullptr;
}

inline QQuickItem *made(QQmlEngine &engine, const char *name)
{
    QQmlComponent component(&engine, page(name));
    auto *view = qobject_cast<QQuickItem *>(component.create());
    if (!view) {
        qWarning() << component.errorString();
    }
    return view;
}

inline kladde::ApiReply answered(const QJsonObject &data)
{
    kladde::ApiReply r;
    r.status = 200;
    r.root = {{QStringLiteral("data"), data}};
    return r;
}
