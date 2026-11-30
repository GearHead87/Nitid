import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Subtitles: the same sections and controls as nitid's Subtitles panel. Values come from nitid.subtitles; changes go
// back through nitid.selectSubtitle / setSubtitleStyle / setSubtitleLanguages.
Panel {
    id: panel
    title: "Subtitles"
    implicitWidth: 420
    onClosed: nitid.showSubtitles = false
    readonly property var sub: nitid.subtitles
    property var fonts: []
    onVisibleChanged: if (visible && fonts.length === 0) fonts = nitid.subtitleFonts()

    // --- Track ---
    Section { text: "Track" }
    Choice {
        label: "Track"
        items: {
            let l = [{text: "Off", value: -1}]
            for (const t of panel.sub.tracks) l.push({text: t.label, value: t.id})
            return l
        }
        value: panel.sub.selected
        onPicked: (v) => nitid.selectSubtitle(v)
    }
    RowLayout {
        Btn {
            text: "Load file..."
            tip: "SRT, ASS / SSA, WebVTT, MicroDVD, PGS (.sup), VobSub (.idx). Or drop one on the window."
            onClicked: nitid.openSubtitleDialog()
        }
        Check { text: "Show (Y)"; checked: panel.sub.visible; onToggled: nitid.setSubtitleStyle("visible", checked) }
    }
    Note { text: panel.sub.tracks.length === 0 ? "This video has no subtitles: load a file, or drop one on the window." : "" }

    // --- Timing ---
    Section { text: "Timing" }
    Num {
        label: "Delay"; from: -10000; to: 10000; step: 50; suffix: " ms"; signed: true; resetTo: 0
        value: panel.sub.delayMs
        tip: "+ = the subtitles come later. Keys: - / = move them by 100 ms. Right-click resets."
        onChanged: (v) => nitid.setSubtitleStyle("delayMs", v)
    }
    RowLayout {
        Btn { text: "-100 ms"; onClicked: nitid.setSubtitleStyle("delayMs", panel.sub.delayMs - 100) }
        Btn { text: "+100 ms"; onClicked: nitid.setSubtitleStyle("delayMs", panel.sub.delayMs + 100) }
        Btn { text: "Reset"; onClicked: nitid.setSubtitleStyle("delayMs", 0) }
    }

    // --- Text ---
    Section { text: "Text" }
    Choice {
        label: "Font"
        items: {
            let l = []
            const fs = panel.fonts.length ? panel.fonts : [panel.sub.font]
            for (const f of fs) l.push({text: f, value: f})
            if (fs.indexOf(panel.sub.font) < 0) l.unshift({text: panel.sub.font, value: panel.sub.font})
            return l
        }
        value: panel.sub.font
        onPicked: (v) => nitid.setSubtitleStyle("font", v)
    }
    Num {
        label: "Size"; from: 20; to: 120; resetTo: 52
        value: panel.sub.size
        onChanged: (v) => nitid.setSubtitleStyle("size", v)
    }
    Check { text: "Bold"; checked: panel.sub.bold; onToggled: nitid.setSubtitleStyle("bold", checked) }
    ColourChoice {
        label: "Colour"; withOpacity: true
        value: panel.sub.colour
        onPicked: (v) => nitid.setSubtitleStyle("colour", v)
    }

    // --- Readability ---
    Section { text: "Readability" }
    Check { text: "Background box"; checked: panel.sub.background; onToggled: nitid.setSubtitleStyle("background", checked) }
    ColourChoice {
        visible: panel.sub.background
        label: "Box colour"; withOpacity: true
        value: panel.sub.backgroundColour
        onPicked: (v) => nitid.setSubtitleStyle("backgroundColour", v)
    }
    Num {
        visible: !panel.sub.background
        label: "Outline"; from: 0; to: 10; step: 0.5; decimals: 1; resetTo: 3
        value: panel.sub.outline
        onChanged: (v) => nitid.setSubtitleStyle("outline", v)
    }
    ColourChoice {
        visible: !panel.sub.background
        label: "Outline colour"
        value: panel.sub.outlineColour
        onPicked: (v) => nitid.setSubtitleStyle("outlineColour", v)
    }
    Num {
        visible: !panel.sub.background
        label: "Shadow"; from: 0; to: 10; step: 0.5; decimals: 1; resetTo: 1
        value: panel.sub.shadow
        onChanged: (v) => nitid.setSubtitleStyle("shadow", v)
    }
    ColourChoice {
        visible: !panel.sub.background
        label: "Shadow colour"; withOpacity: true
        value: panel.sub.shadowColour
        onPicked: (v) => nitid.setSubtitleStyle("shadowColour", v)
    }

    // --- Position ---
    Section { text: "Position" }
    Num {
        label: "Height"; from: 0; to: 50; suffix: "%"; resetTo: 4
        value: panel.sub.position
        tip: "Distance of the lowest line from the bottom of the picture"
        onChanged: (v) => nitid.setSubtitleStyle("position", v)
    }
    Check { text: "Allow in the black bars"; checked: panel.sub.useBlackBars; onToggled: nitid.setSubtitleStyle("useBlackBars", checked) }

    // --- Styled subtitles ---
    Section { text: "Styled subtitles (ASS / SSA)" }
    Check {
        text: "Use my style instead of the file's"
        checked: panel.sub.ownStyleForAss
        tip: "Off: the file's own fonts and colours (size and height still apply). Signs placed by the file keep their look."
        onToggled: nitid.setSubtitleStyle("ownStyleForAss", checked)
    }

    // --- Files and languages ---
    Section { text: "Files and languages" }
    Choice {
        label: "Encoding"
        tip: "For subtitle files with wrong letters: the file shown is read again in this encoding"
        items: panel.sub.encodings.map(e => ({text: e === "auto" ? "Auto (UTF-8 / UTF-16, else Windows-1252)" : e, value: e}))
        value: panel.sub.encoding
        onPicked: (v) => nitid.setSubtitleStyle("encoding", v)
    }
    RowLayout {
        Layout.fillWidth: true
        Label { text: "Languages"; color: Theme.text; font.pixelSize: Theme.font; Layout.preferredWidth: 120 }
        TextField {
            id: langs
            Layout.fillWidth: true
            font.pixelSize: Theme.font
            placeholderText: "e.g. en, bn"
            text: panel.sub.languages
            ToolTip.visible: hovered
            ToolTip.text: "Preferred subtitle languages, in order: picked when a video opens"
            ToolTip.delay: 500
            onEditingFinished: { nitid.setSubtitleLanguages(text); focus = false }
        }
    }
    Check {
        text: "In recordings and the camera"
        checked: panel.sub.burnIn
        tip: "Also draw the subtitles into recordings (F9) and the virtual camera (F10)"
        onToggled: nitid.setSubtitleStyle("burnIn", checked)
    }
    Btn { text: "Reset the look"; onClicked: nitid.resetSubtitleLook() }
}
