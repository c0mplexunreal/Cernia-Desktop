import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../../theme"
import ".."

ColumnLayout {
    spacing: Theme.spaceSm

    AppSlider {
        Layout.fillWidth: true
        label: "Opacity"
        keyframeProp: "opacity"
        from: 0
        to: 1
        value: appController.selectedClipOpacity
        defaultValue: 1.0
        displayMultiplier: 100
        decimals: 0
        suffix: "%"
        onEditStarted: appController.timelineModel.beginUndoGroup()
        onEditFinished: appController.timelineModel.endUndoGroup()
        onValueEdited: (v, commit) => appController.setSelectedLayerTransform(
            appController.selectedClipScale,
            appController.selectedClipScaleY,
            appController.selectedClipScaleLinked,
            appController.selectedClipOffsetX,
            appController.selectedClipOffsetY,
            appController.selectedClipRotationDeg,
            appController.selectedClipPivotX,
            appController.selectedClipPivotY,
            v,
            appController.selectedClipBlendMode,
            commit)
    }

    Text {
        Layout.topMargin: Theme.spaceSm
        text: "BLEND MODE"
        font.family: Theme.fontSans
        font.pixelSize: Theme.fontSizeXs
        font.weight: Font.DemiBold
        font.letterSpacing: 0.6
        color: Theme.accentText
    }

    GridLayout {
        Layout.fillWidth: true
        columns: 2
        columnSpacing: 6
        rowSpacing: 6

        Repeater {
            model: [
                { label: "Normal", value: "normal" },
                { label: "Multiply", value: "multiply" },
                { label: "Darken", value: "darken" },
                { label: "Color Burn", value: "color_burn" },
                { label: "Screen", value: "screen" },
                { label: "Lighten", value: "lighten" },
                { label: "Add", value: "add" },
                { label: "Color Dodge", value: "color_dodge" },
                { label: "Overlay", value: "overlay" },
                { label: "Soft Light", value: "soft_light" },
                { label: "Hard Light", value: "hard_light" },
                { label: "Difference", value: "difference" },
                { label: "Exclusion", value: "exclusion" },
                { label: "Subtract", value: "subtract" },
                { label: "Hue", value: "hue" },
                { label: "Saturation", value: "saturation" },
                { label: "Color", value: "color" },
                { label: "Luminosity", value: "luminosity" }
            ]

            AppButton {
                required property var modelData
                Layout.fillWidth: true
                Layout.preferredHeight: 26
                text: modelData.label
                activeTone: appController.selectedClipBlendMode === modelData.value ? "accent" : ""
                onClicked: appController.setSelectedLayerTransform(
                    appController.selectedClipScale,
                    appController.selectedClipScaleY,
                    appController.selectedClipScaleLinked,
                    appController.selectedClipOffsetX,
                    appController.selectedClipOffsetY,
                    appController.selectedClipRotationDeg,
                    appController.selectedClipPivotX,
                    appController.selectedClipPivotY,
                    appController.selectedClipOpacity,
                    modelData.value,
                    true)
            }
        }
    }

    ColumnLayout {
        visible: !appController.selectedClipIsAudio
            && !appController.selectedClipIsNull
            && !appController.selectedClipIsCamera
        Layout.fillWidth: true
        Layout.topMargin: Theme.spaceSm
        spacing: Theme.spaceXs

        Text {
            text: "MASKING"
            font.family: Theme.fontSans
            font.pixelSize: Theme.fontSizeXs
            font.weight: Font.DemiBold
            font.letterSpacing: 0.6
            color: Theme.accentText
        }

        GridLayout {
            Layout.fillWidth: true
            columns: 3
            columnSpacing: 6
            rowSpacing: 6

            Repeater {
                model: [
                    { label: "Normal", value: "none" },
                    { label: "Mask", value: "mask" },
                    { label: "Exclude", value: "exclude" }
                ]

                AppButton {
                    required property var modelData
                    Layout.fillWidth: true
                    Layout.preferredHeight: 26
                    text: modelData.label
                    activeTone: appController.selectedClipMaskMode === modelData.value ? "accent" : ""
                    onClicked: appController.setSelectedLayerMaskMode(modelData.value)
                }
            }
        }

        Text {
            Layout.fillWidth: true
            text: "Mask clips the layer directly below it"
            wrapMode: Text.WordWrap
            font.family: Theme.fontSans
            font.pixelSize: Theme.fontSizeXs
            color: Theme.textMuted
        }
    }
}
