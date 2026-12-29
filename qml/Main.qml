import QtQuick
import QtQuick.Window
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts
import Cernia 1.0
import "theme"
import "components"

ApplicationWindow {
    id: window
    visible: true
    width: 1280
    height: 760
    minimumWidth: 1024
    minimumHeight: 640
    color: Theme.bgCanvas
    title: appController.appMode === "hub"
        ? "Cernia"
        : ((appController.isDirty ? "* " : "") + appController.projectName + " - Cernia")

    property bool timelineExpanded: true
    property bool timelineMaximized: false
    property int prevWindowVisibility: Window.Windowed
    property int leftTabIndex: 0
    property int transformSubTab: 0
    property bool inspectorVisible: true
    property real savedLeftPanelWidth: Theme.leftPanelWidth
    property real savedInspectorWidth: Theme.inspectorWidth
    property bool layoutRestored: false
    property real savedTimelineHeight: Theme.timelineHeight
    property int savedWindowX: 100
    property int savedWindowY: 100
    property int savedWindowW: 1280
    property int savedWindowH: 760
    property int relinkTargetIndex: -1
    readonly property bool typingInInput: (window.activeFocusItem instanceof TextInput) || (window.activeFocusItem instanceof TextEdit)
    readonly property bool editorActive: appController.appMode === "editor" && !window.typingInInput
    readonly property bool exportDialogOpen: exportDialog.opened

    onClosing: {
        window.saveCurrentWorkspaceLayout()
        appController.flushBeforeExit()
    }

    onXChanged: {
        if (window.layoutRestored && window.visibility === Window.Windowed) window.savedWindowX = window.x
        layoutSaveTimer.restart()
    }
    onYChanged: {
        if (window.layoutRestored && window.visibility === Window.Windowed) window.savedWindowY = window.y
        layoutSaveTimer.restart()
    }
    onWidthChanged: {
        if (window.layoutRestored && window.visibility === Window.Windowed && window.width >= 640) window.savedWindowW = window.width
        layoutSaveTimer.restart()
    }
    onHeightChanged: {
        if (window.layoutRestored && window.visibility === Window.Windowed && window.height >= 480) window.savedWindowH = window.height
        layoutSaveTimer.restart()
    }
    onVisibilityChanged: layoutSaveTimer.restart()
    onInspectorVisibleChanged: layoutSaveTimer.restart()
    onTimelineExpandedChanged: layoutSaveTimer.restart()
    onTimelineMaximizedChanged: layoutSaveTimer.restart()
    onLeftTabIndexChanged: layoutSaveTimer.restart()

    Timer {
        id: layoutSaveTimer
        interval: 400
        onTriggered: if (window.layoutRestored) window.saveCurrentWorkspaceLayout()
    }

    readonly property var leftTabs: [
        { id: "media", shortLabel: "Media", label: "Media Bin", icon: "qrc:/qt/qml/Cernia/resources/icons/ic_media.svg" },
        { id: "fill", shortLabel: "Fill", label: "Color & Fill", icon: "qrc:/qt/qml/Cernia/resources/icons/ic_fill.svg" },
        { id: "border", shortLabel: "Border", label: "Border & Shadow", icon: "qrc:/qt/qml/Cernia/resources/icons/ic_border.svg" },
        { id: "blend", shortLabel: "Blend", label: "Blending & Opacity", icon: "qrc:/qt/qml/Cernia/resources/icons/ic_blend.svg" },
        { id: "move", shortLabel: "Move", label: "Move & Transform", icon: "qrc:/qt/qml/Cernia/resources/icons/ic_move.svg" },
        { id: "edit", shortLabel: "Edit", label: "Edit Shape / Text", icon: "qrc:/qt/qml/Cernia/resources/icons/ic_shape.svg" },
        { id: "effects", shortLabel: "FX", label: "Effects", icon: "qrc:/qt/qml/Cernia/resources/icons/ic_fx.svg" },
        { id: "speed", shortLabel: "Speed", label: "Speed (0.05x - 4.00x)", icon: "qrc:/qt/qml/Cernia/resources/icons/ic_speed.svg" }
    ]

    function syncActivePaneForLeftTab(idx) {
        if (idx === 0) appController.setActivePane("mediaBin")
        else appController.setActivePane("timeline")
    }

    function applyTimelinePaneHeight() {
        if (!window.timelineExpanded) {
            timelinePane.SplitView.preferredHeight = Theme.transportBarHeight + Theme.timelineCollapsedHeight
        } else if (window.timelineMaximized) {
            timelinePane.SplitView.preferredHeight = Math.max(
                Theme.transportBarHeight + Theme.timelineHeight,
                Math.round(mainVSplit.height * 0.65))
        } else {
            timelinePane.SplitView.preferredHeight = Theme.transportBarHeight + window.savedTimelineHeight
        }
    }

    function saveCurrentWorkspaceLayout() {
        appController.saveWorkspaceLayout({
            windowX: window.savedWindowX,
            windowY: window.savedWindowY,
            windowWidth: window.savedWindowW,
            windowHeight: window.savedWindowH,
            windowMaximized: window.visibility === Window.Maximized,
            leftPanelWidth: Math.round(window.savedLeftPanelWidth),
            inspectorVisible: window.inspectorVisible,
            inspectorWidth: Math.round(window.savedInspectorWidth),
            timelineExpanded: window.timelineExpanded,
            timelineMaximized: window.timelineMaximized,
            timelineHeight: Math.round(window.savedTimelineHeight),
            leftTabIndex: window.leftTabIndex
        })
    }

    function toggleTimelineExpanded() {
        window.timelineExpanded = !window.timelineExpanded
        if (!window.timelineExpanded) window.timelineMaximized = false
        window.applyTimelinePaneHeight()
    }

    function toggleTimelineMaximized() {
        if (!window.timelineExpanded) window.timelineExpanded = true
        window.timelineMaximized = !window.timelineMaximized
        window.applyTimelinePaneHeight()
    }

    function toggleInspector() {
        if (window.inspectorVisible) {
            if (inspector.width >= 210) window.savedInspectorWidth = inspector.width
            window.inspectorVisible = false
        } else {
            window.inspectorVisible = true
            inspector.SplitView.preferredWidth = Math.max(210, window.savedInspectorWidth)
        }
    }

    function toggleFullscreen() {
        if (window.visibility === Window.FullScreen) {
            window.visibility = window.prevWindowVisibility
        } else {
            window.prevWindowVisibility = window.visibility
            window.visibility = Window.FullScreen
        }
    }

    function formatSpeedBadge(rate) {
        if (Math.abs(rate - Math.round(rate)) < 0.05) return Math.round(rate) + "x"
        return Number(rate).toFixed(1) + "x"
    }

    Component.onCompleted: {
        const lay = appController.loadWorkspaceLayout()
        if (lay.hasSaved) {
            const availW = Screen.desktopAvailableWidth
            const availH = Screen.desktopAvailableHeight
            const w = Math.min(lay.windowWidth, availW)
            const h = Math.min(lay.windowHeight, availH)
            window.savedWindowW = w
            window.savedWindowH = h
            window.savedWindowX = Math.max(0, Math.min(lay.windowX, availW - w))
            window.savedWindowY = Math.max(0, Math.min(lay.windowY, availH - h))
            window.width = window.savedWindowW
            window.height = window.savedWindowH
            window.x = window.savedWindowX
            window.y = window.savedWindowY
            window.visibility = lay.windowMaximized ? Window.Maximized : Window.Windowed
            window.savedLeftPanelWidth = lay.leftPanelWidth
            leftPanel.SplitView.preferredWidth = lay.leftPanelWidth
            window.inspectorVisible = lay.inspectorVisible
            window.savedInspectorWidth = lay.inspectorWidth
            inspector.SplitView.preferredWidth = lay.inspectorWidth
            window.timelineExpanded = lay.timelineExpanded
            window.timelineMaximized = lay.timelineMaximized
            window.savedTimelineHeight = lay.timelineHeight
            window.leftTabIndex = Math.max(0, Math.min(7, lay.leftTabIndex))
            window.applyTimelinePaneHeight()
        }
        window.layoutRestored = true
    }

    Shortcut { sequence: "F11"; context: Qt.ApplicationShortcut; enabled: !window.exportDialogOpen; onActivated: window.toggleFullscreen() }
    Shortcut { sequence: "Ctrl+Shift+O"; context: Qt.ApplicationShortcut; enabled: !window.typingInInput && !window.exportDialogOpen; onActivated: openProjectDialog.open() }
    Shortcut { sequence: "Ctrl+S"; context: Qt.ApplicationShortcut; enabled: appController.appMode === "editor" && !window.exportDialogOpen; onActivated: appController.saveCurrentProject() }
    Shortcut { sequence: "Ctrl+Shift+S"; context: Qt.ApplicationShortcut; enabled: appController.appMode === "editor" && !window.exportDialogOpen; onActivated: saveProjectAsDialog.open() }
    Shortcut { sequence: "Ctrl+E"; context: Qt.ApplicationShortcut; enabled: window.editorActive && !window.exportDialogOpen; onActivated: exportDialog.openFromEditor() }
    Shortcut { sequence: "Space"; context: Qt.ApplicationShortcut; enabled: window.editorActive && appController.canPlay && !window.exportDialogOpen; onActivated: appController.togglePlayPause() }
    Shortcut { sequence: "V"; context: Qt.ApplicationShortcut; enabled: window.editorActive && !window.exportDialogOpen; onActivated: appController.setEditTool("select") }
    Shortcut { sequence: "C"; context: Qt.ApplicationShortcut; enabled: window.editorActive && !window.exportDialogOpen; onActivated: appController.setEditTool("razor") }
    Shortcut { sequence: "T"; context: Qt.ApplicationShortcut; enabled: window.editorActive && !window.exportDialogOpen; onActivated: { if (appController.addTextClipAtPlayhead() > 0) window.leftTabIndex = 5 } }
    Shortcut { sequence: "J"; context: Qt.ApplicationShortcut; enabled: window.editorActive && appController.canPlay && !window.exportDialogOpen; onActivated: appController.shuttleReverse() }
    Shortcut { sequence: "K"; context: Qt.ApplicationShortcut; enabled: window.editorActive && appController.canPlay && !window.exportDialogOpen; onActivated: appController.shuttlePause() }
    Shortcut { sequence: "L"; context: Qt.ApplicationShortcut; enabled: window.editorActive && appController.canPlay && !window.exportDialogOpen; onActivated: appController.shuttleForward() }
    Shortcut { sequence: "Left"; context: Qt.ApplicationShortcut; enabled: window.editorActive && appController.canPlay && !window.exportDialogOpen; onActivated: appController.stepFrames(-1) }
    Shortcut { sequence: "Right"; context: Qt.ApplicationShortcut; enabled: window.editorActive && appController.canPlay && !window.exportDialogOpen; onActivated: appController.stepFrames(1) }
    Shortcut { sequence: "Shift+Left"; context: Qt.ApplicationShortcut; enabled: window.editorActive && appController.canPlay && !window.exportDialogOpen; onActivated: appController.stepFrames(-10) }
    Shortcut { sequence: "Shift+Right"; context: Qt.ApplicationShortcut; enabled: window.editorActive && appController.canPlay && !window.exportDialogOpen; onActivated: appController.stepFrames(10) }
    Shortcut { sequence: "Up"; context: Qt.ApplicationShortcut; enabled: window.editorActive && appController.timelineModel.count > 0 && !window.exportDialogOpen; onActivated: appController.jumpToPrevClipEdge() }
    Shortcut { sequence: "Down"; context: Qt.ApplicationShortcut; enabled: window.editorActive && appController.timelineModel.count > 0 && !window.exportDialogOpen; onActivated: appController.jumpToNextClipEdge() }
    Shortcut { sequence: "S"; context: Qt.ApplicationShortcut; enabled: window.editorActive && appController.timelineModel.count > 0 && !window.exportDialogOpen; onActivated: appController.splitAtPlayhead() }
    Shortcut { sequence: "Ctrl+K"; context: Qt.ApplicationShortcut; enabled: window.editorActive && appController.timelineModel.count > 0 && !window.exportDialogOpen; onActivated: appController.splitAtPlayhead() }
    Shortcut { sequence: "Ctrl+L"; context: Qt.ApplicationShortcut; enabled: window.editorActive && appController.selectedClipLinked && !window.exportDialogOpen; onActivated: appController.unlinkSelectedClip() }
    Shortcut { sequence: "Ctrl+Z"; context: Qt.ApplicationShortcut; enabled: window.editorActive && appController.timelineModel.canUndo && !window.exportDialogOpen; onActivated: appController.undo() }
    Shortcut { sequence: "Ctrl+Shift+Z"; context: Qt.ApplicationShortcut; enabled: window.editorActive && appController.timelineModel.canRedo && !window.exportDialogOpen; onActivated: appController.redo() }
    Shortcut { sequence: "Ctrl+Y"; context: Qt.ApplicationShortcut; enabled: window.editorActive && appController.timelineModel.canRedo && !window.exportDialogOpen; onActivated: appController.redo() }
    Shortcut { sequence: "Ctrl+C"; context: Qt.ApplicationShortcut; enabled: window.editorActive && appController.timelineModel.selectedClipId >= 0 && !window.exportDialogOpen; onActivated: appController.copySelectedClip() }
    Shortcut { sequence: "Ctrl+V"; context: Qt.ApplicationShortcut; enabled: window.editorActive && appController.timelineModel.hasClipboard && !window.exportDialogOpen; onActivated: appController.pasteAtPlayhead() }
    Shortcut { sequence: "Ctrl+D"; context: Qt.ApplicationShortcut; enabled: window.editorActive && appController.timelineModel.selectedClipId >= 0 && !window.exportDialogOpen; onActivated: appController.duplicateSelectedClip() }
    Shortcut { sequence: "\\"; context: Qt.ApplicationShortcut; enabled: window.editorActive && !window.exportDialogOpen; onActivated: timelineView.fitZoom() }
    Shortcut { sequence: "M"; context: Qt.ApplicationShortcut; enabled: window.editorActive && !window.exportDialogOpen; onActivated: appController.toggleMuteActive() }
    Shortcut { sequence: "Home"; context: Qt.ApplicationShortcut; enabled: window.editorActive && appController.canPlay && !window.exportDialogOpen; onActivated: appController.jumpToStart() }
    Shortcut { sequence: "End"; context: Qt.ApplicationShortcut; enabled: window.editorActive && appController.canPlay && !window.exportDialogOpen; onActivated: appController.jumpToEnd() }
    Shortcut { sequence: "Shift+Delete"; context: Qt.ApplicationShortcut; enabled: window.editorActive && !window.exportDialogOpen; onActivated: appController.rippleDeleteSelected() }
    Shortcut { sequence: "Delete"; context: Qt.ApplicationShortcut; enabled: window.editorActive && !window.exportDialogOpen; onActivated: appController.deleteActiveSelection() }
    Shortcut { sequence: "Backspace"; context: Qt.ApplicationShortcut; enabled: window.editorActive && !window.exportDialogOpen; onActivated: appController.deleteActiveSelection() }

    SequenceSettingsDialog {
        id: sequenceSettingsDialog
        onSettingsApplied: (w, h, fps, bg) => appController.setSequenceSettings(w, h, fps, bg)
        onProjectCreated: (name, w, h, fps, bg, saveDir, rem) => appController.createNewProject(name, w, h, fps, bg, saveDir, rem)
    }

    ExportDialog {
        id: exportDialog
    }

    EffectBrowserDialog {
        id: effectBrowserDialog
        onEffectChosen: (fxType) => appController.addSelectedLayerEffect(fxType)
    }

    Popup {
        id: shortcutsPopup
        anchors.centerIn: Overlay.overlay
        width: 380
        padding: Theme.spaceMd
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

        background: Rectangle {
            color: Theme.bgPopover
            radius: Theme.radiusMd
            border.width: 1
            border.color: Theme.borderStrong
        }

        contentItem: Column {
            spacing: 6
            Text {
                text: "KEYBOARD SHORTCUTS"
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontSizeXs
                font.weight: Font.DemiBold
                font.letterSpacing: 0.6
                color: Theme.accentText
            }
            InfoRow { label: "Space / K"; value: "Play or Pause"; monospace: false; labelWidth: 118 }
            InfoRow { label: "J / L"; value: "Reverse / Forward (1x, 2x)"; monospace: false; labelWidth: 118 }
            InfoRow { label: "Left / Right"; value: "Step -1 / +1 frame (Shift: 10)"; monospace: false; labelWidth: 118 }
            InfoRow { label: "Up / Down"; value: "Previous / Next clip edge"; monospace: false; labelWidth: 118 }
            InfoRow { label: "V / C"; value: "Select / Razor tool"; monospace: false; labelWidth: 118 }
            InfoRow { label: "S / Ctrl+K"; value: "Split clip at playhead"; monospace: false; labelWidth: 118 }
            InfoRow { label: "Ctrl+L"; value: "Unlink Audio & Video"; monospace: false; labelWidth: 118 }
            InfoRow { label: "Del / Shift+Del"; value: "Delete / Ripple Delete"; monospace: false; labelWidth: 118 }
            InfoRow { label: "Ctrl+Z / Shift+Z"; value: "Undo / Redo (Ctrl+Y)"; monospace: false; labelWidth: 118 }
            InfoRow { label: "Ctrl+C / V / D"; value: "Copy / Paste / Duplicate"; monospace: false; labelWidth: 118 }
            InfoRow { label: "M"; value: "Mute active track / Source"; monospace: false; labelWidth: 118 }
            InfoRow { label: "\\"; value: "Fit timeline to view"; monospace: false; labelWidth: 118 }
            InfoRow { label: "F11"; value: "Toggle fullscreen"; monospace: false; labelWidth: 118 }
        }
    }

    FileDialog {
        id: fileDialog
        title: "Import Video"
        nameFilters: ["Media files (*.mp4 *.mkv *.mov *.avi *.webm *.m4v *.ts *.flv *.mp3 *.wav *.aac *.flac *.ogg)", "All files (*)"]
        onAccepted: appController.openFileUrl(selectedFile)
    }

    FileDialog {
        id: replaceMediaDialog
        title: "Replace Layer Image or Video"
        nameFilters: ["Media files (*.mp4 *.mov *.mkv *.webm *.avi *.png *.jpg *.jpeg *.webp *.bmp)", "All files (*)"]
        onAccepted: appController.replaceSelectedClipMedia(selectedFile)
    }

    FileDialog {
        id: openProjectDialog
        title: "Open Cernia Project"
        nameFilters: ["Cernia projects (*.cernia)", "All files (*)"]
        onAccepted: appController.openProjectUrl(selectedFile)
    }

    FileDialog {
        id: saveProjectAsDialog
        title: "Save Project As"
        fileMode: FileDialog.SaveFile
        defaultSuffix: "cernia"
        nameFilters: ["Cernia projects (*.cernia)"]
        onAccepted: appController.saveCurrentProjectAs(selectedFile)
    }

    FileDialog {
        id: relinkDialog
        title: "Relink Missing Media"
        nameFilters: ["Media files (*.mp4 *.mkv *.mov *.avi *.webm *.m4v *.ts *.flv *.mp3 *.wav *.aac *.flac *.ogg)", "All files (*)"]
        onAccepted: {
            if (window.relinkTargetIndex >= 0) {
                appController.relinkMediaItem(window.relinkTargetIndex, selectedFile)
                window.relinkTargetIndex = -1
            }
        }
    }

    ProjectHubView {
        id: projectHubView
        anchors.fill: parent
        opacity: appController.appMode === "hub" ? 1.0 : 0.0
        visible: opacity > 0.01
        enabled: appController.appMode === "hub"
        Behavior on opacity { NumberAnimation { duration: Theme.animPopup; easing.type: Theme.animEase } }
        onNewProjectRequested: sequenceSettingsDialog.openForCreate(
            "Untitled Project",
            appController.sequenceWidth,
            appController.sequenceHeight,
            appController.sequenceFps,
            appController.sequenceBackground,
            appController.defaultProjectsRoot)
        onOpenProjectRequested: openProjectDialog.open()
        onExportVideoRequested: (projectFilePath) => exportDialog.openFromProject(projectFilePath)
    }

    Rectangle {
        id: dragProxy
        property string mediaPath: ""
        property string mediaName: ""
        property bool mediaIsAudioOnly: false

        parent: window.contentItem
        z: 200
        visible: Drag.active
        width: 180
        height: 30
        radius: Theme.radiusSm
        color: Theme.bgPopover
        border.width: 1
        border.color: Theme.accent

        Drag.dragType: Drag.Internal
        Drag.keys: ["application/x-cernia-media-path"]
        Drag.hotSpot.x: width * 0.5
        Drag.hotSpot.y: height * 0.5

        Text {
            anchors.fill: parent
            anchors.leftMargin: Theme.spaceSm
            anchors.rightMargin: Theme.spaceSm
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideMiddle
            text: dragProxy.mediaName
            font.family: Theme.fontSans
            font.pixelSize: Theme.fontSizeXs
            font.weight: Font.Medium
            color: Theme.accentText
        }
    }

    ColumnLayout {
        anchors.fill: parent
        opacity: appController.appMode === "editor" ? 1.0 : 0.0
        visible: opacity > 0.01
        enabled: appController.appMode === "editor"
        Behavior on opacity { NumberAnimation { duration: Theme.animPopup; easing.type: Theme.animEase } }
        spacing: 0

        Rectangle {
            id: topBar
            Layout.fillWidth: true
            Layout.preferredHeight: Theme.topBarHeight
            color: Theme.bgTopBar

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Theme.spaceMd
                anchors.rightMargin: Theme.spaceMd
                spacing: Theme.spaceSm

                AppButton {
                    implicitWidth: 28
                    implicitHeight: 28
                    iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_home.svg"
                    iconSize: 14
                    variant: "ghost"
                    tooltipText: "Back to Project Hub"
                    onClicked: appController.goHome()
                }

                Rectangle {
                    Layout.preferredWidth: 26
                    Layout.preferredHeight: 26
                    radius: Theme.radiusSm
                    color: Theme.bgRecessed
                    border.width: 1
                    border.color: Theme.borderStrong

                    Image {
                        anchors.centerIn: parent
                        width: 16
                        height: 16
                        source: "qrc:/qt/qml/Cernia/resources/icons/cernia_logo.svg"
                        sourceSize.width: 32
                        sourceSize.height: 32
                        fillMode: Image.PreserveAspectFit
                    }
                }

                Text {
                    text: "Cernia"
                    font.family: Theme.fontDisplay
                    font.pixelSize: Theme.fontSizeTitle
                    font.weight: Font.Bold
                    color: Theme.textPrimary
                }

                AppButton {
                    implicitWidth: 26
                    implicitHeight: 26
                    iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_save.svg"
                    iconSize: 13
                    variant: "ghost"
                    activeTone: appController.isDirty ? "accent" : ""
                    tooltipText: "Save Project (Ctrl+S / Ctrl+Shift+S Save As)"
                    onClicked: appController.saveCurrentProject()
                }

                Text {
                    visible: appController.saveStatusText.length > 0
                    text: appController.saveStatusText
                    font.family: Theme.fontSans
                    font.pixelSize: Theme.fontSizeXs
                    color: appController.saveStatusText === "Save failed" ? Theme.dangerText : Theme.textDisabled
                }

                Item { Layout.fillWidth: true }

                StatusBadge {
                    id: hwBadge
                    text: appController.encoderBackend
                    tone: appController.nvencReady ? "ok" : "warn"

                    MouseArea {
                        id: hwBadgeMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: hwPopup.opened ? hwPopup.close() : hwPopup.open()
                    }

                    ToolTip.visible: hwBadgeMouse.containsMouse && !hwPopup.opened
                    ToolTip.text: "Hardware & engine details"

                    Popup {
                        id: hwPopup
                        x: hwBadge.width - width
                        y: hwBadge.height + 6
                        width: 320
                        padding: Theme.spaceMd
                        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

                        background: Rectangle {
                            color: Theme.bgPopover
                            radius: Theme.radiusMd
                            border.width: 1
                            border.color: Theme.borderStrong
                        }

                        contentItem: Column {
                            spacing: Theme.spaceSm

                            Text {
                                text: "HARDWARE & ENGINE"
                                font.family: Theme.fontSans
                                font.pixelSize: Theme.fontSizeXs
                                font.weight: Font.DemiBold
                                font.letterSpacing: 0.5
                                color: Theme.accentText
                            }

                            InfoRow { label: "Encoder"; value: appController.encoderBackend; labelWidth: 72 }
                            InfoRow { label: "Probe"; value: appController.encoderDetail; monospace: false; labelWidth: 72 }
                            InfoRow { label: "GPU"; value: appController.gpuAdapterName; monospace: false; labelWidth: 72 }
                            InfoRow { label: "Renderer"; value: appController.renderBackendName; monospace: false; labelWidth: 72 }
                            InfoRow { label: "Audio"; value: appController.audioBackendName; monospace: false; labelWidth: 72 }
                        }
                    }
                }

                AppButton {
                    implicitWidth: 28
                    implicitHeight: 28
                    iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_panel_right.svg"
                    iconSize: 14
                    variant: "ghost"
                    activeTone: window.inspectorVisible ? "accent" : ""
                    tooltipText: window.inspectorVisible ? "Hide Inspector" : "Show Inspector"
                    onClicked: window.toggleInspector()
                }

                AppButton {
                    text: "Export"
                    iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_export.svg"
                    iconSize: 13
                    variant: "primary"
                    tooltipText: "Export Video (Ctrl+E)"
                    onClicked: exportDialog.openFromEditor()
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

        SplitView {
            id: mainVSplit
            Layout.fillWidth: true
            Layout.fillHeight: true
            orientation: Qt.Vertical
            clip: true

            handle: Item {
                implicitHeight: Theme.splitTimelineHandleHitSize
                HoverHandler { id: vHandleHover; cursorShape: Qt.SplitVCursor }
                SplitHandle.onPressedChanged: {
                    if (SplitHandle.pressed) window.timelineMaximized = false
                }

                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    height: 1
                    color: vHandleHover.hovered || SplitHandle.pressed ? Theme.accent : Theme.borderSubtle
                    Behavior on color { ColorAnimation { duration: Theme.animFast } }
                }

                Rectangle {
                    anchors.centerIn: parent
                    width: 34
                    height: 3
                    radius: 2
                    color: vHandleHover.hovered || SplitHandle.pressed ? Theme.accent : Theme.borderStrong
                }
            }

            SplitView {
                id: topHSplit
                Layout.fillWidth: true
                SplitView.fillHeight: true
                SplitView.minimumHeight: 140
                orientation: Qt.Horizontal
                clip: true

                handle: Item {
                    implicitWidth: Theme.splitHandleHitSize
                    HoverHandler { id: hHandleHover; cursorShape: Qt.SplitHCursor }

                    Rectangle {
                        anchors.top: parent.top
                        anchors.bottom: parent.bottom
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: 1
                        color: hHandleHover.hovered || SplitHandle.pressed ? Theme.accent : Theme.borderSubtle
                        Behavior on color { ColorAnimation { duration: Theme.animFast } }
                    }
                }

                Rectangle {
                    id: leftPanel
                    SplitView.preferredWidth: Theme.leftPanelWidth
                    SplitView.minimumWidth: 210
                    SplitView.maximumWidth: Math.max(260, Math.round(topHSplit.width * 0.5))
                    color: Theme.bgSurface
                    clip: true
                    onWidthChanged: {
                        if (window.layoutRestored && appController.appMode === "editor" && width >= 180) window.savedLeftPanelWidth = width
                        layoutSaveTimer.restart()
                    }

                    readonly property bool isActivePane: (window.leftTabIndex === 0 && appController.activePane === "mediaBin") ||
                                                       (window.leftTabIndex > 0 && appController.activePane === "timeline")

                    Rectangle {
                        id: leftTabBar
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        height: 40
                        color: Theme.timelineRulerBg

                        Rectangle {
                            opacity: leftPanel.isActivePane ? 1.0 : 0.0
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            height: 1
                            color: Theme.accent
                            Behavior on opacity { NumberAnimation { duration: Theme.animNormal; easing.type: Theme.animEase } }
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 4
                            anchors.rightMargin: 4
                            spacing: 2

                            Repeater {
                                model: window.leftTabs

                                Item {
                                    id: tabBtn
                                    required property int index
                                    required property var modelData
                                    readonly property bool selected: window.leftTabIndex === index
                                    clip: true

                                    ToolTip.visible: tabMouse.containsMouse
                                    ToolTip.text: tabBtn.modelData.label

                                    Layout.fillWidth: true
                                    Layout.fillHeight: true

                                    Rectangle {
                                        anchors.fill: parent
                                        anchors.topMargin: 3
                                        anchors.bottomMargin: 3
                                        radius: Theme.radiusXs
                                        color: tabBtn.selected
                                            ? Theme.bgSurface
                                            : (tabMouse.containsMouse ? Theme.bgSurfaceHover : "transparent")
                                        Behavior on color { ColorAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }
                                    }

                                    RowLayout {
                                        anchors.centerIn: parent
                                        width: Math.min(implicitWidth, tabBtn.width - 8)
                                        spacing: 4

                                        Image {
                                            Layout.alignment: Qt.AlignVCenter
                                            Layout.preferredWidth: 16
                                            Layout.preferredHeight: 16
                                            source: tabBtn.modelData.icon
                                            sourceSize.width: 32
                                            sourceSize.height: 32
                                            opacity: tabBtn.selected ? 1.0 : 0.65
                                        }

                                        Text {
                                            visible: tabBtn.width >= 66
                                            Layout.alignment: Qt.AlignVCenter
                                            Layout.fillWidth: true
                                            text: tabBtn.modelData.shortLabel
                                            elide: Text.ElideRight
                                            font.family: Theme.fontSans
                                            font.pixelSize: Theme.fontSizeXs
                                            font.weight: tabBtn.selected ? Font.DemiBold : Font.Medium
                                            color: tabBtn.selected ? Theme.textPrimary : Theme.textMuted
                                            Behavior on color { ColorAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }
                                        }
                                    }

                                    Rectangle {
                                        opacity: tabBtn.selected ? 1.0 : 0.0
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.bottom: parent.bottom
                                        anchors.leftMargin: 6
                                        anchors.rightMargin: 6
                                        height: 2
                                        color: Theme.accent
                                        Behavior on opacity { NumberAnimation { duration: Theme.animNormal; easing.type: Theme.animEase } }
                                    }

                                    MouseArea {
                                        id: tabMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: {
                                            window.leftTabIndex = tabBtn.index
                                            window.syncActivePaneForLeftTab(tabBtn.index)
                                        }
                                    }
                                }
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

                    StackLayout {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: leftTabBar.bottom
                        anchors.bottom: parent.bottom
                        currentIndex: window.leftTabIndex === 0 ? 0 : 1
                        clip: true

                        // Tab 0: Media Bin
                        Item {
                            id: mediaBinPage
                            clip: true

                            TapHandler {
                                onPressedChanged: {
                                    if (pressed) appController.setActivePane("mediaBin")
                                }
                            }

                            DropArea {
                                id: binExternalDrop
                                anchors.fill: parent
                                onEntered: (drag) => {
                                    if (drag.hasUrls) drag.accept(Qt.CopyAction)
                                    else drag.accepted = false
                                }
                                onDropped: (drop) => {
                                    if (drop.hasUrls && drop.urls.length > 0) {
                                        for (let i = 0; i < drop.urls.length; ++i) {
                                            appController.openFileUrl(drop.urls[i])
                                        }
                                        drop.acceptProposedAction()
                                    }
                                }
                            }

                            ColumnLayout {
                                anchors.fill: parent
                                anchors.margins: Theme.spaceSm
                                spacing: Theme.spaceSm

                                RowLayout {
                                    Layout.fillWidth: true
                                    Text {
                                        Layout.fillWidth: true
                                        text: appController.mediaBinItems.length > 0
                                            ? (appController.mediaBinItems.length + (appController.mediaBinItems.length === 1 ? " item" : " items"))
                                            : "MEDIA BIN"
                                        font.family: Theme.fontSans
                                        font.pixelSize: Theme.fontSizeXs
                                        font.weight: Font.DemiBold
                                        font.letterSpacing: 0.4
                                        color: Theme.textMuted
                                    }

                                    AppButton {
                                        implicitHeight: 24
                                        iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_import.svg"
                                        iconSize: 12
                                        text: "Import"
                                        variant: "secondary"
                                        tooltipText: "Import video file"
                                        onClicked: fileDialog.open()
                                    }
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: Theme.spaceXs

                                    Repeater {
                                        model: [
                                            { label: "Text", kind: "text" },
                                            { label: "Rect", kind: "rect" },
                                            { label: "Circle", kind: "ellipse" },
                                            { label: "Star", kind: "star" }
                                        ]

                                        AppButton {
                                            required property var modelData
                                            Layout.fillWidth: true
                                            Layout.preferredHeight: 26
                                            iconSource: modelData.kind === "text"
                                                ? "qrc:/qt/qml/Cernia/resources/icons/ic_text.svg"
                                                : "qrc:/qt/qml/Cernia/resources/icons/ic_shape.svg"
                                            iconSize: 12
                                            text: modelData.label
                                            variant: "secondary"
                                            onClicked: {
                                                appController.setActivePane("timeline")
                                                const newId = modelData.kind === "text"
                                                    ? appController.addTextClipAtPlayhead()
                                                    : appController.addShapeClipAtPlayhead(modelData.kind)
                                                if (newId > 0) {
                                                    window.leftTabIndex = modelData.kind === "text" ? 5 : 4
                                                }
                                            }
                                        }
                                    }
                                }

                                Rectangle {
                                    id: binDropzone
                                    visible: appController.mediaBinItems.length === 0
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: Math.max(56, Math.min(112, mediaBinPage.height - 52))
                                    radius: Theme.radiusLg
                                    color: binDropMouse.containsMouse || binExternalDrop.containsDrag ? Theme.bgSurfaceHover : Theme.bgRecessed
                                    border.width: 1
                                    border.color: binDropMouse.containsMouse || binExternalDrop.containsDrag ? Theme.accent : Theme.borderStrong
                                    clip: true

                                    Column {
                                        anchors.centerIn: parent
                                        width: parent.width - Theme.spaceLg
                                        spacing: Theme.spaceXs

                                        Text {
                                            width: parent.width
                                            horizontalAlignment: Text.AlignHCenter
                                            text: "Drop video file here"
                                            elide: Text.ElideRight
                                            font.family: Theme.fontSans
                                            font.pixelSize: Theme.fontSizeSm
                                            font.weight: Font.Medium
                                            color: Theme.textPrimary
                                        }

                                        Text {
                                            visible: binDropzone.height >= 72
                                            width: parent.width
                                            horizontalAlignment: Text.AlignHCenter
                                            text: "or click Import above"
                                            elide: Text.ElideRight
                                            font.family: Theme.fontSans
                                            font.pixelSize: Theme.fontSizeXs
                                            color: Theme.textMuted
                                        }
                                    }

                                    MouseArea {
                                        id: binDropMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: fileDialog.open()
                                    }
                                }

                                Rectangle {
                                    visible: appController.errorMessage.length > 0
                                    Layout.fillWidth: true
                                    implicitHeight: errText.implicitHeight + Theme.spaceSm * 2
                                    radius: Theme.radiusMd
                                    color: Theme.dangerSoft
                                    border.width: 1
                                    border.color: Theme.dangerBorder

                                    Text {
                                        id: errText
                                        anchors.fill: parent
                                        anchors.margins: Theme.spaceSm
                                        text: appController.errorMessage
                                        wrapMode: Text.WordWrap
                                        font.family: Theme.fontSans
                                        font.pixelSize: Theme.fontSizeXs
                                        color: Theme.dangerText
                                    }
                                }

                                ListView {
                                    id: binList
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    clip: true
                                    spacing: Theme.spaceSm
                                    model: appController.mediaBinItems

                                    ScrollBar.vertical: ScrollBar {
                                        id: binScrollBar
                                        policy: ScrollBar.AsNeeded
                                        width: 6
                                        contentItem: Rectangle {
                                            radius: 3
                                            color: parent.pressed || parent.hovered ? Theme.scrollThumbHover : Theme.scrollThumb
                                        }
                                        background: Item {}
                                    }

                                    delegate: Rectangle {
                                        id: binCard
                                        required property int index
                                        required property var modelData

                                        readonly property bool selected: index === appController.selectedBinIndex

                                        width: Math.max(120, binList.width - (binScrollBar.visible ? 10 : 0))
                                        implicitHeight: 54
                                        radius: Theme.radiusMd
                                        color: binCard.modelData.missing
                                            ? Theme.warnSoft
                                            : (selected ? Theme.bgSurfaceHover : Theme.bgRecessed)
                                        border.width: 1
                                        border.color: binCard.modelData.missing
                                            ? Theme.warnBorder
                                            : (selected ? Theme.accentBorder : Theme.borderSubtle)

                                        MouseArea {
                                            id: cardDragArea
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            preventStealing: true
                                            cursorShape: pressed ? Qt.ClosedHandCursor : Qt.PointingHandCursor
                                            property point pressPos: Qt.point(0, 0)
                                            property bool dragging: false

                                            onPressed: (mouse) => {
                                                pressPos = Qt.point(mouse.x, mouse.y)
                                                dragging = false
                                                appController.selectBinItem(binCard.index)
                                            }

                                            onPositionChanged: (mouse) => {
                                                if (!pressed || (!binCard.modelData.hasVideo && !binCard.modelData.hasAudio)) return
                                                const dx = Math.abs(mouse.x - pressPos.x)
                                                const dy = Math.abs(mouse.y - pressPos.y)
                                                if (!dragging && (dx > 6 || dy > 6)) {
                                                    dragging = true
                                                    const pt = cardDragArea.mapToItem(window.contentItem, mouse.x, mouse.y)
                                                    dragProxy.mediaPath = binCard.modelData.filePath
                                                    dragProxy.mediaName = binCard.modelData.fileName
                                                    dragProxy.mediaIsAudioOnly = !binCard.modelData.hasVideo && binCard.modelData.hasAudio
                                                    dragProxy.x = pt.x - dragProxy.width * 0.5
                                                    dragProxy.y = pt.y - dragProxy.height * 0.5
                                                    dragProxy.Drag.active = true
                                                }
                                                if (dragging) {
                                                    const pt2 = cardDragArea.mapToItem(window.contentItem, mouse.x, mouse.y)
                                                    dragProxy.x = pt2.x - dragProxy.width * 0.5
                                                    dragProxy.y = pt2.y - dragProxy.height * 0.5
                                                }
                                            }

                                            onReleased: {
                                                if (dragging) {
                                                    dragProxy.Drag.drop()
                                                    dragProxy.Drag.active = false
                                                    dragging = false
                                                }
                                            }

                                            onCanceled: {
                                                if (dragging) {
                                                    dragProxy.Drag.active = false
                                                    dragging = false
                                                }
                                            }
                                        }

                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.leftMargin: 6
                                            anchors.rightMargin: 6
                                            spacing: 6

                                            Rectangle {
                                                Layout.preferredWidth: 56
                                                Layout.preferredHeight: 32
                                                radius: Theme.radiusXs
                                                color: Theme.bgStageFrame
                                                border.width: 1
                                                border.color: Theme.borderSubtle
                                                clip: true

                                                Image {
                                                    anchors.fill: parent
                                                    visible: !binCard.modelData.missing
                                                    source: binCard.modelData.thumbnailUrl || ""
                                                    fillMode: Image.PreserveAspectCrop
                                                    asynchronous: true
                                                    cache: false
                                                }

                                                Image {
                                                    anchors.centerIn: parent
                                                    visible: !!binCard.modelData.missing
                                                    width: 16
                                                    height: 16
                                                    source: "qrc:/qt/qml/Cernia/resources/icons/ic_alert.svg"
                                                    sourceSize.width: 32
                                                    sourceSize.height: 32
                                                }
                                            }

                                            ColumnLayout {
                                                Layout.fillWidth: true
                                                spacing: 2

                                                Text {
                                                    Layout.fillWidth: true
                                                    text: binCard.modelData.fileName
                                                    elide: Text.ElideMiddle
                                                    font.family: Theme.fontSans
                                                    font.pixelSize: Theme.fontSizeXs
                                                    font.weight: Font.DemiBold
                                                    color: binCard.modelData.missing ? Theme.warnText : Theme.textPrimary
                                                }

                                                Text {
                                                    Layout.fillWidth: true
                                                    text: binCard.modelData.missing
                                                        ? "Missing file"
                                                        : (binCard.modelData.durationText + " | " + binCard.modelData.fileSizeText)
                                                    elide: Text.ElideRight
                                                    font.family: Theme.fontMono
                                                    font.pixelSize: 10
                                                    color: binCard.modelData.missing ? Theme.warnText : Theme.textMuted
                                                }
                                            }

                                            AppButton {
                                                visible: !!binCard.modelData.missing
                                                implicitHeight: 22
                                                leftPadding: 6
                                                rightPadding: 6
                                                text: "Relink"
                                                variant: "secondary"
                                                activeTone: "warn"
                                                tooltipText: "Missing: " + binCard.modelData.filePath
                                                onClicked: {
                                                    window.relinkTargetIndex = binCard.index
                                                    relinkDialog.open()
                                                }
                                            }

                                            AppButton {
                                                visible: binCard.modelData.hasVideo && !binCard.modelData.missing
                                                Layout.preferredWidth: 24
                                                Layout.preferredHeight: 24
                                                Layout.alignment: Qt.AlignVCenter
                                                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_plus.svg"
                                                iconSize: 12
                                                variant: "ghost"
                                                tooltipText: "Add to Timeline"
                                                onClicked: appController.addBinItemToTimeline(binCard.index)
                                            }

                                            AppButton {
                                                Layout.preferredWidth: 24
                                                Layout.preferredHeight: 24
                                                Layout.alignment: Qt.AlignVCenter
                                                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_close.svg"
                                                iconSize: 12
                                                variant: "ghost"
                                                tooltipText: "Remove from Media Bin (Del)"
                                                onClicked: appController.removeBinItem(binCard.index)
                                            }
                                        }
                                    }
                                }
                            }

                            Rectangle {
                                visible: binExternalDrop.containsDrag && appController.mediaBinItems.length > 0
                                anchors.fill: parent
                                color: Theme.accentSoft
                                border.width: 1
                                border.color: Theme.accent
                            }
                        }

                        // Tab 1: Layer Inspector
                        Flickable {
                            id: layerInspectorFlick
                            clip: true
                            contentHeight: layerInspectorCol.implicitHeight + Theme.spaceLg * 2
                            boundsBehavior: Flickable.StopAtBounds

                            TapHandler {
                                onPressedChanged: {
                                    if (pressed) appController.setActivePane("timeline")
                                }
                            }

                            ScrollBar.vertical: ScrollBar {
                                policy: ScrollBar.AsNeeded
                                width: 6
                                contentItem: Rectangle {
                                    radius: 3
                                    color: parent.pressed || parent.hovered ? Theme.scrollThumbHover : Theme.scrollThumb
                                }
                                background: Item {}
                            }

                            ColumnLayout {
                                id: layerInspectorCol
                                width: Math.max(120, layerInspectorFlick.width - Theme.spaceMd * 2)
                                x: Theme.spaceMd
                                y: Theme.spaceMd
                                spacing: Theme.spaceSm

                                Text {
                                    visible: appController.timelineModel.selectedClipId < 0
                                    Layout.fillWidth: true
                                    Layout.topMargin: Theme.spaceMd
                                    horizontalAlignment: Text.AlignHCenter
                                    wrapMode: Text.WordWrap
                                    text: "Select a layer on the Timeline to edit"
                                    font.family: Theme.fontSans
                                    font.pixelSize: Theme.fontSizeXs
                                    color: Theme.textMuted
                                }

                                RowLayout {
                                    visible: appController.timelineModel.selectedClipId >= 0
                                    Layout.fillWidth: true
                                    spacing: 4

                                    Image {
                                        Layout.preferredWidth: 14
                                        Layout.preferredHeight: 14
                                        source: appController.selectedClipIsAudio
                                            ? "qrc:/qt/qml/Cernia/resources/icons/ic_volume.svg"
                                            : (appController.selectedClipIsText
                                                ? "qrc:/qt/qml/Cernia/resources/icons/ic_text.svg"
                                                : (appController.selectedClipIsShape
                                                    ? "qrc:/qt/qml/Cernia/resources/icons/ic_shape.svg"
                                                    : "qrc:/qt/qml/Cernia/resources/icons/ic_video.svg"))
                                        sourceSize.width: 28
                                        sourceSize.height: 28
                                    }

                                    Text {
                                        Layout.fillWidth: true
                                        text: appController.selectedClipName
                                        elide: Text.ElideMiddle
                                        font.family: Theme.fontSans
                                        font.pixelSize: Theme.fontSizeXs
                                        font.weight: Font.DemiBold
                                        color: Theme.textPrimary
                                    }

                                    AppButton {
                                        implicitWidth: 24
                                        implicitHeight: 22
                                        iconSize: 12
                                        variant: "ghost"
                                        iconSource: appController.selectedClipIsAudio
                                            ? (appController.selectedClipLayerMuted
                                                ? "qrc:/qt/qml/Cernia/resources/icons/ic_volume_off.svg"
                                                : "qrc:/qt/qml/Cernia/resources/icons/ic_volume.svg")
                                            : (appController.selectedClipLayerVisible
                                                ? "qrc:/qt/qml/Cernia/resources/icons/ic_eye.svg"
                                                : "qrc:/qt/qml/Cernia/resources/icons/ic_eye_off.svg")
                                        activeTone: (appController.selectedClipIsAudio
                                            ? appController.selectedClipLayerMuted
                                            : !appController.selectedClipLayerVisible) ? "warn" : ""
                                        tooltipText: appController.selectedClipIsAudio
                                            ? (appController.selectedClipLayerMuted ? "Unmute Layer" : "Mute Layer")
                                            : (appController.selectedClipLayerVisible ? "Hide Layer" : "Show Layer")
                                        onClicked: {
                                            const clipId = appController.timelineModel.selectedClipId
                                            if (appController.selectedClipIsAudio)
                                                appController.setLayerMuted(clipId, !appController.selectedClipLayerMuted)
                                            else
                                                appController.setLayerVisible(clipId, !appController.selectedClipLayerVisible)
                                        }
                                    }

                                    AppButton {
                                        implicitWidth: 22
                                        implicitHeight: 22
                                        iconSource: appController.selectedClipLayerLocked
                                            ? "qrc:/qt/qml/Cernia/resources/icons/ic_lock.svg"
                                            : "qrc:/qt/qml/Cernia/resources/icons/ic_unlock.svg"
                                        iconSize: 12
                                        variant: "ghost"
                                        activeTone: appController.selectedClipLayerLocked ? "warn" : ""
                                        tooltipText: appController.selectedClipLayerLocked ? "Unlock Layer" : "Lock Layer"
                                        onClicked: appController.setLayerLocked(
                                            appController.timelineModel.selectedClipId,
                                            !appController.selectedClipLayerLocked)
                                    }

                                    AppButton {
                                        implicitHeight: 22
                                        iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_reset.svg"
                                        iconSize: 11
                                        text: "Reset"
                                        variant: "ghost"
                                        tooltipText: "Reset Transform"
                                        onClicked: appController.resetSelectedClipTransform()
                                    }
                                }

                                Rectangle {
                                    visible: appController.timelineModel.selectedClipId >= 0
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 1
                                    color: Theme.borderSubtle
                                }

                                ColumnLayout {
                                    visible: window.leftTabIndex === 1 && appController.timelineModel.selectedClipId >= 0
                                    Layout.fillWidth: true
                                    spacing: Theme.spaceSm

                                    ColumnLayout {
                                        visible: !appController.selectedClipIsAudio
                                        Layout.fillWidth: true
                                        spacing: Theme.spaceSm

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 4

                                            AppButton {
                                                visible: !appController.selectedClipIsText && !appController.selectedClipIsShape
                                                Layout.fillWidth: true
                                                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_video.svg"
                                                iconSize: 14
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
                                                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_fill_empty.svg"
                                                iconSize: 14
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
                                                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_fill_solid.svg"
                                                iconSize: 14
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
                                                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_fill_gradient.svg"
                                                iconSize: 14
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
                                            onClicked: replaceMediaDialog.open()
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
                                        visible: appController.selectedClipIsAudio
                                        Layout.fillWidth: true
                                        wrapMode: Text.WordWrap
                                        text: "Color & Fill does not apply to Audio layers"
                                        font.family: Theme.fontSans
                                        font.pixelSize: Theme.fontSizeXs
                                        color: Theme.textMuted
                                    }
                                }

                                ColumnLayout {
                                    visible: window.leftTabIndex === 2 && appController.timelineModel.selectedClipId >= 0
                                    Layout.fillWidth: true
                                    spacing: Theme.spaceSm

                                    ColumnLayout {
                                        visible: !appController.selectedClipIsAudio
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
                                        visible: appController.selectedClipIsAudio
                                        Layout.fillWidth: true
                                        wrapMode: Text.WordWrap
                                        text: "Border & Shadow does not apply to Audio layers"
                                        font.family: Theme.fontSans
                                        font.pixelSize: Theme.fontSizeXs
                                        color: Theme.textMuted
                                    }
                                }

                                ColumnLayout {
                                    visible: window.leftTabIndex === 3 && appController.timelineModel.selectedClipId >= 0
                                    Layout.fillWidth: true
                                    spacing: Theme.spaceSm

                                    AppSlider {
                                        Layout.fillWidth: true
                                        label: "Opacity"
                                        keyframeProp: "opacity"
                                        from: 0
                                        to: 1
                                        value: appController.selectedClipOpacity
                                        defaultValue: 1.0
                                        displayMultiplier: 100
                                        decimals: 0
                                        suffix: "%"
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
                                            appController.selectedClipPivotY,
                                            v,
                                            appController.selectedClipBlendMode,
                                            commit)
                                    }

                                    Text {
                                        Layout.topMargin: Theme.spaceSm
                                        text: "BLEND MODE"
                                        font.family: Theme.fontSans
                                        font.pixelSize: Theme.fontSizeXs
                                        font.weight: Font.DemiBold
                                        font.letterSpacing: 0.6
                                        color: Theme.accentText
                                    }

                                    GridLayout {
                                        Layout.fillWidth: true
                                        columns: 2
                                        columnSpacing: 6
                                        rowSpacing: 6

                                        Repeater {
                                            model: [
                                                { label: "Normal", value: "normal" },
                                                { label: "Multiply", value: "multiply" },
                                                { label: "Screen", value: "screen" },
                                                { label: "Overlay", value: "overlay" },
                                                { label: "Darken", value: "darken" },
                                                { label: "Lighten", value: "lighten" },
                                                { label: "Add", value: "add" },
                                                { label: "Difference", value: "difference" }
                                            ]

                                            AppButton {
                                                required property var modelData
                                                Layout.fillWidth: true
                                                Layout.preferredHeight: 26
                                                text: modelData.label
                                                activeTone: appController.selectedClipBlendMode === modelData.value ? "accent" : ""
                                                onClicked: appController.setSelectedLayerTransform(
                                                    appController.selectedClipScale,
                                                    appController.selectedClipScaleY,
                                                    appController.selectedClipScaleLinked,
                                                    appController.selectedClipOffsetX,
                                                    appController.selectedClipOffsetY,
                                                    appController.selectedClipRotationDeg,
                                                    appController.selectedClipPivotX,
                                                    appController.selectedClipPivotY,
                                                    appController.selectedClipOpacity,
                                                    modelData.value,
                                                    true)
                                            }
                                        }
                                    }
                                }

                                ColumnLayout {
                                    visible: window.leftTabIndex === 4 && appController.timelineModel.selectedClipId >= 0
                                    Layout.fillWidth: true
                                    spacing: Theme.spaceSm

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: Theme.spaceXs

                                        Repeater {
                                            model: [
                                                { label: "Pos", icon: "qrc:/qt/qml/Cernia/resources/icons/ic_move.svg" },
                                                { label: "Rot", icon: "qrc:/qt/qml/Cernia/resources/icons/ic_rotate.svg" },
                                                { label: "Scale", icon: "qrc:/qt/qml/Cernia/resources/icons/ic_scale.svg" },
                                                { label: "Pivot", icon: "qrc:/qt/qml/Cernia/resources/icons/ic_pivot.svg" },
                                                { label: "Skew", icon: "qrc:/qt/qml/Cernia/resources/icons/ic_skew.svg" }
                                            ]

                                            AppButton {
                                                required property int index
                                                required property var modelData
                                                Layout.fillWidth: true
                                                Layout.preferredHeight: 26
                                                iconSource: modelData.icon
                                                iconSize: 12
                                                text: modelData.label
                                                activeTone: window.transformSubTab === index ? "accent" : ""
                                                onClicked: window.transformSubTab = index
                                            }
                                        }
                                    }

                                    ColumnLayout {
                                        visible: window.transformSubTab === 0
                                        Layout.fillWidth: true
                                        spacing: Theme.spaceSm

                                        AppSlider {
                                            Layout.fillWidth: true
                                            label: "Pos X"
                                            keyframeProp: "offsetX"
                                            from: -appController.sequenceWidth
                                            to: appController.sequenceWidth
                                            centeredZero: true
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

                                        AppSlider {
                                            Layout.fillWidth: true
                                            label: "Pos Y"
                                            keyframeProp: "offsetY"
                                            from: -appController.sequenceHeight
                                            to: appController.sequenceHeight
                                            centeredZero: true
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

                                        AppSlider {
                                            Layout.fillWidth: true
                                            label: "Pos Z"
                                            keyframeProp: "offsetZ"
                                            from: -2000
                                            to: 900
                                            centeredZero: true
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
                                                Layout.preferredHeight: 26
                                                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_flip_h.svg"
                                                iconSize: 12
                                                text: "Flip H"
                                                activeTone: appController.selectedClipFlipH ? "accent" : ""
                                                onClicked: appController.flipLayer(
                                                    appController.timelineModel.selectedClipId,
                                                    true)
                                            }

                                            AppButton {
                                                Layout.fillWidth: true
                                                Layout.preferredHeight: 26
                                                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_flip_v.svg"
                                                iconSize: 12
                                                text: "Flip V"
                                                activeTone: appController.selectedClipFlipV ? "accent" : ""
                                                onClicked: appController.flipLayer(
                                                    appController.timelineModel.selectedClipId,
                                                    false)
                                            }

                                            AppButton {
                                                Layout.fillWidth: true
                                                Layout.preferredHeight: 26
                                                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_fit.svg"
                                                iconSize: 12
                                                text: "Fill"
                                                onClicked: appController.fillLayerToCanvas(
                                                    appController.timelineModel.selectedClipId,
                                                    false)
                                            }

                                            AppButton {
                                                Layout.fillWidth: true
                                                Layout.preferredHeight: 26
                                                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_expand.svg"
                                                iconSize: 12
                                                text: "Stretch"
                                                onClicked: appController.fillLayerToCanvas(
                                                    appController.timelineModel.selectedClipId,
                                                    true)
                                            }
                                        }
                                    }

                                    ColumnLayout {
                                        visible: window.transformSubTab === 1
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
                                        visible: window.transformSubTab === 2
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

                                        AppSlider {
                                            Layout.fillWidth: true
                                            label: "Scale X"
                                            keyframeProp: "scaleX"
                                            from: 0.1
                                            to: 4.0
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

                                        AppSlider {
                                            Layout.fillWidth: true
                                            label: "Scale Y"
                                            keyframeProp: "scaleY"
                                            enabled: !appController.selectedClipScaleLinked
                                            from: 0.1
                                            to: 4.0
                                            displayMultiplier: 100
                                            decimals: 0
                                            suffix: "%"
                                            value: appController.selectedClipScaleY
                                            defaultValue: 1.0
                                            onEditStarted: appController.timelineModel.beginUndoGroup()
                                            onEditFinished: appController.timelineModel.endUndoGroup()
                                            onValueEdited: (v, commit) => appController.setSelectedLayerTransform(
                                                appController.selectedClipScale,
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
                                        visible: window.transformSubTab === 3
                                        Layout.fillWidth: true
                                        spacing: Theme.spaceSm

                                        AppSlider {
                                            Layout.fillWidth: true
                                            label: "Pivot X"
                                            keyframeProp: "pivotX"
                                            from: -500
                                            to: 500
                                            centeredZero: true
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

                                        AppSlider {
                                            Layout.fillWidth: true
                                            label: "Pivot Y"
                                            keyframeProp: "pivotY"
                                            from: -500
                                            to: 500
                                            centeredZero: true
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
                                        visible: window.transformSubTab === 4
                                        Layout.fillWidth: true
                                        spacing: Theme.spaceSm

                                        AppSlider {
                                            Layout.fillWidth: true
                                            label: "Skew X"
                                            keyframeProp: "skewX"
                                            from: -75
                                            to: 75
                                            centeredZero: true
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

                                        AppSlider {
                                            Layout.fillWidth: true
                                            label: "Skew Y"
                                            keyframeProp: "skewY"
                                            from: -75
                                            to: 75
                                            centeredZero: true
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
                                                Layout.preferredHeight: 26
                                                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_flip_h.svg"
                                                iconSize: 12
                                                text: "Flip H"
                                                activeTone: appController.selectedClipFlipH ? "accent" : ""
                                                onClicked: appController.flipLayer(
                                                    appController.timelineModel.selectedClipId,
                                                    true)
                                            }

                                            AppButton {
                                                Layout.fillWidth: true
                                                Layout.preferredHeight: 26
                                                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_flip_v.svg"
                                                iconSize: 12
                                                text: "Flip V"
                                                activeTone: appController.selectedClipFlipV ? "accent" : ""
                                                onClicked: appController.flipLayer(
                                                    appController.timelineModel.selectedClipId,
                                                    false)
                                            }
                                        }
                                    }
                                }

                                ColumnLayout {
                                    visible: window.leftTabIndex === 5 && appController.timelineModel.selectedClipId >= 0
                                    Layout.fillWidth: true
                                    spacing: Theme.spaceSm

                                    ColumnLayout {
                                        visible: appController.selectedClipIsText
                                        Layout.fillWidth: true
                                        spacing: Theme.spaceSm

                                        Rectangle {
                                            Layout.fillWidth: true
                                            Layout.preferredHeight: 64
                                            color: Theme.bgRecessed
                                            radius: Theme.radiusXs
                                            border.width: 1
                                            border.color: clipTextArea.activeFocus ? Theme.accent : Theme.borderSubtle
                                            clip: true

                                            Connections {
                                                target: appController.timelineModel
                                                function onSelectedClipIdChanged() {
                                                    clipTextArea.focus = false
                                                }
                                            }

                                            TextArea {
                                                id: clipTextArea
                                                anchors.fill: parent
                                                anchors.margins: 4
                                                padding: 0
                                                color: Theme.textPrimary
                                                selectionColor: Theme.accentSoft
                                                selectedTextColor: Theme.textPrimary
                                                font.family: Theme.fontSans
                                                font.pixelSize: Theme.fontSizeSm
                                                wrapMode: TextEdit.Wrap
                                                background: null

                                                Binding {
                                                    target: clipTextArea
                                                    property: "text"
                                                    value: appController.selectedClipText
                                                    when: !clipTextArea.activeFocus
                                                }

                                                onActiveFocusChanged: {
                                                    if (activeFocus) appController.timelineModel.beginUndoGroup()
                                                    else appController.timelineModel.endUndoGroup()
                                                }

                                                onTextChanged: {
                                                    if (activeFocus) appController.setSelectedClipText(
                                                        text,
                                                        appController.selectedClipFontFamily,
                                                        appController.selectedClipFontSize,
                                                        appController.selectedClipFontBold,
                                                        appController.selectedClipTextColor,
                                                        appController.selectedClipOutlineColor,
                                                        appController.selectedClipOutlineWidth,
                                                        appController.selectedClipBgColor,
                                                        appController.selectedClipTextAlign,
                                                        false)
                                                }
                                            }
                                        }

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: Theme.spaceSm

                                            ComboBox {
                                                id: fontCombo
                                                Layout.fillWidth: true
                                                implicitHeight: 26
                                                model: ["Segoe UI", "Arial", "Impact", "Georgia", "Consolas", "Tahoma", "Verdana"]

                                                Binding {
                                                    target: fontCombo
                                                    property: "currentIndex"
                                                    value: {
                                                        const idx = fontCombo.model.indexOf(appController.selectedClipFontFamily)
                                                        return idx >= 0 ? idx : 0
                                                    }
                                                    when: !fontCombo.popup.visible
                                                }

                                                onActivated: (index) => appController.setSelectedClipText(
                                                    appController.selectedClipText,
                                                    model[index],
                                                    appController.selectedClipFontSize,
                                                    appController.selectedClipFontBold,
                                                    appController.selectedClipTextColor,
                                                    appController.selectedClipOutlineColor,
                                                    appController.selectedClipOutlineWidth,
                                                    appController.selectedClipBgColor,
                                                    appController.selectedClipTextAlign,
                                                    true)

                                                background: Rectangle {
                                                    color: Theme.bgRecessed
                                                    radius: Theme.radiusXs
                                                    border.width: 1
                                                    border.color: fontCombo.popup.visible ? Theme.accent : Theme.borderSubtle
                                                }

                                                contentItem: Text {
                                                    leftPadding: 6
                                                    text: fontCombo.displayText
                                                    color: Theme.textPrimary
                                                    font.family: Theme.fontSans
                                                    font.pixelSize: Theme.fontSizeSm
                                                    verticalAlignment: Text.AlignVCenter
                                                    elide: Text.ElideRight
                                                }

                                                indicator: Text {
                                                    x: fontCombo.width - width - 6
                                                    y: (fontCombo.height - height) / 2
                                                    text: "v"
                                                    color: Theme.textMuted
                                                    font.family: Theme.fontMono
                                                    font.pixelSize: 9
                                                }

                                                delegate: ItemDelegate {
                                                    width: fontCombo.popup.width - 8
                                                    implicitHeight: 26
                                                    contentItem: Text {
                                                        text: modelData
                                                        color: Theme.textPrimary
                                                        font.family: Theme.fontSans
                                                        font.pixelSize: Theme.fontSizeSm
                                                        verticalAlignment: Text.AlignVCenter
                                                    }
                                                    background: Rectangle {
                                                        radius: Theme.radiusXs
                                                        color: parent.hovered ? Theme.bgSurfaceHover : "transparent"
                                                    }
                                                }

                                                popup: Popup {
                                                    y: fontCombo.height + 2
                                                    width: fontCombo.width
                                                    implicitHeight: contentItem.implicitHeight + 8
                                                    padding: 4

                                                    contentItem: ListView {
                                                        clip: true
                                                        implicitHeight: contentHeight
                                                        model: fontCombo.popup.visible ? fontCombo.delegateModel : null
                                                        currentIndex: fontCombo.highlightedIndex
                                                        ScrollIndicator.vertical: ScrollIndicator {}
                                                    }

                                                    background: Rectangle {
                                                        color: Theme.bgPopover
                                                        radius: Theme.radiusSm
                                                        border.width: 1
                                                        border.color: Theme.borderStrong
                                                    }
                                                }
                                            }

                                            AppButton {
                                                text: "B"
                                                activeTone: appController.selectedClipFontBold ? "accent" : ""
                                                tooltipText: "Bold"
                                                onClicked: appController.setSelectedClipText(
                                                    appController.selectedClipText,
                                                    appController.selectedClipFontFamily,
                                                    appController.selectedClipFontSize,
                                                    !appController.selectedClipFontBold,
                                                    appController.selectedClipTextColor,
                                                    appController.selectedClipOutlineColor,
                                                    appController.selectedClipOutlineWidth,
                                                    appController.selectedClipBgColor,
                                                    appController.selectedClipTextAlign,
                                                    true)
                                            }
                                        }

                                        AppSlider {
                                            Layout.fillWidth: true
                                            label: "Size"
                                            keyframeProp: "fontSize"
                                            from: 16
                                            to: 240
                                            stepSize: 1
                                            decimals: 0
                                            suffix: "px"
                                            value: appController.selectedClipFontSize
                                            defaultValue: 64
                                            onEditStarted: appController.timelineModel.beginUndoGroup()
                                            onEditFinished: appController.timelineModel.endUndoGroup()
                                            onValueEdited: (v, commit) => appController.setSelectedClipText(
                                                appController.selectedClipText,
                                                appController.selectedClipFontFamily,
                                                Math.round(v),
                                                appController.selectedClipFontBold,
                                                appController.selectedClipTextColor,
                                                appController.selectedClipOutlineColor,
                                                appController.selectedClipOutlineWidth,
                                                appController.selectedClipBgColor,
                                                appController.selectedClipTextAlign,
                                                commit)
                                        }

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: Theme.spaceXs

                                            Repeater {
                                                model: [{ label: "L", align: 0 }, { label: "C", align: 1 }, { label: "R", align: 2 }]

                                                AppButton {
                                                    required property var modelData
                                                    Layout.fillWidth: true
                                                    text: modelData.label
                                                    activeTone: appController.selectedClipTextAlign === modelData.align ? "accent" : ""
                                                    onClicked: appController.setSelectedClipText(
                                                        appController.selectedClipText,
                                                        appController.selectedClipFontFamily,
                                                        appController.selectedClipFontSize,
                                                        appController.selectedClipFontBold,
                                                        appController.selectedClipTextColor,
                                                        appController.selectedClipOutlineColor,
                                                        appController.selectedClipOutlineWidth,
                                                        appController.selectedClipBgColor,
                                                        modelData.align,
                                                        true)
                                                }
                                            }
                                        }
                                    }

                                    ColumnLayout {
                                        visible: appController.selectedClipIsShape
                                        Layout.fillWidth: true
                                        spacing: Theme.spaceSm

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: Theme.spaceXs

                                            Repeater {
                                                model: [
                                                    { label: "Rect", value: "rect" },
                                                    { label: "Rounded", value: "roundedRect" },
                                                    { label: "Circle", value: "ellipse" },
                                                    { label: "Triangle", value: "triangle" },
                                                    { label: "Star", value: "star" }
                                                ]

                                                AppButton {
                                                    required property var modelData
                                                    Layout.fillWidth: true
                                                    Layout.preferredHeight: 26
                                                    text: modelData.label
                                                    activeTone: appController.selectedClipShapeType === modelData.value ? "accent" : ""
                                                    onClicked: appController.setSelectedLayerShape(
                                                        modelData.value,
                                                        appController.selectedClipShapeWidth,
                                                        appController.selectedClipShapeHeight,
                                                        appController.selectedClipCornerRadius,
                                                        true)
                                                }
                                            }
                                        }

                                        AppSlider {
                                            Layout.fillWidth: true
                                            label: "Width"
                                            keyframeProp: "shapeWidth"
                                            from: 16
                                            to: 1920
                                            stepSize: 1
                                            decimals: 0
                                            suffix: "px"
                                            value: appController.selectedClipShapeWidth
                                            defaultValue: 360
                                            onEditStarted: appController.timelineModel.beginUndoGroup()
                                            onEditFinished: appController.timelineModel.endUndoGroup()
                                            onValueEdited: (v, commit) => appController.setSelectedLayerShape(
                                                appController.selectedClipShapeType,
                                                Math.round(v),
                                                appController.selectedClipShapeHeight,
                                                appController.selectedClipCornerRadius,
                                                commit)
                                        }

                                        AppSlider {
                                            Layout.fillWidth: true
                                            label: "Height"
                                            keyframeProp: "shapeHeight"
                                            from: 16
                                            to: 1080
                                            stepSize: 1
                                            decimals: 0
                                            suffix: "px"
                                            value: appController.selectedClipShapeHeight
                                            defaultValue: 360
                                            onEditStarted: appController.timelineModel.beginUndoGroup()
                                            onEditFinished: appController.timelineModel.endUndoGroup()
                                            onValueEdited: (v, commit) => appController.setSelectedLayerShape(
                                                appController.selectedClipShapeType,
                                                appController.selectedClipShapeWidth,
                                                Math.round(v),
                                                appController.selectedClipCornerRadius,
                                                commit)
                                        }

                                        AppSlider {
                                            visible: appController.selectedClipShapeType === "roundedRect"
                                            Layout.fillWidth: true
                                            label: "Corner"
                                            keyframeProp: "cornerRadius"
                                            from: 0
                                            to: 240
                                            stepSize: 1
                                            decimals: 0
                                            suffix: "px"
                                            value: appController.selectedClipCornerRadius
                                            defaultValue: 32
                                            onEditStarted: appController.timelineModel.beginUndoGroup()
                                            onEditFinished: appController.timelineModel.endUndoGroup()
                                            onValueEdited: (v, commit) => appController.setSelectedLayerShape(
                                                appController.selectedClipShapeType,
                                                appController.selectedClipShapeWidth,
                                                appController.selectedClipShapeHeight,
                                                Math.round(v),
                                                commit)
                                        }
                                    }

                                    ColumnLayout {
                                        visible: !appController.selectedClipIsText && !appController.selectedClipIsShape
                                        Layout.fillWidth: true
                                        spacing: Theme.spaceSm

                                        AppSlider {
                                            Layout.fillWidth: true
                                            label: "Volume"
                                            keyframeProp: "volume"
                                            from: 0
                                            to: 2
                                            displayMultiplier: 100
                                            decimals: 0
                                            suffix: "%"
                                            value: appController.selectedClipVolume
                                            defaultValue: 1.0
                                            onEditStarted: appController.timelineModel.beginUndoGroup()
                                            onEditFinished: appController.timelineModel.endUndoGroup()
                                            onValueEdited: (v, commit) => appController.setSelectedClipTransform(
                                                appController.selectedClipScale,
                                                appController.selectedClipOffsetX,
                                                appController.selectedClipOffsetY,
                                                appController.selectedClipOpacity,
                                                v,
                                                commit)
                                        }

                                        AppButton {
                                            Layout.fillWidth: true
                                            text: appController.selectedClipLayerMuted ? "Mute: ON" : "Mute: OFF"
                                            activeTone: appController.selectedClipLayerMuted ? "warn" : ""
                                            onClicked: appController.setLayerMuted(
                                                appController.timelineModel.selectedClipId,
                                                !appController.selectedClipLayerMuted)
                                        }

                                        InfoRow {
                                            Layout.fillWidth: true
                                            label: "Start"
                                            value: appController.selectedClipStartText
                                            labelWidth: 56
                                        }

                                        InfoRow {
                                            Layout.fillWidth: true
                                            label: "Duration"
                                            value: appController.selectedClipDurationText
                                            labelWidth: 56
                                        }
                                    }
                                }

                                ColumnLayout {
                                    id: effectsTabColumn
                                    visible: window.leftTabIndex === 6 && appController.timelineModel.selectedClipId >= 0
                                    Layout.fillWidth: true
                                    spacing: Theme.spaceSm

                                    ColumnLayout {
                                        visible: !appController.selectedClipIsAudio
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
                                                id: addEffectBtn
                                                implicitHeight: 28
                                                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_plus.svg"
                                                iconSize: 13
                                                text: "Add Effect"
                                                variant: "primary"
                                                onClicked: effectBrowserDialog.open()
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
                                                required property int index
                                                readonly property var fxItem: index < appController.selectedClipEffects.length
                                                    ? appController.selectedClipEffects[index]
                                                    : ({
                                                        id: -1, type: "", name: "", enabled: false,
                                                        param1: 0, param2: 0, p1Key: "", p2Key: "",
                                                        p1Label: "", p1Min: 0, p1Max: 1, p1Default: 0,
                                                        p1Step: 0, p1Mult: 1, p1Decimals: 0, p1Suffix: "",
                                                        p1Centered: false, p1Toggle: false,
                                                        hasP2: false, p2Label: "", p2Min: 0, p2Max: 1,
                                                        p2Default: 0, p2Step: 0, p2Mult: 1,
                                                        p2Decimals: 0, p2Suffix: "", p2Centered: false, p2Toggle: false
                                                    })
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
                                                        spacing: 4

                                                        AppButton {
                                                            implicitWidth: 26
                                                            implicitHeight: 26
                                                            iconSource: fxItem.enabled
                                                                ? "qrc:/qt/qml/Cernia/resources/icons/ic_eye.svg"
                                                                : "qrc:/qt/qml/Cernia/resources/icons/ic_eye_off.svg"
                                                            iconSize: 14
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
                                                        }

                                                        AppButton {
                                                            implicitWidth: 24
                                                            implicitHeight: 24
                                                            text: "^"
                                                            variant: "ghost"
                                                            enabled: index > 0
                                                            tooltipText: "Move Up"
                                                            onClicked: appController.moveSelectedLayerEffectOrder(fxItem.id, -1)
                                                        }

                                                        AppButton {
                                                            implicitWidth: 24
                                                            implicitHeight: 24
                                                            text: "v"
                                                            variant: "ghost"
                                                            enabled: index + 1 < appController.selectedClipEffects.length
                                                            tooltipText: "Move Down"
                                                            onClicked: appController.moveSelectedLayerEffectOrder(fxItem.id, 1)
                                                        }

                                                        AppButton {
                                                            implicitWidth: 26
                                                            implicitHeight: 26
                                                            iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_trash.svg"
                                                            iconSize: 13
                                                            variant: "ghost"
                                                            activeTone: "danger"
                                                            tooltipText: "Delete Effect"
                                                            onClicked: appController.removeSelectedLayerEffect(fxItem.id)
                                                        }
                                                    }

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

                                                    AppSlider {
                                                        visible: !fxItem.p1Toggle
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

                                                    AppSlider {
                                                        visible: fxItem.hasP2 && !fxItem.p2Toggle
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
                                                }
                                            }
                                        }

                                        Rectangle {
                                            Layout.fillWidth: true
                                            Layout.preferredHeight: 1
                                            color: Theme.borderSubtle
                                        }
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 6

                                        Text {
                                            Layout.fillWidth: true
                                            text: "FADE"
                                            font.family: Theme.fontSans
                                            font.pixelSize: Theme.fontSizeXs
                                            font.weight: Font.DemiBold
                                            font.letterSpacing: 0.6
                                            color: Theme.accentText
                                        }

                                        AppButton {
                                            implicitHeight: 22
                                            text: "Reset"
                                            variant: "ghost"
                                            onClicked: appController.setSelectedClipFadePcts(0.0, 0.0, true)
                                        }
                                    }

                                    AppSlider {
                                        Layout.fillWidth: true
                                        label: "Fade In"
                                        from: 0.0
                                        to: 1.0
                                        stepSize: 0.01
                                        displayMultiplier: 100.0
                                        decimals: 0
                                        suffix: "%"
                                        value: appController.selectedClipFadeInPct
                                        defaultValue: 0.0
                                        onEditStarted: appController.timelineModel.beginUndoGroup()
                                        onEditFinished: appController.timelineModel.endUndoGroup()
                                        onValueEdited: (v, commit) => appController.setSelectedClipFadePcts(
                                            v,
                                            appController.selectedClipFadeOutPct,
                                            commit)
                                    }

                                    AppSlider {
                                        Layout.fillWidth: true
                                        label: "Fade Out"
                                        from: 0.0
                                        to: 1.0
                                        stepSize: 0.01
                                        displayMultiplier: 100.0
                                        decimals: 0
                                        suffix: "%"
                                        value: appController.selectedClipFadeOutPct
                                        defaultValue: 0.0
                                        onEditStarted: appController.timelineModel.beginUndoGroup()
                                        onEditFinished: appController.timelineModel.endUndoGroup()
                                        onValueEdited: (v, commit) => appController.setSelectedClipFadePcts(
                                            appController.selectedClipFadeInPct,
                                            v,
                                            commit)
                                    }

                                    InfoRow {
                                        Layout.fillWidth: true
                                        label: "Length"
                                        value: appController.selectedClipFadeSummaryText
                                        labelWidth: 56
                                    }

                                    Rectangle {
                                        Layout.fillWidth: true
                                        Layout.preferredHeight: 1
                                        color: Theme.borderSubtle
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

                                ColumnLayout {
                                    id: speedTabColumn
                                    visible: window.leftTabIndex === 7 && appController.timelineModel.selectedClipId >= 0
                                    Layout.fillWidth: true
                                    spacing: Theme.spaceSm

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 6

                                        Text {
                                            Layout.fillWidth: true
                                            text: "SPEED"
                                            font.family: Theme.fontSans
                                            font.pixelSize: Theme.fontSizeXs
                                            font.weight: Font.DemiBold
                                            font.letterSpacing: 0.6
                                            color: Theme.accentText
                                        }

                                        Text {
                                            text: appController.selectedClipSpeed.toFixed(2) + "x"
                                            font.family: Theme.fontMono
                                            font.pixelSize: Theme.fontSizeSm
                                            font.weight: Font.Medium
                                            color: Theme.textPrimary
                                        }
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 8

                                        Image {
                                            id: turtleIcon
                                            Layout.preferredWidth: 18
                                            Layout.preferredHeight: 18
                                            source: "qrc:/qt/qml/Cernia/resources/icons/ic_turtle.svg"
                                            sourceSize.width: 36
                                            sourceSize.height: 36
                                            fillMode: Image.PreserveAspectFit

                                            MouseArea {
                                                id: turtleHover
                                                anchors.fill: parent
                                                hoverEnabled: true
                                                acceptedButtons: Qt.NoButton
                                            }

                                            ToolTip.visible: turtleHover.containsMouse
                                            ToolTip.text: "0.05x Slowest"
                                            ToolTip.delay: 250
                                        }

                                        AppSlider {
                                            Layout.fillWidth: true
                                            label: ""
                                            labelWidth: 0
                                            from: 0.05
                                            to: 4.0
                                            stepSize: 0.05
                                            decimals: 2
                                            suffix: "x"
                                            defaultValue: 1.0
                                            value: appController.selectedClipSpeed
                                            onEditStarted: appController.timelineModel.beginUndoGroup()
                                            onEditFinished: appController.timelineModel.endUndoGroup()
                                            onValueEdited: (v, commit) => appController.setSelectedClipSpeed(v, commit)
                                        }

                                        Image {
                                            id: rabbitIcon
                                            Layout.preferredWidth: 18
                                            Layout.preferredHeight: 18
                                            source: "qrc:/qt/qml/Cernia/resources/icons/ic_rabbit.svg"
                                            sourceSize.width: 36
                                            sourceSize.height: 36
                                            fillMode: Image.PreserveAspectFit

                                            MouseArea {
                                                id: rabbitHover
                                                anchors.fill: parent
                                                hoverEnabled: true
                                                acceptedButtons: Qt.NoButton
                                            }

                                            ToolTip.visible: rabbitHover.containsMouse
                                            ToolTip.text: "4.00x Fastest"
                                            ToolTip.delay: 250
                                        }
                                    }

                                    GridLayout {
                                        Layout.fillWidth: true
                                        columns: 3
                                        columnSpacing: 6
                                        rowSpacing: 6

                                        Repeater {
                                            model: [0.05, 0.25, 0.5, 1.0, 2.0, 4.0]

                                            AppButton {
                                                required property var modelData
                                                Layout.fillWidth: true
                                                Layout.preferredHeight: 26
                                                text: modelData.toFixed(2) + "x"
                                                activeTone: Math.abs(appController.selectedClipSpeed - modelData) < 0.001 ? "accent" : ""
                                                onClicked: appController.setSelectedClipSpeed(modelData, true)
                                            }
                                        }
                                    }

                                    InfoRow {
                                        Layout.fillWidth: true
                                        label: "Duration"
                                        value: appController.selectedClipDurationText
                                        labelWidth: 56
                                    }
                                }
                            }
                        }
                    }
                }

                ColumnLayout {
                    id: previewColumn
                    SplitView.fillWidth: true
                    SplitView.minimumWidth: 280
                    spacing: 0
                    clip: true

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: Theme.previewTabsHeight
                        color: Theme.bgSurface

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: Theme.spaceMd
                            anchors.rightMargin: Theme.spaceSm
                            spacing: Theme.spaceMd

                            Item {
                                Layout.fillHeight: true
                                Layout.preferredWidth: sourceLabel.implicitWidth + 8
                                Text {
                                    id: sourceLabel
                                    anchors.centerIn: parent
                                    text: "Source"
                                    font.family: Theme.fontSans
                                    font.pixelSize: Theme.fontSizeSm
                                    font.weight: Font.Medium
                                    color: appController.previewMode === "source" ? Theme.textPrimary : Theme.textMuted
                                    Behavior on color { ColorAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }
                                }
                                Rectangle {
                                    opacity: appController.previewMode === "source" ? 1.0 : 0.0
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.bottom: parent.bottom
                                    height: 2
                                    color: Theme.accent
                                    Behavior on opacity { NumberAnimation { duration: Theme.animNormal; easing.type: Theme.animEase } }
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: appController.setPreviewMode("source")
                                }
                            }

                            Item {
                                Layout.fillHeight: true
                                Layout.preferredWidth: programLabel.implicitWidth + 8
                                Text {
                                    id: programLabel
                                    anchors.centerIn: parent
                                    text: "Program"
                                    font.family: Theme.fontSans
                                    font.pixelSize: Theme.fontSizeSm
                                    font.weight: Font.Medium
                                    color: appController.previewMode === "program" ? Theme.textPrimary : Theme.textMuted
                                    Behavior on color { ColorAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }
                                }
                                Rectangle {
                                    opacity: appController.previewMode === "program" ? 1.0 : 0.0
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.bottom: parent.bottom
                                    height: 2
                                    color: Theme.accent
                                    Behavior on opacity { NumberAnimation { duration: Theme.animNormal; easing.type: Theme.animEase } }
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: appController.setPreviewMode("program")
                                }
                            }

                            Item { Layout.fillWidth: true }

                            AppButton {
                                implicitHeight: 24
                                leftPadding: 8
                                rightPadding: 8
                                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_settings.svg"
                                iconSize: 12
                                text: appController.sequenceSummaryText
                                variant: "secondary"
                                tooltipText: "Sequence Settings (Resolution & FPS)"
                                onClicked: sequenceSettingsDialog.openWith(
                                    appController.sequenceWidth,
                                    appController.sequenceHeight,
                                    appController.sequenceFps,
                                    appController.sequenceBackground)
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

                    Rectangle {
                        id: previewStage
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        color: Theme.bgPopover
                        clip: true

                        readonly property bool programHasClips: appController.previewMode === "program" && appController.timelineModel.count > 0
                        readonly property bool showEmptyLogo: !videoPreview.hasFrame && !programHasClips && appController.previewErrorText.length === 0

                        Item {
                            id: stageBounds
                            anchors.fill: parent
                            anchors.margins: Theme.spaceLg

                            readonly property real safeAspect: appController.canvasAspectRatio > 0 ? appController.canvasAspectRatio : (16.0 / 9.0)
                            readonly property real fitWidth: Math.max(0, Math.min(width, height * safeAspect))
                            readonly property real fitHeight: Math.max(0, Math.min(height, width / safeAspect))

                            Rectangle {
                                anchors.centerIn: parent
                                width: Math.round(stageBounds.fitWidth)
                                height: Math.round(stageBounds.fitHeight)
                                color: appController.sequenceBackground === "transparent"
                                    ? Theme.bgStageBlack
                                    : appController.sequenceBackground
                                border.width: 1
                                border.color: Theme.borderStrong
                                clip: true

                                Image {
                                    visible: appController.previewMode === "program" &&
                                             appController.timelineModel.count > 0 &&
                                             appController.sequenceBackground === "transparent"
                                    anchors.fill: parent
                                    fillMode: Image.Tile
                                    smooth: false
                                    sourceSize: Qt.size(24, 24)
                                    source: "data:image/svg+xml;utf8," + encodeURIComponent(
                                        "<svg xmlns='http://www.w3.org/2000/svg' width='24' height='24'>" +
                                        "<rect width='24' height='24' fill='" + Theme.checkerDark + "'/>" +
                                        "<rect width='12' height='12' fill='" + Theme.checkerLight + "'/>" +
                                        "<rect x='12' y='12' width='12' height='12' fill='" + Theme.checkerLight + "'/>" +
                                        "</svg>")
                                }

                                VideoPreviewItem {
                                    id: videoPreview
                                    anchors.fill: parent
                                    Component.onCompleted: appController.attachPreviewItem(videoPreview)
                                }

                                PreviewTransformOverlay {
                                    anchors.fill: parent
                                    z: 10
                                }

                                Column {
                                    visible: previewStage.showEmptyLogo
                                    anchors.centerIn: parent
                                    width: Math.max(120, parent.width - Theme.spaceXl * 2)
                                    spacing: Theme.spaceSm

                                    Image {
                                        anchors.horizontalCenter: parent.horizontalCenter
                                        width: 38
                                        height: 38
                                        opacity: 0.35
                                        source: "qrc:/qt/qml/Cernia/resources/icons/cernia_logo.svg"
                                        sourceSize.width: 76
                                        sourceSize.height: 76
                                        fillMode: Image.PreserveAspectFit
                                    }

                                    Text {
                                        width: parent.width
                                        horizontalAlignment: Text.AlignHCenter
                                        wrapMode: Text.WordWrap
                                        text: "Import a video or drop onto Timeline"
                                        font.family: Theme.fontSans
                                        font.pixelSize: Theme.fontSizeSm
                                        color: Theme.textMuted
                                    }
                                }

                                Text {
                                    visible: appController.previewErrorText.length > 0
                                    anchors.centerIn: parent
                                    width: Math.max(120, parent.width - Theme.spaceXl * 2)
                                    horizontalAlignment: Text.AlignHCenter
                                    wrapMode: Text.WordWrap
                                    text: appController.previewErrorText
                                    font.family: Theme.fontSans
                                    font.pixelSize: Theme.fontSizeSm
                                    color: Theme.dangerText
                                }
                            }
                        }
                    }
                }

                PanelFrame {
                    id: inspector
                    title: "INSPECTOR"
                    visible: window.inspectorVisible
                    SplitView.preferredWidth: window.savedInspectorWidth
                    SplitView.minimumWidth: 210
                    SplitView.maximumWidth: Math.max(260, Math.round(topHSplit.width * 0.5))
                    clip: true
                    onWidthChanged: {
                        if (window.inspectorVisible && width >= 210) window.savedInspectorWidth = width
                        layoutSaveTimer.restart()
                    }

                    Flickable {
                        id: inspectorFlick
                        anchors.fill: parent
                        contentHeight: inspectorCol.implicitHeight + Theme.spaceLg * 2
                        boundsBehavior: Flickable.StopAtBounds
                        clip: true

                        ScrollBar.vertical: ScrollBar {
                            policy: ScrollBar.AsNeeded
                            width: 6
                            contentItem: Rectangle {
                                radius: 3
                                color: parent.pressed || parent.hovered ? Theme.scrollThumbHover : Theme.scrollThumb
                            }
                            background: Item {}
                        }

                        Column {
                            id: inspectorCol
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.margins: Theme.spaceMd
                            spacing: Theme.spaceSm

                            Text {
                                text: "MEDIA METADATA"
                                font.family: Theme.fontSans
                                font.pixelSize: Theme.fontSizeXs
                                font.weight: Font.DemiBold
                                font.letterSpacing: 0.5
                                color: Theme.accentText
                            }

                            InfoRow { label: "File"; value: appController.hasMedia ? appController.fileName : "-"; monospace: false; singleLineElideMiddle: true }
                            InfoRow { label: "Container"; value: appController.containerFormat; monospace: false; tooltipText: appController.containerDetail }
                            InfoRow { label: "Resolution"; value: appController.resolutionText }
                            InfoRow { label: "Frame Rate"; value: appController.fpsText }
                            InfoRow { label: "Duration"; value: appController.hasMedia ? appController.durationText : "-" }
                            InfoRow { label: "Video Codec"; value: appController.videoCodecText }
                            InfoRow { label: "Audio Codec"; value: appController.audioCodecText }
                            InfoRow { label: "Bitrate"; value: appController.bitrateText }
                            InfoRow { label: "File Size"; value: appController.fileSizeText }

                            Column {
                                visible: appController.timelineModel.selectedClipId >= 0
                                width: parent.width
                                spacing: Theme.spaceSm

                                Rectangle { width: parent.width; height: 1; color: Theme.borderSubtle }

                                Text {
                                    text: "SELECTED CLIP"
                                    font.family: Theme.fontSans
                                    font.pixelSize: Theme.fontSizeXs
                                    font.weight: Font.DemiBold
                                    font.letterSpacing: 0.5
                                    color: Theme.accentText
                                }

                                InfoRow { label: "Clip"; value: appController.selectedClipName; monospace: false; singleLineElideMiddle: true }
                                InfoRow { label: "Track"; value: appController.selectedClipTrack > 0 ? ((appController.selectedClipIsAudio ? "A" : "V") + appController.selectedClipTrack) : "-" }
                                InfoRow { label: "Start"; value: appController.selectedClipStartText }
                                InfoRow { label: "Duration"; value: appController.selectedClipDurationText }
                            }
                        }
                    }
                }
            }

            ColumnLayout {
                id: timelinePane
                Layout.fillWidth: true
                SplitView.preferredHeight: Theme.transportBarHeight + Theme.timelineHeight
                SplitView.minimumHeight: Theme.transportBarHeight + Theme.timelineCollapsedHeight
                SplitView.maximumHeight: Math.max(Theme.transportBarHeight + Theme.timelineCollapsedHeight, Math.round(mainVSplit.height * 0.75))
                spacing: 0
                clip: true
                onHeightChanged: {
                    if (!window.timelineExpanded && height > Theme.transportBarHeight + Theme.timelineCollapsedHeight + 16) {
                        window.timelineExpanded = true
                    }
                    if (window.timelineExpanded && !window.timelineMaximized) {
                        window.savedTimelineHeight = Math.max(
                            Theme.timelineCollapsedHeight,
                            Math.round(height - Theme.transportBarHeight))
                    }
                    layoutSaveTimer.restart()
                }

                Rectangle {
                    id: transportBar
                    Layout.fillWidth: true
                    Layout.preferredHeight: Theme.transportBarHeight
                    color: Theme.bgSurface

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: Theme.spaceMd
                        anchors.rightMargin: Theme.spaceSm
                        spacing: Theme.spaceSm

                        ScrubBar {
                            visible: appController.previewMode === "source"
                            Layout.preferredWidth: 180
                            valueMs: appController.positionMs
                            durationMs: appController.activeDurationMs
                            enabled: appController.previewMode === "source" && appController.activeDurationMs > 0
                            onSeekRequested: (ms) => appController.seekToMs(Math.round(ms))
                        }

                        Item { Layout.fillWidth: true }

                        AppButton {
                            implicitWidth: 28
                            implicitHeight: 28
                            iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_jump_start.svg"
                            iconSize: 14
                            variant: "ghost"
                            enabled: appController.canPlay
                            tooltipText: "Jump to Start (Home)"
                            onClicked: appController.jumpToStart()
                        }

                        AppButton {
                            implicitWidth: 28
                            implicitHeight: 28
                            iconSource: appController.isPlaying
                                ? "qrc:/qt/qml/Cernia/resources/icons/ic_pause.svg"
                                : "qrc:/qt/qml/Cernia/resources/icons/ic_play.svg"
                            iconSize: 14
                            variant: "secondary"
                            enabled: appController.canPlay
                            tooltipText: appController.isPlaying ? "Pause (Space)" : "Play (Space)"
                            onClicked: appController.togglePlayPause()
                        }

                        AppButton {
                            implicitWidth: 28
                            implicitHeight: 28
                            iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_jump_end.svg"
                            iconSize: 14
                            variant: "ghost"
                            enabled: appController.canPlay
                            tooltipText: "Jump to End (End)"
                            onClicked: appController.jumpToEnd()
                        }

                        StatusBadge {
                            visible: appController.isPlaying && Math.abs(appController.playbackRate - 1.0) > 0.05
                            text: window.formatSpeedBadge(appController.playbackRate)
                            tone: appController.playbackRate < 0 ? "warn" : "accent"
                        }

                        Text {
                            Layout.leftMargin: Theme.spaceSm
                            text: appController.positionText + " / " + appController.activeDurationText
                            font.family: Theme.fontMono
                            font.pixelSize: Theme.fontSizeSm
                            font.weight: Font.Medium
                            font.features: ({ "tnum": 1 })
                            color: appController.canPlay ? Theme.textPrimary : Theme.textMuted
                        }

                        Item { Layout.fillWidth: true }

                        AppButton {
                            implicitWidth: 28
                            implicitHeight: 28
                            iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_panel_bottom.svg"
                            iconSize: 14
                            variant: "ghost"
                            tooltipText: window.timelineExpanded ? "Collapse Timeline" : "Expand Timeline"
                            onClicked: window.toggleTimelineExpanded()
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

                TimelineView {
                    id: timelineView
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    expanded: window.timelineExpanded
                    maximized: window.timelineMaximized
                    active: appController.activePane === "timeline"
                    activeTabIndex: window.leftTabIndex
                    onToggleMaximizeRequested: window.toggleTimelineMaximized()
                    onToggleShortcutsHelpRequested: shortcutsPopup.opened ? shortcutsPopup.close() : shortcutsPopup.open()
                    onTextClipAdded: {
                        window.leftTabIndex = 5
                    }
                    onLayerSelected: {
                        if (window.leftTabIndex === 0)
                            window.leftTabIndex = 4
                    }
                    onAddMediaRequested: fileDialog.open()
                }
            }
        }
    }
}
