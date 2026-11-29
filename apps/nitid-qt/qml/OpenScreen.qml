import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Nothing open yet: a centred prompt.
Rectangle {
    color: Theme.panel
    radius: 8
    implicitWidth: col.implicitWidth + 4 * Theme.pad
    implicitHeight: col.implicitHeight + 4 * Theme.pad
    ColumnLayout {
        id: col
        anchors.centerIn: parent
        spacing: 10
        Label { text: "Nitid: AI upscaling and frame generation for video"; color: Theme.text; font.pixelSize: Theme.font + 3; font.bold: true }
        Label { text: "Drop a video file on this window, or"; color: Theme.text; font.pixelSize: Theme.font }
        RowLayout {
            Btn { text: "Open a file..."; onClicked: nitid.act("open-file") }
            Btn {
                text: "Capture the screen..."
                tip: "Shows a screen or window (chosen in the desktop's dialog) enhanced in this window.\nPut Nitid on another screen than the one it captures."
                onClicked: nitid.act("capture-screen")
            }
        }
        Label {
            visible: nitid.state.error !== ""
            Layout.maximumWidth: 520
            wrapMode: Text.Wrap
            text: nitid.state.error
            color: Theme.error
            font.pixelSize: Theme.font
        }
    }
}
