import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// A section heading in a panel.
RowLayout {
    property alias text: label.text
    Layout.fillWidth: true
    Layout.topMargin: 8
    Label { id: label; color: Theme.text; font.bold: true; font.pixelSize: Theme.font }
    Rectangle { Layout.fillWidth: true; height: 1; color: "#40ffffff" }
}
