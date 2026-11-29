import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// A labelled choice from a list of {text, value, enabled}; `picked(value)` when the user chooses one.
RowLayout {
    id: row
    property alias label: name.text
    property var items: []
    property var value
    property string tip
    signal picked(var value)
    Layout.fillWidth: true
    Label { id: name; color: Theme.text; font.pixelSize: Theme.font; Layout.preferredWidth: 120 }
    ComboBox {
        id: box
        Layout.fillWidth: true
        focusPolicy: Qt.NoFocus
        font.pixelSize: Theme.font
        model: row.items
        textRole: "text"
        currentIndex: {
            for (let i = 0; i < row.items.length; ++i)
                if (row.items[i].value === row.value) return i
            return -1
        }
        delegate: ItemDelegate {
            required property var modelData
            required property int index
            width: box.width
            text: modelData.text
            enabled: modelData.enabled === undefined || modelData.enabled
            highlighted: box.highlightedIndex === index
            font.pixelSize: Theme.font
        }
        onActivated: (i) => { if (row.items[i].value !== row.value) row.picked(row.items[i].value) }
        ToolTip.visible: row.tip !== "" && hovered
        ToolTip.text: row.tip
        ToolTip.delay: 500
    }
}
