// Spike Q1's window: Nitid's picture with a Qt Quick control bar on top (animated, so the scene graph does real
// work every frame, like a player's controls would).
import QtQuick
import Nitid

Item {
    id: root

    VideoView {
        anchors.fill: parent
    }

    Rectangle {
        visible: hud.showUi
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: 64
        color: "#c0101418"

        Rectangle {  // a seek bar with a handle that keeps moving
            id: bar
            anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter; margins: 24 }
            height: 6
            radius: 3
            color: "#40ffffff"
            Rectangle {
                width: handle.x + handle.width / 2
                height: parent.height
                radius: 3
                color: "#76b900"
            }
            Rectangle {
                id: handle
                property real progress: 0
                width: 16; height: 16; radius: 8
                x: progress * (bar.width - width)
                anchors.verticalCenter: parent.verticalCenter
                color: "white"
                NumberAnimation on progress { from: 0; to: 1; duration: 4000; loops: Animation.Infinite }
            }
        }
        Text {
            anchors { right: parent.right; top: parent.top; margins: 6; rightMargin: 24 }
            color: "white"
            font.pixelSize: 13
            text: hud.text
        }
    }
}
