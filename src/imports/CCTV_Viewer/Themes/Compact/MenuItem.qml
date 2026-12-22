import QtQuick 2.11
import QtQuick.Controls 2.15
import QtQuick.Templates 2.15 as T

T.MenuItem {
    id: control

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding)

    padding: 2
    leftPadding: 10
    rightPadding: control.subMenu ? 18 : 10
    spacing: 4
    font.pixelSize: 12
    font.bold: false

    indicator: Text {
        x: 8
        y: (control.height - height) / 2
        visible: control.checkable && control.checked
        text: "\u2713"
        color: "#38BDF8"
        font.pixelSize: 11
    }

    arrow: Text {
        x: control.width - width - 6
        y: (control.height - height) / 2
        visible: control.subMenu
        text: "\u203A"
        color: "#A1A1AA"
        font.pixelSize: 14
    }

    contentItem: Text {
        text: control.text
        font: control.font
        color: !control.enabled ? "#71717A"
               : ((control.highlighted || control.checked) ? "#F4F4F5" : "#A1A1AA")
        horizontalAlignment: Text.AlignLeft
        verticalAlignment: Text.AlignVCenter
        leftPadding: control.checkable ? 14 : 0
        rightPadding: control.subMenu ? 10 : 0
        elide: Text.ElideRight
    }

    background: Rectangle {
        implicitHeight: 22
        radius: 4
        color: control.highlighted && control.enabled ? "#3F3F46" : "transparent"
    }
}
