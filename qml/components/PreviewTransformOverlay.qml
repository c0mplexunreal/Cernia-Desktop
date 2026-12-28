import QtQuick
import "../theme"

Item {
    id: root
    visible: appController.previewMode === "program" && appController.selectedClipVisibleAtPlayhead && !appController.isPlaying

    property bool snapCenterX: false
    property bool snapCenterY: false
    property string activeDragMode: ""
    property real dragStartX: 0
    property real dragStartY: 0
    property real dragOrigOffsetX: 0
    property real dragOrigOffsetY: 0
    property real dragOrigScale: 1.0
    property real dragStartDist: 1.0

    readonly property real seqW: Math.max(1, appController.sequenceWidth)
    readonly property real seqH: Math.max(1, appController.sequenceHeight)
    readonly property real clipAspect: appController.selectedClipAspectRatio > 0 ? appController.selectedClipAspectRatio : (seqW / seqH)
    readonly property real clipScale: appController.selectedClipScale
    readonly property real clipOffsetX: appController.selectedClipOffsetX
    readonly property real clipOffsetY: appController.selectedClipOffsetY
    readonly property real clipOpacity: appController.selectedClipOpacity
    readonly property real clipVolume: appController.selectedClipVolume

    readonly property real fitW: Math.min(width, height * clipAspect)
    readonly property real fitH: Math.min(height, width / clipAspect)
    readonly property real mapX: width / seqW
    readonly property real mapY: height / seqH

    readonly property real boxW: fitW * clipScale
    readonly property real boxH: fitH * clipScale
    readonly property real boxCenterX: width * 0.5 + clipOffsetX * mapX
    readonly property real boxCenterY: height * 0.5 + clipOffsetY * mapY

    Rectangle {
        x: Math.round(root.width * 0.5)
        y: 0
        width: 1
        height: root.height
        color: Theme.accentText
        opacity: root.snapCenterX ? 0.85 : 0.0
        Behavior on opacity { NumberAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }
    }

    Rectangle {
        x: 0
        y: Math.round(root.height * 0.5)
        width: root.width
        height: 1
        color: Theme.accentText
        opacity: root.snapCenterY ? 0.85 : 0.0
        Behavior on opacity { NumberAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }
    }

    Rectangle {
        id: transformBox
        x: root.boxCenterX - root.boxW * 0.5
        y: root.boxCenterY - root.boxH * 0.5
        width: root.boxW
        height: root.boxH
        color: "transparent"
        border.width: 1.5
        border.color: Theme.accent

        MouseArea {
            id: moveArea
            anchors.fill: parent
            hoverEnabled: true
            preventStealing: true
            cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor

            onPressed: (mouse) => {
                appController.timelineModel.beginUndoGroup()
                const pt = moveArea.mapToItem(root, mouse.x, mouse.y)
                root.dragStartX = pt.x
                root.dragStartY = pt.y
                root.dragOrigOffsetX = root.clipOffsetX
                root.dragOrigOffsetY = root.clipOffsetY
                root.snapCenterX = false
                root.snapCenterY = false
                root.activeDragMode = "move"
            }
            onPositionChanged: (mouse) => {
                if (!pressed || root.activeDragMode !== "move") return
                const pt = moveArea.mapToItem(root, mouse.x, mouse.y)
                const dx = pt.x - root.dragStartX
                const dy = pt.y - root.dragStartY
                let rawX = root.dragOrigOffsetX + dx / Math.max(0.0001, root.mapX)
                let rawY = root.dragOrigOffsetY + dy / Math.max(0.0001, root.mapY)
                if (Math.abs(rawX * root.mapX) <= 8) {
                    rawX = 0
                    root.snapCenterX = true
                } else {
                    root.snapCenterX = false
                }
                if (Math.abs(rawY * root.mapY) <= 8) {
                    rawY = 0
                    root.snapCenterY = true
                } else {
                    root.snapCenterY = false
                }
                rawX = Math.max(-1920, Math.min(1920, rawX))
                rawY = Math.max(-1080, Math.min(1080, rawY))
                appController.setSelectedClipTransform(root.clipScale, rawX, rawY, root.clipOpacity, root.clipVolume, false)
            }
            onReleased: {
                root.snapCenterX = false
                root.snapCenterY = false
                root.activeDragMode = ""
                appController.timelineModel.endUndoGroup()
            }
            onCanceled: {
                root.snapCenterX = false
                root.snapCenterY = false
                root.activeDragMode = ""
                appController.timelineModel.endUndoGroup()
            }
            onDoubleClicked: {
                appController.setSelectedClipTransform(1.0, 0.0, 0.0, root.clipOpacity, root.clipVolume, true)
            }
        }

        Rectangle {
            id: handleNW
            x: -5
            y: -5
            width: 10
            height: 10
            radius: 5
            color: Theme.accentText
            border.width: 1
            border.color: Theme.bgCanvas
            scale: handleNWMouse.containsMouse || handleNWMouse.pressed ? 1.25 : 1.0
            Behavior on scale { NumberAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }

            MouseArea {
                id: handleNWMouse
                anchors.fill: parent
                hoverEnabled: true
                preventStealing: true
                cursorShape: Qt.SizeFDiagCursor
                onPressed: (mouse) => {
                    appController.timelineModel.beginUndoGroup()
                    const pt = handleNWMouse.mapToItem(root, mouse.x, mouse.y)
                    root.dragOrigScale = root.clipScale
                    root.dragStartDist = Math.max(12, Math.hypot(pt.x - root.boxCenterX, pt.y - root.boxCenterY))
                    root.activeDragMode = "scale"
                }
                onPositionChanged: (mouse) => {
                    if (!pressed || root.activeDragMode !== "scale") return
                    const pt = handleNWMouse.mapToItem(root, mouse.x, mouse.y)
                    const dist = Math.hypot(pt.x - root.boxCenterX, pt.y - root.boxCenterY)
                    let rawScale = root.dragOrigScale * (dist / Math.max(12, root.dragStartDist))
                    if (Math.abs(rawScale - 1.0) <= 0.025) rawScale = 1.0
                    const nextScale = Math.max(0.1, Math.min(4.0, rawScale))
                    appController.setSelectedClipTransform(nextScale, root.clipOffsetX, root.clipOffsetY, root.clipOpacity, root.clipVolume, false)
                }
                onReleased: {
                    root.activeDragMode = ""
                    appController.timelineModel.endUndoGroup()
                }
                onCanceled: {
                    root.activeDragMode = ""
                    appController.timelineModel.endUndoGroup()
                }
            }
        }

        Rectangle {
            id: handleNE
            x: transformBox.width - 5
            y: -5
            width: 10
            height: 10
            radius: 5
            color: Theme.accentText
            border.width: 1
            border.color: Theme.bgCanvas
            scale: handleNEMouse.containsMouse || handleNEMouse.pressed ? 1.25 : 1.0
            Behavior on scale { NumberAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }

            MouseArea {
                id: handleNEMouse
                anchors.fill: parent
                hoverEnabled: true
                preventStealing: true
                cursorShape: Qt.SizeBDiagCursor
                onPressed: (mouse) => {
                    appController.timelineModel.beginUndoGroup()
                    const pt = handleNEMouse.mapToItem(root, mouse.x, mouse.y)
                    root.dragOrigScale = root.clipScale
                    root.dragStartDist = Math.max(12, Math.hypot(pt.x - root.boxCenterX, pt.y - root.boxCenterY))
                    root.activeDragMode = "scale"
                }
                onPositionChanged: (mouse) => {
                    if (!pressed || root.activeDragMode !== "scale") return
                    const pt = handleNEMouse.mapToItem(root, mouse.x, mouse.y)
                    const dist = Math.hypot(pt.x - root.boxCenterX, pt.y - root.boxCenterY)
                    let rawScale = root.dragOrigScale * (dist / Math.max(12, root.dragStartDist))
                    if (Math.abs(rawScale - 1.0) <= 0.025) rawScale = 1.0
                    const nextScale = Math.max(0.1, Math.min(4.0, rawScale))
                    appController.setSelectedClipTransform(nextScale, root.clipOffsetX, root.clipOffsetY, root.clipOpacity, root.clipVolume, false)
                }
                onReleased: {
                    root.activeDragMode = ""
                    appController.timelineModel.endUndoGroup()
                }
                onCanceled: {
                    root.activeDragMode = ""
                    appController.timelineModel.endUndoGroup()
                }
            }
        }

        Rectangle {
            id: handleSW
            x: -5
            y: transformBox.height - 5
            width: 10
            height: 10
            radius: 5
            color: Theme.accentText
            border.width: 1
            border.color: Theme.bgCanvas
            scale: handleSWMouse.containsMouse || handleSWMouse.pressed ? 1.25 : 1.0
            Behavior on scale { NumberAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }

            MouseArea {
                id: handleSWMouse
                anchors.fill: parent
                hoverEnabled: true
                preventStealing: true
                cursorShape: Qt.SizeBDiagCursor
                onPressed: (mouse) => {
                    appController.timelineModel.beginUndoGroup()
                    const pt = handleSWMouse.mapToItem(root, mouse.x, mouse.y)
                    root.dragOrigScale = root.clipScale
                    root.dragStartDist = Math.max(12, Math.hypot(pt.x - root.boxCenterX, pt.y - root.boxCenterY))
                    root.activeDragMode = "scale"
                }
                onPositionChanged: (mouse) => {
                    if (!pressed || root.activeDragMode !== "scale") return
                    const pt = handleSWMouse.mapToItem(root, mouse.x, mouse.y)
                    const dist = Math.hypot(pt.x - root.boxCenterX, pt.y - root.boxCenterY)
                    let rawScale = root.dragOrigScale * (dist / Math.max(12, root.dragStartDist))
                    if (Math.abs(rawScale - 1.0) <= 0.025) rawScale = 1.0
                    const nextScale = Math.max(0.1, Math.min(4.0, rawScale))
                    appController.setSelectedClipTransform(nextScale, root.clipOffsetX, root.clipOffsetY, root.clipOpacity, root.clipVolume, false)
                }
                onReleased: {
                    root.activeDragMode = ""
                    appController.timelineModel.endUndoGroup()
                }
                onCanceled: {
                    root.activeDragMode = ""
                    appController.timelineModel.endUndoGroup()
                }
            }
        }

        Rectangle {
            id: handleSE
            x: transformBox.width - 5
            y: transformBox.height - 5
            width: 10
            height: 10
            radius: 5
            color: Theme.accentText
            border.width: 1
            border.color: Theme.bgCanvas
            scale: handleSEMouse.containsMouse || handleSEMouse.pressed ? 1.25 : 1.0
            Behavior on scale { NumberAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }

            MouseArea {
                id: handleSEMouse
                anchors.fill: parent
                hoverEnabled: true
                preventStealing: true
                cursorShape: Qt.SizeFDiagCursor
                onPressed: (mouse) => {
                    appController.timelineModel.beginUndoGroup()
                    const pt = handleSEMouse.mapToItem(root, mouse.x, mouse.y)
                    root.dragOrigScale = root.clipScale
                    root.dragStartDist = Math.max(12, Math.hypot(pt.x - root.boxCenterX, pt.y - root.boxCenterY))
                    root.activeDragMode = "scale"
                }
                onPositionChanged: (mouse) => {
                    if (!pressed || root.activeDragMode !== "scale") return
                    const pt = handleSEMouse.mapToItem(root, mouse.x, mouse.y)
                    const dist = Math.hypot(pt.x - root.boxCenterX, pt.y - root.boxCenterY)
                    let rawScale = root.dragOrigScale * (dist / Math.max(12, root.dragStartDist))
                    if (Math.abs(rawScale - 1.0) <= 0.025) rawScale = 1.0
                    const nextScale = Math.max(0.1, Math.min(4.0, rawScale))
                    appController.setSelectedClipTransform(nextScale, root.clipOffsetX, root.clipOffsetY, root.clipOpacity, root.clipVolume, false)
                }
                onReleased: {
                    root.activeDragMode = ""
                    appController.timelineModel.endUndoGroup()
                }
                onCanceled: {
                    root.activeDragMode = ""
                    appController.timelineModel.endUndoGroup()
                }
            }
        }
    }

    Rectangle {
        visible: root.activeDragMode !== ""
        x: 8
        y: 8
        width: hudText.implicitWidth + 16
        height: hudText.implicitHeight + 10
        radius: Theme.radiusXs
        color: Theme.bgPopover
        border.width: 1
        border.color: Theme.borderStrong

        Text {
            id: hudText
            anchors.centerIn: parent
            color: Theme.textPrimary
            font.family: Theme.fontMono
            font.pixelSize: 11
            text: root.activeDragMode === "move"
                ? "X: " + Math.round(root.clipOffsetX) + "  Y: " + Math.round(root.clipOffsetY)
                : "Scale: " + Math.round(root.clipScale * 100) + "%"
        }
    }
}
