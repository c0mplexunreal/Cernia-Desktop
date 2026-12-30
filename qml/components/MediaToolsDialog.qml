import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts
import "../theme"

Popup {
    id: root
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: 620
    modal: true
    focus: true
    padding: 0
    closePolicy: mediaTools.isRunning ? Popup.NoAutoClose : (Popup.CloseOnEscape | Popup.CloseOnPressOutside)

    property int activeTab: 0
    property string selectedPath: ""
    property var fileMeta: ({ valid: false })
    property real compressTargetMb: 8.0
    property string convertFormat: "mp4"
    property string downloadFormat: "mp4"
    property string customOutputDir: ""
    property string downloadOutputDir: mediaTools.defaultDownloadDir
    property bool canImportToEditor: false

    signal importOutputRequested(string localPath)

    onOpened: mediaTools.refreshTools()

    Overlay.modal: Rectangle {
        color: "#99000000"
    }

    background: Rectangle {
        color: Theme.bgPopover
        radius: Theme.radiusLg
        border.width: 1
        border.color: Theme.borderStrong
    }

    function applyFile(localPath) {
        if (!localPath || localPath.length === 0) return
        root.selectedPath = localPath
        root.fileMeta = mediaTools.inspectLocalPath(localPath)
        if (root.fileMeta.valid) {
            const presets = mediaTools.compressPresetsForKind(root.fileMeta.kind)
            if (presets.length > 0) root.compressTargetMb = presets[0]
            const fmts = mediaTools.targetFormatsForKind(root.fileMeta.kind)
            if (fmts.length > 0) {
                let nextFmt = fmts[0]
                if (root.fileMeta.kind === "video" && root.fileMeta.suffix === "mp4" && fmts.length > 1) {
                    nextFmt = fmts[1]
                } else if (root.fileMeta.kind === "image" && root.fileMeta.suffix === fmts[0] && fmts.length > 1) {
                    nextFmt = "webp"
                }
                root.convertFormat = nextFmt
            }
        }
        mediaTools.resetState()
    }

    FileDialog {
        id: pickInputDialog
        title: "Select Media File"
        nameFilters: [
            "All media (*.mp4 *.mov *.mkv *.webm *.avi *.flv *.m4v *.wmv *.ts *.mp3 *.wav *.ogg *.m4a *.flac *.aac *.opus *.png *.jpg *.jpeg *.webp *.bmp *.tiff *.tif *.ico)",
            "All files (*)"
        ]
        onAccepted: root.applyFile(mediaTools.urlToLocalPath(selectedFile))
    }

    FolderDialog {
        id: pickOutDirDialog
        title: "Select Output Folder"
        onAccepted: {
            const p = mediaTools.urlToLocalPath(selectedFolder)
            if (root.activeTab === 2) root.downloadOutputDir = p
            else root.customOutputDir = p
        }
    }

    contentItem: ColumnLayout {
        spacing: 0

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 48
            color: "transparent"

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Theme.spaceLg
                anchors.rightMargin: Theme.spaceMd
                spacing: Theme.spaceSm

                Text {
                    text: "MEDIA TOOLS"
                    font.family: Theme.fontDisplay
                    font.pixelSize: Theme.fontSizeMd
                    font.weight: Font.Bold
                    font.letterSpacing: 0.6
                    color: Theme.textPrimary
                }

                Item { Layout.fillWidth: true }

                RowLayout {
                    spacing: 4
                    enabled: !mediaTools.isRunning

                    AppButton {
                        implicitHeight: 28
                        leftPadding: 12
                        rightPadding: 12
                        text: "Compress"
                        variant: root.activeTab === 0 ? "primary" : "ghost"
                        onClicked: { root.activeTab = 0; mediaTools.resetState() }
                    }
                    AppButton {
                        implicitHeight: 28
                        leftPadding: 12
                        rightPadding: 12
                        text: "Convert"
                        variant: root.activeTab === 1 ? "primary" : "ghost"
                        onClicked: { root.activeTab = 1; mediaTools.resetState() }
                    }
                    AppButton {
                        implicitHeight: 28
                        leftPadding: 12
                        rightPadding: 12
                        text: "Download"
                        variant: root.activeTab === 2 ? "primary" : "ghost"
                        onClicked: { root.activeTab = 2; mediaTools.resetState() }
                    }
                }

                AppButton {
                    implicitWidth: 28
                    implicitHeight: 28
                    iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_close.svg"
                    iconSize: 13
                    variant: "ghost"
                    enabled: !mediaTools.isRunning
                    onClicked: root.close()
                }
            }

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 1
                color: Theme.borderSubtle
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.margins: Theme.spaceLg
            spacing: Theme.spaceMd

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spaceSm

                StatusBadge {
                    text: mediaTools.ffmpegAvailable ? "ffmpeg ready" : "ffmpeg missing"
                    tone: mediaTools.ffmpegAvailable ? "ok" : "danger"
                }
                StatusBadge {
                    text: mediaTools.ytdlpAvailable ? "yt-dlp ready" : "yt-dlp missing"
                    tone: mediaTools.ytdlpAvailable ? "ok" : "warn"
                }
                Item { Layout.fillWidth: true }
            }

            ColumnLayout {
                visible: root.activeTab === 0 || root.activeTab === 1
                Layout.fillWidth: true
                spacing: Theme.spaceSm

                Rectangle {
                    id: dropCard
                    Layout.fillWidth: true
                    Layout.preferredHeight: 82
                    radius: Theme.radiusMd
                    color: fileDropArea.containsDrag ? Theme.accentSoft : Theme.bgRecessed
                    border.width: 1
                    border.color: fileDropArea.containsDrag ? Theme.accent : Theme.borderStrong

                    DropArea {
                        id: fileDropArea
                        anchors.fill: parent
                        enabled: !mediaTools.isRunning
                        onDropped: (drop) => {
                            if (drop.hasUrls && drop.urls.length > 0) {
                                root.applyFile(mediaTools.urlToLocalPath(drop.urls[0]))
                            }
                        }
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: Theme.spaceMd
                        anchors.rightMargin: Theme.spaceMd
                        spacing: Theme.spaceMd

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2

                            Text {
                                Layout.fillWidth: true
                                elide: Text.ElideMiddle
                                text: root.fileMeta.valid ? root.fileMeta.fileName : "Drop a video, audio or image file here"
                                font.family: Theme.fontSans
                                font.pixelSize: Theme.fontSizeSm
                                font.weight: Font.DemiBold
                                color: Theme.textPrimary
                            }

                            Text {
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                                text: {
                                    if (!root.fileMeta.valid) {
                                        return root.fileMeta.error ? root.fileMeta.error : "MP4 / MOV / MKV / WebM / AVI / MP3 / PNG / JPG"
                                    }
                                    const kindUpper = (root.fileMeta.kind || "").toUpperCase()
                                    const dim = root.fileMeta.width > 0 ? (" | " + root.fileMeta.width + "x" + root.fileMeta.height) : ""
                                    const dur = root.fileMeta.durationSec > 0 ? (" | " + root.fileMeta.durationSec.toFixed(1) + "s") : ""
                                    return kindUpper + " | " + root.fileMeta.sizeText + dim + dur
                                }
                                font.family: Theme.fontMono
                                font.pixelSize: Theme.fontSizeXs
                                color: root.fileMeta.valid ? Theme.accentText : Theme.textMuted
                            }
                        }

                        AppButton {
                            text: root.fileMeta.valid ? "Replace..." : "Browse..."
                            variant: "secondary"
                            enabled: !mediaTools.isRunning
                            onClicked: pickInputDialog.open()
                        }
                    }
                }

                ColumnLayout {
                    visible: root.activeTab === 0
                    Layout.fillWidth: true
                    spacing: Theme.spaceXs

                    Text {
                        text: "TARGET SIZE (MB)"
                        font.family: Theme.fontSans
                        font.pixelSize: Theme.fontSizeXs
                        font.weight: Font.DemiBold
                        font.letterSpacing: 0.5
                        color: Theme.textMuted
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Theme.spaceSm

                        Rectangle {
                            Layout.preferredWidth: 100
                            Layout.preferredHeight: 34
                            radius: Theme.radiusSm
                            color: Theme.bgRecessed
                            border.width: 1
                            border.color: targetMbInput.activeFocus ? Theme.accent : Theme.borderSubtle

                            TextInput {
                                id: targetMbInput
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 10
                                verticalAlignment: Text.AlignVCenter
                                color: Theme.textPrimary
                                selectionColor: Theme.accentSoft
                                font.family: Theme.fontMono
                                font.pixelSize: Theme.fontSizeSm
                                text: String(root.compressTargetMb)
                                enabled: !mediaTools.isRunning
                                onTextEdited: {
                                    const v = parseFloat(text)
                                    if (!isNaN(v) && v > 0) root.compressTargetMb = v
                                }
                            }
                        }

                        Repeater {
                            model: mediaTools.compressPresetsForKind(root.fileMeta.valid ? root.fileMeta.kind : "video")
                            delegate: AppButton {
                                required property var modelData
                                implicitHeight: 32
                                leftPadding: 10
                                rightPadding: 10
                                text: modelData + " MB"
                                variant: Math.abs(root.compressTargetMb - modelData) < 0.01 ? "primary" : "secondary"
                                enabled: !mediaTools.isRunning
                                onClicked: {
                                    root.compressTargetMb = modelData
                                    targetMbInput.text = String(modelData)
                                }
                            }
                        }

                        Item { Layout.fillWidth: true }
                    }
                }

                ColumnLayout {
                    visible: root.activeTab === 1
                    Layout.fillWidth: true
                    spacing: Theme.spaceSm

                    Text {
                        text: "TARGET FORMAT"
                        font.family: Theme.fontSans
                        font.pixelSize: Theme.fontSizeXs
                        font.weight: Font.DemiBold
                        font.letterSpacing: 0.5
                        color: Theme.textMuted
                    }

                    Flow {
                        Layout.fillWidth: true
                        spacing: 6

                        Repeater {
                            model: mediaTools.targetFormatsForKind(root.fileMeta.valid ? root.fileMeta.kind : "video")
                            delegate: AppButton {
                                required property string modelData
                                implicitHeight: 30
                                leftPadding: 12
                                rightPadding: 12
                                text: modelData.toUpperCase()
                                variant: root.convertFormat === modelData ? "primary" : "secondary"
                                enabled: !mediaTools.isRunning
                                onClicked: root.convertFormat = modelData
                            }
                        }
                    }

                    RowLayout {
                        visible: root.fileMeta.valid
                        Layout.fillWidth: true
                        Text {
                            text: "Estimated size"
                            font.family: Theme.fontSans
                            font.pixelSize: Theme.fontSizeXs
                            color: Theme.textMuted
                        }
                        Item { Layout.fillWidth: true }
                        Text {
                            text: mediaTools.estimateConvertRange(
                                root.selectedPath,
                                root.fileMeta.kind || "video",
                                root.convertFormat)
                            font.family: Theme.fontMono
                            font.pixelSize: Theme.fontSizeXs
                            font.weight: Font.Bold
                            color: Theme.accentText
                        }
                    }
                }
            }

            ColumnLayout {
                visible: root.activeTab === 2
                Layout.fillWidth: true
                spacing: Theme.spaceSm

                RowLayout {
                    Layout.fillWidth: true
                    Text {
                        text: "MEDIA URL"
                        font.family: Theme.fontSans
                        font.pixelSize: Theme.fontSizeXs
                        font.weight: Font.DemiBold
                        font.letterSpacing: 0.5
                        color: Theme.textMuted
                    }
                    Item { Layout.fillWidth: true }
                    StatusBadge {
                        readonly property string plat: mediaTools.detectPlatformLabel(dlUrlInput.text)
                        visible: plat.length > 0
                        text: plat
                        tone: "accent"
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 38
                    radius: Theme.radiusSm
                    color: Theme.bgRecessed
                    border.width: 1
                    border.color: dlUrlInput.activeFocus ? Theme.accent : Theme.borderStrong

                    TextInput {
                        id: dlUrlInput
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 12
                        verticalAlignment: Text.AlignVCenter
                        color: Theme.textPrimary
                        selectionColor: Theme.accentSoft
                        selectedTextColor: Theme.textPrimary
                        font.family: Theme.fontMono
                        font.pixelSize: Theme.fontSizeXs
                        selectByMouse: true
                        clip: true
                        enabled: !mediaTools.isRunning

                        Text {
                            visible: dlUrlInput.text.length === 0
                            anchors.verticalCenter: parent.verticalCenter
                            text: "https://youtu.be/... or TikTok / Instagram / X / Facebook / Reddit / SoundCloud..."
                            font.family: Theme.fontMono
                            font.pixelSize: Theme.fontSizeXs
                            color: Theme.textDisabled
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    Text {
                        text: "Format:"
                        font.family: Theme.fontSans
                        font.pixelSize: Theme.fontSizeXs
                        color: Theme.textMuted
                    }
                    Repeater {
                        model: ["mp4", "mp3", "m4a", "auto"]
                        delegate: AppButton {
                            required property string modelData
                            implicitHeight: 28
                            leftPadding: 12
                            rightPadding: 12
                            text: modelData.toUpperCase()
                            variant: root.downloadFormat === modelData ? "primary" : "secondary"
                            enabled: !mediaTools.isRunning
                            onClicked: root.downloadFormat = modelData
                        }
                    }
                    Item { Layout.fillWidth: true }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spaceSm

                Text {
                    text: "Output:"
                    font.family: Theme.fontSans
                    font.pixelSize: Theme.fontSizeXs
                    color: Theme.textMuted
                }
                Text {
                    Layout.fillWidth: true
                    elide: Text.ElideMiddle
                    text: root.activeTab === 2
                        ? root.downloadOutputDir
                        : (root.customOutputDir.length > 0 ? root.customOutputDir : "Same folder as input file")
                    font.family: Theme.fontMono
                    font.pixelSize: Theme.fontSizeXs
                    color: Theme.textSecondary
                }
                AppButton {
                    text: "Folder..."
                    variant: "ghost"
                    enabled: !mediaTools.isRunning
                    onClicked: pickOutDirDialog.open()
                }
                AppButton {
                    visible: root.activeTab !== 2 && root.customOutputDir.length > 0
                    text: "Reset"
                    variant: "ghost"
                    enabled: !mediaTools.isRunning
                    onClicked: root.customOutputDir = ""
                }
            }

            ColumnLayout {
                visible: mediaTools.isRunning || mediaTools.doneSuccess || mediaTools.errorText.length > 0
                Layout.fillWidth: true
                spacing: Theme.spaceXs

                Rectangle {
                    visible: mediaTools.isRunning
                    Layout.fillWidth: true
                    Layout.preferredHeight: 6
                    radius: 3
                    color: Theme.bgRecessed

                    Rectangle {
                        width: Math.max(4, parent.width * (mediaTools.progress / 100.0))
                        height: parent.height
                        radius: 3
                        color: Theme.accent
                        Behavior on width { NumberAnimation { duration: 120 } }
                    }
                }

                RowLayout {
                    visible: mediaTools.isRunning
                    Layout.fillWidth: true
                    Text {
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        text: mediaTools.stageText
                        font.family: Theme.fontSans
                        font.pixelSize: Theme.fontSizeXs
                        color: Theme.textSecondary
                    }
                    Text {
                        text: mediaTools.progress + "%"
                        font.family: Theme.fontMono
                        font.pixelSize: Theme.fontSizeXs
                        color: Theme.accentText
                    }
                }

                Rectangle {
                    visible: mediaTools.errorText.length > 0
                    Layout.fillWidth: true
                    implicitHeight: errLbl.implicitHeight + 16
                    radius: Theme.radiusSm
                    color: Theme.dangerSoft
                    border.width: 1
                    border.color: Theme.dangerBorder

                    Text {
                        id: errLbl
                        anchors.fill: parent
                        anchors.margins: 8
                        wrapMode: Text.WordWrap
                        text: mediaTools.errorText
                        font.family: Theme.fontSans
                        font.pixelSize: Theme.fontSizeXs
                        color: Theme.dangerText
                    }
                }

                Rectangle {
                    visible: mediaTools.doneSuccess
                    Layout.fillWidth: true
                    implicitHeight: doneCol.implicitHeight + 18
                    radius: Theme.radiusSm
                    color: Theme.okSoft
                    border.width: 1
                    border.color: Theme.okBorder

                    ColumnLayout {
                        id: doneCol
                        anchors.fill: parent
                        anchors.margins: 9
                        spacing: 4

                        RowLayout {
                            Layout.fillWidth: true
                            Text {
                                text: "Saved: " + mediaTools.outputPath.split(/[\\/]/).pop()
                                Layout.fillWidth: true
                                elide: Text.ElideMiddle
                                font.family: Theme.fontSans
                                font.pixelSize: Theme.fontSizeXs
                                font.weight: Font.DemiBold
                                color: Theme.okText
                            }
                            Text {
                                text: mediaTools.summaryText
                                font.family: Theme.fontMono
                                font.pixelSize: Theme.fontSizeXs
                                color: Theme.textPrimary
                            }
                        }

                        Text {
                            visible: mediaTools.noteText.length > 0
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            text: mediaTools.noteText
                            font.family: Theme.fontSans
                            font.pixelSize: Theme.fontSizeXs
                            color: Theme.textSecondary
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.spaceXs

                            AppButton {
                                text: "Open File"
                                variant: "secondary"
                                implicitHeight: 26
                                onClicked: mediaTools.openOutputFile()
                            }
                            AppButton {
                                text: "Open Folder"
                                variant: "secondary"
                                implicitHeight: 26
                                onClicked: mediaTools.openOutputFolder()
                            }
                            AppButton {
                                visible: root.canImportToEditor
                                text: "Add to Media Bin"
                                variant: "primary"
                                implicitHeight: 26
                                onClicked: root.importOutputRequested(mediaTools.outputPath)
                            }
                            Item { Layout.fillWidth: true }
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spaceSm

                Item { Layout.fillWidth: true }

                AppButton {
                    text: mediaTools.isRunning ? "Cancel" : "Close"
                    variant: "ghost"
                    onClicked: {
                        if (mediaTools.isRunning) mediaTools.cancelJob()
                        else root.close()
                    }
                }

                AppButton {
                    visible: !mediaTools.isRunning
                    text: root.activeTab === 0 ? "Compress" : (root.activeTab === 1 ? ("Convert to " + root.convertFormat.toUpperCase()) : ("Download " + root.downloadFormat.toUpperCase()))
                    variant: "primary"
                    enabled: root.activeTab === 2
                        ? (mediaTools.ytdlpAvailable && dlUrlInput.text.trim().length > 0)
                        : (mediaTools.ffmpegAvailable && root.fileMeta.valid)
                    onClicked: {
                        if (root.activeTab === 0) {
                            mediaTools.startCompress(root.selectedPath, root.compressTargetMb, root.customOutputDir)
                        } else if (root.activeTab === 1) {
                            mediaTools.startConvert(root.selectedPath, root.convertFormat, root.customOutputDir)
                        } else {
                            mediaTools.startDownload(dlUrlInput.text, root.downloadFormat, root.downloadOutputDir)
                        }
                    }
                }
            }
        }
    }
}
