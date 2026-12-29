import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../../theme"
import ".."

ColumnLayout {
    id: effectsTabColumn
    signal addEffectRequested()
    readonly property bool isNonVisual: appController.selectedClipIsAudio || appController.selectedClipIsNull || appController.selectedClipIsCamera
    spacing: Theme.spaceSm

    ColumnLayout {
        visible: !effectsTabColumn.isNonVisual
        Layout.fillWidth: true
        spacing: Theme.spaceSm

        RowLayout {
            Layout.fillWidth: true
            spacing: 6

            Text {
                Layout.fillWidth: true
                text: "EFFECTS STACK"
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontSizeXs
                font.weight: Font.DemiBold
                font.letterSpacing: 0.6
                color: Theme.accentText
            }

            AppButton {
                implicitWidth: 26
                implicitHeight: 28
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_copy.svg"
                iconSize: 13
                variant: "ghost"
                enabled: appController.selectedClipEffects.length > 0
                tooltipText: "Copy Effects"
                onClicked: appController.copySelectedEffects()
            }

            AppButton {
                implicitHeight: 28
                leftPadding: 8
                rightPadding: 8
                text: "Paste"
                variant: "secondary"
                enabled: appController.hasCopiedEffects
                tooltipText: "Paste Effects"
                onClicked: appController.pasteEffectsToSelected()
            }

            AppButton {
                id: addEffectBtn
                implicitHeight: 28
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_plus.svg"
                iconSize: 13
                text: "Add Effect"
                variant: "primary"
                onClicked: effectsTabColumn.addEffectRequested()
            }
        }

        Text {
            visible: appController.selectedClipEffects.length === 0
            Layout.fillWidth: true
            text: "No effects added. Click Add Effect above."
            font.family: Theme.fontSans
            font.pixelSize: Theme.fontSizeXs
            color: Theme.textMuted
            wrapMode: Text.WordWrap
        }

        Repeater {
            model: appController.selectedClipEffects.length
            delegate: Rectangle {
                required property int index
                readonly property var fxItem: index < appController.selectedClipEffects.length
                    ? appController.selectedClipEffects[index]
                    : ({
                        id: -1, type: "", name: "", enabled: false,
                        param1: 0, param2: 0, param3: 0, param4: 0, colorParam: "#ffffff",
                        p1Key: "", p2Key: "", p3Key: "", p4Key: "", colorKey: "",
                        p1Label: "", p1Min: 0, p1Max: 1, p1Default: 0,
                        p1Step: 0, p1Mult: 1, p1Decimals: 0, p1Suffix: "",
                        p1Centered: false, p1Toggle: false,
                        hasP2: false, p2Label: "", p2Min: 0, p2Max: 1,
                        p2Default: 0, p2Step: 0, p2Mult: 1,
                        p2Decimals: 0, p2Suffix: "", p2Centered: false, p2Toggle: false,
                        hasP3: false, p3Label: "", p3Min: 0, p3Max: 1,
                        p3Default: 0, p3Step: 0, p3Mult: 1,
                        p3Decimals: 0, p3Suffix: "", p3Centered: false, p3Toggle: false,
                        hasP4: false, p4Label: "", p4Min: 0, p4Max: 1,
                        p4Default: 0, p4Step: 0, p4Mult: 1,
                        p4Decimals: 0, p4Suffix: "", p4Centered: false, p4Toggle: false,
                        hasColor: false, colorLabel: "Color"
                    })
                Layout.fillWidth: true
                implicitHeight: fxCardCol.implicitHeight + 16
                radius: Theme.radiusSm
                color: Theme.bgRecessed
                border.width: 1
                border.color: fxItem.enabled ? Theme.borderStrong : Theme.borderSubtle

                ColumnLayout {
                    id: fxCardCol
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: Theme.spaceSm

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 4

                        AppButton {
                            implicitWidth: 26
                            implicitHeight: 26
                            iconSource: fxItem.enabled
                                ? "qrc:/qt/qml/Cernia/resources/icons/ic_eye.svg"
                                : "qrc:/qt/qml/Cernia/resources/icons/ic_eye_off.svg"
                            iconSize: 14
                            variant: "ghost"
                            activeTone: fxItem.enabled ? "" : "warn"
                            tooltipText: "Toggle Effect"
                            onClicked: appController.setSelectedLayerEffectEnabled(fxItem.id, !fxItem.enabled)
                        }

                        Text {
                            Layout.fillWidth: true
                            text: fxItem.name
                            elide: Text.ElideRight
                            font.family: Theme.fontSans
                            font.pixelSize: Theme.fontSizeSm
                            font.weight: Font.DemiBold
                            color: fxItem.enabled ? Theme.textPrimary : Theme.textDisabled
                        }

                        AppButton {
                            implicitWidth: 24
                            implicitHeight: 24
                            text: "^"
                            variant: "ghost"
                            enabled: index > 0
                            tooltipText: "Move Up"
                            onClicked: appController.moveSelectedLayerEffectOrder(fxItem.id, -1)
                        }

                        AppButton {
                            implicitWidth: 24
                            implicitHeight: 24
                            text: "v"
                            variant: "ghost"
                            enabled: index + 1 < appController.selectedClipEffects.length
                            tooltipText: "Move Down"
                            onClicked: appController.moveSelectedLayerEffectOrder(fxItem.id, 1)
                        }

                        AppButton {
                            implicitWidth: 26
                            implicitHeight: 26
                            iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_trash.svg"
                            iconSize: 13
                            variant: "ghost"
                            activeTone: "danger"
                            tooltipText: "Delete Effect"
                            onClicked: appController.removeSelectedLayerEffect(fxItem.id)
                        }
                    }

                    AppButton {
                        visible: fxItem.p1Toggle
                        Layout.fillWidth: true
                        implicitHeight: 28
                        enabled: fxItem.enabled
                        text: fxItem.p1Label + ": " + (fxItem.param1 >= 0.5 ? "ON" : "OFF")
                        variant: "secondary"
                        activeTone: fxItem.param1 >= 0.5 ? "accent" : ""
                        onClicked: appController.setSelectedLayerEffectParams(
                            fxItem.id,
                            fxItem.param1 >= 0.5 ? 0.0 : 1.0,
                            fxItem.param2,
                            true)
                    }

                    AppSlider {
                        visible: !fxItem.p1Toggle
                        Layout.fillWidth: true
                        enabled: fxItem.enabled
                        label: fxItem.p1Label
                        from: fxItem.p1Min
                        to: fxItem.p1Max
                        value: fxItem.param1
                        defaultValue: fxItem.p1Default
                        stepSize: fxItem.p1Step
                        displayMultiplier: fxItem.p1Mult
                        decimals: fxItem.p1Decimals
                        suffix: fxItem.p1Suffix
                        centeredZero: fxItem.p1Centered
                        keyframeProp: fxItem.p1Key
                        onEditStarted: appController.timelineModel.beginUndoGroup()
                        onEditFinished: appController.timelineModel.endUndoGroup()
                        onValueEdited: (v, commit) => appController.setSelectedLayerEffectParams(
                            fxItem.id, v, fxItem.param2, commit)
                    }

                    AppButton {
                        visible: fxItem.hasP2 && fxItem.p2Toggle
                        Layout.fillWidth: true
                        implicitHeight: 28
                        enabled: fxItem.enabled
                        text: fxItem.p2Label + ": " + (fxItem.param2 >= 0.5 ? "ON" : "OFF")
                        variant: "secondary"
                        activeTone: fxItem.param2 >= 0.5 ? "accent" : ""
                        onClicked: appController.setSelectedLayerEffectParams(
                            fxItem.id,
                            fxItem.param1,
                            fxItem.param2 >= 0.5 ? 0.0 : 1.0,
                            true)
                    }

                    AppSlider {
                        visible: fxItem.hasP2 && !fxItem.p2Toggle
                        Layout.fillWidth: true
                        enabled: fxItem.enabled
                        label: fxItem.p2Label
                        from: fxItem.p2Min
                        to: fxItem.p2Max
                        value: fxItem.param2
                        defaultValue: fxItem.p2Default
                        stepSize: fxItem.p2Step
                        displayMultiplier: fxItem.p2Mult
                        decimals: fxItem.p2Decimals
                        suffix: fxItem.p2Suffix
                        centeredZero: fxItem.p2Centered
                        keyframeProp: fxItem.p2Key
                        onEditStarted: appController.timelineModel.beginUndoGroup()
                        onEditFinished: appController.timelineModel.endUndoGroup()
                        onValueEdited: (v, commit) => appController.setSelectedLayerEffectParams(
                            fxItem.id, fxItem.param1, v, commit)
                    }

                    AppButton {
                        visible: fxItem.hasP3 && fxItem.p3Toggle
                        Layout.fillWidth: true
                        implicitHeight: 28
                        enabled: fxItem.enabled
                        text: fxItem.p3Label + ": " + (fxItem.param3 >= 0.5 ? "ON" : "OFF")
                        variant: "secondary"
                        activeTone: fxItem.param3 >= 0.5 ? "accent" : ""
                        onClicked: appController.setSelectedLayerEffectParamsEx(
                            fxItem.id, fxItem.param1, fxItem.param2,
                            fxItem.param3 >= 0.5 ? 0.0 : 1.0, fxItem.param4, fxItem.colorParam, true)
                    }

                    AppSlider {
                        visible: fxItem.hasP3 && !fxItem.p3Toggle
                        Layout.fillWidth: true
                        enabled: fxItem.enabled
                        label: fxItem.p3Label
                        from: fxItem.p3Min
                        to: fxItem.p3Max
                        value: fxItem.param3
                        defaultValue: fxItem.p3Default
                        stepSize: fxItem.p3Step
                        displayMultiplier: fxItem.p3Mult
                        decimals: fxItem.p3Decimals
                        suffix: fxItem.p3Suffix
                        centeredZero: fxItem.p3Centered
                        keyframeProp: fxItem.p3Key
                        onEditStarted: appController.timelineModel.beginUndoGroup()
                        onEditFinished: appController.timelineModel.endUndoGroup()
                        onValueEdited: (v, commit) => appController.setSelectedLayerEffectParamsEx(
                            fxItem.id, fxItem.param1, fxItem.param2, v, fxItem.param4, fxItem.colorParam, commit)
                    }

                    AppButton {
                        visible: fxItem.hasP4 && fxItem.p4Toggle
                        Layout.fillWidth: true
                        implicitHeight: 28
                        enabled: fxItem.enabled
                        text: fxItem.p4Label + ": " + (fxItem.param4 >= 0.5 ? "ON" : "OFF")
                        variant: "secondary"
                        activeTone: fxItem.param4 >= 0.5 ? "accent" : ""
                        onClicked: appController.setSelectedLayerEffectParamsEx(
                            fxItem.id, fxItem.param1, fxItem.param2, fxItem.param3,
                            fxItem.param4 >= 0.5 ? 0.0 : 1.0, fxItem.colorParam, true)
                    }

                    AppSlider {
                        visible: fxItem.hasP4 && !fxItem.p4Toggle
                        Layout.fillWidth: true
                        enabled: fxItem.enabled
                        label: fxItem.p4Label
                        from: fxItem.p4Min
                        to: fxItem.p4Max
                        value: fxItem.param4
                        defaultValue: fxItem.p4Default
                        stepSize: fxItem.p4Step
                        displayMultiplier: fxItem.p4Mult
                        decimals: fxItem.p4Decimals
                        suffix: fxItem.p4Suffix
                        centeredZero: fxItem.p4Centered
                        keyframeProp: fxItem.p4Key
                        onEditStarted: appController.timelineModel.beginUndoGroup()
                        onEditFinished: appController.timelineModel.endUndoGroup()
                        onValueEdited: (v, commit) => appController.setSelectedLayerEffectParamsEx(
                            fxItem.id, fxItem.param1, fxItem.param2, fxItem.param3, v, fxItem.colorParam, commit)
                    }

                    ColorPickerPopover {
                        visible: fxItem.hasColor
                        Layout.fillWidth: true
                        enabled: fxItem.enabled
                        label: fxItem.colorLabel
                        keyframeProp: fxItem.colorKey
                        colorValue: fxItem.colorParam
                        onEditStarted: appController.timelineModel.beginUndoGroup()
                        onEditFinished: appController.timelineModel.endUndoGroup()
                        onColorEdited: (hexColor, commit) => appController.setSelectedLayerEffectParamsEx(
                            fxItem.id, fxItem.param1, fxItem.param2, fxItem.param3, fxItem.param4, hexColor, commit)
                    }
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: Theme.borderSubtle
        }
    }

    Text {
        visible: effectsTabColumn.isNonVisual
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        text: "Not applicable to Audio, Null or Camera layers. Use Move & Transform."
        font.family: Theme.fontSans
        font.pixelSize: Theme.fontSizeXs
        color: Theme.textMuted
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 6

        Text {
            Layout.fillWidth: true
            text: "FADE"
            font.family: Theme.fontSans
            font.pixelSize: Theme.fontSizeXs
            font.weight: Font.DemiBold
            font.letterSpacing: 0.6
            color: Theme.accentText
        }

        AppButton {
            implicitHeight: 22
            text: "Reset"
            variant: "ghost"
            onClicked: appController.setSelectedClipFadePcts(0.0, 0.0, true)
        }
    }

    AppSlider {
        Layout.fillWidth: true
        label: "Fade In"
        from: 0.0
        to: 1.0
        stepSize: 0.01
        displayMultiplier: 100.0
        decimals: 0
        suffix: "%"
        value: appController.selectedClipFadeInPct
        defaultValue: 0.0
        onEditStarted: appController.timelineModel.beginUndoGroup()
        onEditFinished: appController.timelineModel.endUndoGroup()
        onValueEdited: (v, commit) => appController.setSelectedClipFadePcts(
            v,
            appController.selectedClipFadeOutPct,
            commit)
    }

    AppSlider {
        Layout.fillWidth: true
        label: "Fade Out"
        from: 0.0
        to: 1.0
        stepSize: 0.01
        displayMultiplier: 100.0
        decimals: 0
        suffix: "%"
        value: appController.selectedClipFadeOutPct
        defaultValue: 0.0
        onEditStarted: appController.timelineModel.beginUndoGroup()
        onEditFinished: appController.timelineModel.endUndoGroup()
        onValueEdited: (v, commit) => appController.setSelectedClipFadePcts(
            appController.selectedClipFadeInPct,
            v,
            commit)
    }

    InfoRow {
        Layout.fillWidth: true
        label: "Length"
        value: appController.selectedClipFadeSummaryText
        labelWidth: 56
    }

    Rectangle {
        Layout.fillWidth: true
        Layout.preferredHeight: 1
        color: Theme.borderSubtle
    }

    Text {
        Layout.fillWidth: true
        text: "TRANSITIONS"
        font.family: Theme.fontSans
        font.pixelSize: Theme.fontSizeXs
        font.weight: Font.DemiBold
        font.letterSpacing: 0.6
        color: Theme.accentText
    }

    AppButton {
        Layout.fillWidth: true
        text: "Cross Dissolve with Previous (0.5s)"
        variant: "secondary"
        onClicked: appController.crossDissolveSelectedWithPrevious(500)
    }
}
