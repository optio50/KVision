import QtQuick 2.11
import QtQuick.Controls 2.4
import CCTV_Viewer.Themes 1.0

// Page pick list for a public camera list. Resting on a page shows that page's camera names.
ComboBox {
    id: box

    property string idleText: ""

    enabled: rootWindow.publicPageCount > 0
    model: rootWindow.publicPageLabels
    displayText: rootWindow.publicPageCount > 0
                 ? qsTr("Page %1 of %2").arg(rootWindow.publicPage).arg(rootWindow.publicPageCount)
                 : idleText
    onActivated: rootWindow.showPublicPage(index + 1)

    delegate: ItemDelegate {
        width: ListView.view.width
        text: modelData
        palette.text: box.palette.text
        palette.highlightedText: box.palette.highlightedText
        font.weight: box.currentIndex === index ? Font.DemiBold : Font.Normal
        highlighted: box.highlightedIndex === index
        hoverEnabled: true
        property string pageNames: rootWindow.publicPageNames(index + 1)
        ToolTip.delay: Compact.toolTipDelay
        ToolTip.timeout: 8000
        ToolTip.visible: hovered && pageNames !== ""
        ToolTip.text: pageNames
    }

    Connections {
        target: rootWindow
        onPublicPageChanged: rootWindow.syncPublicPageCombo(box)
        onPublicPageCountChanged: Qt.callLater(function() { rootWindow.syncPublicPageCombo(box) })
    }
}
