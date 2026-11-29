import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// One DLSS 5 layer's controls (as in nitid): on / copy / reset / remove, the model's settings and the mix. Sliders
// apply on release: a model change re-creates the layer's effect (~0.1 s).
ColumnLayout {
    id: ed
    property int index: 0
    readonly property var l: nitid.layers[index] || ({})
    readonly property int count: nitid.layers.length
    signal removed()
    signal copied()
    function set(key, v) { nitid.setLayer(ed.index, key, v) }

    RowLayout {
        Check { text: "On"; checked: !!ed.l.enabled; tip: "Off: the layer is skipped but keeps its settings"; onToggled: ed.set("enabled", checked) }
        Item { Layout.fillWidth: true }
        Btn { visible: ed.count < nitid.caps.maxLayers; text: "Copy"; tip: "Add a layer after the last one with these settings"; onClicked: { nitid.copyLayer(ed.index); ed.copied() } }
        Btn { text: "Reset"; onClicked: nitid.resetLayer(ed.index) }
        Btn { visible: ed.count > 1; text: "Remove"; onClicked: { nitid.removeLayer(ed.index); ed.removed() } }
    }
    Choice {
        label: "Style"
        value: ed.l.style
        items: [{text: "Default", value: 0}, {text: "Natural", value: 1}, {text: "Cinematic", value: 2}]
        tip: ed.index === 0 ? "Key: N (first layer)" : ""
        onPicked: (v) => ed.set("style", v)
    }
    Percent {
        label: "Intensity"; live: false; value: ed.l.intensity || 0
        tip: "How strongly the model changes the picture" + (ed.index === 0 ? ". Keys: [ and ] (first layer)" : "")
        onChanged: (v) => ed.set("intensity", v)
    }
    Label { text: "Model details"; color: Theme.dim; font.pixelSize: Theme.font - 1; Layout.topMargin: 4 }
    Percent { label: "Local tone"; live: false; value: ed.l.tone || 0; tip: "How much the model changes local light and shade (100% = its default)"; onChanged: (v) => ed.set("tone", v) }
    Percent { label: "Local structure"; live: false; value: ed.l.structure || 0; tip: "How much the model changes local detail and texture (100% = its default)"; onChanged: (v) => ed.set("structure", v) }
    Check {
        text: "Skin: same as structure"
        checked: ed.l.skin < 0
        tip: "On: skin detail follows Local structure. Off: set it on its own"
        onToggled: ed.set("skinFollows", checked)
    }
    Percent { visible: ed.l.skin >= 0; label: "Skin detail"; live: false; to: 2; value: Math.max(0, ed.l.skin || 0); tip: "Skin structure the model adds (100% = its default)"; onChanged: (v) => ed.set("skin", v) }
    Label { text: "Mix (how much of the change is kept)"; color: Theme.dim; font.pixelSize: Theme.font - 1; Layout.topMargin: 4 }
    Percent {
        label: "Strength"; live: false; to: 2; value: ed.l.strength || 0
        tip: "How much of this layer's change is kept: 0% = as before the layer, 100% = as the model made it,\nmore = stronger than the model"
        onChanged: (v) => ed.set("strength", v)
    }
    Percent { label: "Brightness change"; live: false; to: 2; value: ed.l.light || 0; tip: "The light / shade part of the change (0% keeps the brightness as it was)"; onChanged: (v) => ed.set("light", v) }
    Percent { label: "Colour change"; live: false; to: 2; value: ed.l.colour || 0; tip: "The colour part of the change (0% keeps the colours as they were)"; onChanged: (v) => ed.set("colour", v) }
}
