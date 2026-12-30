import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts
import "../theme"

Popup {
    id: root
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: 560
    modal: true
    padding: Theme.spaceLg
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    property int activeTab: 0

    signal hardwareCheckRequested()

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

    function currentPresetObj() {
        return Theme.presetById(appController.themePreset)
    }

    function roleColorHex(role) {
        const p = currentPresetObj()
        if (role === "canvas") return appController.themeCustomCanvas.length > 0 ? appController.themeCustomCanvas : p.canvas
        if (role === "surface") return appController.themeCustomSurface.length > 0 ? appController.themeCustomSurface : p.surface
        if (role === "accent") return appController.themeCustomAccent.length > 0 ? appController.themeCustomAccent : p.accent
        return appController.themeCustomText.length > 0 ? appController.themeCustomText : p.text
    }

    FolderDialog {
        id: defaultFolderDialog
        title: "Choose Default Projects Folder"
        onAccepted: appController.setDefaultProjectsRoot(selectedFolder)
    }

    FileDialog {
        id: hubWallpaperDialog
        title: "Choose Project Hub Wallpaper"
        nameFilters: ["Images (*.png *.jpg *.jpeg *.webp *.bmp)", "All files (*)"]
        onAccepted: appController.setHubWallpaper(selectedFile)
    }

    FileDialog {
        id: editorWallpaperDialog
        title: "Choose Editor Wallpaper"
        nameFilters: ["Images (*.png *.jpg *.jpeg *.webp *.bmp)", "All files (*)"]
        onAccepted: appController.setEditorWallpaper(selectedFile)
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
            spacing: 8
            Text {
                text: "PREFERENCES"
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontSizeSm
                font.weight: Font.DemiBold
                font.letterSpacing: 0.6
                color: Theme.textPrimary
            }
            Item { Layout.fillWidth: true }
            AppButton {
                implicitHeight: 24
                text: "General"
                variant: "ghost"
                activeTone: root.activeTab === 0 ? "accent" : ""
                onClicked: root.activeTab = 0
            }
            AppButton {
                implicitHeight: 24
                text: "Appearance"
                variant: "ghost"
                activeTone: root.activeTab === 1 ? "accent" : ""
                onClicked: root.activeTab = 1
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

        StackLayout {
            Layout.fillWidth: true
            currentIndex: root.activeTab

            ColumnLayout {
                Layout.fillWidth: true
                spacing: Theme.spaceMd

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spaceSm

                    RowLayout {
                        Layout.fillWidth: true
                        Text {
                            Layout.fillWidth: true
                            text: "HARDWARE & PERFORMANCE"
                            font.family: Theme.fontSans
                            font.pixelSize: 10
                            font.weight: Font.DemiBold
                            font.letterSpacing: 0.6
                            color: Theme.accentText
                        }
                        AppButton {
                            implicitHeight: 24
                            text: "Check Hardware"
                            variant: "secondary"
                            onClicked: {
                                root.close()
                                root.hardwareCheckRequested()
                            }
                        }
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
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: Theme.spaceMd

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spaceSm

                    RowLayout {
                        Layout.fillWidth: true
                        Text {
                            Layout.fillWidth: true
                            text: "THEME PRESETS"
                            font.family: Theme.fontSans
                            font.pixelSize: 10
                            font.weight: Font.DemiBold
                            font.letterSpacing: 0.6
                            color: Theme.accentText
                        }
                        AppButton {
                            implicitHeight: 24
                            text: "Reset"
                            variant: "ghost"
                            onClicked: appController.resetThemeToPreset()
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Repeater {
                            model: Theme.presets
                            Rectangle {
                                required property var modelData
                                readonly property bool isSel: appController.themePreset === modelData.id
                                Layout.fillWidth: true
                                implicitHeight: 54
                                radius: Theme.radiusSm
                                color: modelData.canvas
                                border.width: isSel ? 2 : 1
                                border.color: isSel ? Theme.accent : Theme.borderSubtle

                                Rectangle {
                                    anchors.top: parent.top
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.margins: 6
                                    height: 18
                                    radius: 3
                                    color: modelData.surface
                                    Rectangle {
                                        anchors.right: parent.right
                                        anchors.verticalCenter: parent.verticalCenter
                                        anchors.rightMargin: 5
                                        width: 12
                                        height: 6
                                        radius: 3
                                        color: modelData.accent
                                    }
                                }
                                Text {
                                    anchors.bottom: parent.bottom
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    anchors.bottomMargin: 6
                                    text: modelData.name
                                    font.family: Theme.fontSans
                                    font.pixelSize: 10
                                    font.weight: isSel ? Font.DemiBold : Font.Medium
                                    color: modelData.text
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: appController.setThemePreset(modelData.id)
                                }
                            }
                        }
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spaceSm
                    Text {
                        text: "CUSTOM COLORS"
                        font.family: Theme.fontSans
                        font.pixelSize: 10
                        font.weight: Font.DemiBold
                        font.letterSpacing: 0.6
                        color: Theme.accentText
                    }
                    GridLayout {
                        Layout.fillWidth: true
                        columns: 2
                        columnSpacing: 12
                        rowSpacing: 6
                        Repeater {
                            model: [
                                { role: "canvas", label: "Canvas" },
                                { role: "surface", label: "Surface" },
                                { role: "accent", label: "Accent" },
                                { role: "text", label: "Text" }
                            ]
                            ColorPickerPopover {
                                required property var modelData
                                Layout.fillWidth: true
                                label: modelData.label
                                colorValue: root.roleColorHex(modelData.role)
                                onColorEdited: (hexCol, commit) => appController.setThemeCustomColor(modelData.role, hexCol)
                            }
                        }
                    }
                }

                Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.borderSubtle }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Theme.spaceSm
                    Text {
                        text: "CUSTOM WALLPAPERS"
                        font.family: Theme.fontSans
                        font.pixelSize: 10
                        font.weight: Font.DemiBold
                        font.letterSpacing: 0.6
                        color: Theme.accentText
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        Text {
                            Layout.preferredWidth: 88
                            text: "Project Hub"
                            font.family: Theme.fontSans
                            font.pixelSize: Theme.fontSizeXs
                            color: Theme.textSecondary
                        }
                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: 26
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
                                text: appController.hubWallpaperPath.length > 0 ? appController.hubWallpaperPath : "None"
                                font.family: Theme.fontMono
                                font.pixelSize: 10
                                color: Theme.textMuted
                            }
                        }
                        AppButton { implicitHeight: 26; text: "Choose..."; variant: "secondary"; onClicked: hubWallpaperDialog.open() }
                        AppButton { implicitHeight: 26; text: "Clear"; variant: "ghost"; enabled: appController.hubWallpaperPath.length > 0; onClicked: appController.clearHubWallpaper() }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        Text {
                            Layout.preferredWidth: 88
                            text: "Editor"
                            font.family: Theme.fontSans
                            font.pixelSize: Theme.fontSizeXs
                            color: Theme.textSecondary
                        }
                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: 26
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
                                text: appController.editorWallpaperPath.length > 0 ? appController.editorWallpaperPath : "None"
                                font.family: Theme.fontMono
                                font.pixelSize: 10
                                color: Theme.textMuted
                            }
                        }
                        AppButton { implicitHeight: 26; text: "Choose..."; variant: "secondary"; onClicked: editorWallpaperDialog.open() }
                        AppButton { implicitHeight: 26; text: "Clear"; variant: "ghost"; enabled: appController.editorWallpaperPath.length > 0; onClicked: appController.clearEditorWallpaper() }
                    }

                    AppSlider {
                        Layout.fillWidth: true
                        label: "Opacity"
                        from: 0.05
                        to: 0.65
                        stepSize: 0.01
                        defaultValue: 0.24
                        value: appController.wallpaperOpacity
                        displayMultiplier: 100
                        decimals: 0
                        suffix: "%"
                        onValueEdited: (v, commit) => appController.setWallpaperParams(v, appController.wallpaperBlur, appController.wallpaperDim)
                    }
                    AppSlider {
                        Layout.fillWidth: true
                        label: "Blur"
                        from: 0
                        to: 32
                        stepSize: 1
                        defaultValue: 6
                        value: appController.wallpaperBlur
                        decimals: 0
                        suffix: "px"
                        onValueEdited: (v, commit) => appController.setWallpaperParams(appController.wallpaperOpacity, v, appController.wallpaperDim)
                    }
                    AppSlider {
                        Layout.fillWidth: true
                        label: "Dim Scrim"
                        from: 0.15
                        to: 0.88
                        stepSize: 0.01
                        defaultValue: 0.55
                        value: appController.wallpaperDim
                        displayMultiplier: 100
                        decimals: 0
                        suffix: "%"
                        onValueEdited: (v, commit) => appController.setWallpaperParams(appController.wallpaperOpacity, appController.wallpaperBlur, v)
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
