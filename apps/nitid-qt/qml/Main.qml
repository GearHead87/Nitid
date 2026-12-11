import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import NitidQt

// nitid-qt's window: Nitid's picture with the controls on top. The controls hide while the video plays and the
// mouse is still (as in nitid); keys go to nitid.key() unless a text field has the focus.
Item {
    id: root
    focus: true
    readonly property var st: nitid.state
    readonly property var cfg: nitid.settings
    property bool idle: false
    readonly property bool overControls: bar.hovered || settings.hovered || subtitles.hovered || stats.hovered || keys.hovered || playlist.hovered
    readonly property bool controlsShown: nitid.uiVisible && (!st.hasSource || !idle || st.paused || st.ended || st.error !== "" || overControls)

    palette {
        window: "#202226"; windowText: Theme.text; base: "#16181b"; text: Theme.text; button: "#2c2f34"
        buttonText: Theme.text; highlight: Theme.accent; highlightedText: "#000000"; mid: "#3a3e44"
        // Basic style: "dark" fills sliders and highlighted buttons (with brightText), "midlight" is the slider track
        dark: "#5c8f00"; brightText: "#ffffff"; midlight: "#4a4e55"
        light: "#4a4e55"; placeholderText: Theme.dim; toolTipBase: "#2c2f34"; toolTipText: Theme.text
    }

    Keys.onPressed: (event) => { if (nitid.key(event.key, event.isAutoRepeat)) event.accepted = true }

    function activity() { idle = false; idleTimer.restart() }
    Timer { id: idleTimer; interval: 2500; running: true; onTriggered: root.idle = true }

    VideoView { anchors.fill: parent }

    // Mouse on the picture: shows the controls, double-click = fullscreen, drag moves the compare line.
    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: nitid.fullscreen && !root.controlsShown ? Qt.BlankCursor : Qt.ArrowCursor
        function split(x) {
            const dpr = root.Window.window ? root.Window.window.devicePixelRatio : 1
            const x0 = root.st.videoX / dpr, w = root.st.videoW / dpr
            if (w > 0) nitid.setCompareSplit(Math.max(0, Math.min(1, (x - x0) / w)))
        }
        onPositionChanged: (m) => { root.activity(); if (pressed && root.cfg.compare) split(m.x) }
        onPressed: (m) => { root.activity(); root.forceActiveFocus(); if (root.cfg.compare) split(m.x) }
        onDoubleClicked: nitid.act("fullscreen")
    }
    DropArea {
        anchors.fill: parent
        onDropped: (drop) => { if (drop.hasUrls) nitid.openFiles(drop.urls) }
    }

    CompareOverlay { anchors.fill: parent; visible: root.st.hasSource && root.cfg.compare }
    OpenScreen { anchors.centerIn: parent; visible: nitid.uiVisible && !root.st.hasSource }
    Rectangle {  // an error while a video is open
        visible: nitid.uiVisible && root.st.hasSource && root.st.error !== ""
        anchors { horizontalCenter: parent.horizontalCenter; top: parent.top; topMargin: parent.height * 0.1 }
        width: err.implicitWidth + 2 * Theme.pad; height: err.implicitHeight + Theme.pad
        color: Theme.panel; radius: 4
        Label { id: err; anchors.centerIn: parent; text: root.st.error; color: Theme.error; font.pixelSize: Theme.font }
    }

    ControlBar {
        id: bar
        visible: root.st.hasSource && root.controlsShown
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
    }
    SettingsPanel {
        id: settings
        visible: nitid.uiVisible && nitid.showSettings
        anchors { right: parent.right; top: parent.top; margins: Theme.pad }
        maxHeight: parent.height - 2 * Theme.pad - (bar.visible ? bar.height : 0)
    }
    SubtitlePanel {
        id: subtitles
        visible: nitid.uiVisible && nitid.showSubtitles && root.st.hasSource && !root.st.live
        anchors { right: settings.visible ? settings.left : parent.right; top: parent.top; margins: Theme.pad }
        maxHeight: parent.height - 2 * Theme.pad - (bar.visible ? bar.height : 0)
    }
    PlaylistPanel {
        id: playlist
        visible: nitid.uiVisible && nitid.showPlaylist
        anchors { left: stats.visible ? stats.right : parent.left; top: parent.top; margins: Theme.pad }
        maxHeight: parent.height - 2 * Theme.pad - (bar.visible ? bar.height : 0)
    }
    StatsPanel {
        id: stats
        visible: nitid.uiVisible && nitid.showStats && root.st.hasSource
        anchors { left: parent.left; top: parent.top; margins: Theme.pad }
        maxHeight: parent.height - 2 * Theme.pad - (bar.visible ? bar.height : 0)
    }
    KeysPanel {
        id: keys
        visible: nitid.uiVisible && nitid.showHelp
        anchors.centerIn: parent
        anchors.verticalCenterOffset: bar.visible ? -bar.height / 2 : 0
        maxHeight: parent.height - 4 * Theme.pad - (bar.visible ? bar.height : 0)
    }
    Notice { anchors { horizontalCenter: parent.horizontalCenter; top: parent.top; topMargin: Theme.pad } }

    FileDialog {
        id: videoDialog
        title: "Open a video"
        nameFilters: ["Videos (*.mp4 *.mkv *.webm *.mov *.m4v *.avi *.ts *.m2ts *.mts *.flv *.wmv *.mpg *.mpeg *.ogv)", "All files (*)"]
        onAccepted: nitid.openFile(selectedFile)
    }
    FileDialog {
        id: lutDialog
        title: "Load a 3D LUT"
        nameFilters: ["3D LUTs (*.cube)", "All files (*)"]
        onAccepted: nitid.setLut(selectedFile)
    }
    FileDialog {
        id: subtitleDialog
        title: "Load subtitles"
        nameFilters: ["Subtitles (*.srt *.ass *.ssa *.vtt *.sub *.sup *.idx)", "All files (*)"]
        onAccepted: nitid.loadSubtitle(selectedFile)
    }
    Connections {
        target: nitid
        function onOpenSubtitleRequested() { subtitleDialog.open() }
        function onOpenFileRequested() { videoDialog.open() }
        function onOpenLutRequested() { lutDialog.open() }
    }
}
