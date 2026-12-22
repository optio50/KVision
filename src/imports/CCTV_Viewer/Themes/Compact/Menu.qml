import QtQuick 2.11
import QtQuick.Window 2.11
import QtQuick.Controls 2.15
import QtQuick.Templates 2.15 as T

// A menu is drawn at once, with no dim over the wall.
T.Menu {
    id: control

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            contentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             contentHeight + topPadding + bottomPadding)

    margins: 6
    padding: 4
    overlap: 1

    enter: null
    exit: null

    delegate: MenuItem { }

    contentItem: ListView {
        implicitHeight: contentHeight
        model: control.contentModel
        spacing: 1
        currentIndex: control.currentIndex
        interactive: Window.window
                     ? contentHeight + control.topPadding + control.bottomPadding > Window.window.height
                     : false
        clip: interactive

        ScrollIndicator.vertical: ScrollIndicator { }
    }

    background: Rectangle {
        implicitWidth: 168
        color: "#111114"
        border.color: "#16FFFFFF"
        border.width: 1
        radius: 6
    }

    T.Overlay.modal: Item { }
    T.Overlay.modeless: Item { }
}
