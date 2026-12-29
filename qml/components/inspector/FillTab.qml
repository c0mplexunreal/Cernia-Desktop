import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../../theme"
import ".."

ColumnLayout {
    signal replaceMediaRequested()
    readonly property bool isNonVisual: appController.selectedClipIsAudio || appController.selectedClipIsNull || appController.selectedClipIsCamera
    spacing: Theme.spaceSm

    ColumnLayout {
        visible: !isNonVisual
        Layout.fillWidth: true
        spacing: Theme.spaceSm

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spaceXs

            AppButton {
                visible: !appController.selectedClipIsText && !appController.selectedClipIsShape
                Layout.fillWidth: true
                Layout.preferredHeight: 28
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_video.svg"
                iconSize: 15
                activeTone: appController.selectedClipFillMode === "default" ? "accent" : ""
                tooltipText: "Original"
                onClicked: appController.setSelectedLayerFill(
                    "default",
                    appController.selectedClipTextColor,
                    appController.selectedClipFillColor2,
                    appController.selectedClipFillGradientType,
                    appController.selectedClipFillGradientAngle,
                    true)
            }

            AppButton {
                Layout.fillWidth: true
                Layout.preferredHeight: 28
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_fill_empty.svg"
                iconSize: 15
                activeTone: appController.selectedClipFillMode === "none" ? "accent" : ""
                tooltipText: "Empty"
                onClicked: appController.setSelectedLayerFill(
                    "none",
                    appController.selectedClipTextColor,
                    appController.selectedClipFillColor2,
                    appController.selectedClipFillGradientType,
                    appController.selectedClipFillGradientAngle,
                    true)
            }

            AppButton {
                Layout.fillWidth: true
                Layout.preferredHeight: 28
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_fill_solid.svg"
                iconSize: 15
                activeTone: appController.selectedClipFillMode === "solid" ? "accent" : ""
                tooltipText: "Solid"
                onClicked: appController.setSelectedLayerFill(
                    "solid",
                    appController.selectedClipTextColor,
                    appController.selectedClipFillColor2,
                    appController.selectedClipFillGradientType,
                    appController.selectedClipFillGradientAngle,
                    true)
            }

            AppButton {
                Layout.fillWidth: true
                Layout.preferredHeight: 28
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_fill_gradient.svg"
                iconSize: 15
                activeTone: appController.selectedClipFillMode === "gradient" ? "accent" : ""
                tooltipText: "Gradient"
                onClicked: appController.setSelectedLayerFill(
                    "gradient",
                    appController.selectedClipTextColor,
                    appController.selectedClipFillColor2,
                    appController.selectedClipFillGradientType,
                    appController.selectedClipFillGradientAngle,
                    true)
            }
        }

        ColorPickerPopover {
            visible: appController.selectedClipFillMode === "solid"
            Layout.fillWidth: true
            label: "Fill Color"
            keyframeProp: "textColor"
            colorValue: appController.selectedClipTextColor
            onEditStarted: appController.timelineModel.beginUndoGroup()
            onEditFinished: appController.timelineModel.endUndoGroup()
            onColorEdited: (hexColor, commit) => appController.setSelectedLayerFill(
                appController.selectedClipFillMode,
                hexColor,
                appController.selectedClipFillColor2,
                appController.selectedClipFillGradientType,
                appController.selectedClipFillGradientAngle,
                commit)
        }

        ColorPickerPopover {
            visible: appController.selectedClipFillMode === "gradient"
            Layout.fillWidth: true
            label: "Start Color"
            keyframeProp: "textColor"
            colorValue: appController.selectedClipTextColor
            onEditStarted: appController.timelineModel.beginUndoGroup()
            onEditFinished: appController.timelineModel.endUndoGroup()
            onColorEdited: (hexColor, commit) => appController.setSelectedLayerFill(
                appController.selectedClipFillMode,
                hexColor,
                appController.selectedClipFillColor2,
                appController.selectedClipFillGradientType,
                appController.selectedClipFillGradientAngle,
                commit)
        }

        ColorPickerPopover {
            visible: appController.selectedClipFillMode === "gradient"
            Layout.fillWidth: true
            label: "End Color"
            keyframeProp: "fillColor2"
            colorValue: appController.selectedClipFillColor2
            onEditStarted: appController.timelineModel.beginUndoGroup()
            onEditFinished: appController.timelineModel.endUndoGroup()
            onColorEdited: (hexColor, commit) => appController.setSelectedLayerFill(
                appController.selectedClipFillMode,
                appController.selectedClipTextColor,
                hexColor,
                appController.selectedClipFillGradientType,
                appController.selectedClipFillGradientAngle,
                commit)
        }

        RowLayout {
            visible: appController.selectedClipFillMode === "gradient"
            Layout.fillWidth: true
            spacing: 4

            AppButton {
                Layout.fillWidth: true
                text: "Linear"
                activeTone: appController.selectedClipFillGradientType === "linear" ? "accent" : ""
                onClicked: appController.setSelectedLayerFill(
                    appController.selectedClipFillMode,
                    appController.selectedClipTextColor,
                    appController.selectedClipFillColor2,
                    "linear",
                    appController.selectedClipFillGradientAngle,
                    true)
            }

            AppButton {
                Layout.fillWidth: true
                text: "Radial"
                activeTone: appController.selectedClipFillGradientType === "radial" ? "accent" : ""
                onClicked: appController.setSelectedLayerFill(
                    appController.selectedClipFillMode,
                    appController.selectedClipTextColor,
                    appController.selectedClipFillColor2,
                    "radial",
                    appController.selectedClipFillGradientAngle,
                    true)
            }
        }

        AppSlider {
            visible: appController.selectedClipFillMode === "gradient"
            Layout.fillWidth: true
            label: "Angle"
            keyframeProp: "fillGradientAngle"
            from: 0
            to: 360
            stepSize: 1
            decimals: 0
            suffix: "\u00B0"
            value: appController.selectedClipFillGradientAngle
            defaultValue: 90
            onEditStarted: appController.timelineModel.beginUndoGroup()
            onEditFinished: appController.timelineModel.endUndoGroup()
            onValueEdited: (v, commit) => appController.setSelectedLayerFill(
                appController.selectedClipFillMode,
                appController.selectedClipTextColor,
                appController.selectedClipFillColor2,
                appController.selectedClipFillGradientType,
                v,
                commit)
        }

        AppButton {
            visible: !appController.selectedClipIsText && !appController.selectedClipIsShape
            Layout.fillWidth: true
            iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_fill_media.svg"
            iconSize: 14
            text: "Replace Image / Video..."
            onClicked: replaceMediaRequested()
        }

        ColorPickerPopover {
            visible: appController.selectedClipIsText
            Layout.fillWidth: true
            label: "Background Pill"
            colorValue: appController.selectedClipBgColor
            allowTransparent: true
            onEditStarted: appController.timelineModel.beginUndoGroup()
            onEditFinished: appController.timelineModel.endUndoGroup()
            onColorEdited: (hexColor, commit) => appController.setSelectedClipText(
                appController.selectedClipText,
                appController.selectedClipFontFamily,
                appController.selectedClipFontSize,
                appController.selectedClipFontBold,
                appController.selectedClipTextColor,
                appController.selectedClipOutlineColor,
                appController.selectedClipOutlineWidth,
                hexColor,
                appController.selectedClipTextAlign,
                commit)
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
