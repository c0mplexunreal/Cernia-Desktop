import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../theme"

Popup {
    id: root
    property string keyframeProp: ""
    property real x1: 0.0
    property real y1: 0.0
    property real x2: 1.0
    property real y2: 1.0
    property int activeHandle: 0

    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(440, Overlay.overlay ? Math.max(320, Overlay.overlay.width - 48) : 420)
    padding: 16
    modal: true
    dim: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    Overlay.modal: Rectangle {
        color: "#66000000"
    }

    readonly property real minY: -0.5
    readonly property real maxY: 1.5
    readonly property real padX: 22
    readonly property real padY: 18

    function handleX(v) {
        return padX + v * Math.max(1, curveCanvas.width - padX * 2)
    }

    function handleY(v) {
        const span = maxY - minY
        return curveCanvas.height - padY - ((v - minY) / span) * Math.max(1, curveCanvas.height - padY * 2)
    }

    function clamp(v, lo, hi) {
        return Math.max(lo, Math.min(hi, v))
    }

    function syncFromController() {
        const easing = appController.selectedKeyframeEasing(root.keyframeProp)
        root.x1 = easing.x1 !== undefined ? easing.x1 : 0.0
        root.y1 = easing.y1 !== undefined ? easing.y1 : 0.0
        root.x2 = easing.x2 !== undefined ? easing.x2 : 1.0
        root.y2 = easing.y2 !== undefined ? easing.y2 : 1.0
    }

    onAboutToShow: {
        root.activeHandle = 0
        root.syncFromController()
        curveCanvas.requestPaint()
    }
    onX1Changed: curveCanvas.requestPaint()
    onY1Changed: curveCanvas.requestPaint()
    onX2Changed: curveCanvas.requestPaint()
    onY2Changed: curveCanvas.requestPaint()

    background: Rectangle {
        color: Theme.bgPopover
        radius: Theme.radiusMd
        border.width: 1
        border.color: Theme.borderStrong
    }

    contentItem: ColumnLayout {
        spacing: 12

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Image {
                Layout.preferredWidth: 16
                Layout.preferredHeight: 16
                source: "qrc:/qt/qml/Cernia/resources/icons/ic_curve.svg"
                sourceSize.width: 32
                sourceSize.height: 32
            }

            Text {
                text: "EASING CURVE"
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontSizeSm
                font.weight: Font.DemiBold
                font.letterSpacing: 0.6
                color: Theme.accentText
            }

            Item { Layout.fillWidth: true }

            Text {
                text: "P1(" + root.x1.toFixed(2) + ", " + root.y1.toFixed(2) + ")  P2("
                    + root.x2.toFixed(2) + ", " + root.y2.toFixed(2) + ")"
                font.family: Theme.fontMono
                font.pixelSize: 11
                color: Theme.textMuted
            }

            AppButton {
                Layout.preferredWidth: 26
                Layout.preferredHeight: 26
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_close.svg"
                iconSize: 13
                variant: "ghost"
                tooltipText: "Close"
                onClicked: root.close()
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 260
            radius: Theme.radiusSm
            color: Theme.bgCanvas
            border.width: 1
            border.color: Theme.borderSubtle
            clip: true

            Canvas {
                id: curveCanvas
                anchors.fill: parent

                onPaint: {
                    const ctx = getContext("2d")
                    ctx.clearRect(0, 0, width, height)

                    const left = root.handleX(0)
                    const right = root.handleX(1)
                    const top1 = root.handleY(1)
                    const bot0 = root.handleY(0)
                    const fullTop = root.padY
                    const fullBot = height - root.padY

                    ctx.fillStyle = "rgba(255, 255, 255, 0.025)"
                    ctx.fillRect(left, top1, right - left, bot0 - top1)

                    ctx.lineWidth = 1
                    ctx.strokeStyle = "rgba(255, 255, 255, 0.06)"
                    for (let i = 0; i <= 8; ++i) {
                        const gx = left + (right - left) * i / 8
                        ctx.beginPath()
                        ctx.moveTo(gx, fullTop)
                        ctx.lineTo(gx, fullBot)
                        ctx.stroke()
                    }
                    for (let j = -1; j <= 5; ++j) {
                        const valY = j * 0.25
                        if (valY < root.minY || valY > root.maxY) continue
                        const gy = root.handleY(valY)
                        ctx.beginPath()
                        ctx.moveTo(left, gy)
                        ctx.lineTo(right, gy)
                        ctx.stroke()
                    }

                    ctx.strokeStyle = Theme.borderStrong
                    ctx.lineWidth = 1
                    ctx.strokeRect(left, top1, right - left, bot0 - top1)

                    ctx.strokeStyle = "rgba(255, 255, 255, 0.22)"
                    ctx.beginPath()
                    ctx.moveTo(left, bot0)
                    ctx.lineTo(right, top1)
                    ctx.stroke()

                    ctx.strokeStyle = "rgba(255, 255, 255, 0.45)"
                    ctx.lineWidth = 1.5
                    ctx.beginPath()
                    ctx.moveTo(left, bot0)
                    ctx.lineTo(root.handleX(root.x1), root.handleY(root.y1))
                    ctx.moveTo(right, top1)
                    ctx.lineTo(root.handleX(root.x2), root.handleY(root.y2))
                    ctx.stroke()

                    ctx.strokeStyle = Theme.accentText
                    ctx.lineWidth = 2.6
                    ctx.beginPath()
                    for (let s = 0; s <= 64; ++s) {
                        const t = s / 64
                        const u = 1 - t
                        const bx = 3 * u * u * t * root.x1 + 3 * u * t * t * root.x2 + t * t * t
                        const by = 3 * u * u * t * root.y1 + 3 * u * t * t * root.y2 + t * t * t
                        if (s === 0) ctx.moveTo(root.handleX(bx), root.handleY(by))
                        else ctx.lineTo(root.handleX(bx), root.handleY(by))
                    }
                    ctx.stroke()

                    const anchors = [left, bot0, right, top1]
                    for (let a = 0; a < 2; ++a) {
                        ctx.beginPath()
                        ctx.arc(anchors[a * 2], anchors[a * 2 + 1], 4, 0, Math.PI * 2)
                        ctx.fillStyle = Theme.textMuted
                        ctx.fill()
                    }

                    const handles = [root.x1, root.y1, root.x2, root.y2]
                    for (let h = 0; h < 2; ++h) {
                        const hx = root.handleX(handles[h * 2])
                        const hy = root.handleY(handles[h * 2 + 1])
                        ctx.beginPath()
                        ctx.arc(hx, hy, root.activeHandle === h + 1 ? 8 : 7, 0, Math.PI * 2)
                        ctx.fillStyle = root.activeHandle === h + 1 ? Theme.accentText : Theme.bgPopover
                        ctx.fill()
                        ctx.lineWidth = 2.2
                        ctx.strokeStyle = Theme.accentText
                        ctx.stroke()
                    }
                }

                onWidthChanged: requestPaint()
                onHeightChanged: requestPaint()

                MouseArea {
                    id: curveMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    preventStealing: true
                    cursorShape: Qt.PointingHandCursor

                    function pickHandle(mx, my) {
                        const d1 = Math.hypot(mx - root.handleX(root.x1), my - root.handleY(root.y1))
                        const d2 = Math.hypot(mx - root.handleX(root.x2), my - root.handleY(root.y2))
                        if (d1 <= d2 && d1 <= 26) return 1
                        if (d2 <= 26) return 2
                        return 0
                    }

                    onPressed: (mouse) => {
                        root.activeHandle = pickHandle(mouse.x, mouse.y)
                        curveCanvas.requestPaint()
                    }

                    onPositionChanged: (mouse) => {
                        if (!pressed || root.activeHandle === 0) return
                        const nx = root.clamp((mouse.x - root.padX) / Math.max(1, width - root.padX * 2), 0, 1)
                        const ny = root.clamp(
                            root.maxY - ((mouse.y - root.padY) / Math.max(1, height - root.padY * 2)) * (root.maxY - root.minY),
                            root.minY,
                            root.maxY)
                        if (root.activeHandle === 1) {
                            root.x1 = nx
                            root.y1 = ny
                        } else {
                            root.x2 = nx
                            root.y2 = ny
                        }
                        appController.setSelectedKeyframeEasing(root.keyframeProp, root.x1, root.y1, root.x2, root.y2)
                    }

                    onReleased: {
                        root.activeHandle = 0
                        curveCanvas.requestPaint()
                    }

                    onCanceled: {
                        root.activeHandle = 0
                        curveCanvas.requestPaint()
                    }
                }
            }
        }

        GridLayout {
            Layout.fillWidth: true
            columns: 3
            columnSpacing: 6
            rowSpacing: 6

            Repeater {
                model: [
                    { label: "Linear", tip: "Linear (0, 0, 1, 1)", x1: 0, y1: 0, x2: 1, y2: 1 },
                    { label: "Ease In", tip: "Ease In (0.42, 0, 1, 1)", x1: 0.42, y1: 0, x2: 1, y2: 1 },
                    { label: "Ease Out", tip: "Ease Out (0, 0, 0.58, 1)", x1: 0, y1: 0, x2: 0.58, y2: 1 },
                    { label: "Ease In-Out", tip: "Ease In-Out (0.42, 0, 0.58, 1)", x1: 0.42, y1: 0, x2: 0.58, y2: 1 },
                    { label: "Smooth", tip: "Smooth (0.25, 0.1, 0.25, 1)", x1: 0.25, y1: 0.1, x2: 0.25, y2: 1 },
                    { label: "Overshoot", tip: "Overshoot (0.22, 1.38, 0.36, 1)", x1: 0.22, y1: 1.38, x2: 0.36, y2: 1 }
                ]

                AppButton {
                    required property var modelData
                    Layout.fillWidth: true
                    implicitHeight: 30
                    text: modelData.label
                    tooltipText: modelData.tip
                    onClicked: {
                        root.x1 = modelData.x1
                        root.y1 = modelData.y1
                        root.x2 = modelData.x2
                        root.y2 = modelData.y2
                        appController.setSelectedKeyframeEasing(root.keyframeProp, root.x1, root.y1, root.x2, root.y2)
                        curveCanvas.requestPaint()
                    }
                }
            }
        }
    }
}
