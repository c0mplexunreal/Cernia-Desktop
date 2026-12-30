import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Window
import "../theme"

ColumnLayout {
    id: root
    property string label: ""
    property int labelWidth: 68
    property real from: 0.0
    property real to: 1.0
    property real inputMin: from
    property real inputMax: to
    property real value: 0.0
    property real defaultValue: 0.0
    property real stepSize: 0.0
    property bool centeredZero: false
    property real displayMultiplier: 1.0
    property string suffix: ""
    property int decimals: 0
    enabled: true
    property string keyframeProp: ""
    property int kfRev: 0
    property url leadingIcon: ""
    property string leadingTooltip: ""
    property url trailingIcon: ""
    property string trailingTooltip: ""

    signal valueEdited(real newValue, bool commitUndo)
    signal editStarted()
    signal editFinished()

    property bool cancelEdit: false
    spacing: 2

    readonly property real safeSpan: (to - from) > 0.0001 ? (to - from) : 1.0
    readonly property real effectiveMin: Math.min(from, inputMin)
    readonly property real effectiveMax: Math.max(to, inputMax)
    readonly property real clampedValue: Math.max(from, Math.min(to, value))
    readonly property real displayValue: Math.max(effectiveMin, Math.min(effectiveMax, value))
    readonly property real norm: (clampedValue - from) / safeSpan
    readonly property real zeroNorm: Math.max(0.0, Math.min(1.0, (0.0 - from) / safeSpan))
    readonly property bool hasKfAt: kfRev >= 0 && keyframeProp.length > 0 && appController.selectedHasKeyframeAt(keyframeProp)
    readonly property bool hasAnyKf: kfRev >= 0 && keyframeProp.length > 0 && appController.selectedHasAnyKeyframe(keyframeProp)

    Connections {
        target: appController
        enabled: root.keyframeProp.length > 0
        function onSelectedClipInfoChanged() { root.kfRev += 1 }
        function onPlaybackChanged() { root.kfRev += 1 }
    }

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

    RowLayout {
        id: sliderRow
        Layout.fillWidth: true
        spacing: 6

        Text {
            visible: root.labelWidth > 0 || root.label.length > 0
            Layout.preferredWidth: root.labelWidth
            text: root.label
            elide: Text.ElideRight
            font.family: Theme.fontSans
            font.pixelSize: Theme.fontSizeXs
            color: !root.enabled
                ? Theme.textDisabled
                : (labelScrub.pressed || labelScrub.containsMouse ? Theme.textPrimary : Theme.textMuted)

            MouseArea {
                id: labelScrub
                property real startX: 0
                property real startVal: 0
                property real lastVal: 0
                anchors.fill: parent
                enabled: root.enabled
                hoverEnabled: true
                preventStealing: true
                cursorShape: enabled ? Qt.SizeHorCursor : Qt.ArrowCursor

                onPressed: (mouse) => {
                    startX = mouse.x
                    startVal = root.displayValue
                    lastVal = startVal
                    root.editStarted()
                }
                onPositionChanged: (mouse) => {
                    if (!pressed) return
                    const fine = (mouse.modifiers & Qt.ShiftModifier) !== 0 ? 0.15 : 1.0
                    const sens = (root.safeSpan / 180.0) * fine
                    let nextV = startVal + (mouse.x - startX) * sens
                    if (root.stepSize > 0) nextV = Math.round(nextV / root.stepSize) * root.stepSize
                    nextV = Math.max(root.effectiveMin, Math.min(root.effectiveMax, nextV))
                    lastVal = nextV
                    root.valueEdited(nextV, false)
                }
                onReleased: {
                    root.valueEdited(lastVal, false)
                    root.editFinished()
                }
                onCanceled: root.editFinished()
                onDoubleClicked: root.valueEdited(root.defaultValue, true)
            }
        }

        Image {
            visible: root.leadingIcon.toString().length > 0
            Layout.preferredWidth: 16
            Layout.preferredHeight: 16
            source: root.leadingIcon
            sourceSize.width: 32
            sourceSize.height: 32
            fillMode: Image.PreserveAspectFit
            smooth: true
            opacity: root.enabled ? 0.85 : 0.35

            MouseArea {
                id: leadingHover
                anchors.fill: parent
                hoverEnabled: true
                acceptedButtons: Qt.NoButton
            }

            ToolTip.visible: leadingHover.containsMouse && root.leadingTooltip.length > 0
            ToolTip.text: root.leadingTooltip
            ToolTip.delay: 250
        }

        Item {
            id: sliderTrack
            Layout.fillWidth: true
            Layout.minimumWidth: 64
            Layout.preferredHeight: 26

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
                visible: root.centeredZero && Math.abs(sliderTrack.knobCenterX - sliderTrack.zeroX) >= 9
                x: Math.round(sliderTrack.zeroX)
                anchors.verticalCenter: parent.verticalCenter
                width: 1
                height: 7
                color: Theme.borderStrong
                opacity: 0.5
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
                width: 14
                height: 14
                radius: 7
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
                property real pressX: 0
                property real pressVal: 0
                property bool fineMode: false
                anchors.fill: parent
                enabled: root.enabled
                hoverEnabled: true
                preventStealing: true
                cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor

                onPressed: (mouse) => {
                    root.editStarted()
                    pressX = mouse.x
                    fineMode = (mouse.modifiers & Qt.ShiftModifier) !== 0
                    pressVal = fineMode ? root.displayValue : root.valueFromX(mouse.x)
                    root.valueEdited(pressVal, false)
                }
                onPositionChanged: (mouse) => {
                    if (!pressed) return
                    if ((mouse.modifiers & Qt.ShiftModifier) !== 0) {
                        if (!fineMode) {
                            fineMode = true
                            pressX = mouse.x
                            pressVal = root.displayValue
                        }
                        const usable = Math.max(1, sliderTrack.width - knob.width)
                        let nextV = pressVal + ((mouse.x - pressX) / usable) * root.safeSpan * 0.15
                        if (root.stepSize > 0) nextV = Math.round(nextV / root.stepSize) * root.stepSize
                        root.valueEdited(Math.max(root.effectiveMin, Math.min(root.effectiveMax, nextV)), false)
                    } else {
                        fineMode = false
                        root.valueEdited(root.valueFromX(mouse.x), false)
                    }
                }
                onReleased: (mouse) => {
                    if (fineMode) {
                        const usable = Math.max(1, sliderTrack.width - knob.width)
                        let nextV = pressVal + ((mouse.x - pressX) / usable) * root.safeSpan * 0.15
                        if (root.stepSize > 0) nextV = Math.round(nextV / root.stepSize) * root.stepSize
                        root.valueEdited(Math.max(root.effectiveMin, Math.min(root.effectiveMax, nextV)), false)
                    } else {
                        root.valueEdited(root.valueFromX(mouse.x), false)
                    }
                    fineMode = false
                    root.editFinished()
                }
                onCanceled: {
                    fineMode = false
                    root.editFinished()
                }
                onDoubleClicked: {
                    root.valueEdited(root.defaultValue, true)
                }
            }
        }

        Image {
            visible: root.trailingIcon.toString().length > 0
            Layout.preferredWidth: 16
            Layout.preferredHeight: 16
            source: root.trailingIcon
            sourceSize.width: 32
            sourceSize.height: 32
            fillMode: Image.PreserveAspectFit
            smooth: true
            opacity: root.enabled ? 0.85 : 0.35

            MouseArea {
                id: trailingHover
                anchors.fill: parent
                hoverEnabled: true
                acceptedButtons: Qt.NoButton
            }

            ToolTip.visible: trailingHover.containsMouse && root.trailingTooltip.length > 0
            ToolTip.text: root.trailingTooltip
            ToolTip.delay: 250
        }

        Rectangle {
            Layout.preferredWidth: 68
            Layout.preferredHeight: 26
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
                    const parsed = parseFloat(text.replace(/[^0-9.\-]/g, ""))
                    if (!isNaN(parsed)) {
                        const raw = parsed / (root.displayMultiplier !== 0 ? root.displayMultiplier : 1.0)
                        const clamped = Math.max(root.effectiveMin, Math.min(root.effectiveMax, raw))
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
                        const clamped = Math.max(root.effectiveMin, Math.min(root.effectiveMax, raw))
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
            Layout.preferredWidth: 26
            Layout.preferredHeight: 26
            iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_reset.svg"
            iconSize: 14
            variant: "ghost"
            enabled: root.enabled && Math.abs(root.displayValue - root.defaultValue) > 0.001
            tooltipText: "Reset " + root.label
            onClicked: root.valueEdited(root.defaultValue, true)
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
            implicitWidth: 26
            implicitHeight: 26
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
