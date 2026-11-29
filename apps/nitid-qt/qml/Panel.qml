import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// A floating panel with a title and a close button; its children go into a scrolling column.
Rectangle {
    id: panel
    property string title
    property real maxHeight: parent ? parent.height - 2 * Theme.pad : 600
    default property alias content: column.data
    signal closed()
    color: Theme.panel
    radius: 6
    border.color: "#30ffffff"
    implicitWidth: 380
    implicitHeight: Math.min(maxHeight, header.height + column.implicitHeight + 3 * Theme.pad)
    HoverHandler { id: hover }
    readonly property bool hovered: hover.hovered

    RowLayout {
        id: header
        anchors { left: parent.left; right: parent.right; top: parent.top; margins: Theme.pad }
        Label { text: panel.title; font.bold: true; font.pixelSize: Theme.font + 1; color: Theme.text; Layout.fillWidth: true }
        Btn { text: "×"; flat: true; onClicked: panel.closed() }
    }
    ScrollView {
        id: scroll
        anchors { left: parent.left; right: parent.right; top: header.bottom; bottom: parent.bottom; margins: Theme.pad }
        clip: true
        contentWidth: availableWidth
        ColumnLayout {
            id: column
            width: scroll.availableWidth
            spacing: 6
        }
    }
}
