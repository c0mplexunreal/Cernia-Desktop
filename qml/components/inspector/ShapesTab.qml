import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../../theme"
import ".."

Flickable {
    id: root
    signal shapeInserted(string shapeType)

    clip: true
    contentHeight: contentCol.implicitHeight + Theme.spaceMd * 2
    boundsBehavior: Flickable.StopAtBounds

    ScrollBar.vertical: ScrollBar {
        policy: ScrollBar.AsNeeded
        width: 6
        contentItem: Rectangle {
            radius: 3
            color: parent.pressed || parent.hovered ? Theme.scrollThumbHover : Theme.scrollThumb
        }
        background: Item {}
    }

    readonly property var shapeItems: [
        { label: "Rect", value: "rect" },
        { label: "Rounded", value: "roundedRect" },
        { label: "Ellipse", value: "ellipse" },
        { label: "Triangle", value: "triangle" },
        { label: "Diamond", value: "diamond" },
        { label: "Pentagon", value: "pentagon" },
        { label: "Hexagon", value: "hexagon" },
        { label: "Octagon", value: "octagon" },
        { label: "Polygon", value: "polygon" },
        { label: "Star", value: "star" },
        { label: "Arrow", value: "arrow" },
        { label: "Plus", value: "plus" },
        { label: "Heart", value: "heart" },
        { label: "Ring", value: "ring" },
        { label: "Pie", value: "pie" },
        { label: "Bubble", value: "speechBubble" },
        { label: "Line", value: "line" }
    ]

    function drawShape(ctx, kind, w, h, strokeColor, fillColor) {
        const cx = w * 0.5
        const cy = h * 0.5
        const u = Math.min(w * 0.34, h * 0.36)
        const isWide = (kind === "rect" || kind === "roundedRect" || kind === "arrow" || kind === "speechBubble" || kind === "line")
        const rx = isWide ? w * 0.33 : u
        const ry = isWide ? h * 0.30 : u
        const left = cx - rx
        const top = cy - ry
        const sw = rx * 2
        const sh = ry * 2

        function regularPoly(sides, phaseOffset) {
            ctx.beginPath()
            for (let i = 0; i < sides; ++i) {
                const a = phaseOffset + i * (2 * Math.PI / sides)
                const px = cx + Math.cos(a) * rx
                const py = cy + Math.sin(a) * ry
                if (i === 0) ctx.moveTo(px, py)
                else ctx.lineTo(px, py)
            }
            ctx.closePath()
        }

        ctx.clearRect(0, 0, w, h)
        ctx.fillStyle = fillColor
        ctx.strokeStyle = strokeColor
        ctx.lineWidth = 1.75
        ctx.lineCap = "round"
        ctx.lineJoin = "round"

        if (kind === "rect") {
            ctx.beginPath()
            ctx.rect(left, top + sh * 0.08, sw, sh * 0.84)
        } else if (kind === "roundedRect") {
            const r = Math.min(sw, sh) * 0.24
            const y0 = top + sh * 0.08
            const hh = sh * 0.84
            ctx.beginPath()
            ctx.moveTo(left + r, y0)
            ctx.lineTo(left + sw - r, y0)
            ctx.quadraticCurveTo(left + sw, y0, left + sw, y0 + r)
            ctx.lineTo(left + sw, y0 + hh - r)
            ctx.quadraticCurveTo(left + sw, y0 + hh, left + sw - r, y0 + hh)
            ctx.lineTo(left + r, y0 + hh)
            ctx.quadraticCurveTo(left, y0 + hh, left, y0 + hh - r)
            ctx.lineTo(left, y0 + r)
            ctx.quadraticCurveTo(left, y0, left + r, y0)
            ctx.closePath()
        } else if (kind === "ellipse") {
            ctx.beginPath()
            ctx.ellipse(left, top, sw, sh)
        } else if (kind === "triangle") {
            ctx.beginPath()
            ctx.moveTo(cx, top)
            ctx.lineTo(left + sw, top + sh)
            ctx.lineTo(left, top + sh)
            ctx.closePath()
        } else if (kind === "diamond") {
            ctx.beginPath()
            ctx.moveTo(cx, top)
            ctx.lineTo(left + sw, cy)
            ctx.lineTo(cx, top + sh)
            ctx.lineTo(left, cy)
            ctx.closePath()
        } else if (kind === "pentagon") {
            regularPoly(5, -Math.PI * 0.5)
        } else if (kind === "hexagon") {
            regularPoly(6, -Math.PI * 0.5)
        } else if (kind === "octagon") {
            regularPoly(8, -Math.PI * 0.5 + Math.PI / 8)
        } else if (kind === "polygon") {
            regularPoly(7, -Math.PI * 0.5)
        } else if (kind === "star") {
            ctx.beginPath()
            for (let i = 0; i < 10; ++i) {
                const a = -Math.PI * 0.5 + i * Math.PI / 5
                const rr = (i % 2 === 1) ? 0.44 : 1.0
                const px = cx + Math.cos(a) * rx * rr
                const py = cy + Math.sin(a) * ry * rr
                if (i === 0) ctx.moveTo(px, py)
                else ctx.lineTo(px, py)
            }
            ctx.closePath()
        } else if (kind === "arrow") {
            const st = cy - sh * 0.20
            const sb = cy + sh * 0.20
            const hx = left + sw * 0.54
            ctx.beginPath()
            ctx.moveTo(left, st)
            ctx.lineTo(hx, st)
            ctx.lineTo(hx, top)
            ctx.lineTo(left + sw, cy)
            ctx.lineTo(hx, top + sh)
            ctx.lineTo(hx, sb)
            ctx.lineTo(left, sb)
            ctx.closePath()
        } else if (kind === "plus") {
            const ax = sw * 0.19
            const ay = sh * 0.19
            ctx.beginPath()
            ctx.moveTo(cx - ax, top)
            ctx.lineTo(cx + ax, top)
            ctx.lineTo(cx + ax, cy - ay)
            ctx.lineTo(left + sw, cy - ay)
            ctx.lineTo(left + sw, cy + ay)
            ctx.lineTo(cx + ax, cy + ay)
            ctx.lineTo(cx + ax, top + sh)
            ctx.lineTo(cx - ax, top + sh)
            ctx.lineTo(cx - ax, cy + ay)
            ctx.lineTo(left, cy + ay)
            ctx.lineTo(left, cy - ay)
            ctx.lineTo(cx - ax, cy - ay)
            ctx.closePath()
        } else if (kind === "heart") {
            ctx.beginPath()
            ctx.moveTo(cx, top + sh * 0.94)
            ctx.bezierCurveTo(left - sw * 0.08, cy + sh * 0.16, left + sw * 0.04, top - sh * 0.10, cx, top + sh * 0.28)
            ctx.bezierCurveTo(left + sw * 0.96, top - sh * 0.10, left + sw * 1.08, cy + sh * 0.16, cx, top + sh * 0.94)
            ctx.closePath()
        } else if (kind === "ring") {
            ctx.beginPath()
            ctx.arc(cx, cy, Math.min(rx, ry), 0, Math.PI * 2, false)
            ctx.arc(cx, cy, Math.min(rx, ry) * 0.52, 0, Math.PI * 2, true)
            ctx.closePath()
            ctx.fill("evenodd")
            ctx.stroke()
            return
        } else if (kind === "pie") {
            ctx.beginPath()
            ctx.moveTo(cx, cy)
            ctx.arc(cx, cy, Math.min(rx, ry), -0.6, Math.PI * 1.65, false)
            ctx.closePath()
        } else if (kind === "speechBubble") {
            const bh = sh * 0.72
            const r = Math.min(sw, bh) * 0.26
            ctx.beginPath()
            ctx.moveTo(left + r, top)
            ctx.lineTo(left + sw - r, top)
            ctx.quadraticCurveTo(left + sw, top, left + sw, top + r)
            ctx.lineTo(left + sw, top + bh - r)
            ctx.quadraticCurveTo(left + sw, top + bh, left + sw - r, top + bh)
            ctx.lineTo(left + sw * 0.44, top + bh)
            ctx.lineTo(left + sw * 0.18, top + sh)
            ctx.lineTo(left + sw * 0.26, top + bh)
            ctx.lineTo(left + r, top + bh)
            ctx.quadraticCurveTo(left, top + bh, left, top + bh - r)
            ctx.lineTo(left, top + r)
            ctx.quadraticCurveTo(left, top, left + r, top)
            ctx.closePath()
        } else if (kind === "line") {
            ctx.beginPath()
            ctx.moveTo(left, cy)
            ctx.lineTo(left + sw, cy)
            ctx.lineWidth = 3.0
            ctx.stroke()
            return
        }
        ctx.fill()
        ctx.stroke()
    }

    ColumnLayout {
        id: contentCol
        width: Math.max(120, root.width - Theme.spaceMd * 2)
        x: Theme.spaceMd
        y: Theme.spaceMd
        spacing: Theme.spaceSm

        RowLayout {
            Layout.fillWidth: true
            spacing: 6

            AppButton {
                Layout.fillWidth: true
                Layout.preferredHeight: 32
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_pen.svg"
                iconSize: 14
                text: "Vector Path"
                variant: "secondary"
                activeTone: appController.previewDrawMode === "vector" ? "accent" : ""
                tooltipText: "Draw Bezier vector path directly on preview"
                onClicked: appController.setPreviewDrawMode(appController.previewDrawMode === "vector" ? "" : "vector")
            }

            AppButton {
                Layout.fillWidth: true
                Layout.preferredHeight: 32
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_brush.svg"
                iconSize: 14
                text: "Freehand"
                variant: "secondary"
                activeTone: appController.previewDrawMode === "freehand" ? "accent" : ""
                tooltipText: "Sketch smooth freehand strokes directly on preview"
                onClicked: appController.setPreviewDrawMode(appController.previewDrawMode === "freehand" ? "" : "freehand")
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Text {
                Layout.fillWidth: true
                text: "SHAPES"
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontSizeXs
                font.weight: Font.DemiBold
                font.letterSpacing: 0.5
                color: Theme.textMuted
            }
            Text {
                text: root.shapeItems.length + " presets"
                font.family: Theme.fontMono
                font.pixelSize: 10
                color: Theme.textMuted
            }
        }

        Text {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            text: "Click any shape to insert at the playhead and adjust corners, sides and trim path in Edit."
            font.family: Theme.fontSans
            font.pixelSize: 11
            color: Theme.textMuted
        }

        GridLayout {
            Layout.fillWidth: true
            columns: contentCol.width >= 260 ? 3 : 2
            columnSpacing: 6
            rowSpacing: 6

            Repeater {
                model: root.shapeItems

                Rectangle {
                    id: shapeCard
                    required property var modelData
                    readonly property bool isCurrent: appController.selectedClipIsShape && appController.selectedClipShapeType === modelData.value

                    Layout.fillWidth: true
                    Layout.preferredHeight: 68
                    radius: Theme.radiusSm
                    color: shapeMouse.containsMouse ? Theme.bgSurfaceHover : Theme.bgRecessed
                    border.width: 1
                    border.color: isCurrent
                        ? Theme.accent
                        : (shapeMouse.containsMouse ? Theme.borderStrong : Theme.borderSubtle)

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 6
                        spacing: 2

                        Canvas {
                            id: shapeCanvas
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            renderStrategy: Canvas.Cooperative
                            antialiasing: true
                            readonly property string strokeCol: shapeCard.isCurrent ? Theme.accent.toString() : Theme.textPrimary.toString()
                            readonly property string fillCol: Theme.withAlpha(shapeCard.isCurrent ? Theme.accent : Theme.layerColorShape, shapeMouse.containsMouse ? 0.30 : 0.16).toString()
                            onStrokeColChanged: requestPaint()
                            onFillColChanged: requestPaint()
                            onWidthChanged: requestPaint()
                            onHeightChanged: requestPaint()
                            onPaint: {
                                const ctx = getContext("2d")
                                root.drawShape(ctx, shapeCard.modelData.value, width, height, strokeCol, fillCol)
                            }
                        }

                        Text {
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            text: shapeCard.modelData.label
                            elide: Text.ElideRight
                            font.family: Theme.fontSans
                            font.pixelSize: 10
                            font.weight: shapeCard.isCurrent ? Font.DemiBold : Font.Medium
                            color: shapeCard.isCurrent ? Theme.textPrimary : Theme.textSecondary
                        }
                    }

                    MouseArea {
                        id: shapeMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            appController.setActivePane("timeline")
                            const id = appController.addShapeClipAtPlayhead(shapeCard.modelData.value)
                            if (id > 0) root.shapeInserted(shapeCard.modelData.value)
                        }
                    }
                }
            }
        }
    }
}
