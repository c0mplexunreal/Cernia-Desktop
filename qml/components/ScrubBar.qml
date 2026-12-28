import QtQuick
import "../theme"

Item {
    id: root
    property real valueMs: 0
    property real durationMs: 0
    property bool enabled: durationMs > 0

    signal seekRequested(real ms)

    implicitHeight: 24
    implicitWidth: 220

    readonly property real ratio: durationMs > 0 ? Math.max(0, Math.min(1, valueMs / durationMs)) : 0

    Rectangle {
        id: track
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        height: 4
        radius: 2
        color: Theme.scrubTrackBg
        border.width: 1
        border.color: Theme.borderSubtle

        Rectangle {
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            width: Math.max(0, parent.width * root.ratio)
            radius: 2
            color: root.enabled ? Theme.accent : Theme.textDisabled
        }
    }

    Rectangle {
        id: thumb
        width: 10
        height: 14
        radius: 2
        anchors.verticalCenter: parent.verticalCenter
        x: Math.max(0, Math.min(root.width - width, root.width * root.ratio - width * 0.5))
        color: root.enabled ? Theme.textPrimary : Theme.bgDisabled
        border.width: 1
        border.color: root.enabled ? (scrubMouse.pressed || scrubMouse.containsMouse ? Theme.accent : Theme.borderStrong) : Theme.borderSubtle
        scale: !root.enabled ? 1.0 : (scrubMouse.pressed ? 1.15 : (scrubMouse.containsMouse ? 1.08 : 1.0))
        Behavior on scale { NumberAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }
        Behavior on border.color { ColorAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }
    }

    MouseArea {
        id: scrubMouse
        anchors.fill: parent
        enabled: root.enabled
        hoverEnabled: true
        cursorShape: root.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor

        function emitSeek(mouseX) {
            if (root.durationMs <= 0 || width <= 0)
                return
            const clamped = Math.max(0, Math.min(1, mouseX / width))
            root.seekRequested(clamped * root.durationMs)
        }

        onPressed: (mouse) => emitSeek(mouse.x)
        onPositionChanged: (mouse) => {
            if (pressed)
                emitSeek(mouse.x)
        }
    }
}
