import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// A dim status line under a control.
Label {
    Layout.fillWidth: true
    wrapMode: Text.Wrap
    color: Theme.dim
    font.pixelSize: Theme.font - 1
    visible: text !== ""
}
