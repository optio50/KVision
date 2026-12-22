import QtQuick 2.11

// A small picture of one hero shape. A wide cell is 16:9. A cell twice as wide as it is tall is 32:9.
Item {
    id: icon

    property int columns: 1
    property int rows: 1
    property var slots: []
    property color heroColor: "#00f5d4"
    property color panoColor: "#ff7a00"
    property color cellColor: "#8898a6"

    Accessible.ignored: true

    Repeater {
        model: icon.slots ? icon.slots.length : 0
        delegate: Rectangle {
            readonly property var slot: icon.slots[index]
            readonly property bool pano: slot && slot.length >= 4 && slot[3] > 0 && slot[2] === slot[3] * 2
            readonly property bool large: slot && slot.length >= 4 && (slot[2] > 1 || slot[3] > 1)
            readonly property real gap: 1
            readonly property real colPitch: (icon.width + gap) / Math.max(1, icon.columns)
            readonly property real rowPitch: (icon.height + gap) / Math.max(1, icon.rows)

            x: slot ? slot[0] * colPitch : 0
            y: slot ? slot[1] * rowPitch : 0
            width: slot ? Math.max(1, slot[2] * colPitch - gap) : 0
            height: slot ? Math.max(1, slot[3] * rowPitch - gap) : 0
            radius: 0
            color: !slot ? "transparent" : (pano ? icon.panoColor : (large ? icon.heroColor : icon.cellColor))
        }
    }
}
