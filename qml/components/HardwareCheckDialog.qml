import QtQuick
import QtQuick.Controls.Basic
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

    readonly property var rep: appController.hardwareReport || ({})
    readonly property bool running: appController.hardwareCheckRunning

    readonly property string tierName: rep.tier || "Balanced"
    readonly property color tierColor: {
        if (tierName === "Ultra" || tierName === "High") return Theme.okText
        if (tierName === "Balanced") return Theme.warnText
        return Theme.dangerText
    }
    readonly property color tierBg: {
        if (tierName === "Ultra" || tierName === "High") return Theme.okSoft
        if (tierName === "Balanced") return Theme.warnSoft
        return Theme.dangerSoft
    }
    readonly property color tierBorder: {
        if (tierName === "Ultra" || tierName === "High") return Theme.okBorder
        if (tierName === "Balanced") return Theme.warnBorder
        return Theme.dangerBorder
    }

    function fmtRam(mb) {
        if (!mb || mb <= 0) return "-"
        return (mb / 1024.0).toFixed(1) + " GB"
    }

    function fmtQuality(q) {
        if (q === "full") return "Full"
        if (q === "half") return "1/2 Proxy"
        return "1/4 Proxy"
    }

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

    Overlay.modal: Rectangle { color: "#88000000" }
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
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                Text {
                    text: "HARDWARE CHECK"
                    font.family: Theme.fontSans
                    font.pixelSize: Theme.fontSizeSm
                    font.weight: Font.DemiBold
                    font.letterSpacing: 0.6
                    color: Theme.textPrimary
                }
                Text {
                    text: root.running
                        ? "Running 1080p GPU/CPU render benchmark..."
                        : (rep.summaryText || "Inspect your PC and tune Cernia for smooth editing.")
                    font.family: Theme.fontSans
                    font.pixelSize: 11
                    color: Theme.textMuted
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
            }
            Rectangle {
                visible: !root.running && !!rep.tier
                implicitHeight: 24
                implicitWidth: tierLbl.implicitWidth + 18
                radius: 12
                color: root.tierBg
                border.width: 1
                border.color: root.tierBorder
                Text {
                    id: tierLbl
                    anchors.centerIn: parent
                    text: root.tierName + " (" + (rep.tierScore || 0) + "/100)"
                    font.family: Theme.fontMono
                    font.pixelSize: 10
                    font.weight: Font.Bold
                    color: root.tierColor
                }
            }
            AppButton {
                implicitWidth: 26
                implicitHeight: 26
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_close.svg"
                iconSize: 12
                variant: "ghost"
                onClicked: {
                    appController.dismissHardwareCheck()
                    root.close()
                }
            }
        }

        GridLayout {
            Layout.fillWidth: true
            columns: 2
            columnSpacing: 10
            rowSpacing: 8

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 54
                radius: Theme.radiusSm
                color: Theme.bgRecessed
                border.width: 1
                border.color: Theme.borderSubtle
                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 9
                    spacing: 2
                    Text { text: "CPU"; font.family: Theme.fontSans; font.pixelSize: 9; font.weight: Font.DemiBold; color: Theme.textMuted }
                    Text {
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        text: rep.cpuName || "-"
                        font.family: Theme.fontSans
                        font.pixelSize: 11
                        font.weight: Font.Medium
                        color: Theme.textPrimary
                    }
                    Text {
                        text: (rep.cpuCores || 0) + " logical threads"
                        font.family: Theme.fontMono
                        font.pixelSize: 10
                        color: Theme.textSecondary
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 54
                radius: Theme.radiusSm
                color: Theme.bgRecessed
                border.width: 1
                border.color: Theme.borderSubtle
                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 9
                    spacing: 2
                    Text { text: "MEMORY & DISPLAY"; font.family: Theme.fontSans; font.pixelSize: 9; font.weight: Font.DemiBold; color: Theme.textMuted }
                    Text {
                        text: root.fmtRam(rep.totalRamMb) + " RAM (" + root.fmtRam(rep.availRamMb) + " free)"
                        font.family: Theme.fontSans
                        font.pixelSize: 11
                        font.weight: Font.Medium
                        color: Theme.textPrimary
                    }
                    Text {
                        text: (rep.screenWidth || 0) + "x" + (rep.screenHeight || 0) + " @ " + (rep.screenRefreshHz || 60) + " Hz"
                        font.family: Theme.fontMono
                        font.pixelSize: 10
                        color: Theme.textSecondary
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 54
                radius: Theme.radiusSm
                color: Theme.bgRecessed
                border.width: 1
                border.color: Theme.borderSubtle
                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 9
                    spacing: 2
                    Text { text: "GRAPHICS & ENCODE"; font.family: Theme.fontSans; font.pixelSize: 9; font.weight: Font.DemiBold; color: Theme.textMuted }
                    Text {
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        text: rep.gpuName || "-"
                        font.family: Theme.fontSans
                        font.pixelSize: 11
                        font.weight: Font.Medium
                        color: Theme.textPrimary
                    }
                    Text {
                        text: root.fmtRam(rep.dedicatedVramMb) + " VRAM | " + (rep.encoderName || "CPU")
                        font.family: Theme.fontMono
                        font.pixelSize: 10
                        color: Theme.textSecondary
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 54
                radius: Theme.radiusSm
                color: Theme.bgRecessed
                border.width: 1
                border.color: Theme.borderSubtle
                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 9
                    spacing: 2
                    Text { text: "1080P FX BENCHMARK"; font.family: Theme.fontSans; font.pixelSize: 9; font.weight: Font.DemiBold; color: Theme.textMuted }
                    Text {
                        text: root.running
                            ? "Measuring GPU vs CPU..."
                            : (rep.gpuBenchMs > 0 ? (rep.gpuBenchMs.toFixed(1) + " ms GPU") : "GPU unavailable")
                        font.family: Theme.fontMono
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                        color: root.running ? Theme.accentText : (rep.gpuBenchMs > 0 ? Theme.okText : Theme.textMuted)
                    }
                    Text {
                        text: root.running
                            ? "Blur + Glow Scan + Wave Warp"
                            : (rep.cpuBenchMs > 0 ? (rep.cpuBenchMs.toFixed(1) + " ms CPU") : "-")
                        font.family: Theme.fontMono
                        font.pixelSize: 10
                        color: Theme.textSecondary
                    }
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: recCol.implicitHeight + 18
            radius: Theme.radiusSm
            color: Theme.accentSoft
            border.width: 1
            border.color: Theme.accentBorder

            ColumnLayout {
                id: recCol
                anchors.fill: parent
                anchors.margins: 10
                spacing: 6
                Text {
                    text: "RECOMMENDED EDIT SETTINGS"
                    font.family: Theme.fontSans
                    font.pixelSize: 9
                    font.weight: Font.Bold
                    font.letterSpacing: 0.6
                    color: Theme.accentText
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 14
                    Text {
                        text: "Preview: " + root.fmtQuality(rep.recPreviewQuality)
                        font.family: Theme.fontMono
                        font.pixelSize: 11
                        color: Theme.textPrimary
                    }
                    Text {
                        text: "D3D11VA: " + (rep.recHwDecode ? "On" : "Off")
                        font.family: Theme.fontMono
                        font.pixelSize: 11
                        color: Theme.textPrimary
                    }
                    Text {
                        text: "HLSL GPU: " + (rep.recGpuEffects ? "On" : "Off")
                        font.family: Theme.fontMono
                        font.pixelSize: 11
                        color: Theme.textPrimary
                    }
                    Text {
                        text: (rep.recWidth || 1920) + "x" + (rep.recHeight || 1080) + " " + (rep.recFps || 60) + "fps"
                        font.family: Theme.fontMono
                        font.pixelSize: 11
                        color: Theme.textSecondary
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            AppButton {
                implicitHeight: 28
                enabled: !root.running
                text: "Re-run Benchmark"
                variant: "secondary"
                onClicked: appController.runHardwareCheck(true)
            }
            Item { Layout.fillWidth: true }
            AppButton {
                implicitHeight: 28
                text: "Keep Current"
                variant: "ghost"
                onClicked: {
                    appController.dismissHardwareCheck()
                    root.close()
                }
            }
            AppButton {
                implicitHeight: 28
                enabled: !root.running
                text: "Apply Recommended"
                variant: "primary"
                onClicked: {
                    appController.applyRecommendedHardwareSettings()
                    root.close()
                }
            }
        }
    }
}
