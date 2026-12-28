import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Window
import "../theme"

RowLayout {
    id: root
    property string label: ""
    property int labelWidth: 56
    property real from: 0.0
    property real to: 1.0
    property real value: 0.0
    property real defaultValue: 0.0
    property real stepSize: 0.0
    property bool centeredZero: false
    property real displayMultiplier: 1.0
    property string suffix: ""
    property int decimals: 0
    property bool enabled: true

    signal valueEdited(real newValue, bool commitUndo)
    signal editStarted()
    signal editFinished()

    property bool cancelEdit: false
    spacing: 6
    implicitHeight: 24

    readonly property real safeSpan: (to - from) > 0.0001 ? (to - from) : 1.0
    readonly property real clampedValue: Math.max(from, Math.min(to, value))
    readonly property real norm: (clampedValue - from) / safeSpan
    readonly property real zeroNorm: Math.max(0.0, Math.min(1.0, (0.0 - from) / safeSpan))

    function formatDisplay(v) {
        const scaled = v * displayMultiplier
        return (decimals > 0 ? scaled.toFixed(decimals) : Math.round(scaled).toString()) + suffix
    }

    function valueFromX(localX) {
        const usable = Math.max(1, sliderTrack.width - knob.width)
        const f = Math.max(0.0, Math.min(1.0, (localX - knob.width * 0.5) / usable))
        let v = from + f * safeSpan
        if (stepSize > 0) {
            v = Math.round(v / stepSize) * stepSize
        }
        return Math.max(from, Math.min(to, v))
    }

    function restoreWindowFocus() {
        const win = Window.window
        if (win && win.contentItem) {
            win.contentItem.forceActiveFocus()
        }
    }

    Text {
        Layout.preferredWidth: root.labelWidth
        text: root.label
        elide: Text.ElideRight
        font.family: Theme.fontSans
        font.pixelSize: Theme.fontSizeXs
        color: root.enabled ? Theme.textMuted : Theme.textDisabled
    }

    Item {
        id: sliderTrack
        Layout.fillWidth: true
        Layout.minimumWidth: 64
        Layout.preferredHeight: 22

        readonly property real knobCenterX: knob.width * 0.5 + root.norm * Math.max(0, width - knob.width)
        readonly property real zeroX: knob.width * 0.5 + root.zeroNorm * Math.max(0, width - knob.width)

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            height: 3
            radius: 1.5
            color: Theme.sliderTrackBg
        }

        Rectangle {
            visible: root.centeredZero
            x: Math.round(sliderTrack.zeroX)
            anchors.verticalCenter: parent.verticalCenter
            width: 1
            height: 9
            color: Theme.borderStrong
        }

        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            height: 3
            radius: 1.5
            color: root.enabled ? Theme.accent : Theme.textDisabled
            x: root.centeredZero ? Math.min(sliderTrack.zeroX, sliderTrack.knobCenterX) : 0
            width: root.centeredZero
                ? Math.abs(sliderTrack.knobCenterX - sliderTrack.zeroX)
                : Math.max(0, sliderTrack.knobCenterX)
        }

        Rectangle {
            id: knob
            x: Math.max(0, Math.min(sliderTrack.width - width, sliderTrack.knobCenterX - width * 0.5))
            anchors.verticalCenter: parent.verticalCenter
            width: 12
            height: 12
            radius: 6
            color: !root.enabled
                ? Theme.textDisabled
                : (trackMouse.pressed ? Theme.accentText : (trackMouse.containsMouse ? Theme.accentText : Theme.sliderKnobBg))
            border.width: 1
            border.color: trackMouse.pressed || trackMouse.containsMouse ? Theme.accent : Theme.bgCanvas
            scale: !root.enabled ? 1.0 : (trackMouse.pressed ? 1.18 : (trackMouse.containsMouse ? 1.10 : 1.0))
            Behavior on scale { NumberAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }
            Behavior on color { ColorAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }
            Behavior on border.color { ColorAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }
        }

        MouseArea {
            id: trackMouse
            anchors.fill: parent
            enabled: root.enabled
            hoverEnabled: true
            preventStealing: true
            cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor

            onPressed: (mouse) => {
                root.editStarted()
                root.valueEdited(root.valueFromX(mouse.x), false)
            }
            onPositionChanged: (mouse) => {
                if (pressed) {
                    root.valueEdited(root.valueFromX(mouse.x), false)
                }
            }
            onReleased: (mouse) => {
                root.valueEdited(root.valueFromX(mouse.x), false)
                root.editFinished()
            }
            onCanceled: {
                root.editFinished()
            }
            onDoubleClicked: {
                root.valueEdited(root.defaultValue, true)
            }
        }
    }

    Rectangle {
        Layout.preferredWidth: 54
        Layout.preferredHeight: 22
        radius: Theme.radiusXs
        color: numInput.activeFocus ? Theme.bgCanvas : Theme.bgRecessed
        border.width: 1
        border.color: numInput.activeFocus ? Theme.accent : Theme.borderSubtle
        Behavior on color { ColorAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }
        Behavior on border.color { ColorAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }

        TextInput {
            id: numInput
            anchors.fill: parent
            anchors.leftMargin: 4
            anchors.rightMargin: 4
            enabled: root.enabled
            verticalAlignment: Text.AlignVCenter
            horizontalAlignment: Text.AlignRight
            selectByMouse: true
            color: root.enabled ? Theme.textPrimary : Theme.textDisabled
            selectionColor: Theme.accentSoft
            selectedTextColor: Theme.textPrimary
            font.family: Theme.fontMono
            font.pixelSize: 10
            font.features: ({ "tnum": 1 })
            text: root.formatDisplay(root.clampedValue)

            Binding {
                target: numInput
                property: "text"
                value: root.formatDisplay(root.clampedValue)
                when: !numInput.activeFocus
            }

            onActiveFocusChanged: {
                if (activeFocus) {
                    root.cancelEdit = false
                    text = (root.decimals > 0
                        ? (root.clampedValue * root.displayMultiplier).toFixed(root.decimals)
                        : Math.round(root.clampedValue * root.displayMultiplier).toString())
                    selectAll()
                }
            }

            onAccepted: {
                const parsed = parseFloat(text.replace(/[^0-9.\-]/g, ""))
                if (!isNaN(parsed)) {
                    const raw = parsed / (root.displayMultiplier !== 0 ? root.displayMultiplier : 1.0)
                    const clamped = Math.max(root.from, Math.min(root.to, raw))
                    root.valueEdited(clamped, true)
                }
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
                    const clamped = Math.max(root.from, Math.min(root.to, raw))
                    if (Math.abs(clamped - root.clampedValue) > 0.0005) {
                        root.valueEdited(clamped, true)
                    }
                }
            }

            Keys.onEscapePressed: {
                root.cancelEdit = true
                text = root.formatDisplay(root.clampedValue)
                root.restoreWindowFocus()
            }
        }
    }

    AppButton {
        Layout.preferredWidth: 22
        Layout.preferredHeight: 22
        iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_reset.svg"
        iconSize: 12
        variant: "ghost"
        enabled: root.enabled && Math.abs(root.clampedValue - root.defaultValue) > 0.001
        tooltipText: "Reset " + root.label
        onClicked: root.valueEdited(root.defaultValue, true)
    }
}
