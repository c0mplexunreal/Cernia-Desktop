import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../theme"

Popup {
    id: root
    parent: Overlay.overlay
    modal: true
    focus: true
    dim: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    x: parent ? Math.round((parent.width - width) * 0.5) : 0
    y: parent ? Math.round((parent.height - height) * 0.5) : 0
    width: Math.min(420, parent ? parent.width - 48 : 420)
    implicitHeight: Math.min(540, contentCol.implicitHeight + 28)
    padding: 14

    background: Rectangle {
        color: Theme.bgPopover
        radius: Theme.radiusLg
        border.width: 1
        border.color: Theme.borderStrong
    }

    Overlay.modal: Rectangle {
        color: Qt.rgba(0, 0, 0, 0.45)
    }

    ColumnLayout {
        id: contentCol
        anchors.fill: parent
        spacing: Theme.spaceSm

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Image {
                Layout.preferredWidth: 16
                Layout.preferredHeight: 16
                source: "qrc:/qt/qml/Cernia/resources/icons/ic_info.svg"
                sourceSize.width: 32
                sourceSize.height: 32
            }

            Text {
                Layout.fillWidth: true
                text: "Layer & Media Info"
                font.family: Theme.fontDisplay
                font.pixelSize: Theme.fontSizeMd
                font.weight: Font.DemiBold
                color: Theme.textPrimary
            }

            AppButton {
                implicitWidth: 26
                implicitHeight: 26
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_close.svg"
                iconSize: 12
                variant: "ghost"
                tooltipText: "Close"
                onClicked: root.close()
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: Theme.borderSubtle
        }

        Text {
            text: "MEDIA METADATA"
            font.family: Theme.fontSans
            font.pixelSize: Theme.fontSizeXs
            font.weight: Font.DemiBold
            font.letterSpacing: 0.5
            color: Theme.accentText
        }

        InfoRow { Layout.fillWidth: true; label: "File"; value: appController.hasMedia ? appController.fileName : "-"; monospace: false; singleLineElideMiddle: true }
        InfoRow { Layout.fillWidth: true; label: "Container"; value: appController.containerFormat; monospace: false; tooltipText: appController.containerDetail }
        InfoRow { Layout.fillWidth: true; label: "Resolution"; value: appController.resolutionText }
        InfoRow { Layout.fillWidth: true; label: "Frame Rate"; value: appController.fpsText }
        InfoRow { Layout.fillWidth: true; label: "Duration"; value: appController.hasMedia ? appController.durationText : "-" }
        InfoRow { Layout.fillWidth: true; label: "Video Codec"; value: appController.videoCodecText }
        InfoRow { Layout.fillWidth: true; label: "Audio Codec"; value: appController.audioCodecText }
        InfoRow { Layout.fillWidth: true; label: "Bitrate"; value: appController.bitrateText }
        InfoRow { Layout.fillWidth: true; label: "File Size"; value: appController.fileSizeText }

        ColumnLayout {
            visible: appController.timelineModel.selectedClipId >= 0
            Layout.fillWidth: true
            spacing: Theme.spaceSm

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                Layout.topMargin: 2
                color: Theme.borderSubtle
            }

            Text {
                text: "SELECTED CLIP"
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontSizeXs
                font.weight: Font.DemiBold
                font.letterSpacing: 0.5
                color: Theme.accentText
            }

            InfoRow { Layout.fillWidth: true; label: "Clip"; value: appController.selectedClipName; monospace: false; singleLineElideMiddle: true }
            InfoRow { Layout.fillWidth: true; label: "Layer"; value: appController.selectedClipLayerNumber > 0 ? ("#" + appController.selectedClipLayerNumber) : "-" }
            InfoRow { Layout.fillWidth: true; label: "Type"; value: appController.selectedClipTypeName; monospace: false }
            InfoRow { Layout.fillWidth: true; label: "Start"; value: appController.selectedClipStartText }
            InfoRow { Layout.fillWidth: true; label: "Duration"; value: appController.selectedClipDurationText }
        }
    }
}
