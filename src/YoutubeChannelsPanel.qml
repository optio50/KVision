import QtQuick 2.11
import QtQuick.Layouts 1.11
import QtQuick.Controls 2.4
import CCTV_Viewer.Hikvision 1.0

ColumnLayout {
    id: panel
    spacing: 12
    Layout.fillWidth: true

    Text {
        text: qsTr("Tick a channel to show it under Watch TV, then YouTube. A live link plays when you pick it. A videos link, such as https://www.youtube.com/@Channel/videos, lists that channel's videos twenty-five at a time. A built-in channel stays in this list. The channel is not saved on the layout.")
        color: "#8898a6"
        font.pixelSize: 11
        wrapMode: Text.WordWrap
        Layout.fillWidth: true
    }

    Text {
        visible: !YouTubeResolve.installed
        text: qsTr("YouTube needs the yt-dlp program. Without it, YouTube stays out of the Watch TV menu.")
        color: "#ffb020"
        font.pixelSize: 11
        wrapMode: Text.WordWrap
        Layout.fillWidth: true
    }

    Repeater {
        model: YouTubeChannels.groups
        delegate: GroupBox {
            id: groupBox
            property string groupName: modelData
            title: groupName
            Layout.fillWidth: true

            background: Rectangle {
                color: "#141a21"
                border.color: "#2a3540"
                border.width: 1
                radius: 8
            }
            label: Text {
                text: parent.title
                color: "#00f5d4"
                font.bold: true
                font.pixelSize: 12
            }

            ColumnLayout {
                width: groupBox.availableWidth
                spacing: 4

                Text {
                    visible: panel.groupCount(groupBox.groupName) === 0
                    text: qsTr("No channels in this group.")
                    color: "#8898a6"
                    font.pixelSize: 11
                    Layout.fillWidth: true
                }

                Repeater {
                    model: YouTubeChannels.channels
                    delegate: RowLayout {
                        visible: modelData.group === groupBox.groupName
                        Layout.fillWidth: true
                        spacing: 8

                        CheckBox {
                            text: modelData.name
                            checked: modelData.enabled
                            Layout.fillWidth: true
                            onClicked: YouTubeChannels.setEnabled(modelData.id, checked)
                        }

                        Button {
                            visible: !modelData.builtin
                            text: qsTr("Remove")
                            onClicked: YouTubeChannels.remove(modelData.id)
                        }
                    }
                }
            }
        }
    }

    GroupBox {
        id: addBox
        title: qsTr("Add a channel")
        Layout.fillWidth: true

        background: Rectangle {
            color: "#141a21"
            border.color: "#2a3540"
            border.width: 1
            radius: 8
        }
        label: Text {
            text: parent.title
            color: "#00f5d4"
            font.bold: true
            font.pixelSize: 12
        }

        ColumnLayout {
            width: addBox.availableWidth
            spacing: 8

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                TextField {
                    id: nameField
                    placeholderText: qsTr("Name")
                    Layout.preferredWidth: 180
                    selectByMouse: true
                }
                ComboBox {
                    id: groupField
                    editable: true
                    model: YouTubeChannels.groups
                    Layout.preferredWidth: 150
                }
                TextField {
                    id: urlField
                    placeholderText: qsTr("https://www.youtube.com/@Channel/live")
                    Layout.fillWidth: true
                    selectByMouse: true
                }
                Button {
                    text: qsTr("Add")
                    onClicked: {
                        var group = groupField.editText || groupField.currentText;
                        addError = YouTubeChannels.add(nameField.text, group, urlField.text);
                        if (addError === "") {
                            nameField.text = "";
                            urlField.text = "";
                        }
                    }
                }
            }

            Text {
                visible: addError !== ""
                text: addError
                color: "#ff6666"
                font.pixelSize: 11
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
        }
    }

    property string addError: ""

    function groupCount(group) {
        var rows = YouTubeChannels.channels;
        var count = 0;
        for (var i = 0; i < rows.length; ++i) {
            if (rows[i].group === group)
                count = count + 1;
        }
        return count;
    }
}
