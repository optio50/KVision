import QtQuick 2.11
import QtQuick.Window 2.15
import QtQuick.Layouts 1.11
import QtQuick.Controls 2.4
import CCTV_Viewer.Core 1.0
import CCTV_Viewer.Themes 1.0
import CCTV_Viewer.Utils 1.0

Window {
    id: toolsWindow
    // A plain window goes behind the wall as soon as the wall is full screen.
    // A dialog owned by the wall stays in front of it, including over the panel.
    transientParent: rootWindow
    flags: Qt.Dialog
    title: qsTr("LNG_00299")
    width: 380
    // The contents stop at Merge Highlighted Cells. The window is that tall, so that section is the bottom.
    height: page1Layout.implicitHeight + 32
    color: "#0f151b"
    x: rootWindow.x + (rootWindow.width - width) / 2
    y: rootWindow.y + (rootWindow.height - height) / 2

    ColumnLayout {
            id: page1Layout
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 16
            spacing: 20

            Text {
                text: qsTr("LNG_00299")
                color: "#00f5d4"
                font {
                    pixelSize: 16
                    bold: true
                }
            }

            Text {
                visible: rootWindow.layoutSourceGrid !== ""
                text: qsTr("Derived from %1").arg(rootWindow.layoutSourceGrid)
                color: "#a0aec0"
                font.pixelSize: 13
                // One line. A wrapping line inside this scroller grows the contents without bound.
                Layout.preferredHeight: 18
                Layout.maximumHeight: 18
                elide: Text.ElideRight
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                TextField {
                    id: layoutNameField
                    Layout.fillWidth: true
                    Layout.preferredHeight: 36
                    enabled: {
                        var layout = Utils.currentModel();
                        return layout && layout !== rootWindow.scratchLayout;
                    }
                    selectByMouse: true
                    placeholderText: qsTr("Layout name")
                    color: "white"
                    font.pixelSize: 13
                    background: Rectangle {
                        color: "#0f151b"
                        radius: 4
                        border.color: layoutNameField.activeFocus ? "#ff7a00" : "#2a3540"
                        border.width: 1
                    }
                    property string shownName: {
                        var rev = rootWindow.layoutOrderRevision;
                        if (rev < 0)
                            return "";
                        var layout = Utils.currentModel();
                        if (!layout || layout === rootWindow.scratchLayout)
                            return "";
                        return layout.name || "";
                    }
                    onShownNameChanged: {
                        if (!activeFocus)
                            text = shownName;
                    }
                    Component.onCompleted: text = shownName
                    onEditingFinished: {
                        var layout = Utils.currentModel();
                        if (!layout || layout === rootWindow.scratchLayout)
                            return;
                        var next = text.trim();
                        if ((layout.name || "") === next)
                            return;
                        layout.name = next;
                        rootWindow.noteLayoutEdited();
                    }
                }

                Button {
                    id: newLayoutButton
                    text: qsTr("New layout")
                    Layout.preferredWidth: newLayoutLabel.implicitWidth + 28
                    Layout.preferredHeight: 36
                    onClicked: {
                        toolsUnlockSwitch.checked = true;
                        rootWindow.createBlankLayout();
                        layoutNameField.text = "";
                        layoutNameField.forceActiveFocus();
                    }
                    background: Rectangle {
                        color: newLayoutButton.pressed ? "#cc121214" : (newLayoutButton.hovered ? "#3a4550" : "#1c242c")
                        radius: 6
                        border.color: newLayoutButton.hovered ? "#8898a6" : "#2a3540"
                        border.width: 1
                    }
                    contentItem: Text {
                        id: newLayoutLabel
                        text: newLayoutButton.text
                        color: newLayoutButton.hovered ? "#ffffff" : "#a0aec0"
                        font.pixelSize: 11
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    ToolTip.delay: Compact.toolTipDelay
                    ToolTip.timeout: Compact.toolTipTimeout
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Add an empty layout. Type its name, then type a size or pick a hero.")
                }
            }

            Switch {
                id: toolsUnlockSwitch
                text: qsTr("LNG_00298")
                checked: false
                Layout.fillWidth: true
                
                indicator: Rectangle {
                    implicitWidth: 40
                    implicitHeight: 20
                    x: toolsUnlockSwitch.leftPadding
                    y: parent.height / 2 - height / 2
                    radius: 10
                    color: toolsUnlockSwitch.checked ? "#ff7a00" : "#1c242c"
                    border.color: toolsUnlockSwitch.checked ? "#ff9e00" : "#2a3540"
                    border.width: 1

                    Rectangle {
                        x: toolsUnlockSwitch.checked ? parent.width - width - 2 : 2
                        y: 2
                        width: 16
                        height: 16
                        radius: 8
                        color: "white"
                        
                        Behavior on x {
                            NumberAnimation { duration: 150 }
                        }
                    }
                }
                
                contentItem: Text {
                    text: toolsUnlockSwitch.text
                    font.pixelSize: 12
                    font.bold: true
                    color: toolsUnlockSwitch.checked ? "#ff7a00" : "#a0aec0"
                    verticalAlignment: Text.AlignVCenter
                    leftPadding: toolsUnlockSwitch.indicator.width + toolsUnlockSwitch.spacing
                }
            }

            GroupBox {
                title: qsTr("LNG_00297")
                Layout.fillWidth: true

                background: Rectangle {
                    color: "#141a21"
                    border.color: "#2a3540"
                    border.width: 1
                    radius: 8
                }
                label: Row {
                    spacing: 6
                    Text {
                        text: parent.parent.title
                        color: "#00f5d4"
                        font.bold: true
                        font.pixelSize: 12
                    }
                    HelpMark {
                        anchors.verticalCenter: parent.verticalCenter
                        tip: qsTr("Type columns x rows and press Enter. Each side is 1 to 99, such as 6x6, 2x3, or 18x18. Enter applies that size to the open layout. A smaller size drops cells past it. The box waits while this pane is locked, while a tile is full screen, or while grid size is locked.")
                    }
                }

                ColumnLayout {
                    anchors.fill: parent
                    spacing: 8

                    TextField {
                        id: divisionField
                        Layout.fillWidth: true
                        Layout.preferredHeight: 36
                        enabled: toolsUnlockSwitch.checked
                               && !generalSettings.lockGridSize
                               && !(Utils.currentLayout() && Utils.currentLayout().fullScreenIndex >= 0)
                        selectByMouse: true
                        placeholderText: qsTr("6x6")
                        horizontalAlignment: TextInput.AlignHCenter
                        color: divisionField.enabled ? "white" : "#555555"
                        font.pixelSize: 13
                        opacity: divisionField.enabled ? 1.0 : 0.4
                        background: Rectangle {
                            color: "#0f151b"
                            radius: 4
                            border.color: divisionField.activeFocus ? "#ff7a00" : "#2a3540"
                            border.width: 1
                        }
                        property string shownSize: {
                            var layout = Utils.currentModel();
                            if (!layout || !layout.size || layout.size.width < 1 || layout.size.height < 1)
                                return "";
                            return layout.size.width + qsTr("LNG_00295") + layout.size.height;
                        }
                        onShownSizeChanged: {
                            if (!activeFocus)
                                text = shownSize;
                        }
                        Component.onCompleted: text = shownSize
                        onEditingFinished: applyTypedSize()
                        Keys.onEscapePressed: {
                            event.accepted = true;
                            text = shownSize;
                            focus = false;
                        }

                        function str2size(str) {
                            var separatorTr = qsTr("LNG_00295").toLowerCase();
                            var extra = (separatorTr.length === 1 && separatorTr !== "x") ? separatorTr : "";
                            var typed = String(str).replace(/\s+/g, "").toLowerCase();
                            var regexp = new RegExp("^[1-9][0-9]?[x%1][1-9][0-9]?$".arg(extra));
                            if (!regexp.test(typed))
                                return null;
                            var parts = typed.split(new RegExp("[x%1]".arg(extra)));
                            if (parts.length !== 2)
                                return null;
                            return Qt.size(parseInt(parts[0], 10), parseInt(parts[1], 10));
                        }

                        function applyTypedSize() {
                            var next = str2size(text);
                            var layout = Utils.currentModel();
                            var wall = Utils.currentLayout();
                            var blocked = !toolsUnlockSwitch.checked
                                    || generalSettings.lockGridSize
                                    || (wall && wall.fullScreenIndex >= 0);
                            if (blocked || !layout || !next) {
                                text = shownSize;
                                return;
                            }
                            text = next.width + qsTr("LNG_00295") + next.height;
                            if (layout.size && layout.size.width === next.width && layout.size.height === next.height)
                                return;
                            layout.size = next;
                        }
                    }
                }
            }

            GroupBox {
                title: qsTr("Hero layouts")
                Layout.fillWidth: true

                background: Rectangle {
                    color: "#141a21"
                    border.color: "#2a3540"
                    border.width: 1
                    radius: 8
                }
                label: Row {
                    spacing: 6
                    Text {
                        text: parent.parent.title
                        color: "#00f5d4"
                        font.bold: true
                        font.pixelSize: 12
                    }
                    HelpMark {
                        anchors.verticalCenter: parent.verticalCenter
                        tip: qsTr("Cyan is a 16:9 cell. Orange is a span twice as wide as it is tall, which is 32:9. A 4:3 picture is force-fit into a 16:9 cell. On the orange selected button the picture uses dark, white, and cream so the shape still shows. The shape is saved on the layout that is open. Cells past the new size are dropped. These wait while this pane is locked, while a tile is full screen, or while grid size is locked.")
                    }
                }

                GridLayout {
                    enabled: toolsUnlockSwitch.checked && !(Utils.currentLayout() && Utils.currentLayout().fullScreenIndex >= 0)
                    columns: 3
                    anchors.fill: parent
                    rowSpacing: 8
                    columnSpacing: 8

                    Repeater {
                        model: rootWindow.heroIds
                        delegate: Button {
                            id: heroToolBtn
                            readonly property var spec: rootWindow.heroSpec(modelData)
                            readonly property color glyphLarge: !enabled ? "#555555" : (highlighted ? "#111114" : "#00f5d4")
                            readonly property color glyphPano: !enabled ? "#555555" : (highlighted ? "#ffffff" : "#ff7a00")
                            readonly property color glyphSmall: !enabled ? "#3a4550" : (highlighted ? "#ffd8a8" : "#8898a6")
                            text: modelData
                            enabled: !generalSettings.lockGridSize
                            highlighted: rootWindow.heroMatches(modelData)
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            Layout.preferredHeight: 56
                            padding: 4
                            onClicked: {
                                if (generalSettings.lockGridSize)
                                    return;
                                rootWindow.applyHeroLayout(modelData);
                            }
                            background: Rectangle {
                                color: heroToolBtn.pressed ? "#cc121214" : (heroToolBtn.highlighted ? "#ff7a00" : (heroToolBtn.hovered ? "#3a4550" : "#1c242c"))
                                radius: 6
                                border.color: heroToolBtn.highlighted ? "#ff9e00" : (heroToolBtn.hovered ? "#8898a6" : "#2a3540")
                                border.width: 1
                                opacity: heroToolBtn.enabled ? 1.0 : 0.4
                            }
                            contentItem: Item {
                                implicitWidth: Math.max(heroGlyph.width, heroName.implicitWidth)
                                implicitHeight: heroGlyph.height + heroName.implicitHeight + 2
                                HeroIcon {
                                    id: heroGlyph
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    anchors.top: parent.top
                                    width: 48
                                    height: 27
                                    columns: heroToolBtn.spec ? heroToolBtn.spec.c : 1
                                    rows: heroToolBtn.spec ? heroToolBtn.spec.r : 1
                                    slots: heroToolBtn.spec ? heroToolBtn.spec.slots : []
                                    heroColor: heroToolBtn.glyphLarge
                                    panoColor: heroToolBtn.glyphPano
                                    cellColor: heroToolBtn.glyphSmall
                                }
                                Text {
                                    id: heroName
                                    anchors.top: heroGlyph.bottom
                                    anchors.topMargin: 2
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    text: heroToolBtn.text
                                    color: heroToolBtn.enabled ? (heroToolBtn.highlighted ? "#ffffff" : (heroToolBtn.hovered ? "#ffffff" : "#a0aec0")) : "#555555"
                                    font.bold: heroToolBtn.highlighted
                                    font.pixelSize: 11
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                    elide: Text.ElideRight
                                }
                            }
                        }
                    }
                }
            }

            GroupBox {
                title: qsTr("LNG_00294")
                Layout.fillWidth: true

                background: Rectangle {
                    color: "#141a21"
                    border.color: "#2a3540"
                    border.width: 1
                    radius: 8
                }
                label: Row {
                    spacing: 6
                    Text {
                        text: parent.parent.title
                        color: "#00f5d4"
                        font.bold: true
                        font.pixelSize: 12
                    }
                    HelpMark {
                        anchors.verticalCenter: parent.verticalCenter
                        tip: qsTr("16:9 and 4:3 set the shape of the cells and resize this window to match. Full screen fills the monitor. These wait until this pane is unlocked.")
                    }
                }

                ColumnLayout {
                    enabled: toolsUnlockSwitch.checked
                    anchors.fill: parent
                    spacing: 10

                    RowLayout {
                        spacing: 12
                        Layout.fillWidth: true

                        Button {
                            id: btn16_9
                            text: qsTr("LNG_00459")
                            highlighted: Utils.currentModel() && Utils.currentModel().aspectRatio === Qt.size(16, 9)
                            Layout.fillWidth: true
                            onClicked: {
                                if (Utils.currentModel()) {
                                    Utils.currentModel().aspectRatio = Qt.size(16, 9);
                                    rootWindow.setRootWindowRatio(Utils.currentModel().aspectRatio);
                                }
                            }
                            background: Rectangle {
                                color: btn16_9.pressed ? "#cc121214" : (btn16_9.highlighted ? "#00b4d8" : (btn16_9.hovered ? "#3a4550" : "#1c242c"))
                                radius: 6
                                border.color: btn16_9.highlighted ? "#00f5d4" : (btn16_9.hovered ? "#8898a6" : "#2a3540")
                                border.width: 1
                            }
                            contentItem: Text {
                                text: btn16_9.text
                                color: btn16_9.highlighted ? "#ffffff" : (btn16_9.hovered ? "#ffffff" : "#a0aec0")
                                font.bold: btn16_9.highlighted
                                font.pixelSize: 11
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                        }
                        Button {
                            id: btn4_3
                            text: qsTr("LNG_00458")
                            highlighted: Utils.currentModel() && Utils.currentModel().aspectRatio === Qt.size(4, 3)
                            Layout.fillWidth: true
                            onClicked: {
                                if (Utils.currentModel()) {
                                    Utils.currentModel().aspectRatio = Qt.size(4, 3);
                                    rootWindow.setRootWindowRatio(Utils.currentModel().aspectRatio);
                                }
                            }
                            background: Rectangle {
                                color: btn4_3.pressed ? "#cc121214" : (btn4_3.highlighted ? "#00b4d8" : (btn4_3.hovered ? "#3a4550" : "#1c242c"))
                                radius: 6
                                border.color: btn4_3.highlighted ? "#00f5d4" : (btn4_3.hovered ? "#8898a6" : "#2a3540")
                                border.width: 1
                            }
                            contentItem: Text {
                                text: btn4_3.text
                                color: btn4_3.highlighted ? "#ffffff" : (btn4_3.hovered ? "#ffffff" : "#a0aec0")
                                font.bold: btn4_3.highlighted
                                font.pixelSize: 11
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                        }
                    }

                    Button {
                        id: btnFullScreen
                        text: qsTr("LNG_00011")
                        highlighted: Context.config.fullScreen
                        Layout.fillWidth: true
                        onClicked: Context.config.fullScreen = !Context.config.fullScreen
                        background: Rectangle {
                            color: btnFullScreen.pressed ? "#cc121214" : (btnFullScreen.highlighted ? "#00b4d8" : (btnFullScreen.hovered ? "#3a4550" : "#1c242c"))
                            radius: 6
                            border.color: btnFullScreen.highlighted ? "#00f5d4" : (btnFullScreen.hovered ? "#8898a6" : "#2a3540")
                            border.width: 1
                        }
                        contentItem: Text {
                            text: btnFullScreen.text
                            color: btnFullScreen.highlighted ? "#ffffff" : (btnFullScreen.hovered ? "#ffffff" : "#a0aec0")
                            font.bold: btnFullScreen.highlighted
                            font.pixelSize: 11
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                    }
                }
            }

            GroupBox {
                title: qsTr("LNG_00293")
                Layout.fillWidth: true

                background: Rectangle {
                    color: "#141a21"
                    border.color: "#2a3540"
                    border.width: 1
                    radius: 8
                }
                label: Row {
                    spacing: 6
                    Text {
                        text: parent.parent.title
                        color: "#00f5d4"
                        font.bold: true
                        font.pixelSize: 12
                    }
                    HelpMark {
                        anchors.verticalCenter: parent.verticalCenter
                        tip: qsTr("Select neighboring tiles first. Hold Ctrl or Shift and click them, or hold Shift and use the arrow keys. The button joins that block into one tile. Use it again on a joined tile to split it.")
                    }
                }

                RowLayout {
                    enabled: toolsUnlockSwitch.checked
                    anchors.fill: parent
                    spacing: 10

                    Button {
                        id: btnMergeCells
                        text: qsTr("LNG_00292")
                        enabled: Utils.currentLayout() ? Utils.currentLayout().mergeCells(true) : false
                        Layout.fillWidth: true
                        onClicked: if (Utils.currentLayout()) Utils.currentLayout().mergeCells()
                        background: Rectangle {
                            color: !btnMergeCells.enabled ? "#cc1c242c" : (btnMergeCells.pressed ? "#cc121214" : (btnMergeCells.hovered ? "#059669" : "#10b981"))
                            radius: 6
                            border.color: !btnMergeCells.enabled ? "#2a3540" : (btnMergeCells.hovered ? "#34d399" : "#059669")
                            border.width: 1
                            opacity: btnMergeCells.enabled ? 1.0 : 0.4
                        }
                        contentItem: Text {
                            text: btnMergeCells.text
                            color: btnMergeCells.enabled ? "#ffffff" : "#4a5568"
                            font.bold: btnMergeCells.enabled
                            font.pixelSize: 11
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                    }
                }
            }
        }
}
