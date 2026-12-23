import QtQuick
import QtQuick.Controls.Material
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami
import Kante
import Kladde.Core

Kirigami.ApplicationWindow {
    id: root
    title: "Kladde"
    width: 420
    height: 780

    // Kante is the app's look on every platform (dark ground). Android runs Material Dark
    // (main.cpp): Kante reaches Kirigami through the Material colours there, and KanteScope
    // stays off (Kante README, "Material style").
    readonly property bool android: Qt.platform.os === "android"
    Binding { target: KanteStyle; property: "kind"; value: KanteStyle.Kind.Kante }
    Binding { target: KanteStyle; property: "preferDark"; value: root.android }
    Binding { target: KanteStyle; property: "materialStyle"; value: root.android }
    KanteScope { target: root.contentItem }
    Binding { target: root; property: "color"; value: KanteStyle.backgroundColor; when: root.android }
    Binding { target: root.Material; property: "accent"; value: KanteStyle.accentColor; when: root.android }
    Binding { target: root.Material; property: "background"; value: KanteStyle.backgroundColor; when: root.android }
    Binding { target: root.Material; property: "foreground"; value: KanteStyle.textColor; when: root.android }
    Binding { target: root.Material; property: "primary"; value: KanteStyle.backgroundColor; when: root.android }

    // Back only moves off a page; one left lying there would keep the next from opening.
    pageStack.popHiddenPages: true

    // Kirigami drops a page when it goes out of sight; one left before it was ever seen stays.
    Connections {
        target: root.pageStack
        function onCurrentIndexChanged() { Qt.callLater(root.dropUnseen) }
    }
    function dropUnseen() {
        const after = pageStack.get(pageStack.currentIndex + 1)
        if (after && !Array.from(pageStack.visibleItems).includes(after)) {
            pageStack.pop(pageStack.currentItem)
        }
    }

    // Android's Back key (platform/androidbackfilter.h): "pass" leaves it to Kirigami
    // (pages, dialogs), "handled" means done here, "leave" sends the app to the background.
    function androidBack() {
        // An open list or dialog comes before the page and tab behind it. Kirigami's holder of
        // notes lies there always, but is no control.
        if (Array.from(Overlay.overlay.visibleChildren).some(over => over instanceof T.Control)) {
            return "pass"
        }
        if (pageStack.depth > 1) {
            // The page beside too: the main page may be the one tapped last.
            if (pageStack.currentItem.back() || pageStack.wideMode && pageStack.lastItem.back()) {
                return "handled"
            }
            // Side by side Kirigami would only move from one page to the other.
            if (pageStack.wideMode) {
                pageStack.pop()
                return "handled"
            }
            return "pass"
        }
        if (signedIn && pageStack.currentItem.back()) {
            return "handled"
        }
        if (signedIn && tab !== "home") {
            tab = "home"
            return "handled"
        }
        return "leave"
    }

    // Signed in: the tabs; otherwise where the server is and who signs in.
    // The open tab of the main page, by its key there.
    property string tab: "home"

    readonly property bool signedIn: account.open
    onSignedInChanged: show()
    Component.onCompleted: show()

    function show() {
        pageStack.clear()
        pageStack.push(signedIn ? mainPage : setupPage)
        if (signedIn && account.fresh && (android || sync.available)) {
            pageStack.push(watchSetupPage)
        }
    }

    Component { id: setupPage; SetupPage {} }
    Component { id: mainPage; MainPage {} }
    Component {
        id: watchSetupPage
        WatchSetupPage { onFinished: root.pageStack.pop() }
    }
}
