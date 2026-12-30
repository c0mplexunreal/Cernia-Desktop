import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../../theme"
import ".."

ColumnLayout {
    id: blendTab
    spacing: Theme.spaceSm

    function activeBlendEntry() {
        const current = appController.selectedClipBlendMode || "normal"
        for (let i = 0; i < blendListModel.count; ++i) {
            const item = blendListModel.get(i)
            if (item.value === current) {
                return item
            }
        }
        return blendListModel.get(0)
    }

    function applyBlendMode(modeValue, recordUndo) {
        const commit = recordUndo === undefined ? true : recordUndo
        appController.setSelectedLayerTransform(
            appController.selectedClipScale,
            appController.selectedClipScaleY,
            appController.selectedClipScaleLinked,
            appController.selectedClipOffsetX,
            appController.selectedClipOffsetY,
            appController.selectedClipRotationDeg,
            appController.selectedClipPivotX,
            appController.selectedClipPivotY,
            appController.selectedClipOpacity,
            modeValue,
            commit)
    }

    ListModel {
        id: blendListModel
        ListElement { label: "Normal"; value: "normal"; group: "NORMAL" }
        ListElement { label: "Multiply"; value: "multiply"; group: "DARKEN" }
        ListElement { label: "Darken"; value: "darken"; group: "DARKEN" }
        ListElement { label: "Color Burn"; value: "color_burn"; group: "DARKEN" }
        ListElement { label: "Screen"; value: "screen"; group: "LIGHTEN" }
        ListElement { label: "Lighten"; value: "lighten"; group: "LIGHTEN" }
        ListElement { label: "Add"; value: "add"; group: "LIGHTEN" }
        ListElement { label: "Color Dodge"; value: "color_dodge"; group: "LIGHTEN" }
        ListElement { label: "Overlay"; value: "overlay"; group: "CONTRAST" }
        ListElement { label: "Soft Light"; value: "soft_light"; group: "CONTRAST" }
        ListElement { label: "Hard Light"; value: "hard_light"; group: "CONTRAST" }
        ListElement { label: "Difference"; value: "difference"; group: "INVERSION" }
        ListElement { label: "Exclusion"; value: "exclusion"; group: "INVERSION" }
        ListElement { label: "Subtract"; value: "subtract"; group: "INVERSION" }
        ListElement { label: "Hue"; value: "hue"; group: "COLOR" }
        ListElement { label: "Saturation"; value: "saturation"; group: "COLOR" }
        ListElement { label: "Color"; value: "color"; group: "COLOR" }
        ListElement { label: "Luminosity"; value: "luminosity"; group: "COLOR" }
    }

    AppSlider {
        Layout.fillWidth: true
        label: "Opacity"
        keyframeProp: "opacity"
        from: 0
        to: 1
        value: appController.selectedClipOpacity
        defaultValue: 1.0
        displayMultiplier: 100
        decimals: 0
        suffix: "%"
        onEditStarted: appController.timelineModel.beginUndoGroup()
        onEditFinished: appController.timelineModel.endUndoGroup()
        onValueEdited: (v, commit) => appController.setSelectedLayerTransform(
            appController.selectedClipScale,
            appController.selectedClipScaleY,
            appController.selectedClipScaleLinked,
            appController.selectedClipOffsetX,
            appController.selectedClipOffsetY,
            appController.selectedClipRotationDeg,
            appController.selectedClipPivotX,
            appController.selectedClipPivotY,
            v,
            appController.selectedClipBlendMode,
            commit)
    }

    Text {
        Layout.topMargin: Theme.spaceSm
        text: "BLEND MODE"
        font.family: Theme.fontSans
        font.pixelSize: Theme.fontSizeXs
        font.weight: Font.DemiBold
        font.letterSpacing: 0.6
        color: Theme.accentText
    }

    Rectangle {
        id: blendSelector
        Layout.fillWidth: true
        Layout.preferredHeight: 44
        radius: Theme.radiusSm
        color: blendTriggerMouse.containsMouse || blendPopup.opened ? Theme.bgSurfaceHover : Theme.bgRecessed
        border.width: 1
        border.color: blendPopup.opened ? Theme.accentBorder : (blendTriggerMouse.containsMouse ? Theme.borderStrong : Theme.borderSubtle)
        Behavior on color { ColorAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }
        Behavior on border.color { ColorAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }

        readonly property var activeEntry: blendTab.activeBlendEntry()

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 7
            anchors.rightMargin: 9
            spacing: 8

            Image {
                Layout.preferredWidth: 48
                Layout.preferredHeight: 28
                source: "image://fxpreview/blend/" + (blendSelector.activeEntry ? blendSelector.activeEntry.value : "normal")
                cache: true
                smooth: true
                mipmap: true
                fillMode: Image.Stretch
                sourceSize.width: 96
                sourceSize.height: 56
            }

            Text {
                Layout.fillWidth: true
                text: blendSelector.activeEntry ? blendSelector.activeEntry.label : "Normal"
                elide: Text.ElideRight
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontSizeSm
                font.weight: Font.DemiBold
                color: Theme.textPrimary
            }

            Rectangle {
                Layout.preferredWidth: activeGroupLabel.implicitWidth + 10
                Layout.preferredHeight: 18
                radius: 9
                color: Theme.accentSoft
                border.width: 1
                border.color: Theme.borderSubtle

                Text {
                    id: activeGroupLabel
                    anchors.centerIn: parent
                    text: blendSelector.activeEntry ? blendSelector.activeEntry.group : "NORMAL"
                    font.family: Theme.fontSans
                    font.pixelSize: 9
                    font.weight: Font.DemiBold
                    font.letterSpacing: 0.4
                    color: Theme.textSecondary
                }
            }

            Image {
                Layout.preferredWidth: 12
                Layout.preferredHeight: 12
                source: "qrc:/qt/qml/Cernia/resources/icons/ic_chevron_down.svg"
                sourceSize.width: 24
                sourceSize.height: 24
                opacity: 0.75
                rotation: blendPopup.opened ? 180 : 0
                Behavior on rotation { NumberAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }
            }
        }

        MouseArea {
            id: blendTriggerMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: blendPopup.opened ? blendPopup.close() : blendPopup.open()
        }

        Popup {
            id: blendPopup
            property string origBlendMode: ""
            property bool committed: false
            x: 0
            y: blendSelector.height + 4
            width: Math.max(blendSelector.width, 286)
            height: 416
            padding: 6
            focus: true
            closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

            onOpened: {
                committed = false
                origBlendMode = appController.selectedClipBlendMode || "normal"
            }
            onClosed: {
                if (!committed && origBlendMode.length > 0 && appController.selectedClipBlendMode !== origBlendMode) {
                    blendTab.applyBlendMode(origBlendMode, false)
                }
                origBlendMode = ""
            }

            enter: Transition {
                NumberAnimation { property: "opacity"; from: 0.0; to: 1.0; duration: Theme.animFast; easing.type: Theme.animEase }
            }
            exit: Transition {
                NumberAnimation { property: "opacity"; from: 1.0; to: 0.0; duration: Theme.animFast; easing.type: Theme.animEaseIn }
            }

            background: Rectangle {
                color: Theme.bgPopover
                radius: Theme.radiusSm
                border.width: 1
                border.color: Theme.borderStrong
            }

            contentItem: ListView {
                id: blendListView
                clip: true
                model: blendListModel
                spacing: 2
                boundsBehavior: Flickable.StopAtBounds

                ScrollBar.vertical: ScrollBar {
                    policy: ScrollBar.AsNeeded
                    width: 5
                    contentItem: Rectangle {
                        radius: 2.5
                        color: parent.pressed || parent.hovered ? Theme.scrollThumbHover : Theme.scrollThumb
                    }
                    background: Item {}
                }

                section.property: "group"
                section.criteria: ViewSection.FullString
                section.delegate: Item {
                    required property string section
                    width: blendListView.width
                    height: 22

                    Text {
                        anchors.left: parent.left
                        anchors.leftMargin: 6
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: 3
                        text: parent.section
                        font.family: Theme.fontSans
                        font.pixelSize: 9
                        font.weight: Font.DemiBold
                        font.letterSpacing: 0.8
                        color: Theme.textMuted
                    }
                }

                delegate: Rectangle {
                    id: blendRow
                    required property string label
                    required property string value
                    required property string group
                    readonly property bool isSelected: appController.selectedClipBlendMode === value
                    width: blendListView.width - 6
                    height: 44
                    radius: Theme.radiusXs
                    color: isSelected
                        ? Theme.accentSoft
                        : (rowMouse.containsMouse ? Theme.bgSurfaceHover : "transparent")
                    border.width: isSelected ? 1 : 0
                    border.color: isSelected ? Theme.accentBorder : "transparent"

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 6
                        anchors.rightMargin: 8
                        spacing: 10

                        Image {
                            Layout.preferredWidth: 64
                            Layout.preferredHeight: 36
                            source: "image://fxpreview/blend/" + blendRow.value
                            cache: true
                            smooth: true
                            mipmap: true
                            fillMode: Image.Stretch
                            sourceSize.width: 128
                            sourceSize.height: 72
                        }

                        Text {
                            Layout.fillWidth: true
                            text: blendRow.label
                            elide: Text.ElideRight
                            font.family: Theme.fontSans
                            font.pixelSize: Theme.fontSizeSm
                            font.weight: blendRow.isSelected ? Font.DemiBold : Font.Normal
                            color: blendRow.isSelected ? Theme.accentText : Theme.textPrimary
                        }
                    }

                    MouseArea {
                        id: rowMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onEntered: {
                            if (blendPopup.opened) blendTab.applyBlendMode(blendRow.value, false)
                        }
                        onClicked: {
                            blendPopup.committed = true
                            blendTab.applyBlendMode(blendRow.value, true)
                            blendPopup.close()
                        }
                    }
                }
            }
        }
    }

    ColumnLayout {
        visible: !appController.selectedClipIsAudio
            && !appController.selectedClipIsNull
            && !appController.selectedClipIsCamera
        Layout.fillWidth: true
        Layout.topMargin: Theme.spaceSm
        spacing: Theme.spaceXs

        Text {
            text: "MASKING"
            font.family: Theme.fontSans
            font.pixelSize: Theme.fontSizeXs
            font.weight: Font.DemiBold
            font.letterSpacing: 0.6
            color: Theme.accentText
        }

        GridLayout {
            Layout.fillWidth: true
            columns: 3
            columnSpacing: 6
            rowSpacing: 6

            Repeater {
                model: [
                    { label: "Normal", value: "none" },
                    { label: "Mask", value: "mask" },
                    { label: "Exclude", value: "exclude" }
                ]

                AppButton {
                    required property var modelData
                    Layout.fillWidth: true
                    Layout.preferredHeight: 28
                    text: modelData.label
                    activeTone: appController.selectedClipMaskMode === modelData.value ? "accent" : ""
                    onClicked: appController.setSelectedLayerMaskMode(modelData.value)
                }
            }
        }

        Text {
            Layout.fillWidth: true
            text: "Mask clips the layer directly below it"
            wrapMode: Text.WordWrap
            font.family: Theme.fontSans
            font.pixelSize: Theme.fontSizeXs
            color: Theme.textMuted
        }
    }
}
