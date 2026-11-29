import QtQuick
import QtQuick.Controls

CheckBox {
    property string tip
    focusPolicy: Qt.NoFocus
    font.pixelSize: Theme.font
    ToolTip.visible: tip !== "" && hovered
    ToolTip.text: tip
    ToolTip.delay: 500
}
