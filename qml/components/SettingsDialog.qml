import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts
import "../theme"

Popup {
    id: root
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: 510
    modal: true
    padding: Theme.spaceLg
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    enter: Transition {
        ParallelAnimation {
            NumberAnimation { property: "opacity"; from: 0.0; to: 1.0; duration: Theme.animPopup; easing.type: Theme.animEase }
            NumberAnimation { property: "scale"; from: 0.96; to: 1.0; duration: Theme.animPopup; easing.type: Theme.animEase }
        }
    }
    exit: Transition {
        ParallelAnimation {
            NumberAnimation { property: "opacity"; from: 1.0; to: 0.0; duration: Theme.animNormal; easing.type: Theme.animEaseIn }
            NumberAnimation { property: "scale"; from: 1.0; to: 0.97; duration: Theme.animNormal; easing.type: Theme.animEaseIn }
        }
    }

    FolderDialog {
        id: defaultFolderDialog
        title: "Choose Default Projects Folder"
        onAccepted: appController.setDefaultProjectsRoot(selectedFolder)
    }

    background: Rectangle {
        color: Theme.bgPopover
        radius: Theme.radiusLg
        border.width: 1
        border.color: Theme.borderStrong
    }

    contentItem: ColumnLayout {
        spacing: Theme.spaceMd

        RowLayout {
            Layout.fillWidth: true
            Text {
                Layout.fillWidth: true
                text: "PREFERENCES"
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontSizeSm
                font.weight: Font.DemiBold
                font.letterSpacing: 0.6
                color: Theme.textPrimary
            }
            AppButton {
                implicitWidth: 26
                implicitHeight: 26
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_close.svg"
                iconSize: 12
                variant: "ghost"
                onClicked: root.close()
            }
        }

        // Section 1: Hardware & Performance
        ColumnLayout {
            Layout.fillWidth: true
            spacing: Theme.spaceSm

            Text {
                text: "HARDWARE & PERFORMANCE"
                font.family: Theme.fontSans
                font.pixelSize: 10
                font.weight: Font.DemiBold
                font.letterSpacing: 0.6
                color: Theme.accentText
            }

            RowLayout {
                Layout.fillWidth: true
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 1
                    Text {
                        Layout.fillWidth: true
                        text: "D3D11VA Hardware Video Decoding"
                        font.family: Theme.fontSans
                        font.pixelSize: Theme.fontSizeXs
                        font.weight: Font.Medium
                        color: Theme.textPrimary
                    }
                    Text {
                        Layout.fillWidth: true
                        text: "Active: " + appController.decoderBackend + " | Encoder: " + appController.encoderBackend
                        font.family: Theme.fontMono
                        font.pixelSize: 10
                        color: Theme.textMuted
                    }
                }

                AppButton {
                    implicitWidth: 64
                    implicitHeight: 26
                    text: appController.hwDecodeEnabled ? "On" : "Off"
                    variant: "secondary"
                    activeTone: appController.hwDecodeEnabled ? "accent" : ""
                    onClicked: appController.setHwDecodeEnabled(!appController.hwDecodeEnabled)
                }
            }

            RowLayout {
                Layout.fillWidth: true
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 1
                    Text {
                        Layout.fillWidth: true
                        text: "D3D11 HLSL GPU Effects"
                        font.family: Theme.fontSans
                        font.pixelSize: Theme.fontSizeXs
                        font.weight: Font.Medium
                        color: Theme.textPrimary
                    }
                    Text {
                        Layout.fillWidth: true
                        text: "Active: " + appController.fxBackendName
                        font.family: Theme.fontMono
                        font.pixelSize: 10
                        color: Theme.textMuted
                    }
                }

                AppButton {
                    implicitWidth: 64
                    implicitHeight: 26
                    text: appController.gpuEffectsEnabled ? "On" : "Off"
                    variant: "secondary"
                    activeTone: appController.gpuEffectsEnabled ? "accent" : ""
                    onClicked: appController.setGpuEffectsEnabled(!appController.gpuEffectsEnabled)
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Text {
                    Layout.fillWidth: true
                    text: "Preview Proxy Quality"
                    font.family: Theme.fontSans
                    font.pixelSize: Theme.fontSizeXs
                    color: Theme.textSecondary
                }
                Repeater {
                    model: [
                        { id: "full", label: "Full" },
                        { id: "half", label: "1/2" },
                        { id: "quarter", label: "1/4" }
                    ]
                    AppButton {
                        required property var modelData
                        implicitWidth: 48
                        implicitHeight: 24
                        text: modelData.label
                        variant: "secondary"
                        activeTone: appController.previewQuality === modelData.id ? "accent" : ""
                        onClicked: appController.setPreviewQuality(modelData.id)
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Text {
                    Layout.fillWidth: true
                    text: appController.cacheStatusText.length > 0 ? appController.cacheStatusText : "Clear decoded frame & filmstrip cache"
                    elide: Text.ElideRight
                    font.family: Theme.fontSans
                    font.pixelSize: Theme.fontSizeXs
                    color: Theme.textMuted
                }
                AppButton {
                    implicitHeight: 26
                    text: "Clear Cache"
                    variant: "secondary"
                    onClicked: appController.clearRenderCache()
                }
            }
        }

        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.borderSubtle }

        // Section 2: Projects & Auto-Save
        ColumnLayout {
            Layout.fillWidth: true
            spacing: Theme.spaceSm

            Text {
                text: "PROJECTS & AUTO-SAVE"
                font.family: Theme.fontSans
                font.pixelSize: 10
                font.weight: Font.DemiBold
                font.letterSpacing: 0.6
                color: Theme.accentText
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 28
                    radius: Theme.radiusSm
                    color: Theme.bgRecessed
                    border.width: 1
                    border.color: Theme.borderSubtle
                    Text {
                        anchors.fill: parent
                        anchors.leftMargin: 8
                        anchors.rightMargin: 8
                        verticalAlignment: Text.AlignVCenter
                        elide: Text.ElideMiddle
                        text: appController.defaultProjectsRoot
                        font.family: Theme.fontMono
                        font.pixelSize: 10
                        color: Theme.textSecondary
                    }
                }
                AppButton {
                    implicitHeight: 28
                    text: "Browse..."
                    variant: "secondary"
                    onClicked: defaultFolderDialog.open()
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Text {
                    Layout.fillWidth: true
                    text: "Auto-Save Project"
                    font.family: Theme.fontSans
                    font.pixelSize: Theme.fontSizeXs
                    color: Theme.textSecondary
                }
                AppButton {
                    implicitWidth: 46
                    implicitHeight: 24
                    leftPadding: 6
                    rightPadding: 6
                    text: appController.autoSaveEnabled ? "On" : "Off"
                    variant: "secondary"
                    activeTone: appController.autoSaveEnabled ? "accent" : ""
                    onClicked: appController.setAutoSaveEnabled(!appController.autoSaveEnabled)
                }
                Repeater {
                    model: [5, 15, 30, 60]
                    AppButton {
                        required property int modelData
                        enabled: appController.autoSaveEnabled
                        implicitWidth: 44
                        implicitHeight: 24
                        leftPadding: 6
                        rightPadding: 6
                        text: modelData + "s"
                        variant: "secondary"
                        activeTone: appController.autoSaveEnabled && appController.autoSaveIntervalSec === modelData ? "accent" : ""
                        onClicked: appController.setAutoSaveIntervalSec(modelData)
                    }
                }
            }
        }

        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.borderSubtle }

        // Section 3: Updates & About
        ColumnLayout {
            Layout.fillWidth: true
            spacing: Theme.spaceSm

            Text {
                text: "UPDATES & ABOUT"
                font.family: Theme.fontSans
                font.pixelSize: 10
                font.weight: Font.DemiBold
                font.letterSpacing: 0.6
                color: Theme.accentText
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 1
                    Text {
                        Layout.fillWidth: true
                        text: "Cernia Desktop v" + appController.appVersion
                        font.family: Theme.fontSans
                        font.pixelSize: Theme.fontSizeXs
                        font.weight: Font.DemiBold
                        color: Theme.textPrimary
                    }
                    Text {
                        Layout.fillWidth: true
                        text: appController.updateStatusText.length > 0
                            ? appController.updateStatusText
                            : "Auto-check GitHub Releases on startup"
                        font.family: Theme.fontSans
                        font.pixelSize: 10
                        color: appController.updateAvailable ? Theme.okText : Theme.textMuted
                    }
                }

                AppButton {
                    implicitHeight: 26
                    text: appController.autoCheckUpdates ? "Auto: On" : "Auto: Off"
                    variant: "ghost"
                    activeTone: appController.autoCheckUpdates ? "accent" : ""
                    onClicked: appController.setAutoCheckUpdates(!appController.autoCheckUpdates)
                }

                AppButton {
                    implicitHeight: 26
                    enabled: appController.updateCheckState !== "checking"
                    text: appController.updateAvailable ? "Download" : "Check Now"
                    variant: appController.updateAvailable ? "primary" : "secondary"
                    onClicked: {
                        if (appController.updateAvailable) appController.openLatestReleasePage()
                        else appController.checkForUpdates(true)
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 2
            Item { Layout.fillWidth: true }
            AppButton {
                implicitHeight: 28
                text: "Close"
                variant: "primary"
                onClicked: root.close()
            }
        }
    }
}
