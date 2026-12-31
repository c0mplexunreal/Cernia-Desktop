import QtQuick
import QtQuick.Window
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts
import QtQuick.Effects
import Cernia 1.0
import "theme"
import "components"
import "components/inspector"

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
    property int rightTabIndex: 2
    property int activeKeyframeGroup: 0
    property bool leftPanelVisible: true
    property bool inspectorVisible: true
    property bool timelineVisible: true
    property bool leftPanelFloating: false
    property bool inspectorFloating: false
    property bool timelineFloating: false
    property string dockDragKind: ""
    property string dockDropTarget: ""
    property bool panelsSwapped: false
    property bool timelineOnTop: false
    property var customWorkspaces: []
    property real previewZoom: 1.0
    property int previewZoomStep: 0
    property bool showPreviewGrid: false
    property bool showPreviewOverlay: true
    property real savedLeftPanelWidth: Theme.leftPanelWidth
    property real savedInspectorWidth: 380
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
        window.leftPanelFloating = false
        window.inspectorFloating = false
        window.timelineFloating = false
        window.saveCurrentWorkspaceLayout()
        appController.flushBeforeExit()
    }

    onLeftPanelFloatingChanged: {
        leftPanelContent.parent = window.leftPanelFloating ? leftFloatHost : leftPanel
        if (window.leftPanelFloating) {
            leftFloatWin.show()
            leftFloatWin.raise()
        } else {
            leftFloatWin.hide()
        }
    }
    onInspectorFloatingChanged: {
        inspectorContent.parent = window.inspectorFloating ? rightFloatHost : inspector
        if (window.inspectorFloating) {
            rightFloatWin.show()
            rightFloatWin.raise()
        } else {
            rightFloatWin.hide()
        }
    }
    onTimelineFloatingChanged: {
        timelineContent.parent = window.timelineFloating ? timelineFloatHost : timelinePane
        if (window.timelineFloating) {
            timelineFloatWin.show()
            timelineFloatWin.raise()
        } else {
            timelineFloatWin.hide()
        }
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
    onLeftPanelVisibleChanged: layoutSaveTimer.restart()
    onTimelineVisibleChanged: layoutSaveTimer.restart()
    onPanelsSwappedChanged: {
        if (window.layoutRestored) window.applyWorkspaceOrder()
        layoutSaveTimer.restart()
    }
    onTimelineOnTopChanged: {
        if (window.layoutRestored) window.applyWorkspaceOrder()
        layoutSaveTimer.restart()
    }
    onTimelineExpandedChanged: layoutSaveTimer.restart()
    onTimelineMaximizedChanged: layoutSaveTimer.restart()
    onLeftTabIndexChanged: layoutSaveTimer.restart()
    onRightTabIndexChanged: layoutSaveTimer.restart()

    Timer {
        id: layoutSaveTimer
        interval: 400
        onTriggered: if (window.layoutRestored) window.saveCurrentWorkspaceLayout()
    }

    readonly property var leftTabs: [
        { id: "media", shortLabel: "Media", label: "Media Bin", icon: "qrc:/qt/qml/Cernia/resources/icons/ic_media.svg" },
        { id: "shapes", shortLabel: "Shapes", label: "Shapes Library", icon: "qrc:/qt/qml/Cernia/resources/icons/ic_shape.svg" },
        { id: "text", shortLabel: "Text", label: "Text & Fonts", icon: "qrc:/qt/qml/Cernia/resources/icons/ic_text.svg" },
        { id: "rig", shortLabel: "Rig", label: "Null & Camera", icon: "qrc:/qt/qml/Cernia/resources/icons/ic_rig.svg" },
        { id: "fill", shortLabel: "Fill", label: "Color & Fill", icon: "qrc:/qt/qml/Cernia/resources/icons/ic_fill.svg" },
        { id: "move", shortLabel: "Move", label: "Move & Transform", icon: "qrc:/qt/qml/Cernia/resources/icons/ic_move.svg" }
    ]

    readonly property var rightTabs: [
        { id: "border", shortLabel: "Border", label: "Border & Shadow", icon: "qrc:/qt/qml/Cernia/resources/icons/ic_border.svg" },
        { id: "blend", shortLabel: "Blend", label: "Blending & Opacity", icon: "qrc:/qt/qml/Cernia/resources/icons/ic_blend.svg" },
        { id: "edit", shortLabel: "Edit", label: "Edit Shape / Text", icon: "qrc:/qt/qml/Cernia/resources/icons/ic_edit.svg" },
        { id: "effects", shortLabel: "FX", label: "Effects", icon: "qrc:/qt/qml/Cernia/resources/icons/ic_fx.svg" },
        { id: "speed", shortLabel: "Speed", label: "Speed (0.05x - 4.00x)", icon: "qrc:/qt/qml/Cernia/resources/icons/ic_speed.svg" }
    ]

    function syncActivePaneForLeftTab(idx) {
        if (idx === 0) appController.setActivePane("mediaBin")
        else appController.setActivePane("timeline")
        if (idx === 4) window.activeKeyframeGroup = 1
        else if (idx === 5) window.activeKeyframeGroup = 4
        else window.activeKeyframeGroup = 0
    }

    function syncKeyframeGroupForRightTab(idx) {
        if (idx === 0) window.activeKeyframeGroup = 2
        else if (idx === 1) window.activeKeyframeGroup = 3
        else if (idx === 2) window.activeKeyframeGroup = 5
        else if (idx === 3) window.activeKeyframeGroup = 6
        else if (idx === 4) window.activeKeyframeGroup = 7
        else window.activeKeyframeGroup = 0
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
            leftPanelVisible: window.leftPanelVisible,
            inspectorVisible: window.inspectorVisible,
            inspectorWidth: Math.round(window.savedInspectorWidth),
            timelineVisible: window.timelineVisible,
            panelsSwapped: window.panelsSwapped,
            timelineOnTop: window.timelineOnTop,
            customWorkspaces: JSON.stringify(window.customWorkspaces),
            timelineExpanded: window.timelineExpanded,
            timelineMaximized: window.timelineMaximized,
            timelineHeight: Math.round(window.savedTimelineHeight),
            leftTabIndex: window.leftTabIndex,
            rightTabIndex: window.rightTabIndex,
            previewQuality: appController.previewQuality
        })
    }

    function moveSplitChildTo(split, targetItem, targetIndex) {
        if (!split || !targetItem) return
        for (let i = 0; i < split.count; ++i) {
            if (split.itemAt(i) === targetItem) {
                if (i !== targetIndex) split.moveItem(i, targetIndex)
                return
            }
        }
    }

    function applyWorkspaceOrder() {
        if (window.panelsSwapped) {
            window.moveSplitChildTo(topHSplit, inspector, 0)
            window.moveSplitChildTo(topHSplit, previewColumn, 1)
            window.moveSplitChildTo(topHSplit, leftPanel, 2)
        } else {
            window.moveSplitChildTo(topHSplit, leftPanel, 0)
            window.moveSplitChildTo(topHSplit, previewColumn, 1)
            window.moveSplitChildTo(topHSplit, inspector, 2)
        }
        if (window.timelineOnTop) {
            window.moveSplitChildTo(mainVSplit, timelinePane, 0)
            window.moveSplitChildTo(mainVSplit, topHSplit, 1)
        } else {
            window.moveSplitChildTo(mainVSplit, topHSplit, 0)
            window.moveSplitChildTo(mainVSplit, timelinePane, 1)
        }
    }

    function currentWorkspaceSnapshot(presetName) {
        return {
            name: presetName,
            leftPanelVisible: window.leftPanelVisible,
            leftPanelWidth: Math.round(window.savedLeftPanelWidth),
            inspectorVisible: window.inspectorVisible,
            inspectorWidth: Math.round(window.savedInspectorWidth),
            timelineVisible: window.timelineVisible,
            timelineExpanded: window.timelineExpanded,
            timelineMaximized: window.timelineMaximized,
            timelineHeight: Math.round(window.savedTimelineHeight),
            panelsSwapped: window.panelsSwapped,
            timelineOnTop: window.timelineOnTop,
            leftTabIndex: window.leftTabIndex,
            rightTabIndex: window.rightTabIndex
        }
    }

    function applyWorkspacePreset(preset) {
        if (!preset) return
        window.leftPanelVisible = preset.leftPanelVisible !== undefined ? preset.leftPanelVisible : true
        if (preset.leftPanelWidth !== undefined) {
            window.savedLeftPanelWidth = preset.leftPanelWidth
            leftPanel.SplitView.preferredWidth = preset.leftPanelWidth
        }
        window.inspectorVisible = preset.inspectorVisible !== undefined ? preset.inspectorVisible : true
        if (preset.inspectorWidth !== undefined) {
            window.savedInspectorWidth = preset.inspectorWidth
            inspector.SplitView.preferredWidth = preset.inspectorWidth
        }
        window.timelineVisible = preset.timelineVisible !== undefined ? preset.timelineVisible : true
        window.timelineExpanded = preset.timelineExpanded !== undefined ? preset.timelineExpanded : true
        window.timelineMaximized = preset.timelineMaximized !== undefined ? preset.timelineMaximized : false
        if (preset.timelineHeight !== undefined) {
            window.savedTimelineHeight = preset.timelineHeight
        }
        window.panelsSwapped = preset.panelsSwapped === true
        window.timelineOnTop = preset.timelineOnTop === true
        if (preset.leftTabIndex !== undefined) {
            window.leftTabIndex = Math.max(0, Math.min(5, preset.leftTabIndex))
        }
        if (preset.rightTabIndex !== undefined) {
            window.rightTabIndex = Math.max(0, Math.min(4, preset.rightTabIndex))
        }
        window.applyWorkspaceOrder()
        window.applyTimelinePaneHeight()
        window.saveCurrentWorkspaceLayout()
    }

    function saveCustomWorkspace(rawName) {
        const name = (rawName || "").trim()
        if (name.length === 0) return
        const next = window.customWorkspaces.filter(p => p.name !== name)
        next.push(window.currentWorkspaceSnapshot(name))
        window.customWorkspaces = next
        window.saveCurrentWorkspaceLayout()
    }

    function deleteCustomWorkspace(idx) {
        const next = window.customWorkspaces.slice()
        if (idx < 0 || idx >= next.length) return
        next.splice(idx, 1)
        window.customWorkspaces = next
        window.saveCurrentWorkspaceLayout()
    }

    readonly property var builtinWorkspaces: [
        { name: "Default", leftPanelVisible: true, leftPanelWidth: Theme.leftPanelWidth, inspectorVisible: true, inspectorWidth: 380, timelineVisible: true, timelineExpanded: true, timelineMaximized: false, timelineHeight: Theme.timelineHeight, panelsSwapped: false, timelineOnTop: false, leftTabIndex: 0, rightTabIndex: 2 },
        { name: "Editing", leftPanelVisible: true, leftPanelWidth: 390, inspectorVisible: true, inspectorWidth: 380, timelineVisible: true, timelineExpanded: true, timelineMaximized: false, timelineHeight: 340, panelsSwapped: false, timelineOnTop: false, leftTabIndex: 0, rightTabIndex: 3 },
        { name: "Motion", leftPanelVisible: true, leftPanelWidth: 380, inspectorVisible: true, inspectorWidth: 380, timelineVisible: true, timelineExpanded: true, timelineMaximized: false, timelineHeight: 280, panelsSwapped: false, timelineOnTop: false, leftTabIndex: 5, rightTabIndex: 3 },
        { name: "Preview Focus", leftPanelVisible: false, inspectorVisible: false, timelineVisible: false, panelsSwapped: false, timelineOnTop: false },
        { name: "Left-Handed", leftPanelVisible: true, leftPanelWidth: 380, inspectorVisible: true, inspectorWidth: 380, timelineVisible: true, timelineExpanded: true, timelineMaximized: false, timelineHeight: 260, panelsSwapped: true, timelineOnTop: false },
        { name: "Timeline Top", leftPanelVisible: true, leftPanelWidth: 380, inspectorVisible: true, inspectorWidth: 380, timelineVisible: true, timelineExpanded: true, timelineMaximized: false, timelineHeight: 260, panelsSwapped: false, timelineOnTop: true }
    ]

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

    function cyclePreviewZoom() {
        const steps = [1.0, 0.5, 1.0, 1.5, 2.0]
        window.previewZoomStep = (window.previewZoomStep + 1) % steps.length
        window.previewZoom = steps[window.previewZoomStep]
    }

    function resetPreviewZoom() {
        window.previewZoom = 1.0
        window.previewZoomStep = 0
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
            window.leftPanelVisible = lay.leftPanelVisible !== undefined ? lay.leftPanelVisible : true
            window.inspectorVisible = lay.inspectorVisible
            window.savedInspectorWidth = lay.inspectorWidth
            inspector.SplitView.preferredWidth = lay.inspectorWidth
            window.timelineVisible = lay.timelineVisible !== undefined ? lay.timelineVisible : true
            window.panelsSwapped = lay.panelsSwapped === true
            window.timelineOnTop = lay.timelineOnTop === true
            try {
                const parsed = JSON.parse(lay.customWorkspaces || "[]")
                if (Array.isArray(parsed)) window.customWorkspaces = parsed
            } catch (e) {
                window.customWorkspaces = []
            }
            window.timelineExpanded = lay.timelineExpanded
            window.timelineMaximized = lay.timelineMaximized
            window.savedTimelineHeight = lay.timelineHeight
            window.leftTabIndex = Math.max(0, Math.min(5, lay.leftTabIndex))
            window.rightTabIndex = Math.max(0, Math.min(4, lay.rightTabIndex !== undefined ? lay.rightTabIndex : 2))
            appController.setPreviewQuality(lay.previewQuality || "full")
            window.applyWorkspaceOrder()
            window.applyTimelinePaneHeight()
        }
        window.layoutRestored = true
        window.syncTheme()
        if (appController.shouldShowHardwareCheck) {
            hardwareCheckTimer.start()
        }
    }

    function syncTheme() {
        Theme.applyTheme(
            appController.themePreset,
            appController.themeCustomCanvas,
            appController.themeCustomSurface,
            appController.themeCustomAccent,
            appController.themeCustomText,
            appController.editorWallpaperPath.length > 0)
    }

    Connections {
        target: appController
        function onThemeChanged() { window.syncTheme() }
    }

    Timer {
        id: hardwareCheckTimer
        interval: 450
        onTriggered: {
            hardwareCheckDialog.open()
            appController.runHardwareCheck(true)
        }
    }

    Shortcut { sequence: "F11"; context: Qt.ApplicationShortcut; enabled: !window.exportDialogOpen; onActivated: window.toggleFullscreen() }
    Shortcut { sequence: "F1"; context: Qt.ApplicationShortcut; enabled: !window.typingInInput && !window.exportDialogOpen; onActivated: shortcutsPopup.open() }
    Shortcut { sequence: "Q"; context: Qt.ApplicationShortcut; enabled: window.editorActive && appController.timelineModel.count > 0 && !window.exportDialogOpen; onActivated: appController.splitAndDeleteAtPlayhead(true, false) }
    Shortcut { sequence: "W"; context: Qt.ApplicationShortcut; enabled: window.editorActive && appController.timelineModel.count > 0 && !window.exportDialogOpen; onActivated: appController.splitAndDeleteAtPlayhead(false, false) }
    Shortcut { sequence: "Shift+Q"; context: Qt.ApplicationShortcut; enabled: window.editorActive && appController.timelineModel.count > 0 && !window.exportDialogOpen; onActivated: appController.splitAndDeleteAtPlayhead(true, true) }
    Shortcut { sequence: "Shift+W"; context: Qt.ApplicationShortcut; enabled: window.editorActive && appController.timelineModel.count > 0 && !window.exportDialogOpen; onActivated: appController.splitAndDeleteAtPlayhead(false, true) }
    Shortcut { sequence: "Shift+F"; context: Qt.ApplicationShortcut; enabled: window.editorActive && appController.timelineModel.count > 0 && !window.exportDialogOpen; onActivated: appController.freezeFrameAtPlayhead(-1) }
    Shortcut { sequence: "Ctrl+Shift+O"; context: Qt.ApplicationShortcut; enabled: !window.typingInInput && !window.exportDialogOpen; onActivated: openProjectDialog.open() }
    Shortcut { sequence: "Ctrl+S"; context: Qt.ApplicationShortcut; enabled: appController.appMode === "editor" && !window.exportDialogOpen; onActivated: appController.saveCurrentProject() }
    Shortcut { sequence: "Ctrl+Shift+S"; context: Qt.ApplicationShortcut; enabled: appController.appMode === "editor" && !window.exportDialogOpen; onActivated: saveProjectAsDialog.open() }
    Shortcut { sequence: "Ctrl+E"; context: Qt.ApplicationShortcut; enabled: window.editorActive && !window.exportDialogOpen; onActivated: exportDialog.openFromEditor() }
    Shortcut { sequence: "Ctrl+Shift+P"; context: Qt.ApplicationShortcut; enabled: window.editorActive && !window.exportDialogOpen; onActivated: saveFramePngDialog.open() }
    Shortcut { sequence: "Space"; context: Qt.ApplicationShortcut; enabled: window.editorActive && appController.canPlay && !window.exportDialogOpen; onActivated: appController.togglePlayPause() }
    Shortcut { sequence: "Escape"; context: Qt.ApplicationShortcut; enabled: appController.previewDrawMode !== ""; onActivated: vectorDrawOverlay.cancelAction() }
    Shortcut { sequence: "Return"; context: Qt.ApplicationShortcut; enabled: appController.previewDrawMode === "vector"; onActivated: vectorDrawOverlay.finishAction() }
    Shortcut { sequence: "V"; context: Qt.ApplicationShortcut; enabled: window.editorActive && !window.exportDialogOpen; onActivated: appController.setEditTool("select") }
    Shortcut { sequence: "A"; context: Qt.ApplicationShortcut; enabled: window.editorActive && !window.exportDialogOpen; onActivated: appController.setEditTool("track_select_fwd") }
    Shortcut { sequence: "Shift+A"; context: Qt.ApplicationShortcut; enabled: window.editorActive && !window.exportDialogOpen; onActivated: appController.setEditTool("track_select_bwd") }
    Shortcut { sequence: "E"; context: Qt.ApplicationShortcut; enabled: window.editorActive && !window.exportDialogOpen; onActivated: appController.setEditTool("ripple_edit") }
    Shortcut { sequence: "Shift+R"; context: Qt.ApplicationShortcut; enabled: window.editorActive && !window.exportDialogOpen; onActivated: appController.setEditTool("rolling_edit") }
    Shortcut { sequence: "R"; context: Qt.ApplicationShortcut; enabled: window.editorActive && !window.exportDialogOpen; onActivated: appController.setEditTool("rate_stretch") }
    Shortcut { sequence: "Y"; context: Qt.ApplicationShortcut; enabled: window.editorActive && !window.exportDialogOpen; onActivated: appController.setEditTool("slip") }
    Shortcut { sequence: "C"; context: Qt.ApplicationShortcut; enabled: window.editorActive && !window.exportDialogOpen; onActivated: appController.setEditTool("razor") }
    Shortcut { sequence: "P"; context: Qt.ApplicationShortcut; enabled: window.editorActive && !window.exportDialogOpen; onActivated: appController.setEditTool("pen") }
    Shortcut { sequence: "H"; context: Qt.ApplicationShortcut; enabled: window.editorActive && !window.exportDialogOpen; onActivated: appController.setEditTool("hand") }
    Shortcut { sequence: "Z"; context: Qt.ApplicationShortcut; enabled: window.editorActive && !window.exportDialogOpen; onActivated: appController.setEditTool("zoom") }
    Shortcut { sequence: "T"; context: Qt.ApplicationShortcut; enabled: window.editorActive && !window.exportDialogOpen; onActivated: { if (appController.addTextClipAtPlayhead() > 0) { window.leftTabIndex = 2; window.rightTabIndex = 2; window.inspectorVisible = true } } }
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
    Shortcut { sequence: "Ctrl+L"; context: Qt.ApplicationShortcut; enabled: window.editorActive && (appController.selectedClipLinked || appController.timelineModel.selectedClipCount >= 2) && !window.exportDialogOpen; onActivated: appController.toggleLinkSelectedClips() }
    Shortcut { sequence: "Ctrl+Z"; context: Qt.ApplicationShortcut; enabled: window.editorActive && appController.timelineModel.canUndo && !window.exportDialogOpen; onActivated: appController.undo() }
    Shortcut { sequence: "Ctrl+Shift+Z"; context: Qt.ApplicationShortcut; enabled: window.editorActive && appController.timelineModel.canRedo && !window.exportDialogOpen; onActivated: appController.redo() }
    Shortcut { sequence: "Ctrl+Y"; context: Qt.ApplicationShortcut; enabled: window.editorActive && appController.timelineModel.canRedo && !window.exportDialogOpen; onActivated: appController.redo() }
    Shortcut { sequence: "Ctrl+C"; context: Qt.ApplicationShortcut; enabled: window.editorActive && appController.timelineModel.selectedClipId >= 0 && !window.exportDialogOpen; onActivated: appController.copySelectedClip() }
    Shortcut { sequence: "Ctrl+V"; context: Qt.ApplicationShortcut; enabled: window.editorActive && appController.timelineModel.hasClipboard && !window.exportDialogOpen; onActivated: appController.pasteAtPlayhead() }
    Shortcut { sequence: "Ctrl+D"; context: Qt.ApplicationShortcut; enabled: window.editorActive && appController.timelineModel.selectedClipId >= 0 && !window.exportDialogOpen; onActivated: appController.duplicateSelectedClip() }
    Shortcut { sequence: "Ctrl+G"; context: Qt.ApplicationShortcut; enabled: window.editorActive && appController.timelineModel.selectedClipCount >= 2 && !window.exportDialogOpen; onActivated: appController.groupSelectedLayers(false) }
    Shortcut { sequence: "Ctrl+Shift+G"; context: Qt.ApplicationShortcut; enabled: window.editorActive && appController.selectedClipGroupId > 0 && !window.exportDialogOpen; onActivated: appController.ungroupSelectedLayers() }
    Shortcut {
        sequence: "Ctrl+A"
        context: Qt.ApplicationShortcut
        enabled: window.editorActive && !window.exportDialogOpen
        onActivated: {
            if (appController.activePane === "mediaBin") appController.selectAllBinItems()
            else appController.timelineModel.selectAllClips()
        }
    }
    Shortcut { sequence: "\\"; context: Qt.ApplicationShortcut; enabled: window.editorActive && !window.exportDialogOpen; onActivated: timelineView.fitZoom() }
    Shortcut { sequence: "M"; context: Qt.ApplicationShortcut; enabled: window.editorActive && !window.exportDialogOpen; onActivated: appController.toggleMuteActive() }
    Shortcut { sequence: "B"; context: Qt.ApplicationShortcut; enabled: window.editorActive && !window.exportDialogOpen; onActivated: appController.toggleMarkerAtPlayhead() }
    Shortcut { sequence: "["; context: Qt.ApplicationShortcut; enabled: window.editorActive && !window.exportDialogOpen; onActivated: appController.jumpToPrevMarker() }
    Shortcut { sequence: "]"; context: Qt.ApplicationShortcut; enabled: window.editorActive && !window.exportDialogOpen; onActivated: appController.jumpToNextMarker() }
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

    MediaToolsDialog {
        id: mediaToolsDialog
        canImportToEditor: appController.appMode === "editor"
        onImportOutputRequested: (localPath) => {
            appController.openFilePath(localPath)
            mediaToolsDialog.close()
        }
    }

    SettingsDialog {
        id: settingsDialog
        onHardwareCheckRequested: {
            hardwareCheckDialog.open()
            appController.runHardwareCheck(true)
        }
    }

    HardwareCheckDialog {
        id: hardwareCheckDialog
    }

    EffectBrowserDialog {
        id: effectBrowserDialog
        onEffectChosen: (fxType) => appController.addSelectedLayerEffect(fxType)
    }

    ShortcutsDialog {
        id: shortcutsPopup
    }

    Popup {
        id: autosaveRecoveryDialog
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: 420
        padding: Theme.spaceLg
        modal: true
        closePolicy: Popup.NoAutoClose
        visible: appController.pendingAutosaveRecovery

        Overlay.modal: Rectangle {
            color: "#99000000"
        }

        background: Rectangle {
            color: Theme.bgPopover
            radius: Theme.radiusLg
            border.width: 1
            border.color: Theme.borderStrong
        }

        contentItem: ColumnLayout {
            spacing: Theme.spaceMd

            Text {
                text: "Recover Auto-Save Backup?"
                font.family: Theme.fontDisplay
                font.pixelSize: Theme.fontSizeTitle
                font.weight: Font.Bold
                color: Theme.textPrimary
            }

            Text {
                Layout.fillWidth: true
                text: appController.autosaveRecoveryMessage
                wrapMode: Text.WordWrap
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontSizeSm
                color: Theme.textSecondary
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spaceSm

                Item { Layout.fillWidth: true }

                AppButton {
                    text: "Discard Backup"
                    variant: "ghost"
                    onClicked: appController.discardAutosaveRecovery()
                }

                AppButton {
                    text: "Recover Backup"
                    variant: "primary"
                    onClicked: appController.acceptAutosaveRecovery()
                }
            }
        }
    }

    FileDialog {
        id: fileDialog
        title: "Import Media"
        fileMode: FileDialog.OpenFiles
        nameFilters: [
            "Media files (*.mp4 *.mkv *.mov *.avi *.webm *.m4v *.ts *.flv *.png *.jpg *.jpeg *.webp *.bmp *.mp3 *.wav *.aac *.flac *.ogg)",
            "All files (*)"
        ]
        onAccepted: {
            if (selectedFiles && selectedFiles.length > 0) {
                for (let i = 0; i < selectedFiles.length; ++i) {
                    appController.openFileUrl(selectedFiles[i])
                }
            } else if (selectedFile) {
                appController.openFileUrl(selectedFile)
            }
        }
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
        id: saveFramePngDialog
        title: "Save Current Frame as PNG"
        fileMode: FileDialog.SaveFile
        defaultSuffix: "png"
        nameFilters: ["PNG images (*.png)"]
        onAccepted: appController.exportCurrentFramePng(selectedFile)
    }

    FileDialog {
        id: importFontDialog
        title: "Import Custom Font"
        nameFilters: ["Font files (*.ttf *.otf)", "All files (*)"]
        onAccepted: appController.importCustomFont(selectedFile)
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

    LayerInfoDialog {
        id: layerInfoDialog
    }

    Window {
        id: leftFloatWin
        title: "Tools - Cernia"
        width: 400
        height: 680
        minimumWidth: 260
        minimumHeight: 360
        color: Theme.bgSurface
        onClosing: (close) => {
            close.accepted = false
            window.leftPanelFloating = false
        }
        ColumnLayout {
            anchors.fill: parent
            spacing: 0
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 28
                color: Theme.bgTopBar
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    anchors.rightMargin: 6
                    Text {
                        Layout.fillWidth: true
                        text: "TOOLS"
                        font.family: Theme.fontSans
                        font.pixelSize: 10
                        font.weight: Font.DemiBold
                        font.letterSpacing: 0.6
                        color: Theme.textMuted
                    }
                    AppButton {
                        implicitHeight: 22
                        leftPadding: 8
                        rightPadding: 8
                        text: "Re-dock"
                        variant: "secondary"
                        onClicked: window.leftPanelFloating = false
                    }
                }
                Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom; height: 1; color: Theme.borderSubtle }
            }
            Item { id: leftFloatHost; Layout.fillWidth: true; Layout.fillHeight: true; clip: true }
        }
    }

    Window {
        id: rightFloatWin
        title: "Properties - Cernia"
        width: 400
        height: 680
        minimumWidth: 260
        minimumHeight: 360
        color: Theme.bgSurface
        onClosing: (close) => {
            close.accepted = false
            window.inspectorFloating = false
        }
        ColumnLayout {
            anchors.fill: parent
            spacing: 0
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 28
                color: Theme.bgTopBar
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    anchors.rightMargin: 6
                    Text {
                        Layout.fillWidth: true
                        text: "PROPERTIES"
                        font.family: Theme.fontSans
                        font.pixelSize: 10
                        font.weight: Font.DemiBold
                        font.letterSpacing: 0.6
                        color: Theme.textMuted
                    }
                    AppButton {
                        implicitHeight: 22
                        leftPadding: 8
                        rightPadding: 8
                        text: "Re-dock"
                        variant: "secondary"
                        onClicked: window.inspectorFloating = false
                    }
                }
                Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom; height: 1; color: Theme.borderSubtle }
            }
            Item { id: rightFloatHost; Layout.fillWidth: true; Layout.fillHeight: true; clip: true }
        }
    }

    Window {
        id: timelineFloatWin
        title: "Timeline - Cernia"
        width: 1120
        height: 360
        minimumWidth: 640
        minimumHeight: 220
        color: Theme.bgSurface
        onClosing: (close) => {
            close.accepted = false
            window.timelineFloating = false
        }
        ColumnLayout {
            anchors.fill: parent
            spacing: 0
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 28
                color: Theme.bgTopBar
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    anchors.rightMargin: 6
                    Text {
                        Layout.fillWidth: true
                        text: "TIMELINE"
                        font.family: Theme.fontSans
                        font.pixelSize: 10
                        font.weight: Font.DemiBold
                        font.letterSpacing: 0.6
                        color: Theme.textMuted
                    }
                    AppButton {
                        implicitHeight: 22
                        leftPadding: 8
                        rightPadding: 8
                        text: "Re-dock"
                        variant: "secondary"
                        onClicked: window.timelineFloating = false
                    }
                }
                Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom; height: 1; color: Theme.borderSubtle }
            }
            Item { id: timelineFloatHost; Layout.fillWidth: true; Layout.fillHeight: true; clip: true }
        }
    }

    Item {
        id: dockDropOverlays
        parent: window.contentItem
        anchors.fill: parent
        z: 180
        visible: window.dockDragKind.length > 0

        Rectangle {
            visible: window.dockDragKind === "left" || window.dockDragKind === "right"
            x: 8
            y: 56
            width: Math.round(parent.width * 0.24)
            height: parent.height - 64
            radius: Theme.radiusMd
            color: window.dockDropTarget === "left" ? Theme.accentSoft : "transparent"
            border.width: window.dockDropTarget === "left" ? 2 : 1
            border.color: window.dockDropTarget === "left" ? Theme.accent : Theme.borderSubtle
        }
        Rectangle {
            visible: window.dockDragKind === "left" || window.dockDragKind === "right"
            x: parent.width - Math.round(parent.width * 0.24) - 8
            y: 56
            width: Math.round(parent.width * 0.24)
            height: parent.height - 64
            radius: Theme.radiusMd
            color: window.dockDropTarget === "right" ? Theme.accentSoft : "transparent"
            border.width: window.dockDropTarget === "right" ? 2 : 1
            border.color: window.dockDropTarget === "right" ? Theme.accent : Theme.borderSubtle
        }
        Rectangle {
            visible: window.dockDragKind === "timeline"
            x: 8
            y: 56
            width: parent.width - 16
            height: Math.round(parent.height * 0.30)
            radius: Theme.radiusMd
            color: window.dockDropTarget === "top" ? Theme.accentSoft : "transparent"
            border.width: window.dockDropTarget === "top" ? 2 : 1
            border.color: window.dockDropTarget === "top" ? Theme.accent : Theme.borderSubtle
        }
        Rectangle {
            visible: window.dockDragKind === "timeline"
            x: 8
            y: parent.height - Math.round(parent.height * 0.30) - 8
            width: parent.width - 16
            height: Math.round(parent.height * 0.30)
            radius: Theme.radiusMd
            color: window.dockDropTarget === "bottom" ? Theme.accentSoft : "transparent"
            border.width: window.dockDropTarget === "bottom" ? 2 : 1
            border.color: window.dockDropTarget === "bottom" ? Theme.accent : Theme.borderSubtle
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
        onSettingsRequested: settingsDialog.open()
        onMediaToolsRequested: mediaToolsDialog.open()
        onExportVideoRequested: (projectFilePath) => exportDialog.openFromProject(projectFilePath)
    }

    Rectangle {
        id: dragProxy
        property string mediaPath: ""
        property var mediaPaths: []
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

    Item {
        id: editorWallpaperLayer
        anchors.fill: parent
        visible: appController.appMode === "editor" && appController.editorWallpaperPath.length > 0
        clip: true

        Image {
            id: editorWpImg
            anchors.fill: parent
            source: appController.editorWallpaperPath.length > 0 ? ("file:///" + appController.editorWallpaperPath.replace(/\\/g, "/")) : ""
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            cache: true
            visible: false
        }

        MultiEffect {
            anchors.fill: editorWpImg
            source: editorWpImg
            blurEnabled: appController.wallpaperBlur > 0.5
            blur: Math.min(1.0, appController.wallpaperBlur / 32.0)
            blurMax: 32
            opacity: appController.wallpaperOpacity
        }

        Rectangle {
            anchors.fill: parent
            color: Theme.bgCanvas
            opacity: appController.wallpaperDim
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
                        id: topBarLogoImg
                        anchors.centerIn: parent
                        width: 16
                        height: 16
                        source: "qrc:/qt/qml/Cernia/resources/icons/cernia_logo.svg"
                        sourceSize.width: 32
                        sourceSize.height: 32
                        fillMode: Image.PreserveAspectFit
                        visible: false
                    }
                    MultiEffect {
                        anchors.fill: topBarLogoImg
                        source: topBarLogoImg
                        colorization: 1.0
                        colorizationColor: Theme.textPrimary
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
                    color: appController.saveStatusText.indexOf("failed") >= 0
                        ? Theme.dangerText
                        : (appController.saveStatusText === "Recovered" ? Theme.warnText : Theme.textDisabled)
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
                            InfoRow { label: "Decoder"; value: appController.decoderBackend; labelWidth: 72 }
                            InfoRow { label: "FX Engine"; value: appController.fxBackendName; labelWidth: 72 }
                            InfoRow { label: "Probe"; value: appController.encoderDetail; monospace: false; labelWidth: 72 }
                            InfoRow { label: "GPU"; value: appController.gpuAdapterName; monospace: false; labelWidth: 72 }
                            InfoRow { label: "Renderer"; value: appController.renderBackendName; monospace: false; labelWidth: 72 }
                            InfoRow { label: "Audio"; value: appController.audioBackendName; monospace: false; labelWidth: 72 }
                        }
                    }
                }

                AppButton {
                    implicitHeight: 28
                    leftPadding: 10
                    rightPadding: 10
                    text: "Tools"
                    variant: "ghost"
                    tooltipText: "Compress, Convert & Download Media"
                    onClicked: mediaToolsDialog.open()
                }

                AppButton {
                    id: workspaceBtn
                    implicitHeight: 28
                    leftPadding: 10
                    rightPadding: 10
                    text: "Workspace"
                    variant: "ghost"
                    activeTone: workspacePopup.opened ? "accent" : ""
                    tooltipText: "Customize Workspace Layout"
                    onClicked: workspacePopup.opened ? workspacePopup.close() : workspacePopup.open()

                    Popup {
                        id: workspacePopup
                        x: workspaceBtn.width - width
                        y: workspaceBtn.height + 6
                        width: 268
                        padding: Theme.spaceMd
                        focus: true
                        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

                        background: Rectangle {
                            color: Theme.bgPopover
                            radius: Theme.radiusMd
                            border.width: 1
                            border.color: Theme.borderStrong
                        }

                        contentItem: ColumnLayout {
                            spacing: Theme.spaceSm

                            Text {
                                text: "PANELS"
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

                                AppButton {
                                    Layout.fillWidth: true
                                    implicitHeight: 26
                                    text: (window.leftPanelVisible ? "\u2713 " : "") + "Tools Panel"
                                    variant: "secondary"
                                    activeTone: window.leftPanelVisible ? "accent" : ""
                                    onClicked: window.leftPanelVisible = !window.leftPanelVisible
                                }
                                AppButton {
                                    Layout.fillWidth: true
                                    implicitHeight: 26
                                    text: (window.inspectorVisible ? "\u2713 " : "") + "Properties"
                                    variant: "secondary"
                                    activeTone: window.inspectorVisible ? "accent" : ""
                                    onClicked: window.toggleInspector()
                                }
                                AppButton {
                                    Layout.fillWidth: true
                                    implicitHeight: 26
                                    text: "Layer Info"
                                    variant: "secondary"
                                    onClicked: layerInfoDialog.open()
                                }
                                AppButton {
                                    Layout.fillWidth: true
                                    implicitHeight: 26
                                    text: (window.timelineVisible ? "\u2713 " : "") + "Timeline"
                                    variant: "secondary"
                                    activeTone: window.timelineVisible ? "accent" : ""
                                    onClicked: window.timelineVisible = !window.timelineVisible
                                }
                                AppButton {
                                    Layout.fillWidth: true
                                    implicitHeight: 26
                                    text: (window.showPreviewOverlay ? "\u2713 " : "") + "Overlay"
                                    variant: "secondary"
                                    activeTone: window.showPreviewOverlay ? "accent" : ""
                                    onClicked: window.showPreviewOverlay = !window.showPreviewOverlay
                                }
                                AppButton {
                                    Layout.fillWidth: true
                                    implicitHeight: 26
                                    text: window.panelsSwapped ? "Swap: Right" : "Swap: Left"
                                    variant: "secondary"
                                    activeTone: window.panelsSwapped ? "accent" : ""
                                    onClicked: window.panelsSwapped = !window.panelsSwapped
                                }
                                AppButton {
                                    Layout.fillWidth: true
                                    implicitHeight: 26
                                    text: window.timelineOnTop ? "Timeline: Top" : "Timeline: Bot"
                                    variant: "secondary"
                                    activeTone: window.timelineOnTop ? "accent" : ""
                                    onClicked: window.timelineOnTop = !window.timelineOnTop
                                }
                            }

                            Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 1
                                color: Theme.borderSubtle
                            }

                            Text {
                                text: "PRESETS"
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
                                    model: window.builtinWorkspaces
                                    delegate: AppButton {
                                        required property var modelData
                                        Layout.fillWidth: true
                                        implicitHeight: 26
                                        text: modelData.name
                                        variant: "ghost"
                                        onClicked: {
                                            window.applyWorkspacePreset(modelData)
                                            workspacePopup.close()
                                        }
                                    }
                                }
                            }

                            Repeater {
                                model: window.customWorkspaces
                                delegate: RowLayout {
                                    required property int index
                                    required property var modelData
                                    Layout.fillWidth: true
                                    spacing: 4

                                    AppButton {
                                        Layout.fillWidth: true
                                        implicitHeight: 26
                                        text: modelData.name
                                        variant: "secondary"
                                        onClicked: {
                                            window.applyWorkspacePreset(modelData)
                                            workspacePopup.close()
                                        }
                                    }
                                    AppButton {
                                        implicitWidth: 26
                                        implicitHeight: 26
                                        text: "\u00D7"
                                        variant: "ghost"
                                        activeTone: "danger"
                                        tooltipText: "Delete Preset"
                                        onClicked: window.deleteCustomWorkspace(index)
                                    }
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6

                                Rectangle {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 26
                                    radius: Theme.radiusXs
                                    color: wsNameInput.activeFocus ? Theme.bgCanvas : Theme.bgRecessed
                                    border.width: 1
                                    border.color: wsNameInput.activeFocus ? Theme.accent : Theme.borderSubtle

                                    TextInput {
                                        id: wsNameInput
                                        anchors.fill: parent
                                        anchors.leftMargin: 6
                                        anchors.rightMargin: 6
                                        verticalAlignment: Text.AlignVCenter
                                        color: Theme.textPrimary
                                        selectionColor: Theme.accentSoft
                                        font.family: Theme.fontSans
                                        font.pixelSize: Theme.fontSizeXs
                                        clip: true

                                        Text {
                                            visible: wsNameInput.text.length === 0
                                            anchors.verticalCenter: parent.verticalCenter
                                            text: "Custom name..."
                                            font.family: Theme.fontSans
                                            font.pixelSize: Theme.fontSizeXs
                                            color: Theme.textDisabled
                                        }

                                        onAccepted: {
                                            window.saveCustomWorkspace(wsNameInput.text)
                                            wsNameInput.text = ""
                                        }
                                    }
                                }

                                AppButton {
                                    implicitHeight: 26
                                    leftPadding: 10
                                    rightPadding: 10
                                    text: "Save"
                                    variant: "primary"
                                    enabled: wsNameInput.text.trim().length > 0
                                    onClicked: {
                                        window.saveCustomWorkspace(wsNameInput.text)
                                        wsNameInput.text = ""
                                    }
                                }
                            }
                        }
                    }
                }

                AppButton {
                    implicitWidth: 28
                    implicitHeight: 28
                    iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_help.svg"
                    iconSize: 14
                    variant: "ghost"
                    tooltipText: "Keyboard Shortcuts (F1)"
                    onClicked: shortcutsPopup.open()
                }

                AppButton {
                    implicitWidth: 28
                    implicitHeight: 28
                    iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_settings.svg"
                    iconSize: 14
                    variant: "ghost"
                    tooltipText: "Preferences, Theme & Hardware"
                    onClicked: settingsDialog.open()
                }

                AppButton {
                    implicitWidth: 28
                    implicitHeight: 28
                    iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_panel_right.svg"
                    iconSize: 14
                    variant: "ghost"
                    activeTone: window.inspectorVisible ? "accent" : ""
                    tooltipText: window.inspectorVisible ? "Hide Layer Properties" : "Show Layer Properties"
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
                    visible: window.leftPanelVisible && !window.leftPanelFloating
                    SplitView.preferredWidth: Theme.leftPanelWidth
                    SplitView.minimumWidth: 160
                    SplitView.maximumWidth: Math.max(300, Math.round(topHSplit.width * 0.75))
                    color: Theme.bgSurface
                    clip: true
                    onWidthChanged: {
                        if (window.layoutRestored && appController.appMode === "editor" && window.leftPanelVisible && !window.leftPanelFloating && width >= 160) window.savedLeftPanelWidth = width
                        layoutSaveTimer.restart()
                    }

                    readonly property bool isActivePane: (window.leftTabIndex === 0 && appController.activePane === "mediaBin") ||
                                                       (window.leftTabIndex > 0 && appController.activePane === "timeline")

                    Item {
                        id: leftPanelContent
                        anchors.fill: parent

                        Rectangle {
                            id: leftDockHeader
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            height: 24
                            visible: !window.leftPanelFloating
                            color: Theme.timelineRulerBg

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 8
                                anchors.rightMargin: 4
                                spacing: 4
                                Text {
                                    Layout.fillWidth: true
                                    text: "\u22EE\u22EE  TOOLS"
                                    font.family: Theme.fontSans
                                    font.pixelSize: 9
                                    font.weight: Font.DemiBold
                                    font.letterSpacing: 0.6
                                    color: leftDockDrag.pressed || leftDockDrag.containsMouse ? Theme.textPrimary : Theme.textMuted
                                }
                                AppButton {
                                    implicitWidth: 20
                                    implicitHeight: 18
                                    leftPadding: 0
                                    rightPadding: 0
                                    iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_popout.svg"
                                    iconSize: 11
                                    variant: "ghost"
                                    tooltipText: "Undock Tools Panel"
                                    onClicked: window.leftPanelFloating = true
                                }
                            }

                            MouseArea {
                                id: leftDockDrag
                                anchors.fill: parent
                                anchors.rightMargin: 26
                                hoverEnabled: true
                                cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                                onPressed: {
                                    window.dockDragKind = "left"
                                    window.dockDropTarget = ""
                                }
                                onPositionChanged: (mouse) => {
                                    if (!pressed) return
                                    const pt = leftDockDrag.mapToItem(window.contentItem, mouse.x, mouse.y)
                                    if (pt.x > window.width * 0.65) window.dockDropTarget = "right"
                                    else if (pt.x < window.width * 0.35) window.dockDropTarget = "left"
                                    else window.dockDropTarget = ""
                                }
                                onReleased: {
                                    if (window.dockDropTarget === "right") window.panelsSwapped = true
                                    else if (window.dockDropTarget === "left") window.panelsSwapped = false
                                    window.dockDragKind = ""
                                    window.dockDropTarget = ""
                                }
                                onCanceled: {
                                    window.dockDragKind = ""
                                    window.dockDropTarget = ""
                                }
                            }

                            Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom; height: 1; color: Theme.borderSubtle }
                        }

                        Rectangle {
                            id: leftTabRail
                            anchors.left: parent.left
                            anchors.top: window.leftPanelFloating ? parent.top : leftDockHeader.bottom
                            anchors.bottom: parent.bottom
                            width: 56
                            color: Theme.timelineRulerBg

                        Rectangle {
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.bottom: parent.bottom
                            width: 1
                            color: Theme.borderSubtle
                        }

                        ColumnLayout {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.bottom: parent.bottom
                            anchors.rightMargin: 1
                            anchors.topMargin: 6
                            anchors.bottomMargin: 6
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
                                    Layout.preferredHeight: 48

                                    Rectangle {
                                        anchors.fill: parent
                                        anchors.leftMargin: 4
                                        anchors.rightMargin: 4
                                        radius: Theme.radiusXs
                                        color: tabBtn.selected
                                            ? Theme.bgSurface
                                            : (tabMouse.containsMouse ? Theme.bgSurfaceHover : "transparent")
                                        Behavior on color { ColorAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }
                                    }

                                    ColumnLayout {
                                        anchors.centerIn: parent
                                        spacing: 3

                                        Image {
                                            Layout.alignment: Qt.AlignHCenter
                                            Layout.preferredWidth: 16
                                            Layout.preferredHeight: 16
                                            source: tabBtn.modelData.icon
                                            sourceSize.width: 32
                                            sourceSize.height: 32
                                            opacity: tabBtn.selected ? 1.0 : 0.65
                                        }

                                        Text {
                                            Layout.alignment: Qt.AlignHCenter
                                            text: tabBtn.modelData.shortLabel
                                            font.family: Theme.fontSans
                                            font.pixelSize: 10
                                            font.weight: tabBtn.selected ? Font.DemiBold : Font.Medium
                                            color: tabBtn.selected ? Theme.textPrimary : Theme.textMuted
                                            Behavior on color { ColorAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }
                                        }
                                    }

                                    Rectangle {
                                        opacity: tabBtn.selected ? 1.0 : 0.0
                                        anchors.left: parent.left
                                        anchors.top: parent.top
                                        anchors.bottom: parent.bottom
                                        anchors.topMargin: 8
                                        anchors.bottomMargin: 8
                                        width: 2
                                        radius: 1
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
                    }

                    StackLayout {
                        anchors.left: leftTabRail.right
                        anchors.right: parent.right
                        anchors.top: window.leftPanelFloating ? parent.top : leftDockHeader.bottom
                        anchors.bottom: parent.bottom
                        currentIndex: window.leftTabIndex <= 3 ? window.leftTabIndex : 4
                        clip: true

                        MediaBinPanel {
                            dragHost: window.contentItem
                            dragProxyItem: dragProxy
                            onImportRequested: fileDialog.open()
                            onRelinkRequested: (binIdx) => {
                                window.relinkTargetIndex = binIdx
                                relinkDialog.open()
                            }
                        }

                        ShapesTab {
                            onShapeInserted: {
                                window.inspectorVisible = true
                                window.rightTabIndex = 2
                            }
                        }

                        TextTab {
                            onImportFontRequested: importFontDialog.open()
                            onTextInserted: {
                                window.inspectorVisible = true
                                window.rightTabIndex = 2
                            }
                        }

                        RigTab {
                            onRigLayerInserted: {
                                window.leftTabIndex = 5
                            }
                        }

                        Flickable {
                            id: leftPropFlick
                            clip: true
                            contentHeight: leftPropCol.implicitHeight + Theme.spaceLg * 2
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
                                id: leftPropCol
                                width: Math.max(120, leftPropFlick.width - Theme.spaceMd * 2)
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
                                            : (appController.selectedClipIsNull
                                                ? "qrc:/qt/qml/Cernia/resources/icons/ic_null.svg"
                                                : (appController.selectedClipIsCamera
                                                    ? "qrc:/qt/qml/Cernia/resources/icons/ic_camera.svg"
                                                    : (appController.selectedClipIsText
                                                        ? "qrc:/qt/qml/Cernia/resources/icons/ic_text.svg"
                                                        : (appController.selectedClipIsShape
                                                            ? "qrc:/qt/qml/Cernia/resources/icons/ic_shape.svg"
                                                            : "qrc:/qt/qml/Cernia/resources/icons/ic_video.svg"))))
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
                                        visible: !(appController.selectedClipIsAudio && (window.leftTabIndex === 4 || window.leftTabIndex === 5))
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

                                FillTab {
                                    visible: window.leftTabIndex === 4 && appController.timelineModel.selectedClipId >= 0
                                    Layout.fillWidth: true
                                    onReplaceMediaRequested: replaceMediaDialog.open()
                                }
                                MoveTab {
                                    visible: window.leftTabIndex === 5 && appController.timelineModel.selectedClipId >= 0
                                    Layout.fillWidth: true
                                }
                            }
                        }
                    }
                    }
                }

                ColumnLayout {
                    id: previewColumn
                    SplitView.fillWidth: true
                    SplitView.minimumWidth: 160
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
                                text: window.previewZoom === 1.0 ? "Fit" : Math.round(window.previewZoom * 100) + "%"
                                variant: "ghost"
                                activeTone: window.previewZoom !== 1.0 ? "accent" : ""
                                tooltipText: "Preview Zoom (right-click to reset to Fit)"
                                onClicked: window.cyclePreviewZoom()

                                MouseArea {
                                    anchors.fill: parent
                                    acceptedButtons: Qt.RightButton
                                    onClicked: window.resetPreviewZoom()
                                }
                            }

                            AppButton {
                                implicitHeight: 24
                                leftPadding: 8
                                rightPadding: 8
                                text: "Grid"
                                variant: "ghost"
                                activeTone: window.showPreviewGrid ? "accent" : ""
                                tooltipText: "Toggle Rule-of-Thirds Grid"
                                onClicked: window.showPreviewGrid = !window.showPreviewGrid
                            }

                            AppButton {
                                implicitHeight: 24
                                leftPadding: 8
                                rightPadding: 8
                                text: "Box"
                                variant: "ghost"
                                activeTone: window.showPreviewOverlay ? "accent" : ""
                                tooltipText: "Toggle Transform Box Overlay"
                                onClicked: window.showPreviewOverlay = !window.showPreviewOverlay
                            }

                            AppButton {
                                implicitHeight: 24
                                leftPadding: 8
                                rightPadding: 8
                                text: "PNG"
                                variant: "ghost"
                                tooltipText: "Export Current Frame as Full-Res PNG (Ctrl+Shift+P)"
                                onClicked: saveFramePngDialog.open()
                            }

                            Row {
                                spacing: 2
                                Repeater {
                                    model: [
                                        { label: "Full", value: "full" },
                                        { label: "1/2", value: "half" },
                                        { label: "1/4", value: "quarter" },
                                        { label: "1/8", value: "eighth" }
                                    ]
                                    AppButton {
                                        required property var modelData
                                        implicitHeight: 24
                                        leftPadding: 6
                                        rightPadding: 6
                                        text: modelData.label
                                        variant: "ghost"
                                        activeTone: appController.previewQuality === modelData.value ? "accent" : ""
                                        tooltipText: "Preview Proxy Resolution (Export always renders Full)"
                                        onClicked: appController.setPreviewQuality(modelData.value)
                                    }
                                }
                            }

                            AppButton {
                                implicitHeight: 24
                                leftPadding: 6
                                rightPadding: 6
                                text: "FX"
                                variant: "ghost"
                                activeTone: appController.fxBypass ? "warn" : ""
                                tooltipText: appController.fxBypass ? "Effects Bypassed in Preview (Export unaffected)" : "Bypass Effects for Faster Preview"
                                onClicked: appController.setFxBypass(!appController.fxBypass)
                            }

                            AppButton {
                                implicitHeight: 24
                                leftPadding: 6
                                rightPadding: 6
                                text: "No MB"
                                variant: "ghost"
                                activeTone: appController.skipMotionBlurPreview ? "warn" : ""
                                tooltipText: appController.skipMotionBlurPreview ? "Motion Blur Skipped in Preview (Export unaffected)" : "Skip Motion Blur in Preview"
                                onClicked: appController.setSkipMotionBlurPreview(!appController.skipMotionBlurPreview)
                            }

                            AppButton {
                                implicitHeight: 24
                                leftPadding: 6
                                rightPadding: 6
                                text: appController.ramPreviewRunning
                                    ? (appController.ramPreviewProgress + "%")
                                    : (appController.ramPreviewFrameCount > 0 ? ("RAM " + appController.ramPreviewFrameCount) : "RAM")
                                variant: "ghost"
                                activeTone: appController.ramPreviewRunning ? "warn" : (appController.ramPreviewFrameCount > 0 ? "accent" : "")
                                tooltipText: "Render Work Area RAM Preview (4s from playhead, right-click to clear)"
                                onClicked: appController.renderRamPreview()

                                MouseArea {
                                    anchors.fill: parent
                                    acceptedButtons: Qt.RightButton
                                    onClicked: appController.clearRamPreview()
                                }
                            }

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

                        MouseArea {
                            anchors.fill: parent
                            acceptedButtons: Qt.LeftButton
                            onDoubleClicked: window.resetPreviewZoom()
                        }

                        WheelHandler {
                            acceptedModifiers: Qt.ControlModifier
                            onWheel: (event) => {
                                const factor = event.angleDelta.y > 0 ? 1.12 : (1.0 / 1.12)
                                window.previewZoom = Math.max(0.25, Math.min(4.0, window.previewZoom * factor))
                                window.previewZoomStep = 0
                                event.accepted = true
                            }
                        }

                        Item {
                            id: stageBounds
                            anchors.fill: parent
                            anchors.margins: Theme.spaceLg

                            readonly property real safeAspect: appController.canvasAspectRatio > 0 ? appController.canvasAspectRatio : (16.0 / 9.0)
                            readonly property real fitWidth: Math.max(0, Math.min(width, height * safeAspect))
                            readonly property real fitHeight: Math.max(0, Math.min(height, width / safeAspect))

                            Rectangle {
                                anchors.centerIn: parent
                                width: Math.round(stageBounds.fitWidth * window.previewZoom)
                                height: Math.round(stageBounds.fitHeight * window.previewZoom)
                                color: appController.sequenceBackground === "transparent"
                                    ? Theme.bgStageBlack
                                    : appController.sequenceBackground
                                border.width: 1
                                border.color: Theme.borderStrong
                                clip: true

                                Canvas {
                                    id: previewGridCanvas
                                    visible: window.showPreviewGrid
                                    anchors.fill: parent
                                    z: 9
                                    onVisibleChanged: if (visible) requestPaint()
                                    onWidthChanged: requestPaint()
                                    onHeightChanged: requestPaint()
                                    onPaint: {
                                        const ctx = getContext("2d")
                                        ctx.clearRect(0, 0, width, height)
                                        if (width < 4 || height < 4) return
                                        ctx.lineWidth = 1
                                        ctx.strokeStyle = "rgba(255, 255, 255, 0.34)"
                                        ctx.beginPath()
                                        const x1 = Math.round(width / 3) + 0.5
                                        const x2 = Math.round(width * 2 / 3) + 0.5
                                        const y1 = Math.round(height / 3) + 0.5
                                        const y2 = Math.round(height * 2 / 3) + 0.5
                                        ctx.moveTo(x1, 0)
                                        ctx.lineTo(x1, height)
                                        ctx.moveTo(x2, 0)
                                        ctx.lineTo(x2, height)
                                        ctx.moveTo(0, y1)
                                        ctx.lineTo(width, y1)
                                        ctx.moveTo(0, y2)
                                        ctx.lineTo(width, y2)
                                        ctx.stroke()
                                        ctx.strokeStyle = "rgba(255, 255, 255, 0.68)"
                                        ctx.beginPath()
                                        const cx = width * 0.5
                                        const cy = height * 0.5
                                        ctx.moveTo(cx - 10, cy)
                                        ctx.lineTo(cx + 10, cy)
                                        ctx.moveTo(cx, cy - 10)
                                        ctx.lineTo(cx, cy + 10)
                                        ctx.stroke()
                                    }
                                }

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
                                    overlayEnabled: window.showPreviewOverlay
                                }

                                VectorDrawOverlay {
                                    id: vectorDrawOverlay
                                    anchors.fill: parent
                                    z: 12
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

                Rectangle {
                    id: inspector
                    visible: window.inspectorVisible && !window.inspectorFloating
                    SplitView.preferredWidth: window.savedInspectorWidth
                    SplitView.minimumWidth: 180
                    SplitView.maximumWidth: Math.max(300, Math.round(topHSplit.width * 0.65))
                    color: Theme.bgSurface
                    clip: true
                    onWidthChanged: {
                        if (window.inspectorVisible && !window.inspectorFloating && width >= 180) window.savedInspectorWidth = width
                        layoutSaveTimer.restart()
                    }

                    Item {
                        id: inspectorContent
                        anchors.fill: parent

                        Rectangle {
                            id: rightDockHeader
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            height: 24
                            visible: !window.inspectorFloating
                            color: Theme.timelineRulerBg

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 8
                                anchors.rightMargin: 4
                                spacing: 4
                                Text {
                                    Layout.fillWidth: true
                                    text: "\u22EE\u22EE  PROPERTIES"
                                    font.family: Theme.fontSans
                                    font.pixelSize: 9
                                    font.weight: Font.DemiBold
                                    font.letterSpacing: 0.6
                                    color: rightDockDrag.pressed || rightDockDrag.containsMouse ? Theme.textPrimary : Theme.textMuted
                                }
                                AppButton {
                                    implicitWidth: 20
                                    implicitHeight: 18
                                    leftPadding: 0
                                    rightPadding: 0
                                    iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_popout.svg"
                                    iconSize: 11
                                    variant: "ghost"
                                    tooltipText: "Undock Properties Panel"
                                    onClicked: window.inspectorFloating = true
                                }
                            }

                            MouseArea {
                                id: rightDockDrag
                                anchors.fill: parent
                                anchors.rightMargin: 26
                                hoverEnabled: true
                                cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                                onPressed: {
                                    window.dockDragKind = "right"
                                    window.dockDropTarget = ""
                                }
                                onPositionChanged: (mouse) => {
                                    if (!pressed) return
                                    const pt = rightDockDrag.mapToItem(window.contentItem, mouse.x, mouse.y)
                                    if (pt.x < window.width * 0.35) window.dockDropTarget = "left"
                                    else if (pt.x > window.width * 0.65) window.dockDropTarget = "right"
                                    else window.dockDropTarget = ""
                                }
                                onReleased: {
                                    if (window.dockDropTarget === "left") window.panelsSwapped = true
                                    else if (window.dockDropTarget === "right") window.panelsSwapped = false
                                    window.dockDragKind = ""
                                    window.dockDropTarget = ""
                                }
                                onCanceled: {
                                    window.dockDragKind = ""
                                    window.dockDropTarget = ""
                                }
                            }

                            Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom; height: 1; color: Theme.borderSubtle }
                        }

                        Rectangle {
                            id: rightTabRail
                            anchors.right: parent.right
                            anchors.top: window.inspectorFloating ? parent.top : rightDockHeader.bottom
                            anchors.bottom: parent.bottom
                            width: 56
                            color: Theme.timelineRulerBg

                        Rectangle {
                            anchors.left: parent.left
                            anchors.top: parent.top
                            anchors.bottom: parent.bottom
                            width: 1
                            color: Theme.borderSubtle
                        }

                        ColumnLayout {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.bottom: parent.bottom
                            anchors.leftMargin: 1
                            anchors.topMargin: 6
                            anchors.bottomMargin: 6
                            spacing: 2

                            Repeater {
                                model: window.rightTabs

                                Item {
                                    id: rTabBtn
                                    required property int index
                                    required property var modelData
                                    readonly property bool selected: window.rightTabIndex === index
                                    clip: true

                                    ToolTip.visible: rTabMouse.containsMouse
                                    ToolTip.text: rTabBtn.modelData.label

                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 48

                                    Rectangle {
                                        anchors.fill: parent
                                        anchors.leftMargin: 4
                                        anchors.rightMargin: 4
                                        radius: Theme.radiusXs
                                        color: rTabBtn.selected
                                            ? Theme.bgSurface
                                            : (rTabMouse.containsMouse ? Theme.bgSurfaceHover : "transparent")
                                        Behavior on color { ColorAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }
                                    }

                                    ColumnLayout {
                                        anchors.centerIn: parent
                                        spacing: 3

                                        Image {
                                            Layout.alignment: Qt.AlignHCenter
                                            Layout.preferredWidth: 16
                                            Layout.preferredHeight: 16
                                            source: rTabBtn.modelData.icon
                                            sourceSize.width: 32
                                            sourceSize.height: 32
                                            opacity: rTabBtn.selected ? 1.0 : 0.65
                                        }

                                        Text {
                                            Layout.alignment: Qt.AlignHCenter
                                            text: rTabBtn.modelData.shortLabel
                                            font.family: Theme.fontSans
                                            font.pixelSize: 10
                                            font.weight: rTabBtn.selected ? Font.DemiBold : Font.Medium
                                            color: rTabBtn.selected ? Theme.textPrimary : Theme.textMuted
                                        }
                                    }

                                    Rectangle {
                                        opacity: rTabBtn.selected ? 1.0 : 0.0
                                        anchors.right: parent.right
                                        anchors.top: parent.top
                                        anchors.bottom: parent.bottom
                                        anchors.topMargin: 8
                                        anchors.bottomMargin: 8
                                        width: 2
                                        radius: 1
                                        color: Theme.accent
                                    }

                                    MouseArea {
                                        id: rTabMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: {
                                            window.rightTabIndex = rTabBtn.index
                                            window.syncKeyframeGroupForRightTab(rTabBtn.index)
                                            appController.setActivePane("timeline")
                                        }
                                    }
                                }
                            }
                        }
                    }

                    Flickable {
                        id: rightInspectorFlick
                        anchors.left: parent.left
                        anchors.right: rightTabRail.left
                        anchors.top: window.inspectorFloating ? parent.top : rightDockHeader.bottom
                        anchors.bottom: parent.bottom
                        contentHeight: rightInspectorCol.implicitHeight + Theme.spaceLg * 2
                        boundsBehavior: Flickable.StopAtBounds
                        clip: true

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
                            id: rightInspectorCol
                            width: Math.max(120, rightInspectorFlick.width - Theme.spaceMd * 2)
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
                                        : (appController.selectedClipIsNull
                                            ? "qrc:/qt/qml/Cernia/resources/icons/ic_null.svg"
                                            : (appController.selectedClipIsCamera
                                                ? "qrc:/qt/qml/Cernia/resources/icons/ic_camera.svg"
                                                : (appController.selectedClipIsText
                                                    ? "qrc:/qt/qml/Cernia/resources/icons/ic_text.svg"
                                                    : (appController.selectedClipIsShape
                                                        ? "qrc:/qt/qml/Cernia/resources/icons/ic_shape.svg"
                                                        : "qrc:/qt/qml/Cernia/resources/icons/ic_video.svg"))))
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
                                    implicitWidth: 22
                                    implicitHeight: 22
                                    iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_info.svg"
                                    iconSize: 12
                                    variant: "ghost"
                                    tooltipText: "Layer & Media Info"
                                    onClicked: layerInfoDialog.open()
                                }
                            }

                            Rectangle {
                                visible: appController.timelineModel.selectedClipId >= 0
                                Layout.fillWidth: true
                                Layout.preferredHeight: 1
                                color: Theme.borderSubtle
                            }

                            BorderTab {
                                visible: window.rightTabIndex === 0 && appController.timelineModel.selectedClipId >= 0
                                Layout.fillWidth: true
                            }
                            BlendTab {
                                visible: window.rightTabIndex === 1 && appController.timelineModel.selectedClipId >= 0
                                Layout.fillWidth: true
                            }
                            EditTab {
                                visible: window.rightTabIndex === 2 && appController.timelineModel.selectedClipId >= 0
                                Layout.fillWidth: true
                                onImportFontRequested: importFontDialog.open()
                            }
                            EffectsTab {
                                visible: window.rightTabIndex === 3 && appController.timelineModel.selectedClipId >= 0
                                Layout.fillWidth: true
                                onAddEffectRequested: effectBrowserDialog.open()
                            }
                            SpeedTab {
                                visible: window.rightTabIndex === 4 && appController.timelineModel.selectedClipId >= 0
                                Layout.fillWidth: true
                            }
                        }
                    }
                    }
                }
            }

            Item {
                id: timelinePane
                visible: window.timelineVisible && !window.timelineFloating
                Layout.fillWidth: true
                SplitView.preferredHeight: Theme.transportBarHeight + Theme.timelineHeight
                SplitView.minimumHeight: Theme.transportBarHeight + Theme.timelineCollapsedHeight
                SplitView.maximumHeight: Math.max(Theme.transportBarHeight + Theme.timelineCollapsedHeight, Math.round(mainVSplit.height * 0.90))
                clip: true
                onHeightChanged: {
                    if (window.timelineFloating) return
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

                ColumnLayout {
                    id: timelineContent
                    anchors.fill: parent
                    spacing: 0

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
                            visible: !window.timelineFloating
                            implicitWidth: 26
                            implicitHeight: 26
                            leftPadding: 0
                            rightPadding: 0
                            text: "\u22EE\u22EE"
                            variant: "ghost"
                            tooltipText: "Drag to dock Timeline Top / Bottom"
                            MouseArea {
                                id: tlDockDrag
                                anchors.fill: parent
                                cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                                onPressed: {
                                    window.dockDragKind = "timeline"
                                    window.dockDropTarget = ""
                                }
                                onPositionChanged: (mouse) => {
                                    if (!pressed) return
                                    const pt = tlDockDrag.mapToItem(window.contentItem, mouse.x, mouse.y)
                                    if (pt.y < window.height * 0.42) window.dockDropTarget = "top"
                                    else if (pt.y > window.height * 0.58) window.dockDropTarget = "bottom"
                                    else window.dockDropTarget = ""
                                }
                                onReleased: {
                                    if (window.dockDropTarget === "top") window.timelineOnTop = true
                                    else if (window.dockDropTarget === "bottom") window.timelineOnTop = false
                                    window.dockDragKind = ""
                                    window.dockDropTarget = ""
                                }
                                onCanceled: {
                                    window.dockDragKind = ""
                                    window.dockDropTarget = ""
                                }
                            }
                        }

                        AppButton {
                            visible: !window.timelineFloating
                            implicitWidth: 26
                            implicitHeight: 26
                            iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_popout.svg"
                            iconSize: 13
                            variant: "ghost"
                            tooltipText: "Undock Timeline Window"
                            onClicked: window.timelineFloating = true
                        }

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
                    activeTabIndex: window.activeKeyframeGroup
                    onToggleMaximizeRequested: window.toggleTimelineMaximized()
                    onToggleShortcutsHelpRequested: shortcutsPopup.opened ? shortcutsPopup.close() : shortcutsPopup.open()
                    onTextClipAdded: {
                        window.inspectorVisible = true
                        window.rightTabIndex = 2
                    }
                    onLayerSelected: {
                        if (window.leftTabIndex <= 3)
                            window.leftTabIndex = 5
                    }
                    onInspectLayerRequested: layerInfoDialog.open()
                    onAddMediaRequested: fileDialog.open()
                }
                }
            }
        }
    }
}
