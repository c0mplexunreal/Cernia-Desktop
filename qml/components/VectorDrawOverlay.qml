import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../theme"

Item {
    id: root
    readonly property string mode: appController.previewDrawMode
    visible: mode !== "" && appController.previewMode === "program"
    focus: visible

    readonly property real seqW: Math.max(1, appController.sequenceWidth)
    readonly property real seqH: Math.max(1, appController.sequenceHeight)
    readonly property real mapX: width / seqW
    readonly property real mapY: height / seqH

    property var draftNodes: []
    property var freehandPts: []
    property var editNodes: []
    property bool draftClosed: false
    property bool draftFill: true
    property string brushColor: "#ffffff"
    property int strokeWidth: 4

    property int dragNodeIdx: -1
    property string dragPart: ""
    property bool isDragging: false
    property int activeVectorIdx: -1
    property double hoverSeqX: 0
    property double hoverSeqY: 0
    property bool hasHover: false
    property double lastClickTime: 0
    property int lastClickNode: -1

    readonly property var swatches: ["#ffffff", "#38bdf8", "#a855f7", "#ef4444", "#22c55e", "#f59e0b", "#18181b"]
    readonly property var widths: [2, 4, 8, 14, 22]

    readonly property bool isEditableVector: appController.selectedClipIsShape &&
        (appController.selectedClipShapeType === "vectorPath" || appController.selectedClipShapeType === "freehand")

    readonly property var worldXform: appController.selectedClipWorldTransform
    readonly property real worldZScale: 1000.0 / Math.max(1.0, Math.min(1001000.0, 1000.0 - (worldXform.offsetZ || 0)))
    readonly property real worldScale: (worldXform.scale || 1.0) * worldZScale
    readonly property real worldScaleY: (worldXform.scaleY || 1.0) * worldZScale
    readonly property real worldOffsetX: worldXform.offsetX || 0
    readonly property real worldOffsetY: worldXform.offsetY || 0
    readonly property real worldRotation: worldXform.rotationDeg || 0
    readonly property real clipPivotX: appController.selectedClipPivotX
    readonly property real clipPivotY: appController.selectedClipPivotY

    function seqToPreview(sx, sy) {
        return { x: (sx / seqW + 0.5) * width, y: (sy / seqH + 0.5) * height }
    }

    function previewToSeq(px, py) {
        return {
            x: (px / Math.max(1, width) - 0.5) * seqW,
            y: (py / Math.max(1, height) - 0.5) * seqH
        }
    }

    function localToPreview(lx, ly) {
        const cx = width * 0.5 + worldOffsetX * mapX
        const cy = height * 0.5 + worldOffsetY * mapY
        const pvX = clipPivotX * mapX
        const pvY = clipPivotY * mapY
        const rx = lx * worldScale * mapX - pvX
        const ry = ly * worldScaleY * mapY - pvY
        const rad = worldRotation * Math.PI / 180.0
        const ca = Math.cos(rad)
        const sa = Math.sin(rad)
        return { x: cx + pvX + rx * ca - ry * sa, y: cy + pvY + rx * sa + ry * ca }
    }

    function previewToLocal(px, py) {
        const cx = width * 0.5 + worldOffsetX * mapX
        const cy = height * 0.5 + worldOffsetY * mapY
        const pvX = clipPivotX * mapX
        const pvY = clipPivotY * mapY
        const dx = px - (cx + pvX)
        const dy = py - (cy + pvY)
        const rad = -worldRotation * Math.PI / 180.0
        const ca = Math.cos(rad)
        const sa = Math.sin(rad)
        const ux = dx * ca - dy * sa + pvX
        const uy = dx * sa + dy * ca + pvY
        return {
            x: ux / Math.max(0.0001, worldScale * mapX),
            y: uy / Math.max(0.0001, worldScaleY * mapY)
        }
    }

    function cloneNodes(src) {
        const out = []
        for (let i = 0; i < src.length; ++i) {
            const n = src[i]
            out.push({ x: n.x, y: n.y, ix: n.ix || 0, iy: n.iy || 0, ox: n.ox || 0, oy: n.oy || 0 })
        }
        return out
    }

    function loadEditNodes() {
        if (root.mode !== "editPoints" || !root.isEditableVector) {
            root.editNodes = []
            drawCanvas.requestPaint()
            return
        }
        try {
            const parsed = JSON.parse(appController.selectedClipVectorPathData || "[]")
            root.editNodes = Array.isArray(parsed) ? cloneNodes(parsed) : []
        } catch (e) {
            root.editNodes = []
        }
        drawCanvas.requestPaint()
    }

    function centerAndCommit(shapeType, rawNodes, closed, fillMode, fillColor, strokeColor, strokeW) {
        if (rawNodes.length < 2) return -1
        let minX = Infinity, maxX = -Infinity, minY = Infinity, maxY = -Infinity
        for (let i = 0; i < rawNodes.length; ++i) {
            const n = rawNodes[i]
            minX = Math.min(minX, n.x, n.x + (n.ix || 0), n.x + (n.ox || 0))
            maxX = Math.max(maxX, n.x, n.x + (n.ix || 0), n.x + (n.ox || 0))
            minY = Math.min(minY, n.y, n.y + (n.iy || 0), n.y + (n.oy || 0))
            maxY = Math.max(maxY, n.y, n.y + (n.iy || 0), n.y + (n.oy || 0))
        }
        const cx = (minX + maxX) * 0.5
        const cy = (minY + maxY) * 0.5
        const centered = []
        for (let i = 0; i < rawNodes.length; ++i) {
            const n = rawNodes[i]
            centered.push({
                x: Math.round((n.x - cx) * 100) / 100,
                y: Math.round((n.y - cy) * 100) / 100,
                ix: Math.round((n.ix || 0) * 100) / 100,
                iy: Math.round((n.iy || 0) * 100) / 100,
                ox: Math.round((n.ox || 0) * 100) / 100,
                oy: Math.round((n.oy || 0) * 100) / 100
            })
        }
        return appController.addVectorClipAtPlayhead(
            shapeType,
            JSON.stringify(centered),
            closed,
            cx,
            cy,
            fillMode,
            fillColor,
            strokeColor,
            strokeW)
    }

    function perpendicularDist(pt, a, b) {
        const dx = b.x - a.x
        const dy = b.y - a.y
        const lenSq = dx * dx + dy * dy
        if (lenSq < 1e-6) return Math.hypot(pt.x - a.x, pt.y - a.y)
        const t = Math.max(0, Math.min(1, ((pt.x - a.x) * dx + (pt.y - a.y) * dy) / lenSq))
        return Math.hypot(pt.x - (a.x + t * dx), pt.y - (a.y + t * dy))
    }

    function rdpSimplify(points, epsilon) {
        if (points.length <= 2) return points.slice()
        let maxD = 0
        let idx = 0
        const first = points[0]
        const last = points[points.length - 1]
        for (let i = 1; i < points.length - 1; ++i) {
            const d = perpendicularDist(points[i], first, last)
            if (d > maxD) {
                maxD = d
                idx = i
            }
        }
        if (maxD > epsilon) {
            const left = rdpSimplify(points.slice(0, idx + 1), epsilon)
            const right = rdpSimplify(points.slice(idx), epsilon)
            return left.slice(0, left.length - 1).concat(right)
        }
        return [first, last]
    }

    function smoothPolylineToBezier(pts) {
        const out = []
        const n = pts.length
        for (let i = 0; i < n; ++i) {
            const p = pts[i]
            let ix = 0, iy = 0, ox = 0, oy = 0
            if (n >= 3) {
                const prev = pts[Math.max(0, i - 1)]
                const next = pts[Math.min(n - 1, i + 1)]
                const tx = (next.x - prev.x) * 0.2
                const ty = (next.y - prev.y) * 0.2
                if (i > 0) { ix = -tx; iy = -ty }
                if (i < n - 1) { ox = tx; oy = ty }
            }
            out.push({ x: p.x, y: p.y, ix: ix, iy: iy, ox: ox, oy: oy })
        }
        return out
    }

    function commitDraftVector(forceClose) {
        const closed = forceClose !== undefined ? forceClose : root.draftClosed
        if (root.draftNodes.length >= 2) {
            const fillMode = (closed && root.draftFill) ? "solid" : "none"
            centerAndCommit("vectorPath", root.draftNodes, closed, fillMode, root.brushColor, root.brushColor, root.strokeWidth)
        }
        root.draftNodes = []
        root.draftClosed = false
        root.activeVectorIdx = -1
        appController.setPreviewDrawMode("")
        drawCanvas.requestPaint()
    }

    function finishAction() {
        if (root.mode === "vector") {
            commitDraftVector(root.draftClosed)
        } else {
            root.draftNodes = []
            root.freehandPts = []
            appController.setPreviewDrawMode("")
            drawCanvas.requestPaint()
        }
    }

    function cancelAction() {
        root.draftNodes = []
        root.freehandPts = []
        root.activeVectorIdx = -1
        root.dragNodeIdx = -1
        root.isDragging = false
        appController.setPreviewDrawMode("")
        drawCanvas.requestPaint()
    }

    function persistEditNodes(commit) {
        const clean = []
        for (let i = 0; i < root.editNodes.length; ++i) {
            const n = root.editNodes[i]
            clean.push({
                x: Math.round(n.x * 100) / 100,
                y: Math.round(n.y * 100) / 100,
                ix: Math.round((n.ix || 0) * 100) / 100,
                iy: Math.round((n.iy || 0) * 100) / 100,
                ox: Math.round((n.ox || 0) * 100) / 100,
                oy: Math.round((n.oy || 0) * 100) / 100
            })
        }
        appController.setSelectedLayerVectorPath(JSON.stringify(clean), appController.selectedClipVectorClosed, commit)
    }

    function toggleSmoothNode(idx) {
        if (idx < 0 || idx >= root.editNodes.length) return
        const arr = cloneNodes(root.editNodes)
        const n = arr[idx]
        const hasHandle = Math.abs(n.ix) > 0.5 || Math.abs(n.iy) > 0.5 || Math.abs(n.ox) > 0.5 || Math.abs(n.oy) > 0.5
        if (hasHandle) {
            n.ix = 0; n.iy = 0; n.ox = 0; n.oy = 0
        } else if (arr.length >= 2) {
            const closed = appController.selectedClipVectorClosed
            const prev = idx > 0 ? arr[idx - 1] : (closed ? arr[arr.length - 1] : arr[idx])
            const next = idx < arr.length - 1 ? arr[idx + 1] : (closed ? arr[0] : arr[idx])
            const tx = (next.x - prev.x) * 0.22
            const ty = (next.y - prev.y) * 0.22
            n.ix = -tx; n.iy = -ty; n.ox = tx; n.oy = ty
        }
        root.editNodes = arr
        persistEditNodes(true)
        drawCanvas.requestPaint()
    }

    onModeChanged: {
        root.draftNodes = []
        root.freehandPts = []
        root.activeVectorIdx = -1
        root.dragNodeIdx = -1
        root.isDragging = false
        if (mode === "editPoints") loadEditNodes()
        drawCanvas.requestPaint()
    }

    Connections {
        target: appController
        function onSelectedClipInfoChanged() {
            if (root.mode === "editPoints" && !root.isDragging) {
                if (!root.isEditableVector) appController.setPreviewDrawMode("")
                else root.loadEditNodes()
            }
        }
        function onSelectedClipOverlayChanged() {
            if (root.mode === "editPoints") drawCanvas.requestPaint()
        }
    }

    Canvas {
        id: drawCanvas
        anchors.fill: parent
        antialiasing: true
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()

        onPaint: {
            const ctx = getContext("2d")
            ctx.clearRect(0, 0, width, height)

            function drawBezierPath(nodes, closed, mapFn) {
                if (nodes.length === 0) return
                ctx.beginPath()
                const p0 = mapFn(nodes[0].x, nodes[0].y)
                ctx.moveTo(p0.x, p0.y)
                function seg(a, b) {
                    const pa = mapFn(a.x, a.y)
                    const pb = mapFn(b.x, b.y)
                    const c1 = mapFn(a.x + (a.ox || 0), a.y + (a.oy || 0))
                    const c2 = mapFn(b.x + (b.ix || 0), b.y + (b.iy || 0))
                    if (Math.abs(a.ox || 0) > 0.01 || Math.abs(a.oy || 0) > 0.01 ||
                        Math.abs(b.ix || 0) > 0.01 || Math.abs(b.iy || 0) > 0.01) {
                        ctx.bezierCurveTo(c1.x, c1.y, c2.x, c2.y, pb.x, pb.y)
                    } else {
                        ctx.lineTo(pb.x, pb.y)
                    }
                    return pa
                }
                for (let i = 1; i < nodes.length; ++i) seg(nodes[i - 1], nodes[i])
                if (closed && nodes.length >= 2) {
                    seg(nodes[nodes.length - 1], nodes[0])
                    ctx.closePath()
                }
            }

            function drawNodesAndHandles(nodes, mapFn, highlightFirst) {
                for (let i = 0; i < nodes.length; ++i) {
                    const n = nodes[i]
                    const p = mapFn(n.x, n.y)
                    const hasIn = Math.abs(n.ix || 0) > 0.5 || Math.abs(n.iy || 0) > 0.5
                    const hasOut = Math.abs(n.ox || 0) > 0.5 || Math.abs(n.oy || 0) > 0.5
                    if (hasIn) {
                        const pi = mapFn(n.x + n.ix, n.y + n.iy)
                        ctx.strokeStyle = "#38bdf8"
                        ctx.lineWidth = 1.2
                        ctx.beginPath()
                        ctx.moveTo(p.x, p.y)
                        ctx.lineTo(pi.x, pi.y)
                        ctx.stroke()
                        ctx.fillStyle = "#09090b"
                        ctx.beginPath()
                        ctx.arc(pi.x, pi.y, 4, 0, Math.PI * 2)
                        ctx.fill()
                        ctx.stroke()
                    }
                    if (hasOut) {
                        const po = mapFn(n.x + n.ox, n.y + n.oy)
                        ctx.strokeStyle = "#38bdf8"
                        ctx.lineWidth = 1.2
                        ctx.beginPath()
                        ctx.moveTo(p.x, p.y)
                        ctx.lineTo(po.x, po.y)
                        ctx.stroke()
                        ctx.fillStyle = "#09090b"
                        ctx.beginPath()
                        ctx.arc(po.x, po.y, 4, 0, Math.PI * 2)
                        ctx.fill()
                        ctx.stroke()
                    }
                    const isFirst = highlightFirst && i === 0
                    const sz = isFirst ? 10 : 8
                    ctx.fillStyle = isFirst ? "#22c55e" : "#ffffff"
                    ctx.strokeStyle = isFirst ? "#052e16" : "#09090b"
                    ctx.lineWidth = 1.5
                    ctx.fillRect(p.x - sz * 0.5, p.y - sz * 0.5, sz, sz)
                    ctx.strokeRect(p.x - sz * 0.5, p.y - sz * 0.5, sz, sz)
                }
            }

            if (root.mode === "vector") {
                if (root.draftNodes.length > 0) {
                    drawBezierPath(root.draftNodes, root.draftClosed, root.seqToPreview)
                    if (root.draftClosed && root.draftFill) {
                        ctx.fillStyle = Theme.withAlpha(root.brushColor, 0.25).toString()
                        ctx.fill()
                    }
                    ctx.strokeStyle = root.brushColor
                    ctx.lineWidth = Math.max(1.5, root.strokeWidth * root.mapX)
                    ctx.lineCap = "round"
                    ctx.lineJoin = "round"
                    ctx.stroke()

                    if (root.hasHover && !root.isDragging && !root.draftClosed) {
                        const last = root.draftNodes[root.draftNodes.length - 1]
                        const pl = root.seqToPreview(last.x, last.y)
                        const ph = root.seqToPreview(root.hoverSeqX, root.hoverSeqY)
                        ctx.strokeStyle = "rgba(56,189,248,0.65)"
                        ctx.lineWidth = 1.2
                        ctx.setLineDash([4, 4])
                        ctx.beginPath()
                        ctx.moveTo(pl.x, pl.y)
                        ctx.lineTo(ph.x, ph.y)
                        ctx.stroke()
                        ctx.setLineDash([])
                    }
                    drawNodesAndHandles(root.draftNodes, root.seqToPreview, root.draftNodes.length >= 3)
                }
            } else if (root.mode === "freehand") {
                if (root.freehandPts.length >= 2) {
                    ctx.beginPath()
                    const p0 = root.seqToPreview(root.freehandPts[0].x, root.freehandPts[0].y)
                    ctx.moveTo(p0.x, p0.y)
                    for (let i = 1; i < root.freehandPts.length; ++i) {
                        const p = root.seqToPreview(root.freehandPts[i].x, root.freehandPts[i].y)
                        ctx.lineTo(p.x, p.y)
                    }
                    ctx.strokeStyle = root.brushColor
                    ctx.lineWidth = Math.max(1.5, root.strokeWidth * root.mapX)
                    ctx.lineCap = "round"
                    ctx.lineJoin = "round"
                    ctx.stroke()
                }
            } else if (root.mode === "editPoints") {
                if (root.editNodes.length > 0) {
                    drawBezierPath(root.editNodes, appController.selectedClipVectorClosed, root.localToPreview)
                    ctx.strokeStyle = "#38bdf8"
                    ctx.lineWidth = 1.5
                    ctx.setLineDash([4, 3])
                    ctx.stroke()
                    ctx.setLineDash([])
                    drawNodesAndHandles(root.editNodes, root.localToPreview, true)
                }
            }
        }
    }

    MouseArea {
        id: drawArea
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        preventStealing: true
        cursorShape: root.mode === "editPoints"
            ? (root.isDragging ? Qt.ClosedHandCursor : Qt.ArrowCursor)
            : Qt.CrossCursor

        onPressed: (mouse) => {
            root.forceActiveFocus()
            if (root.mode === "vector") {
                if (mouse.button !== Qt.LeftButton) return
                const sq = root.previewToSeq(mouse.x, mouse.y)
                if (root.draftNodes.length >= 3) {
                    const p0 = root.seqToPreview(root.draftNodes[0].x, root.draftNodes[0].y)
                    if (Math.hypot(mouse.x - p0.x, mouse.y - p0.y) <= 12) {
                        root.commitDraftVector(true)
                        return
                    }
                }
                const arr = cloneNodes(root.draftNodes)
                arr.push({ x: sq.x, y: sq.y, ix: 0, iy: 0, ox: 0, oy: 0 })
                root.draftNodes = arr
                root.activeVectorIdx = arr.length - 1
                root.isDragging = true
                drawCanvas.requestPaint()
            } else if (root.mode === "freehand") {
                if (mouse.button !== Qt.LeftButton) return
                const sq = root.previewToSeq(mouse.x, mouse.y)
                root.freehandPts = [{ x: sq.x, y: sq.y }]
                root.isDragging = true
                drawCanvas.requestPaint()
            } else if (root.mode === "editPoints") {
                let hitIdx = -1
                let hitPart = ""
                let bestD = 12
                for (let i = 0; i < root.editNodes.length; ++i) {
                    const n = root.editNodes[i]
                    const p = root.localToPreview(n.x, n.y)
                    const da = Math.hypot(mouse.x - p.x, mouse.y - p.y)
                    if (da < bestD) { bestD = da; hitIdx = i; hitPart = "anchor" }
                    if (Math.abs(n.ix || 0) > 0.5 || Math.abs(n.iy || 0) > 0.5) {
                        const pi = root.localToPreview(n.x + n.ix, n.y + n.iy)
                        const di = Math.hypot(mouse.x - pi.x, mouse.y - pi.y)
                        if (di < bestD) { bestD = di; hitIdx = i; hitPart = "in" }
                    }
                    if (Math.abs(n.ox || 0) > 0.5 || Math.abs(n.oy || 0) > 0.5) {
                        const po = root.localToPreview(n.x + n.ox, n.y + n.oy)
                        const doDist = Math.hypot(mouse.x - po.x, mouse.y - po.y)
                        if (doDist < bestD) { bestD = doDist; hitIdx = i; hitPart = "out" }
                    }
                }
                if (mouse.button === Qt.RightButton) {
                    if (hitIdx >= 0 && hitPart === "anchor" && root.editNodes.length > 2) {
                        const arr = cloneNodes(root.editNodes)
                        arr.splice(hitIdx, 1)
                        root.editNodes = arr
                        root.persistEditNodes(true)
                        drawCanvas.requestPaint()
                    }
                    return
                }
                if (hitIdx >= 0) {
                    const now = Date.now()
                    if (hitPart === "anchor" && hitIdx === root.lastClickNode && (now - root.lastClickTime) < 300) {
                        root.toggleSmoothNode(hitIdx)
                        root.lastClickTime = 0
                        return
                    }
                    root.lastClickTime = now
                    root.lastClickNode = hitIdx
                    appController.timelineModel.beginUndoGroup()
                    root.dragNodeIdx = hitIdx
                    root.dragPart = hitPart
                    root.isDragging = true
                }
            }
        }

        onPositionChanged: (mouse) => {
            const sq = root.previewToSeq(mouse.x, mouse.y)
            root.hoverSeqX = sq.x
            root.hoverSeqY = sq.y
            root.hasHover = true

            if (root.mode === "vector") {
                if (root.isDragging && root.activeVectorIdx >= 0 && root.activeVectorIdx < root.draftNodes.length) {
                    const arr = cloneNodes(root.draftNodes)
                    const n = arr[root.activeVectorIdx]
                    const dx = sq.x - n.x
                    const dy = sq.y - n.y
                    if (Math.hypot(dx * root.mapX, dy * root.mapY) >= 4) {
                        n.ox = dx; n.oy = dy; n.ix = -dx; n.iy = -dy
                    }
                    root.draftNodes = arr
                }
                drawCanvas.requestPaint()
            } else if (root.mode === "freehand") {
                if (root.isDragging) {
                    const last = root.freehandPts[root.freehandPts.length - 1]
                    const lp = root.seqToPreview(last.x, last.y)
                    if (Math.hypot(mouse.x - lp.x, mouse.y - lp.y) >= 2.5) {
                        const arr = root.freehandPts.slice()
                        arr.push({ x: sq.x, y: sq.y })
                        root.freehandPts = arr
                        drawCanvas.requestPaint()
                    }
                }
            } else if (root.mode === "editPoints") {
                if (root.isDragging && root.dragNodeIdx >= 0 && root.dragNodeIdx < root.editNodes.length) {
                    const loc = root.previewToLocal(mouse.x, mouse.y)
                    const arr = cloneNodes(root.editNodes)
                    const n = arr[root.dragNodeIdx]
                    const breakSym = (mouse.modifiers & Qt.ShiftModifier) !== 0
                    if (root.dragPart === "anchor") {
                        n.x = loc.x; n.y = loc.y
                    } else if (root.dragPart === "in") {
                        n.ix = loc.x - n.x; n.iy = loc.y - n.y
                        if (!breakSym) { n.ox = -n.ix; n.oy = -n.iy }
                    } else if (root.dragPart === "out") {
                        n.ox = loc.x - n.x; n.oy = loc.y - n.y
                        if (!breakSym) { n.ix = -n.ox; n.iy = -n.oy }
                    }
                    root.editNodes = arr
                    root.persistEditNodes(false)
                    drawCanvas.requestPaint()
                }
            }
        }

        onDoubleClicked: (mouse) => {
            if (root.mode === "vector" && root.draftNodes.length >= 2) {
                root.commitDraftVector(root.draftClosed)
            }
        }

        onReleased: {
            if (root.mode === "vector") {
                root.isDragging = false
                root.activeVectorIdx = -1
            } else if (root.mode === "freehand") {
                if (root.isDragging && root.freehandPts.length >= 2) {
                    const simp = root.rdpSimplify(root.freehandPts, 2.5)
                    const nodes = root.smoothPolylineToBezier(simp)
                    root.centerAndCommit("freehand", nodes, false, "none", root.brushColor, root.brushColor, root.strokeWidth)
                }
                root.freehandPts = []
                root.isDragging = false
                drawCanvas.requestPaint()
            } else if (root.mode === "editPoints") {
                if (root.isDragging) {
                    root.isDragging = false
                    root.dragNodeIdx = -1
                    appController.timelineModel.endUndoGroup()
                }
            }
        }

        onExited: {
            root.hasHover = false
            if (root.mode === "vector") drawCanvas.requestPaint()
        }
    }

    Rectangle {
        id: drawHud
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        anchors.topMargin: 10
        height: 36
        width: hudRow.implicitWidth + 16
        radius: 18
        color: Theme.bgPopover
        border.width: 1
        border.color: Theme.borderStrong
        z: 5

        RowLayout {
            id: hudRow
            anchors.centerIn: parent
            spacing: 6

            Text {
                text: root.mode === "vector"
                    ? ("Vector · " + root.draftNodes.length + " pts")
                    : (root.mode === "freehand"
                        ? "Freehand Draw"
                        : ("Edit Points · " + root.editNodes.length + " pts"))
                font.family: Theme.fontSans
                font.pixelSize: 11
                font.weight: Font.DemiBold
                color: Theme.textPrimary
            }

            Rectangle {
                visible: root.mode !== "editPoints"
                Layout.preferredWidth: 1
                Layout.preferredHeight: 16
                color: Theme.borderSubtle
            }

            Row {
                visible: root.mode !== "editPoints"
                spacing: 3
                Repeater {
                    model: root.swatches
                    Rectangle {
                        required property string modelData
                        width: 14
                        height: 14
                        radius: 7
                        color: modelData
                        border.width: root.brushColor === modelData ? 2 : 1
                        border.color: root.brushColor === modelData ? Theme.accent : Theme.borderStrong
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                root.brushColor = parent.modelData
                                drawCanvas.requestPaint()
                            }
                        }
                    }
                }
            }

            Rectangle {
                visible: root.mode !== "editPoints"
                Layout.preferredWidth: 1
                Layout.preferredHeight: 16
                color: Theme.borderSubtle
            }

            Rectangle {
                visible: root.mode !== "editPoints"
                implicitWidth: wLabel.implicitWidth + 10
                implicitHeight: 22
                radius: 4
                color: Theme.bgRecessed
                border.width: 1
                border.color: Theme.borderSubtle
                Text {
                    id: wLabel
                    anchors.centerIn: parent
                    text: root.strokeWidth + "px"
                    font.family: Theme.fontMono
                    font.pixelSize: 10
                    color: Theme.textPrimary
                }
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        const idx = root.widths.indexOf(root.strokeWidth)
                        root.strokeWidth = root.widths[(idx + 1) % root.widths.length]
                        drawCanvas.requestPaint()
                    }
                }
            }

            Rectangle {
                visible: root.mode === "vector"
                implicitWidth: fillLbl.implicitWidth + 10
                implicitHeight: 22
                radius: 4
                color: root.draftFill ? Theme.accentSoft : Theme.bgRecessed
                border.width: 1
                border.color: root.draftFill ? Theme.accent : Theme.borderSubtle
                Text {
                    id: fillLbl
                    anchors.centerIn: parent
                    text: "Fill"
                    font.family: Theme.fontSans
                    font.pixelSize: 10
                    color: root.draftFill ? Theme.accentText : Theme.textSecondary
                }
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: { root.draftFill = !root.draftFill; drawCanvas.requestPaint() }
                }
            }

            Rectangle {
                visible: root.mode === "vector"
                implicitWidth: closeLbl.implicitWidth + 10
                implicitHeight: 22
                radius: 4
                color: root.draftClosed ? Theme.accentSoft : Theme.bgRecessed
                border.width: 1
                border.color: root.draftClosed ? Theme.accent : Theme.borderSubtle
                Text {
                    id: closeLbl
                    anchors.centerIn: parent
                    text: "Close"
                    font.family: Theme.fontSans
                    font.pixelSize: 10
                    color: root.draftClosed ? Theme.accentText : Theme.textSecondary
                }
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: { root.draftClosed = !root.draftClosed; drawCanvas.requestPaint() }
                }
            }

            Rectangle {
                visible: root.mode === "vector" && root.draftNodes.length > 0
                implicitWidth: undoLbl.implicitWidth + 10
                implicitHeight: 22
                radius: 4
                color: Theme.bgRecessed
                border.width: 1
                border.color: Theme.borderSubtle
                Text {
                    id: undoLbl
                    anchors.centerIn: parent
                    text: "Undo"
                    font.family: Theme.fontSans
                    font.pixelSize: 10
                    color: Theme.textSecondary
                }
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        const arr = cloneNodes(root.draftNodes)
                        arr.pop()
                        root.draftNodes = arr
                        drawCanvas.requestPaint()
                    }
                }
            }

            Rectangle {
                visible: root.mode === "editPoints"
                implicitWidth: epCloseLbl.implicitWidth + 10
                implicitHeight: 22
                radius: 4
                color: appController.selectedClipVectorClosed ? Theme.accentSoft : Theme.bgRecessed
                border.width: 1
                border.color: appController.selectedClipVectorClosed ? Theme.accent : Theme.borderSubtle
                Text {
                    id: epCloseLbl
                    anchors.centerIn: parent
                    text: appController.selectedClipVectorClosed ? "Closed" : "Open"
                    font.family: Theme.fontSans
                    font.pixelSize: 10
                    color: appController.selectedClipVectorClosed ? Theme.accentText : Theme.textSecondary
                }
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        appController.setSelectedLayerVectorPath(
                            appController.selectedClipVectorPathData,
                            !appController.selectedClipVectorClosed,
                            true)
                        drawCanvas.requestPaint()
                    }
                }
            }

            Rectangle {
                implicitWidth: doneLbl.implicitWidth + 14
                implicitHeight: 22
                radius: 4
                color: Theme.accent
                Text {
                    id: doneLbl
                    anchors.centerIn: parent
                    text: "Done"
                    font.family: Theme.fontSans
                    font.pixelSize: 10
                    font.weight: Font.DemiBold
                    color: "#09090b"
                }
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.finishAction()
                }
            }

            Rectangle {
                visible: root.mode === "vector"
                implicitWidth: cancelLbl.implicitWidth + 10
                implicitHeight: 22
                radius: 4
                color: Theme.bgRecessed
                border.width: 1
                border.color: Theme.borderSubtle
                Text {
                    id: cancelLbl
                    anchors.centerIn: parent
                    text: "Cancel"
                    font.family: Theme.fontSans
                    font.pixelSize: 10
                    color: Theme.textSecondary
                }
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.cancelAction()
                }
            }
        }
    }
}
