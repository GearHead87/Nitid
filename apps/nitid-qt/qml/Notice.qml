import QtQuick
import QtQuick.Controls

// A short message at the top for 2.5 s ("preset: Film", "recording ..."), shown even when the controls are hidden.
Rectangle {
    id: n
    color: "#99000000"
    radius: 4
    width: label.implicitWidth + 2 * Theme.pad
    height: label.implicitHeight + Theme.pad
    visible: false
    Label { id: label; anchors.centerIn: parent; color: Theme.text; font.pixelSize: Theme.font }
    Timer { id: hide; interval: 2500; onTriggered: n.visible = false }
    Connections {
        target: nitid
        function onNotice(t) { label.text = t; n.visible = true; hide.restart() }
    }
}
