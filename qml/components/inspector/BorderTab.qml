import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../../theme"
import ".."

ColumnLayout {
    id: root
    readonly property bool isNonVisual: appController.selectedClipIsAudio || appController.selectedClipIsNull || appController.selectedClipIsCamera
    spacing: Theme.spaceSm

    function markerLabel(kind) {
        if (kind === "arrow") return "Arrow"
        if (kind === "diamond") return "Diamond"
        if (kind === "square") return "Square"
        return "None"
    }

    function drawCapIcon(ctx, capType, w, h, active) {
        ctx.clearRect(0, 0, w, h)
        const cy = h * 0.5
        const thick = 11
        const barEnd = capType === "square" ? w * 0.62 : w * 0.54
        ctx.fillStyle = active ? Theme.accentSoft : "rgba(255,255,255,0.22)"
        ctx.strokeStyle = active ? Theme.accent : Theme.textSecondary
        ctx.lineWidth = 1.6
        ctx.beginPath()
        if (capType === "round") {
            ctx.moveTo(4, cy - thick * 0.5)
            ctx.lineTo(w * 0.52, cy - thick * 0.5)
            ctx.arc(w * 0.52, cy, thick * 0.5, -Math.PI * 0.5, Math.PI * 0.5, false)
            ctx.lineTo(4, cy + thick * 0.5)
            ctx.closePath()
        } else {
            ctx.rect(4, cy - thick * 0.5, barEnd - 4, thick)
        }
        ctx.fill()
        ctx.stroke()

        ctx.strokeStyle = Theme.textMuted
        ctx.lineWidth = 1
        ctx.beginPath()
        ctx.moveTo(4, cy)
        ctx.lineTo(w - 6, cy)
        ctx.stroke()

        ctx.fillStyle = Theme.textPrimary
        ctx.beginPath()
        ctx.arc(w * 0.52, cy, 2.5, 0, Math.PI * 2)
        ctx.fill()
    }

    function drawJoinIcon(ctx, joinType, w, h, active) {
        ctx.clearRect(0, 0, w, h)
        const x0 = w * 0.25
        const y0 = h * 0.78
        const x1 = w * 0.25
        const y1 = h * 0.24
        const x2 = w * 0.78
        const y2 = h * 0.24
        ctx.lineWidth = 10
        ctx.lineCap = "butt"
        ctx.lineJoin = joinType === "round" ? "round" : (joinType === "bevel" ? "bevel" : "miter")
        ctx.strokeStyle = active ? Theme.accent : Theme.textSecondary
        ctx.beginPath()
        ctx.moveTo(x0, y0)
        ctx.lineTo(x1, y1)
        ctx.lineTo(x2, y2)
        ctx.stroke()

        ctx.lineWidth = 6.8
        ctx.strokeStyle = active ? Theme.accentSoft : Theme.bgRecessed
        ctx.beginPath()
        ctx.moveTo(x0, y0)
        ctx.lineTo(x1, y1)
        ctx.lineTo(x2, y2)
        ctx.stroke()

        ctx.fillStyle = Theme.textPrimary
        ctx.beginPath()
        ctx.arc(x1, y1, 2.3, 0, Math.PI * 2)
        ctx.fill()
    }

    function drawMarkerIcon(ctx, kind, isEnd, w, h, active) {
        ctx.clearRect(0, 0, w, h)
        const cy = h * 0.5
        const lineX0 = isEnd ? 8 : w * 0.42
        const lineX1 = isEnd ? w * 0.58 : w - 8
        const mx = isEnd ? w * 0.62 : w * 0.38
        ctx.strokeStyle = active ? Theme.accent : Theme.textPrimary
        ctx.fillStyle = active ? Theme.accent : Theme.textPrimary
        ctx.lineWidth = 1.6
        ctx.lineCap = "round"
        ctx.beginPath()
        ctx.moveTo(lineX0, cy)
        ctx.lineTo(lineX1, cy)
        ctx.stroke()

        if (kind === "arrow") {
            const dir = isEnd ? 1 : -1
            ctx.beginPath()
            ctx.moveTo(mx + dir * 7, cy)
            ctx.lineTo(mx - dir * 3, cy - 5)
            ctx.lineTo(mx - dir * 1, cy)
            ctx.lineTo(mx - dir * 3, cy + 5)
            ctx.closePath()
            ctx.fill()
        } else if (kind === "diamond") {
            ctx.beginPath()
            ctx.moveTo(mx, cy - 5.5)
            ctx.lineTo(mx + 6, cy)
            ctx.lineTo(mx, cy + 5.5)
            ctx.lineTo(mx - 6, cy)
            ctx.closePath()
            ctx.stroke()
        } else if (kind === "square") {
            ctx.strokeRect(mx - 4.5, cy - 4.5, 9, 9)
        } else {
            ctx.fillStyle = Theme.textMuted
            ctx.beginPath()
            ctx.arc(mx, cy, 2.2, 0, Math.PI * 2)
            ctx.fill()
        }
    }

    function drawBorderAlignIllustration(ctx, align, w, h, borderCol, active) {
        ctx.clearRect(0, 0, w, h)
        const pad = 11
        const rw = w - pad * 2
        const rh = h - pad * 2
        const bw = 6

        ctx.fillStyle = Theme.bgSurfaceHover
        ctx.fillRect(pad, pad, rw, rh)

        ctx.strokeStyle = active ? borderCol : Theme.textSecondary
        ctx.lineWidth = bw
        if (align === "inside") {
            ctx.strokeRect(pad + bw * 0.5, pad + bw * 0.5, rw - bw, rh - bw)
        } else if (align === "outside") {
            ctx.strokeRect(pad - bw * 0.5, pad - bw * 0.5, rw + bw, rh + bw)
        } else {
            ctx.strokeRect(pad, pad, rw, rh)
        }

        ctx.strokeStyle = Theme.textPrimary
        ctx.lineWidth = 1
        ctx.setLineDash([3, 2])
        ctx.strokeRect(pad, pad, rw, rh)
        ctx.setLineDash([])
    }

    ColumnLayout {
        visible: !root.isNonVisual
        Layout.fillWidth: true
        spacing: Theme.spaceSm

        Text {
            text: "STROKE"
            font.family: Theme.fontSans
            font.pixelSize: Theme.fontSizeXs
            font.weight: Font.DemiBold
            font.letterSpacing: 0.6
            color: Theme.accentText
        }

        AppButton {
            Layout.fillWidth: true
            iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_stroke_square.svg"
            iconSize: 14
            text: appController.selectedClipStrokeEnabled ? "Stroke: ON" : "Stroke: OFF"
            activeTone: appController.selectedClipStrokeEnabled ? "accent" : ""
            onClicked: appController.setSelectedLayerStroke(
                !appController.selectedClipStrokeEnabled,
                appController.selectedClipOutlineColor,
                appController.selectedClipOutlineWidth,
                appController.selectedClipStrokeStyle,
                true)
        }

        ColumnLayout {
            visible: appController.selectedClipStrokeEnabled
            Layout.fillWidth: true
            spacing: Theme.spaceSm

            ColorPickerPopover {
                Layout.fillWidth: true
                label: "Stroke Color"
                keyframeProp: "outlineColor"
                colorValue: appController.selectedClipOutlineColor
                onEditStarted: appController.timelineModel.beginUndoGroup()
                onEditFinished: appController.timelineModel.endUndoGroup()
                onColorEdited: (hexColor, commit) => appController.setSelectedLayerStroke(
                    appController.selectedClipStrokeEnabled,
                    hexColor,
                    appController.selectedClipOutlineWidth,
                    appController.selectedClipStrokeStyle,
                    commit)
            }

            JogRuler {
                Layout.fillWidth: true
                label: "Stroke Width"
                keyframeProp: "outlineWidth"
                minValue: 0
                maxValue: 32
                unitPerPx: 0.22
                snapStep: 1
                decimals: 0
                suffix: "px"
                value: appController.selectedClipOutlineWidth
                defaultValue: 4
                onEditStarted: appController.timelineModel.beginUndoGroup()
                onEditFinished: appController.timelineModel.endUndoGroup()
                onValueEdited: (v, commit) => appController.setSelectedLayerStroke(
                    appController.selectedClipStrokeEnabled,
                    appController.selectedClipOutlineColor,
                    Math.round(v),
                    appController.selectedClipStrokeStyle,
                    commit)
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 6

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 3
                    Repeater {
                        model: [
                            { kind: "butt", tip: "Butt Cap" },
                            { kind: "round", tip: "Round Cap" },
                            { kind: "square", tip: "Square Cap" }
                        ]
                        Rectangle {
                            id: capBtn
                            required property var modelData
                            readonly property bool active: appController.selectedClipStrokeCap === modelData.kind
                            Layout.fillWidth: true
                            Layout.preferredHeight: 30
                            radius: Theme.radiusXs
                            color: active ? Theme.accentSoft : (capMouse.containsMouse ? Theme.bgSurfaceHover : Theme.bgRecessed)
                            border.width: 1
                            border.color: active ? Theme.accent : Theme.borderSubtle
                            ToolTip.visible: capMouse.containsMouse
                            ToolTip.text: modelData.tip

                            Canvas {
                                anchors.fill: parent
                                anchors.margins: 2
                                readonly property bool isActive: capBtn.active
                                onIsActiveChanged: requestPaint()
                                onWidthChanged: requestPaint()
                                onHeightChanged: requestPaint()
                                onPaint: root.drawCapIcon(getContext("2d"), capBtn.modelData.kind, width, height, isActive)
                            }

                            MouseArea {
                                id: capMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: appController.setSelectedLayerStrokeStyleEx(
                                    capBtn.modelData.kind,
                                    appController.selectedClipStrokeJoin,
                                    appController.selectedClipStrokeStartMarker,
                                    appController.selectedClipStrokeEndMarker,
                                    true)
                            }
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 3
                    Repeater {
                        model: [
                            { kind: "miter", tip: "Miter Join" },
                            { kind: "round", tip: "Round Join" },
                            { kind: "bevel", tip: "Bevel Join" }
                        ]
                        Rectangle {
                            id: joinBtn
                            required property var modelData
                            readonly property bool active: appController.selectedClipStrokeJoin === modelData.kind
                            Layout.fillWidth: true
                            Layout.preferredHeight: 30
                            radius: Theme.radiusXs
                            color: active ? Theme.accentSoft : (joinMouse.containsMouse ? Theme.bgSurfaceHover : Theme.bgRecessed)
                            border.width: 1
                            border.color: active ? Theme.accent : Theme.borderSubtle
                            ToolTip.visible: joinMouse.containsMouse
                            ToolTip.text: modelData.tip

                            Canvas {
                                anchors.fill: parent
                                anchors.margins: 2
                                readonly property bool isActive: joinBtn.active
                                onIsActiveChanged: requestPaint()
                                onWidthChanged: requestPaint()
                                onHeightChanged: requestPaint()
                                onPaint: root.drawJoinIcon(getContext("2d"), joinBtn.modelData.kind, width, height, isActive)
                            }

                            MouseArea {
                                id: joinMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: appController.setSelectedLayerStrokeStyleEx(
                                    appController.selectedClipStrokeCap,
                                    joinBtn.modelData.kind,
                                    appController.selectedClipStrokeStartMarker,
                                    appController.selectedClipStrokeEndMarker,
                                    true)
                            }
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 6

                Rectangle {
                    id: startMarkerBtn
                    Layout.fillWidth: true
                    Layout.preferredHeight: 30
                    radius: Theme.radiusXs
                    color: startMarkerMouse.containsMouse || startMarkerPopup.opened ? Theme.bgSurfaceHover : Theme.bgRecessed
                    border.width: 1
                    border.color: appController.selectedClipStrokeStartMarker !== "none" ? Theme.accent : Theme.borderSubtle
                    ToolTip.visible: startMarkerMouse.containsMouse
                    ToolTip.text: "Start Marker: " + root.markerLabel(appController.selectedClipStrokeStartMarker)

                    Canvas {
                        anchors.fill: parent
                        anchors.margins: 2
                        readonly property string markerKind: appController.selectedClipStrokeStartMarker
                        onMarkerKindChanged: requestPaint()
                        onWidthChanged: requestPaint()
                        onHeightChanged: requestPaint()
                        onPaint: root.drawMarkerIcon(getContext("2d"), markerKind, false, width, height, markerKind !== "none")
                    }

                    MouseArea {
                        id: startMarkerMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: startMarkerPopup.open()
                    }

                    Popup {
                        id: startMarkerPopup
                        y: parent.height + 3
                        width: parent.width
                        padding: 4
                        background: Rectangle {
                            color: Theme.bgPopover
                            radius: Theme.radiusSm
                            border.width: 1
                            border.color: Theme.borderStrong
                        }
                        ColumnLayout {
                            anchors.fill: parent
                            spacing: 2
                            Repeater {
                                model: ["none", "arrow", "diamond", "square"]
                                AppButton {
                                    required property string modelData
                                    Layout.fillWidth: true
                                    text: root.markerLabel(modelData)
                                    activeTone: appController.selectedClipStrokeStartMarker === modelData ? "accent" : ""
                                    onClicked: {
                                        appController.setSelectedLayerStrokeStyleEx(
                                            appController.selectedClipStrokeCap,
                                            appController.selectedClipStrokeJoin,
                                            modelData,
                                            appController.selectedClipStrokeEndMarker,
                                            true)
                                        startMarkerPopup.close()
                                    }
                                }
                            }
                        }
                    }
                }

                Rectangle {
                    id: endMarkerBtn
                    Layout.fillWidth: true
                    Layout.preferredHeight: 30
                    radius: Theme.radiusXs
                    color: endMarkerMouse.containsMouse || endMarkerPopup.opened ? Theme.bgSurfaceHover : Theme.bgRecessed
                    border.width: 1
                    border.color: appController.selectedClipStrokeEndMarker !== "none" ? Theme.accent : Theme.borderSubtle
                    ToolTip.visible: endMarkerMouse.containsMouse
                    ToolTip.text: "End Marker: " + root.markerLabel(appController.selectedClipStrokeEndMarker)

                    Canvas {
                        anchors.fill: parent
                        anchors.margins: 2
                        readonly property string markerKind: appController.selectedClipStrokeEndMarker
                        onMarkerKindChanged: requestPaint()
                        onWidthChanged: requestPaint()
                        onHeightChanged: requestPaint()
                        onPaint: root.drawMarkerIcon(getContext("2d"), markerKind, true, width, height, markerKind !== "none")
                    }

                    MouseArea {
                        id: endMarkerMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: endMarkerPopup.open()
                    }

                    Popup {
                        id: endMarkerPopup
                        y: parent.height + 3
                        width: parent.width
                        padding: 4
                        background: Rectangle {
                            color: Theme.bgPopover
                            radius: Theme.radiusSm
                            border.width: 1
                            border.color: Theme.borderStrong
                        }
                        ColumnLayout {
                            anchors.fill: parent
                            spacing: 2
                            Repeater {
                                model: ["none", "arrow", "diamond", "square"]
                                AppButton {
                                    required property string modelData
                                    Layout.fillWidth: true
                                    text: root.markerLabel(modelData)
                                    activeTone: appController.selectedClipStrokeEndMarker === modelData ? "accent" : ""
                                    onClicked: {
                                        appController.setSelectedLayerStrokeStyleEx(
                                            appController.selectedClipStrokeCap,
                                            appController.selectedClipStrokeJoin,
                                            appController.selectedClipStrokeStartMarker,
                                            modelData,
                                            true)
                                        endMarkerPopup.close()
                                    }
                                }
                            }
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 4

                Repeater {
                    model: [
                        { value: "square", label: "Edge", icon: "qrc:/qt/qml/Cernia/resources/icons/ic_stroke_square.svg" },
                        { value: "round", label: "Round", icon: "qrc:/qt/qml/Cernia/resources/icons/ic_stroke_round.svg" },
                        { value: "offset_square", label: "Offset", icon: "qrc:/qt/qml/Cernia/resources/icons/ic_stroke_offset.svg" }
                    ]

                    AppButton {
                        required property var modelData
                        Layout.fillWidth: true
                        iconSource: modelData.icon
                        iconSize: 13
                        text: modelData.label
                        activeTone: appController.selectedClipStrokeStyle === modelData.value ? "accent" : ""
                        onClicked: appController.setSelectedLayerStroke(
                            appController.selectedClipStrokeEnabled,
                            appController.selectedClipOutlineColor,
                            appController.selectedClipOutlineWidth,
                            modelData.value,
                            true)
                    }
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: Theme.borderSubtle
        }

        Text {
            text: "BORDER"
            font.family: Theme.fontSans
            font.pixelSize: Theme.fontSizeXs
            font.weight: Font.DemiBold
            font.letterSpacing: 0.6
            color: Theme.accentText
        }

        AppButton {
            Layout.fillWidth: true
            iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_border.svg"
            iconSize: 14
            text: appController.selectedClipBorderEnabled ? "Border: ON" : "Border: OFF"
            activeTone: appController.selectedClipBorderEnabled ? "accent" : ""
            onClicked: appController.setSelectedLayerBorder(
                !appController.selectedClipBorderEnabled,
                appController.selectedClipBorderColor,
                appController.selectedClipBorderWidth,
                appController.selectedClipBorderAlign,
                true)
        }

        ColumnLayout {
            visible: appController.selectedClipBorderEnabled
            Layout.fillWidth: true
            spacing: Theme.spaceSm

            ColorPickerPopover {
                Layout.fillWidth: true
                label: "Border Color"
                keyframeProp: "borderColor"
                colorValue: appController.selectedClipBorderColor
                onEditStarted: appController.timelineModel.beginUndoGroup()
                onEditFinished: appController.timelineModel.endUndoGroup()
                onColorEdited: (hexColor, commit) => appController.setSelectedLayerBorder(
                    appController.selectedClipBorderEnabled,
                    hexColor,
                    appController.selectedClipBorderWidth,
                    appController.selectedClipBorderAlign,
                    commit)
            }

            JogRuler {
                Layout.fillWidth: true
                label: "Border Width"
                keyframeProp: "borderWidth"
                minValue: 0
                maxValue: 32
                unitPerPx: 0.22
                snapStep: 1
                decimals: 0
                suffix: "px"
                value: appController.selectedClipBorderWidth
                defaultValue: 4
                onEditStarted: appController.timelineModel.beginUndoGroup()
                onEditFinished: appController.timelineModel.endUndoGroup()
                onValueEdited: (v, commit) => appController.setSelectedLayerBorder(
                    appController.selectedClipBorderEnabled,
                    appController.selectedClipBorderColor,
                    Math.round(v),
                    appController.selectedClipBorderAlign,
                    commit)
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 6

                Repeater {
                    model: [
                        { label: "Inside", value: "inside" },
                        { label: "Center", value: "center" },
                        { label: "Outside", value: "outside" }
                    ]

                    Rectangle {
                        id: alignCard
                        required property var modelData
                        readonly property bool active: appController.selectedClipBorderAlign === modelData.value
                        Layout.fillWidth: true
                        Layout.preferredHeight: 62
                        radius: Theme.radiusXs
                        color: active ? Theme.accentSoft : (alignMouse.containsMouse ? Theme.bgSurfaceHover : Theme.bgRecessed)
                        border.width: 1
                        border.color: active ? Theme.accent : Theme.borderSubtle

                        ColumnLayout {
                            anchors.fill: parent
                            anchors.margins: 4
                            spacing: 2

                            Canvas {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                readonly property bool isActive: alignCard.active
                                readonly property string borderHex: appController.selectedClipBorderColor
                                onIsActiveChanged: requestPaint()
                                onBorderHexChanged: requestPaint()
                                onWidthChanged: requestPaint()
                                onHeightChanged: requestPaint()
                                onPaint: root.drawBorderAlignIllustration(
                                    getContext("2d"),
                                    alignCard.modelData.value,
                                    width,
                                    height,
                                    borderHex,
                                    isActive)
                            }

                            Text {
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignHCenter
                                text: alignCard.modelData.label
                                font.family: Theme.fontSans
                                font.pixelSize: 10
                                font.weight: alignCard.active ? Font.DemiBold : Font.Medium
                                color: alignCard.active ? Theme.accentText : Theme.textSecondary
                            }
                        }

                        MouseArea {
                            id: alignMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: appController.setSelectedLayerBorder(
                                appController.selectedClipBorderEnabled,
                                appController.selectedClipBorderColor,
                                appController.selectedClipBorderWidth,
                                alignCard.modelData.value,
                                true)
                        }
                    }
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: Theme.borderSubtle
        }

        Text {
            text: "SHADOW"
            font.family: Theme.fontSans
            font.pixelSize: Theme.fontSizeXs
            font.weight: Font.DemiBold
            font.letterSpacing: 0.6
            color: Theme.accentText
        }

        AppButton {
            Layout.fillWidth: true
            iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_shadow.svg"
            iconSize: 14
            text: appController.selectedClipShadowEnabled ? "Shadow: ON" : "Shadow: OFF"
            activeTone: appController.selectedClipShadowEnabled ? "accent" : ""
            onClicked: appController.setSelectedLayerShadow(
                !appController.selectedClipShadowEnabled,
                appController.selectedClipShadowColor,
                appController.selectedClipShadowAlpha,
                appController.selectedClipShadowBlur,
                appController.selectedClipShadowOffsetX,
                appController.selectedClipShadowOffsetY,
                true)
        }

        ColumnLayout {
            visible: appController.selectedClipShadowEnabled
            Layout.fillWidth: true
            spacing: Theme.spaceSm

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 54
                radius: Theme.radiusXs
                color: Theme.bgRecessed
                border.width: 1
                border.color: Theme.borderSubtle
                clip: true

                Rectangle {
                    width: 44
                    height: 26
                    radius: 5
                    x: parent.width * 0.5 - 22 + Math.max(-18, Math.min(18, appController.selectedClipShadowOffsetX * 0.3))
                    y: parent.height * 0.5 - 13 + Math.max(-12, Math.min(12, appController.selectedClipShadowOffsetY * 0.3))
                    color: appController.selectedClipShadowColor === "transparent" ? "transparent" : appController.selectedClipShadowColor
                    opacity: appController.selectedClipShadowAlpha
                }
                Rectangle {
                    anchors.centerIn: parent
                    width: 44
                    height: 26
                    radius: 5
                    color: Theme.bgSurfaceHover
                    border.width: 1
                    border.color: Theme.textPrimary
                    Text {
                        anchors.centerIn: parent
                        text: "Aa"
                        font.family: Theme.fontSans
                        font.pixelSize: 11
                        font.weight: Font.Bold
                        color: Theme.textPrimary
                    }
                }
            }

            ColorPickerPopover {
                Layout.fillWidth: true
                label: "Shadow Color"
                keyframeProp: "shadowColor"
                colorValue: appController.selectedClipShadowColor
                allowTransparent: true
                onEditStarted: appController.timelineModel.beginUndoGroup()
                onEditFinished: appController.timelineModel.endUndoGroup()
                onColorEdited: (hexColor, commit) => appController.setSelectedLayerShadow(
                    appController.selectedClipShadowEnabled,
                    hexColor,
                    appController.selectedClipShadowAlpha,
                    appController.selectedClipShadowBlur,
                    appController.selectedClipShadowOffsetX,
                    appController.selectedClipShadowOffsetY,
                    commit)
            }

            AppSlider {
                Layout.fillWidth: true
                label: "Alpha"
                keyframeProp: "shadowAlpha"
                from: 0
                to: 1
                displayMultiplier: 100
                decimals: 0
                suffix: "%"
                value: appController.selectedClipShadowAlpha
                defaultValue: 0.6
                onEditStarted: appController.timelineModel.beginUndoGroup()
                onEditFinished: appController.timelineModel.endUndoGroup()
                onValueEdited: (v, commit) => appController.setSelectedLayerShadow(
                    appController.selectedClipShadowEnabled,
                    appController.selectedClipShadowColor,
                    v,
                    appController.selectedClipShadowBlur,
                    appController.selectedClipShadowOffsetX,
                    appController.selectedClipShadowOffsetY,
                    commit)
            }

            AppSlider {
                Layout.fillWidth: true
                label: "Blur"
                keyframeProp: "shadowBlur"
                from: 0
                to: 32
                stepSize: 1
                decimals: 0
                suffix: "px"
                value: appController.selectedClipShadowBlur
                defaultValue: 12
                onEditStarted: appController.timelineModel.beginUndoGroup()
                onEditFinished: appController.timelineModel.endUndoGroup()
                onValueEdited: (v, commit) => appController.setSelectedLayerShadow(
                    appController.selectedClipShadowEnabled,
                    appController.selectedClipShadowColor,
                    appController.selectedClipShadowAlpha,
                    Math.round(v),
                    appController.selectedClipShadowOffsetX,
                    appController.selectedClipShadowOffsetY,
                    commit)
            }

            AppSlider {
                Layout.fillWidth: true
                label: "Offset X"
                keyframeProp: "shadowOffsetX"
                from: -80
                to: 80
                centeredZero: true
                decimals: 0
                suffix: "px"
                value: appController.selectedClipShadowOffsetX
                defaultValue: 6
                onEditStarted: appController.timelineModel.beginUndoGroup()
                onEditFinished: appController.timelineModel.endUndoGroup()
                onValueEdited: (v, commit) => appController.setSelectedLayerShadow(
                    appController.selectedClipShadowEnabled,
                    appController.selectedClipShadowColor,
                    appController.selectedClipShadowAlpha,
                    appController.selectedClipShadowBlur,
                    v,
                    appController.selectedClipShadowOffsetY,
                    commit)
            }

            AppSlider {
                Layout.fillWidth: true
                label: "Offset Y"
                keyframeProp: "shadowOffsetY"
                from: -80
                to: 80
                centeredZero: true
                decimals: 0
                suffix: "px"
                value: appController.selectedClipShadowOffsetY
                defaultValue: 6
                onEditStarted: appController.timelineModel.beginUndoGroup()
                onEditFinished: appController.timelineModel.endUndoGroup()
                onValueEdited: (v, commit) => appController.setSelectedLayerShadow(
                    appController.selectedClipShadowEnabled,
                    appController.selectedClipShadowColor,
                    appController.selectedClipShadowAlpha,
                    appController.selectedClipShadowBlur,
                    appController.selectedClipShadowOffsetX,
                    v,
                    commit)
            }
        }
    }

    Text {
        visible: root.isNonVisual
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        text: "Not applicable to Audio, Null or Camera layers. Use Move & Transform."
        font.family: Theme.fontSans
        font.pixelSize: Theme.fontSizeXs
        color: Theme.textMuted
    }
}
