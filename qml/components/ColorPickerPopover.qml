import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../theme"

ColumnLayout {
    id: root

    property string label: "Color"
    property string colorValue: "#ffffff"
    property bool allowTransparent: false
    property real hue: 0
    property real sat: 0
    property real val: 1
    property real alpha: 1
    property bool dragging: false
    property string keyframeProp: ""
    property int kfRev: 0

    signal editStarted()
    signal editFinished()
    signal colorEdited(string hexColor, bool commit)

    readonly property color solidColor: Qt.hsva(root.hue / 360, root.sat, root.val, 1)
    readonly property bool hasKfAt: kfRev >= 0 && keyframeProp.length > 0 && appController.selectedHasKeyframeAt(keyframeProp)
    readonly property bool hasAnyKf: kfRev >= 0 && keyframeProp.length > 0 && appController.selectedHasAnyKeyframe(keyframeProp)

    spacing: 2

    Connections {
        target: appController
        enabled: root.keyframeProp.length > 0
        function onSelectedClipInfoChanged() { root.kfRev += 1 }
        function onPlaybackChanged() { root.kfRev += 1 }
    }

    function clamp01(v) {
        return Math.max(0, Math.min(1, v))
    }

    function hex2(v) {
        const s = Math.round(Math.max(0, Math.min(255, v))).toString(16)
        return s.length < 2 ? "0" + s : s
    }

    function hsvaToHex(h, s, v, a) {
        const c = Qt.hsva(h / 360, s, v, 1)
        const rgb = hex2(c.r * 255) + hex2(c.g * 255) + hex2(c.b * 255)
        if (allowTransparent && a < 0.02) return "transparent"
        if (a >= 0.995) return "#" + rgb
        return "#" + hex2(a * 255) + rgb
    }

    function syncFromValue() {
        if (colorValue === "transparent") {
            root.alpha = 0
            root.sat = 0
            root.val = 0
            return
        }
        const c = Qt.color(colorValue)
        if (!c.valid) return
        const h = c.hsvHue
        root.hue = (isNaN(h) || h < 0) ? 0 : h * 360
        root.sat = clamp01(c.hsvSaturation)
        root.val = clamp01(c.hsvValue)
        root.alpha = clamp01(c.a)
    }

    function syncFromHex(hex) {
        if (hex === "transparent") {
            root.alpha = 0
            return
        }
        const c = Qt.color(hex)
        if (!c.valid) return
        const h = c.hsvHue
        root.hue = (isNaN(h) || h < 0) ? 0 : h * 360
        root.sat = clamp01(c.hsvSaturation)
        root.val = clamp01(c.hsvValue)
        root.alpha = clamp01(c.a)
    }

    function normalizedHex(text) {
        let s = text.trim().toLowerCase()
        if (s === "transparent" && root.allowTransparent) return "transparent"
        if (!/^#([0-9a-f]{3}|[0-9a-f]{6}|[0-9a-f]{8})$/.test(s)) return ""
        if (s.length === 4) s = "#" + s[1] + s[1] + s[2] + s[2] + s[3] + s[3]
        return s
    }

    function applyHex(text, commit) {
        const hex = normalizedHex(text)
        if (hex.length === 0) return false
        syncFromHex(hex)
        root.colorEdited(hex, commit)
        return true
    }

    function emitCurrent(commit) {
        root.colorEdited(hsvaToHex(root.hue, root.sat, root.val, root.alpha), commit)
    }

    function setSv(nx, ny) {
        root.sat = clamp01(nx)
        root.val = clamp01(1 - ny)
    }

    function paintCheckerRounded(ctx, w, h, size, radius) {
        ctx.save()
        const r = Math.min(radius, w * 0.5, h * 0.5)
        ctx.beginPath()
        ctx.moveTo(r, 0)
        ctx.arcTo(w, 0, w, h, r)
        ctx.arcTo(w, h, 0, h, r)
        ctx.arcTo(0, h, 0, 0, r)
        ctx.arcTo(0, 0, w, 0, r)
        ctx.closePath()
        ctx.clip()
        paintChecker(ctx, w, h, size)
        ctx.restore()
    }

    function paintChecker(ctx, w, h, size) {
        for (let y = 0; y < h; y += size) {
            for (let x = 0; x < w; x += size) {
                const odd = (Math.floor(x / size) + Math.floor(y / size)) % 2 === 1
                ctx.fillStyle = odd ? Theme.checkerLight : Theme.checkerDark
                ctx.fillRect(x, y, size, size)
            }
        }
    }

    onColorValueChanged: {
        if (!root.dragging) syncFromValue()
    }

    Component.onCompleted: syncFromValue()

    RowLayout {
        id: topRow
        Layout.fillWidth: true
        spacing: Theme.spaceSm

        Text {
            text: root.label
            font.family: Theme.fontSans
            font.pixelSize: Theme.fontSizeXs
            color: Theme.textSecondary
        }

        Item { Layout.fillWidth: true }

        Text {
            text: root.colorValue
            font.family: Theme.fontMono
            font.pixelSize: 11
            color: Theme.textMuted
        }

        Item {
            id: swatch
            Layout.preferredWidth: 40
            Layout.preferredHeight: 24

            Canvas {
                id: swatchChecker
                anchors.fill: parent
                anchors.margins: 1
                onPaint: {
                    const ctx = getContext("2d")
                    ctx.clearRect(0, 0, width, height)
                    root.paintCheckerRounded(ctx, width, height, 5, Math.max(1, Theme.radiusXs - 1))
                }
                onWidthChanged: requestPaint()
                onHeightChanged: requestPaint()
            }

            Rectangle {
                anchors.fill: parent
                anchors.margins: 1
                radius: Math.max(1, Theme.radiusXs - 1)
                color: root.colorValue
                antialiasing: true
            }

            Rectangle {
                anchors.fill: parent
                radius: Theme.radiusXs
                color: "transparent"
                border.width: 1
                border.color: Theme.borderStrong
                antialiasing: true
            }

            Connections {
                target: root
                function onColorValueChanged() { swatchChecker.requestPaint() }
            }

            MouseArea {
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: colorPopup.opened ? colorPopup.close() : colorPopup.open()
            }
        }

        AppButton {
            visible: root.keyframeProp.length > 0
            Layout.preferredWidth: 26
            Layout.preferredHeight: 26
            iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_keyframe.svg"
            iconSize: 14
            variant: "ghost"
            activeTone: root.hasKfAt ? "accent" : (root.hasAnyKf ? "warn" : "")
            tooltipText: root.hasKfAt ? "Remove Keyframe" : "Add Keyframe"
            onClicked: appController.toggleSelectedKeyframe(root.keyframeProp)
        }
    }

    RowLayout {
        visible: root.keyframeProp.length > 0 && root.hasAnyKf
        Layout.fillWidth: true
        spacing: 4

        Item { Layout.fillWidth: true }

        AppButton {
            implicitWidth: 26
            implicitHeight: 26
            text: "<"
            variant: "ghost"
            tooltipText: "Previous Keyframe"
            onClicked: appController.jumpSelectedPrevKeyframe(root.keyframeProp)
        }

        AppButton {
            implicitHeight: 26
            iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_curve.svg"
            iconSize: 13
            text: "Curve"
            variant: "ghost"
            tooltipText: "Easing Curve"
            onClicked: easingPopover.opened ? easingPopover.close() : easingPopover.open()
        }

        AppButton {
            implicitWidth: 26
            implicitHeight: 26
            text: ">"
            variant: "ghost"
            tooltipText: "Next Keyframe"
            onClicked: appController.jumpSelectedNextKeyframe(root.keyframeProp)
        }
    }

    EasingCurvePopover {
        id: easingPopover
        keyframeProp: root.keyframeProp
    }

    Popup {
        id: colorPopup
        width: 280
        padding: 12
        x: root.width - width
        y: root.height + 4
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        onAboutToShow: {
            root.dragging = false
            root.syncFromValue()
        }

        background: Rectangle {
            color: Theme.bgPopover
            radius: Theme.radiusSm
            border.width: 1
            border.color: Theme.borderStrong
        }

        contentItem: ColumnLayout {
            spacing: 8

            Rectangle {
                id: svSquare
                Layout.fillWidth: true
                Layout.preferredHeight: 140
                radius: Theme.radiusXs
                clip: true
                color: Qt.hsva(root.hue / 360, 1, 1, 1)

                Rectangle {
                    anchors.fill: parent
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0; color: "#ffffffff" }
                        GradientStop { position: 1; color: "#00ffffff" }
                    }
                }

                Rectangle {
                    anchors.fill: parent
                    gradient: Gradient {
                        GradientStop { position: 0; color: "#00000000" }
                        GradientStop { position: 1; color: "#ff000000" }
                    }
                }

                Rectangle {
                    width: 12
                    height: 12
                    radius: 6
                    color: "transparent"
                    border.width: 2
                    border.color: Theme.accentText
                    x: root.sat * (svSquare.width - width)
                    y: (1 - root.val) * (svSquare.height - height)
                }

                MouseArea {
                    anchors.fill: parent
                    preventStealing: true
                    hoverEnabled: true
                    cursorShape: Qt.CrossCursor

                    onPressed: (mouse) => {
                        root.dragging = true
                        root.editStarted()
                        root.setSv(mouse.x / svSquare.width, mouse.y / svSquare.height)
                        root.emitCurrent(false)
                    }
                    onPositionChanged: (mouse) => {
                        if (!pressed) return
                        root.setSv(mouse.x / svSquare.width, mouse.y / svSquare.height)
                        root.emitCurrent(false)
                    }
                    onReleased: (mouse) => {
                        root.setSv(mouse.x / svSquare.width, mouse.y / svSquare.height)
                        root.emitCurrent(false)
                        root.dragging = false
                        root.editFinished()
                    }
                    onCanceled: {
                        root.dragging = false
                        root.editFinished()
                    }
                }
            }

            Item {
                id: hueStrip
                Layout.fillWidth: true
                Layout.preferredHeight: 14

                Rectangle {
                    anchors.fill: parent
                    radius: 3
                    clip: true
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.0; color: "#ff0000" }
                        GradientStop { position: 0.1666; color: "#ffff00" }
                        GradientStop { position: 0.3333; color: "#00ff00" }
                        GradientStop { position: 0.5; color: "#00ffff" }
                        GradientStop { position: 0.6666; color: "#0000ff" }
                        GradientStop { position: 0.8333; color: "#ff00ff" }
                        GradientStop { position: 1.0; color: "#ff0000" }
                    }
                }

                Rectangle {
                    width: 4
                    height: 16
                    radius: 2
                    color: Theme.accentText
                    border.width: 1
                    border.color: Theme.bgCanvas
                    anchors.verticalCenter: parent.verticalCenter
                    x: Math.max(0, Math.min(hueStrip.width - width, (root.hue / 360) * hueStrip.width - width * 0.5))
                }

                MouseArea {
                    anchors.fill: parent
                    preventStealing: true
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor

                    function updateHue(mouseX) {
                        root.hue = Math.max(0, Math.min(359.999, (mouseX / Math.max(1, hueStrip.width)) * 360))
                    }

                    onPressed: (mouse) => {
                        root.dragging = true
                        root.editStarted()
                        updateHue(mouse.x)
                        root.emitCurrent(false)
                    }
                    onPositionChanged: (mouse) => {
                        if (!pressed) return
                        updateHue(mouse.x)
                        root.emitCurrent(false)
                    }
                    onReleased: (mouse) => {
                        updateHue(mouse.x)
                        root.emitCurrent(false)
                        root.dragging = false
                        root.editFinished()
                    }
                    onCanceled: {
                        root.dragging = false
                        root.editFinished()
                    }
                }
            }

            Item {
                id: alphaStrip
                Layout.fillWidth: true
                Layout.preferredHeight: 14

                Rectangle {
                    anchors.fill: parent
                    radius: 3
                    clip: true
                    color: "transparent"

                    Canvas {
                        id: alphaChecker
                        anchors.fill: parent
                        onPaint: {
                            const ctx = getContext("2d")
                            ctx.clearRect(0, 0, width, height)
                            root.paintCheckerRounded(ctx, width, height, 5, 3)
                        }
                        onWidthChanged: requestPaint()
                        onHeightChanged: requestPaint()
                    }

                    Rectangle {
                        anchors.fill: parent
                        gradient: Gradient {
                            orientation: Gradient.Horizontal
                            GradientStop {
                                position: 0
                                color: Qt.rgba(root.solidColor.r, root.solidColor.g, root.solidColor.b, 0)
                            }
                            GradientStop {
                                position: 1
                                color: Qt.rgba(root.solidColor.r, root.solidColor.g, root.solidColor.b, 1)
                            }
                        }
                    }
                }

                Rectangle {
                    width: 4
                    height: 16
                    radius: 2
                    color: Theme.accentText
                    border.width: 1
                    border.color: Theme.bgCanvas
                    anchors.verticalCenter: parent.verticalCenter
                    x: Math.max(0, Math.min(alphaStrip.width - width, root.alpha * alphaStrip.width - width * 0.5))
                }

                MouseArea {
                    anchors.fill: parent
                    preventStealing: true
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor

                    function updateAlpha(mouseX) {
                        root.alpha = clamp01(mouseX / Math.max(1, alphaStrip.width))
                    }

                    onPressed: (mouse) => {
                        root.dragging = true
                        root.editStarted()
                        updateAlpha(mouse.x)
                        root.emitCurrent(false)
                    }
                    onPositionChanged: (mouse) => {
                        if (!pressed) return
                        updateAlpha(mouse.x)
                        root.emitCurrent(false)
                    }
                    onReleased: (mouse) => {
                        updateAlpha(mouse.x)
                        root.emitCurrent(false)
                        root.dragging = false
                        root.editFinished()
                    }
                    onCanceled: {
                        root.dragging = false
                        root.editFinished()
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 6

                Text {
                    text: "HEX"
                    font.family: Theme.fontMono
                    font.pixelSize: 9
                    color: Theme.textMuted
                }

                TextField {
                    id: hexField
                    Layout.fillWidth: true
                    Layout.preferredHeight: 24
                    padding: 4
                    selectByMouse: true
                    color: Theme.textPrimary
                    selectionColor: Theme.accentSoft
                    selectedTextColor: Theme.textPrimary
                    font.family: Theme.fontMono
                    font.pixelSize: Theme.fontSizeXs

                    background: Rectangle {
                        color: Theme.bgRecessed
                        radius: Theme.radiusXs
                        border.width: 1
                        border.color: hexField.activeFocus ? Theme.accent : Theme.borderSubtle
                    }

                    Binding {
                        target: hexField
                        property: "text"
                        value: root.colorValue
                        when: !hexField.activeFocus
                    }

                    onEditingFinished: {
                        if (!root.applyHex(text, true)) text = root.colorValue
                    }
                }
            }

            GridLayout {
                Layout.fillWidth: true
                columns: 8
                columnSpacing: 6
                rowSpacing: 6

                Repeater {
                    model: [
                        "#ffffff", "#d4d4d8", "#71717a", "#09090b",
                        "#ef4444", "#f97316", "#facc15", "#84cc16",
                        "#22c55e", "#14b8a6", "#38bdf8", "#3b82f6",
                        "#6366f1", "#a855f7", "#ec4899",
                        root.allowTransparent ? "transparent" : "#000000"
                    ]

                    Rectangle {
                        id: quickSwatch
                        required property string modelData
                        readonly property bool isTransparent: modelData === "transparent"
                        Layout.preferredWidth: 22
                        Layout.preferredHeight: 22
                        radius: 11
                        color: isTransparent ? "transparent" : modelData
                        border.width: 1
                        border.color: root.colorValue.toLowerCase() === modelData ? Theme.accent : Theme.borderStrong
                        clip: true

                        Canvas {
                            visible: quickSwatch.isTransparent
                            anchors.fill: parent
                            anchors.margins: 2
                            onPaint: {
                                const ctx = getContext("2d")
                                ctx.clearRect(0, 0, width, height)
                                root.paintCheckerRounded(ctx, width, height, 4, 9)
                            }
                            onWidthChanged: requestPaint()
                            onHeightChanged: requestPaint()
                        }

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.applyHex(quickSwatch.modelData, true)
                        }
                    }
                }
            }
        }
    }
}
