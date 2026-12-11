import QtQuick
import QtQuick.Controls

// A button that doesn't take the keyboard focus (the player's keys keep working), with an optional tooltip.
Button {
    property string tip
    property bool compact: false  // as wide as its text (the control bar), not the style's 100 px minimum
    implicitWidth: Math.max(compact ? 0 : implicitBackgroundWidth + leftInset + rightInset, implicitContentWidth + leftPadding + rightPadding)
    focusPolicy: Qt.NoFocus
    font.pixelSize: Theme.font
    ToolTip.visible: tip !== "" && hovered
    ToolTip.text: tip
    ToolTip.delay: 500
}
