#pragma once

#include <QQuickItem>
#include <QQuickWindow>
#include <QVariant>

// What Android's Back key does, apart from the key itself (androidbackfilter.h).
namespace BackAction {

// The open list, calendar or dialog declared somewhere below `item` that is drawn as `shown`.
inline QObject *popupOf(const QQuickItem *item, const QQuickItem *shown)
{
    const QObjectList owned = item->children();
    for (QObject *o : owned) {
        const QQuickItem *content = o->inherits("QQuickPopup") ? o->property("contentItem").value<QQuickItem *>() : nullptr;
        if (content && content->parentItem() == shown) {
            return o;
        }
    }
    const QList<QQuickItem *> below = item->childItems();
    for (const QQuickItem *child : below) {
        if (QObject *found = popupOf(child, shown)) {
            return found;
        }
    }
    return nullptr;
}

// Closes the topmost of them; false: none is open. Not left to Qt: those without the focus
// (Kante's calendar) never see the key, and a Back nothing takes ends the app.
inline bool closePopup(QQuickWindow *window)
{
    const QList<QQuickItem *> parts = window->contentItem()->childItems();
    for (const QQuickItem *overlay : parts) {
        if (!overlay->inherits("QQuickOverlay")) {
            continue;
        }
        const QList<QQuickItem *> open = overlay->childItems();
        for (auto it = open.crbegin(); it != open.crend(); ++it) {
            QObject *popup = (*it)->isVisible() ? popupOf(window->contentItem(), *it) : nullptr;
            if (popup && !popup->inherits("QQuickToolTip")) {
                return QMetaObject::invokeMethod(popup, "close");
            }
        }
    }
    return false;
}

// "pass", "handled" or "leave", as Main.qml's androidBack() says.
inline QString decide(QObject *root)
{
    auto *window = qobject_cast<QQuickWindow *>(root);
    if (window && closePopup(window)) {
        return QStringLiteral("handled");
    }
    QVariant result;
    if (!root || !QMetaObject::invokeMethod(root, "androidBack", Q_RETURN_ARG(QVariant, result))) {
        return QStringLiteral("pass");
    }
    return result.toString();
}

} // namespace BackAction
