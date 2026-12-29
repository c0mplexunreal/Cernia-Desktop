import QtQuick
import "../theme"

Item {
    id: root
    property bool overlayEnabled: true
    visible: overlayEnabled &&
             appController.previewMode === "program" &&
             appController.selectedClipVisibleAtPlayhead &&
             !appController.isPlaying &&
             !appController.selectedClipIsCamera &&
             !appController.selectedClipIsAudio

    property bool snapCenterX: false
    property bool snapCenterY: false
    property string activeDragMode: ""
    property real dragStartX: 0
    property real dragStartY: 0
    property real dragOrigOffsetX: 0
    property real dragOrigOffsetY: 0
    property real dragOrigScale: 1.0
    property real dragStartDist: 1.0
    property real dragStartAngle: 0
    property real dragOrigRotation: 0

    readonly property var worldXform: appController.selectedClipWorldTransform
    readonly property real worldZScale: 1000.0 / Math.max(80.0, Math.min(4000.0, 1000.0 - (worldXform.offsetZ || 0)))
    readonly property real worldScale: (worldXform.scale || 1.0) * worldZScale
    readonly property real worldScaleY: (worldXform.scaleY || 1.0) * worldZScale
    readonly property real worldOffsetX: worldXform.offsetX || 0
    readonly property real worldOffsetY: worldXform.offsetY || 0
    readonly property real worldRotation: worldXform.rotationDeg || 0
    readonly property real worldSkewX: worldXform.skewX || 0
    readonly property real worldSkewY: worldXform.skewY || 0
    readonly property bool isNullLayer: appController.selectedClipIsNull
    readonly property real localZFactor: Math.max(0.1, worldZScale)

    readonly property real seqW: Math.max(1, appController.sequenceWidth)
    readonly property real seqH: Math.max(1, appController.sequenceHeight)
    readonly property real clipAspect: appController.selectedClipAspectRatio > 0 ? appController.selectedClipAspectRatio : (seqW / seqH)
    readonly property real clipScale: appController.selectedClipScale
    readonly property real clipScaleY: appController.selectedClipScaleY
    readonly property bool clipScaleLinked: appController.selectedClipScaleLinked
    readonly property real clipRotation: appController.selectedClipRotationDeg
    readonly property real clipPivotX: appController.selectedClipPivotX
    readonly property real clipPivotY: appController.selectedClipPivotY
    readonly property string clipBlendMode: appController.selectedClipBlendMode
    readonly property int nativeW: appController.selectedClipNativeWidth
    readonly property int nativeH: appController.selectedClipNativeHeight
    readonly property real clipOffsetX: appController.selectedClipOffsetX
    readonly property real clipOffsetY: appController.selectedClipOffsetY
    readonly property real clipOpacity: appController.selectedClipOpacity

    readonly property real mapX: width / seqW
    readonly property real mapY: height / seqH
    readonly property real fitW: nativeW > 0 && nativeH > 0 ? nativeW * mapX : Math.min(width, height * clipAspect)
    readonly property real fitH: nativeW > 0 && nativeH > 0 ? nativeH * mapY : Math.min(height, width / clipAspect)

    readonly property real boxW: Math.max(1, fitW * worldScale)
    readonly property real boxH: Math.max(1, fitH * worldScaleY)
    readonly property real boxCenterX: width * 0.5 + worldOffsetX * mapX
    readonly property real boxCenterY: height * 0.5 + worldOffsetY * mapY
    readonly property var skewMatrix: Qt.matrix4x4(
        1, Math.tan(worldSkewY * Math.PI / 180.0), 0, 0,
        Math.tan(worldSkewX * Math.PI / 180.0), 1, 0, 0,
        0, 0, 1, 0,
        0, 0, 0, 1)

    function beginMove(mouseArea, mouse) {
        appController.timelineModel.beginUndoGroup()
        const pt = mouseArea.mapToItem(root, mouse.x, mouse.y)
        root.dragStartX = pt.x
        root.dragStartY = pt.y
        root.dragOrigOffsetX = root.clipOffsetX
        root.dragOrigOffsetY = root.clipOffsetY
        root.snapCenterX = false
        root.snapCenterY = false
        root.activeDragMode = "move"
    }

    function updateMove(mouseArea, mouse) {
        if (!mouseArea.pressed || root.activeDragMode !== "move") return
        const pt = mouseArea.mapToItem(root, mouse.x, mouse.y)
        const dx = pt.x - root.dragStartX
        const dy = pt.y - root.dragStartY
        const zf = root.localZFactor
        let rawX = root.dragOrigOffsetX + dx / Math.max(0.0001, root.mapX * zf)
        let rawY = root.dragOrigOffsetY + dy / Math.max(0.0001, root.mapY * zf)
        if (Math.abs(rawX * root.mapX * zf) <= 8) {
            rawX = 0
            root.snapCenterX = true
        } else {
            root.snapCenterX = false
        }
        if (Math.abs(rawY * root.mapY * zf) <= 8) {
            rawY = 0
            root.snapCenterY = true
        } else {
            root.snapCenterY = false
        }
        rawX = Math.max(-1920, Math.min(1920, rawX))
        rawY = Math.max(-1080, Math.min(1080, rawY))
        appController.setSelectedLayerTransform(
            root.clipScale,
            root.clipScaleY,
            root.clipScaleLinked,
            rawX,
            rawY,
            root.clipRotation,
            root.clipPivotX,
            root.clipPivotY,
            root.clipOpacity,
            root.clipBlendMode,
            false)
    }

    function endMove() {
        root.snapCenterX = false
        root.snapCenterY = false
        root.activeDragMode = ""
        appController.timelineModel.endUndoGroup()
    }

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
        visible: !root.isNullLayer
        antialiasing: true
        x: root.boxCenterX - root.boxW * 0.5
        y: root.boxCenterY - root.boxH * 0.5
        width: root.boxW
        height: root.boxH
        color: "transparent"
        border.width: 1.5
        border.color: Theme.accent
        transform: [
            Rotation {
                origin.x: root.boxW * 0.5 + root.clipPivotX * root.mapX
                origin.y: root.boxH * 0.5 + root.clipPivotY * root.mapY
                angle: root.worldRotation
            },
            Matrix4x4 {
                matrix: root.skewMatrix
            }
        ]

        MouseArea {
            id: moveArea
            anchors.fill: parent
            hoverEnabled: true
            preventStealing: true
            cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor

            onPressed: (mouse) => root.beginMove(moveArea, mouse)
            onPositionChanged: (mouse) => root.updateMove(moveArea, mouse)
            onReleased: root.endMove()
            onCanceled: root.endMove()
            onDoubleClicked: {
                appController.setSelectedLayerTransform(
                    1.0,
                    1.0,
                    root.clipScaleLinked,
                    0.0,
                    0.0,
                    root.clipRotation,
                    root.clipPivotX,
                    root.clipPivotY,
                    root.clipOpacity,
                    root.clipBlendMode,
                    true)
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
                    const nextScaleY = root.clipScaleLinked
                        ? nextScale
                        : Math.max(0.1, Math.min(4.0, root.clipScaleY * (nextScale / Math.max(0.05, root.clipScale))))
                    appController.setSelectedLayerTransform(
                        nextScale,
                        nextScaleY,
                        root.clipScaleLinked,
                        root.clipOffsetX,
                        root.clipOffsetY,
                        root.clipRotation,
                        root.clipPivotX,
                        root.clipPivotY,
                        root.clipOpacity,
                        root.clipBlendMode,
                        false)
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
                    const nextScaleY = root.clipScaleLinked
                        ? nextScale
                        : Math.max(0.1, Math.min(4.0, root.clipScaleY * (nextScale / Math.max(0.05, root.clipScale))))
                    appController.setSelectedLayerTransform(
                        nextScale,
                        nextScaleY,
                        root.clipScaleLinked,
                        root.clipOffsetX,
                        root.clipOffsetY,
                        root.clipRotation,
                        root.clipPivotX,
                        root.clipPivotY,
                        root.clipOpacity,
                        root.clipBlendMode,
                        false)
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
                    const nextScaleY = root.clipScaleLinked
                        ? nextScale
                        : Math.max(0.1, Math.min(4.0, root.clipScaleY * (nextScale / Math.max(0.05, root.clipScale))))
                    appController.setSelectedLayerTransform(
                        nextScale,
                        nextScaleY,
                        root.clipScaleLinked,
                        root.clipOffsetX,
                        root.clipOffsetY,
                        root.clipRotation,
                        root.clipPivotX,
                        root.clipPivotY,
                        root.clipOpacity,
                        root.clipBlendMode,
                        false)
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
                    const nextScaleY = root.clipScaleLinked
                        ? nextScale
                        : Math.max(0.1, Math.min(4.0, root.clipScaleY * (nextScale / Math.max(0.05, root.clipScale))))
                    appController.setSelectedLayerTransform(
                        nextScale,
                        nextScaleY,
                        root.clipScaleLinked,
                        root.clipOffsetX,
                        root.clipOffsetY,
                        root.clipRotation,
                        root.clipPivotX,
                        root.clipPivotY,
                        root.clipOpacity,
                        root.clipBlendMode,
                        false)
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
            visible: Math.abs(root.clipPivotX) > 1 || Math.abs(root.clipPivotY) > 1 || root.activeDragMode === "rotate"
            x: transformBox.width * 0.5 + root.clipPivotX * root.mapX - 4
            y: transformBox.height * 0.5 + root.clipPivotY * root.mapY - 4
            width: 8
            height: 8
            radius: 4
            color: "transparent"
            border.width: 1
            border.color: Theme.accentText
            z: 6

            Rectangle {
                anchors.centerIn: parent
                width: 2
                height: 2
                radius: 1
                color: Theme.accentText
            }
        }

        Rectangle {
            x: transformBox.width * 0.5 - 0.5
            y: -22
            width: 1
            height: 22
            color: Theme.accent
            z: 3
        }

        Rectangle {
            id: rotateHandle
            x: transformBox.width * 0.5 - 5
            y: -32
            width: 10
            height: 10
            radius: 5
            color: Theme.accentText
            border.width: 1
            border.color: Theme.bgCanvas
            z: 6
            scale: rotateMouse.containsMouse || rotateMouse.pressed ? 1.25 : 1.0
            Behavior on scale { NumberAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }

            MouseArea {
                id: rotateMouse
                anchors.fill: parent
                hoverEnabled: true
                preventStealing: true
                cursorShape: Qt.PointingHandCursor

                onPressed: (mouse) => {
                    appController.timelineModel.beginUndoGroup()
                    const pivotPt = transformBox.mapToItem(root,
                        transformBox.width * 0.5 + root.clipPivotX * root.mapX,
                        transformBox.height * 0.5 + root.clipPivotY * root.mapY)
                    const pt = rotateMouse.mapToItem(root, mouse.x, mouse.y)
                    root.dragStartAngle = Math.atan2(pt.y - pivotPt.y, pt.x - pivotPt.x) * 180 / Math.PI
                    root.dragOrigRotation = root.clipRotation
                    root.activeDragMode = "rotate"
                }

                onPositionChanged: (mouse) => {
                    if (!pressed || root.activeDragMode !== "rotate") return
                    const pivotPt = transformBox.mapToItem(root,
                        transformBox.width * 0.5 + root.clipPivotX * root.mapX,
                        transformBox.height * 0.5 + root.clipPivotY * root.mapY)
                    const pt = rotateMouse.mapToItem(root, mouse.x, mouse.y)
                    const angle = Math.atan2(pt.y - pivotPt.y, pt.x - pivotPt.x) * 180 / Math.PI
                    let delta = angle - root.dragStartAngle
                    while (delta > 180) delta -= 360
                    while (delta < -180) delta += 360
                    let raw = root.dragOrigRotation + delta
                    const snapped = Math.round(raw / 45) * 45
                    if (Math.abs(raw - snapped) <= 3) raw = snapped
                    appController.setSelectedLayerTransform(
                        root.clipScale,
                        root.clipScaleY,
                        root.clipScaleLinked,
                        root.clipOffsetX,
                        root.clipOffsetY,
                        raw,
                        root.clipPivotX,
                        root.clipPivotY,
                        root.clipOpacity,
                        root.clipBlendMode,
                        false)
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

    Item {
        id: nullMarker
        visible: root.isNullLayer
        width: 36
        height: 36
        x: root.boxCenterX - width * 0.5
        y: root.boxCenterY - height * 0.5
        z: 5

        Canvas {
            anchors.fill: parent
            onPaint: {
                const ctx = getContext("2d")
                ctx.clearRect(0, 0, width, height)
                const cx = width * 0.5
                const cy = height * 0.5
                ctx.strokeStyle = Theme.accentText
                ctx.lineWidth = 1.5
                ctx.beginPath()
                ctx.moveTo(cx, cy - 13)
                ctx.lineTo(cx, cy + 13)
                ctx.moveTo(cx - 13, cy)
                ctx.lineTo(cx + 13, cy)
                ctx.stroke()
                ctx.fillStyle = "rgba(0, 0, 0, 0.28)"
                ctx.beginPath()
                ctx.moveTo(cx, cy - 10)
                ctx.lineTo(cx + 10, cy)
                ctx.lineTo(cx, cy + 10)
                ctx.lineTo(cx - 10, cy)
                ctx.closePath()
                ctx.fill()
                ctx.stroke()
            }
        }

        MouseArea {
            id: nullMoveArea
            anchors.fill: parent
            hoverEnabled: true
            preventStealing: true
            cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor

            onPressed: (mouse) => root.beginMove(nullMoveArea, mouse)
            onPositionChanged: (mouse) => root.updateMove(nullMoveArea, mouse)
            onReleased: root.endMove()
            onCanceled: root.endMove()
            onDoubleClicked: {
                appController.setSelectedLayerTransform(
                    root.clipScale,
                    root.clipScaleY,
                    root.clipScaleLinked,
                    0.0,
                    0.0,
                    root.clipRotation,
                    root.clipPivotX,
                    root.clipPivotY,
                    root.clipOpacity,
                    root.clipBlendMode,
                    true)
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
                : (root.activeDragMode === "rotate"
                    ? "Rot: " + Math.round(root.clipRotation) + "°"
                    : "Scale: " + Math.round(root.clipScale * 100) + "%")
        }
    }
}
