import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Window
import "../theme"

ColumnLayout {
    id: root
    property string label: ""
    property real value: 0.0
    property real defaultValue: 0.0
    property real minValue: -8192.0
    property real maxValue: 8192.0
    property real unitPerPx: 4.0
    property real snapStep: 0.0
    property real displayMultiplier: 1.0
    property string suffix: ""
    property int decimals: 0
    property string keyframeProp: ""
    property int kfRev: 0
    property bool cancelEdit: false
    enabled: true

    signal valueEdited(real newValue, bool commitUndo)
    signal editStarted()
    signal editFinished()

    readonly property real displayValue: Math.max(minValue, Math.min(maxValue, value))
    readonly property bool hasKfAt: kfRev >= 0 && keyframeProp.length > 0 && appController.selectedHasKeyframeAt(keyframeProp)
    readonly property bool hasAnyKf: kfRev >= 0 && keyframeProp.length > 0 && appController.selectedHasAnyKeyframe(keyframeProp)

    spacing: 4

    Connections {
        target: appController
        enabled: root.keyframeProp.length > 0
        function onSelectedClipInfoChanged() { root.kfRev += 1 }
        function onPlaybackChanged() { root.kfRev += 1 }
    }

    onDisplayValueChanged: rulerCanvas.requestPaint()

    function formatDisplay(v) {
        const scaled = v * displayMultiplier
        return (decimals > 0 ? scaled.toFixed(decimals) : Math.round(scaled).toString()) + suffix
    }

    function applyClamp(v) {
        return Math.max(minValue, Math.min(maxValue, v))
    }

    function restoreWindowFocus() {
        const win = Window.window
        if (win && win.contentItem) win.contentItem.forceActiveFocus()
    }

    function commitTypedValue() {
        const parsed = parseFloat(numInput.text.replace(/[^0-9.\-]/g, ""))
        if (!isNaN(parsed)) {
            const raw = parsed / (displayMultiplier !== 0 ? displayMultiplier : 1.0)
            root.valueEdited(root.applyClamp(raw), true)
        }
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 6

        Text {
            Layout.fillWidth: true
            text: root.label
            elide: Text.ElideRight
            font.family: Theme.fontSans
            font.pixelSize: Theme.fontSizeXs
            font.weight: Font.Medium
            color: !root.enabled
                ? Theme.textDisabled
                : (rulerMouse.pressed || rulerMouse.containsMouse ? Theme.textPrimary : Theme.textMuted)
        }

        Rectangle {
            Layout.preferredWidth: 84
            Layout.preferredHeight: 24
            radius: Theme.radiusXs
            color: numInput.activeFocus ? Theme.bgCanvas : Theme.bgRecessed
            border.width: 1
            border.color: numInput.activeFocus ? Theme.accent : Theme.borderSubtle
            Behavior on color { ColorAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }
            Behavior on border.color { ColorAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }

            TextInput {
                id: numInput
                anchors.fill: parent
                anchors.leftMargin: 5
                anchors.rightMargin: 5
                enabled: root.enabled
                verticalAlignment: Text.AlignVCenter
                horizontalAlignment: Text.AlignRight
                selectByMouse: true
                color: root.enabled ? Theme.textPrimary : Theme.textDisabled
                selectionColor: Theme.accentSoft
                selectedTextColor: Theme.textPrimary
                font.family: Theme.fontMono
                font.pixelSize: 11
                font.features: ({ "tnum": 1 })
                text: root.formatDisplay(root.displayValue)

                Binding {
                    target: numInput
                    property: "text"
                    value: root.formatDisplay(root.displayValue)
                    when: !numInput.activeFocus
                }

                onActiveFocusChanged: {
                    if (activeFocus) {
                        root.cancelEdit = false
                        text = (root.decimals > 0
                            ? (root.displayValue * root.displayMultiplier).toFixed(root.decimals)
                            : Math.round(root.displayValue * root.displayMultiplier).toString())
                        selectAll()
                    }
                }

                onAccepted: {
                    root.commitTypedValue()
                    root.restoreWindowFocus()
                }

                onEditingFinished: {
                    if (root.cancelEdit) {
                        root.cancelEdit = false
                        return
                    }
                    if (activeFocus) return
                    const parsed = parseFloat(text.replace(/[^0-9.\-]/g, ""))
                    if (!isNaN(parsed)) {
                        const raw = parsed / (root.displayMultiplier !== 0 ? root.displayMultiplier : 1.0)
                        const clamped = root.applyClamp(raw)
                        if (Math.abs(clamped - root.displayValue) > 0.0005) {
                            root.valueEdited(clamped, true)
                        }
                    }
                }

                Keys.onEscapePressed: {
                    root.cancelEdit = true
                    text = root.formatDisplay(root.displayValue)
                    root.restoreWindowFocus()
                }
            }
        }

        AppButton {
            Layout.preferredWidth: 24
            Layout.preferredHeight: 24
            iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_reset.svg"
            iconSize: 13
            variant: "ghost"
            enabled: root.enabled && Math.abs(root.displayValue - root.defaultValue) > 0.001
            tooltipText: "Reset " + root.label
            onClicked: root.valueEdited(root.defaultValue, true)
        }

        AppButton {
            visible: root.keyframeProp.length > 0
            Layout.preferredWidth: 24
            Layout.preferredHeight: 24
            iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_keyframe.svg"
            iconSize: 13
            variant: "ghost"
            activeTone: root.hasKfAt ? "accent" : (root.hasAnyKf ? "warn" : "")
            tooltipText: root.hasKfAt ? "Remove Keyframe" : "Add Keyframe"
            onClicked: appController.toggleSelectedKeyframe(root.keyframeProp)
        }
    }

    Rectangle {
        id: rulerBox
        Layout.fillWidth: true
        Layout.preferredHeight: 32
        radius: Theme.radiusSm
        clip: true
        color: Theme.bgRecessed
        border.width: 1
        border.color: rulerMouse.pressed
            ? Theme.accentBorder
            : (rulerMouse.containsMouse ? Theme.borderStrong : Theme.borderSubtle)
        Behavior on border.color { ColorAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }

        Canvas {
            id: rulerCanvas
            anchors.fill: parent
            anchors.margins: 1
            onWidthChanged: requestPaint()
            onHeightChanged: requestPaint()
            onPaint: {
                const ctx = getContext("2d")
                const w = width
                const h = height
                const cx = w * 0.5
                const step = 10.0
                const majorEvery = 5
                const majorSpan = step * majorEvery
                const rawPhase = root.displayValue / Math.max(0.0001, root.unitPerPx)
                const offset = ((rawPhase % majorSpan) + majorSpan) % majorSpan
                const startX = cx + offset - Math.ceil((cx + offset) / majorSpan) * majorSpan

                ctx.reset()
                ctx.lineCap = "round"

                let idx = 0
                for (let x = startX; x <= w + majorSpan; x += step, ++idx) {
                    const isMajor = (idx % majorEvery) === 0
                    const distFromCenter = Math.abs(x - cx)
                    const fade = Math.max(0.08, 1.0 - distFromCenter / Math.max(1.0, w * 0.52))
                    const tickH = isMajor ? 15 : 8
                    const topY = (h - tickH) * 0.5 + (isMajor ? 0 : 1)
                    ctx.strokeStyle = isMajor
                        ? (rulerMouse.pressed ? Theme.accent : Theme.textSecondary)
                        : Theme.textMuted
                    ctx.globalAlpha = fade * (isMajor ? 0.92 : 0.55)
                    ctx.lineWidth = isMajor ? 1.5 : 1.0
                    const px = Math.round(x) + 0.5
                    ctx.beginPath()
                    ctx.moveTo(px, topY)
                    ctx.lineTo(px, topY + tickH)
                    ctx.stroke()
                }
                ctx.globalAlpha = 1.0
            }
        }

        Rectangle {
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.margins: 1
            width: 24
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0.0; color: Theme.bgRecessed }
                GradientStop { position: 1.0; color: Qt.rgba(Theme.bgRecessed.r, Theme.bgRecessed.g, Theme.bgRecessed.b, 0.0) }
            }
        }

        Rectangle {
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.margins: 1
            width: 24
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0.0; color: Qt.rgba(Theme.bgRecessed.r, Theme.bgRecessed.g, Theme.bgRecessed.b, 0.0) }
                GradientStop { position: 1.0; color: Theme.bgRecessed }
            }
        }

        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.topMargin: 3
            anchors.bottomMargin: 3
            width: 2
            radius: 1
            color: rulerMouse.pressed ? Theme.accentText : Theme.accent
            opacity: rulerMouse.pressed || rulerMouse.containsMouse ? 1.0 : 0.85
        }

        Text {
            anchors.left: parent.left
            anchors.leftMargin: 7
            anchors.verticalCenter: parent.verticalCenter
            text: "\u2039"
            font.pixelSize: 13
            color: Theme.textMuted
            opacity: rulerMouse.containsMouse && !rulerMouse.pressed ? 0.75 : 0.28
            Behavior on opacity { NumberAnimation { duration: Theme.animFast } }
        }

        Text {
            anchors.right: parent.right
            anchors.rightMargin: 7
            anchors.verticalCenter: parent.verticalCenter
            text: "\u203A"
            font.pixelSize: 13
            color: Theme.textMuted
            opacity: rulerMouse.containsMouse && !rulerMouse.pressed ? 0.75 : 0.28
            Behavior on opacity { NumberAnimation { duration: Theme.animFast } }
        }

        MouseArea {
            id: rulerMouse
            property real startX: 0
            property real startVal: 0
            property real lastVal: 0
            property bool fineMode: false
            anchors.fill: parent
            enabled: root.enabled
            hoverEnabled: true
            preventStealing: true
            cursorShape: enabled ? (pressed ? Qt.ClosedHandCursor : Qt.SizeHorCursor) : Qt.ArrowCursor

            onPressed: (mouse) => {
                startX = mouse.x
                startVal = root.displayValue
                lastVal = startVal
                fineMode = (mouse.modifiers & Qt.ShiftModifier) !== 0
                rulerCanvas.requestPaint()
                root.editStarted()
            }

            onPositionChanged: (mouse) => {
                if (!pressed) return
                const wantFine = (mouse.modifiers & Qt.ShiftModifier) !== 0
                if (wantFine !== fineMode) {
                    fineMode = wantFine
                    startX = mouse.x
                    startVal = lastVal
                }
                const sens = root.unitPerPx * (fineMode ? 0.15 : 1.0)
                let nextV = startVal + (mouse.x - startX) * sens
                if ((mouse.modifiers & Qt.ControlModifier) !== 0 && root.snapStep > 0) {
                    nextV = Math.round(nextV / root.snapStep) * root.snapStep
                }
                nextV = root.applyClamp(nextV)
                lastVal = nextV
                root.valueEdited(nextV, false)
            }

            onReleased: {
                rulerCanvas.requestPaint()
                root.valueEdited(lastVal, false)
                root.editFinished()
            }

            onCanceled: {
                rulerCanvas.requestPaint()
                root.editFinished()
            }

            onDoubleClicked: root.valueEdited(root.defaultValue, true)
        }
    }

    RowLayout {
        visible: root.keyframeProp.length > 0 && root.hasAnyKf
        Layout.fillWidth: true
        spacing: 4

        Item { Layout.fillWidth: true }

        AppButton {
            implicitWidth: 24
            implicitHeight: 24
            text: "<"
            variant: "ghost"
            tooltipText: "Previous Keyframe"
            onClicked: appController.jumpSelectedPrevKeyframe(root.keyframeProp)
        }

        AppButton {
            implicitHeight: 24
            iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_curve.svg"
            iconSize: 13
            text: "Curve"
            variant: "ghost"
            tooltipText: "Easing Curve"
            onClicked: {
                if (!easingPopoverLoader.item) {
                    easingPopoverLoader.active = true
                } else if (easingPopoverLoader.item.opened) {
                    easingPopoverLoader.item.close()
                } else {
                    easingPopoverLoader.item.open()
                }
            }
        }

        AppButton {
            implicitWidth: 24
            implicitHeight: 24
            text: ">"
            variant: "ghost"
            tooltipText: "Next Keyframe"
            onClicked: appController.jumpSelectedNextKeyframe(root.keyframeProp)
        }
    }

    Loader {
        id: easingPopoverLoader
        active: false
        source: "EasingCurvePopover.qml"
        onLoaded: {
            item.keyframeProp = Qt.binding(() => root.keyframeProp)
            item.open()
        }
    }
}
