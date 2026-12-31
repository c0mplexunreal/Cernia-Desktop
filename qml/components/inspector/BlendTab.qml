import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../../theme"
import ".."

ColumnLayout {
    id: blendTab
    spacing: 8

    property string expandedGroup: ""
    readonly property bool isAudio: appController.selectedClipIsAudio
    readonly property string currentMode: appController.selectedClipBlendMode || "normal"
    readonly property string currentMask: appController.selectedClipMaskMode || "none"
    readonly property bool canMask: !appController.selectedClipIsAudio
        && !appController.selectedClipIsNull
        && !appController.selectedClipIsCamera
    readonly property bool maskActive: canMask && currentMask !== "none"

    readonly property var blendGroups: [
        {
            id: "darken",
            label: "Darken",
            items: [
                { label: "Multiply", value: "multiply" },
                { label: "Darken", value: "darken" },
                { label: "Darker Color", value: "darker_color" },
                { label: "Color Burn", value: "color_burn" },
                { label: "Linear Burn", value: "linear_burn" }
            ]
        },
        {
            id: "lighten",
            label: "Lighten",
            items: [
                { label: "Screen", value: "screen" },
                { label: "Lighten", value: "lighten" },
                { label: "Lighter Color", value: "lighter_color" },
                { label: "Color Dodge", value: "color_dodge" },
                { label: "Linear Dodge", value: "add" }
            ]
        },
        {
            id: "contrast",
            label: "Contrast",
            items: [
                { label: "Overlay", value: "overlay" },
                { label: "Soft Light", value: "soft_light" },
                { label: "Hard Light", value: "hard_light" },
                { label: "Soft Overlay", value: "soft_overlay" },
                { label: "Vivid Light", value: "vivid_light" },
                { label: "Linear Light", value: "linear_light" },
                { label: "Pin Light", value: "pin_light" }
            ]
        },
        {
            id: "difference",
            label: "Difference",
            items: [
                { label: "Difference", value: "difference" },
                { label: "Exclusion", value: "exclusion" },
                { label: "Subtract", value: "subtract" },
                { label: "Divide", value: "divide" }
            ]
        },
        {
            id: "color",
            label: "Color",
            items: [
                { label: "Hue", value: "hue" },
                { label: "Saturation", value: "saturation" },
                { label: "Color", value: "color" },
                { label: "Luminosity", value: "luminosity" }
            ]
        }
    ]

    function labelForMode(modeVal) {
        if (modeVal === "normal") return "Normal"
        for (let g = 0; g < blendGroups.length; ++g) {
            const list = blendGroups[g].items
            for (let i = 0; i < list.length; ++i) {
                if (list[i].value === modeVal) return list[i].label
            }
        }
        return "Normal"
    }

    function groupContainsMode(groupObj, modeVal) {
        for (let i = 0; i < groupObj.items.length; ++i) {
            if (groupObj.items[i].value === modeVal) return true
        }
        return false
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

    Text {
        visible: blendTab.isAudio
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        text: "Not applicable to Audio layers."
        font.family: Theme.fontSans
        font.pixelSize: Theme.fontSizeXs
        color: Theme.textMuted
    }

    AppSlider {
        visible: !blendTab.isAudio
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

    Rectangle {
        visible: !blendTab.isAudio && !blendTab.maskActive
        Layout.fillWidth: true
        Layout.preferredHeight: 38
        radius: Theme.radiusSm
        color: normalMouse.containsMouse ? Theme.bgSurfaceHover : Theme.bgRecessed
        border.width: 1
        border.color: blendTab.currentMode === "normal" ? Theme.okBorder : Theme.borderSubtle
        Behavior on color { ColorAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 12
            anchors.rightMargin: 10
            spacing: 8

            Text {
                Layout.fillWidth: true
                text: "Normal"
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontSizeSm
                font.weight: Font.Medium
                color: Theme.textPrimary
            }

            Text {
                text: blendTab.labelForMode(blendTab.currentMode)
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontSizeXs
                font.weight: Font.DemiBold
                color: blendTab.currentMode === "normal" ? Theme.okText : Theme.accentText
            }

            Rectangle {
                visible: blendTab.currentMode === "normal"
                Layout.preferredWidth: 18
                Layout.preferredHeight: 18
                radius: 9
                color: Theme.ok
                Text {
                    anchors.centerIn: parent
                    text: "\u2713"
                    font.pixelSize: 11
                    font.weight: Font.Bold
                    color: "#09090b"
                }
            }
        }

        MouseArea {
            id: normalMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: blendTab.applyBlendMode("normal", true)
        }
    }

    Repeater {
        model: blendTab.blendGroups

        Rectangle {
            id: groupCard
            required property var modelData
            readonly property bool isOpen: blendTab.expandedGroup === modelData.id
            readonly property bool hasActive: blendTab.groupContainsMode(modelData, blendTab.currentMode)

            visible: !blendTab.isAudio && !blendTab.maskActive
            Layout.fillWidth: true
            implicitHeight: groupCol.implicitHeight
            radius: Theme.radiusSm
            color: Theme.bgRecessed
            border.width: 1
            border.color: hasActive ? Theme.okBorder : Theme.borderSubtle

            ColumnLayout {
                id: groupCol
                width: groupCard.width
                spacing: 0

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 36
                    Layout.leftMargin: 1
                    Layout.rightMargin: 1
                    Layout.topMargin: 1
                    Layout.bottomMargin: groupCard.isOpen ? 0 : 1
                    topLeftRadius: Math.max(0, Theme.radiusSm - 1)
                    topRightRadius: Math.max(0, Theme.radiusSm - 1)
                    bottomLeftRadius: groupCard.isOpen ? 0 : Math.max(0, Theme.radiusSm - 1)
                    bottomRightRadius: groupCard.isOpen ? 0 : Math.max(0, Theme.radiusSm - 1)
                    color: hdrMouse.containsMouse ? Theme.bgSurfaceHover : "transparent"
                    Behavior on color { ColorAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        spacing: 8

                        Image {
                            Layout.preferredWidth: 12
                            Layout.preferredHeight: 12
                            source: "qrc:/qt/qml/Cernia/resources/icons/ic_chevron_down.svg"
                            sourceSize.width: 24
                            sourceSize.height: 24
                            opacity: groupCard.hasActive ? 0.95 : 0.6
                            rotation: groupCard.isOpen ? 0 : -90
                            Behavior on rotation { NumberAnimation { duration: 120; easing.type: Theme.animEase } }
                        }

                        Text {
                            Layout.fillWidth: true
                            text: groupCard.modelData.label
                            font.family: Theme.fontSans
                            font.pixelSize: Theme.fontSizeSm
                            font.weight: groupCard.hasActive ? Font.DemiBold : Font.Medium
                            color: groupCard.hasActive ? Theme.okText : Theme.textPrimary
                        }

                        Text {
                            visible: groupCard.hasActive
                            text: blendTab.labelForMode(blendTab.currentMode)
                            font.family: Theme.fontSans
                            font.pixelSize: 11
                            font.weight: Font.Medium
                            color: Theme.okText
                        }
                    }

                    MouseArea {
                        id: hdrMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: blendTab.expandedGroup = groupCard.isOpen ? "" : groupCard.modelData.id
                    }
                }

                Item {
                    visible: groupCard.isOpen
                    Layout.fillWidth: true
                    Layout.preferredHeight: 92

                    Flickable {
                        id: thumbFlick
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        anchors.topMargin: 2
                        anchors.bottomMargin: 8
                        contentWidth: thumbRow.implicitWidth
                        clip: true
                        boundsBehavior: Flickable.StopAtBounds

                        Row {
                            id: thumbRow
                            spacing: 6

                            Repeater {
                                model: groupCard.modelData.items

                                Item {
                                    id: thumbCard
                                    required property var modelData
                                    readonly property bool selected: blendTab.currentMode === modelData.value
                                    readonly property bool hovered: thumbMouse.containsMouse
                                    readonly property int tileSize: Math.max(46, Math.min(54, Math.floor((thumbFlick.width - 24) / 5)))

                                    width: tileSize + 2
                                    height: thumbFlick.height

                                    Column {
                                        anchors.horizontalCenter: parent.horizontalCenter
                                        anchors.top: parent.top
                                        spacing: 5

                                        Item {
                                            anchors.horizontalCenter: parent.horizontalCenter
                                            width: thumbCard.tileSize
                                            height: thumbCard.tileSize

                                            Image {
                                                anchors.fill: parent
                                                source: "image://fxpreview/blend/" + thumbCard.modelData.value
                                                cache: true
                                                smooth: true
                                                mipmap: true
                                                fillMode: Image.PreserveAspectFit
                                                sourceSize.width: 128
                                                sourceSize.height: 128
                                            }

                                            Rectangle {
                                                anchors.fill: parent
                                                radius: Math.round(thumbCard.tileSize * 0.16)
                                                color: "transparent"
                                                border.width: thumbCard.selected ? 2 : (thumbCard.hovered ? 1 : 0)
                                                border.color: thumbCard.selected ? Theme.ok : Theme.accentBorder
                                            }

                                            Rectangle {
                                                visible: thumbCard.selected
                                                anchors.right: parent.right
                                                anchors.bottom: parent.bottom
                                                anchors.margins: 3
                                                width: 14
                                                height: 14
                                                radius: 7
                                                color: Theme.ok
                                                Text {
                                                    anchors.centerIn: parent
                                                    text: "\u2713"
                                                    font.pixelSize: 9
                                                    font.weight: Font.Bold
                                                    color: "#09090b"
                                                }
                                            }
                                        }

                                        Text {
                                            width: thumbCard.tileSize + 2
                                            horizontalAlignment: Text.AlignHCenter
                                            text: thumbCard.modelData.label
                                            wrapMode: Text.WordWrap
                                            maximumLineCount: 2
                                            lineHeight: 1.05
                                            elide: Text.ElideRight
                                            font.family: Theme.fontSans
                                            font.pixelSize: 10
                                            font.weight: thumbCard.selected ? Font.DemiBold : Font.Normal
                                            color: thumbCard.selected
                                                ? Theme.okText
                                                : (thumbCard.hovered ? Theme.textPrimary : Theme.textSecondary)
                                        }
                                    }

                                    MouseArea {
                                        id: thumbMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: blendTab.applyBlendMode(thumbCard.modelData.value, true)
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    Rectangle {
        id: maskGroupCard
        visible: blendTab.canMask
        Layout.fillWidth: true
        implicitHeight: maskCol.implicitHeight
        radius: Theme.radiusSm
        color: Theme.bgRecessed
        border.width: 1
        border.color: blendTab.currentMask !== "none" ? Theme.okBorder : Theme.borderSubtle

        readonly property bool isOpen: blendTab.expandedGroup === "mask" || blendTab.currentMask !== "none"

        ColumnLayout {
            id: maskCol
            width: maskGroupCard.width
            spacing: 0

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 36
                Layout.leftMargin: 1
                Layout.rightMargin: 1
                Layout.topMargin: 1
                Layout.bottomMargin: maskGroupCard.isOpen ? 0 : 1
                topLeftRadius: Math.max(0, Theme.radiusSm - 1)
                topRightRadius: Math.max(0, Theme.radiusSm - 1)
                bottomLeftRadius: maskGroupCard.isOpen ? 0 : Math.max(0, Theme.radiusSm - 1)
                bottomRightRadius: maskGroupCard.isOpen ? 0 : Math.max(0, Theme.radiusSm - 1)
                color: maskHdrMouse.containsMouse ? Theme.bgSurfaceHover : "transparent"
                Behavior on color { ColorAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: 10
                    spacing: 8

                    Image {
                        Layout.preferredWidth: 12
                        Layout.preferredHeight: 12
                        source: "qrc:/qt/qml/Cernia/resources/icons/ic_chevron_down.svg"
                        sourceSize.width: 24
                        sourceSize.height: 24
                        opacity: blendTab.currentMask !== "none" ? 0.95 : 0.6
                        rotation: maskGroupCard.isOpen ? 0 : -90
                        Behavior on rotation { NumberAnimation { duration: 120; easing.type: Theme.animEase } }
                    }

                    Text {
                        Layout.fillWidth: true
                        text: "Mask"
                        font.family: Theme.fontSans
                        font.pixelSize: Theme.fontSizeSm
                        font.weight: blendTab.currentMask !== "none" ? Font.DemiBold : Font.Medium
                        color: blendTab.currentMask !== "none" ? Theme.okText : Theme.textPrimary
                    }

                    AppButton {
                        visible: blendTab.currentMask !== "none"
                        implicitHeight: 20
                        leftPadding: 6
                        rightPadding: 6
                        text: "Off"
                        variant: "ghost"
                        onClicked: appController.setSelectedLayerMaskMode("none")
                    }
                }

                MouseArea {
                    id: maskHdrMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: blendTab.expandedGroup = (blendTab.expandedGroup === "mask") ? "" : "mask"
                }
            }

            Row {
                visible: maskGroupCard.isOpen
                Layout.leftMargin: 10
                Layout.rightMargin: 10
                Layout.topMargin: 2
                Layout.bottomMargin: 10
                spacing: 12

                Repeater {
                    model: [
                        { label: "Mask", value: "mask", preview: "mask_preview", tip: "Clips layers below inside this shape" },
                        { label: "Exclude", value: "exclude", preview: "exclude_preview", tip: "Cuts this shape out of layers below" }
                    ]

                    Item {
                        id: maskCard
                        required property var modelData
                        readonly property bool selected: blendTab.currentMask === modelData.value
                        readonly property bool hovered: maskMouse.containsMouse

                        width: 68
                        height: 86
                        ToolTip.visible: maskMouse.containsMouse
                        ToolTip.text: modelData.tip

                        Column {
                            anchors.horizontalCenter: parent.horizontalCenter
                            anchors.top: parent.top
                            spacing: 5

                            Item {
                                anchors.horizontalCenter: parent.horizontalCenter
                                width: 64
                                height: 64

                                Image {
                                    anchors.fill: parent
                                    source: "image://fxpreview/blend/" + maskCard.modelData.preview
                                    cache: true
                                    smooth: true
                                    mipmap: true
                                    fillMode: Image.PreserveAspectFit
                                    sourceSize.width: 128
                                    sourceSize.height: 128
                                }

                                Rectangle {
                                    anchors.fill: parent
                                    radius: 10
                                    color: "transparent"
                                    border.width: maskCard.selected ? 2 : (maskCard.hovered ? 1 : 0)
                                    border.color: maskCard.selected ? Theme.ok : Theme.accentBorder
                                }

                                Rectangle {
                                    visible: maskCard.selected
                                    anchors.right: parent.right
                                    anchors.bottom: parent.bottom
                                    anchors.margins: 4
                                    width: 16
                                    height: 16
                                    radius: 8
                                    color: Theme.ok
                                    Text {
                                        anchors.centerIn: parent
                                        text: "\u2713"
                                        font.pixelSize: 10
                                        font.weight: Font.Bold
                                        color: "#09090b"
                                    }
                                }
                            }

                            Text {
                                width: 68
                                horizontalAlignment: Text.AlignHCenter
                                text: maskCard.modelData.label
                                font.family: Theme.fontSans
                                font.pixelSize: 11
                                font.weight: maskCard.selected ? Font.DemiBold : Font.Medium
                                color: maskCard.selected
                                    ? Theme.okText
                                    : (maskCard.hovered ? Theme.textPrimary : Theme.textSecondary)
                            }
                        }

                        MouseArea {
                            id: maskMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: appController.setSelectedLayerMaskMode(
                                maskCard.selected ? "none" : maskCard.modelData.value)
                        }
                    }
                }
            }

            Text {
                visible: blendTab.maskActive
                Layout.fillWidth: true
                Layout.leftMargin: 10
                Layout.rightMargin: 10
                Layout.bottomMargin: 10
                wrapMode: Text.WordWrap
                text: "Blend modes are hidden while Mask is active. Click Off to restore."
                font.family: Theme.fontSans
                font.pixelSize: 10
                color: Theme.textMuted
            }
        }
    }
}
