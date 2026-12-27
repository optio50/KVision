import QtQml 2.11
import QtQuick 2.11
import QtQuick.Window 2.11
import QtQuick.Layouts 1.11
import QtQuick.Controls 2.4
import CCTV_Viewer.Core 1.0
import CCTV_Viewer.Utils 1.0
import CCTV_Viewer.Models 1.0
import CCTV_Viewer.Themes 1.0

Window {
    id: auxWindow

    title: qsTr("LNG_00018") + " " + Qt.application.version
    width: 800
    height: 600
    color: "#0f151b"

    property bool closeAccepted: false

    function confirmBeforeClose() {
        if (typeof rootWindow !== "undefined" && rootWindow && rootWindow.generalSettings)
            return rootWindow.generalSettings.confirmOnClose;
        if (generalSettings)
            return generalSettings.confirmOnClose;
        return true;
    }

    function finishQuit() {
        auxWindow.closeAccepted = true;
        auxWindow.hide();
        Qt.quit();
    }

    function requestQuit() {
        if (auxWindow.confirmBeforeClose())
            quitConfirmDialog.open();
        else
            auxWindow.finishQuit();
    }

    onClosing: {
        if (!closeAccepted && auxWindow.confirmBeforeClose()) {
            close.accepted = false;
            quitConfirmDialog.open();
        }
    }

    property var layoutsModel
    property var generalSettings
    property var layoutsCollectionSettings
    property var sidebarWindow
    property var toolsWindow

    property int initialLayoutIndex: -1
    property int initialVisibility: Window.Windowed

    property alias layoutRepeater: layoutRepeater
    property alias stackLayout: stackLayout
    property alias layoutIndex: stackLayout.currentIndex
    property var selectedLayoutModel: null
    property bool topBarAutoCollapse: rootWindow ? !rootWindow.viewSettings.showTopBarByDefault : true

    onLayoutIndexChanged: {
        if (layoutIndex >= 0 && layoutIndex < layoutsModel.count) {
            selectedLayoutModel = layoutsModel.get(layoutIndex);
        } else {
            selectedLayoutModel = null;
        }
    }

    onActiveChanged: {
        if (active) {
            rootWindow.activeLayoutWindow = auxWindow;
        }
    }

    Component.onCompleted: {
        visibility = initialVisibility;
        if (initialLayoutIndex >= 0 && initialLayoutIndex < layoutsModel.count) {
            layoutIndex = initialLayoutIndex;
        } else {
            layoutIndex = -1;
        }
        contentItem.wheel.connect(function(wheel) {
            if (instructionsWindow.visible || quitConfirmDialog.visible) return;
            if (auxWindow.toolsWindow && auxWindow.toolsWindow.visible) return;
            if (auxWindow.sidebarWindow && auxWindow.sidebarWindow.visible) return;
            rootWindow.handleLayoutWheel(wheel, layoutsModel, auxWindow.layoutIndex, function(idx) {
                auxWindow.layoutIndex = idx;
            });
        });
    }

    function changeGridSize(gridSize) {
        if (selectedLayoutModel) {
            selectedLayoutModel.size = Qt.size(gridSize, gridSize);
        }
    }

    Shortcut {
        sequence: "M"
        onActivated: {
            var activeLayout = Utils.currentLayout();
            if (activeLayout && activeLayout.focusIndex >= 0)
                activeLayout.toggleTileMute(activeLayout.focusIndex);
        }
    }

    Shortcut {
        sequences: ["F11", StandardKey.FullScreen]
        onActivated: {
            if (visibility === Window.FullScreen) {
                visibility = Window.Windowed;
            } else {
                visibility = Window.FullScreen;
            }
        }
    }

    Shortcut {
        sequence: "Ctrl+N"
        onActivated: rootWindow.openAuxiliaryWindow()
    }

    // Viewports Grid or Placeholder (fills the window)
    Item {
        anchors.fill: parent

        // Placeholder when no view is selected
        Rectangle {
            anchors.fill: parent
            color: "#0f151b"
            visible: auxWindow.layoutIndex === -1

            // Seledynowa ramka wewnątrz pustego pola (matching the archive viewport placeholder style)
            Rectangle {
                anchors.fill: parent
                anchors.margins: 16
                color: "transparent"
                border.color: "#00f5d4"
                border.width: 1.5
                radius: 8
            }

            ColumnLayout {
                anchors.centerIn: parent
                spacing: 12

                Image {
                    Layout.preferredWidth: 64
                    Layout.preferredHeight: 64
                    Layout.alignment: Qt.AlignHCenter
                    sourceSize: Qt.size(64, 64)
                    fillMode: Image.PreserveAspectFit
                    source: "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='%2300f5d4' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'><rect x='2' y='3' width='20' height='14' rx='2' ry='2'></rect><line x1='8' y1='21' x2='16' y2='21'></line><line x1='12' y1='17' x2='12' y2='21'></line></svg>"
                }

                Text {
                    text: qsTr("LNG_00017")
                    color: "#00f5d4"
                    font.bold: true
                    font.pixelSize: 18
                    Layout.alignment: Qt.AlignHCenter
                }

                Text {
                    text: qsTr("LNG_00016")
                    color: "#8898a6"
                    font.pixelSize: 12
                    Layout.alignment: Qt.AlignHCenter
                }
            }
        }

        // Viewports Layout inside StackLayout
        StackLayout {
            id: stackLayout
            anchors.fill: parent
            visible: auxWindow.layoutIndex !== -1

            Repeater {
                id: layoutRepeater
                model: layoutsModel

                ViewportsLayout {
                    model: layoutModel
                    focus: true
                }
            }
        }

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.NoButton
            z: 1
            onWheel: {
                var layout = layoutRepeater.itemAt(auxWindow.layoutIndex);
                if (wheel.modifiers & Qt.ControlModifier) {
                    if (layout) {
                        var zp = mapToItem(layout, wheel.x, wheel.y);
                        if (layout.digitalZoomAt(zp.x, zp.y, rootWindow.wheelDeltaY(wheel))) {
                            wheel.accepted = true;
                            return;
                        }
                    }
                    wheel.accepted = false;
                    return;
                }
                if (topToolBarMouseArea.containsMouse) {
                    wheel.accepted = true;
                    return;
                }
                if (layout) {
                    var lp = mapToItem(layout, wheel.x, wheel.y);
                    if (layout.boxZoomWheelAt(lp.x, lp.y, wheel.angleDelta.y, wheel.modifiers)) {
                        wheel.accepted = true;
                        return;
                    }
                }
                if (layout && layout.fullScreenIndex >= 0) {
                    var delta = rootWindow.wheelDeltaY(wheel);
                    if (delta !== 0 && rootWindow.wheelStepAllowed())
                        layout.stepMaximizedCamera(delta > 0 ? 1 : -1);
                    wheel.accepted = true;
                    return;
                }
                if (layout && layout.size && layout.size.width === 1 && layout.size.height === 1) {
                    return;
                }
                rootWindow.handleLayoutWheel(wheel, layoutsModel, auxWindow.layoutIndex, function(idx) {
                    auxWindow.layoutIndex = idx;
                });
            }
        }
    }

    // --- Absolute positioned hover-slide toolbar ---

    // Stays up for 2 seconds after the pointer leaves the bar, then slides away.
    Timer {
        id: keepVisibleTimer
        interval: 2000
        repeat: false
    }

    // Hover area at the very top edge of the window to slide down the top bar
    MouseArea {
        id: hoverArea
        height: 12
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        hoverEnabled: true
        z: 99999
        onContainsMouseChanged: {
            if (containsMouse) {
                keepVisibleTimer.stop();
            } else if (!topToolBarMouseArea.containsMouse) {
                keepVisibleTimer.start();
            }
        }
    }

    // Sleek premium horizontal top bar for settings and grid layout options
    Rectangle {
        id: topToolBar
        height: 44
        anchors.left: parent.left
        anchors.right: parent.right
        color: "#cc121214"
        z: 9999

        // Slide animation based on hover states of the top edge or the bar itself
        y: (!topBarAutoCollapse || hoverArea.containsMouse || topToolBarMouseArea.containsMouse || keepVisibleTimer.running) ? 0 : -height

        Behavior on y {
            NumberAnimation {
                duration: 200
                easing.type: Easing.OutCubic
            }
        }

        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: 1
            color: "#2a3540"
            z: 10
        }

        MouseArea {
            id: topToolBarMouseArea
            anchors.fill: parent
            hoverEnabled: true
            onContainsMouseChanged: {
                if (containsMouse) {
                    keepVisibleTimer.stop();
                } else if (!hoverArea.containsMouse) {
                    keepVisibleTimer.start();
                }
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 8
                anchors.rightMargin: 8
                spacing: 6

                Button {
                    id: quitButton
                    Layout.preferredWidth: 30
                    Layout.preferredHeight: 30
                    Layout.alignment: Qt.AlignVCenter

                    contentItem: Text {
                        text: "✕"
                        font.bold: true
                        font.pixelSize: 14
                        color: "white"
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }

                    background: Rectangle {
                        color: quitButton.pressed ? "#cc2929" : (quitButton.hovered ? "#ff4d4d" : "#d63333")
                        radius: 15
                    }

                    onClicked: auxWindow.requestQuit()
                }

                Button {
                    id: optionsButton
                    Layout.preferredWidth: 30
                    Layout.preferredHeight: 30
                    Layout.alignment: Qt.AlignVCenter

                    contentItem: Image {
                        anchors.centerIn: parent
                        width: 18
                        height: 18
                        sourceSize.width: 36
                        sourceSize.height: 36
                        fillMode: Image.PreserveAspectFit
                        source: {
                            var colorStr = optionsButton.hovered ? "%23ff9e00" : "%23ff7a00";
                            return "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' width='24' height='24' viewBox='0 0 24 24'><path fill='" + colorStr + "' fill-rule='evenodd' d='M13.47 23.49C13.84 23.39 13.84 23.38 14.03 21.57C14.14 20.49 14.10 20.56 14.78 20.35C14.97 20.29 15.42 20.10 15.78 19.92C16.14 19.74 16.47 19.60 16.52 19.60C16.56 19.60 16.95 19.88 17.38 20.23C18.15 20.85 18.65 21.21 18.80 21.26C18.90 21.29 19.13 21.18 19.35 20.99C20.23 20.23 21.19 19.22 21.27 18.96C21.31 18.84 21.17 18.45 21.09 18.45C21.07 18.45 21.05 18.42 21.05 18.38C21.05 18.34 21.02 18.30 20.98 18.28C20.93 18.27 20.90 18.22 20.90 18.19C20.90 18.15 20.86 18.10 20.80 18.06C20.74 18.03 20.70 17.97 20.70 17.94C20.70 17.91 20.67 17.86 20.63 17.83C20.56 17.77 19.79 16.81 19.67 16.63C19.61 16.53 19.63 16.46 19.94 15.77C20.13 15.36 20.35 14.84 20.42 14.61C20.54 14.25 20.61 14.14 20.70 14.12C20.71 14.12 20.89 14.10 21.10 14.08C21.31 14.06 21.57 14.02 21.68 14.00C21.79 13.97 22.12 13.93 22.43 13.90C23.29 13.81 23.39 13.78 23.45 13.54C23.64 12.83 23.64 11.00 23.45 10.42C23.39 10.23 23.23 10.18 22.52 10.10C21.97 10.03 21.83 10.01 21.43 9.95C21.26 9.92 21.03 9.90 20.92 9.90C20.64 9.90 20.60 9.85 20.35 9.17C20.23 8.84 20.01 8.32 19.86 8.02L19.58 7.46L19.73 7.27C19.87 7.08 20.28 6.58 20.56 6.26C20.64 6.17 20.70 6.07 20.70 6.04C20.70 6.02 20.73 5.98 20.77 5.97C20.82 5.95 20.85 5.91 20.85 5.87C20.85 5.83 20.90 5.77 20.95 5.74C21.01 5.70 21.05 5.65 21.05 5.61C21.05 5.58 21.07 5.55 21.09 5.55C21.16 5.55 21.31 5.16 21.28 5.04C21.26 4.93 20.67 4.24 20.12 3.67C19.68 3.21 19.01 2.70 18.85 2.70C18.76 2.70 18.25 3.07 17.40 3.75C16.65 4.35 16.40 4.50 16.34 4.36C16.30 4.26 15.15 3.75 14.46 3.53C14.13 3.42 14.13 3.42 14.00 2.31C13.83 0.87 13.79 0.70 13.65 0.59C13.34 0.36 10.95 0.34 10.39 0.56C10.20 0.63 10.18 0.74 10.00 2.15C9.92 2.82 9.83 3.39 9.81 3.41C9.79 3.43 9.51 3.54 9.20 3.65C8.55 3.88 8.08 4.09 7.74 4.31L7.50 4.46L7.31 4.33C7.20 4.26 6.69 3.86 6.18 3.45C5.59 2.98 5.20 2.70 5.13 2.70C4.87 2.70 3.53 3.93 2.92 4.73C2.65 5.09 2.65 5.09 2.71 5.26C2.75 5.35 2.82 5.46 2.87 5.49C2.91 5.53 2.95 5.59 2.95 5.63C2.95 5.66 2.98 5.70 3.02 5.72C3.07 5.73 3.10 5.78 3.10 5.82C3.10 5.86 3.13 5.90 3.17 5.92C3.22 5.93 3.25 5.98 3.25 6.02C3.25 6.06 3.27 6.10 3.29 6.11C3.33 6.12 3.59 6.44 4.19 7.18L4.41 7.45L4.08 8.12C3.90 8.48 3.68 9.01 3.59 9.29C3.42 9.83 3.35 9.90 3.05 9.90C2.96 9.90 2.60 9.94 2.24 10.00C1.87 10.05 1.38 10.12 1.15 10.15C0.67 10.21 0.64 10.23 0.56 10.38C0.36 10.76 0.35 12.98 0.55 13.57C0.61 13.76 0.75 13.81 1.73 13.93C2.08 13.98 2.58 14.04 2.84 14.07C3.39 14.14 3.40 14.15 3.57 14.68C3.65 14.89 3.86 15.40 4.05 15.80C4.37 16.45 4.39 16.53 4.33 16.62C4.26 16.73 3.56 17.58 3.30 17.90C3.22 17.99 3.15 18.09 3.15 18.11C3.15 18.13 3.12 18.17 3.07 18.18C3.03 18.20 3.00 18.24 3.00 18.27C3.00 18.31 2.96 18.37 2.92 18.41C2.80 18.50 2.65 18.85 2.69 18.95C2.83 19.36 4.83 21.30 5.11 21.30C5.24 21.30 5.48 21.13 6.50 20.31C7.03 19.88 7.42 19.60 7.49 19.60C7.55 19.60 7.70 19.66 7.84 19.74C8.14 19.92 8.93 20.26 9.35 20.40C9.82 20.55 9.82 20.54 9.92 21.27C10.16 23.07 10.20 23.37 10.24 23.41C10.42 23.59 12.89 23.65 13.47 23.49ZM10.81 16.90C9.11 16.44 7.86 15.30 7.22 13.62C7.15 13.43 7.11 13.25 7.12 13.22C7.13 13.18 7.12 13.14 7.10 13.12C7.07 13.11 7.05 13.05 7.05 13.01C7.06 12.96 7.06 12.91 7.05 12.89C7.04 12.87 7.03 12.81 7.03 12.75C7.02 12.70 7.01 12.64 7.00 12.62C7.00 12.61 7.00 12.31 7.00 11.95C7.00 11.59 7.00 11.29 7.00 11.28C7.01 11.26 7.02 11.21 7.03 11.15C7.03 11.10 7.04 11.03 7.05 11.01C7.06 10.99 7.06 10.96 7.06 10.94C7.05 10.92 7.10 10.75 7.16 10.57C7.67 8.89 9.08 7.55 10.80 7.10C11.32 6.96 12.68 6.97 13.26 7.12C14.67 7.50 15.84 8.47 16.51 9.82C16.67 10.14 16.87 10.65 16.88 10.78C16.88 10.80 16.90 10.86 16.92 10.91C16.94 10.96 16.95 11.03 16.93 11.07C16.92 11.11 16.92 11.16 16.94 11.17C16.96 11.19 16.98 11.27 16.98 11.34C16.99 11.41 16.99 11.48 17.00 11.49C17.01 11.50 17.01 12.55 17.00 12.56C16.99 12.57 16.99 12.64 16.98 12.71C16.98 12.78 16.96 12.86 16.94 12.88C16.92 12.89 16.92 12.94 16.93 12.98C16.95 13.02 16.94 13.08 16.91 13.12C16.88 13.15 16.86 13.20 16.88 13.21C16.89 13.22 16.85 13.39 16.78 13.58C16.26 15.12 15.07 16.26 13.43 16.83C12.88 17.02 11.40 17.06 10.81 16.90Z'/></svg>";
                        }
                    }

                    background: Rectangle {
                        color: optionsButton.pressed ? "#cc121214" : (optionsButton.hovered ? "#3a4550" : "#1c242c")
                        radius: 15
                        border.color: optionsButton.hovered ? "#ff9e00" : "#2a3540"
                        border.width: 1
                    }

                    onClicked: {
                        if (sidebarWindow) {
                            sidebarWindow.visible = !sidebarWindow.visible;
                            if (sidebarWindow.visible) {
                                sidebarWindow.raise();
                                sidebarWindow.requestActivate();
                            }
                        }
                    }

                    ToolTip.delay: Compact.toolTipDelay
                    ToolTip.timeout: Compact.toolTipTimeout
                    ToolTip.visible: optionsButton.hovered
                    ToolTip.text: qsTr("LNG_00015")
                }

                Button {
                    id: newWindowButton
                    Layout.preferredWidth: 30
                    Layout.preferredHeight: 30
                    Layout.alignment: Qt.AlignVCenter

                    contentItem: Image {
                        anchors.centerIn: parent
                        width: 16
                        height: 16
                        sourceSize.width: 16
                        sourceSize.height: 16
                        fillMode: Image.PreserveAspectFit
                        source: {
                            var colorStr = newWindowButton.hovered ? "%23c084fc" : "%23a855f7";
                            return "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' width='24' height='24' viewBox='0 0 24 24' fill='none' stroke='" + colorStr + "' stroke-width='2.5' stroke-linecap='round' stroke-linejoin='round'><rect x='2' y='3' width='14' height='12' rx='2' ry='2'></rect><path d='M8 21h8'></path><path d='M12 17v4'></path><path d='M22 8v10a2 2 0 0 1-2 2H10'></path></svg>";
                        }
                    }

                    background: Rectangle {
                        color: newWindowButton.pressed ? "#cc121214" : (newWindowButton.hovered ? "#3a4550" : "#1c242c")
                        radius: 15
                        border.color: newWindowButton.hovered ? "#c084fc" : "#2a3540"
                        border.width: 1
                    }

                    onClicked: {
                        rootWindow.openAuxiliaryWindow();
                    }

                    ToolTip.delay: Compact.toolTipDelay
                    ToolTip.timeout: Compact.toolTipTimeout
                    ToolTip.visible: newWindowButton.hovered
                    ToolTip.text: qsTr("LNG_00014")
                }

                Button {
                    id: instructionsButton
                    Layout.preferredWidth: 30
                    Layout.preferredHeight: 30
                    Layout.alignment: Qt.AlignVCenter

                    contentItem: Image {
                        anchors.centerIn: parent
                        width: 16
                        height: 16
                        sourceSize.width: 16
                        sourceSize.height: 16
                        fillMode: Image.PreserveAspectFit
                        source: {
                            var colorStr = instructionsButton.hovered ? "%23facc15" : "%23eab308";
                            return "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' width='24' height='24' viewBox='0 0 24 24' fill='none' stroke='" + colorStr + "' stroke-width='2.5' stroke-linecap='round' stroke-linejoin='round'><path d='M2 3h6a4 4 0 0 1 4 4v14a3 3 0 0 0-3-3H2z'></path><path d='M22 3h-6a4 4 0 0 0-4 4v14a3 3 0 0 1 3-3h7z'></path></svg>";
                        }
                    }

                    background: Rectangle {
                        color: instructionsButton.pressed ? "#cc121214" : (instructionsButton.hovered ? "#3a4550" : "#1c242c")
                        radius: 15
                        border.color: instructionsButton.hovered ? "#facc15" : "#2a3540"
                        border.width: 1
                    }

                    onClicked: {
                        instructionsWindow.show();
                    }

                    ToolTip.delay: Compact.toolTipDelay
                    ToolTip.timeout: Compact.toolTipTimeout
                    ToolTip.visible: instructionsButton.hovered
                    ToolTip.text: qsTr("LNG_00013")
                }

                Rectangle {
                    width: 1
                    height: 20
                    color: "#2a3540"
                    Layout.alignment: Qt.AlignVCenter
                }

                Text {
                    text: qsTr("LNG_00012")
                    color: "#8898a6"
                    font.bold: true
                    font.pixelSize: 11
                    Layout.alignment: Qt.AlignVCenter
                }

                RowLayout {
                    spacing: 4

                    Button {
                        id: fullScreenBtn
                        Layout.preferredWidth: 28
                        Layout.preferredHeight: 28

                        property bool isActive: auxWindow.visibility === Window.FullScreen

                        contentItem: Image {
                            anchors.centerIn: parent
                            width: 14
                            height: 14
                            source: {
                                var colorStr = fullScreenBtn.isActive ? "white" : (fullScreenBtn.hovered ? "white" : "%238898a6");
                                if (fullScreenBtn.isActive) {
                                    return "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='" + colorStr + "' stroke-width='2.5' stroke-linecap='round' stroke-linejoin='round'><path d='M4 10h6V4m10 6h-6V4M4 14h6v6m10-6h-6v6'></path></svg>";
                                } else {
                                    return "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='" + colorStr + "' stroke-width='2.5' stroke-linecap='round' stroke-linejoin='round'><path d='M8 3H5a2 2 0 0 0-2 2v3m18 0V5a2 2 0 0 0-2-2h-3m0 18h3a2 2 0 0 0 2-2v-3M3 16v3a2 2 0 0 0 2 2h3'></path></svg>";
                                }
                            }
                        }

                        background: Rectangle {
                            color: fullScreenBtn.isActive ? "#ff7a00" : (fullScreenBtn.pressed ? "#cc121214" : (fullScreenBtn.hovered ? "#3a4550" : "#1c242c"))
                            radius: 4
                            border.color: fullScreenBtn.isActive ? "#ff9e00" : (fullScreenBtn.hovered ? "#8898a6" : "#2a3540")
                            border.width: 1
                        }

                        onClicked: {
                            if (auxWindow.visibility === Window.FullScreen) {
                                auxWindow.visibility = Window.Windowed;
                            } else {
                                auxWindow.visibility = Window.FullScreen;
                            }
                        }

                        ToolTip.delay: Compact.toolTipDelay
                        ToolTip.timeout: Compact.toolTipTimeout
                        ToolTip.visible: fullScreenBtn.hovered
                        ToolTip.text: qsTr("LNG_00011")
                    }

                    Switch {
                        id: lockGridSwitch
                        checked: generalSettings ? generalSettings.lockGridSize : false
                        text: qsTr("LNG_00010")

                        Layout.preferredHeight: 28
                        Layout.alignment: Qt.AlignVCenter

                        indicator: Rectangle {
                            implicitWidth: 36
                            implicitHeight: 18
                            x: lockGridSwitch.leftPadding
                            y: parent.height / 2 - height / 2
                            radius: 9
                            color: lockGridSwitch.checked ? "#ff7a00" : "#1c242c"
                            border.color: lockGridSwitch.checked ? "#ff9e00" : "#2a3540"
                            border.width: 1

                            Rectangle {
                                x: lockGridSwitch.checked ? parent.width - width - 2 : 2
                                y: 2
                                width: 14
                                height: 14
                                radius: 7
                                color: "white"

                                Behavior on x {
                                    NumberAnimation { duration: 150 }
                                }
                            }
                        }

                        contentItem: Text {
                            text: lockGridSwitch.text
                            font.bold: true
                            font.pixelSize: 10
                            color: lockGridSwitch.checked ? "white" : (lockGridSwitch.hovered ? "#ffffff" : "#8898a6")
                            verticalAlignment: Text.AlignVCenter
                            leftPadding: lockGridSwitch.indicator.width + 6
                        }

                        onCheckedChanged: {
                            if (generalSettings) {
                                generalSettings.lockGridSize = checked;
                            }
                        }
                    }

                    Rectangle {
                        width: 1
                        height: 20
                        color: "#2a3540"
                        Layout.alignment: Qt.AlignVCenter
                    }

                    Repeater {
                        model: [1, 2, 3, 4]
                        delegate: Button {
                            id: gridBtn
                            property int gridSize: modelData
                            text: gridSize + "x" + gridSize
                            enabled: !lockGridSwitch.checked && auxWindow.layoutIndex !== -1

                            Layout.preferredWidth: 30
                            Layout.preferredHeight: 30

                            property bool isActive: {
                                try {
                                    var curr = auxWindow.selectedLayoutModel;
                                    return curr && curr.size.width === gridSize && curr.size.height === gridSize;
                                } catch(e) {
                                    return false;
                                }
                            }

                            contentItem: Text {
                                text: gridBtn.text
                                font.bold: true
                                font.pixelSize: 10
                                color: gridBtn.enabled ? (gridBtn.isActive ? "white" : (gridBtn.hovered ? "#ffffff" : "#8898a6")) : "#555555"
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }

                            background: Rectangle {
                                color: gridBtn.isActive ? "#ff7a00" : (gridBtn.pressed ? "#cc121214" : (gridBtn.hovered ? "#3a4550" : "#1c242c"))
                                radius: 15
                                border.color: gridBtn.isActive ? "#ff9e00" : (gridBtn.hovered ? "#8898a6" : "#2a3540")
                                border.width: 1
                                opacity: gridBtn.enabled ? 1.0 : 0.4
                            }

                            onClicked: {
                                auxWindow.changeGridSize(gridSize);
                            }
                        }
                    }

                    Button {
                        id: moreOptionsButton
                        text: qsTr("Grid Tools")
                        Layout.preferredWidth: 30
                        Layout.preferredHeight: 30
                        Layout.alignment: Qt.AlignVCenter

                        contentItem: Image {
                            anchors.centerIn: parent
                            width: 16
                            height: 16
                            sourceSize.width: 16
                            sourceSize.height: 16
                            fillMode: Image.PreserveAspectFit
                            source: {
                                var colorStr = moreOptionsButton.hovered ? "white" : "%238898a6";
                                return "data:image/svg+xml;utf8,<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='" + colorStr + "' stroke-width='2.5' stroke-linecap='round' stroke-linejoin='round'><line x1='3' y1='8' x2='21' y2='8'></line><line x1='3' y1='16' x2='21' y2='16'></line><line x1='8' y1='3' x2='8' y2='21'></line><line x1='16' y1='3' x2='16' y2='21'></line></svg>";
                            }
                        }

                        background: Rectangle {
                            color: moreOptionsButton.pressed ? "#cc121214" : (moreOptionsButton.hovered ? "#3a4550" : "#1c242c")
                            radius: 15
                            border.color: moreOptionsButton.hovered ? "#ff9e00" : "#2a3540"
                            border.width: 1
                        }

                        onClicked: {
                            if (toolsWindow) {
                                toolsWindow.visible = !toolsWindow.visible;
                                if (toolsWindow.visible) {
                                    toolsWindow.raise();
                                    toolsWindow.requestActivate();
                                }
                            }
                        }

                        ToolTip.delay: Compact.toolTipDelay
                        ToolTip.timeout: Compact.toolTipTimeout
                        ToolTip.visible: moreOptionsButton.hovered
                        ToolTip.text: moreOptionsButton.text
                    }
                }

                Item {
                    Layout.fillWidth: true // Spacer to push existing views to the right
                }

                // Right-aligned Existing Views/Presets selector
                Text {
                    text: qsTr("LNG_00008")
                    color: "#8898a6"
                    font.bold: true
                    font.pixelSize: 11
                    Layout.alignment: Qt.AlignVCenter
                }

                Flickable {
                    id: layoutButtonFlick
                    Layout.fillWidth: true
                    Layout.preferredHeight: 36
                    contentWidth: layoutButtonRow.implicitWidth
                    contentHeight: height
                    flickableDirection: Flickable.HorizontalFlick
                    boundsBehavior: Flickable.StopAtBounds
                    clip: true

                    Row {
                        id: layoutButtonRow
                        spacing: 4
                        height: parent.height

                        Repeater {
                            model: rootWindow.layoutGroupModel
                            delegate: Button {
                                id: groupBtn
                                property string groupName: modelData
                                property double groupMenuClosedAt: 0
                                readonly property bool holdsCurrent: {
                                    var order = rootWindow.layoutOrderRevision;
                                    if (order < 0)
                                        return false;
                                    return rootWindow.layoutGroupOf(layoutsModel, auxWindow.layoutIndex) === groupName;
                                }
                                text: groupName
                                height: 30
                                anchors.verticalCenter: parent.verticalCenter
                                leftPadding: 12
                                rightPadding: 12
                                onClicked: {
                                    // A press outside the menu closes it before this click arrives, so a fresh close is the same click.
                                    if (groupMenu.visible || Date.now() - groupMenuClosedAt < 300) {
                                        groupMenu.close();
                                        return;
                                    }
                                    groupMenu.popup(groupBtn, 0, groupBtn.height);
                                }
                                contentItem: Text {
                                    text: groupBtn.text
                                    font.bold: true
                                    font.pixelSize: 10
                                    color: groupBtn.holdsCurrent ? "#121214" : (groupBtn.hovered ? "#ffffff" : "#ff9e00")
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                }
                                background: Rectangle {
                                    color: groupBtn.holdsCurrent ? "#ff9e00" : (groupBtn.pressed ? "#cc121214" : (groupBtn.hovered ? "#3a4550" : "#1c242c"))
                                    radius: 15
                                    border.color: "#ff9e00"
                                    border.width: 1
                                }
                                ToolTip.delay: Compact.toolTipDelay
                                ToolTip.timeout: Compact.toolTipTimeout
                                ToolTip.visible: groupBtn.hovered && !groupMenu.visible
                                ToolTip.text: qsTr("Choose a layout in %1").arg(groupName)

                                Menu {
                                    id: groupMenu
                                    onClosed: groupBtn.groupMenuClosedAt = Date.now()
                                    margins: 6
                                    topPadding: 5
                                    bottomPadding: 5
                                    background: Rectangle {
                                        implicitWidth: 180
                                        color: "#111114"
                                        border.color: "#16FFFFFF"
                                        border.width: 1
                                        radius: 6
                                    }
                                    Instantiator {
                                        model: rootWindow.layoutsInGroup(layoutsModel, groupBtn.groupName)
                                        delegate: MenuItem {
                                            id: groupLayoutItem
                                            property int layoutIndex: modelData
                                            readonly property bool isActive: auxWindow.layoutIndex === layoutIndex
                                            text: {
                                                var order = rootWindow.layoutOrderRevision;
                                                if (order < 0)
                                                    return "";
                                                return rootWindow.layoutDisplayName(layoutsModel, layoutIndex);
                                            }
                                            leftPadding: 12
                                            onTriggered: auxWindow.layoutIndex = layoutIndex
                                            contentItem: Text {
                                                text: groupLayoutItem.text
                                                font.pixelSize: 11
                                                font.bold: false
                                                color: (groupLayoutItem.isActive || groupLayoutItem.hovered) ? "#38BDF8" : "#F4F4F5"
                                                horizontalAlignment: Text.AlignLeft
                                                verticalAlignment: Text.AlignVCenter
                                            }
                                            background: Rectangle {
                                                implicitWidth: 160
                                                implicitHeight: 22
                                                color: (groupLayoutItem.isActive || groupLayoutItem.hovered) ? "#3F3F46" : "transparent"
                                                radius: 4
                                            }
                                        }
                                        onObjectAdded: groupMenu.insertItem(index, object)
                                        onObjectRemoved: groupMenu.removeItem(object)
                                    }
                                }
                            }
                        }

                        Repeater {
                            model: rootWindow.toolbarLayoutModel
                            delegate: Button {
                                id: viewBtn
                                property int layoutIndex: modelData

                                text: {
                                    var order = rootWindow.layoutOrderRevision;
                                    if (order < 0)
                                        return "";
                                    return rootWindow.layoutDisplayName(layoutsModel, layoutIndex);
                                }

                                height: 30
                                anchors.verticalCenter: parent.verticalCenter
                                leftPadding: 12
                                rightPadding: 12

                                property bool isActive: auxWindow.layoutIndex === layoutIndex

                                contentItem: Text {
                                    text: viewBtn.text.toUpperCase()
                                    font.bold: true
                                    font.pixelSize: 10
                                    color: viewBtn.isActive ? "#121214" : (viewBtn.hovered ? "#ffffff" : "#8898a6")
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                }

                                background: Rectangle {
                                    color: viewBtn.isActive ? "#00f5d4" : (viewBtn.pressed ? "#cc121214" : (viewBtn.hovered ? "#3a4550" : "#1c242c"))
                                    radius: 15
                                    border.color: viewBtn.isActive ? "#00f5d4" : (viewBtn.hovered ? "#8898a6" : "#2a3540")
                                    border.width: 1
                                }

                                onClicked: auxWindow.layoutIndex = layoutIndex
                            }
                        }
                    }

                    MouseArea {
                        anchors.fill: parent
                        acceptedButtons: Qt.NoButton
                        onWheel: {
                            if (layoutButtonFlick.contentWidth <= layoutButtonFlick.width) {
                                wheel.accepted = true;
                                return;
                            }
                            var delta = wheel.angleDelta.y !== 0 ? wheel.angleDelta.y : wheel.angleDelta.x;
                            // Wheel up slides the layout buttons to the right.
                            layoutButtonFlick.contentX = Math.max(0, Math.min(layoutButtonFlick.contentWidth - layoutButtonFlick.width,
                                                                              layoutButtonFlick.contentX + delta));
                            wheel.accepted = true;
                        }
                    }
                }
            }
        }
    }

    InstructionsWindow {
        id: instructionsWindow
        visible: false
    }

    ConfirmDialog {
        id: quitConfirmDialog
        title: qsTr("LNG_00007")
        message: qsTr("LNG_00006")
        confirmButtonText: qsTr("LNG_00005")
        cancelButtonText: qsTr("LNG_00004")
        isDanger: true
        onAccepted: auxWindow.finishQuit()
    }

}
