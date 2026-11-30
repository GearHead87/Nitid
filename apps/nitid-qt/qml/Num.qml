import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// A labelled slider for a plain number (size, outline, delay ...): `changed(v)` while dragging, rounded to `step`;
// right-click resets to `resetTo`.
RowLayout {
    id: row
    property alias label: name.text
    property real value
    property real from: 0
    property real to: 100
    property real step: 1
    property real resetTo: NaN
    property string suffix: ""
    property int decimals: 0
    property bool signed: false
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
        stepSize: row.step
        value: row.value
        readonly property real shown: pressed ? valueAt(position) : row.value
        onMoved: row.changed(Math.round(value / row.step) * row.step)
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
        Layout.preferredWidth: 70
        horizontalAlignment: Text.AlignRight
        text: (row.signed && slider.shown > 0 ? "+" : "") + slider.shown.toFixed(row.decimals) + row.suffix
    }
}
