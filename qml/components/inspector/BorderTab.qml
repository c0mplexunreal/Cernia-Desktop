import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../../theme"
import ".."

ColumnLayout {
    readonly property bool isNonVisual: appController.selectedClipIsAudio || appController.selectedClipIsNull || appController.selectedClipIsCamera
    spacing: Theme.spaceSm

    ColumnLayout {
        visible: !isNonVisual
        Layout.fillWidth: true
        spacing: Theme.spaceSm

        Text {
            text: "STROKE"
            font.family: Theme.fontSans
            font.pixelSize: Theme.fontSizeXs
            font.weight: Font.DemiBold
            font.letterSpacing: 0.6
            color: Theme.accentText
        }

        AppButton {
            Layout.fillWidth: true
            iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_stroke_square.svg"
            iconSize: 14
            text: appController.selectedClipStrokeEnabled ? "Stroke: ON" : "Stroke: OFF"
            activeTone: appController.selectedClipStrokeEnabled ? "accent" : ""
            onClicked: appController.setSelectedLayerStroke(
                !appController.selectedClipStrokeEnabled,
                appController.selectedClipOutlineColor,
                appController.selectedClipOutlineWidth,
                appController.selectedClipStrokeStyle,
                true)
        }

        ColumnLayout {
            visible: appController.selectedClipStrokeEnabled
            Layout.fillWidth: true
            spacing: Theme.spaceSm

            ColorPickerPopover {
                Layout.fillWidth: true
                label: "Stroke Color"
                keyframeProp: "outlineColor"
                colorValue: appController.selectedClipOutlineColor
                onEditStarted: appController.timelineModel.beginUndoGroup()
                onEditFinished: appController.timelineModel.endUndoGroup()
                onColorEdited: (hexColor, commit) => appController.setSelectedLayerStroke(
                    appController.selectedClipStrokeEnabled,
                    hexColor,
                    appController.selectedClipOutlineWidth,
                    appController.selectedClipStrokeStyle,
                    commit)
            }

            AppSlider {
                Layout.fillWidth: true
                label: "Width"
                keyframeProp: "outlineWidth"
                from: 0
                to: 32
                stepSize: 1
                decimals: 0
                suffix: "px"
                value: appController.selectedClipOutlineWidth
                defaultValue: 4
                onEditStarted: appController.timelineModel.beginUndoGroup()
                onEditFinished: appController.timelineModel.endUndoGroup()
                onValueEdited: (v, commit) => appController.setSelectedLayerStroke(
                    appController.selectedClipStrokeEnabled,
                    appController.selectedClipOutlineColor,
                    Math.round(v),
                    appController.selectedClipStrokeStyle,
                    commit)
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 4

                AppButton {
                    Layout.fillWidth: true
                    iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_stroke_square.svg"
                    iconSize: 14
                    activeTone: appController.selectedClipStrokeStyle === "square" ? "accent" : ""
                    tooltipText: "Square touching edge"
                    onClicked: appController.setSelectedLayerStroke(
                        appController.selectedClipStrokeEnabled,
                        appController.selectedClipOutlineColor,
                        appController.selectedClipOutlineWidth,
                        "square",
                        true)
                }

                AppButton {
                    Layout.fillWidth: true
                    iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_stroke_round.svg"
                    iconSize: 14
                    activeTone: appController.selectedClipStrokeStyle === "round" ? "accent" : ""
                    tooltipText: "Rounded stroke"
                    onClicked: appController.setSelectedLayerStroke(
                        appController.selectedClipStrokeEnabled,
                        appController.selectedClipOutlineColor,
                        appController.selectedClipOutlineWidth,
                        "round",
                        true)
                }

                AppButton {
                    Layout.fillWidth: true
                    iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_stroke_offset.svg"
                    iconSize: 14
                    activeTone: appController.selectedClipStrokeStyle === "offset_square" ? "accent" : ""
                    tooltipText: "Square non-touching offset"
                    onClicked: appController.setSelectedLayerStroke(
                        appController.selectedClipStrokeEnabled,
                        appController.selectedClipOutlineColor,
                        appController.selectedClipOutlineWidth,
                        "offset_square",
                        true)
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: Theme.borderSubtle
        }

        Text {
            text: "BORDER"
            font.family: Theme.fontSans
            font.pixelSize: Theme.fontSizeXs
            font.weight: Font.DemiBold
            font.letterSpacing: 0.6
            color: Theme.accentText
        }

        AppButton {
            Layout.fillWidth: true
            iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_border.svg"
            iconSize: 14
            text: appController.selectedClipBorderEnabled ? "Border: ON" : "Border: OFF"
            activeTone: appController.selectedClipBorderEnabled ? "accent" : ""
            onClicked: appController.setSelectedLayerBorder(
                !appController.selectedClipBorderEnabled,
                appController.selectedClipBorderColor,
                appController.selectedClipBorderWidth,
                appController.selectedClipBorderAlign,
                true)
        }

        ColumnLayout {
            visible: appController.selectedClipBorderEnabled
            Layout.fillWidth: true
            spacing: Theme.spaceSm

            ColorPickerPopover {
                Layout.fillWidth: true
                label: "Border Color"
                keyframeProp: "borderColor"
                colorValue: appController.selectedClipBorderColor
                onEditStarted: appController.timelineModel.beginUndoGroup()
                onEditFinished: appController.timelineModel.endUndoGroup()
                onColorEdited: (hexColor, commit) => appController.setSelectedLayerBorder(
                    appController.selectedClipBorderEnabled,
                    hexColor,
                    appController.selectedClipBorderWidth,
                    appController.selectedClipBorderAlign,
                    commit)
            }

            AppSlider {
                Layout.fillWidth: true
                label: "Width"
                keyframeProp: "borderWidth"
                from: 0
                to: 32
                stepSize: 1
                decimals: 0
                suffix: "px"
                value: appController.selectedClipBorderWidth
                defaultValue: 4
                onEditStarted: appController.timelineModel.beginUndoGroup()
                onEditFinished: appController.timelineModel.endUndoGroup()
                onValueEdited: (v, commit) => appController.setSelectedLayerBorder(
                    appController.selectedClipBorderEnabled,
                    appController.selectedClipBorderColor,
                    Math.round(v),
                    appController.selectedClipBorderAlign,
                    commit)
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 4

                AppButton {
                    Layout.fillWidth: true
                    text: "Inside"
                    activeTone: appController.selectedClipBorderAlign === "inside" ? "accent" : ""
                    onClicked: appController.setSelectedLayerBorder(
                        appController.selectedClipBorderEnabled,
                        appController.selectedClipBorderColor,
                        appController.selectedClipBorderWidth,
                        "inside",
                        true)
                }

                AppButton {
                    Layout.fillWidth: true
                    text: "Center"
                    activeTone: appController.selectedClipBorderAlign === "center" ? "accent" : ""
                    onClicked: appController.setSelectedLayerBorder(
                        appController.selectedClipBorderEnabled,
                        appController.selectedClipBorderColor,
                        appController.selectedClipBorderWidth,
                        "center",
                        true)
                }

                AppButton {
                    Layout.fillWidth: true
                    text: "Outside"
                    activeTone: appController.selectedClipBorderAlign === "outside" ? "accent" : ""
                    onClicked: appController.setSelectedLayerBorder(
                        appController.selectedClipBorderEnabled,
                        appController.selectedClipBorderColor,
                        appController.selectedClipBorderWidth,
                        "outside",
                        true)
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: Theme.borderSubtle
        }

        Text {
            text: "SHADOW"
            font.family: Theme.fontSans
            font.pixelSize: Theme.fontSizeXs
            font.weight: Font.DemiBold
            font.letterSpacing: 0.6
            color: Theme.accentText
        }

        AppButton {
            Layout.fillWidth: true
            iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_shadow.svg"
            iconSize: 14
            text: appController.selectedClipShadowEnabled ? "Shadow: ON" : "Shadow: OFF"
            activeTone: appController.selectedClipShadowEnabled ? "accent" : ""
            onClicked: appController.setSelectedLayerShadow(
                !appController.selectedClipShadowEnabled,
                appController.selectedClipShadowColor,
                appController.selectedClipShadowAlpha,
                appController.selectedClipShadowBlur,
                appController.selectedClipShadowOffsetX,
                appController.selectedClipShadowOffsetY,
                true)
        }

        ColumnLayout {
            visible: appController.selectedClipShadowEnabled
            Layout.fillWidth: true
            spacing: Theme.spaceSm

            ColorPickerPopover {
                Layout.fillWidth: true
                label: "Shadow Color"
                keyframeProp: "shadowColor"
                colorValue: appController.selectedClipShadowColor
                allowTransparent: true
                onEditStarted: appController.timelineModel.beginUndoGroup()
                onEditFinished: appController.timelineModel.endUndoGroup()
                onColorEdited: (hexColor, commit) => appController.setSelectedLayerShadow(
                    appController.selectedClipShadowEnabled,
                    hexColor,
                    appController.selectedClipShadowAlpha,
                    appController.selectedClipShadowBlur,
                    appController.selectedClipShadowOffsetX,
                    appController.selectedClipShadowOffsetY,
                    commit)
            }

            AppSlider {
                Layout.fillWidth: true
                label: "Alpha"
                keyframeProp: "shadowAlpha"
                from: 0
                to: 1
                displayMultiplier: 100
                decimals: 0
                suffix: "%"
                value: appController.selectedClipShadowAlpha
                defaultValue: 0.6
                onEditStarted: appController.timelineModel.beginUndoGroup()
                onEditFinished: appController.timelineModel.endUndoGroup()
                onValueEdited: (v, commit) => appController.setSelectedLayerShadow(
                    appController.selectedClipShadowEnabled,
                    appController.selectedClipShadowColor,
                    v,
                    appController.selectedClipShadowBlur,
                    appController.selectedClipShadowOffsetX,
                    appController.selectedClipShadowOffsetY,
                    commit)
            }

            AppSlider {
                Layout.fillWidth: true
                label: "Blur"
                keyframeProp: "shadowBlur"
                from: 0
                to: 32
                stepSize: 1
                decimals: 0
                suffix: "px"
                value: appController.selectedClipShadowBlur
                defaultValue: 12
                onEditStarted: appController.timelineModel.beginUndoGroup()
                onEditFinished: appController.timelineModel.endUndoGroup()
                onValueEdited: (v, commit) => appController.setSelectedLayerShadow(
                    appController.selectedClipShadowEnabled,
                    appController.selectedClipShadowColor,
                    appController.selectedClipShadowAlpha,
                    Math.round(v),
                    appController.selectedClipShadowOffsetX,
                    appController.selectedClipShadowOffsetY,
                    commit)
            }

            AppSlider {
                Layout.fillWidth: true
                label: "Offset X"
                keyframeProp: "shadowOffsetX"
                from: -80
                to: 80
                centeredZero: true
                decimals: 0
                suffix: "px"
                value: appController.selectedClipShadowOffsetX
                defaultValue: 6
                onEditStarted: appController.timelineModel.beginUndoGroup()
                onEditFinished: appController.timelineModel.endUndoGroup()
                onValueEdited: (v, commit) => appController.setSelectedLayerShadow(
                    appController.selectedClipShadowEnabled,
                    appController.selectedClipShadowColor,
                    appController.selectedClipShadowAlpha,
                    appController.selectedClipShadowBlur,
                    v,
                    appController.selectedClipShadowOffsetY,
                    commit)
            }

            AppSlider {
                Layout.fillWidth: true
                label: "Offset Y"
                keyframeProp: "shadowOffsetY"
                from: -80
                to: 80
                centeredZero: true
                decimals: 0
                suffix: "px"
                value: appController.selectedClipShadowOffsetY
                defaultValue: 6
                onEditStarted: appController.timelineModel.beginUndoGroup()
                onEditFinished: appController.timelineModel.endUndoGroup()
                onValueEdited: (v, commit) => appController.setSelectedLayerShadow(
                    appController.selectedClipShadowEnabled,
                    appController.selectedClipShadowColor,
                    appController.selectedClipShadowAlpha,
                    appController.selectedClipShadowBlur,
                    appController.selectedClipShadowOffsetX,
                    v,
                    commit)
            }
        }
    }

    Text {
        visible: isNonVisual
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        text: "Not applicable to Audio, Null or Camera layers. Use Move & Transform."
        font.family: Theme.fontSans
        font.pixelSize: Theme.fontSizeXs
        color: Theme.textMuted
    }
}
