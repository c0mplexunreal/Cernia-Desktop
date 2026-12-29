import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../theme"

Popup {
    id: root
    property string keyframeProp: ""
    property string easeType: "bezier"
    property real x1: 0.0
    property real y1: 0.0
    property real x2: 1.0
    property real y2: 1.0
    property real p1: 3.0
    property real p2: 0.5
    property bool reversed: false
    property bool overshootMode: false
    property int activeGroup: 0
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

    readonly property real minY: overshootMode ? -0.5 : 0.0
    readonly property real maxY: overshootMode ? 1.5 : 1.0
    readonly property real padX: 22
    readonly property real padY: 18

    readonly property var presets: [
        { label: "Linear", x1: 0.0, y1: 0.0, x2: 1.0, y2: 1.0 },
        { label: "Ease In", x1: 0.42, y1: 0.0, x2: 1.0, y2: 1.0 },
        { label: "Ease Out", x1: 0.0, y1: 0.0, x2: 0.58, y2: 1.0 },
        { label: "Ease In-Out", x1: 0.42, y1: 0.0, x2: 0.58, y2: 1.0 },
        { label: "Smooth", x1: 0.25, y1: 0.1, x2: 0.25, y2: 1.0 }
    ]

    readonly property var motionSpec: {
        if (root.easeType === "elastic") {
            return {
                p1: { label: "Freq", from: 1.0, to: 10.0, step: 0.5, decimals: 1 },
                p2: { label: "Decay", from: 1.0, to: 8.0, step: 0.5, decimals: 1 }
            }
        }
        if (root.easeType === "cycle") {
            return {
                p1: { label: "Cycles", from: 1.0, to: 12.0, step: 1.0, decimals: 0 },
                p2: { label: "Phase", from: 0.0, to: 1.0, step: 0.05, decimals: 2 }
            }
        }
        if (root.easeType === "random") {
            return {
                p1: { label: "Density", from: 2.0, to: 24.0, step: 1.0, decimals: 0 },
                p2: { label: "Seed", from: 1.0, to: 99.0, step: 1.0, decimals: 0 }
            }
        }
        return {
            p1: { label: "Bounces", from: 1.0, to: 8.0, step: 1.0, decimals: 0 },
            p2: { label: "Strength", from: 0.1, to: 1.0, step: 0.05, decimals: 2 }
        }
    }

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

    function saveSpec() {
        appController.setSelectedKeyframeEasingSpec(
            root.keyframeProp,
            root.easeType,
            root.x1,
            root.y1,
            root.x2,
            root.y2,
            root.p1,
            root.p2,
            root.reversed)
    }

    function selectEaseType(type) {
        if (root.easeType === type) return
        root.easeType = type
        if (type === "bezier") {
            root.activeGroup = 0
        } else if (type === "bounce") {
            root.activeGroup = 1
            root.p1 = 3.0
            root.p2 = 0.5
        } else if (type === "elastic") {
            root.activeGroup = 1
            root.p1 = 3.0
            root.p2 = 3.0
        } else if (type === "cycle") {
            root.activeGroup = 1
            root.p1 = 2.0
            root.p2 = 0.0
        } else if (type === "random") {
            root.activeGroup = 1
            root.p1 = 6.0
            root.p2 = 1.0
        } else {
            root.activeGroup = 2
            root.p1 = 5.0
            root.p2 = 0.5
        }
        root.saveSpec()
        curveCanvas.requestPaint()
    }

    function selectGroup(group) {
        if (group === 0) {
            if (root.easeType !== "bezier") root.selectEaseType("bezier")
        } else if (group === 1) {
            if (root.easeType !== "bounce" && root.easeType !== "elastic" &&
                root.easeType !== "cycle" && root.easeType !== "random") {
                root.selectEaseType("bounce")
            } else {
                root.activeGroup = 1
            }
        } else {
            if (root.easeType !== "steps" && root.easeType !== "steps_elastic") {
                root.selectEaseType("steps")
            } else {
                root.activeGroup = 2
            }
        }
    }

    function reverseCurve() {
        if (root.easeType === "bezier") {
            const oldX1 = root.x1
            const oldY1 = root.y1
            const oldX2 = root.x2
            const oldY2 = root.y2
            root.x1 = root.clamp(1.0 - oldX2, 0.0, 1.0)
            root.y1 = root.clamp(1.0 - oldY2, -2.0, 3.0)
            root.x2 = root.clamp(1.0 - oldX1, 0.0, 1.0)
            root.y2 = root.clamp(1.0 - oldY1, -2.0, 3.0)
        } else {
            root.reversed = !root.reversed
        }
        root.saveSpec()
        curveCanvas.requestPaint()
    }

    function syncFromController() {
        const easing = appController.selectedKeyframeEasing(root.keyframeProp)
        root.easeType = easing.type !== undefined ? easing.type : "bezier"
        root.x1 = easing.x1 !== undefined ? easing.x1 : 0.0
        root.y1 = easing.y1 !== undefined ? easing.y1 : 0.0
        root.x2 = easing.x2 !== undefined ? easing.x2 : 1.0
        root.y2 = easing.y2 !== undefined ? easing.y2 : 1.0
        root.p1 = easing.p1 !== undefined ? easing.p1 : 3.0
        root.p2 = easing.p2 !== undefined ? easing.p2 : 0.5
        root.reversed = easing.reversed !== undefined ? easing.reversed : false
        root.activeGroup = root.easeType === "bezier"
            ? 0
            : ((root.easeType === "steps" || root.easeType === "steps_elastic") ? 2 : 1)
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
    onEaseTypeChanged: curveCanvas.requestPaint()
    onP1Changed: curveCanvas.requestPaint()
    onP2Changed: curveCanvas.requestPaint()
    onReversedChanged: curveCanvas.requestPaint()
    onOvershootModeChanged: curveCanvas.requestPaint()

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
                text: "EASING GRAPH"
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontSizeSm
                font.weight: Font.DemiBold
                font.letterSpacing: 0.6
                color: Theme.accentText
            }

            Item { Layout.fillWidth: true }

            AppButton {
                Layout.preferredWidth: 26
                Layout.preferredHeight: 26
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_reverse.svg"
                iconSize: 13
                variant: "ghost"
                activeTone: root.reversed ? "accent" : ""
                tooltipText: "Reverse Curve"
                onClicked: root.reverseCurve()
            }

            AppButton {
                id: curveMenuButton
                Layout.preferredWidth: 26
                Layout.preferredHeight: 26
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_more.svg"
                iconSize: 13
                variant: "ghost"
                tooltipText: "Curve Options"
                onClicked: curveOptionsMenu.popup(curveMenuButton, curveMenuButton.width - curveOptionsMenu.width, curveMenuButton.height + 4)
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

        RowLayout {
            Layout.fillWidth: true
            spacing: 6

            AppButton {
                Layout.fillWidth: true
                implicitHeight: 30
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_curve.svg"
                iconSize: 13
                text: "Curve"
                activeTone: root.activeGroup === 0 ? "accent" : ""
                tooltipText: "Bezier Curve"
                onClicked: root.selectGroup(0)
            }

            AppButton {
                Layout.fillWidth: true
                implicitHeight: 30
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_bounce.svg"
                iconSize: 13
                text: "Motion"
                activeTone: root.activeGroup === 1 ? "accent" : ""
                tooltipText: "Spring and FX"
                onClicked: root.selectGroup(1)
            }

            AppButton {
                Layout.fillWidth: true
                implicitHeight: 30
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_steps.svg"
                iconSize: 13
                text: "Steps"
                activeTone: root.activeGroup === 2 ? "accent" : ""
                tooltipText: "Stepped Easing"
                onClicked: root.selectGroup(2)
            }
        }

        Rectangle {
            Layout.preferredWidth: 360
            Layout.preferredHeight: 270
            Layout.alignment: Qt.AlignHCenter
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
                    for (let j = 0; j <= 8; ++j) {
                        const valY = root.minY + (root.maxY - root.minY) * j / 8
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

                    const ys = appController.evalEasingPreview(
                        root.easeType, root.x1, root.y1, root.x2, root.y2,
                        root.p1, root.p2, root.reversed, 64)

                    if (root.easeType === "bezier") {
                        ctx.strokeStyle = "rgba(255, 255, 255, 0.45)"
                        ctx.lineWidth = 1.5
                        ctx.beginPath()
                        ctx.moveTo(left, bot0)
                        ctx.lineTo(root.handleX(root.x1), root.handleY(root.y1))
                        ctx.moveTo(right, top1)
                        ctx.lineTo(root.handleX(root.x2), root.handleY(root.y2))
                        ctx.stroke()
                    }

                    ctx.strokeStyle = Theme.accentText
                    ctx.lineWidth = 2.6
                    ctx.beginPath()
                    for (let s = 0; s <= 64; ++s) {
                        const t = s / 64
                        const y = ys[s] !== undefined ? ys[s] : 0
                        if (s === 0) ctx.moveTo(root.handleX(t), root.handleY(y))
                        else ctx.lineTo(root.handleX(t), root.handleY(y))
                    }
                    ctx.stroke()

                    ctx.fillStyle = Theme.textMuted
                    ctx.beginPath()
                    ctx.arc(left, bot0, 4, 0, Math.PI * 2)
                    ctx.fill()
                    ctx.beginPath()
                    ctx.arc(right, top1, 4, 0, Math.PI * 2)
                    ctx.fill()

                    if (root.easeType === "bezier") {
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
                        if (root.easeType !== "bezier") return 0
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
                        root.saveSpec()
                        curveCanvas.requestPaint()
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

        ColumnLayout {
            visible: root.activeGroup === 0
            Layout.fillWidth: true
            spacing: 8

            GridLayout {
                Layout.fillWidth: true
                columns: 3
                columnSpacing: 6
                rowSpacing: 6

                Repeater {
                    model: root.presets

                    AppButton {
                        required property var modelData
                        Layout.fillWidth: true
                        implicitHeight: 30
                        text: modelData.label
                        onClicked: {
                            root.easeType = "bezier"
                            root.activeGroup = 0
                            root.x1 = modelData.x1
                            root.y1 = modelData.y1
                            root.x2 = modelData.x2
                            root.y2 = modelData.y2
                            root.saveSpec()
                            curveCanvas.requestPaint()
                        }
                    }
                }
            }

            Text {
                text: "P1(" + root.x1.toFixed(2) + ", " + root.y1.toFixed(2) + ")  P2("
                    + root.x2.toFixed(2) + ", " + root.y2.toFixed(2) + ")"
                font.family: Theme.fontMono
                font.pixelSize: 11
                color: Theme.textMuted
            }
        }

        ColumnLayout {
            visible: root.activeGroup === 1
            Layout.fillWidth: true
            spacing: 8

            GridLayout {
                Layout.fillWidth: true
                columns: 4
                columnSpacing: 6
                rowSpacing: 6

                Repeater {
                    model: [
                        { label: "Bounce", type: "bounce" },
                        { label: "Elastic", type: "elastic" },
                        { label: "Cycle", type: "cycle" },
                        { label: "Random", type: "random" }
                    ]

                    AppButton {
                        required property var modelData
                        Layout.fillWidth: true
                        implicitHeight: 28
                        text: modelData.label
                        activeTone: root.easeType === modelData.type ? "accent" : ""
                        onClicked: root.selectEaseType(modelData.type)
                    }
                }
            }

            AppSlider {
                Layout.fillWidth: true
                labelWidth: 76
                label: root.motionSpec.p1.label
                from: root.motionSpec.p1.from
                to: root.motionSpec.p1.to
                stepSize: root.motionSpec.p1.step
                decimals: root.motionSpec.p1.decimals
                value: root.p1
                onEditStarted: appController.timelineModel.beginUndoGroup()
                onEditFinished: appController.timelineModel.endUndoGroup()
                onValueEdited: (v) => {
                    root.p1 = v
                    root.saveSpec()
                }
            }

            AppSlider {
                Layout.fillWidth: true
                labelWidth: 76
                label: root.motionSpec.p2.label
                from: root.motionSpec.p2.from
                to: root.motionSpec.p2.to
                stepSize: root.motionSpec.p2.step
                decimals: root.motionSpec.p2.decimals
                value: root.p2
                onEditStarted: appController.timelineModel.beginUndoGroup()
                onEditFinished: appController.timelineModel.endUndoGroup()
                onValueEdited: (v) => {
                    root.p2 = v
                    root.saveSpec()
                }
            }
        }

        ColumnLayout {
            visible: root.activeGroup === 2
            Layout.fillWidth: true
            spacing: 8

            RowLayout {
                Layout.fillWidth: true
                spacing: 6

                Repeater {
                    model: [
                        { label: "Steps", type: "steps" },
                        { label: "Steps Elastic", type: "steps_elastic" }
                    ]

                    AppButton {
                        required property var modelData
                        Layout.fillWidth: true
                        implicitHeight: 28
                        text: modelData.label
                        activeTone: root.easeType === modelData.type ? "accent" : ""
                        onClicked: root.selectEaseType(modelData.type)
                    }
                }
            }

            AppSlider {
                Layout.fillWidth: true
                labelWidth: 76
                label: "Steps"
                from: 2.0
                to: 20.0
                stepSize: 1.0
                decimals: 0
                value: root.p1
                onEditStarted: appController.timelineModel.beginUndoGroup()
                onEditFinished: appController.timelineModel.endUndoGroup()
                onValueEdited: (v) => {
                    root.p1 = v
                    root.saveSpec()
                }
            }

            AppSlider {
                visible: root.easeType === "steps_elastic"
                Layout.fillWidth: true
                labelWidth: 76
                label: "Elasticity"
                from: 0.1
                to: 1.0
                stepSize: 0.05
                decimals: 0
                displayMultiplier: 100.0
                suffix: "%"
                value: root.p2
                onEditStarted: appController.timelineModel.beginUndoGroup()
                onEditFinished: appController.timelineModel.endUndoGroup()
                onValueEdited: (v) => {
                    root.p2 = v
                    root.saveSpec()
                }
            }
        }
    }

    Menu {
        id: curveOptionsMenu
        width: 224
        padding: 4

        background: Rectangle {
            color: Theme.bgPopover
            radius: Theme.radiusSm
            border.width: 1
            border.color: Theme.borderStrong
        }

        delegate: MenuItem {
            id: curveMenuItem
            implicitHeight: 28
            font.family: Theme.fontSans
            font.pixelSize: Theme.fontSizeXs
            contentItem: Text {
                text: curveMenuItem.text
                font: curveMenuItem.font
                color: curveMenuItem.highlighted ? Theme.textPrimary : Theme.textSecondary
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
            }
            background: Rectangle {
                radius: Theme.radiusXs
                color: curveMenuItem.highlighted ? Theme.bgSurfaceHover : "transparent"
            }
        }

        MenuItem {
            text: (root.overshootMode ? "[ON] " : "[OFF] ") + "Overshoot (Exaggerated)"
            onTriggered: root.overshootMode = !root.overshootMode
        }
        MenuSeparator {
            contentItem: Rectangle {
                implicitHeight: 1
                color: Theme.borderSubtle
            }
        }
        MenuItem {
            text: "Copy Curve"
            onTriggered: appController.copyKeyframeEasing(root.keyframeProp)
        }
        MenuItem {
            text: "Paste Curve"
            enabled: appController.hasCopiedEasing
            onTriggered: {
                if (appController.pasteKeyframeEasing(root.keyframeProp)) root.syncFromController()
                curveCanvas.requestPaint()
            }
        }
        MenuItem {
            text: "Paste Curve to All Keyframes"
            enabled: appController.hasCopiedEasing
            onTriggered: {
                if (appController.pasteKeyframeEasingToAll(root.keyframeProp)) root.syncFromController()
                curveCanvas.requestPaint()
            }
        }
    }
}
