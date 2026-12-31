import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../../theme"
import ".."

ColumnLayout {
    id: moveTab
    property int transformSubTab: 0
    readonly property bool isAudio: appController.selectedClipIsAudio
    spacing: Theme.spaceSm

    Text {
        visible: moveTab.isAudio
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        text: "Not applicable to Audio layers."
        font.family: Theme.fontSans
        font.pixelSize: Theme.fontSizeXs
        color: Theme.textMuted
    }

    RowLayout {
        visible: !moveTab.isAudio
        Layout.fillWidth: true
        spacing: Theme.spaceXs

        Repeater {
            model: [
                { label: "Position", icon: "qrc:/qt/qml/Cernia/resources/icons/ic_move.svg" },
                { label: "Rotation", icon: "qrc:/qt/qml/Cernia/resources/icons/ic_rotate.svg" },
                { label: "Scale", icon: "qrc:/qt/qml/Cernia/resources/icons/ic_scale.svg" },
                { label: "Pivot", icon: "qrc:/qt/qml/Cernia/resources/icons/ic_pivot.svg" },
                { label: "Skew", icon: "qrc:/qt/qml/Cernia/resources/icons/ic_skew.svg" }
            ]

            AppButton {
                required property int index
                required property var modelData
                Layout.fillWidth: true
                Layout.preferredHeight: 28
                iconSource: modelData.icon
                iconSize: 14
                tooltipText: modelData.label
                activeTone: moveTab.transformSubTab === index ? "accent" : ""
                onClicked: moveTab.transformSubTab = index
            }
        }
    }

    ColumnLayout {
        visible: !moveTab.isAudio && moveTab.transformSubTab === 0
        Layout.fillWidth: true
        spacing: Theme.spaceSm

        JogRuler {
            Layout.fillWidth: true
            label: "Pos X"
            keyframeProp: "offsetX"
            minValue: -1000000
            maxValue: 1000000
            unitPerPx: 4.0
            snapStep: 10
            value: appController.selectedClipOffsetX
            defaultValue: 0
            onEditStarted: appController.timelineModel.beginUndoGroup()
            onEditFinished: appController.timelineModel.endUndoGroup()
            onValueEdited: (v, commit) => appController.setSelectedLayerTransform(
                appController.selectedClipScale,
                appController.selectedClipScaleY,
                appController.selectedClipScaleLinked,
                v,
                appController.selectedClipOffsetY,
                appController.selectedClipRotationDeg,
                appController.selectedClipPivotX,
                appController.selectedClipPivotY,
                appController.selectedClipOpacity,
                appController.selectedClipBlendMode,
                commit)
        }

        JogRuler {
            Layout.fillWidth: true
            label: "Pos Y"
            keyframeProp: "offsetY"
            minValue: -1000000
            maxValue: 1000000
            unitPerPx: 4.0
            snapStep: 10
            value: appController.selectedClipOffsetY
            defaultValue: 0
            onEditStarted: appController.timelineModel.beginUndoGroup()
            onEditFinished: appController.timelineModel.endUndoGroup()
            onValueEdited: (v, commit) => appController.setSelectedLayerTransform(
                appController.selectedClipScale,
                appController.selectedClipScaleY,
                appController.selectedClipScaleLinked,
                appController.selectedClipOffsetX,
                v,
                appController.selectedClipRotationDeg,
                appController.selectedClipPivotX,
                appController.selectedClipPivotY,
                appController.selectedClipOpacity,
                appController.selectedClipBlendMode,
                commit)
        }

        JogRuler {
            Layout.fillWidth: true
            label: "Pos Z"
            keyframeProp: "offsetZ"
            minValue: -1000000
            maxValue: 999
            unitPerPx: 5.0
            snapStep: 50
            value: appController.selectedClipOffsetZ
            defaultValue: 0
            onEditStarted: appController.timelineModel.beginUndoGroup()
            onEditFinished: appController.timelineModel.endUndoGroup()
            onValueEdited: (v, commit) => appController.setSelectedLayerExtraTransform(
                v,
                appController.selectedClipSkewX,
                appController.selectedClipSkewY,
                commit)
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spaceXs

            AppButton {
                Layout.fillWidth: true
                Layout.preferredHeight: 28
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_flip_h.svg"
                iconSize: 14
                tooltipText: "Flip Horizontal"
                activeTone: appController.selectedClipFlipH ? "accent" : ""
                onClicked: appController.flipLayer(
                    appController.timelineModel.selectedClipId,
                    true)
            }

            AppButton {
                Layout.fillWidth: true
                Layout.preferredHeight: 28
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_flip_v.svg"
                iconSize: 14
                tooltipText: "Flip Vertical"
                activeTone: appController.selectedClipFlipV ? "accent" : ""
                onClicked: appController.flipLayer(
                    appController.timelineModel.selectedClipId,
                    false)
            }

            AppButton {
                Layout.fillWidth: true
                Layout.preferredHeight: 28
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_fit.svg"
                iconSize: 14
                tooltipText: "Fill Canvas"
                onClicked: appController.fillLayerToCanvas(
                    appController.timelineModel.selectedClipId,
                    false)
            }

            AppButton {
                Layout.fillWidth: true
                Layout.preferredHeight: 28
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_expand.svg"
                iconSize: 14
                tooltipText: "Stretch to Canvas"
                onClicked: appController.fillLayerToCanvas(
                    appController.timelineModel.selectedClipId,
                    true)
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spaceXs

            AppButton {
                Layout.fillWidth: true
                Layout.preferredHeight: 26
                text: "Center X"
                variant: "secondary"
                enabled: Math.abs(appController.selectedClipOffsetX) > 0.1
                onClicked: appController.setSelectedLayerTransform(
                    appController.selectedClipScale,
                    appController.selectedClipScaleY,
                    appController.selectedClipScaleLinked,
                    0,
                    appController.selectedClipOffsetY,
                    appController.selectedClipRotationDeg,
                    appController.selectedClipPivotX,
                    appController.selectedClipPivotY,
                    appController.selectedClipOpacity,
                    appController.selectedClipBlendMode,
                    true)
            }

            AppButton {
                Layout.fillWidth: true
                Layout.preferredHeight: 26
                text: "Center Y"
                variant: "secondary"
                enabled: Math.abs(appController.selectedClipOffsetY) > 0.1
                onClicked: appController.setSelectedLayerTransform(
                    appController.selectedClipScale,
                    appController.selectedClipScaleY,
                    appController.selectedClipScaleLinked,
                    appController.selectedClipOffsetX,
                    0,
                    appController.selectedClipRotationDeg,
                    appController.selectedClipPivotX,
                    appController.selectedClipPivotY,
                    appController.selectedClipOpacity,
                    appController.selectedClipBlendMode,
                    true)
            }

            AppButton {
                Layout.fillWidth: true
                Layout.preferredHeight: 26
                text: "Center"
                variant: "secondary"
                enabled: Math.abs(appController.selectedClipOffsetX) > 0.1 || Math.abs(appController.selectedClipOffsetY) > 0.1
                onClicked: appController.setSelectedLayerTransform(
                    appController.selectedClipScale,
                    appController.selectedClipScaleY,
                    appController.selectedClipScaleLinked,
                    0,
                    0,
                    appController.selectedClipRotationDeg,
                    appController.selectedClipPivotX,
                    appController.selectedClipPivotY,
                    appController.selectedClipOpacity,
                    appController.selectedClipBlendMode,
                    true)
            }
        }
    }

    ColumnLayout {
        visible: !moveTab.isAudio && moveTab.transformSubTab === 1
        Layout.fillWidth: true
        spacing: Theme.spaceSm

        RotationDial {
            Layout.fillWidth: true
            value: appController.selectedClipRotationDeg
            keyframeProp: "rotationDeg"
            onEditStarted: appController.timelineModel.beginUndoGroup()
            onEditFinished: appController.timelineModel.endUndoGroup()
            onValueEdited: (v, commit) => appController.setSelectedLayerTransform(
                appController.selectedClipScale,
                appController.selectedClipScaleY,
                appController.selectedClipScaleLinked,
                appController.selectedClipOffsetX,
                appController.selectedClipOffsetY,
                v,
                appController.selectedClipPivotX,
                appController.selectedClipPivotY,
                appController.selectedClipOpacity,
                appController.selectedClipBlendMode,
                commit)
        }
    }

    ColumnLayout {
        visible: !moveTab.isAudio && moveTab.transformSubTab === 2
        Layout.fillWidth: true
        spacing: Theme.spaceSm

        AppButton {
            Layout.fillWidth: true
            text: appController.selectedClipScaleLinked ? "Link Ratio: ON" : "Link Ratio: OFF"
            activeTone: appController.selectedClipScaleLinked ? "accent" : ""
            onClicked: appController.setSelectedLayerTransform(
                appController.selectedClipScale,
                appController.selectedClipScaleY,
                !appController.selectedClipScaleLinked,
                appController.selectedClipOffsetX,
                appController.selectedClipOffsetY,
                appController.selectedClipRotationDeg,
                appController.selectedClipPivotX,
                appController.selectedClipPivotY,
                appController.selectedClipOpacity,
                appController.selectedClipBlendMode,
                true)
        }

        JogRuler {
            Layout.fillWidth: true
            label: "Scale X"
            keyframeProp: "scaleX"
            minValue: 0.0001
            maxValue: 1000.0
            unitPerPx: 0.01
            snapStep: 0.05
            displayMultiplier: 100
            decimals: 0
            suffix: "%"
            value: appController.selectedClipScale
            defaultValue: 1.0
            onEditStarted: appController.timelineModel.beginUndoGroup()
            onEditFinished: appController.timelineModel.endUndoGroup()
            onValueEdited: (v, commit) => appController.setSelectedLayerTransform(
                v,
                appController.selectedClipScaleLinked ? v : appController.selectedClipScaleY,
                appController.selectedClipScaleLinked,
                appController.selectedClipOffsetX,
                appController.selectedClipOffsetY,
                appController.selectedClipRotationDeg,
                appController.selectedClipPivotX,
                appController.selectedClipPivotY,
                appController.selectedClipOpacity,
                appController.selectedClipBlendMode,
                commit)
        }

        JogRuler {
            Layout.fillWidth: true
            label: "Scale Y"
            keyframeProp: "scaleY"
            minValue: 0.0001
            maxValue: 1000.0
            unitPerPx: 0.01
            snapStep: 0.05
            displayMultiplier: 100
            decimals: 0
            suffix: "%"
            value: appController.selectedClipScaleY
            defaultValue: 1.0
            onEditStarted: appController.timelineModel.beginUndoGroup()
            onEditFinished: appController.timelineModel.endUndoGroup()
            onValueEdited: (v, commit) => appController.setSelectedLayerTransform(
                appController.selectedClipScaleLinked ? v : appController.selectedClipScale,
                v,
                appController.selectedClipScaleLinked,
                appController.selectedClipOffsetX,
                appController.selectedClipOffsetY,
                appController.selectedClipRotationDeg,
                appController.selectedClipPivotX,
                appController.selectedClipPivotY,
                appController.selectedClipOpacity,
                appController.selectedClipBlendMode,
                commit)
        }
    }

    ColumnLayout {
        visible: !moveTab.isAudio && moveTab.transformSubTab === 3
        Layout.fillWidth: true
        spacing: Theme.spaceSm

        JogRuler {
            Layout.fillWidth: true
            label: "Pivot X"
            keyframeProp: "pivotX"
            minValue: -1000000
            maxValue: 1000000
            unitPerPx: 3.0
            snapStep: 10
            value: appController.selectedClipPivotX
            defaultValue: 0
            onEditStarted: appController.timelineModel.beginUndoGroup()
            onEditFinished: appController.timelineModel.endUndoGroup()
            onValueEdited: (v, commit) => appController.setSelectedLayerTransform(
                appController.selectedClipScale,
                appController.selectedClipScaleY,
                appController.selectedClipScaleLinked,
                appController.selectedClipOffsetX,
                appController.selectedClipOffsetY,
                appController.selectedClipRotationDeg,
                v,
                appController.selectedClipPivotY,
                appController.selectedClipOpacity,
                appController.selectedClipBlendMode,
                commit)
        }

        JogRuler {
            Layout.fillWidth: true
            label: "Pivot Y"
            keyframeProp: "pivotY"
            minValue: -1000000
            maxValue: 1000000
            unitPerPx: 3.0
            snapStep: 10
            value: appController.selectedClipPivotY
            defaultValue: 0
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
                v,
                appController.selectedClipOpacity,
                appController.selectedClipBlendMode,
                commit)
        }

        AppButton {
            Layout.fillWidth: true
            text: "Center Pivot"
            onClicked: appController.setSelectedLayerTransform(
                appController.selectedClipScale,
                appController.selectedClipScaleY,
                appController.selectedClipScaleLinked,
                appController.selectedClipOffsetX,
                appController.selectedClipOffsetY,
                appController.selectedClipRotationDeg,
                0,
                0,
                appController.selectedClipOpacity,
                appController.selectedClipBlendMode,
                true)
        }
    }

    ColumnLayout {
        visible: !moveTab.isAudio && moveTab.transformSubTab === 4
        Layout.fillWidth: true
        spacing: Theme.spaceSm

        JogRuler {
            Layout.fillWidth: true
            label: "Skew X"
            keyframeProp: "skewX"
            minValue: -89.9
            maxValue: 89.9
            unitPerPx: 0.35
            snapStep: 5
            decimals: 1
            suffix: "\u00B0"
            value: appController.selectedClipSkewX
            defaultValue: 0
            onEditStarted: appController.timelineModel.beginUndoGroup()
            onEditFinished: appController.timelineModel.endUndoGroup()
            onValueEdited: (v, commit) => appController.setSelectedLayerExtraTransform(
                appController.selectedClipOffsetZ,
                v,
                appController.selectedClipSkewY,
                commit)
        }

        JogRuler {
            Layout.fillWidth: true
            label: "Skew Y"
            keyframeProp: "skewY"
            minValue: -89.9
            maxValue: 89.9
            unitPerPx: 0.35
            snapStep: 5
            decimals: 1
            suffix: "\u00B0"
            value: appController.selectedClipSkewY
            defaultValue: 0
            onEditStarted: appController.timelineModel.beginUndoGroup()
            onEditFinished: appController.timelineModel.endUndoGroup()
            onValueEdited: (v, commit) => appController.setSelectedLayerExtraTransform(
                appController.selectedClipOffsetZ,
                appController.selectedClipSkewX,
                v,
                commit)
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spaceXs

            AppButton {
                Layout.fillWidth: true
                Layout.preferredHeight: 28
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_flip_h.svg"
                iconSize: 14
                tooltipText: "Flip Horizontal"
                activeTone: appController.selectedClipFlipH ? "accent" : ""
                onClicked: appController.flipLayer(
                    appController.timelineModel.selectedClipId,
                    true)
            }

            AppButton {
                Layout.fillWidth: true
                Layout.preferredHeight: 28
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_flip_v.svg"
                iconSize: 14
                tooltipText: "Flip Vertical"
                activeTone: appController.selectedClipFlipV ? "accent" : ""
                onClicked: appController.flipLayer(
                    appController.timelineModel.selectedClipId,
                    false)
            }
        }
    }

    Rectangle {
        visible: !appController.selectedClipIsAudio
        Layout.fillWidth: true
        Layout.preferredHeight: 1
        Layout.topMargin: Theme.spaceXs
        color: Theme.borderSubtle
    }

    ColumnLayout {
        visible: !appController.selectedClipIsAudio
        Layout.fillWidth: true
        spacing: Theme.spaceXs

        RowLayout {
            Layout.fillWidth: true
            spacing: 4

            Image {
                Layout.preferredWidth: 12
                Layout.preferredHeight: 12
                source: "qrc:/qt/qml/Cernia/resources/icons/ic_link.svg"
                sourceSize.width: 24
                sourceSize.height: 24
            }

            Text {
                text: "PARENTING"
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontSizeXs
                font.weight: Font.DemiBold
                font.letterSpacing: 0.6
                color: Theme.accentText
            }
        }

        ComboBox {
            id: parentCombo
            Layout.fillWidth: true
            implicitHeight: 26
            model: [{ id: -1, name: "None (Unparented)" }].concat(appController.parentCandidateLayers)
            textRole: "name"
            valueRole: "id"

            Binding {
                target: parentCombo
                property: "currentIndex"
                value: {
                    const items = [{ id: -1, name: "None (Unparented)" }].concat(appController.parentCandidateLayers)
                    const parentId = appController.selectedClipParentId
                    for (let i = 0; i < items.length; ++i) {
                        if (items[i].id === parentId) return i
                    }
                    return 0
                }
                when: !parentCombo.popup.visible
            }

            onActivated: (index) => appController.setSelectedLayerParent(parentCombo.model[index].id)

            background: Rectangle {
                color: Theme.bgRecessed
                radius: Theme.radiusXs
                border.width: 1
                border.color: parentCombo.popup.visible ? Theme.accent : Theme.borderSubtle
            }

            contentItem: Text {
                leftPadding: 6
                text: parentCombo.displayText
                color: Theme.textPrimary
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontSizeSm
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
            }

            indicator: Image {
                x: parentCombo.width - width - 7
                y: (parentCombo.height - height) / 2
                width: 12
                height: 12
                source: "qrc:/qt/qml/Cernia/resources/icons/ic_chevron_down.svg"
                sourceSize.width: 24
                sourceSize.height: 24
                opacity: 0.7
            }
        }
    }
}
