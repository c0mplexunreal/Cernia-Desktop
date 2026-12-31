import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Cernia 1.0
import "../theme"

Rectangle {
    id: root
    property bool expanded: true
    property bool maximized: false
    property bool active: false
    property int activeTabIndex: 0
    property bool snapEnabled: true
    property real totalDurationMs: appController.timelineModel.totalDurationMs
    property real positionMs: appController.timelineModel.positionMs
    property int clipCount: appController.timelineModel.count
    property int selectedClipId: appController.timelineModel.selectedClipId
    property real sequenceFps: appController.sequenceFps
    property string editTool: appController.editTool
    readonly property var layerOrderIds: appController.orderedLayerIds
    readonly property int layerCount: layerOrderIds.length
    readonly property int layerRowH: Theme.layerRowHeight
    readonly property real tracksTotalHeight: Math.max(layerRowH * 4, Math.max(1, layerCount) * layerRowH + 16)
    property int reorderDropRow: -1

    signal toggleMaximizeRequested()
    signal toggleShortcutsHelpRequested()
    signal textClipAdded()
    signal layerSelected()
    signal addMediaRequested()
    signal inspectLayerRequested()

    Menu {
        id: addLayerMenu
        padding: 4
        background: Rectangle {
            implicitWidth: 196
            color: Theme.bgPopover
            radius: Theme.radiusSm
            border.width: 1
            border.color: Theme.borderStrong
        }
        delegate: MenuItem {
            id: addMenuItem
            implicitHeight: 28
            font.family: Theme.fontSans
            font.pixelSize: Theme.fontSizeXs
            contentItem: Text {
                text: addMenuItem.text
                font: addMenuItem.font
                color: addMenuItem.highlighted ? Theme.textPrimary : Theme.textSecondary
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
            }
            background: Rectangle {
                radius: Theme.radiusXs
                color: addMenuItem.highlighted ? Theme.bgSurfaceHover : "transparent"
            }
        }
        MenuItem {
            text: "Import Video / Audio..."
            onTriggered: root.handleAddLayer("import", "")
        }
        MenuItem {
            text: "Text (T)"
            onTriggered: root.handleAddLayer("text", "")
        }
        MenuItem {
            text: "Shape: Rectangle"
            onTriggered: root.handleAddLayer("shape", "rect")
        }
        MenuItem {
            text: "Shape: Rounded Rect"
            onTriggered: root.handleAddLayer("shape", "roundedRect")
        }
        MenuItem {
            text: "Shape: Circle"
            onTriggered: root.handleAddLayer("shape", "ellipse")
        }
        MenuItem {
            text: "Shape: Triangle"
            onTriggered: root.handleAddLayer("shape", "triangle")
        }
        MenuItem {
            text: "Shape: Star"
            onTriggered: root.handleAddLayer("shape", "star")
        }
        MenuItem {
            text: "Add Null Object"
            onTriggered: root.handleAddLayer("null", "")
        }
        MenuItem {
            text: "Add Camera"
            onTriggered: root.handleAddLayer("camera", "")
        }
    }

    property real pixelsPerSecond: 32.0
    property real snapGuideMs: -1
    property real dropGuideMs: -1
    property real razorHoverMs: -1
    readonly property real minPps: 2.0
    readonly property real maxPps: Math.max(1200.0, Math.max(1.0, root.sequenceFps) * 48.0)
    readonly property real framePx: pixelsPerSecond / Math.max(1.0, sequenceFps)
    readonly property int headerHeight: Theme.timelineHeaderHeight
    readonly property int rulerHeight: Theme.timelineRulerHeight
    readonly property int gutterWidth: Theme.layerGutterWidth
    readonly property int zoomBarH: Theme.zoomBarHeight
    readonly property int tileWidth: 64

    readonly property real horizonMs: Math.max(30000, totalDurationMs + 10000)
    readonly property real canvasWidth: Math.max(timelineFlick.width, (horizonMs / 1000.0) * pixelsPerSecond)
    readonly property real filmstripBucketMs: {
        const rawMs = (tileWidth / Math.max(minPps, pixelsPerSecond)) * 1000.0
        const tiers = [100, 250, 500, 1000, 2000, 5000, 10000]
        for (let i = 0; i < tiers.length; ++i) {
            if (rawMs <= tiers[i] * 1.15) return tiers[i]
        }
        return 10000
    }

    color: Theme.bgSurface
    clip: true

    onPixelsPerSecondChanged: {
        rulerCanvas.requestPaint()
        filmstripDebounce.restart()
    }
    onSequenceFpsChanged: {
        rulerCanvas.requestPaint()
        filmstripDebounce.restart()
    }
    onHorizonMsChanged: rulerCanvas.requestPaint()
    onClipCountChanged: filmstripDebounce.restart()
    onExpandedChanged: {
        if (expanded) filmstripDebounce.restart()
    }

    Connections {
        target: appController
        function onSequenceSettingsChanged() {
            root.pixelsPerSecond = root.clampPps(root.pixelsPerSecond)
            rulerCanvas.requestPaint()
            filmstripDebounce.restart()
        }
        function onMediaBinChanged() {
            filmstripDebounce.restart()
        }
    }

    Timer {
        id: filmstripDebounce
        interval: 48
        repeat: false
        onTriggered: root.requestVisibleFilmstrip()
    }

    function clampPps(val) {
        if (!isFinite(val) || val <= 0) return 32.0
        return Math.max(minPps, Math.min(maxPps, val))
    }

    function fitZoom() {
        const spanMs = Math.max(10000, totalDurationMs > 0 ? totalDurationMs + 2000 : 30000)
        const availW = Math.max(120, timelineFlick.width - 16)
        pixelsPerSecond = clampPps(availW / (spanMs / 1000.0))
        timelineFlick.contentX = 0
        rulerCanvas.requestPaint()
        filmstripDebounce.restart()
    }

    function zoomByFactor(factor, anchorLocalX) {
        const oldPps = pixelsPerSecond
        const newPps = clampPps(oldPps * factor)
        if (Math.abs(newPps - oldPps) < 0.001) return
        const anchorMs = ((timelineFlick.contentX + anchorLocalX) / oldPps) * 1000.0
        pixelsPerSecond = newPps
        const nextContentX = (anchorMs / 1000.0) * newPps - anchorLocalX
        const maxScroll = Math.max(0, canvasWidth - timelineFlick.width)
        timelineFlick.contentX = Math.max(0, Math.min(maxScroll, nextContentX))
        rulerCanvas.requestPaint()
        filmstripDebounce.restart()
    }

    function zoomAroundPlayhead(factor) {
        const playheadViewX = (root.positionMs / 1000.0) * root.pixelsPerSecond - timelineFlick.contentX
        if (playheadViewX >= 0 && playheadViewX <= timelineFlick.width) {
            root.zoomByFactor(factor, playheadViewX)
        } else {
            const newPps = clampPps(root.pixelsPerSecond * factor)
            root.pixelsPerSecond = newPps
            const maxScroll = Math.max(0, canvasWidth - timelineFlick.width)
            const centered = (root.positionMs / 1000.0) * newPps - timelineFlick.width * 0.5
            timelineFlick.contentX = Math.max(0, Math.min(maxScroll, centered))
            rulerCanvas.requestPaint()
            filmstripDebounce.restart()
        }
    }

    function snapKeyframeRelMs(clipStartMs, clipDurationMs, desiredRelMs) {
        const clamped = Math.max(0, Math.min(clipDurationMs, desiredRelMs))
        if (!root.snapEnabled) return { snappedMs: clamped, guideMs: -1 }
        const thresholdMs = Math.max(25, Math.round((12.0 / Math.max(root.minPps, root.pixelsPerSecond)) * 1000.0))
        const candidates = [0, clipDurationMs, root.positionMs - clipStartMs]
        const markers = appController.timelineModel.markers
        for (let i = 0; i < markers.length; ++i) {
            candidates.push(markers[i].timeMs - clipStartMs)
        }
        let bestDist = thresholdMs + 1
        let bestMs = clamped
        let guide = -1
        for (let i = 0; i < candidates.length; ++i) {
            const cand = candidates[i]
            if (cand < 0 || cand > clipDurationMs) continue
            const d = Math.abs(clamped - cand)
            if (d <= thresholdMs && d < bestDist) {
                bestDist = d
                bestMs = Math.round(cand)
                guide = clipStartMs + bestMs
            }
        }
        return { snappedMs: bestMs, guideMs: guide }
    }

    function layerAccentColor(isAudio, isNull, isCamera, isText, isShape, sourcePath, maskMode) {
        if (maskMode && maskMode !== "none") return Theme.layerColorMask
        if (isCamera) return Theme.layerColorCamera
        if (isNull) return Theme.layerColorNull
        if (isAudio) return Theme.layerColorAudio
        if (isText) return Theme.layerColorText
        if (isShape) return Theme.layerColorShape
        const path = (sourcePath || "").toLowerCase()
        if (path.endsWith(".png") || path.endsWith(".jpg") || path.endsWith(".jpeg") ||
            path.endsWith(".webp") || path.endsWith(".bmp")) {
            return Theme.layerColorImage
        }
        return Theme.layerColorVideo
    }

    function quantizeSourceMs(sourceMs, sourceDurationMs) {
        const bucket = root.filmstripBucketMs
        const q = Math.floor(Math.max(0, sourceMs) / bucket) * bucket
        if (sourceDurationMs > 0) {
            return Math.min(q, Math.max(0, sourceDurationMs - 33))
        }
        return q
    }

    function requestVisibleFilmstrip() {
        if (!root.expanded || root.clipCount <= 0 || timelineFlick.width <= 0) return
        const reqs = []
        const seen = {}
        const viewLeft = timelineFlick.contentX
        const viewRight = viewLeft + timelineFlick.width
        const tw = root.tileWidth

        for (let i = 0; i < clipRepeater.count; ++i) {
            const item = clipRepeater.itemAt(i)
            if (!item || !item.showFilmstrip || item.srcId <= 0) continue
            const clipLeft = item.baseX
            const clipRight = clipLeft + item.width
            if (clipRight < viewLeft || clipLeft > viewRight) continue

            const visStart = Math.max(0, Math.floor((viewLeft - clipLeft) / tw))
            const visEnd = Math.min(
                Math.max(0, Math.ceil(item.width / tw) - 1),
                Math.ceil((viewRight - clipLeft) / tw))

            for (let t = visStart; t <= visEnd; ++t) {
                const offsetMs = ((t * tw) / Math.max(root.minPps, root.pixelsPerSecond)) * 1000.0
                const rawSrcMs = item.inMs + offsetMs
                const bucketMs = root.quantizeSourceMs(rawSrcMs, item.sourceDurationMs)
                const key = "fs_" + item.srcId + "_" + bucketMs
                if (seen[key]) continue
                seen[key] = true
                reqs.push({
                    key: key,
                    sourcePath: item.sourcePath,
                    sourceMs: bucketMs
                })
                if (reqs.length >= 96) break
            }
            if (reqs.length >= 96) break
        }

        if (reqs.length > 0) {
            appController.requestFilmstripTiles(reqs)
        }
    }

    function snapIfEnabled(rawMs, clipDurationMs, thresholdMs, ignoreClipId) {
        if (!root.snapEnabled) {
            return { snapped: false, snappedMs: rawMs, guideMs: -1 }
        }
        return appController.timelineModel.snapStartMs(rawMs, clipDurationMs, thresholdMs, ignoreClipId)
    }

    function computeDropStartMs(dropX) {
        if (root.clipCount === 0) return 0
        const rawMs = Math.max(0, Math.round((dropX / Math.max(root.minPps, root.pixelsPerSecond)) * 1000.0))
        const thresholdMs = Math.max(40, Math.round((14.0 / Math.max(root.minPps, root.pixelsPerSecond)) * 1000.0))
        const snap = root.snapIfEnabled(rawMs, 0, thresholdMs, -1)
        return snap.snappedMs
    }

    function openClipContext(clipId) {
        appController.setActivePane("timeline")
        appController.setPreviewMode("program")
        if (!appController.timelineModel.isClipSelected(clipId)) {
            appController.timelineModel.setSelectedClipId(clipId)
        }
        clipContextMenu.targetClipId = clipId
        clipContextMenu.popup()
    }

    function handleAddLayer(kind, shapeType) {
        appController.setActivePane("timeline")
        if (kind === "import") {
            root.addMediaRequested()
            return
        }
        let newId = -1
        if (kind === "text") newId = appController.addTextClipAtPlayhead()
        else if (kind === "null") newId = appController.addNullLayerAtPlayhead()
        else if (kind === "camera") newId = appController.addCameraLayerAtPlayhead()
        else newId = appController.addShapeClipAtPlayhead(shapeType)
        if (newId > 0) root.textClipAdded()
    }

    TapHandler {
        onPressedChanged: {
            if (pressed) appController.setActivePane("timeline")
        }
    }

    Rectangle {
        id: headerBar
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: root.headerHeight
        color: Theme.timelineRulerBg

        Rectangle {
            opacity: root.active ? 1.0 : 0.0
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            height: 1
            color: Theme.accent
            Behavior on opacity { NumberAnimation { duration: Theme.animNormal; easing.type: Theme.animEase } }
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: Theme.spaceMd
            anchors.rightMargin: Theme.spaceSm
            spacing: Theme.spaceXs

            Text {
                text: "TIMELINE"
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontSizeXs
                font.weight: Font.DemiBold
                font.letterSpacing: 0.6
                color: root.active ? Theme.accentText : Theme.textMuted
            }

            Text {
                Layout.leftMargin: 2
                text: root.layerCount + (root.layerCount === 1 ? " layer" : " layers")
                font.family: Theme.fontMono
                font.pixelSize: Theme.fontSizeXs
                color: Theme.textDisabled
            }

            Text {
                visible: appController.timelineModel.selectedClipCount > 1
                text: appController.timelineModel.selectedClipCount + " selected"
                font.family: Theme.fontMono
                font.pixelSize: Theme.fontSizeXs
                color: Theme.accentText
            }

            Rectangle {
                Layout.preferredWidth: 1
                Layout.preferredHeight: 18
                Layout.leftMargin: 4
                Layout.rightMargin: 2
                color: Theme.borderSubtle
            }

            Rectangle {
                Layout.preferredHeight: 28
                implicitWidth: headerToolRow.implicitWidth + 4
                radius: Theme.radiusXs
                color: Theme.bgRecessed
                border.width: 1
                border.color: Theme.borderSubtle

                Row {
                    id: headerToolRow
                    anchors.centerIn: parent
                    spacing: 1

                    Repeater {
                        model: [
                            { id: "select", tip: "Select (V)", icon: "qrc:/qt/qml/Cernia/resources/icons/ic_cursor.svg" },
                            { id: "track_select_fwd", tip: "Track Select Forward (A, Shift=single track)", icon: "qrc:/qt/qml/Cernia/resources/icons/ic_track_fwd.svg" },
                            { id: "track_select_bwd", tip: "Track Select Backward (Shift+A)", icon: "qrc:/qt/qml/Cernia/resources/icons/ic_track_bwd.svg" },
                            { id: "ripple_edit", tip: "Ripple Edit (E)", icon: "qrc:/qt/qml/Cernia/resources/icons/ic_ripple.svg" },
                            { id: "rolling_edit", tip: "Rolling Edit (Shift+R)", icon: "qrc:/qt/qml/Cernia/resources/icons/ic_rolling.svg" },
                            { id: "rate_stretch", tip: "Rate Stretch (R)", icon: "qrc:/qt/qml/Cernia/resources/icons/ic_rate_stretch.svg" },
                            { id: "slip", tip: "Slip Tool (Y)", icon: "qrc:/qt/qml/Cernia/resources/icons/ic_slip.svg" },
                            { id: "razor", tip: "Razor Cut (C)", icon: "qrc:/qt/qml/Cernia/resources/icons/ic_razor.svg" },
                            { id: "pen", tip: "Pen Keyframe (P)", icon: "qrc:/qt/qml/Cernia/resources/icons/ic_pen.svg" },
                            { id: "hand", tip: "Hand Pan (H)", icon: "qrc:/qt/qml/Cernia/resources/icons/ic_hand.svg" },
                            { id: "zoom", tip: "Zoom (Z, Alt+Click out)", icon: "qrc:/qt/qml/Cernia/resources/icons/ic_zoom.svg" }
                        ]

                        AppButton {
                            required property var modelData
                            width: 24
                            height: 24
                            leftPadding: 0
                            rightPadding: 0
                            iconSource: modelData.icon
                            iconSize: 13
                            variant: "ghost"
                            activeTone: root.editTool === modelData.id ? "accent" : ""
                            tooltipText: modelData.tip
                            onClicked: appController.setEditTool(modelData.id)
                        }
                    }
                }
            }

            Rectangle {
                Layout.preferredWidth: 1
                Layout.preferredHeight: 18
                Layout.leftMargin: 2
                Layout.rightMargin: 2
                color: Theme.borderSubtle
            }

            AppButton {
                implicitWidth: 30
                implicitHeight: 30
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_split.svg"
                iconSize: 16
                variant: "ghost"
                enabled: root.clipCount > 0
                tooltipText: "Split at Playhead (S / Ctrl+K)"
                onClicked: {
                    appController.setActivePane("timeline")
                    appController.splitAtPlayhead()
                }
            }

            AppButton {
                implicitWidth: 28
                implicitHeight: 28
                leftPadding: 4
                rightPadding: 4
                text: "[|"
                variant: "ghost"
                enabled: root.clipCount > 0
                tooltipText: "Split & Delete Left Half (Q, Shift+Q Ripple)"
                onClicked: appController.splitAndDeleteAtPlayhead(true, false)
            }

            AppButton {
                implicitWidth: 28
                implicitHeight: 28
                leftPadding: 4
                rightPadding: 4
                text: "|]"
                variant: "ghost"
                enabled: root.clipCount > 0
                tooltipText: "Split & Delete Right Half (W, Shift+W Ripple)"
                onClicked: appController.splitAndDeleteAtPlayhead(false, false)
            }

            Rectangle {
                Layout.preferredWidth: 1
                Layout.preferredHeight: 18
                Layout.leftMargin: 2
                Layout.rightMargin: 2
                color: Theme.borderSubtle
            }

            AppButton {
                implicitWidth: 30
                implicitHeight: 30
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_undo.svg"
                iconSize: 16
                variant: "ghost"
                enabled: appController.timelineModel.canUndo
                tooltipText: "Undo (Ctrl+Z)"
                onClicked: appController.undo()
            }

            AppButton {
                implicitWidth: 30
                implicitHeight: 30
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_redo.svg"
                iconSize: 16
                variant: "ghost"
                enabled: appController.timelineModel.canRedo
                tooltipText: "Redo (Ctrl+Shift+Z)"
                onClicked: appController.redo()
            }

            Rectangle {
                Layout.preferredWidth: 1
                Layout.preferredHeight: 18
                Layout.leftMargin: 2
                Layout.rightMargin: 2
                color: Theme.borderSubtle
            }

            AppButton {
                implicitWidth: 30
                implicitHeight: 30
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_magnet.svg"
                iconSize: 16
                variant: "ghost"
                activeTone: root.snapEnabled ? "accent" : ""
                tooltipText: root.snapEnabled ? "Snap Enabled" : "Snap Disabled"
                onClicked: root.snapEnabled = !root.snapEnabled
            }

            AppButton {
                implicitWidth: 30
                implicitHeight: 30
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_bookmark.svg"
                iconSize: 16
                variant: "ghost"
                activeTone: (appController.timelineModel.markers.length >= 0 && appController.timelineModel.hasMarkerNear(root.positionMs, 80)) ? "danger" : ""
                tooltipText: "Toggle Beat Marker (B)"
                onClicked: {
                    appController.setActivePane("timeline")
                    appController.toggleMarkerAtPlayhead()
                }
            }

            AppButton {
                id: addLayerButton
                Layout.leftMargin: 2
                implicitHeight: 28
                leftPadding: Theme.spaceSm
                rightPadding: Theme.spaceSm
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_plus.svg"
                iconSize: 13
                text: "Layer"
                variant: "primary"
                tooltipText: "Add Layer"
                onClicked: addLayerMenu.popup(addLayerButton, 0, addLayerButton.height + 4)
            }

            AppButton {
                visible: appController.timelineModel.selectedClipCount >= 2
                implicitHeight: 26
                leftPadding: 8
                rightPadding: 8
                text: "Group"
                variant: "secondary"
                tooltipText: "Group Selected Layers (Ctrl+G)"
                onClicked: appController.groupSelectedLayers(false)
            }

            AppButton {
                visible: appController.timelineModel.selectedClipCount >= 2
                implicitHeight: 26
                leftPadding: 8
                rightPadding: 8
                text: "Mask Group"
                variant: "secondary"
                activeTone: "accent"
                tooltipText: "Group & Mask Selected Layers (top layer clips group)"
                onClicked: appController.groupSelectedLayers(true)
            }

            AppButton {
                visible: appController.selectedClipGroupId > 0
                implicitHeight: 26
                leftPadding: 8
                rightPadding: 8
                text: "Ungroup"
                variant: "ghost"
                tooltipText: "Ungroup Layers (Ctrl+Shift+G)"
                onClicked: appController.ungroupSelectedLayers()
            }

            Item { Layout.fillWidth: true }

            AppButton {
                implicitHeight: 28
                leftPadding: Theme.spaceSm
                rightPadding: Theme.spaceSm
                text: "Fit"
                variant: "ghost"
                tooltipText: "Fit Timeline (\\)"
                onClicked: root.fitZoom()
            }

            AppButton {
                implicitWidth: 28
                implicitHeight: 28
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_minus.svg"
                iconSize: 13
                variant: "ghost"
                tooltipText: "Zoom Out Timeline"
                onClicked: root.zoomAroundPlayhead(1.0 / 1.35)
            }

            AppButton {
                implicitWidth: 28
                implicitHeight: 28
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_plus.svg"
                iconSize: 13
                variant: "ghost"
                tooltipText: "Zoom In Timeline"
                onClicked: root.zoomAroundPlayhead(1.35)
            }

            Rectangle {
                Layout.preferredWidth: 1
                Layout.preferredHeight: 18
                Layout.leftMargin: 2
                Layout.rightMargin: 2
                color: Theme.borderSubtle
            }

            AppButton {
                implicitWidth: 30
                implicitHeight: 30
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_trash.svg"
                iconSize: 16
                variant: "ghost"
                enabled: root.selectedClipId >= 0
                tooltipText: "Delete Clip (Del / Shift+Del ripple)"
                onClicked: {
                    appController.setActivePane("timeline")
                    appController.removeSelectedClip()
                }
            }

            AppButton {
                implicitWidth: 30
                implicitHeight: 30
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_clear.svg"
                iconSize: 16
                variant: "ghost"
                enabled: root.clipCount > 0
                tooltipText: "Clear Timeline"
                onClicked: {
                    appController.setActivePane("timeline")
                    appController.clearTimeline()
                }
            }

            AppButton {
                implicitWidth: 30
                implicitHeight: 30
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_help.svg"
                iconSize: 16
                variant: "ghost"
                tooltipText: "Keyboard Shortcuts"
                onClicked: root.toggleShortcutsHelpRequested()
            }

            AppButton {
                implicitWidth: 30
                implicitHeight: 30
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_expand.svg"
                iconSize: 16
                variant: "ghost"
                tooltipText: root.maximized ? "Restore Timeline Height" : "Expand Timeline Height"
                onClicked: root.toggleMaximizeRequested()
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

    Menu {
        id: clipContextMenu
        property int targetClipId: -1
        readonly property bool ctxIsAudio: appController.selectedClipIsAudio
        readonly property bool ctxVisible: appController.selectedClipLayerVisible
        readonly property bool ctxMuted: appController.selectedClipLayerMuted
        readonly property bool ctxLocked: appController.selectedClipLayerLocked
        readonly property bool ctxLinked: appController.selectedClipLinked
        readonly property bool ctxVisualLayer: !ctxIsAudio && !appController.selectedClipIsNull && !appController.selectedClipIsCamera
        padding: 4
        background: Rectangle {
            implicitWidth: 196
            color: Theme.bgPopover
            radius: Theme.radiusSm
            border.width: 1
            border.color: Theme.borderStrong
        }
        delegate: MenuItem {
            id: ctxItem
            readonly property bool isDanger: text === "Delete Layer"
            implicitHeight: visible ? 28 : 0
            height: visible ? 28 : 0
            font.family: Theme.fontSans
            font.pixelSize: Theme.fontSizeXs
            contentItem: Text {
                text: ctxItem.text
                font: ctxItem.font
                color: !ctxItem.enabled
                    ? Theme.textDisabled
                    : (ctxItem.isDanger ? Theme.dangerText : (ctxItem.highlighted ? Theme.textPrimary : Theme.textSecondary))
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
            }
            background: Rectangle {
                radius: Theme.radiusXs
                color: ctxItem.highlighted
                    ? (ctxItem.isDanger ? Theme.dangerSoft : Theme.bgSurfaceHover)
                    : "transparent"
            }
        }

        MenuItem {
            text: "Layer / Track Info..."
            onTriggered: {
                appController.timelineModel.setSelectedClipId(clipContextMenu.targetClipId)
                root.inspectLayerRequested()
            }
        }
        MenuSeparator {
            padding: 3
            contentItem: Rectangle { implicitHeight: 1; color: Theme.borderSubtle }
        }
        MenuItem {
            text: "Duplicate Layer"
            onTriggered: {
                appController.timelineModel.setSelectedClipId(clipContextMenu.targetClipId)
                appController.duplicateSelectedClip()
            }
        }
        MenuItem {
            text: "Copy Layer"
            onTriggered: {
                appController.timelineModel.setSelectedClipId(clipContextMenu.targetClipId)
                appController.copySelectedClip()
            }
        }
        MenuItem {
            text: "Paste Layer"
            enabled: appController.timelineModel.hasClipboard
            onTriggered: appController.pasteAtPlayhead()
        }
        MenuItem {
            text: "Split at Playhead (S)"
            onTriggered: appController.splitClipByIdAt(clipContextMenu.targetClipId, appController.positionMs)
        }
        MenuItem {
            text: "Trim Left Half (Q)"
            enabled: !clipContextMenu.ctxLocked
            onTriggered: appController.splitAndDeleteLeft(clipContextMenu.targetClipId, false)
        }
        MenuItem {
            text: "Trim Right Half (W)"
            enabled: !clipContextMenu.ctxLocked
            onTriggered: appController.splitAndDeleteRight(clipContextMenu.targetClipId, false)
        }
        MenuItem {
            text: "Ripple Trim Left (Shift+Q)"
            enabled: !clipContextMenu.ctxLocked
            onTriggered: appController.splitAndDeleteLeft(clipContextMenu.targetClipId, true)
        }
        MenuItem {
            text: "Ripple Trim Right (Shift+W)"
            enabled: !clipContextMenu.ctxLocked
            onTriggered: appController.splitAndDeleteRight(clipContextMenu.targetClipId, true)
        }
        MenuItem {
            text: "Freeze Frame (Shift+F)"
            visible: clipContextMenu.ctxVisualLayer
            height: visible ? 28 : 0
            onTriggered: appController.freezeFrameAtPlayhead(clipContextMenu.targetClipId)
        }
        MenuItem {
            text: "Extract Audio"
            visible: !clipContextMenu.ctxIsAudio && clipContextMenu.ctxVisualLayer && !clipContextMenu.ctxLinked
            height: visible ? 28 : 0
            onTriggered: appController.extractAudioFromClip(clipContextMenu.targetClipId)
        }
        MenuSeparator {
            padding: 3
            contentItem: Rectangle { implicitHeight: 1; color: Theme.borderSubtle }
        }
        MenuItem {
            text: "Copy Effects"
            visible: clipContextMenu.ctxVisualLayer
            height: visible ? 28 : 0
            onTriggered: appController.copySelectedEffects()
        }
        MenuItem {
            text: "Paste Effects"
            visible: clipContextMenu.ctxVisualLayer
            height: visible ? 28 : 0
            enabled: appController.hasCopiedEffects
            onTriggered: appController.pasteEffectsToSelected()
        }
        MenuItem {
            text: "Copy Layer Style"
            visible: clipContextMenu.ctxVisualLayer
            height: visible ? 28 : 0
            onTriggered: appController.copySelectedLayerStyle()
        }
        MenuItem {
            text: "Paste Layer Style"
            visible: clipContextMenu.ctxVisualLayer
            height: visible ? 28 : 0
            enabled: appController.hasCopiedStyle
            onTriggered: appController.pasteLayerStyleToSelected()
        }
        MenuSeparator {
            padding: 3
            contentItem: Rectangle { implicitHeight: 1; color: Theme.borderSubtle }
        }
        MenuItem {
            text: "Group Selected (Ctrl+G)"
            visible: appController.timelineModel.selectedClipCount >= 2
            height: visible ? 28 : 0
            onTriggered: appController.groupSelectedLayers(false)
        }
        MenuItem {
            text: "Group && Mask Selected"
            visible: appController.timelineModel.selectedClipCount >= 2
            height: visible ? 28 : 0
            onTriggered: appController.groupSelectedLayers(true)
        }
        MenuItem {
            text: "Ungroup (Ctrl+Shift+G)"
            visible: appController.selectedClipGroupId > 0
            height: visible ? 28 : 0
            onTriggered: appController.ungroupSelectedLayers()
        }
        MenuSeparator {
            padding: 3
            contentItem: Rectangle { implicitHeight: 1; color: Theme.borderSubtle }
        }
        MenuItem {
            text: "Fill Composition Area"
            visible: !clipContextMenu.ctxIsAudio
            height: visible ? 28 : 0
            onTriggered: appController.fillLayerToCanvas(clipContextMenu.targetClipId, false)
        }
        MenuItem {
            text: "Stretch to Composition Area"
            visible: !clipContextMenu.ctxIsAudio
            height: visible ? 28 : 0
            onTriggered: appController.fillLayerToCanvas(clipContextMenu.targetClipId, true)
        }
        MenuItem {
            text: "Flip Horizontal"
            visible: !clipContextMenu.ctxIsAudio
            height: visible ? 28 : 0
            onTriggered: appController.flipLayer(clipContextMenu.targetClipId, true)
        }
        MenuItem {
            text: "Flip Vertical"
            visible: !clipContextMenu.ctxIsAudio
            height: visible ? 28 : 0
            onTriggered: appController.flipLayer(clipContextMenu.targetClipId, false)
        }
        MenuSeparator {
            padding: 3
            contentItem: Rectangle { implicitHeight: 1; color: Theme.borderSubtle }
        }
        MenuItem {
            text: "Move Up (Bring Forward)"
            onTriggered: appController.moveLayerOrder(clipContextMenu.targetClipId, 1)
        }
        MenuItem {
            text: "Move Down (Send Backward)"
            onTriggered: appController.moveLayerOrder(clipContextMenu.targetClipId, -1)
        }
        MenuItem {
            text: clipContextMenu.ctxVisible ? "Hide Layer" : "Show Layer"
            visible: !clipContextMenu.ctxIsAudio
            height: visible ? 28 : 0
            onTriggered: appController.setLayerVisible(clipContextMenu.targetClipId, !clipContextMenu.ctxVisible)
        }
        MenuItem {
            text: clipContextMenu.ctxMuted ? "Unmute Layer" : "Mute Layer"
            visible: clipContextMenu.ctxIsAudio
            height: visible ? 28 : 0
            onTriggered: appController.setLayerMuted(clipContextMenu.targetClipId, !clipContextMenu.ctxMuted)
        }
        MenuItem {
            text: clipContextMenu.ctxLocked ? "Unlock Layer" : "Lock Layer"
            onTriggered: appController.setLayerLocked(clipContextMenu.targetClipId, !clipContextMenu.ctxLocked)
        }
        MenuItem {
            text: "Link (Ctrl+L)"
            visible: appController.timelineModel.selectedClipCount >= 2 && !clipContextMenu.ctxLinked
            height: visible ? 28 : 0
            onTriggered: appController.linkSelectedClips()
        }
        MenuItem {
            text: "Unlink (Ctrl+L)"
            visible: clipContextMenu.ctxLinked
            height: visible ? 28 : 0
            onTriggered: appController.timelineModel.unlinkClip(clipContextMenu.targetClipId)
        }
        MenuSeparator {
            padding: 3
            contentItem: Rectangle { implicitHeight: 1; color: Theme.borderSubtle }
        }
        MenuItem {
            text: "Delete Layer"
            enabled: !clipContextMenu.ctxLocked
            onTriggered: appController.timelineModel.removeClipById(clipContextMenu.targetClipId)
        }
    }

    Item {
        id: bodyArea
        visible: root.expanded && root.height > (root.headerHeight + root.zoomBarH + 8)
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: headerBar.bottom
        anchors.bottom: zoomBar.top

        Rectangle {
            id: leftGutter
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            width: root.gutterWidth
            color: Theme.bgTopBar

            Rectangle {
                id: rulerCorner
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                height: root.rulerHeight
                color: Theme.timelineRulerBg

                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: 1
                    color: Theme.borderSubtle
                }
            }

            Flickable {
                id: gutterFlick
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: rulerCorner.bottom
                anchors.bottom: parent.bottom
                contentY: timelineFlick.contentY
                contentHeight: root.tracksTotalHeight
                interactive: false
                clip: true

                Item {
                    width: leftGutter.width
                    height: root.tracksTotalHeight

                    Repeater {
                        model: appController.timelineModel

                        Rectangle {
                            id: gutterRow
                            required property int clipId
                            required property int trackIndex
                            required property string sourcePath
                            required property string fileName
                            required property bool isAudio
                            required property bool isText
                            required property bool isShape
                            required property bool isNull
                            required property bool isCamera
                            required property int parentClipId
                            required property string maskMode
                            required property int groupId
                            required property bool groupMask
                            required property int effectCount
                            required property bool layerVisible
                            required property bool layerLocked
                            required property bool layerMuted

                            readonly property int visualRow: Math.max(0, root.layerOrderIds.indexOf(clipId))
                            readonly property color typeAccent: root.layerAccentColor(isAudio, isNull, isCamera, isText, isShape, sourcePath, maskMode)
                            readonly property bool isImageFile: {
                                const p = (sourcePath || "").toLowerCase()
                                return p.endsWith(".png") || p.endsWith(".jpg") || p.endsWith(".jpeg") || p.endsWith(".webp") || p.endsWith(".bmp")
                            }
                            readonly property string trackBadge: isAudio
                                ? ("A" + (trackIndex + 1))
                                : (isCamera ? "CAM"
                                    : (isNull ? "NUL"
                                        : (isText ? "TXT"
                                            : (isShape ? "SHP"
                                                : (isImageFile ? "IMG" : ("V" + (trackIndex + 1)))))))
                            readonly property bool rowDimmed: isAudio ? layerMuted : !layerVisible
                            readonly property bool isSelected: appController.timelineModel.selectedClipIds.indexOf(clipId) >= 0

                            y: visualRow * root.layerRowH
                            width: leftGutter.width
                            height: root.layerRowH
                            color: gutterRow.isSelected
                                ? Theme.bgSurfaceHover
                                : (visualRow % 2 === 1 ? Theme.layerRowAlt : Theme.layerRowBg)

                            MouseArea {
                                anchors.fill: parent
                                acceptedButtons: Qt.LeftButton
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: (mouse) => {
                                    appController.selectTimelineLayer(
                                        gutterRow.clipId,
                                        (mouse.modifiers & Qt.ControlModifier) !== 0,
                                        (mouse.modifiers & Qt.ShiftModifier) !== 0)
                                    root.layerSelected()
                                }
                            }

                            Rectangle {
                                anchors.left: parent.left
                                anchors.top: parent.top
                                anchors.bottom: parent.bottom
                                width: 3
                                color: gutterRow.rowDimmed ? Theme.textDisabled : gutterRow.typeAccent
                            }

                            Rectangle {
                                visible: gutterRow.layerLocked
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.bottom: parent.bottom
                                width: 2
                                color: Theme.warn
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: Theme.spaceSm + 2
                                anchors.rightMargin: 4
                                spacing: 2

                                AppButton {
                                    Layout.preferredWidth: 28
                                    Layout.preferredHeight: 28
                                    iconSize: 15
                                    variant: "ghost"
                                    iconSource: gutterRow.isAudio
                                        ? (gutterRow.layerMuted
                                            ? "qrc:/qt/qml/Cernia/resources/icons/ic_volume_off.svg"
                                            : "qrc:/qt/qml/Cernia/resources/icons/ic_volume.svg")
                                        : (gutterRow.layerVisible
                                            ? "qrc:/qt/qml/Cernia/resources/icons/ic_eye.svg"
                                            : "qrc:/qt/qml/Cernia/resources/icons/ic_eye_off.svg")
                                    activeTone: (gutterRow.isAudio ? gutterRow.layerMuted : !gutterRow.layerVisible) ? "warn" : ""
                                    tooltipText: gutterRow.isAudio
                                        ? (gutterRow.layerMuted ? "Unmute Layer" : "Mute Layer")
                                        : (gutterRow.layerVisible ? "Hide Layer" : "Show Layer")
                                    onClicked: {
                                        if (gutterRow.isAudio) appController.setLayerMuted(gutterRow.clipId, !gutterRow.layerMuted)
                                        else appController.setLayerVisible(gutterRow.clipId, !gutterRow.layerVisible)
                                    }
                                }

                                AppButton {
                                    Layout.preferredWidth: 26
                                    Layout.preferredHeight: 28
                                    iconSource: gutterRow.layerLocked
                                        ? "qrc:/qt/qml/Cernia/resources/icons/ic_lock.svg"
                                        : "qrc:/qt/qml/Cernia/resources/icons/ic_unlock.svg"
                                    iconSize: 14
                                    variant: "ghost"
                                    activeTone: gutterRow.layerLocked ? "warn" : ""
                                    tooltipText: gutterRow.layerLocked ? "Unlock Layer" : "Lock Layer"
                                    onClicked: appController.setLayerLocked(gutterRow.clipId, !gutterRow.layerLocked)
                                }

                                AppButton {
                                    readonly property bool trackSoloed: appController.timelineModel.trackStateVersion >= 0 && (
                                        gutterRow.isAudio
                                            ? appController.timelineModel.isAudioTrackSolo(gutterRow.trackIndex)
                                            : appController.timelineModel.isTrackSolo(gutterRow.trackIndex))
                                    Layout.preferredWidth: 20
                                    Layout.preferredHeight: 22
                                    leftPadding: 0
                                    rightPadding: 0
                                    text: "S"
                                    font.family: Theme.fontMono
                                    font.pixelSize: 10
                                    font.weight: Font.Bold
                                    variant: "ghost"
                                    activeTone: trackSoloed ? "warn" : ""
                                    tooltipText: trackSoloed ? "Disable Track Solo" : "Solo Track"
                                    onClicked: {
                                        if (gutterRow.isAudio) appController.timelineModel.toggleAudioTrackSolo(gutterRow.trackIndex)
                                        else appController.timelineModel.toggleTrackSolo(gutterRow.trackIndex)
                                    }
                                }

                                Image {
                                    Layout.preferredWidth: 12
                                    Layout.preferredHeight: 12
                                    source: gutterRow.isAudio
                                        ? "qrc:/qt/qml/Cernia/resources/icons/ic_volume.svg"
                                        : (gutterRow.isNull
                                            ? "qrc:/qt/qml/Cernia/resources/icons/ic_null.svg"
                                            : (gutterRow.isCamera
                                                ? "qrc:/qt/qml/Cernia/resources/icons/ic_camera.svg"
                                                : (gutterRow.isText
                                                    ? "qrc:/qt/qml/Cernia/resources/icons/ic_text.svg"
                                                    : (gutterRow.isShape
                                                        ? "qrc:/qt/qml/Cernia/resources/icons/ic_shape.svg"
                                                        : "qrc:/qt/qml/Cernia/resources/icons/ic_video.svg"))))
                                    sourceSize.width: 24
                                    sourceSize.height: 24
                                    opacity: gutterRow.rowDimmed ? 0.45 : 1.0
                                }

                                Rectangle {
                                    visible: gutterRow.parentClipId >= 0
                                    Layout.preferredWidth: 16
                                    Layout.preferredHeight: 16
                                    radius: 3
                                    color: Theme.accentSoft
                                    border.width: 1
                                    border.color: Theme.borderSubtle

                                    Text {
                                        anchors.centerIn: parent
                                        text: "P"
                                        font.family: Theme.fontMono
                                        font.pixelSize: 9
                                        font.weight: Font.Bold
                                        color: Theme.accentText
                                    }
                                }

                                Rectangle {
                                    visible: gutterRow.groupId > 0
                                    Layout.preferredWidth: gutterRow.groupMask ? 24 : 20
                                    Layout.preferredHeight: 16
                                    Layout.rightMargin: 2
                                    radius: 3
                                    color: Theme.okSoft
                                    border.width: 1
                                    border.color: Theme.okBorder

                                    Text {
                                        anchors.centerIn: parent
                                        text: gutterRow.groupMask ? "GM" : ("G" + gutterRow.groupId)
                                        font.family: Theme.fontMono
                                        font.pixelSize: 9
                                        font.weight: Font.Bold
                                        color: Theme.okText
                                    }
                                }

                                Rectangle {
                                    visible: gutterRow.maskMode !== "none"
                                    Layout.preferredWidth: 16
                                    Layout.preferredHeight: 16
                                    Layout.rightMargin: 3
                                    radius: 3
                                    color: Theme.warnSoft
                                    border.width: 1
                                    border.color: Theme.warnBorder

                                    Text {
                                        anchors.centerIn: parent
                                        text: "M"
                                        font.family: Theme.fontMono
                                        font.pixelSize: 9
                                        font.weight: Font.Bold
                                        color: Theme.warnText
                                    }
                                }

                                Rectangle {
                                    Layout.preferredWidth: trackBadgeLabel.implicitWidth + 6
                                    Layout.preferredHeight: 15
                                    radius: 3
                                    color: Theme.bgRecessed
                                    border.width: 1
                                    border.color: gutterRow.rowDimmed ? Theme.borderSubtle : gutterRow.typeAccent

                                    Text {
                                        id: trackBadgeLabel
                                        anchors.centerIn: parent
                                        text: gutterRow.trackBadge
                                        font.family: Theme.fontMono
                                        font.pixelSize: 8
                                        font.weight: Font.Bold
                                        color: gutterRow.rowDimmed ? Theme.textDisabled : gutterRow.typeAccent
                                    }
                                }

                                Rectangle {
                                    visible: gutterRow.effectCount > 0
                                    Layout.preferredWidth: fxBadgeLabel.implicitWidth + 6
                                    Layout.preferredHeight: 15
                                    radius: 3
                                    color: Theme.accentSoft
                                    border.width: 1
                                    border.color: Theme.borderSubtle

                                    Text {
                                        id: fxBadgeLabel
                                        anchors.centerIn: parent
                                        text: "FX" + gutterRow.effectCount
                                        font.family: Theme.fontMono
                                        font.pixelSize: 8
                                        font.weight: Font.Bold
                                        color: Theme.accentText
                                    }
                                }

                                Text {
                                    Layout.fillWidth: true
                                    text: gutterRow.fileName
                                    maximumLineCount: 1
                                    elide: Text.ElideMiddle
                                    font.family: Theme.fontSans
                                    font.pixelSize: 12
                                    font.weight: Font.Medium
                                    color: gutterRow.rowDimmed
                                        ? Theme.textDisabled
                                        : (gutterRow.isSelected ? Theme.textPrimary : Theme.textSecondary)
                                }

                                AppButton {
                                    Layout.preferredWidth: 28
                                    Layout.preferredHeight: 28
                                    iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_more.svg"
                                    iconSize: 15
                                    variant: "ghost"
                                    tooltipText: "Layer Menu"
                                    onClicked: root.openClipContext(gutterRow.clipId)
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
                    }
                }
            }

            Rectangle {
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                width: 1
                color: Theme.borderSubtle
            }
        }

        Rectangle {
            id: rulerViewport
            anchors.left: leftGutter.right
            anchors.right: parent.right
            anchors.top: parent.top
            height: root.rulerHeight
            color: Theme.timelineRulerBg
            clip: true

            Canvas {
                id: rulerCanvas
                anchors.fill: parent
                onWidthChanged: requestPaint()
                onHeightChanged: requestPaint()

                onPaint: {
                    const ctx = getContext("2d")
                    ctx.clearRect(0, 0, width, height)

                    const pps = Math.max(root.minPps, root.pixelsPerSecond)
                    const fps = Math.max(1, Math.round(root.sequenceFps))
                    const scrollX = timelineFlick.contentX
                    const startSec = Math.max(0, Math.floor(scrollX / pps) - 1)
                    const endSec = Math.ceil((scrollX + width) / pps) + 1
                    const framePx = pps / fps
                    const showHours = root.horizonMs >= 3600000
                    const showFrameInLabel = framePx >= 6

                    const candidates = [0.1, 0.2, 0.5, 1, 2, 5, 10, 15, 30, 60, 120, 300]
                    let stepSec = 300
                    for (let i = 0; i < candidates.length; ++i) {
                        const minPx = candidates[i] < 1 ? 82 : (showHours ? 78 : 66)
                        if (candidates[i] * pps >= minPx) {
                            stepSec = candidates[i]
                            break
                        }
                    }

                    ctx.font = "10px 'Cascadia Mono', Consolas, monospace"
                    ctx.textBaseline = "top"

                    if (framePx >= 6) {
                        for (let s = startSec; s <= endSec; ++s) {
                            for (let f = 1; f < fps; ++f) {
                                const x = Math.round((s + f / fps) * pps - scrollX)
                                if (x < -20 || x > width + 20) continue
                                const isFive = (f % 5 === 0)
                                const tickH = isFive ? 9 : (f % 2 === 0 ? 6 : 4)
                                ctx.fillStyle = isFive ? Theme.rulerTickMedium : Theme.rulerTickMinor
                                ctx.fillRect(x, height - tickH, 1, tickH)
                                if (framePx >= 28) {
                                    ctx.fillStyle = Theme.rulerLabelMinor
                                    const fTxt = ":" + (f < 10 ? "0" + f : f)
                                    ctx.fillText(fTxt, x + 2, height - 15)
                                }
                            }
                        }
                    } else {
                        let frameStep = 0
                        if (framePx * 2 >= 5) frameStep = 2
                        else if (framePx * 5 >= 5) frameStep = 5
                        else if (framePx * 10 >= 5) frameStep = 10
                        if (frameStep > 0) {
                            ctx.fillStyle = Theme.rulerTickMinor
                            for (let s = startSec; s <= endSec; ++s) {
                                for (let f = frameStep; f < fps; f += frameStep) {
                                    const x = Math.round((s + f / fps) * pps - scrollX)
                                    if (x >= 0 && x <= width) {
                                        ctx.fillRect(x, height - 5, 1, 5)
                                    }
                                }
                            }
                        }
                    }

                    if (pps >= 14) {
                        ctx.fillStyle = Theme.rulerTickMedium
                        for (let s = startSec; s <= endSec; ++s) {
                            const x = Math.round(s * pps - scrollX)
                            if (x >= 0 && x <= width) {
                                ctx.fillRect(x, height - 9, 1, 9)
                            }
                        }
                    }

                    const firstMajor = Math.floor(startSec / stepSec) * stepSec
                    for (let s = Math.max(0, firstMajor); s <= endSec + stepSec; s += stepSec) {
                        const ms = Math.round(s * 1000)
                        const x = Math.round(s * pps - scrollX)
                        if (x < -80 || x > width + 80) continue
                        ctx.fillStyle = Theme.rulerTickMajor
                        ctx.fillRect(x, height - 13, 1, 13)
                        ctx.fillStyle = Theme.rulerLabelMajor
                        ctx.fillText(appController.formatRulerTimecode(ms, showHours, showFrameInLabel), x + 4, 2)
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

            MouseArea {
                id: rulerMouse
                anchors.fill: parent
                hoverEnabled: true
                preventStealing: true
                cursorShape: root.clipCount > 0 ? Qt.SizeHorCursor : Qt.ArrowCursor

                function scrubAt(viewX) {
                    if (root.clipCount === 0 || root.totalDurationMs <= 0) return
                    appController.setActivePane("timeline")
                    appController.setPreviewMode("program")
                    appController.clearSelectedKeyframe()
                    const timelineX = timelineFlick.contentX + viewX
                    const rawMs = Math.max(0, Math.min(root.totalDurationMs, (timelineX / root.pixelsPerSecond) * 1000.0))
                    const thresholdMs = Math.max(25, Math.round((10.0 / Math.max(root.minPps, root.pixelsPerSecond)) * 1000.0))
                    const snap = root.snapIfEnabled(Math.round(rawMs), 0, thresholdMs, -1)
                    root.snapGuideMs = snap.snapped ? snap.guideMs : -1
                    appController.seekToMs(Math.max(0, Math.min(root.totalDurationMs, snap.snappedMs)))
                }

                onPressed: (mouse) => scrubAt(mouse.x)
                onPositionChanged: (mouse) => {
                    if (pressed) scrubAt(mouse.x)
                }
                onReleased: root.snapGuideMs = -1
                onCanceled: root.snapGuideMs = -1

                ToolTip.visible: pressed && root.clipCount > 0
                ToolTip.text: appController.formatTimecode(root.positionMs)
            }

            Repeater {
                model: appController.timelineModel.markers

                Item {
                    id: rulerMarker
                    required property var modelData
                    readonly property int markerId: modelData.id
                    readonly property real markerMs: modelData.timeMs
                    visible: x + width >= 0 && x <= rulerViewport.width
                    x: (markerMs / 1000.0) * root.pixelsPerSecond - timelineFlick.contentX
                    y: root.rulerHeight - 10
                    width: 8
                    height: 10
                    z: 6

                    Rectangle {
                        anchors.fill: parent
                        radius: 1
                        color: rulerMarker.modelData.color && rulerMarker.modelData.color.length > 0
                            ? rulerMarker.modelData.color
                            : "#ef4444"
                        border.width: 1
                        border.color: "#b91c1c"
                    }

                    MouseArea {
                        anchors.fill: parent
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: (mouse) => {
                            if (mouse.button === Qt.RightButton) {
                                appController.removeMarkerById(rulerMarker.markerId)
                            } else {
                                appController.seekToMs(Math.round(rulerMarker.markerMs))
                            }
                        }
                        ToolTip.visible: containsMouse
                        ToolTip.text: rulerMarker.modelData.label && rulerMarker.modelData.label.length > 0
                            ? rulerMarker.modelData.label
                            : ("Beat Marker " + appController.formatTimecode(rulerMarker.markerMs))
                    }
                }
            }
        }

        Flickable {
            id: timelineFlick
            anchors.left: leftGutter.right
            anchors.right: parent.right
            anchors.top: rulerViewport.bottom
            anchors.bottom: parent.bottom
            contentWidth: root.canvasWidth
            contentHeight: root.tracksTotalHeight
            boundsBehavior: Flickable.StopAtBounds
            interactive: false
            clip: true

            onContentXChanged: {
                rulerCanvas.requestPaint()
                filmstripDebounce.restart()
            }
            onWidthChanged: filmstripDebounce.restart()
            onHeightChanged: {
                const maxY = Math.max(0, contentHeight - Math.max(0, height))
                if (contentY > maxY) contentY = maxY
                if (height > 0) {
                    rulerCanvas.requestPaint()
                    filmstripDebounce.restart()
                }
            }

            ScrollBar.vertical: ScrollBar {
                id: vScroll
                policy: timelineFlick.contentHeight > timelineFlick.height ? ScrollBar.AlwaysOn : ScrollBar.AsNeeded
                width: 8
                contentItem: Rectangle {
                    radius: 4
                    color: parent.pressed || parent.hovered ? Theme.scrollThumbHover : Theme.scrollThumb
                }
                background: Rectangle { color: Theme.timelineRulerBg }
            }

            WheelHandler {
                id: wheelHandler
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                onWheel: (event) => {
                    const dy = event.angleDelta.y
                    const dx = event.angleDelta.x
                    if ((event.modifiers & Qt.ControlModifier) || (event.modifiers & Qt.AltModifier)) {
                        const localX = Math.max(0, Math.min(timelineFlick.width, event.x - timelineFlick.contentX))
                        const steps = dy / 120.0
                        root.zoomByFactor(Math.pow(1.18, steps), localX)
                        event.accepted = true
                    } else if ((event.modifiers & Qt.ShiftModifier) || Math.abs(dx) > Math.abs(dy)) {
                        const delta = Math.abs(dx) > 0 ? -dx : -dy
                        const maxScroll = Math.max(0, timelineFlick.contentWidth - timelineFlick.width)
                        timelineFlick.contentX = Math.max(0, Math.min(maxScroll, timelineFlick.contentX + delta * 0.6))
                        event.accepted = true
                    } else {
                        const maxY = Math.max(0, timelineFlick.contentHeight - timelineFlick.height)
                        timelineFlick.contentY = Math.max(0, Math.min(maxY, timelineFlick.contentY - dy * 0.45))
                        event.accepted = true
                    }
                }
            }

            Item {
                id: lanesArea
                width: root.canvasWidth
                height: root.tracksTotalHeight

                Repeater {
                    model: Math.max(4, root.layerCount)

                    Rectangle {
                        required property int index
                        y: index * root.layerRowH
                        width: lanesArea.width
                        height: root.layerRowH
                        color: index % 2 === 1 ? Theme.trackLaneAlt : Theme.bgSurface

                        Rectangle {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.bottom: parent.bottom
                            height: 1
                            color: Theme.borderSubtle
                        }
                    }
                }

                MouseArea {
                    id: lanesMarqueeArea
                    anchors.fill: parent
                    z: 0
                    hoverEnabled: root.editTool === "razor" || root.editTool === "hand" || root.editTool === "zoom"
                    cursorShape: root.editTool === "razor"
                        ? Qt.SplitHCursor
                        : (root.editTool === "hand"
                            ? (pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor)
                            : (root.editTool === "zoom" ? Qt.CrossCursor : Qt.ArrowCursor))
                    property real startX: 0
                    property real startY: 0
                    property real curX: 0
                    property real curY: 0
                    property real origScrollX: 0
                    property real origScrollY: 0
                    property bool isMarquee: false
                    property var baseSelection: []

                    function updateMarqueeSelection() {
                        const x0 = Math.min(startX, curX)
                        const x1 = Math.max(startX, curX)
                        const y0 = Math.min(startY, curY)
                        const y1 = Math.max(startY, curY)
                        const hitIds = []
                        for (let k = 0; k < baseSelection.length; ++k) hitIds.push(baseSelection[k])
                        for (let i = 0; i < clipRepeater.count; ++i) {
                            const item = clipRepeater.itemAt(i)
                            if (!item) continue
                            const ix0 = item.x
                            const ix1 = item.x + item.width
                            const iy0 = item.y
                            const iy1 = item.y + item.height
                            if (ix1 >= x0 && ix0 <= x1 && iy1 >= y0 && iy0 <= y1) {
                                if (hitIds.indexOf(item.clipId) < 0) hitIds.push(item.clipId)
                            }
                        }
                        appController.timelineModel.selectClipsByIds(hitIds)
                    }

                    onPressed: (mouse) => {
                        appController.setActivePane("timeline")
                        if (root.editTool === "zoom") {
                            const zoomOut = (mouse.modifiers & Qt.AltModifier) !== 0
                            root.zoomByFactor(zoomOut ? (1.0 / 1.4) : 1.4, Math.max(0, mouse.x - timelineFlick.contentX))
                            return
                        }
                        startX = mouse.x
                        startY = mouse.y
                        curX = mouse.x
                        curY = mouse.y
                        origScrollX = timelineFlick.contentX
                        origScrollY = timelineFlick.contentY
                        isMarquee = false
                        const addMod = (mouse.modifiers & (Qt.ControlModifier | Qt.ShiftModifier)) !== 0
                        baseSelection = addMod ? appController.timelineModel.selectedClipIds.slice() : []
                    }

                    onPositionChanged: (mouse) => {
                        if (root.editTool === "razor") {
                            root.razorHoverMs = root.xToMs(mouse.x)
                            return
                        }
                        if (!pressed) return
                        if (root.editTool === "hand") {
                            const maxSX = Math.max(0, timelineFlick.contentWidth - timelineFlick.width)
                            const maxSY = Math.max(0, timelineFlick.contentHeight - timelineFlick.height)
                            timelineFlick.contentX = Math.max(0, Math.min(maxSX, origScrollX - (mouse.x - startX)))
                            timelineFlick.contentY = Math.max(0, Math.min(maxSY, origScrollY - (mouse.y - startY)))
                            return
                        }
                        curX = mouse.x
                        curY = mouse.y
                        if (!isMarquee && Math.hypot(curX - startX, curY - startY) >= 5) {
                            isMarquee = true
                        }
                        if (isMarquee) {
                            updateMarqueeSelection()
                        }
                    }

                    onExited: {
                        if (root.editTool === "razor") root.razorHoverMs = -1
                    }

                    onReleased: (mouse) => {
                        if (isMarquee) {
                            isMarquee = false
                            if (appController.timelineModel.selectedClipCount > 0) root.layerSelected()
                            return
                        }
                        if (root.editTool === "select") {
                            const addMod = (mouse.modifiers & (Qt.ControlModifier | Qt.ShiftModifier)) !== 0
                            if (!addMod) appController.timelineModel.setSelectedClipId(-1)
                            appController.seekToMs(root.xToMs(mouse.x))
                        }
                    }

                    onCanceled: isMarquee = false
                }

                Rectangle {
                    id: timelineMarqueeBox
                    visible: lanesMarqueeArea.isMarquee
                    x: Math.min(lanesMarqueeArea.startX, lanesMarqueeArea.curX)
                    y: Math.min(lanesMarqueeArea.startY, lanesMarqueeArea.curY)
                    width: Math.abs(lanesMarqueeArea.curX - lanesMarqueeArea.startX)
                    height: Math.abs(lanesMarqueeArea.curY - lanesMarqueeArea.startY)
                    color: Theme.accentSoft
                    border.width: 1
                    border.color: Theme.accent
                    radius: 2
                    z: 28
                }

                Repeater {
                    id: clipRepeater
                    model: appController.timelineModel

                    Rectangle {
                        id: clipBlock
                        required property int clipId
                        required property int trackIndex
                        required property string sourcePath
                        required property string fileName
                        required property double startMs
                        required property double inMs
                        required property double durationMs
                        required property double sourceDurationMs
                        required property bool missing
                        required property bool isAudio
                        required property bool isText
                        required property bool isShape
                        required property bool isNull
                        required property bool isCamera
                        required property string shapeType
                        required property int layerOrder
                        required property bool layerVisible
                        required property bool layerLocked
                        required property bool layerMuted
                        required property string textContent
                        required property int linkGroupId
                        required property double volume
                        required property double fadeInMs
                        required property double fadeOutMs
                        required property var keyframeTimes
                        required property var keyframeEntries
                        required property string maskMode

                        readonly property bool isImageMedia: {
                            const p = (sourcePath || "").toLowerCase()
                            return p.endsWith(".png") || p.endsWith(".jpg") || p.endsWith(".jpeg") || p.endsWith(".webp") || p.endsWith(".bmp")
                        }
                        readonly property bool hasVolumeControl: !isText && !isShape && !isNull && !isCamera && !isImageMedia && !missing && width >= 36
                        readonly property bool isSelected: appController.timelineModel.selectedClipIds.indexOf(clipId) >= 0
                        readonly property color tAccent: missing
                            ? Theme.warn
                            : root.layerAccentColor(isAudio, isNull, isCamera, isText, isShape, sourcePath, maskMode)
                        readonly property int srcId: appController.sourceIdForPath(sourcePath)
                        readonly property bool showFilmstrip: !isAudio && !isText && !isShape && !isNull && !isCamera && !missing && width >= 28 && srcId > 0
                        readonly property bool isLinkedToSelected: {
                            const _sel = root.selectedClipId
                            return linkGroupId > 0 && linkGroupId === appController.timelineModel.selectedLinkGroupId()
                        }

                        property bool isDragging: false
                        property real dragOffsetX: 0
                        property real dragY: 0
                        property bool trimmingLeft: false
                        property bool trimmingRight: false

                        readonly property real baseX: (startMs / 1000.0) * root.pixelsPerSecond
                        readonly property int visualRow: Math.max(0, root.layerOrderIds.indexOf(clipId))
                        readonly property real baseY: visualRow * root.layerRowH + 3

                        readonly property int visFirstTile: {
                            const viewLeft = timelineFlick.contentX
                            return Math.max(0, Math.floor((viewLeft - baseX) / root.tileWidth))
                        }
                        readonly property int visTileCount: {
                            if (!showFilmstrip) return 0
                            const viewRight = timelineFlick.contentX + timelineFlick.width
                            const totalTiles = Math.max(1, Math.ceil(width / root.tileWidth))
                            const visLast = Math.min(totalTiles - 1, Math.ceil((viewRight - baseX) / root.tileWidth))
                            return Math.max(0, visLast - visFirstTile + 1)
                        }

                        x: isDragging ? Math.max(0, baseX + dragOffsetX) : baseX
                        y: isDragging ? dragY : baseY
                        width: Math.max(20, (durationMs / 1000.0) * root.pixelsPerSecond - 1)
                        height: root.layerRowH - 6
                        opacity: (isAudio ? !layerMuted : layerVisible) ? 1.0 : 0.36
                        z: isDragging || trimmingLeft || trimmingRight ? 20 : (isSelected ? 5 : 1)
                        radius: Theme.radiusXs
                        color: clipBlock.missing
                            ? Theme.warnSoft
                            : (isShape
                                ? ((clipMouse.containsMouse || isSelected) ? Theme.shapeClipBgHover : Theme.shapeClipBg)
                                : (isText
                                    ? ((clipMouse.containsMouse || isSelected) ? Theme.textClipBgHover : Theme.textClipBg)
                                    : (isAudio
                                        ? ((clipMouse.containsMouse || isSelected) ? Theme.audioClipBgHover : Theme.audioClipBg)
                                        : Theme.trackClipBg(trackIndex, clipMouse.containsMouse || isSelected))))
                        border.width: clipBlock.missing ? 1.5 : (isSelected ? 2 : 1)
                        border.color: clipBlock.missing
                            ? Theme.warnBorder
                            : (isSelected
                                ? Theme.accent
                                : (layerLocked
                                    ? Theme.warnBorder
                                    : (isLinkedToSelected ? Theme.accentBorder : Theme.borderStrong)))
                        clip: true
                        Behavior on opacity { NumberAnimation { duration: Theme.animNormal; easing.type: Theme.animEase } }
                        Behavior on color { enabled: !clipBlock.isDragging; ColorAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }
                        Behavior on border.color { enabled: !clipBlock.isDragging; ColorAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }

                        Item {
                            id: filmstripArea
                            visible: clipBlock.showFilmstrip
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: clipHeader.bottom
                            anchors.bottom: parent.bottom
                            anchors.leftMargin: 3
                            anchors.rightMargin: 1
                            anchors.bottomMargin: 1
                            clip: true

                            Repeater {
                                model: clipBlock.visTileCount

                                Image {
                                    required property int index
                                    readonly property int tileIdx: clipBlock.visFirstTile + index
                                    readonly property real tileOffsetMs: ((tileIdx * root.tileWidth) / Math.max(root.minPps, root.pixelsPerSecond)) * 1000.0
                                    readonly property real bucketMs: root.quantizeSourceMs(clipBlock.inMs + tileOffsetMs, clipBlock.sourceDurationMs)
                                    readonly property string tileKey: "fs_" + clipBlock.srcId + "_" + bucketMs
                                    readonly property string tileUrl: {
                                        const _rev = appController.filmstripRevision
                                        return appController.filmstripUrlForKey(tileKey)
                                    }

                                    x: tileIdx * root.tileWidth - 3
                                    y: 0
                                    width: root.tileWidth
                                    height: filmstripArea.height
                                    source: tileUrl
                                    fillMode: Image.PreserveAspectCrop
                                    asynchronous: true
                                    cache: true
                                    opacity: tileUrl.length > 0 ? 0.88 : 0.0
                                }
                            }
                        }

                        Item {
                            id: waveViewportBox
                            visible: clipBlock.isAudio && !clipBlock.missing && clipBlock.srcId > 0 && clipBlock.width >= 16
                            readonly property real visLeft: Math.max(0, timelineFlick.contentX - clipBlock.baseX)
                            readonly property real visRight: Math.min(clipBlock.width, timelineFlick.contentX + timelineFlick.width - clipBlock.baseX)
                            readonly property real visW: Math.max(0, visRight - visLeft)
                            readonly property real visStartFrac: clipBlock.width > 0 ? (visLeft / clipBlock.width) : 0
                            readonly property real visSpanFrac: clipBlock.width > 0 ? (visW / clipBlock.width) : 0
                            readonly property real visInMs: clipBlock.inMs + clipBlock.durationMs * visStartFrac
                            readonly property real visDurMs: clipBlock.durationMs * visSpanFrac
                            readonly property int barCount: Math.min(600, Math.max(8, Math.floor(visW / 2)))

                            x: visLeft + 2
                            y: 16
                            width: Math.max(0, visW - 4)
                            height: Math.max(0, clipBlock.height - 18)
                            clip: true

                            WaveformItem {
                                anchors.fill: parent
                                visible: parent.visW > 4 && parent.visDurMs > 1
                                bars: {
                                    const _rev = appController.waveformRevision
                                    return visible
                                        ? appController.waveformBars(clipBlock.srcId, parent.visInMs, parent.visDurMs, parent.barCount)
                                        : []
                                }
                                volume: clipBlock.volume
                                muted: clipBlock.layerMuted
                                barColor: Theme.audioWaveColor
                                mutedBarColor: Theme.audioWaveMuted
                                centerLineColor: Theme.audioWaveCenterLine
                                volumeEnvelope: {
                                    const _kfs = clipBlock.keyframeTimes
                                    const _vol = clipBlock.volume
                                    return visible && _kfs && _kfs.length > 0
                                        ? appController.clipVolumeEnvelope(
                                              clipBlock.clipId,
                                              clipBlock.durationMs * parent.visStartFrac,
                                              parent.visDurMs,
                                              36)
                                        : []
                                }
                            }
                        }

                        Rectangle {
                            id: clipHeader
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.leftMargin: 3
                            height: clipBlock.isAudio ? 16 : 18
                            color: Theme.clipHeaderOverlay

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 5
                                anchors.rightMargin: 5
                                spacing: 4

                                Image {
                                    visible: clipBlock.missing
                                    width: 11
                                    height: 11
                                    source: "qrc:/qt/qml/Cernia/resources/icons/ic_alert.svg"
                                    sourceSize.width: 22
                                    sourceSize.height: 22
                                }

                                Image {
                                    Layout.preferredWidth: 10
                                    Layout.preferredHeight: 10
                                    source: clipBlock.isAudio
                                        ? "qrc:/qt/qml/Cernia/resources/icons/ic_volume.svg"
                                        : (clipBlock.isNull
                                            ? "qrc:/qt/qml/Cernia/resources/icons/ic_null.svg"
                                            : (clipBlock.isCamera
                                                ? "qrc:/qt/qml/Cernia/resources/icons/ic_camera.svg"
                                                : (clipBlock.isText
                                                    ? "qrc:/qt/qml/Cernia/resources/icons/ic_text.svg"
                                                    : (clipBlock.isShape
                                                        ? "qrc:/qt/qml/Cernia/resources/icons/ic_shape.svg"
                                                        : "qrc:/qt/qml/Cernia/resources/icons/ic_video.svg"))))
                                    sourceSize.width: 20
                                    sourceSize.height: 20
                                }

                                Image {
                                    visible: clipBlock.layerLocked
                                    Layout.preferredWidth: 10
                                    Layout.preferredHeight: 10
                                    source: "qrc:/qt/qml/Cernia/resources/icons/ic_lock.svg"
                                    sourceSize.width: 20
                                    sourceSize.height: 20
                                }

                                Text {
                                    Layout.fillWidth: true
                                    text: clipBlock.missing ? ("Missing: " + clipBlock.fileName) : clipBlock.fileName
                                    elide: Text.ElideMiddle
                                    font.family: Theme.fontSans
                                    font.pixelSize: 10
                                    font.weight: Font.Medium
                                    color: clipBlock.missing ? Theme.warnText : Theme.textPrimary
                                }

                                Text {
                                    visible: clipBlock.isAudio && clipBlock.linkGroupId > 0 && clipBlock.width >= 54
                                    text: "[L]"
                                    font.family: Theme.fontMono
                                    font.pixelSize: 9
                                    color: Theme.accentText
                                }

                                Text {
                                    visible: clipBlock.hasVolumeControl && Math.abs(clipBlock.volume - 1.0) > 0.005 && clipBlock.width >= 82
                                    text: Math.round(clipBlock.volume * 100) + "%"
                                    font.family: Theme.fontMono
                                    font.pixelSize: 9
                                    color: clipBlock.volume > 1.01 ? Theme.warnText : Theme.textSecondary
                                }

                                Text {
                                    visible: !clipBlock.isAudio && clipBlock.width >= 110
                                    text: appController.formatTimecode(clipBlock.durationMs)
                                    font.family: Theme.fontMono
                                    font.pixelSize: 9
                                    color: Theme.textSecondary
                                }
                            }
                        }

                        Text {
                            visible: clipBlock.isText && clipBlock.width >= 36
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: clipHeader.bottom
                            anchors.bottom: parent.bottom
                            anchors.leftMargin: 5
                            anchors.rightMargin: 5
                            text: clipBlock.textContent.replace(/\n/g, " ")
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                            elide: Text.ElideRight
                            font.family: Theme.fontSans
                            font.pixelSize: 11
                            color: Theme.textSecondary
                        }

                        Rectangle {
                            anchors.left: parent.left
                            anchors.top: parent.top
                            anchors.bottom: parent.bottom
                            width: 3
                            color: clipBlock.tAccent
                            z: 3
                        }

                        Rectangle {
                            id: volumeGainArea
                            visible: clipBlock.hasVolumeControl && !clipBlock.layerLocked && root.editTool === "select"
                            readonly property real topY: (clipBlock.isAudio ? 16 : 18) + 2
                            readonly property real botY: clipBlock.height - 4
                            readonly property real spanY: Math.max(8, botY - topY)
                            readonly property real lineY: botY - (Math.max(0, Math.min(2.0, clipBlock.volume)) / 2.0) * spanY
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.leftMargin: 8
                            anchors.rightMargin: 8
                            y: Math.max(topY - 4, Math.min(botY - 4, lineY - 4))
                            height: 9
                            color: "transparent"
                            z: 7

                            Rectangle {
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                height: volDrag.containsMouse || volDrag.pressed ? 2 : 1
                                radius: 1
                                color: volDrag.containsMouse || volDrag.pressed
                                    ? (clipBlock.volume > 1.01 ? Theme.warn : Theme.accentText)
                                    : (Math.abs(clipBlock.volume - 1.0) > 0.01 ? Theme.accentBorder : "#66e4e4e7")
                                opacity: volDrag.containsMouse || volDrag.pressed || Math.abs(clipBlock.volume - 1.0) > 0.01 ? 0.95 : 0.45
                            }

                            MouseArea {
                                id: volDrag
                                anchors.fill: parent
                                hoverEnabled: true
                                preventStealing: true
                                cursorShape: Qt.SizeVerCursor
                                onPressed: (mouse) => {
                                    appController.setActivePane("timeline")
                                    appController.timelineModel.setSelectedClipId(clipBlock.clipId)
                                    appController.timelineModel.beginUndoGroup()
                                    mouse.accepted = true
                                }
                                onPositionChanged: (mouse) => {
                                    if (!pressed) return
                                    const ptY = volDrag.mapToItem(clipBlock, 0, mouse.y).y
                                    const norm = Math.max(0.0, Math.min(1.0, (volumeGainArea.botY - ptY) / volumeGainArea.spanY))
                                    let nextVol = norm * 2.0
                                    if (Math.abs(nextVol - 1.0) <= 0.04) nextVol = 1.0
                                    appController.setClipVolumeById(clipBlock.clipId, nextVol, false)
                                }
                                onDoubleClicked: appController.setClipVolumeById(clipBlock.clipId, 1.0, true)
                                onReleased: appController.timelineModel.endUndoGroup()
                                onCanceled: appController.timelineModel.endUndoGroup()

                                ToolTip.visible: containsMouse || pressed
                                ToolTip.text: "Volume: " + Math.round(clipBlock.volume * 100) + "% (double-click to reset)"
                            }
                        }

                        Rectangle {
                            visible: clipBlock.fadeInMs > 0
                            anchors.left: parent.left
                            anchors.top: parent.top
                            anchors.bottom: parent.bottom
                            width: Math.min(clipBlock.width * 0.5, (clipBlock.fadeInMs / 1000.0) * root.pixelsPerSecond)
                            color: "#40000000"
                            border.width: 1
                            border.color: Theme.accentBorder
                            z: 2
                        }

                        Rectangle {
                            visible: clipBlock.fadeOutMs > 0
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.bottom: parent.bottom
                            width: Math.min(clipBlock.width * 0.5, (clipBlock.fadeOutMs / 1000.0) * root.pixelsPerSecond)
                            color: "#40000000"
                            border.width: 1
                            border.color: Theme.accentBorder
                            z: 2
                        }

                        Rectangle {
                            visible: clipBlock.isSelected
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            height: 2
                            color: clipBlock.tAccent
                            z: 4
                        }

                        Repeater {
                            model: clipBlock.keyframeEntries

                            Item {
                                id: kfWrap
                                required property var modelData
                                readonly property var kfEntry: modelData
                                property real dragDeltaMs: 0
                                property bool moved: false
                                readonly property bool inActiveModule: clipBlock.isSelected && (root.activeTabIndex === 0 ||
                                    (kfEntry.groups && kfEntry.groups.indexOf(root.activeTabIndex) >= 0))
                                readonly property bool isMultiSelected: appController.selectedKeyframeCount >= 0 &&
                                    appController.isKeyframeSelected(clipBlock.clipId, kfWrap.kfEntry.timeMs)
                                readonly property bool isFocusedKf: isMultiSelected ||
                                    (appController.selectedKeyframeClipId === clipBlock.clipId &&
                                    Math.abs(appController.selectedKeyframeRelMs - kfEntry.timeMs) <= 15) ||
                                    (inActiveModule && Math.abs((clipBlock.startMs + kfEntry.timeMs) - root.positionMs) <= 20)
                                width: 22
                                height: 22
                                x: ((kfEntry.timeMs + dragDeltaMs) / 1000.0) * root.pixelsPerSecond - 11
                                anchors.bottom: parent.bottom
                                anchors.bottomMargin: 0
                                z: isFocusedKf ? 10 : 8

                                Canvas {
                                    anchors.fill: parent
                                    visible: kfWrap.isFocusedKf
                                    property real dashPhase: 0
                                    NumberAnimation on dashPhase {
                                        from: 0
                                        to: 12
                                        duration: 700
                                        loops: Animation.Infinite
                                        running: kfWrap.isFocusedKf
                                    }
                                    onDashPhaseChanged: requestPaint()
                                    onVisibleChanged: requestPaint()
                                    onPaint: {
                                        const ctx = getContext("2d")
                                        ctx.clearRect(0, 0, width, height)
                                        const r = 8
                                        ctx.save()
                                        ctx.translate(width * 0.5, height * 0.5)
                                        ctx.rotate(Math.PI / 4)
                                        ctx.strokeStyle = Theme.textPrimary.toString()
                                        ctx.lineWidth = 1.5
                                        ctx.setLineDash([3, 3])
                                        ctx.lineDashOffset = -dashPhase
                                        ctx.strokeRect(-r, -r, r * 2, r * 2)
                                        ctx.restore()
                                    }
                                }

                                Rectangle {
                                    id: kfDiamond
                                    anchors.centerIn: parent
                                    width: 10
                                    height: 10
                                    rotation: 45
                                    color: kfWrap.isMultiSelected ? Theme.accent : Theme.textPrimary
                                    border.width: 1
                                    border.color: Theme.bgCanvas
                                    opacity: kfWrap.inActiveModule ? 1.0 : 0.32
                                    scale: kfWrap.isFocusedKf ? 1.24 : 1.0
                                    Behavior on opacity { NumberAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }
                                    Behavior on scale { NumberAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }

                                    MouseArea {
                                        anchors.fill: parent
                                        preventStealing: true
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        property real pressSceneX: 0

                                        onPressed: (mouse) => {
                                            appController.setActivePane("timeline")
                                            appController.timelineModel.setSelectedClipId(clipBlock.clipId)
                                            const activeGrp = root.activeTabIndex > 0 ? root.activeTabIndex : 0
                                            const additive = (mouse.modifiers & Qt.ControlModifier) || (mouse.modifiers & Qt.ShiftModifier)
                                            if (additive) {
                                                appController.toggleSelectKeyframe(clipBlock.clipId, kfWrap.kfEntry.timeMs, activeGrp)
                                            } else if (!(appController.selectedKeyframeCount > 1 && appController.isKeyframeSelected(clipBlock.clipId, kfWrap.kfEntry.timeMs))) {
                                                appController.selectKeyframe(clipBlock.clipId, kfWrap.kfEntry.timeMs, activeGrp)
                                            }
                                            pressSceneX = mapToItem(lanesArea, mouse.x, 0).x
                                            kfWrap.dragDeltaMs = 0
                                            kfWrap.moved = false
                                        }
                                        onPositionChanged: (mouse) => {
                                            if (!pressed) return
                                            const dx = mapToItem(lanesArea, mouse.x, 0).x - pressSceneX
                                            if (Math.abs(dx) < 3) return
                                            kfWrap.moved = true
                                            const desiredRelMs = kfWrap.kfEntry.timeMs + (dx / root.pixelsPerSecond) * 1000.0
                                            const snap = root.snapKeyframeRelMs(clipBlock.startMs, clipBlock.durationMs, desiredRelMs)
                                            kfWrap.dragDeltaMs = snap.snappedMs - kfWrap.kfEntry.timeMs
                                            root.snapGuideMs = snap.guideMs
                                        }
                                        onClicked: {
                                            if (!kfWrap.moved)
                                                appController.seekToMs(clipBlock.startMs + kfWrap.kfEntry.timeMs)
                                        }
                                        onReleased: {
                                            if (kfWrap.moved) {
                                                const delta = Math.round(kfWrap.dragDeltaMs)
                                                if (appController.selectedKeyframeCount > 1 && appController.isKeyframeSelected(clipBlock.clipId, kfWrap.kfEntry.timeMs)) {
                                                    appController.moveSelectedKeyframesBy(delta)
                                                } else {
                                                    const newRelMs = Math.max(0, Math.round(kfWrap.kfEntry.timeMs + delta))
                                                    appController.moveLayerKeyframeTime(clipBlock.clipId, kfWrap.kfEntry.timeMs, newRelMs)
                                                    appController.selectKeyframe(clipBlock.clipId, newRelMs, root.activeTabIndex > 0 ? root.activeTabIndex : 0)
                                                }
                                            }
                                            kfWrap.dragDeltaMs = 0
                                            root.snapGuideMs = -1
                                        }
                                        onCanceled: {
                                            kfWrap.dragDeltaMs = 0
                                            root.snapGuideMs = -1
                                        }
                                    }
                                }
                            }
                        }

                        MouseArea {
                            id: clipMouse
                            anchors.fill: parent
                            anchors.leftMargin: root.editTool === "razor" ? 0 : 7
                            anchors.rightMargin: root.editTool === "razor" ? 0 : 7
                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                            hoverEnabled: true
                            preventStealing: true
                            cursorShape: root.editTool === "razor"
                                ? Qt.ArrowCursor
                                : (root.editTool === "slip"
                                    ? Qt.SizeHorCursor
                                    : (root.editTool === "hand"
                                        ? (pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor)
                                        : (root.editTool === "zoom"
                                            ? Qt.CrossCursor
                                            : (root.editTool === "pen"
                                                ? Qt.PointingHandCursor
                                                : (clipBlock.layerLocked
                                                    ? Qt.ArrowCursor
                                                    : (pressed ? Qt.ClosedHandCursor : Qt.PointingHandCursor))))))
                            property real pressSceneX: 0
                            property real pressSceneY: 0
                            property real startBaseY: 0
                            property real origScrollX: 0
                            property real origScrollY: 0
                            property real lastSlipX: 0

                            onPressed: (mouse) => {
                                if (mouse.button === Qt.RightButton) {
                                    root.openClipContext(clipBlock.clipId)
                                    return
                                }
                                appController.setActivePane("timeline")
                                appController.setPreviewMode("program")
                                appController.clearSelectedKeyframe()
                                if (root.editTool === "razor") {
                                    const cutMs = Math.round(clipBlock.startMs + (mouse.x / root.pixelsPerSecond) * 1000.0)
                                    root.razorHoverMs = -1
                                    appController.splitClipByIdAt(clipBlock.clipId, cutMs)
                                    return
                                }
                                if (root.editTool === "zoom") {
                                    const localPt = clipMouse.mapToItem(lanesArea, mouse.x, mouse.y)
                                    root.zoomByFactor((mouse.modifiers & Qt.AltModifier) !== 0 ? (1.0 / 1.4) : 1.4, Math.max(0, localPt.x - timelineFlick.contentX))
                                    return
                                }
                                if (root.editTool === "hand") {
                                    const scenePtH = clipMouse.mapToItem(lanesArea, mouse.x, mouse.y)
                                    pressSceneX = scenePtH.x
                                    pressSceneY = scenePtH.y
                                    origScrollX = timelineFlick.contentX
                                    origScrollY = timelineFlick.contentY
                                    return
                                }
                                if (root.editTool === "track_select_fwd" || root.editTool === "track_select_bwd") {
                                    appController.timelineModel.selectClipsFrom(
                                        clipBlock.clipId,
                                        root.editTool === "track_select_fwd",
                                        (mouse.modifiers & Qt.ShiftModifier) !== 0)
                                    root.layerSelected()
                                    return
                                }
                                if (root.editTool === "pen") {
                                    const kfMs = Math.round(clipBlock.startMs + (mouse.x / root.pixelsPerSecond) * 1000.0)
                                    appController.timelineModel.setSelectedClipId(clipBlock.clipId)
                                    appController.seekToMs(kfMs)
                                    appController.toggleSelectedKeyframe("opacity")
                                    root.layerSelected()
                                    return
                                }
                                appController.selectTimelineLayer(
                                    clipBlock.clipId,
                                    (mouse.modifiers & Qt.ControlModifier) !== 0,
                                    (mouse.modifiers & Qt.ShiftModifier) !== 0)
                                root.layerSelected()
                                const scenePt = clipMouse.mapToItem(lanesArea, mouse.x, mouse.y)
                                pressSceneX = scenePt.x
                                pressSceneY = scenePt.y
                                lastSlipX = scenePt.x
                                startBaseY = clipBlock.baseY
                                clipBlock.dragOffsetX = 0
                                clipBlock.dragY = startBaseY
                                clipBlock.isDragging = false
                                root.snapGuideMs = -1
                                root.reorderDropRow = -1
                            }

                            onPositionChanged: (mouse) => {
                                if (mouse.buttons & Qt.RightButton) return
                                if (root.editTool === "razor") {
                                    root.razorHoverMs = clipBlock.startMs + (mouse.x / root.pixelsPerSecond) * 1000.0
                                    return
                                }
                                if (!(mouse.buttons & Qt.LeftButton)) return
                                if (root.editTool === "hand") {
                                    const scenePtH = clipMouse.mapToItem(lanesArea, mouse.x, mouse.y)
                                    const maxSX = Math.max(0, timelineFlick.contentWidth - timelineFlick.width)
                                    const maxSY = Math.max(0, timelineFlick.contentHeight - timelineFlick.height)
                                    timelineFlick.contentX = Math.max(0, Math.min(maxSX, origScrollX - (scenePtH.x - pressSceneX)))
                                    timelineFlick.contentY = Math.max(0, Math.min(maxSY, origScrollY - (scenePtH.y - pressSceneY)))
                                    return
                                }
                                if (clipBlock.layerLocked) return
                                const scenePt = clipMouse.mapToItem(lanesArea, mouse.x, mouse.y)
                                if (root.editTool === "slip") {
                                    const deltaMs = Math.round(((lastSlipX - scenePt.x) / root.pixelsPerSecond) * 1000.0)
                                    if (Math.abs(deltaMs) >= 15) {
                                        appController.timelineModel.slipClip(clipBlock.clipId, deltaMs)
                                        lastSlipX = scenePt.x
                                    }
                                    return
                                }
                                if (root.editTool !== "select") return
                                const dx = scenePt.x - pressSceneX
                                const dy = scenePt.y - pressSceneY
                                if (!clipBlock.isDragging && (Math.abs(dx) > 4 || Math.abs(dy) > 4)) {
                                    clipBlock.isDragging = true
                                }
                                if (clipBlock.isDragging) {
                                    const rawStartMs = Math.max(0, Math.round(((clipBlock.baseX + dx) / root.pixelsPerSecond) * 1000.0))
                                    const thresholdMs = Math.max(30, Math.round((14.0 / root.pixelsPerSecond) * 1000.0))
                                    const snap = root.snapIfEnabled(rawStartMs, clipBlock.durationMs, thresholdMs, clipBlock.clipId)
                                    const snappedX = (snap.snappedMs / 1000.0) * root.pixelsPerSecond
                                    clipBlock.dragOffsetX = snappedX - clipBlock.baseX
                                    clipBlock.dragY = Math.max(0, Math.min(root.tracksTotalHeight - clipBlock.height, startBaseY + dy))
                                    root.reorderDropRow = Math.abs(dy) > 4
                                        ? Math.max(0, Math.min(Math.max(0, root.layerCount - 1),
                                            Math.floor((clipBlock.dragY + clipBlock.height * 0.5) / root.layerRowH)))
                                        : -1
                                    root.snapGuideMs = snap.snapped ? snap.guideMs : -1
                                }
                            }

                            ToolTip.visible: clipBlock.missing && containsMouse
                            ToolTip.text: "Missing media: " + clipBlock.sourcePath

                            onExited: {
                                if (root.editTool === "razor") root.razorHoverMs = -1
                            }

                            onReleased: (mouse) => {
                                if (mouse.button === Qt.RightButton) return
                                if (clipBlock.isDragging) {
                                    const newX = Math.max(0, clipBlock.baseX + clipBlock.dragOffsetX)
                                    const targetStartMs = Math.round((newX / root.pixelsPerSecond) * 1000.0)
                                    const dropRow = root.reorderDropRow
                                    clipBlock.isDragging = false
                                    clipBlock.dragOffsetX = 0
                                    root.snapGuideMs = -1
                                    root.reorderDropRow = -1
                                    appController.moveLayerStart(clipBlock.clipId, targetStartMs)
                                    if (dropRow >= 0 && dropRow !== clipBlock.visualRow)
                                        appController.setLayerOrderTo(clipBlock.clipId, dropRow)
                                }
                            }

                            onCanceled: () => {
                                clipBlock.isDragging = false
                                clipBlock.dragOffsetX = 0
                                root.snapGuideMs = -1
                                root.reorderDropRow = -1
                            }
                        }

                        MouseArea {
                            id: leftTrim
                            visible: (root.editTool === "select" || root.editTool === "rolling_edit") && !clipBlock.layerLocked
                            anchors.left: parent.left
                            anchors.top: parent.top
                            anchors.bottom: parent.bottom
                            width: 7
                            hoverEnabled: true
                            preventStealing: true
                            cursorShape: Qt.SizeHorCursor
                            property real startSceneX: 0
                            property real origStartMs: 0

                            onPressed: (mouse) => {
                                appController.setActivePane("timeline")
                                appController.timelineModel.setSelectedClipId(clipBlock.clipId)
                                appController.timelineModel.beginUndoGroup()
                                startSceneX = leftTrim.mapToItem(lanesArea, mouse.x, 0).x
                                origStartMs = clipBlock.startMs
                                clipBlock.trimmingLeft = true
                            }
                            onPositionChanged: (mouse) => {
                                if (!pressed) return
                                const curX = leftTrim.mapToItem(lanesArea, mouse.x, 0).x
                                const rawStartMs = Math.max(0, Math.round(origStartMs + ((curX - startSceneX) / root.pixelsPerSecond) * 1000.0))
                                const thresholdMs = Math.max(30, Math.round((12.0 / root.pixelsPerSecond) * 1000.0))
                                const snap = root.snapIfEnabled(rawStartMs, 0, thresholdMs, clipBlock.clipId)
                                root.snapGuideMs = snap.snapped ? snap.guideMs : -1
                                if (root.editTool === "rolling_edit")
                                    appController.timelineModel.rollingEditClipEdge(clipBlock.clipId, false, snap.snappedMs)
                                else
                                    appController.trimLayerLeft(clipBlock.clipId, snap.snappedMs)
                            }
                            onReleased: {
                                clipBlock.trimmingLeft = false
                                root.snapGuideMs = -1
                                appController.timelineModel.endUndoGroup()
                            }
                            ToolTip.visible: pressed
                            ToolTip.text: appController.formatTimecode(clipBlock.durationMs)
                        }

                        MouseArea {
                            id: rightTrim
                            visible: (root.editTool === "select" || root.editTool === "ripple_edit" || root.editTool === "rolling_edit" || root.editTool === "rate_stretch") && !clipBlock.layerLocked
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.bottom: parent.bottom
                            width: 7
                            hoverEnabled: true
                            preventStealing: true
                            cursorShape: Qt.SizeHorCursor
                            property real startSceneX: 0
                            property real origEndMs: 0

                            onPressed: (mouse) => {
                                appController.setActivePane("timeline")
                                appController.timelineModel.setSelectedClipId(clipBlock.clipId)
                                appController.timelineModel.beginUndoGroup()
                                startSceneX = rightTrim.mapToItem(lanesArea, mouse.x, 0).x
                                origEndMs = clipBlock.startMs + clipBlock.durationMs
                                clipBlock.trimmingRight = true
                            }
                            onPositionChanged: (mouse) => {
                                if (!pressed) return
                                const curX = rightTrim.mapToItem(lanesArea, mouse.x, 0).x
                                const rawEndMs = Math.max(0, Math.round(origEndMs + ((curX - startSceneX) / root.pixelsPerSecond) * 1000.0))
                                const thresholdMs = Math.max(30, Math.round((12.0 / root.pixelsPerSecond) * 1000.0))
                                const snap = root.snapIfEnabled(rawEndMs, 0, thresholdMs, clipBlock.clipId)
                                root.snapGuideMs = snap.snapped ? snap.guideMs : -1
                                if (root.editTool === "ripple_edit")
                                    appController.timelineModel.rippleTrimClipRight(clipBlock.clipId, snap.snappedMs)
                                else if (root.editTool === "rolling_edit")
                                    appController.timelineModel.rollingEditClipEdge(clipBlock.clipId, true, snap.snappedMs)
                                else if (root.editTool === "rate_stretch")
                                    appController.timelineModel.rateStretchClipRight(clipBlock.clipId, snap.snappedMs)
                                else
                                    appController.trimLayerRight(clipBlock.clipId, snap.snappedMs)
                            }
                            onReleased: {
                                clipBlock.trimmingRight = false
                                root.snapGuideMs = -1
                                appController.timelineModel.endUndoGroup()
                            }
                            ToolTip.visible: pressed
                            ToolTip.text: appController.formatTimecode(clipBlock.durationMs)
                        }
                    }
                }

                Repeater {
                    model: appController.timelineModel.markers

                    Rectangle {
                        required property var modelData
                        x: (modelData.timeMs / 1000.0) * root.pixelsPerSecond
                        y: 0
                        width: 1
                        height: lanesArea.height
                        color: "#44ef4444"
                        z: 22
                    }
                }

                Rectangle {
                    visible: root.reorderDropRow >= 0
                    y: root.reorderDropRow * root.layerRowH
                    width: lanesArea.width
                    height: 2
                    color: Theme.accentText
                    z: 22
                }

                DropArea {
                    id: internalDropArea
                    anchors.fill: parent
                    keys: ["application/x-cernia-media-path"]
                    onEntered: (drag) => {
                        if (drag.source && drag.source.mediaPath && drag.source.mediaPath.length > 0) drag.accept(Qt.CopyAction)
                        else drag.accepted = false
                    }
                    onPositionChanged: (drag) => {
                        root.dropGuideMs = root.computeDropStartMs(drag.x)
                    }
                    onExited: {
                        root.dropGuideMs = -1
                    }
                    onDropped: (drop) => {
                        const paths = drop.source && drop.source.mediaPaths ? drop.source.mediaPaths : []
                        const path = drop.source ? drop.source.mediaPath : ""
                        const targetMs = root.computeDropStartMs(drop.x)
                        if (paths && paths.length > 1) {
                            root.dropGuideMs = -1
                            appController.addPathsToTimelineAt(paths, 0, targetMs)
                            drop.acceptProposedAction()
                        } else if (path && path.length > 0) {
                            root.dropGuideMs = -1
                            const audioOnly = drop.source && drop.source.mediaIsAudioOnly === true
                            if (audioOnly) appController.addAudioPathToTimelineAt(path, 0, targetMs)
                            else appController.addPathToTimelineAt(path, 0, targetMs)
                            drop.acceptProposedAction()
                        }
                    }
                }

                DropArea {
                    id: externalDropArea
                    anchors.fill: parent
                    onEntered: (drag) => {
                        if (drag.hasUrls) drag.accept(Qt.CopyAction)
                        else drag.accepted = false
                    }
                    onPositionChanged: (drag) => {
                        root.dropGuideMs = root.computeDropStartMs(drag.x)
                    }
                    onExited: {
                        root.dropGuideMs = -1
                    }
                    onDropped: (drop) => {
                        if (drop.hasUrls && drop.urls.length > 0) {
                            root.dropGuideMs = -1
                            const targetMs = root.computeDropStartMs(drop.x)
                            appController.dropExternalUrlsToTimelineAt(drop.urls, 0, targetMs)
                            drop.acceptProposedAction()
                        }
                    }
                }

                Rectangle {
                    visible: internalDropArea.containsDrag || externalDropArea.containsDrag
                    anchors.fill: parent
                    color: Theme.accentSoft
                    border.width: 1
                    border.color: Theme.accent
                    z: 15
                }

                Rectangle {
                    visible: (internalDropArea.containsDrag || externalDropArea.containsDrag) && root.dropGuideMs >= 0
                    x: (root.dropGuideMs / 1000.0) * root.pixelsPerSecond
                    y: 0
                    width: 2
                    height: lanesArea.height
                    color: Theme.accentText
                    z: 18
                }

                Rectangle {
                    visible: root.snapGuideMs >= 0
                    x: (root.snapGuideMs / 1000.0) * root.pixelsPerSecond
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    width: 1
                    z: 24
                    color: Theme.snapGuideColor
                    opacity: 0.85
                }

                Rectangle {
                    id: razorGuide
                    visible: root.editTool === "razor" && root.razorHoverMs >= 0
                    x: (root.razorHoverMs / 1000.0) * root.pixelsPerSecond
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    width: 1.5
                    z: 24
                    color: Theme.razorGuideColor

                    Rectangle {
                        anchors.horizontalCenter: parent.horizontalCenter
                        y: 2
                        width: 16
                        height: 16
                        radius: 4
                        color: Theme.danger

                        Image {
                            anchors.centerIn: parent
                            width: 10
                            height: 10
                            source: "qrc:/qt/qml/Cernia/resources/icons/ic_razor.svg"
                            sourceSize.width: 20
                            sourceSize.height: 20
                        }
                    }
                }

                Rectangle {
                    visible: root.clipCount > 0 && root.totalDurationMs > 0 && root.framePx >= 3
                    x: Math.max(0, (root.positionMs / 1000.0) * root.pixelsPerSecond)
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    width: Math.max(1, root.framePx)
                    z: 24
                    color: Theme.playheadBandColor
                }

                Rectangle {
                    id: playhead
                    visible: root.clipCount > 0 && root.totalDurationMs > 0
                    x: Math.max(0, (root.positionMs / 1000.0) * root.pixelsPerSecond)
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    width: 1
                    z: 25
                    color: Theme.playheadColor
                }
            }
        }

        Rectangle {
            visible: root.clipCount > 0 && root.totalDurationMs > 0 && root.framePx >= 3
            x: leftGutter.x + leftGutter.width + (root.positionMs / 1000.0) * root.pixelsPerSecond - timelineFlick.contentX
            y: 0
            width: Math.max(1, root.framePx)
            height: root.rulerHeight
            color: Theme.playheadBandColor
            z: 26
        }

        Canvas {
            id: playheadCap
            visible: root.clipCount > 0 && root.totalDurationMs > 0
            x: leftGutter.x + leftGutter.width + (root.positionMs / 1000.0) * root.pixelsPerSecond - timelineFlick.contentX - 5.5
            y: root.rulerHeight - 9
            width: 11
            height: 9
            z: 30
            onPaint: {
                const ctx = getContext("2d")
                ctx.clearRect(0, 0, width, height)
                ctx.fillStyle = Theme.playheadColor
                ctx.beginPath()
                ctx.moveTo(0, 0)
                ctx.lineTo(11, 0)
                ctx.lineTo(5.5, 9)
                ctx.closePath()
                ctx.fill()
            }
        }
    }

    ZoomScrollBar {
        id: zoomBar
        visible: root.expanded && root.height > (root.headerHeight + root.zoomBarH + 8)
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.leftMargin: leftGutter.x + leftGutter.width
        height: root.zoomBarH
        horizonMs: root.horizonMs
        contentX: timelineFlick.contentX
        viewportWidth: timelineFlick.width
        pixelsPerSecond: root.pixelsPerSecond
        minPps: root.minPps
        maxPps: root.maxPps

        onPanRequested: (newContentX) => {
            timelineFlick.contentX = newContentX
            rulerCanvas.requestPaint()
            filmstripDebounce.restart()
        }
        onZoomWindowRequested: (newPps, newContentX) => {
            root.pixelsPerSecond = root.clampPps(newPps)
            const maxScroll = Math.max(0, root.canvasWidth - timelineFlick.width)
            timelineFlick.contentX = Math.max(0, Math.min(maxScroll, newContentX))
            rulerCanvas.requestPaint()
            filmstripDebounce.restart()
        }
    }
}
