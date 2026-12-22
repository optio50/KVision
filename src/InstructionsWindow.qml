import QtQuick 2.11
import QtQuick.Window 2.11

// The running window shows the manual in Settings. This window remains so an
// older extra-window file can still open the same text.
Window {
    id: instructionsWindow
    title: qsTr("LNG_00057")
    width: 750
    height: 800
    minimumWidth: 400
    minimumHeight: 500
    color: "#0f151b"

    x: rootWindow.x + (rootWindow.width - width) / 2
    y: rootWindow.y + (rootWindow.height - height) / 2

    ManualView {
        anchors.fill: parent
    }
}
