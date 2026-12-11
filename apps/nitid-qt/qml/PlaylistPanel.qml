import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The playlist and the chapters (0.13), as in nitid's Playlist panel: click a file to play it, a chapter to go there.
Panel {
    id: panel
    title: "Playlist"
    implicitWidth: 420
    onClosed: nitid.showPlaylist = false
    readonly property var media: nitid.media
    readonly property var files: media.playlist || []
    readonly property var chapters: media.chapters || []

    Section { text: panel.files.length > 0 ? "Files (" + (panel.media.index + 1) + " / " + panel.files.length + ")" : "Files" }
    Note { text: panel.files.length === 0 ? "No playlist: open a file (its folder's videos follow it), or drop several on the window." : "" }
    ListView {
        id: fileList
        visible: panel.files.length > 0
        Layout.fillWidth: true
        Layout.preferredHeight: Math.min(panel.files.length, 12) * 26
        clip: true
        model: panel.files
        currentIndex: panel.media.index
        onCurrentIndexChanged: positionViewAtIndex(currentIndex, ListView.Contain)
        ScrollBar.vertical: ScrollBar {}
        delegate: ItemDelegate {
            required property var modelData
            required property int index
            width: fileList.width
            height: 26
            highlighted: index === panel.media.index && !nitid.state.live
            focusPolicy: Qt.NoFocus
            font.pixelSize: Theme.font
            text: (index + 1) + "   " + modelData.name
            ToolTip.visible: hovered
            ToolTip.text: modelData.path
            ToolTip.delay: 700
            onClicked: nitid.playIndex(index)
        }
    }
    RowLayout {
        visible: panel.files.length > 1
        Btn { text: "Previous (F7)"; onClicked: nitid.stepFile(-1) }
        Btn { text: "Next (F8)"; onClicked: nitid.stepFile(1) }
    }
    Note { text: panel.files.length > 1 ? "At the end of a file the next one plays." : "" }

    Section { visible: panel.chapters.length > 0 && !nitid.state.live; text: "Chapters (" + panel.chapters.length + ")" }
    ListView {
        id: chapterList
        visible: panel.chapters.length > 0 && !nitid.state.live
        Layout.fillWidth: true
        Layout.preferredHeight: Math.min(panel.chapters.length, 10) * 26
        clip: true
        model: panel.chapters
        ScrollBar.vertical: ScrollBar {}
        delegate: ItemDelegate {
            required property var modelData
            required property int index
            width: chapterList.width
            height: 26
            highlighted: index === nitid.state.chapter
            focusPolicy: Qt.NoFocus
            font.pixelSize: Theme.font
            text: modelData.time + "   " + modelData.label
            onClicked: nitid.seekChapter(index)
        }
    }
    Note { text: panel.chapters.length > 0 && !nitid.state.live ? "Keys: ; previous chapter, ' next chapter." : "" }
}
