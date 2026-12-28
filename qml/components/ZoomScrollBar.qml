import QtQuick
import "../theme"

Rectangle {
    id: root
    property real horizonMs: 30000
    property real contentX: 0
    property real viewportWidth: 400
    property real pixelsPerSecond: 32.0
    property real minPps: 2.0
    property real maxPps: 1440.0

    signal panRequested(real newContentX)
    signal zoomWindowRequested(real newPps, real newContentX)

    implicitHeight: Theme.zoomBarHeight
    color: Theme.zoomTrackBg

    readonly property real safeHorizonMs: Math.max(1000, isFinite(horizonMs) ? horizonMs : 30000)
    readonly property real safeMinPps: Math.max(0.5, isFinite(minPps) ? minPps : 2.0)
    readonly property real safeMaxPps: Math.max(safeMinPps + 1.0, isFinite(maxPps) ? maxPps : 1440.0)
    readonly property real safePps: Math.max(safeMinPps, Math.min(safeMaxPps, isFinite(pixelsPerSecond) ? pixelsPerSecond : 32.0))
    readonly property real safeViewW: Math.max(1, isFinite(viewportWidth) ? viewportWidth : 400)
    readonly property real canvasW: Math.max(safeViewW, (safeHorizonMs / 1000.0) * safePps)
    readonly property real maxScrollPx: Math.max(0, canvasW - safeViewW)

    readonly property real visStartMs: Math.max(0, (contentX / safePps) * 1000.0)
    readonly property real visSpanMs: Math.min(safeHorizonMs, (safeViewW / safePps) * 1000.0)
    readonly property real visEndMs: Math.min(safeHorizonMs, visStartMs + visSpanMs)

    readonly property real trackW: Math.max(1, width - 2)
    readonly property real rawFracW: Math.max(0.0, Math.min(1.0, visSpanMs / safeHorizonMs))
    readonly property real thumbW: Math.min(trackW, Math.max(20, rawFracW * trackW))
    readonly property real maxThumbX: Math.max(0, trackW - thumbW)
    readonly property real scrollFrac: maxScrollPx > 0.5 ? Math.max(0.0, Math.min(1.0, contentX / maxScrollPx)) : 0.0
    readonly property real thumbX: 1 + scrollFrac * maxThumbX
    readonly property int gripW: thumbW < 28 ? 6 : 8

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: 1
        color: Theme.borderSubtle
    }

    Rectangle {
        id: thumb
        x: Math.max(1, Math.min(root.width - 1 - width, root.thumbX))
        y: 2
        width: root.thumbW
        height: Math.max(10, root.height - 4)
        radius: 3
        border.width: 1
        border.color: panArea.pressed || leftGrip.pressed || rightGrip.pressed
            ? Theme.accent
            : (panArea.containsMouse || leftGrip.containsMouse || rightGrip.containsMouse ? Theme.accentBorder : Theme.borderStrong)
        color: panArea.pressed || leftGrip.pressed || rightGrip.pressed
            ? Theme.zoomThumbHover
            : (panArea.containsMouse || leftGrip.containsMouse || rightGrip.containsMouse ? Theme.zoomThumbHover : Theme.zoomThumbBg)
        Behavior on color { ColorAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }
        Behavior on border.color { ColorAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }

        MouseArea {
            id: panArea
            anchors.fill: parent
            anchors.leftMargin: root.gripW
            anchors.rightMargin: root.gripW
            hoverEnabled: true
            cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
            property real pressX: 0
            property real startContentX: 0

            onPressed: (mouse) => {
                pressX = mapToItem(root, mouse.x, 0).x
                startContentX = root.contentX
            }
            onPositionChanged: (mouse) => {
                if (!pressed) return
                const curX = mapToItem(root, mouse.x, 0).x
                const dx = curX - pressX
                if (root.maxThumbX <= 0.5 || root.maxScrollPx <= 0.5) return
                const nextContentX = startContentX + (dx / root.maxThumbX) * root.maxScrollPx
                root.panRequested(Math.max(0, Math.min(root.maxScrollPx, nextContentX)))
            }
        }

        MouseArea {
            id: leftGrip
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            width: root.gripW
            hoverEnabled: true
            cursorShape: Qt.SizeHorCursor
            property real fixedEndMs: 0

            onPressed: { fixedEndMs = root.visEndMs }
            onPositionChanged: (mouse) => {
                if (!pressed) return
                const px = Math.max(0, Math.min(root.trackW, mapToItem(root, mouse.x, 0).x))
                const nextStartMs = Math.max(0, Math.min(fixedEndMs - 100, (px / root.trackW) * root.safeHorizonMs))
                const spanSec = Math.max(0.1, (fixedEndMs - nextStartMs) / 1000.0)
                const nextPps = Math.max(root.safeMinPps, Math.min(root.safeMaxPps, root.safeViewW / spanSec))
                const actualSpanMs = (root.safeViewW / nextPps) * 1000.0
                const nextMaxScroll = Math.max(0, (root.safeHorizonMs / 1000.0) * nextPps - root.safeViewW)
                const nextContentX = Math.max(0, Math.min(nextMaxScroll, ((fixedEndMs - actualSpanMs) / 1000.0) * nextPps))
                root.zoomWindowRequested(nextPps, nextContentX)
            }

            Rectangle {
                anchors.centerIn: parent
                width: 2
                height: 7
                radius: 1
                color: leftGrip.containsMouse || leftGrip.pressed ? Theme.accentText : Theme.textSecondary
            }
        }

        MouseArea {
            id: rightGrip
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            width: root.gripW
            hoverEnabled: true
            cursorShape: Qt.SizeHorCursor
            property real fixedStartMs: 0

            onPressed: { fixedStartMs = root.visStartMs }
            onPositionChanged: (mouse) => {
                if (!pressed) return
                const px = Math.max(0, Math.min(root.trackW, mapToItem(root, mouse.x, 0).x))
                const nextEndMs = Math.max(fixedStartMs + 100, Math.min(root.safeHorizonMs, (px / root.trackW) * root.safeHorizonMs))
                const spanSec = Math.max(0.1, (nextEndMs - fixedStartMs) / 1000.0)
                const nextPps = Math.max(root.safeMinPps, Math.min(root.safeMaxPps, root.safeViewW / spanSec))
                const nextMaxScroll = Math.max(0, (root.safeHorizonMs / 1000.0) * nextPps - root.safeViewW)
                const nextContentX = Math.max(0, Math.min(nextMaxScroll, (fixedStartMs / 1000.0) * nextPps))
                root.zoomWindowRequested(nextPps, nextContentX)
            }

            Rectangle {
                anchors.centerIn: parent
                width: 2
                height: 7
                radius: 1
                color: rightGrip.containsMouse || rightGrip.pressed ? Theme.accentText : Theme.textSecondary
            }
        }
    }
}
