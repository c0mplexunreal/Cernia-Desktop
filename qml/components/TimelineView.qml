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
    property bool snapEnabled: true
    property real totalDurationMs: appController.timelineModel.totalDurationMs
    property real positionMs: appController.timelineModel.positionMs
    property int clipCount: appController.timelineModel.count
    property int logicalClipCount: appController.timelineModel.logicalClipCount
    property int trackCount: appController.timelineModel.trackCount
    property int videoTrackCount: appController.timelineModel.trackCount
    property int audioTrackCount: appController.timelineModel.audioTrackCount
    property int trackStateVersion: appController.timelineModel.trackStateVersion
    property int selectedClipId: appController.timelineModel.selectedClipId
    property real sequenceFps: appController.sequenceFps
    property string editTool: appController.editTool

    signal toggleMaximizeRequested()
    signal toggleShortcutsHelpRequested()
    signal textClipAdded()

    property real pixelsPerSecond: 32.0
    property real snapGuideMs: -1
    property real dropGuideMs: -1
    property real razorHoverMs: -1
    readonly property real minPps: 2.0
    readonly property real maxPps: Math.max(1200.0, Math.max(1.0, root.sequenceFps) * 48.0)
    readonly property real framePx: pixelsPerSecond / Math.max(1.0, sequenceFps)
    readonly property int headerHeight: Theme.timelineHeaderHeight
    readonly property int rulerHeight: Theme.timelineRulerHeight
    readonly property int gutterWidth: Theme.trackGutterWidth
    readonly property int zoomBarH: Theme.zoomBarHeight
    readonly property int tileWidth: 64

    readonly property real horizonMs: Math.max(30000, totalDurationMs + 10000)
    readonly property real canvasWidth: Math.max(timelineFlick.width, (horizonMs / 1000.0) * pixelsPerSecond)
    readonly property int vRowH: Theme.videoRowHeight
    readonly property int aRowH: Theme.audioRowHeight
    readonly property int dividerH: Theme.trackDividerHeight
    readonly property real videoAreaHeight: videoTrackCount * vRowH
    readonly property real audioAreaTop: videoAreaHeight + dividerH
    readonly property real audioAreaHeight: audioTrackCount * aRowH
    readonly property real tracksTotalHeight: videoAreaHeight + dividerH + audioAreaHeight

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

    function visualRowToTrackIndex(visualRow) {
        return Math.max(0, Math.min(videoTrackCount - 1, videoTrackCount - 1 - visualRow))
    }

    function trackIndexToVisualRow(trackIdx) {
        return Math.max(0, Math.min(videoTrackCount - 1, videoTrackCount - 1 - trackIdx))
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

    function computeDropStartMs(dropX, trackIdx, isAudio) {
        if (root.clipCount === 0) return 0
        const rawMs = Math.max(0, Math.round((dropX / Math.max(root.minPps, root.pixelsPerSecond)) * 1000.0))
        const trackEmpty = isAudio
            ? appController.timelineModel.hasClipsOnAudioTrack(trackIdx)
            : appController.timelineModel.hasClipsOnTrack(trackIdx)
        if (dropX <= 48 && !trackEmpty) {
            return 0
        }
        const thresholdMs = Math.max(40, Math.round((14.0 / Math.max(root.minPps, root.pixelsPerSecond)) * 1000.0))
        const snap = root.snapIfEnabled(rawMs, 0, thresholdMs, -1)
        return snap.snappedMs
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
                text: root.logicalClipCount > 0 ? (root.logicalClipCount + (root.logicalClipCount === 1 ? " clip" : " clips")) : "Empty"
                font.family: Theme.fontMono
                font.pixelSize: Theme.fontSizeXs
                color: Theme.textDisabled
            }

            Rectangle {
                Layout.preferredWidth: 1
                Layout.preferredHeight: 18
                Layout.leftMargin: 4
                Layout.rightMargin: 2
                color: Theme.borderSubtle
            }

            AppButton {
                implicitWidth: 30
                implicitHeight: 30
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_cursor.svg"
                iconSize: 16
                variant: "ghost"
                activeTone: root.editTool === "select" ? "accent" : ""
                tooltipText: "Select Tool (V)"
                onClicked: appController.setEditTool("select")
            }

            AppButton {
                implicitWidth: 30
                implicitHeight: 30
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_razor.svg"
                iconSize: 16
                variant: "ghost"
                activeTone: root.editTool === "razor" ? "accent" : ""
                tooltipText: "Razor Cut Tool (C)"
                onClicked: appController.setEditTool("razor")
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
                Layout.leftMargin: 2
                implicitHeight: 28
                leftPadding: Theme.spaceSm
                rightPadding: Theme.spaceSm
                text: "+V"
                variant: "ghost"
                tooltipText: "Add video track"
                onClicked: {
                    appController.setActivePane("timeline")
                    appController.addTimelineTrack()
                }
            }

            AppButton {
                implicitHeight: 28
                leftPadding: Theme.spaceSm
                rightPadding: Theme.spaceSm
                text: "+A"
                variant: "ghost"
                tooltipText: "Add audio track"
                onClicked: {
                    appController.setActivePane("timeline")
                    appController.addAudioTrack()
                }
            }

            AppButton {
                implicitHeight: 28
                leftPadding: Theme.spaceSm
                rightPadding: Theme.spaceSm
                text: "+T"
                variant: "ghost"
                tooltipText: "Add Text Overlay (T)"
                onClicked: {
                    appController.setActivePane("timeline")
                    if (appController.addTextClipAtPlayhead() > 0) root.textClipAdded()
                }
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
        property bool targetLinked: false
        padding: 4
        background: Rectangle {
            implicitWidth: 196
            color: Theme.bgPopover
            radius: Theme.radiusSm
            border.width: 1
            border.color: Theme.borderStrong
        }

        MenuItem {
            text: "Unlink (Ctrl+L)"
            enabled: clipContextMenu.targetLinked
            onTriggered: appController.unlinkSelectedClip()
            contentItem: Text {
                text: parent.text
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontSizeXs
                color: parent.enabled
                    ? (parent.highlighted ? Theme.textPrimary : Theme.textSecondary)
                    : Theme.textDisabled
                verticalAlignment: Text.AlignVCenter
            }
            background: Rectangle { radius: Theme.radiusXs; color: parent.highlighted ? Theme.bgSurfaceHover : "transparent" }
        }

        MenuItem {
            text: "Cross Dissolve with Previous (0.5s)"
            onTriggered: appController.crossDissolveSelectedWithPrevious(500)
            contentItem: Text {
                text: parent.text
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontSizeXs
                color: parent.highlighted ? Theme.textPrimary : Theme.textSecondary
                verticalAlignment: Text.AlignVCenter
            }
            background: Rectangle { radius: Theme.radiusXs; color: parent.highlighted ? Theme.bgSurfaceHover : "transparent" }
        }

        MenuItem {
            text: "Split at Playhead (S)"
            onTriggered: appController.splitAtPlayhead()
            contentItem: Text {
                text: parent.text
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontSizeXs
                color: parent.highlighted ? Theme.textPrimary : Theme.textSecondary
                verticalAlignment: Text.AlignVCenter
            }
            background: Rectangle { radius: Theme.radiusXs; color: parent.highlighted ? Theme.bgSurfaceHover : "transparent" }
        }

        MenuItem {
            text: "Duplicate (Ctrl+D)"
            onTriggered: appController.duplicateSelectedClip()
            contentItem: Text {
                text: parent.text
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontSizeXs
                color: parent.highlighted ? Theme.textPrimary : Theme.textSecondary
                verticalAlignment: Text.AlignVCenter
            }
            background: Rectangle { radius: Theme.radiusXs; color: parent.highlighted ? Theme.bgSurfaceHover : "transparent" }
        }

        MenuItem {
            text: "Copy (Ctrl+C)"
            onTriggered: appController.copySelectedClip()
            contentItem: Text {
                text: parent.text
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontSizeXs
                color: parent.highlighted ? Theme.textPrimary : Theme.textSecondary
                verticalAlignment: Text.AlignVCenter
            }
            background: Rectangle { radius: Theme.radiusXs; color: parent.highlighted ? Theme.bgSurfaceHover : "transparent" }
        }

        MenuSeparator {
            height: 1
            contentItem: Rectangle { implicitHeight: 1; color: Theme.borderSubtle }
        }

        MenuItem {
            text: "Delete (Del)"
            onTriggered: appController.removeSelectedClip()
            contentItem: Text {
                text: parent.text
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontSizeXs
                color: Theme.dangerText
                verticalAlignment: Text.AlignVCenter
            }
            background: Rectangle { radius: Theme.radiusXs; color: parent.highlighted ? Theme.dangerSoft : "transparent" }
        }

        MenuItem {
            text: "Ripple Delete (Shift+Del)"
            onTriggered: appController.rippleDeleteSelected()
            contentItem: Text {
                text: parent.text
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontSizeXs
                color: Theme.dangerText
                verticalAlignment: Text.AlignVCenter
            }
            background: Rectangle { radius: Theme.radiusXs; color: parent.highlighted ? Theme.dangerSoft : "transparent" }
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

                Column {
                    width: leftGutter.width

                    Repeater {
                        model: root.videoTrackCount

                        Rectangle {
                            required property int index
                            readonly property int tIdx: root.visualRowToTrackIndex(index)
                            readonly property color tColor: Theme.trackAccent(tIdx)
                            readonly property bool emptyTrack: {
                                const _v = root.clipCount
                                return appController.timelineModel.isTrackEmpty(tIdx)
                            }
                            readonly property bool tVisible: {
                                const _v = root.trackStateVersion
                                return appController.timelineModel.isTrackVisible(tIdx)
                            }

                            width: leftGutter.width
                            height: root.vRowH
                            color: index % 2 === 1 ? Theme.trackLaneAlt : Theme.bgTopBar

                            Rectangle {
                                anchors.left: parent.left
                                anchors.top: parent.top
                                anchors.bottom: parent.bottom
                                width: 3
                                color: tVisible ? tColor : Theme.textDisabled
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: Theme.spaceSm + 2
                                anchors.rightMargin: 4
                                spacing: 2

                                Text {
                                    Layout.fillWidth: true
                                    text: "V" + (tIdx + 1)
                                    font.family: Theme.fontMono
                                    font.pixelSize: Theme.fontSizeXs
                                    font.weight: Font.DemiBold
                                    color: tVisible ? Theme.textPrimary : Theme.textDisabled
                                }

                                AppButton {
                                    implicitWidth: 24
                                    implicitHeight: 24
                                    iconSource: tVisible
                                        ? "qrc:/qt/qml/Cernia/resources/icons/ic_eye.svg"
                                        : "qrc:/qt/qml/Cernia/resources/icons/ic_eye_off.svg"
                                    iconSize: 13
                                    variant: "ghost"
                                    activeTone: tVisible ? "" : "warn"
                                    tooltipText: tVisible ? "Hide Track" : "Show Track"
                                    onClicked: appController.timelineModel.toggleTrackVisible(tIdx)
                                }

                                AppButton {
                                    visible: root.videoTrackCount > 1 && emptyTrack
                                    implicitWidth: 20
                                    implicitHeight: 24
                                    iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_close.svg"
                                    iconSize: 10
                                    variant: "ghost"
                                    tooltipText: "Remove empty track"
                                    onClicked: appController.removeTimelineTrack(tIdx)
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

                    Rectangle {
                        width: leftGutter.width
                        height: root.dividerH
                        color: Theme.bgCanvas

                        Rectangle {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            height: 1
                            color: Theme.borderStrong
                        }

                        Rectangle {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.bottom: parent.bottom
                            height: 1
                            color: Theme.borderStrong
                        }
                    }

                    Repeater {
                        model: root.audioTrackCount

                        Rectangle {
                            required property int index
                            readonly property int aIdx: index
                            readonly property bool emptyTrack: {
                                const _v = root.clipCount
                                return appController.timelineModel.isAudioTrackEmpty(aIdx)
                            }
                            readonly property bool tMuted: {
                                const _v = root.trackStateVersion
                                return appController.timelineModel.isAudioTrackMuted(aIdx)
                            }

                            width: leftGutter.width
                            height: root.aRowH
                            color: index % 2 === 1 ? Theme.trackLaneAlt : Theme.bgTopBar

                            Rectangle {
                                anchors.left: parent.left
                                anchors.top: parent.top
                                anchors.bottom: parent.bottom
                                width: 3
                                color: tMuted ? Theme.textDisabled : Theme.audioWaveColor
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: Theme.spaceSm + 2
                                anchors.rightMargin: 4
                                spacing: 2

                                Text {
                                    Layout.fillWidth: true
                                    text: "A" + (aIdx + 1)
                                    font.family: Theme.fontMono
                                    font.pixelSize: Theme.fontSizeXs
                                    font.weight: Font.DemiBold
                                    color: tMuted ? Theme.textDisabled : Theme.textPrimary
                                }

                                AppButton {
                                    implicitWidth: 24
                                    implicitHeight: 24
                                    iconSource: tMuted
                                        ? "qrc:/qt/qml/Cernia/resources/icons/ic_volume_off.svg"
                                        : "qrc:/qt/qml/Cernia/resources/icons/ic_volume.svg"
                                    iconSize: 13
                                    variant: "ghost"
                                    activeTone: tMuted ? "danger" : ""
                                    tooltipText: tMuted ? "Unmute Audio Track" : "Mute Audio Track"
                                    onClicked: appController.timelineModel.toggleAudioTrackMuted(aIdx)
                                }

                                AppButton {
                                    visible: root.audioTrackCount > 1 && emptyTrack
                                    implicitWidth: 20
                                    implicitHeight: 24
                                    iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_close.svg"
                                    iconSize: 10
                                    variant: "ghost"
                                    tooltipText: "Remove empty audio track"
                                    onClicked: appController.timelineModel.removeAudioTrack(aIdx)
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

        // Fixed viewport-sized ruler above tracks so dragging never pans the Flickable.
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

                    // Frame ticks (detailed when zoomed in).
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

                    // 1-second minor ticks.
                    if (pps >= 14) {
                        ctx.fillStyle = Theme.rulerTickMedium
                        for (let s = startSec; s <= endSec; ++s) {
                            const x = Math.round(s * pps - scrollX)
                            if (x >= 0 && x <= width) {
                                ctx.fillRect(x, height - 9, 1, 9)
                            }
                        }
                    }

                    // Major labeled ticks.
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
                    const timelineX = timelineFlick.contentX + viewX
                    const ms = Math.max(0, Math.min(root.totalDurationMs, (timelineX / root.pixelsPerSecond) * 1000.0))
                    appController.seekToMs(Math.round(ms))
                }

                onPressed: (mouse) => scrubAt(mouse.x)
                onPositionChanged: (mouse) => {
                    if (pressed) scrubAt(mouse.x)
                }

                ToolTip.visible: pressed && root.clipCount > 0
                ToolTip.text: appController.formatTimecode(root.positionMs)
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
                        const localX = event.point.position.x - timelineFlick.contentX
                        root.zoomByFactor(dy > 0 ? 1.18 : (1.0 / 1.18), Math.max(0, localX))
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
                    model: root.videoTrackCount

                    Rectangle {
                        required property int index
                        y: index * root.vRowH
                        width: lanesArea.width
                        height: root.vRowH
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

                Rectangle {
                    y: root.videoAreaHeight
                    width: lanesArea.width
                    height: root.dividerH
                    color: Theme.bgCanvas

                    Rectangle {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        height: 1
                        color: Theme.borderStrong
                    }

                    Rectangle {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        height: 1
                        color: Theme.borderStrong
                    }
                }

                Repeater {
                    model: root.audioTrackCount

                    Rectangle {
                        required property int index
                        y: root.audioAreaTop + index * root.aRowH
                        width: lanesArea.width
                        height: root.aRowH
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
                        required property string textContent
                        required property int linkGroupId
                        required property double volume
                        required property double fadeInMs
                        required property double fadeOutMs

                        readonly property bool isSelected: clipId === root.selectedClipId
                        readonly property color tAccent: missing ? Theme.warn : Theme.trackAccent(trackIndex)
                        readonly property bool trackVisible: {
                            const _v = root.trackStateVersion
                            return isAudio ? true : appController.timelineModel.isTrackVisible(trackIndex)
                        }
                        readonly property int srcId: appController.sourceIdForPath(sourcePath)
                        readonly property bool showFilmstrip: !isAudio && !isText && !missing && width >= 28 && srcId > 0
                        readonly property bool audioTrackMuted: {
                            const _v = root.trackStateVersion
                            return isAudio
                                ? appController.timelineModel.isAudioTrackMuted(trackIndex)
                                : appController.timelineModel.isTrackMuted(trackIndex)
                        }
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
                        readonly property real baseY: isAudio
                            ? root.audioAreaTop + trackIndex * root.aRowH + 3
                            : (root.videoTrackCount - 1 - trackIndex) * root.vRowH + 3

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
                        height: (isAudio ? root.aRowH : root.vRowH) - 6
                        opacity: trackVisible ? 1.0 : 0.36
                        z: isDragging || trimmingLeft || trimmingRight ? 20 : (isSelected ? 5 : 1)
                        radius: Theme.radiusXs
                        color: clipBlock.missing
                            ? Theme.warnSoft
                            : (isText
                                ? ((clipMouse.containsMouse || isSelected) ? Theme.textClipBgHover : Theme.textClipBg)
                                : (isAudio
                                ? ((clipMouse.containsMouse || isSelected) ? Theme.audioClipBgHover : Theme.audioClipBg)
                                : Theme.trackClipBg(trackIndex, clipMouse.containsMouse || isSelected)))
                        border.width: clipBlock.missing ? 1.5 : (isSelected ? 2 : 1)
                        border.color: clipBlock.missing
                            ? Theme.warnBorder
                            : (isSelected ? Theme.accent : (isLinkedToSelected ? Theme.accentBorder : Theme.borderStrong))
                        clip: true
                        Behavior on opacity { NumberAnimation { duration: Theme.animNormal; easing.type: Theme.animEase } }
                        Behavior on color { enabled: !clipBlock.isDragging; ColorAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }
                        Behavior on border.color { enabled: !clipBlock.isDragging; ColorAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }

                        // Filmstrip tile strip (viewport-culled, clean URL without query flicker).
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
                                muted: clipBlock.audioTrackMuted
                                barColor: Theme.audioWaveColor
                                mutedBarColor: Theme.audioWaveMuted
                                centerLineColor: Theme.audioWaveCenterLine
                            }
                        }

                        // Compact header band above filmstrip.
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

                                Text {
                                    visible: clipBlock.isText
                                    text: "T"
                                    font.family: Theme.fontMono
                                    font.pixelSize: 9
                                    font.weight: Font.Bold
                                    color: Theme.accentText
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
                                    visible: clipBlock.isAudio && Math.abs(clipBlock.volume - 1.0) > 0.005 && clipBlock.width >= 86
                                    text: Math.round(clipBlock.volume * 100) + "%"
                                    font.family: Theme.fontMono
                                    font.pixelSize: 9
                                    color: Theme.textSecondary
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

                        // 3px track-colored left accent strip.
                        Rectangle {
                            anchors.left: parent.left
                            anchors.top: parent.top
                            anchors.bottom: parent.bottom
                            width: 3
                            color: clipBlock.tAccent
                            z: 3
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

                        // 2px bright top bar on selected clip.
                        Rectangle {
                            visible: clipBlock.isSelected
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            height: 2
                            color: clipBlock.tAccent
                            z: 4
                        }

                        // Center click/drag/razor area.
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
                                : (pressed ? Qt.ClosedHandCursor : Qt.PointingHandCursor)
                            property real pressSceneX: 0
                            property real pressSceneY: 0
                            property real startBaseY: 0

                            onPressed: (mouse) => {
                                if (mouse.button === Qt.RightButton) {
                                    appController.setActivePane("timeline")
                                    appController.setPreviewMode("program")
                                    appController.timelineModel.setSelectedClipId(clipBlock.clipId)
                                    clipContextMenu.targetClipId = clipBlock.clipId
                                    clipContextMenu.targetLinked = clipBlock.linkGroupId > 0
                                    clipContextMenu.popup()
                                    return
                                }
                                appController.setActivePane("timeline")
                                appController.setPreviewMode("program")
                                if (root.editTool === "razor") {
                                    const cutMs = Math.round(clipBlock.startMs + (mouse.x / root.pixelsPerSecond) * 1000.0)
                                    root.razorHoverMs = -1
                                    appController.splitClipByIdAt(clipBlock.clipId, cutMs)
                                    return
                                }
                                appController.timelineModel.setSelectedClipId(clipBlock.clipId)
                                const scenePt = clipMouse.mapToItem(lanesArea, mouse.x, mouse.y)
                                pressSceneX = scenePt.x
                                pressSceneY = scenePt.y
                                startBaseY = clipBlock.baseY
                                clipBlock.dragOffsetX = 0
                                clipBlock.dragY = startBaseY
                                clipBlock.isDragging = false
                                root.snapGuideMs = -1
                            }

                            onPositionChanged: (mouse) => {
                                if (mouse.buttons & Qt.RightButton) return
                                if (root.editTool === "razor") {
                                    root.razorHoverMs = clipBlock.startMs + (mouse.x / root.pixelsPerSecond) * 1000.0
                                    return
                                }
                                if (!(mouse.buttons & Qt.LeftButton)) return
                                const scenePt = clipMouse.mapToItem(lanesArea, mouse.x, mouse.y)
                                const dx = scenePt.x - pressSceneX
                                const dy = scenePt.y - pressSceneY
                                if (!clipBlock.isDragging && (Math.abs(dx) > 4 || Math.abs(dy) > 4)) {
                                    clipBlock.isDragging = true
                                }
                                if (clipBlock.isDragging) {
                                    const rawStartMs = Math.max(0, Math.round(((clipBlock.baseX + dx) / root.pixelsPerSecond) * 1000.0))
                                    const thresholdMs = Math.max(30, Math.round((9.0 / root.pixelsPerSecond) * 1000.0))
                                    const snap = root.snapIfEnabled(rawStartMs, clipBlock.durationMs, thresholdMs, clipBlock.clipId)
                                    const snappedX = (snap.snappedMs / 1000.0) * root.pixelsPerSecond
                                    clipBlock.dragOffsetX = snappedX - clipBlock.baseX
                                    clipBlock.dragY = clipBlock.isAudio
                                        ? Math.max(root.audioAreaTop, Math.min(root.tracksTotalHeight - clipBlock.height, startBaseY + dy))
                                        : Math.max(0, Math.min(root.videoAreaHeight - clipBlock.height, startBaseY + dy))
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
                                    const centerY = clipBlock.dragY + clipBlock.height * 0.5
                                    const targetTrack = clipBlock.isAudio
                                        ? Math.max(0, Math.min(root.audioTrackCount - 1, Math.floor((centerY - root.audioAreaTop) / root.aRowH)))
                                        : Math.max(0, Math.min(root.videoTrackCount - 1, root.videoTrackCount - 1 - Math.floor(centerY / root.vRowH)))
                                    const targetStartMs = Math.round((newX / root.pixelsPerSecond) * 1000.0)
                                    clipBlock.isDragging = false
                                    clipBlock.dragOffsetX = 0
                                    root.snapGuideMs = -1
                                    appController.moveTimelineClip(clipBlock.clipId, targetTrack, targetStartMs)
                                }
                            }

                            onCanceled: () => {
                                clipBlock.isDragging = false
                                clipBlock.dragOffsetX = 0
                                root.snapGuideMs = -1
                            }
                        }

                        // Left edge trim handle (7px hit area).
                        MouseArea {
                            id: leftTrim
                            visible: root.editTool === "select"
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
                                const thresholdMs = Math.max(30, Math.round((8.0 / root.pixelsPerSecond) * 1000.0))
                                const snap = root.snapIfEnabled(rawStartMs, 0, thresholdMs, clipBlock.clipId)
                                root.snapGuideMs = snap.snapped ? snap.guideMs : -1
                                appController.trimTimelineClipLeft(clipBlock.clipId, snap.snappedMs)
                            }
                            onReleased: {
                                clipBlock.trimmingLeft = false
                                root.snapGuideMs = -1
                                appController.timelineModel.endUndoGroup()
                            }
                            ToolTip.visible: pressed
                            ToolTip.text: appController.formatTimecode(clipBlock.durationMs)
                        }

                        // Right edge trim handle (7px hit area).
                        MouseArea {
                            id: rightTrim
                            visible: root.editTool === "select"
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
                                const thresholdMs = Math.max(30, Math.round((8.0 / root.pixelsPerSecond) * 1000.0))
                                const snap = root.snapIfEnabled(rawEndMs, 0, thresholdMs, clipBlock.clipId)
                                root.snapGuideMs = snap.snapped ? snap.guideMs : -1
                                appController.trimTimelineClipRight(clipBlock.clipId, snap.snappedMs)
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

                DropArea {
                    id: internalDropArea
                    anchors.fill: parent
                    keys: ["application/x-cernia-media-path"]
                    onEntered: (drag) => {
                        if (drag.source && drag.source.mediaPath && drag.source.mediaPath.length > 0) drag.accept(Qt.CopyAction)
                        else drag.accepted = false
                    }
                    onPositionChanged: (drag) => {
                        const audioOnly = drag.source && drag.source.mediaIsAudioOnly === true
                        if (drag.y >= root.audioAreaTop || audioOnly) {
                            const audioTrackIdx = Math.max(0, Math.min(root.audioTrackCount - 1, Math.floor((drag.y - root.audioAreaTop) / root.aRowH)))
                            root.dropGuideMs = root.computeDropStartMs(drag.x, audioTrackIdx, true)
                        } else {
                            const visualRow = Math.max(0, Math.min(root.videoTrackCount - 1, Math.floor(drag.y / root.vRowH)))
                            const trackIdx = root.visualRowToTrackIndex(visualRow)
                            root.dropGuideMs = root.computeDropStartMs(drag.x, trackIdx, false)
                        }
                    }
                    onExited: {
                        root.dropGuideMs = -1
                    }
                    onDropped: (drop) => {
                        const path = drop.source ? drop.source.mediaPath : ""
                        if (path && path.length > 0) {
                            root.dropGuideMs = -1
                            const audioOnly = drop.source && drop.source.mediaIsAudioOnly === true
                            if (drop.y >= root.audioAreaTop || audioOnly) {
                                const audioTrackIdx = Math.max(0, Math.min(root.audioTrackCount - 1, Math.floor((drop.y - root.audioAreaTop) / root.aRowH)))
                                const targetMs = root.computeDropStartMs(drop.x, audioTrackIdx, true)
                                appController.addAudioPathToTimelineAt(path, audioTrackIdx, targetMs)
                            } else {
                                const visualRow = Math.max(0, Math.min(root.videoTrackCount - 1, Math.floor(drop.y / root.vRowH)))
                                const trackIdx = root.visualRowToTrackIndex(visualRow)
                                const targetMs = root.computeDropStartMs(drop.x, trackIdx, false)
                                appController.addPathToTimelineAt(path, trackIdx, targetMs)
                            }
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
                        if (drag.y >= root.audioAreaTop) {
                            const audioTrackIdx = Math.max(0, Math.min(root.audioTrackCount - 1, Math.floor((drag.y - root.audioAreaTop) / root.aRowH)))
                            root.dropGuideMs = root.computeDropStartMs(drag.x, audioTrackIdx, true)
                        } else {
                            const visualRow = Math.max(0, Math.min(root.videoTrackCount - 1, Math.floor(drag.y / root.vRowH)))
                            const trackIdx = root.visualRowToTrackIndex(visualRow)
                            root.dropGuideMs = root.computeDropStartMs(drag.x, trackIdx, false)
                        }
                    }
                    onExited: {
                        root.dropGuideMs = -1
                    }
                    onDropped: (drop) => {
                        if (drop.hasUrls && drop.urls.length > 0) {
                            root.dropGuideMs = -1
                            if (drop.y >= root.audioAreaTop) {
                                const audioTrackIdx = Math.max(0, Math.min(root.audioTrackCount - 1, Math.floor((drop.y - root.audioAreaTop) / root.aRowH)))
                                const targetMs = root.computeDropStartMs(drop.x, audioTrackIdx, true)
                                appController.dropExternalUrlsToAudioTrackAt(drop.urls, audioTrackIdx, targetMs)
                            } else {
                                const visualRow = Math.max(0, Math.min(root.videoTrackCount - 1, Math.floor(drop.y / root.vRowH)))
                                const trackIdx = root.visualRowToTrackIndex(visualRow)
                                const targetMs = root.computeDropStartMs(drop.x, trackIdx, false)
                                appController.dropExternalUrlsToTimelineAt(drop.urls, trackIdx, targetMs)
                            }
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

                // Translucent 1-frame highlight band beside playhead (Premiere style).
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

        // 1-frame band over the ruler.
        Rectangle {
            visible: root.clipCount > 0 && root.totalDurationMs > 0 && root.framePx >= 3
            x: leftGutter.width + (root.positionMs / 1000.0) * root.pixelsPerSecond - timelineFlick.contentX
            y: 0
            width: Math.max(1, root.framePx)
            height: root.rulerHeight
            color: Theme.playheadBandColor
            z: 26
        }

        // Enlarged flat playhead cap rendered on top of the fixed ruler viewport.
        Canvas {
            id: playheadCap
            visible: root.clipCount > 0 && root.totalDurationMs > 0
            x: leftGutter.width + (root.positionMs / 1000.0) * root.pixelsPerSecond - timelineFlick.contentX - 6
            y: 0
            width: 13
            height: 11
            z: 30
            onPaint: {
                const ctx = getContext("2d")
                ctx.clearRect(0, 0, width, height)
                ctx.fillStyle = Theme.playheadColor
                ctx.beginPath()
                ctx.moveTo(0, 0)
                ctx.lineTo(13, 0)
                ctx.lineTo(13, 6)
                ctx.lineTo(6.5, 11)
                ctx.lineTo(0, 6)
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
        anchors.leftMargin: root.gutterWidth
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
