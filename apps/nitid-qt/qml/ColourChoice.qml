import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// A labelled colour: swatches to pick from, and (withOpacity: true) how opaque it is. `value` and `picked(v)` are
// "RRGGBBAA" (AA: FF = opaque), as in subtitles.conf.
ColumnLayout {
    id: col
    property alias label: name.text
    property string value: "FFFFFFFF"
    property bool withOpacity: false
    property var swatches: ["FFFFFF", "FFFF00", "00FFFF", "00FF00", "FF00FF", "FF8000", "FF0000", "808080", "000000"]
    signal picked(string v)
    Layout.fillWidth: true
    spacing: 4
    readonly property string rgb: value.substring(0, 6).toUpperCase()
    readonly property int alpha: parseInt(value.substring(6, 8), 16)
    function hex2(n) { return ("0" + Math.round(n).toString(16)).slice(-2).toUpperCase() }
    RowLayout {
        Layout.fillWidth: true
        Label { id: name; color: Theme.text; font.pixelSize: Theme.font; Layout.preferredWidth: 120 }
        Repeater {
            model: col.swatches
            Rectangle {
                required property string modelData
                width: 20; height: 20; radius: 3
                color: "#" + modelData
                border.width: col.rgb === modelData ? 2 : 1
                border.color: col.rgb === modelData ? Theme.accent : "#60ffffff"
                TapHandler { onTapped: col.picked(modelData + col.hex2(col.alpha)) }
            }
        }
        Item { Layout.fillWidth: true }
    }
    Percent {
        visible: col.withOpacity
        label: "   opacity"
        value: col.alpha / 255
        onChanged: (v) => col.picked(col.rgb + col.hex2(v * 255))
    }
}
