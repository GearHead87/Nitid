import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Settings: the same sections and controls as nitid's settings panel. Values come from nitid.settings (the engine's
// current settings); changes go back through nitid.setSetting / setLayer.
Panel {
    id: panel
    title: "Settings"
    implicitWidth: 420
    onClosed: nitid.showSettings = false
    readonly property var cfg: nitid.settings
    readonly property var st: nitid.state
    readonly property var caps: nitid.caps
    readonly property var quality: [{text: "Low", value: 1}, {text: "Medium", value: 2}, {text: "High", value: 3}, {text: "Ultra", value: 4}]
    property string presetMessage: ""
    Connections {
        target: nitid
        function onPresetMessage(t) { panel.presetMessage = t }
    }
    onVisibleChanged: if (visible) nitid.refreshPresets()

    // --- Presets ---
    Section { text: "Presets" }
    ComboBox {
        id: presetBox
        Layout.fillWidth: true
        focusPolicy: Qt.NoFocus
        font.pixelSize: Theme.font
        model: nitid.presets
        displayText: currentIndex >= 0 ? currentText : (nitid.presets.length ? "(choose)" : "(none saved)")
        currentIndex: -1
        onActivated: presetName.text = currentText
        ToolTip.visible: hovered
        ToolTip.text: "Saved in " + nitid.presetDir
    }
    RowLayout {
        Layout.fillWidth: true
        Btn { text: "Load"; enabled: presetBox.currentIndex >= 0; onClicked: nitid.loadPreset(presetBox.currentText) }
        Btn {
            text: "Delete"
            enabled: presetBox.currentIndex >= 0
            onClicked: { nitid.deletePreset(presetBox.currentText); presetBox.currentIndex = -1 }
        }
        Item { Layout.fillWidth: true }
        Btn { text: "Defaults"; tip: "Back to Nitid's default settings"; onClicked: nitid.defaults() }
    }
    RowLayout {
        Layout.fillWidth: true
        TextField {
            id: presetName
            Layout.fillWidth: true
            placeholderText: "name"
            font.pixelSize: Theme.font
            maximumLength: 64
            onAccepted: if (nitid.validPresetName(text)) save.clicked()
        }
        Btn {
            id: save
            text: nitid.presets.indexOf(presetName.text) >= 0 ? "Overwrite" : "Save current"
            enabled: nitid.validPresetName(presetName.text)
            tip: "Saves every setting below (not the compare view). Start with it: nitid-qt --preset NAME"
            onClicked: { nitid.savePreset(presetName.text); presetName.focus = false }
        }
    }
    Note { text: panel.presetMessage }

    // --- Upscaling ---
    Section { text: "Upscaling" }
    Choice {
        label: "Upscaler"
        value: panel.cfg.upscaler
        items: [{text: "VSR (NVIDIA AI)", value: 1, enabled: panel.caps.superRes},
                {text: "DLSS (NVIDIA AI)", value: 4, enabled: panel.caps.dlssSuperRes},
                {text: "FSR 1 (AMD)", value: 2}, {text: "NIS (NVIDIA)", value: 3}, {text: "Off", value: 0}]
        tip: panel.caps.dlssSuperRes ? "Key: V" : "DLSS: " + (panel.caps.dlssError || "not available")
        onPicked: (v) => nitid.setSetting("upscaler", v)
    }
    Choice {
        visible: panel.cfg.upscaler === 4
        label: "Preset"
        value: panel.cfg.dlssPreset
        items: [{text: "Auto", value: 0}, {text: "J", value: 10}, {text: "K", value: 11}, {text: "L", value: 12}, {text: "M", value: 13}]
        tip: "DLSS model. Auto: M when upscaling, K at the video's own size (DLAA): the best on video in Nitid's tests."
        onPicked: (v) => nitid.setSetting("dlssPreset", v)
    }
    Choice {
        visible: panel.cfg.upscaler === 1
        label: "Quality"
        value: panel.cfg.vsrQuality
        items: panel.quality
        tip: "Key: B"
        onPicked: (v) => nitid.setSetting("vsrQuality", v)
    }
    Percent {
        visible: panel.cfg.upscaler === 2 || panel.cfg.upscaler === 3
        label: "Sharpness"
        percent: false
        value: panel.cfg.sharpness
        onChanged: (v) => nitid.setSetting("sharpness", v)
    }
    Note { text: panel.st.upscalerText }

    // --- Clean-up ---
    Section { text: "Clean-up (video at its own size)" }
    Choice {
        label: "Clean-up"
        value: panel.cfg.cleanup
        items: [{text: "Off", value: 0}, {text: "Denoise (VFX)", value: 1, enabled: panel.caps.superRes},
                {text: "Deblur (VFX)", value: 2, enabled: panel.caps.superRes}]
        onPicked: (v) => nitid.setSetting("cleanup", v)
    }
    Choice {
        visible: panel.cfg.cleanup !== 0
        label: "Strength"
        value: panel.cfg.cleanupStrength
        items: panel.quality
        onPicked: (v) => nitid.setSetting("cleanupStrength", v)
    }
    Note { visible: panel.cfg.cleanup !== 0; text: panel.st.cleanupText }

    // --- Enhance (DLSS 5) ---
    Section { text: "Enhance (after upscaling)" }
    Choice {
        label: "Enhance"
        value: panel.cfg.enhance
        items: [{text: "Off", value: 0}, {text: "DLSS 5 (neural rendering)", value: 1, enabled: panel.caps.dlss5}]
        tip: panel.caps.dlss5 ? "DLSS 5 re-renders lighting, skin and materials. Runs NVIDIA's Windows DLL under Proton (" + panel.caps.dlss5Proton + ").\nKey: E"
                              : "DLSS 5: " + panel.caps.dlss5Error
        onPicked: (v) => nitid.setSetting("enhance", v)
    }
    ColumnLayout {
        visible: panel.cfg.enhance === 1
        Layout.fillWidth: true
        RowLayout {
            Layout.fillWidth: true
            TabBar {
                id: layerTabs
                Layout.fillWidth: true
                // The layer shown: set by the user (or after add / copy / remove), kept in range; a TabBar can move its
                // current tab by itself when the Repeater adds tabs.
                property int shown: 0
                currentIndex: shown
                Connections {
                    target: nitid
                    function onStateChanged() {
                        if (layerTabs.shown >= nitid.layers.length) layerTabs.shown = Math.max(0, nitid.layers.length - 1)
                        if (layerTabs.currentIndex !== layerTabs.shown) layerTabs.currentIndex = layerTabs.shown
                    }
                }
                Repeater {
                    model: nitid.layers.length
                    TabButton {
                        required property int index
                        focusPolicy: Qt.NoFocus
                        onClicked: layerTabs.shown = index
                        font.pixelSize: Theme.font
                        text: "Layer " + (index + 1) + (nitid.layers[index] && !nitid.layers[index].enabled ? " (off)" : "")
                    }
                }
            }
            Btn {
                visible: nitid.layers.length < panel.caps.maxLayers
                text: "+"
                tip: "Add a layer: it runs on the result of the layers before it (each costs about as much as the first)"
                onClicked: { nitid.addLayer(); layerTabs.shown = nitid.layers.length }
            }
        }
        LayerEditor {
            Layout.fillWidth: true
            index: Math.max(0, Math.min(layerTabs.shown, nitid.layers.length - 1))
            onRemoved: layerTabs.shown = Math.max(0, layerTabs.shown - 1)
            onCopied: layerTabs.shown = nitid.layers.length
        }
        Choice {
            label: "Runs"
            value: panel.cfg.placement
            items: [{text: "Auto", value: 0}, {text: "Before upscaling", value: 1}, {text: "After upscaling", value: 2}]
            tip: "After upscaling adds the most detail but costs more (4K: ~15 ms per frame).\nBefore upscaling is much cheaper (1080p video: ~5 ms) and looks close.\nAuto: after up to 1440p, before above (and for screen capture)."
            onPicked: (v) => nitid.setSetting("placement", v)
        }
        Note { text: panel.st.enhanceText }
    }

    // --- Picture ---
    Section { text: "Picture" }
    Choice {
        label: "Anti-aliasing"
        value: panel.cfg.aa
        items: [{text: "Off", value: 0}, {text: "FXAA", value: 1}]
        tip: "Smooths jagged edges (FXAA). Mostly useful for games and animation"
        onPicked: (v) => nitid.setSetting("aa", v)
    }
    Percent { label: "Sharpen"; value: panel.cfg.sharpen; resetTo: 0; tip: "Contrast-adaptive sharpening (FSR 1's RCAS). Right-click resets"; onChanged: (v) => nitid.setSetting("sharpen", v) }
    Percent { label: "Brightness"; from: -0.5; to: 0.5; value: panel.cfg.brightness; resetTo: 0; tip: "Added to every pixel. Right-click resets"; onChanged: (v) => nitid.setSetting("brightness", v) }
    Percent { label: "Contrast"; to: 2; value: panel.cfg.contrast; resetTo: 1; tip: "An S-curve: darks darker and lights lighter (black and white stay). Right-click resets"; onChanged: (v) => nitid.setSetting("contrast", v) }
    Percent { label: "Saturation"; to: 2; value: panel.cfg.saturation; resetTo: 1; tip: "0% = black and white. Right-click resets"; onChanged: (v) => nitid.setSetting("saturation", v) }
    Percent { label: "Gamma"; percent: false; from: 0.5; to: 2; value: panel.cfg.gamma; resetTo: 1; tip: "Above 1 brightens the mid-tones, below 1 darkens them. Right-click resets"; onChanged: (v) => nitid.setSetting("gamma", v) }
    Percent { label: "Temperature"; from: -1; to: 1; value: panel.cfg.temperature; resetTo: 0; tip: "Cooler (blue) to warmer (orange). Right-click resets"; onChanged: (v) => nitid.setSetting("temperature", v) }
    RowLayout {
        Layout.fillWidth: true
        Btn { text: "Load LUT..."; tip: "A colour look from a .cube 3D LUT file (Resolve, Premiere, ...)"; onClicked: nitid.openLutRequested() }
        Label {
            Layout.fillWidth: true
            visible: panel.cfg.lut !== ""
            elide: Text.ElideMiddle
            color: Theme.text
            font.pixelSize: Theme.font
            text: panel.cfg.lut.split("/").pop()
        }
        Btn { visible: panel.cfg.lut !== ""; text: "Clear"; onClicked: nitid.setLut("") }
    }
    Percent { visible: panel.cfg.lut !== ""; label: "LUT strength"; value: panel.cfg.lutStrength; resetTo: 1; tip: "How much of the LUT's look is applied"; onChanged: (v) => nitid.setSetting("lutStrength", v) }
    Btn { visible: !panel.cfg.adjustDefault; text: "Reset picture"; onClicked: nitid.resetPicture() }
    Note { text: panel.st.adjustText }

    // --- Output ---
    Section { text: "Output" }
    RowLayout {
        Layout.fillWidth: true
        Btn {
            text: panel.st.recording ? "Stop recording" : "Record"
            tip: "Records the picture (not these controls) and the file's sound. Key: F9"
            onClicked: nitid.act("record")
        }
        Note { text: panel.st.recordText }
    }
    RowLayout {
        Layout.fillWidth: true
        Btn {
            text: panel.st.cameraActive ? "Camera off" : "Virtual camera"
            tip: "Sends the picture to a v4l2loopback webcam for browsers, OBS, Discord ... Key: F10\nNeeds: sudo modprobe v4l2loopback exclusive_caps=1 card_label=\"Nitid Camera\""
            onClicked: nitid.act("camera")
        }
        Note { text: panel.st.cameraText }
    }

    // --- Frame generation ---
    Section { text: "Frame generation" }
    Choice {
        label: "Frame gen"
        value: panel.cfg.frameGen
        items: [{text: "VFX (NVIDIA video AI)", value: 1, enabled: panel.caps.frameGen},
                {text: "DLSS (NVIDIA)", value: 2, enabled: panel.caps.dlssFrameGen}, {text: "Off", value: 0}]
        tip: panel.caps.dlssFrameGen ? "Keys: G (on / off), D (VFX / DLSS)"
                                     : "DLSS frame generation: " + (panel.caps.dlssError || "needs an RTX 40 / 50 GPU")
        onPicked: (v) => nitid.setSetting("frameGen", v)
    }
    Choice {
        visible: panel.cfg.frameGen === 1
        label: "Quality"
        value: panel.cfg.fgQuality
        items: [{text: "Low", value: 0}, {text: "Medium", value: 1}, {text: "High", value: 2}]
        tip: "Key: H"
        onPicked: (v) => nitid.setSetting("fgQuality", v)
    }
    Choice {
        visible: panel.cfg.frameGen === 2
        label: "Model"
        value: panel.cfg.dlssFgMode
        items: [{text: "Full", value: 0}, {text: "Lite (cheaper, uses optical flow)", value: 1}]
        onPicked: (v) => nitid.setSetting("dlssFgMode", v)
    }
    Choice {
        visible: panel.cfg.frameGen !== 0
        label: "Frames"
        value: panel.cfg.multiplier
        readonly property int maxm: panel.cfg.frameGen === 2 ? Math.max(2, panel.caps.dlssMaxMultiplier) : 6
        items: [{text: (panel.cfg.frameGen === 2 ? "Closest to " : "Every refresh (") + Math.round(panel.st.displayHz) + " Hz" + (panel.cfg.frameGen === 2 ? "" : ")"), value: 0},
                {text: "2x", value: 2}, {text: "3x", value: 3, enabled: maxm >= 3}, {text: "4x", value: 4, enabled: maxm >= 4},
                {text: "5x", value: 5, enabled: maxm >= 5}, {text: "6x", value: 6, enabled: maxm >= 6}]
        tip: "Keys: 0, 2, 3, 4, 6"
        onPicked: (v) => nitid.setSetting("multiplier", v)
    }
    Check {
        visible: panel.cfg.frameGen !== 0
        text: "Scene-cut detection"
        checked: panel.cfg.sceneCuts
        tip: "Key: C"
        onToggled: nitid.setSetting("sceneCuts", checked)
    }
    Note { text: panel.st.frameGenText }

    // --- View ---
    Section { text: "View" }
    Check {
        text: "Compare: original | Nitid"
        checked: panel.cfg.compare
        tip: "Left: the video as a normal player shows it. Right: Nitid.\nDrag on the picture to move the line. Key: X"
        onToggled: nitid.setSetting("compare", checked)
    }

    // --- Screen capture ---
    Section { text: "Screen capture" }
    Choice {
        label: "Live mode"
        value: panel.cfg.liveMode
        items: [{text: "Low latency (newest frame)", value: 0}, {text: "Smooth (frame generation)", value: 1}]
        tip: "Smooth generates frames between captured ones: smoother motion, about one captured frame later. Key: L"
        onPicked: (v) => nitid.setSetting("liveMode", v)
    }
    Note { text: panel.st.liveText }

    // --- Sound ---
    Section { text: "Sound" }
    RowLayout {
        Layout.fillWidth: true
        Label { text: "A/V offset"; color: Theme.text; font.pixelSize: Theme.font; Layout.preferredWidth: 120 }
        Slider {
            id: delay
            Layout.fillWidth: true
            focusPolicy: Qt.NoFocus
            from: -500; to: 500; stepSize: 1
            value: panel.st.audioDelayMs
            onMoved: nitid.setAudioDelayMs(value)
            ToolTip.visible: hovered
            ToolTip.text: "+ plays the sound later. Keys: , and ."
        }
        Label {
            color: Theme.dim
            font.pixelSize: Theme.font
            Layout.preferredWidth: 60
            horizontalAlignment: Text.AlignRight
            text: (delay.value >= 0 ? "+" : "") + Math.round(delay.value) + " ms"
        }
    }
    Note { text: panel.st.soundText }
}
