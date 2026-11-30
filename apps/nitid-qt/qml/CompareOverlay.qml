import QtQuick
import QtQuick.Controls

// Compare mode: the split line and labels over the picture (the engine reports the picture in pixels).
Item {
    id: ov
    readonly property var st: nitid.state
    readonly property real dpr: Window.window ? Window.window.devicePixelRatio : 1
    readonly property real x0: st.videoX / dpr
    readonly property real y0: st.videoY / dpr
    readonly property real w: st.videoW / dpr
    readonly property real h: st.videoH / dpr
    readonly property real lineX: x0 + nitid.controls.compareSplit * w
    Rectangle { x: ov.lineX - 1; y: ov.y0; width: 2; height: ov.h; color: "#c8ffffff" }
    component Tag: Rectangle {
        property alias text: t.text
        color: "#96000000"
        radius: 4
        width: t.implicitWidth + 10
        height: t.implicitHeight + 6
        y: ov.y0 + 6
        Label { id: t; anchors.centerIn: parent; color: "#e6ffffff"; font.pixelSize: Theme.font }
    }
    Tag { text: "Original"; x: ov.lineX - width - 10 }
    Tag { text: "Nitid"; x: ov.lineX + 10 }
}
