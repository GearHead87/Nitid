import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Stats: the source, sizes, what runs, frames and per-stage times (as in nitid).
Panel {
    title: "Stats"
    implicitWidth: 560
    onClosed: nitid.showStats = false
    Repeater {
        model: nitid.state.statsLines
        Label {
            required property string modelData
            Layout.fillWidth: true
            text: modelData === "" ? " " : modelData
            color: Theme.text
            font.family: "monospace"
            font.pixelSize: Theme.font - 1
            elide: Text.ElideRight
        }
    }
}
