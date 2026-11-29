import QtQuick
import QtQuick.Controls

// A button that doesn't take the keyboard focus (the player's keys keep working), with an optional tooltip.
Button {
    property string tip
    focusPolicy: Qt.NoFocus
    font.pixelSize: Theme.font
    ToolTip.visible: tip !== "" && hovered
    ToolTip.text: tip
    ToolTip.delay: 500
}
