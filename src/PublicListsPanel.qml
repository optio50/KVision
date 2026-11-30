import QtQuick 2.11
import QtQuick.Layouts 1.11
import QtQuick.Controls 2.4
import CCTV_Viewer.Hikvision 1.0

// Settings > Public lists. A JSON file of public streams, paged four at a time
// onto the Public list layout. Nothing here is added to Recorders.
ColumnLayout {
    id: panel
    spacing: 12
    Layout.fillWidth: true

    function entry() {
        return rootWindow.currentPublicList();
    }

    property bool showingFields: false

    function listsContain(url) {
        var lists = rootWindow.publicLists;
        if (!lists || !url)
            return false;
        for (var i = 0; i < lists.length; ++i) {
            if (lists[i] && lists[i].url === url)
                return true;
        }
        return false;
    }

    // Saved lists live in the menu. These stay false once that list is already stored,
    // so the add button can name the next one.
    readonly property bool marylandSaved: rootWindow.publicLists && listsContain(PublicListCatalog.marylandUrl())
    readonly property bool californiaSaved: rootWindow.publicLists && listsContain(PublicListCatalog.californiaUrl())
    readonly property bool texasSaved: rootWindow.publicLists && listsContain(PublicListCatalog.texasUrl())

    // Maryland, then California, then Texas. Empty once each of those is saved.
    function nextBuiltIn() {
        if (!marylandSaved)
            return "maryland";
        if (!californiaSaved)
            return "california";
        if (!texasSaved)
            return "texas";
        return "";
    }

    function selectedAddress() {
        var item = entry();
        return item ? String(item.url || "").trim() : "";
    }

    function draftAddress() {
        return String(urlField.text || "").trim();
    }

    // A typed address becomes its own list. An empty box does not change the list in the menu.
    function commitDraft() {
        if (draftAddress().length === 0)
            return;
        rootWindow.addPublicListFromFields(nameField.text, urlField.text);
        nameField.text = "";
        urlField.text = "";
    }

    function showEntry() {
        showingFields = true;
        skipDownBox.checked = rootWindow.publicSkipDown;
        if (listBox.currentIndex !== rootWindow.publicActive)
            listBox.currentIndex = rootWindow.publicActive;
        var regionAt = 0;
        if (rootWindow.publicRegion) {
            var found = rootWindow.publicRegions.indexOf(rootWindow.publicRegion);
            regionAt = found < 0 ? 0 : found + 1;
        }
        if (regionBox.currentIndex !== regionAt)
            regionBox.currentIndex = regionAt;
        showingFields = false;
    }

    Component.onCompleted: showEntry()

    Connections {
        target: rootWindow
        onPublicListsChanged: panel.showEntry()
        onPublicActiveChanged: panel.showEntry()
        onPublicRegionsChanged: panel.showEntry()
        onPublicSkipDownChanged: skipDownBox.checked = rootWindow.publicSkipDown
    }

    GroupBox {
        title: qsTr("Public lists")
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
            anchors.fill: parent
            spacing: 10

            Text {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: "#8898a6"
                font.pixelSize: 11
                text: qsTr("Maryland, California, and Texas highways are already in the menu. A JSON list of public cameras fills a 2 by 2 layout, four at a time. The cameras stay on that layout. They are not added to Recorders. The name and address boxes stay empty until you type another list. An address may include a username and password. A camera or recorder on this network is not part of this list. A list that has been read is kept on this computer. Read list and Show on the wall use that copy. Update from the website reads the site again.")
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                ComboBox {
                    id: listBox
                    Layout.fillWidth: true
                    Layout.preferredHeight: 30
                    model: rootWindow.publicLists
                    textRole: "name"
                    onActivated: {
                        if (panel.showingFields)
                            return;
                        rootWindow.activatePublicList(index);
                    }
                }
                Button {
                    text: qsTr("New")
                    onClicked: {
                        nameField.text = "";
                        urlField.text = "";
                        nameField.forceActiveFocus();
                    }
                }
                Button {
                    text: qsTr("Remove")
                    enabled: rootWindow.publicLists.length > 0
                    onClicked: rootWindow.removePublicList()
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Text {
                    text: qsTr("Name")
                    color: "white"
                    font.pixelSize: 13
                }
                TextField {
                    id: nameField
                    Layout.fillWidth: true
                    selectByMouse: true
                    placeholderText: qsTr("Name")
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Text {
                    text: qsTr("List address")
                    color: "white"
                    font.pixelSize: 13
                }
                TextField {
                    id: urlField
                    Layout.fillWidth: true
                    selectByMouse: true
                    placeholderText: "https://.../cameras.json"
                    onAccepted: panel.commitDraft()
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Button {
                    text: qsTr("Add list")
                    enabled: panel.draftAddress().length > 0
                    onClicked: panel.commitDraft()
                }
                Button {
                    visible: panel.nextBuiltIn() !== ""
                    text: panel.nextBuiltIn() === "california" ? qsTr("Add California highways")
                        : panel.nextBuiltIn() === "texas" ? qsTr("Add Texas highways")
                        : qsTr("Add Maryland highways")
                    onClicked: {
                        var which = panel.nextBuiltIn();
                        if (which === "california")
                            rootWindow.addCaliforniaPublicList();
                        else if (which === "texas")
                            rootWindow.addTexasPublicList();
                        else if (which === "maryland")
                            rootWindow.addMarylandPublicList();
                    }
                }
                Item { Layout.fillWidth: true }
            }

            CheckBox {
                id: skipDownBox
                text: qsTr("Skip cameras that are down")
                onClicked: {
                    rootWindow.publicSkipDown = checked;
                    rootWindow.savePublicLists();
                    rootWindow.refilterPublicList();
                    if (rootWindow.publicLayoutIsCurrent())
                        rootWindow.applyPublicPage(rootWindow.publicPage, false);
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Text {
                    text: qsTr("Region")
                    color: "white"
                    font.pixelSize: 13
                }
                ComboBox {
                    id: regionBox
                    Layout.fillWidth: true
                    Layout.preferredHeight: 30
                    model: [qsTr("All")].concat(rootWindow.publicRegions)
                    onActivated: {
                        if (panel.showingFields)
                            return;
                        rootWindow.publicRegion = index <= 0 ? "" : rootWindow.publicRegions[index - 1];
                        rootWindow.savePublicLists();
                        rootWindow.refilterPublicList();
                        if (rootWindow.publicLayoutIsCurrent())
                            rootWindow.applyPublicPage(1, false);
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Button {
                    text: qsTr("Read list")
                    enabled: panel.draftAddress().length > 0 || panel.selectedAddress().length > 0
                    onClicked: {
                        panel.commitDraft();
                        rootWindow.readPublicList();
                    }
                }
                Button {
                    text: qsTr("Show on the wall")
                    enabled: panel.draftAddress().length > 0 || panel.selectedAddress().length > 0
                    onClicked: {
                        panel.commitDraft();
                        rootWindow.showPublicOnWall();
                    }
                }
                Button {
                    text: qsTr("Update from the website")
                    enabled: panel.draftAddress().length > 0 || panel.selectedAddress().length > 0
                    onClicked: {
                        panel.commitDraft();
                        rootWindow.updatePublicFromWebsite();
                    }
                }
                Item { Layout.fillWidth: true }
            }

            Text {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: rootWindow.publicStatus.indexOf("could not") >= 0 || rootWindow.publicStatus.indexOf("not a camera") >= 0 ? "#ff3333" : "#d6dee6"
                font.pixelSize: 12
                text: rootWindow.publicStatus
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Button {
                    text: qsTr("Previous")
                    enabled: rootWindow.publicPage > 1
                    onClicked: rootWindow.stepPublicPage(-1)
                }
                PublicPageBox {
                    id: settingsPagePick
                    Layout.preferredWidth: 168
                }
                Button {
                    text: qsTr("Next")
                    enabled: rootWindow.publicPageCount > 0 && rootWindow.publicPage < rootWindow.publicPageCount
                    onClicked: rootWindow.stepPublicPage(1)
                }
                Item { Layout.fillWidth: true }
            }
        }
    }
}
