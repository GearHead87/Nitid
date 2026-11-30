import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The bar at the bottom: play / pause, position, seek bar, volume, record, panels, fullscreen. Live input: what is
// being captured instead of a position.
Rectangle {
    id: bar
    readonly property var st: nitid.state
    readonly property bool hovered: hover.hovered
    height: 46
    color: Theme.bar
    HoverHandler { id: hover }

    RowLayout {
        anchors { fill: parent; leftMargin: Theme.pad; rightMargin: Theme.pad }
        spacing: 8

        Btn {
            text: bar.st.playing ? "Pause" : (bar.st.ended ? "Replay" : "Play")
            Layout.preferredWidth: 72
            tip: "Space"
            onClicked: nitid.act("pause")
        }
        // --- file: position and seek bar ---
        Label {
            visible: !bar.st.live
            color: Theme.text
            font.pixelSize: Theme.font
            text: nitid.clockText(seek.pressed ? seek.valueAt(seek.position) : bar.st.position) + " / " + nitid.clockText(bar.st.duration)
        }
        Btn {
            id: speedBtn
            visible: !bar.st.live
            text: nitid.controls.speedText
            highlighted: nitid.controls.speed !== 1
            Layout.preferredWidth: 60
            tip: "Playback speed (8 slower, 9 faster, Backspace normal). The sound keeps its pitch."
            onClicked: speedMenu.open()
            Menu {
                id: speedMenu
                y: -height
                Repeater {
                    model: nitid.speedSteps
                    MenuItem {
                        required property var modelData
                        text: modelData.text
                        checkable: true
                        checked: Math.abs(modelData.value - nitid.controls.speed) < 1e-9
                        font.pixelSize: Theme.font
                        onTriggered: nitid.setSpeed(modelData.value)
                    }
                }
            }
        }
        Slider {
            id: seek
            visible: !bar.st.live
            Layout.fillWidth: true
            focusPolicy: Qt.NoFocus
            from: 0
            to: Math.max(0.001, bar.st.duration || 0)
            enabled: bar.st.duration > 0
            Binding on value { when: !seek.pressed; value: bar.st.position }  // the user's drag wins while pressed
            property double lastSeek: 0
            // Seek while dragging, at most every 0.15 s (4K seeks take ~0.15 s); the release always seeks.
            onMoved: {
                const now = Date.now()
                if (now - lastSeek > 150) { nitid.seek(value); lastSeek = now }
            }
            onPressedChanged: if (!pressed) nitid.seek(value)
            HoverHandler { id: seekHover }
            ToolTip.visible: seekHover.hovered
            ToolTip.text: nitid.clockText(Math.max(0, Math.min(1, seekHover.point.position.x / seek.width)) * bar.st.duration)
        }
        // --- live input: what is being captured ---
        Label {
            visible: bar.st.live
            text: "LIVE"
            color: bar.st.captureFailed ? Theme.error : "#ff5a4d"
            font.bold: true
            font.pixelSize: Theme.font
        }
        Label {
            visible: bar.st.live
            Layout.fillWidth: true
            elide: Text.ElideRight
            color: Theme.text
            font.pixelSize: Theme.font
            text: bar.st.captureStatus + "  |  " + Math.round(bar.st.captureFps) + " fps in, " + Math.round(bar.st.liveLatencyMs) + " ms to screen"
        }
        // --- sound ---
        Btn {
            visible: !bar.st.live
            enabled: bar.st.hasAudio
            text: nitid.controls.muted ? "Muted" : "Mute"
            Layout.preferredWidth: 64
            tip: bar.st.hasAudio ? "M" : "No sound: " + bar.st.audio
            onClicked: nitid.setMuted(!nitid.controls.muted)
        }
        Slider {
            visible: !bar.st.live
            enabled: bar.st.hasAudio
            Layout.preferredWidth: 90
            focusPolicy: Qt.NoFocus
            from: 0; to: 2
            value: nitid.controls.volume
            onMoved: nitid.setVolume(value)
            ToolTip.visible: hovered
            ToolTip.text: Math.round(value * 100) + " %"
        }
        // --- record, panels, fullscreen ---
        Btn {
            id: rec
            text: bar.st.recording ? "REC " + nitid.clockText(bar.st.recordS) : "Rec"
            Layout.preferredWidth: 84
            tip: bar.st.recording ? "Recording to " + bar.st.recordPath + "\nClick or F9 to stop"
                                  : "Record the picture (and the file's sound) to ~/Videos/Nitid (F9)"
            palette.button: bar.st.recording ? Theme.rec : undefined
            onClicked: nitid.act("record")
        }
        Btn {
            visible: bar.st.live
            text: "Change..."
            tip: "Capture another screen or window (W): the desktop's dialog asks again"
            onClicked: nitid.act("capture-screen")
        }
        Btn {
            visible: !bar.st.live
            text: "Subtitles"; highlighted: nitid.showSubtitles
            tip: "T: subtitle tracks, files, timing and look" + (nitid.subtitles.selected >= 0 ? "\nShowing: " + nitid.subtitles.current : "")
            onClicked: nitid.showSubtitles = !nitid.showSubtitles
        }
        Btn { text: "Settings"; highlighted: nitid.showSettings; tip: "P"; onClicked: nitid.showSettings = !nitid.showSettings }
        Btn { text: "Stats"; highlighted: nitid.showStats; tip: "I"; onClicked: nitid.showStats = !nitid.showStats }
        Btn { text: "?"; highlighted: nitid.showHelp; tip: "F1: the keys"; onClicked: nitid.showHelp = !nitid.showHelp }
        Btn { text: nitid.fullscreen ? "Window" : "Fullscreen"; tip: "F11 / F, or double-click the picture"; onClicked: nitid.act("fullscreen") }
    }
}
