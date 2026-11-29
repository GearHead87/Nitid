import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// A labelled slider shown as a percentage (value 1 = 100%). live: false reports only on release (DLSS 5 settings
// re-create the layer's effect). `changed(v)` with the value rounded to whole percent; right-click resets.
RowLayout {
    id: row
    property alias label: name.text
    property real value
    property real from: 0
    property real to: 1
    property real resetTo: NaN
    property bool live: true
    property bool percent: true
    property string tip
    signal changed(real v)
    Layout.fillWidth: true
    Label { id: name; color: Theme.text; font.pixelSize: Theme.font; Layout.preferredWidth: 120 }
    Slider {
        id: slider
        Layout.fillWidth: true
        focusPolicy: Qt.NoFocus
        from: row.from
        to: row.to
        live: row.live
        stepSize: 0.01
        value: row.value
        readonly property real shown: pressed ? valueAt(position) : row.value
        onMoved: if (row.live) row.changed(Math.round(value * 100) / 100)
        onPressedChanged: if (!pressed && !row.live) row.changed(Math.round(valueAt(position) * 100) / 100)
        ToolTip.visible: row.tip !== "" && hovered
        ToolTip.text: row.tip
        ToolTip.delay: 500
        TapHandler {
            acceptedButtons: Qt.RightButton
            onTapped: if (!isNaN(row.resetTo)) row.changed(row.resetTo)
        }
    }
    Label {
        color: Theme.dim
        font.pixelSize: Theme.font
        Layout.preferredWidth: 46
        horizontalAlignment: Text.AlignRight
        text: row.percent ? Math.round(slider.shown * 100) + "%" : slider.shown.toFixed(2)
    }
}
