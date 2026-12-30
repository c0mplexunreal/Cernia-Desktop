import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../../theme"
import ".."

ColumnLayout {
    id: effectsTabColumn
    signal addEffectRequested()
    readonly property bool isNonVisual: appController.selectedClipIsAudio || appController.selectedClipIsNull || appController.selectedClipIsCamera
    property var collapsedIds: ({})
    spacing: Theme.spaceSm

    function isCardCollapsed(fxId) {
        return collapsedIds[String(fxId)] === true
    }

    function toggleCardCollapsed(fxId) {
        const next = Object.assign({}, collapsedIds)
        const key = String(fxId)
        next[key] = !next[key]
        collapsedIds = next
    }

    function useJogControl(minV, maxV, suffix, centered) {
        return centered || suffix === "\u00B0" || suffix === "px" || suffix === "x" || suffix === "Hz" || minV < 0 || maxV > 1.01
    }

    function jogMin(minV, maxV, suffix, centered) {
        if (suffix === "\u00B0") return -36000000
        if (suffix === "px") return minV < 0 ? -1000000 : 0
        if (suffix === "x" || suffix === "Hz") return minV < 0 ? -10000 : 0
        if (centered) return maxV >= 10 ? -1000000 : -10000
        return minV < 0 ? -100000 : Math.min(0, minV)
    }

    function jogMax(minV, maxV, suffix, centered) {
        if (suffix === "\u00B0") return 36000000
        if (suffix === "px") return 1000000
        if (suffix === "x" || suffix === "Hz") return 10000
        if (centered) return maxV >= 10 ? 1000000 : 10000
        return Math.max(10000, maxV * 100)
    }

    function jogUnitPerPx(minV, maxV) {
        return Math.max(0.001, (maxV - minV) / 220.0)
    }

    function jogSnap(step, suffix) {
        return step > 0 ? step : (suffix === "\u00B0" ? 5.0 : 0.0)
    }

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
                implicitWidth: 28
                implicitHeight: 28
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_copy.svg"
                iconSize: 13
                variant: "ghost"
                enabled: appController.selectedClipEffects.length > 0
                tooltipText: "Copy Effects"
                onClicked: appController.copySelectedEffects()
            }

            AppButton {
                implicitWidth: 28
                implicitHeight: 28
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_paste.svg"
                iconSize: 13
                variant: "ghost"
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
                id: fxCard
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
                readonly property bool collapsed: effectsTabColumn.isCardCollapsed(fxItem.id)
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
                        spacing: 3

                        AppButton {
                            implicitWidth: 22
                            implicitHeight: 24
                            iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_chevron_down.svg"
                            iconSize: 11
                            variant: "ghost"
                            rotation: fxCard.collapsed ? -90 : 0
                            tooltipText: fxCard.collapsed ? "Expand Parameters" : "Collapse Parameters"
                            Behavior on rotation { NumberAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }
                            onClicked: effectsTabColumn.toggleCardCollapsed(fxItem.id)
                        }

                        AppButton {
                            implicitWidth: 24
                            implicitHeight: 24
                            iconSource: fxItem.enabled
                                ? "qrc:/qt/qml/Cernia/resources/icons/ic_eye.svg"
                                : "qrc:/qt/qml/Cernia/resources/icons/ic_eye_off.svg"
                            iconSize: 13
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

                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: effectsTabColumn.toggleCardCollapsed(fxItem.id)
                            }
                        }

                        AppButton {
                            implicitWidth: 24
                            implicitHeight: 24
                            iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_chevron_up.svg"
                            iconSize: 12
                            variant: "ghost"
                            enabled: index > 0
                            tooltipText: "Move Up"
                            onClicked: appController.moveSelectedLayerEffectOrder(fxItem.id, -1)
                        }

                        AppButton {
                            implicitWidth: 24
                            implicitHeight: 24
                            iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_chevron_down.svg"
                            iconSize: 12
                            variant: "ghost"
                            enabled: index + 1 < appController.selectedClipEffects.length
                            tooltipText: "Move Down"
                            onClicked: appController.moveSelectedLayerEffectOrder(fxItem.id, 1)
                        }

                        AppButton {
                            implicitWidth: 24
                            implicitHeight: 24
                            iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_trash.svg"
                            iconSize: 13
                            variant: "ghost"
                            activeTone: "danger"
                            tooltipText: "Delete Effect"
                            onClicked: appController.removeSelectedLayerEffect(fxItem.id)
                        }
                    }

                    ColumnLayout {
                        visible: !fxCard.collapsed
                        Layout.fillWidth: true
                        spacing: Theme.spaceSm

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

                    JogRuler {
                        visible: !fxItem.p1Toggle && effectsTabColumn.useJogControl(fxItem.p1Min, fxItem.p1Max, fxItem.p1Suffix, fxItem.p1Centered)
                        Layout.fillWidth: true
                        enabled: fxItem.enabled
                        label: fxItem.p1Label
                        minValue: effectsTabColumn.jogMin(fxItem.p1Min, fxItem.p1Max, fxItem.p1Suffix, fxItem.p1Centered)
                        maxValue: effectsTabColumn.jogMax(fxItem.p1Min, fxItem.p1Max, fxItem.p1Suffix, fxItem.p1Centered)
                        unitPerPx: effectsTabColumn.jogUnitPerPx(fxItem.p1Min, fxItem.p1Max)
                        snapStep: effectsTabColumn.jogSnap(fxItem.p1Step, fxItem.p1Suffix)
                        value: fxItem.param1
                        defaultValue: fxItem.p1Default
                        displayMultiplier: fxItem.p1Mult
                        decimals: fxItem.p1Decimals
                        suffix: fxItem.p1Suffix
                        keyframeProp: fxItem.p1Key
                        onEditStarted: appController.timelineModel.beginUndoGroup()
                        onEditFinished: appController.timelineModel.endUndoGroup()
                        onValueEdited: (v, commit) => appController.setSelectedLayerEffectParams(
                            fxItem.id, v, fxItem.param2, commit)
                    }

                    AppSlider {
                        visible: !fxItem.p1Toggle && !effectsTabColumn.useJogControl(fxItem.p1Min, fxItem.p1Max, fxItem.p1Suffix, fxItem.p1Centered)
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

                    JogRuler {
                        visible: fxItem.hasP2 && !fxItem.p2Toggle && effectsTabColumn.useJogControl(fxItem.p2Min, fxItem.p2Max, fxItem.p2Suffix, fxItem.p2Centered)
                        Layout.fillWidth: true
                        enabled: fxItem.enabled
                        label: fxItem.p2Label
                        minValue: effectsTabColumn.jogMin(fxItem.p2Min, fxItem.p2Max, fxItem.p2Suffix, fxItem.p2Centered)
                        maxValue: effectsTabColumn.jogMax(fxItem.p2Min, fxItem.p2Max, fxItem.p2Suffix, fxItem.p2Centered)
                        unitPerPx: effectsTabColumn.jogUnitPerPx(fxItem.p2Min, fxItem.p2Max)
                        snapStep: effectsTabColumn.jogSnap(fxItem.p2Step, fxItem.p2Suffix)
                        value: fxItem.param2
                        defaultValue: fxItem.p2Default
                        displayMultiplier: fxItem.p2Mult
                        decimals: fxItem.p2Decimals
                        suffix: fxItem.p2Suffix
                        keyframeProp: fxItem.p2Key
                        onEditStarted: appController.timelineModel.beginUndoGroup()
                        onEditFinished: appController.timelineModel.endUndoGroup()
                        onValueEdited: (v, commit) => appController.setSelectedLayerEffectParams(
                            fxItem.id, fxItem.param1, v, commit)
                    }

                    AppSlider {
                        visible: fxItem.hasP2 && !fxItem.p2Toggle && !effectsTabColumn.useJogControl(fxItem.p2Min, fxItem.p2Max, fxItem.p2Suffix, fxItem.p2Centered)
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

                    JogRuler {
                        visible: fxItem.hasP3 && !fxItem.p3Toggle && effectsTabColumn.useJogControl(fxItem.p3Min, fxItem.p3Max, fxItem.p3Suffix, fxItem.p3Centered)
                        Layout.fillWidth: true
                        enabled: fxItem.enabled
                        label: fxItem.p3Label
                        minValue: effectsTabColumn.jogMin(fxItem.p3Min, fxItem.p3Max, fxItem.p3Suffix, fxItem.p3Centered)
                        maxValue: effectsTabColumn.jogMax(fxItem.p3Min, fxItem.p3Max, fxItem.p3Suffix, fxItem.p3Centered)
                        unitPerPx: effectsTabColumn.jogUnitPerPx(fxItem.p3Min, fxItem.p3Max)
                        snapStep: effectsTabColumn.jogSnap(fxItem.p3Step, fxItem.p3Suffix)
                        value: fxItem.param3
                        defaultValue: fxItem.p3Default
                        displayMultiplier: fxItem.p3Mult
                        decimals: fxItem.p3Decimals
                        suffix: fxItem.p3Suffix
                        keyframeProp: fxItem.p3Key
                        onEditStarted: appController.timelineModel.beginUndoGroup()
                        onEditFinished: appController.timelineModel.endUndoGroup()
                        onValueEdited: (v, commit) => appController.setSelectedLayerEffectParamsEx(
                            fxItem.id, fxItem.param1, fxItem.param2, v, fxItem.param4, fxItem.colorParam, commit)
                    }

                    AppSlider {
                        visible: fxItem.hasP3 && !fxItem.p3Toggle && !effectsTabColumn.useJogControl(fxItem.p3Min, fxItem.p3Max, fxItem.p3Suffix, fxItem.p3Centered)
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

                    JogRuler {
                        visible: fxItem.hasP4 && !fxItem.p4Toggle && effectsTabColumn.useJogControl(fxItem.p4Min, fxItem.p4Max, fxItem.p4Suffix, fxItem.p4Centered)
                        Layout.fillWidth: true
                        enabled: fxItem.enabled
                        label: fxItem.p4Label
                        minValue: effectsTabColumn.jogMin(fxItem.p4Min, fxItem.p4Max, fxItem.p4Suffix, fxItem.p4Centered)
                        maxValue: effectsTabColumn.jogMax(fxItem.p4Min, fxItem.p4Max, fxItem.p4Suffix, fxItem.p4Centered)
                        unitPerPx: effectsTabColumn.jogUnitPerPx(fxItem.p4Min, fxItem.p4Max)
                        snapStep: effectsTabColumn.jogSnap(fxItem.p4Step, fxItem.p4Suffix)
                        value: fxItem.param4
                        defaultValue: fxItem.p4Default
                        displayMultiplier: fxItem.p4Mult
                        decimals: fxItem.p4Decimals
                        suffix: fxItem.p4Suffix
                        keyframeProp: fxItem.p4Key
                        onEditStarted: appController.timelineModel.beginUndoGroup()
                        onEditFinished: appController.timelineModel.endUndoGroup()
                        onValueEdited: (v, commit) => appController.setSelectedLayerEffectParamsEx(
                            fxItem.id, fxItem.param1, fxItem.param2, fxItem.param3, v, fxItem.colorParam, commit)
                    }

                    AppSlider {
                        visible: fxItem.hasP4 && !fxItem.p4Toggle && !effectsTabColumn.useJogControl(fxItem.p4Min, fxItem.p4Max, fxItem.p4Suffix, fxItem.p4Centered)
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
