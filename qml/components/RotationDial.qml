import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Window
import "../theme"

ColumnLayout {
    id: root
    property real value: 0.0
    property string keyframeProp: "rotationDeg"
    property real dragAngle: 0.0
    property real lastPolarAngle: 0.0
    property bool dragging: false
    property int kfRev: 0

    signal editStarted()
    signal editFinished()
    signal valueEdited(real newAngle, bool commit)

    readonly property bool hasKfAt: kfRev >= 0 && keyframeProp.length > 0 && appController.selectedHasKeyframeAt(keyframeProp)
    readonly property bool hasAnyKf: kfRev >= 0 && keyframeProp.length > 0 && appController.selectedHasAnyKeyframe(keyframeProp)
    readonly property string angleText: Number(value).toFixed(1)
    readonly property string turnText: Math.abs(value) >= 360 ? Math.round(Math.abs(value) / 360) + "x" : ""

    spacing: Theme.spaceSm

    Connections {
        target: appController
        enabled: root.keyframeProp.length > 0
        function onSelectedClipInfoChanged() { root.kfRev += 1 }
        function onPlaybackChanged() { root.kfRev += 1 }
    }

    onValueChanged: dialCanvas.requestPaint()

    function commitInput() {
        const parsed = parseFloat(angleInput.text.replace(/[^0-9.\-]/g, ""))
        if (!isNaN(parsed)) {
            root.valueEdited(Math.max(-36000000, Math.min(36000000, parsed)), true)
        }
    }

    function restoreWindowFocus() {
        const win = Window.window
        if (win && win.contentItem) win.contentItem.forceActiveFocus()
    }

    Item {
        Layout.alignment: Qt.AlignHCenter
        Layout.preferredWidth: 128
        Layout.preferredHeight: 128

        Canvas {
            id: dialCanvas
            anchors.fill: parent
            onPaint: {
                const ctx = getContext("2d")
                const cx = width / 2
                const cy = height / 2
                const radius = Math.min(width, height) / 2 - 6
                ctx.reset()
                ctx.lineCap = "round"

                ctx.strokeStyle = Theme.borderSubtle
                ctx.lineWidth = 1
                ctx.beginPath()
                ctx.arc(cx, cy, radius, 0, Math.PI * 2)
                ctx.stroke()

                for (let i = 0; i < 36; ++i) {
                    const angle = (i * 10 - 90) * Math.PI / 180
                    ctx.strokeStyle = Theme.borderStrong
                    ctx.lineWidth = 1
                    ctx.beginPath()
                    ctx.moveTo(cx + Math.cos(angle) * (radius - 3), cy + Math.sin(angle) * (radius - 3))
                    ctx.lineTo(cx + Math.cos(angle) * (radius - 7), cy + Math.sin(angle) * (radius - 7))
                    ctx.stroke()
                }
                for (let j = 0; j < 8; ++j) {
                    const angle = (j * 45 - 90) * Math.PI / 180
                    ctx.strokeStyle = Theme.textMuted
                    ctx.lineWidth = 1.5
                    ctx.beginPath()
                    ctx.moveTo(cx + Math.cos(angle) * (radius - 2), cy + Math.sin(angle) * (radius - 2))
                    ctx.lineTo(cx + Math.cos(angle) * (radius - 10), cy + Math.sin(angle) * (radius - 10))
                    ctx.stroke()
                }

                const norm = ((root.value % 360) + 360) % 360
                if (norm > 0.5) {
                    ctx.strokeStyle = Theme.accentBorder
                    ctx.lineWidth = 3
                    ctx.beginPath()
                    ctx.arc(cx, cy, radius - 15, -Math.PI / 2, -Math.PI / 2 + norm * Math.PI / 180)
                    ctx.stroke()
                }

                const needleAngle = (root.value - 90) * Math.PI / 180
                ctx.strokeStyle = Theme.accentText
                ctx.lineWidth = 2.5
                ctx.beginPath()
                ctx.moveTo(cx + Math.cos(needleAngle) * 29, cy + Math.sin(needleAngle) * 29)
                ctx.lineTo(cx + Math.cos(needleAngle) * (radius - 12), cy + Math.sin(needleAngle) * (radius - 12))
                ctx.stroke()

                ctx.fillStyle = Theme.accentText
                ctx.beginPath()
                ctx.arc(
                    cx + Math.cos(needleAngle) * (radius - 10),
                    cy + Math.sin(needleAngle) * (radius - 10),
                    3.5, 0, Math.PI * 2)
                ctx.fill()

                ctx.fillStyle = Theme.bgRecessed
                ctx.beginPath()
                ctx.arc(cx, cy, 28, 0, Math.PI * 2)
                ctx.fill()

                ctx.fillStyle = Theme.textPrimary
                ctx.textAlign = "center"
                ctx.textBaseline = "middle"
                const labelText = root.angleText + "\u00B0"
                const fontPx = labelText.length >= 8 ? 10 : (labelText.length >= 6 ? 11 : 13)
                ctx.font = "600 " + fontPx + "px " + Theme.fontMono
                ctx.fillText(labelText, cx, root.turnText.length > 0 ? cy - 5 : cy)
                if (root.turnText.length > 0) {
                    ctx.fillStyle = Theme.textMuted
                    ctx.font = "500 9px " + Theme.fontSans
                    ctx.fillText(root.turnText, cx, cy + 10)
                }
            }
        }

        MouseArea {
            id: dialMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor

            onPressed: (mouse) => {
                root.dragAngle = root.value
                root.lastPolarAngle = Math.atan2(mouse.y - height / 2, mouse.x - width / 2) * 180 / Math.PI
                root.dragging = true
                root.editStarted()
            }
            onPositionChanged: (mouse) => {
                if (!pressed || !root.dragging) return
                const current = Math.atan2(mouse.y - height / 2, mouse.x - width / 2) * 180 / Math.PI
                let delta = current - root.lastPolarAngle
                while (delta > 180) delta -= 360
                while (delta < -180) delta += 360
                root.lastPolarAngle = current
                const fine = (mouse.modifiers & Qt.ControlModifier) !== 0 ? 0.2 : 1.0
                root.dragAngle = Math.max(-36000000, Math.min(36000000, root.dragAngle + delta * fine))
                const emitted = (mouse.modifiers & Qt.ShiftModifier) !== 0
                    ? Math.round(root.dragAngle / 15.0) * 15.0
                    : root.dragAngle
                root.valueEdited(emitted, false)
            }
            onReleased: (mouse) => {
                if (!root.dragging) return
                root.dragging = false
                const emitted = (mouse.modifiers & Qt.ShiftModifier) !== 0
                    ? Math.round(root.dragAngle / 15.0) * 15.0
                    : root.dragAngle
                root.valueEdited(emitted, true)
                root.editFinished()
            }
            onCanceled: {
                if (!root.dragging) return
                root.dragging = false
                root.editFinished()
            }
            onDoubleClicked: root.valueEdited(0, true)
        }
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 6

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 26
            radius: Theme.radiusXs
            color: angleInput.activeFocus ? Theme.bgCanvas : Theme.bgRecessed
            border.width: 1
            border.color: angleInput.activeFocus ? Theme.accent : Theme.borderSubtle

            TextInput {
                id: angleInput
                anchors.fill: parent
                anchors.leftMargin: 6
                anchors.rightMargin: 16
                verticalAlignment: Text.AlignVCenter
                horizontalAlignment: Text.AlignRight
                selectByMouse: true
                color: Theme.textPrimary
                selectionColor: Theme.accentSoft
                selectedTextColor: Theme.textPrimary
                font.family: Theme.fontMono
                font.pixelSize: 11
                text: root.angleText

                Binding {
                    target: angleInput
                    property: "text"
                    value: root.angleText
                    when: !angleInput.activeFocus
                }

                onActiveFocusChanged: {
                    if (activeFocus) selectAll()
                }
                onAccepted: {
                    root.commitInput()
                    root.restoreWindowFocus()
                }
                onEditingFinished: {
                    if (!activeFocus) root.commitInput()
                }
                Keys.onEscapePressed: {
                    text = root.angleText
                    root.restoreWindowFocus()
                }
            }

            Text {
                anchors.right: parent.right
                anchors.rightMargin: 6
                anchors.verticalCenter: parent.verticalCenter
                text: "\u00B0"
                font.family: Theme.fontMono
                font.pixelSize: 11
                color: Theme.textMuted
            }
        }

        AppButton {
            Layout.preferredWidth: 26
            Layout.preferredHeight: 26
            iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_reset.svg"
            iconSize: 14
            variant: "ghost"
            enabled: Math.abs(root.value) > 0.001
            tooltipText: "Reset Rotation"
            onClicked: root.valueEdited(0, true)
        }

        AppButton {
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
        Layout.fillWidth: true
        spacing: Theme.spaceXs

        Repeater {
            model: [
                { label: "-90\u00B0", value: -90 },
                { label: "0\u00B0", value: 0 },
                { label: "+90\u00B0", value: 90 }
            ]

            AppButton {
                required property var modelData
                Layout.fillWidth: true
                Layout.preferredHeight: 26
                text: modelData.label
                onClicked: root.valueEdited(modelData.value, true)
            }
        }
    }

    RowLayout {
        visible: root.hasAnyKf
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
            onClicked: {
                if (!rotationEasingLoader.item) {
                    rotationEasingLoader.active = true
                } else if (rotationEasingLoader.item.opened) {
                    rotationEasingLoader.item.close()
                } else {
                    rotationEasingLoader.item.open()
                }
            }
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

    Loader {
        id: rotationEasingLoader
        active: false
        source: "EasingCurvePopover.qml"
        onLoaded: {
            item.keyframeProp = Qt.binding(() => root.keyframeProp)
            item.open()
        }
    }
}
