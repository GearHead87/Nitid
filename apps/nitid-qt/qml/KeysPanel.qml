import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The keys in use (defaults + keys.conf), as in nitid's help panel.
Panel {
    title: "Keys"
    implicitWidth: 560
    onClosed: nitid.showHelp = false
    GridLayout {
        columns: 2
        columnSpacing: 16
        rowSpacing: 2
        Layout.fillWidth: true
        Repeater {
            model: nitid.keyList
            delegate: Label {
                required property var modelData
                required property int index
                Layout.column: 0
                Layout.row: index
                text: modelData.keys
                color: Theme.accent
                font.pixelSize: Theme.font
            }
        }
        Repeater {
            model: nitid.keyList
            delegate: Label {
                required property var modelData
                required property int index
                Layout.column: 1
                Layout.row: index
                Layout.fillWidth: true
                text: modelData.help
                color: Theme.text
                font.pixelSize: Theme.font
                wrapMode: Text.Wrap
            }
        }
    }
    Note { text: "Change keys in " + nitid.keysPath + " (nitid-qt --keys prints the current ones)." }
    Note { text: "Mouse: move to show the controls, double-click for fullscreen, drop a file to open it." }
}
