import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts
import QtQuick.Window
import "../theme"

Popup {
    id: root
    property string sourceMode: "editor"
    property string sourceProjectFilePath: ""
    property int seqWidth: 1920
    property int seqHeight: 1080
    property real seqFps: 30
    property string seqBackground: "#000000"
    property real draftDurationMs: 0
    property string draftOutputPath: ""
    property string draftResolution: "match"
    property string draftFpsMode: "match"
    property string draftCodec: "h264"
    property bool draftPreferNvenc: false
    property string draftQuality: "standard"
    property int draftAudioBitrate: 192000
    property string localError: ""

    readonly property var resolutionOptions: ["match", "720p", "1080p", "1440p", "4K"]
    readonly property var fpsOptions: ["match", "24", "30", "60"]
    readonly property var shortEdges: ({ "720p": 720, "1080p": 1080, "1440p": 1440, "4K": 2160 })
    readonly property var qualityOptions: [
        { id: "draft", label: "Draft", bitrate: 4000000 },
        { id: "standard", label: "Standard", bitrate: 10000000 },
        { id: "high", label: "High", bitrate: 20000000 }
    ]
    readonly property var audioBitrates: [128000, 192000, 320000]
    readonly property bool hevcAvailable: !!(exportController.availableEncoders.hevcNvenc || exportController.availableEncoders.hevcCpu)
    readonly property var codecOptions: hevcAvailable ? ["h264", "hevc"] : ["h264"]
    readonly property bool nvencCapableForSelectedCodec: draftCodec === "hevc"
        ? !!exportController.availableEncoders.hevcNvenc
        : !!exportController.availableEncoders.h264Nvenc
    readonly property bool useNvenc: draftPreferNvenc && nvencCapableForSelectedCodec

    readonly property int outputWidth: {
        if (seqWidth <= 0 || seqHeight <= 0)
            return 0
        if (draftResolution === "match")
            return evenDim(seqWidth)
        const shortEdge = shortEdges[draftResolution]
        return seqWidth >= seqHeight ? evenDim(shortEdge * seqWidth / seqHeight) : shortEdge
    }
    readonly property int outputHeight: {
        if (seqWidth <= 0 || seqHeight <= 0)
            return 0
        if (draftResolution === "match")
            return evenDim(seqHeight)
        const shortEdge = shortEdges[draftResolution]
        return seqWidth >= seqHeight ? shortEdge : evenDim(shortEdge * seqHeight / seqWidth)
    }
    readonly property int outputShortEdge: Math.min(outputWidth, outputHeight)
    readonly property real outputFps: draftFpsMode === "match"
        ? (seqFps > 0 ? seqFps : 30)
        : parseFloat(draftFpsMode)
    readonly property real qualityBaseBitrate: {
        for (let i = 0; i < qualityOptions.length; ++i) {
            if (qualityOptions[i].id === draftQuality)
                return qualityOptions[i].bitrate
        }
        return 10000000
    }
    readonly property real videoBitrate: {
        let bitrate = qualityBaseBitrate
        if (outputShortEdge >= 2160)
            bitrate *= 2.5
        else if (outputShortEdge >= 1440)
            bitrate *= 1.6
        return Math.round(bitrate)
    }
    readonly property string estimateText: exportController.estimateOutputSizeText(
        Math.round(draftDurationMs), videoBitrate, draftAudioBitrate)
    readonly property string errorMessage: localError.length > 0 ? localError : exportController.errorText
    readonly property bool settingsLocked: exportController.isExporting || exportController.doneSuccess
    readonly property bool canStart: !settingsLocked && draftDurationMs > 0 && outputWidth > 0 &&
        outputHeight > 0 && draftOutputPath.trim().length > 0

    parent: Overlay.overlay
    anchors.centerIn: parent
    width: 600
    modal: true
    padding: Theme.spaceLg
    closePolicy: exportController.isExporting ? Popup.NoAutoClose : (Popup.CloseOnEscape | Popup.CloseOnPressOutside)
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

    onDraftCodecChanged: {
        if (!nvencCapableForSelectedCodec)
            draftPreferNvenc = false
    }
    onDraftOutputPathChanged: {
        if (outputPathInput && outputPathInput.text !== draftOutputPath)
            outputPathInput.text = draftOutputPath
    }
    onClosed: restoreFocus()

    function evenDim(value) {
        return Math.max(2, Math.round(value / 2) * 2)
    }

    function resolutionLabel(value) {
        return value === "match" ? "Match Sequence" : value
    }

    function fpsLabel(value) {
        return value === "match" ? "Match Sequence" : value
    }

    function codecLabel(value) {
        return value === "hevc" ? "H.265" : "H.264"
    }

    function resetDraft() {
        draftResolution = "match"
        draftFpsMode = "match"
        draftCodec = "h264"
        draftQuality = "standard"
        draftAudioBitrate = 192000
        draftPreferNvenc = !!exportController.availableEncoders.h264Nvenc
        localError = ""
    }

    function openFromEditor() {
        exportController.resetState()
        resetDraft()
        sourceMode = "editor"
        sourceProjectFilePath = ""
        seqWidth = appController.sequenceWidth
        seqHeight = appController.sequenceHeight
        seqFps = appController.sequenceFps
        seqBackground = appController.sequenceBackground
        draftDurationMs = appController.timelineModel.totalDurationMs
        draftOutputPath = exportController.defaultOutputPathForName(appController.projectName)
        open()
    }

    function openFromProject(projectFilePath) {
        exportController.resetState()
        resetDraft()
        sourceMode = "project"
        sourceProjectFilePath = projectFilePath
        seqWidth = 0
        seqHeight = 0
        seqFps = 30
        seqBackground = "#000000"
        draftDurationMs = 0
        draftOutputPath = ""

        const info = exportController.inspectProjectForExport(projectFilePath)
        if (!info.valid || !(info.clipCount > 0)) {
            localError = (info.error && info.error.length > 0) ? info.error : "Project has no clips to export"
            open()
            return
        }
        seqWidth = info.width
        seqHeight = info.height
        seqFps = info.fps
        seqBackground = info.background || "#000000"
        draftDurationMs = info.durationMs
        draftOutputPath = exportController.defaultOutputPathForName(info.name)
        open()
    }

    function startExport() {
        localError = ""
        const path = draftOutputPath.trim()
        if (path.length === 0) {
            localError = "Choose an output path"
            return
        }
        let ok = false
        if (sourceMode === "project") {
            ok = exportController.startExportFromProject(
                sourceProjectFilePath, path, outputWidth, outputHeight, outputFps,
                draftCodec, useNvenc, videoBitrate, draftAudioBitrate)
        } else {
            ok = exportController.startExportFromEditor(
                path, outputWidth, outputHeight, outputFps,
                draftCodec, useNvenc, videoBitrate, draftAudioBitrate)
        }
        if (!ok && exportController.errorText.length === 0 && localError.length === 0)
            localError = "Could not start export"
    }

    function restoreFocus() {
        const win = Window.window
        if (win && win.contentItem)
            win.contentItem.forceActiveFocus()
    }

    FileDialog {
        id: saveMp4Dialog
        title: "Choose Export Video Path"
        fileMode: FileDialog.SaveFile
        defaultSuffix: "mp4"
        nameFilters: ["MP4 Video (*.mp4)"]
        onAccepted: {
            const p = selectedFile.toString().replace(/^file:\/\/\//, "").replace(/^file:\/\//, "")
            if (p.length > 0)
                root.draftOutputPath = decodeURIComponent(p)
        }
    }

    Overlay.modal: Rectangle {
        color: Theme.bgStageBlack
        opacity: 0.5
    }

    background: Rectangle {
        color: Theme.bgPopover
        radius: Theme.radiusMd
        border.width: 1
        border.color: Theme.borderStrong
    }

    contentItem: ColumnLayout {
        spacing: Theme.spaceSm

        RowLayout {
            Layout.fillWidth: true
            Text {
                text: "EXPORT VIDEO"
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontSizeXs
                font.weight: Font.DemiBold
                font.letterSpacing: 0.6
                color: Theme.accentText
            }
            Item { Layout.fillWidth: true }
            AppButton {
                implicitWidth: 24
                implicitHeight: 24
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_close.svg"
                iconSize: 12
                variant: "ghost"
                enabled: !exportController.isExporting
                tooltipText: "Close"
                onClicked: root.close()
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 6

            Text {
                text: "Output Path"
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontSizeXs
                color: Theme.textMuted
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 6

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 30
                    radius: Theme.radiusXs
                    color: Theme.bgRecessed
                    border.width: 1
                    border.color: outputPathInput.activeFocus ? Theme.accent : Theme.borderSubtle

                    TextInput {
                        id: outputPathInput
                        anchors.fill: parent
                        anchors.leftMargin: 8
                        anchors.rightMargin: 8
                        verticalAlignment: Text.AlignVCenter
                        enabled: !root.settingsLocked
                        color: enabled ? Theme.textPrimary : Theme.textDisabled
                        selectionColor: Theme.accentSoft
                        selectedTextColor: Theme.textPrimary
                        font.family: Theme.fontMono
                        font.pixelSize: Theme.fontSizeXs
                        selectByMouse: true
                        clip: true
                        onTextEdited: root.draftOutputPath = text
                    }
                }

                AppButton {
                    implicitHeight: 30
                    text: "Browse..."
                    variant: "secondary"
                    enabled: !root.settingsLocked
                    onClicked: saveMp4Dialog.open()
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: Theme.spaceSm
            enabled: !root.settingsLocked

            RowLayout {
                Layout.fillWidth: true
                Text {
                    text: "Resolution"
                    font.family: Theme.fontSans
                    font.pixelSize: Theme.fontSizeXs
                    color: Theme.textMuted
                }
                Item { Layout.fillWidth: true }
                Text {
                    text: root.outputWidth + "x" + root.outputHeight
                    font.family: Theme.fontMono
                    font.pixelSize: Theme.fontSizeXs
                    color: Theme.textSecondary
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Repeater {
                    model: root.resolutionOptions
                    AppButton {
                        required property string modelData
                        Layout.fillWidth: modelData !== "match"
                        implicitHeight: 28
                        text: root.resolutionLabel(modelData)
                        variant: "secondary"
                        activeTone: root.draftResolution === modelData ? "accent" : ""
                        onClicked: root.draftResolution = modelData
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Text {
                    text: "Frame Rate"
                    font.family: Theme.fontSans
                    font.pixelSize: Theme.fontSizeXs
                    color: Theme.textMuted
                }
                Item { Layout.fillWidth: true }
                Text {
                    text: root.outputFps.toFixed(root.outputFps % 1 === 0 ? 0 : 3) + " fps"
                    font.family: Theme.fontMono
                    font.pixelSize: Theme.fontSizeXs
                    color: Theme.textSecondary
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Repeater {
                    model: root.fpsOptions
                    AppButton {
                        required property string modelData
                        Layout.fillWidth: modelData !== "match"
                        implicitHeight: 28
                        text: root.fpsLabel(modelData)
                        variant: "secondary"
                        activeTone: root.draftFpsMode === modelData ? "accent" : ""
                        onClicked: root.draftFpsMode = modelData
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 6

                Text {
                    text: "Codec"
                    font.family: Theme.fontSans
                    font.pixelSize: Theme.fontSizeXs
                    color: Theme.textMuted
                }
                Item { Layout.fillWidth: true }

                Repeater {
                    model: root.codecOptions
                    AppButton {
                        required property string modelData
                        implicitHeight: 28
                        text: root.codecLabel(modelData)
                        variant: "secondary"
                        activeTone: root.draftCodec === modelData ? "accent" : ""
                        onClicked: root.draftCodec = modelData
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 6

                Text {
                    text: "Encoder"
                    font.family: Theme.fontSans
                    font.pixelSize: Theme.fontSizeXs
                    color: Theme.textMuted
                }
                Item { Layout.fillWidth: true }

                AppButton {
                    implicitHeight: 28
                    text: root.useNvenc ? "NVENC On" : "CPU Only"
                    variant: "secondary"
                    activeTone: root.draftPreferNvenc ? "accent" : ""
                    enabled: root.nvencCapableForSelectedCodec && !root.settingsLocked
                    onClicked: root.draftPreferNvenc = !root.draftPreferNvenc
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Text {
                    text: "Quality"
                    font.family: Theme.fontSans
                    font.pixelSize: Theme.fontSizeXs
                    color: Theme.textMuted
                }
                Item { Layout.fillWidth: true }
                Text {
                    text: (root.videoBitrate / 1000000).toFixed(1) + " Mbps"
                    font.family: Theme.fontMono
                    font.pixelSize: Theme.fontSizeXs
                    color: Theme.textSecondary
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Repeater {
                    model: root.qualityOptions
                    AppButton {
                        required property var modelData
                        Layout.fillWidth: true
                        implicitHeight: 28
                        text: modelData.label
                        variant: "secondary"
                        activeTone: root.draftQuality === modelData.id ? "accent" : ""
                        onClicked: root.draftQuality = modelData.id
                    }
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6

                Text {
                    text: "Audio Bitrate"
                    font.family: Theme.fontSans
                    font.pixelSize: Theme.fontSizeXs
                    color: Theme.textMuted
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6
                    Repeater {
                        model: root.audioBitrates
                        AppButton {
                            required property int modelData
                            Layout.fillWidth: true
                            implicitHeight: 28
                            text: (modelData / 1000) + " kbps"
                            variant: "secondary"
                            activeTone: root.draftAudioBitrate === modelData ? "accent" : ""
                            onClicked: root.draftAudioBitrate = modelData
                        }
                    }
                }
            }
        }

        Rectangle {
            visible: root.seqBackground === "transparent"
            Layout.fillWidth: true
            Layout.preferredHeight: transparencyText.implicitHeight + Theme.spaceSm * 2
            radius: Theme.radiusSm
            color: Theme.warnSoft
            border.width: 1
            border.color: Theme.warnBorder

            Text {
                id: transparencyText
                anchors.fill: parent
                anchors.margins: Theme.spaceSm
                verticalAlignment: Text.AlignVCenter
                wrapMode: Text.Wrap
                text: "MP4 does not support alpha transparency. Transparent background will export as solid black (#000000)."
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontSizeXs
                color: Theme.warnText
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Text {
                text: "Estimated Size"
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontSizeXs
                color: Theme.textMuted
            }
            Item { Layout.fillWidth: true }
            Text {
                text: root.estimateText
                font.family: Theme.fontMono
                font.pixelSize: Theme.fontSizeXs
                color: Theme.textSecondary
            }
        }

        Rectangle {
            visible: exportController.doneSuccess
            Layout.fillWidth: true
            Layout.preferredHeight: doneText.implicitHeight + Theme.spaceSm * 2
            radius: Theme.radiusSm
            color: Theme.okSoft
            border.width: 1
            border.color: Theme.okBorder

            Text {
                id: doneText
                anchors.fill: parent
                anchors.margins: Theme.spaceSm
                verticalAlignment: Text.AlignVCenter
                wrapMode: Text.Wrap
                text: "Export complete (" + exportController.actualEncoderText + ")"
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontSizeXs
                color: Theme.okText
            }
        }

        Rectangle {
            visible: root.errorMessage.length > 0
            Layout.fillWidth: true
            Layout.preferredHeight: errorText.implicitHeight + Theme.spaceSm * 2
            radius: Theme.radiusSm
            color: Theme.dangerSoft
            border.width: 1
            border.color: Theme.dangerBorder

            Text {
                id: errorText
                anchors.fill: parent
                anchors.margins: Theme.spaceSm
                verticalAlignment: Text.AlignVCenter
                wrapMode: Text.Wrap
                text: root.errorMessage
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontSizeXs
                color: Theme.dangerText
            }
        }

        ColumnLayout {
            visible: exportController.isExporting
            Layout.fillWidth: true
            spacing: 6

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 6
                radius: 3
                color: Theme.sliderTrackBg

                Rectangle {
                    width: parent.width * exportController.progress
                    height: parent.height
                    radius: 3
                    color: Theme.accent
                    Behavior on width { NumberAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }
                }
            }

            Text {
                Layout.fillWidth: true
                text: Math.round(exportController.progress * 100) + "% \u2022 Frame " +
                      exportController.currentFrame + " / " + exportController.totalFrames +
                      " \u2022 ETA " + exportController.etaText
                font.family: Theme.fontMono
                font.pixelSize: Theme.fontSizeXs
                color: Theme.textSecondary
            }

            RowLayout {
                visible: exportController.actualEncoderText.length > 0
                Layout.fillWidth: true
                spacing: 6

                Text {
                    text: exportController.actualEncoderText
                    font.family: Theme.fontMono
                    font.pixelSize: Theme.fontSizeXs
                    color: Theme.textSecondary
                }
                Text {
                    visible: exportController.usedFallback
                    text: "(CPU fallback)"
                    font.family: Theme.fontMono
                    font.pixelSize: Theme.fontSizeXs
                    color: Theme.warnText
                }
                Item { Layout.fillWidth: true }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            height: 1
            color: Theme.borderSubtle
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spaceSm

            Text {
                Layout.fillWidth: true
                text: root.sourceMode === "project" ? "Source: project file" : "Source: current sequence"
                elide: Text.ElideMiddle
                font.family: Theme.fontMono
                font.pixelSize: Theme.fontSizeXs
                color: Theme.textMuted
            }

            AppButton {
                visible: exportController.doneSuccess
                text: "Open Video"
                variant: "secondary"
                onClicked: exportController.openOutputFile()
            }
            AppButton {
                visible: exportController.doneSuccess
                text: "Open Folder"
                variant: "secondary"
                onClicked: exportController.openOutputFolder()
            }
            AppButton {
                visible: exportController.doneSuccess
                text: "Close"
                variant: "primary"
                onClicked: root.close()
            }
            AppButton {
                visible: !exportController.doneSuccess && !exportController.isExporting
                text: "Cancel"
                variant: "secondary"
                onClicked: root.close()
            }
            AppButton {
                visible: !exportController.doneSuccess && !exportController.isExporting
                text: "Start Export"
                variant: "primary"
                enabled: root.canStart
                onClicked: root.startExport()
            }
            AppButton {
                visible: exportController.isExporting
                text: "Cancel Export"
                variant: "secondary"
                activeTone: "danger"
                onClicked: exportController.cancelExport()
            }
        }
    }
}
