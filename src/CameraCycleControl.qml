import QtQuick 2.11
import QtQuick.Layouts 1.11
import QtQuick.Controls 2.4
import CCTV_Viewer.Themes 1.0

// Shown while one camera fills the layout. Cycle repeats the wheel's next-camera step.
// This is the toolbar row itself. A wrapper whose width follows a child stretched to
// that width keeps the window thread busy, and the full-resolution picture stutters.
RowLayout {
    id: control
    spacing: px(4)

    property var layoutItem: null
    property bool reorderHold: false
    property real barScale: 1
    property int seconds: 5
    property bool cycleOn: false
    property double deadline: 0
    property double heldAt: 0

    function px(n) { return Math.round(n * barScale) }

    readonly property bool singleCamera: !!(layoutItem && layoutItem.fullScreenIndex >= 0)

    visible: singleCamera
    Layout.preferredHeight: px(30)
    Layout.alignment: Qt.AlignVCenter

    function clampSeconds(n) {
        n = parseInt(n, 10);
        if (isNaN(n) || n < 5)
            return 5;
        if (n > 86400)
            return 86400;
        return n;
    }

    function arm() {
        if (!cycleOn || !singleCamera) {
            deadline = 0;
            heldAt = 0;
            return;
        }
        deadline = Date.now() + clampSeconds(seconds) * 1000;
        heldAt = 0;
    }

    // A drag, a reorder, an aim, Watch TV, or a recording pauses the remaining wait.
    function holdOpen(held) {
        var now = Date.now();
        if (held) {
            if (heldAt <= 0)
                heldAt = now;
            return true;
        }
        if (heldAt > 0) {
            deadline += now - heldAt;
            heldAt = 0;
        }
        return false;
    }

    function followCamera() {
        if (!cycleOn || !singleCamera) {
            deadline = 0;
            heldAt = 0;
            return;
        }
        arm();
    }

    function tick() {
        if (deadline <= 0)
            return;
        if (!cycleOn || !layoutItem || layoutItem.fullScreenIndex < 0) {
            deadline = 0;
            heldAt = 0;
            return;
        }
        var blocked = false;
        if (layoutItem.cameraCycleBlocked)
            blocked = layoutItem.cameraCycleBlocked();
        if (holdOpen(reorderHold || layoutItem.rotateHold || blocked || secondsField.activeFocus))
            return;
        if (Date.now() < deadline)
            return;
        deadline = 0;
        heldAt = 0;
        if (layoutItem.hasAnotherMaximizedCamera && layoutItem.hasAnotherMaximizedCamera())
            layoutItem.stepMaximizedCamera(1);
        arm();
    }

    onCycleOnChanged: followCamera()
    onLayoutItemChanged: followCamera()
    onSingleCameraChanged: followCamera()
    onSecondsChanged: {
        if (!secondsField.activeFocus)
            secondsField.text = String(clampSeconds(seconds));
        if (cycleOn && singleCamera)
            arm();
    }

    Connections {
        target: control.layoutItem
        ignoreUnknownSignals: true
        onFullScreenIndexChanged: control.followCamera()
    }

    Timer {
        interval: 200
        repeat: true
        running: control.deadline > 0
        onTriggered: control.tick()
    }

    Button {
            id: cycleButton
            text: qsTr("Cycle")
            checkable: true
            checked: control.cycleOn
            Layout.preferredHeight: control.px(30)
            Layout.alignment: Qt.AlignVCenter
            leftPadding: control.px(10)
            rightPadding: control.px(10)
            onClicked: {
                control.cycleOn = !control.cycleOn;
                checked = Qt.binding(function() { return control.cycleOn; });
            }

            contentItem: Text {
                text: cycleButton.text
                font.bold: true
                font.pixelSize: control.px(10)
                color: cycleButton.checked ? "#121214" : (cycleButton.hovered ? "#ffffff" : "#ff9e00")
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
            background: Rectangle {
                color: cycleButton.checked ? "#ff9e00" : (cycleButton.pressed ? "#cc121214" : (cycleButton.hovered ? "#3a4550" : "#1c242c"))
                radius: control.px(15)
                border.color: "#ff9e00"
                border.width: 1
            }
            ToolTip.delay: Compact.toolTipDelay
            ToolTip.timeout: Compact.toolTipTimeout
            ToolTip.visible: cycleButton.hovered
            ToolTip.text: control.cycleOn
                          ? qsTr("Stop stepping to the next camera.")
                          : qsTr("Show the next camera after the seconds in the box. The shortest wait is 5.")

            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.RightButton
                z: 2
                onPressed: mouse.accepted = true
            }
        }

        TextField {
            id: secondsField
            text: "5"
            selectByMouse: true
            horizontalAlignment: Text.AlignHCenter
            Layout.preferredWidth: control.px(44)
            Layout.minimumWidth: control.px(44)
            Layout.maximumWidth: control.px(44)
            Layout.preferredHeight: control.px(30)
            Layout.alignment: Qt.AlignVCenter
            validator: IntValidator { bottom: 5; top: 86400 }
            inputMethodHints: Qt.ImhDigitsOnly
            color: "white"
            font.pixelSize: control.px(12)
            font.bold: true
            background: Rectangle {
                color: "#0f151b"
                radius: control.px(4)
                border.color: secondsField.activeFocus ? "#ff9e00" : "#2a3540"
                border.width: 1
            }
            Component.onCompleted: text = String(control.clampSeconds(control.seconds))
            onEditingFinished: {
                var n = control.clampSeconds(text);
                text = String(n);
                control.seconds = n;
            }

            ToolTip.delay: Compact.toolTipDelay
            ToolTip.timeout: Compact.toolTipTimeout
            ToolTip.visible: secondsField.hovered && !secondsField.activeFocus
            ToolTip.text: qsTr("Seconds before the next camera. The shortest wait is 5.")

            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.RightButton
                z: 2
                onPressed: mouse.accepted = true
            }
        }
}
