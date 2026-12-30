pragma Singleton
import QtQuick

QtObject {
    id: theme

    property bool isLightTheme: false
    property real panelAlpha: 1.0
    property string activePreset: "obsidian"

    property color bgCanvas: "#09090b"
    property color bgTopBar: "#09090b"
    property color bgSurface: "#121215"
    property color bgRecessed: "#1a1a1e"
    property color bgPopover: "#111113"
    property color bgStageFrame: "#050506"
    property color bgStageBlack: "#000000"
    property color bgSurfaceHover: "#242429"
    property color bgSurfacePressed: "#2e2e34"
    property color bgDisabled: "#141417"
    property color timelineRulerBg: "#0d0d0f"
    property color trackLaneAlt: "#0f0f12"

    property color borderSubtle: "#1affffff"
    property color borderStrong: "#33ffffff"

    property color textPrimary: "#f4f4f5"
    property color textSecondary: "#c8c8ce"
    property color textMuted: "#8a8a94"
    property color textDisabled: "#55555e"

    property color accent: "#e4e4e7"
    property color accentSoft: "#22ffffff"
    property color accentBorder: "#66ffffff"
    property color accentText: "#ffffff"

    property color primary: "#f4f4f5"
    property color primaryHover: "#ffffff"
    property color primaryPressed: "#d4d4d8"
    property color primaryText: "#09090b"

    property color ok: "#22c55e"
    property color okSoft: "#1f22c55e"
    property color okBorder: "#5c22c55e"
    property color okText: "#86efac"

    property color warn: "#f59e0b"
    property color warnSoft: "#1ff59e0b"
    property color warnBorder: "#5cf59e0b"
    property color warnText: "#fcd34d"

    property color danger: "#ef4444"
    property color dangerSoft: "#1fef4444"
    property color dangerBorder: "#61ef4444"
    property color dangerText: "#fca5a5"

    property color scrollThumb: "#33ffffff"
    property color scrollThumbHover: "#66ffffff"
    property color playheadColor: "#ffffff"
    property color playheadBandColor: "#1fffffff"
    property color clipBg: "#1c1c20"
    property color clipBgHover: "#26262c"
    property color textClipBg: "#20202a"
    property color textClipBgHover: "#2a2a38"
    property color shapeClipBg: "#241e18"
    property color shapeClipBgHover: "#302820"
    property color layerRowBg: "#111114"
    property color layerRowAlt: "#141418"
    property color clipBorderSelected: "#f4f4f5"
    property color scrubTrackBg: "#1e1e22"
    property color sliderTrackBg: "#222226"
    property color sliderKnobBg: "#f4f4f5"

    property string rulerTickMinor: "rgba(255, 255, 255, 0.22)"
    property string rulerTickMedium: "rgba(255, 255, 255, 0.36)"
    property string rulerTickMajor: "rgba(255, 255, 255, 0.56)"
    property string rulerLabelMinor: "#71717a"
    property string rulerLabelMajor: "#a1a1aa"
    property color clipHeaderOverlay: "#cc101013"
    property color checkerLight: "#2a2a2f"
    property color checkerDark: "#18181b"

    property color audioClipBg: "#1e1e22"
    property color audioClipBgHover: "#29292f"
    property color audioClipBorder: "#33ffffff"
    property color audioWaveColor: "#d4d4d8"
    property color audioWaveMuted: "#52525b"
    property color audioWaveCenterLine: "#24ffffff"
    property color snapGuideColor: "#e4e4e7"
    property color razorGuideColor: "#ef4444"
    property color zoomTrackBg: "#0d0d0f"
    property color zoomThumbBg: "#2c2c32"
    property color zoomThumbHover: "#3e3e46"

    readonly property var presets: [
        { id: "obsidian", name: "Obsidian", canvas: "#09090b", surface: "#121215", accent: "#e4e4e7", text: "#f4f4f5" },
        { id: "midnight", name: "Midnight", canvas: "#0b1020", surface: "#131b30", accent: "#60a5fa", text: "#f1f5f9" },
        { id: "graphite", name: "Graphite", canvas: "#18191c", surface: "#22242a", accent: "#e4e4e7", text: "#f4f4f5" },
        { id: "crimson",  name: "Crimson",  canvas: "#0f090c", surface: "#1b1116", accent: "#fb7185", text: "#f8f1f3" },
        { id: "daylight", name: "Daylight", canvas: "#f3f4f6", surface: "#ffffff", accent: "#2563eb", text: "#111827" }
    ]

    function clamp01(v) { return Math.max(0.0, Math.min(1.0, v)) }

    function luminance(c) {
        return 0.2126 * c.r + 0.7152 * c.g + 0.0722 * c.b
    }

    function mixColor(a, b, t) {
        const u = clamp01(t)
        return Qt.rgba(a.r + (b.r - a.r) * u, a.g + (b.g - a.g) * u, a.b + (b.b - a.b) * u, 1.0)
    }

    function withAlpha(c, a) {
        return Qt.rgba(c.r, c.g, c.b, clamp01(a))
    }

    function presetById(id) {
        const key = (id || "obsidian").toLowerCase()
        for (let i = 0; i < presets.length; ++i) {
            if (presets[i].id === key) return presets[i]
        }
        return presets[0]
    }

    function applyTheme(presetId, customCanvas, customSurface, customAccent, customText, hasEditorWallpaper) {
        const p = presetById(presetId)
        activePreset = p.id
        const canvasCol = Qt.color((customCanvas && customCanvas.length > 0) ? customCanvas : p.canvas)
        const surfCol = Qt.color((customSurface && customSurface.length > 0) ? customSurface : p.surface)
        const accCol = Qt.color((customAccent && customAccent.length > 0) ? customAccent : p.accent)
        const txtCol = Qt.color((customText && customText.length > 0) ? customText : p.text)

        const light = luminance(canvasCol) > 0.55
        isLightTheme = light
        const alpha = hasEditorWallpaper ? 0.84 : 1.0
        panelAlpha = alpha

        const targetDark = Qt.color("#000000")
        const targetLight = Qt.color("#ffffff")
        const towardOpposite = light ? targetDark : targetLight

        bgCanvas = canvasCol
        bgTopBar = withAlpha(canvasCol, alpha)
        bgSurface = withAlpha(surfCol, alpha)
        bgRecessed = withAlpha(mixColor(surfCol, towardOpposite, light ? 0.05 : 0.045), light ? alpha : Math.min(1.0, alpha + 0.04))
        bgPopover = withAlpha(mixColor(surfCol, canvasCol, 0.25), hasEditorWallpaper ? 0.96 : 1.0)
        bgStageFrame = light ? mixColor(canvasCol, targetDark, 0.08) : mixColor(canvasCol, targetDark, 0.45)
        bgSurfaceHover = mixColor(surfCol, towardOpposite, light ? 0.08 : 0.09)
        bgSurfacePressed = mixColor(surfCol, towardOpposite, light ? 0.13 : 0.14)
        bgDisabled = mixColor(canvasCol, surfCol, 0.5)
        timelineRulerBg = withAlpha(mixColor(canvasCol, towardOpposite, light ? 0.03 : 0.025), alpha)
        trackLaneAlt = withAlpha(mixColor(canvasCol, towardOpposite, light ? 0.035 : 0.035), alpha)
        layerRowBg = withAlpha(mixColor(surfCol, canvasCol, 0.45), alpha)
        layerRowAlt = withAlpha(mixColor(surfCol, canvasCol, 0.15), alpha)

        borderSubtle = light ? Qt.rgba(0.06, 0.09, 0.16, 0.12) : Qt.rgba(1, 1, 1, 0.10)
        borderStrong = light ? Qt.rgba(0.06, 0.09, 0.16, 0.24) : Qt.rgba(1, 1, 1, 0.20)

        textPrimary = txtCol
        textSecondary = mixColor(txtCol, canvasCol, light ? 0.24 : 0.20)
        textMuted = mixColor(txtCol, canvasCol, light ? 0.44 : 0.44)
        textDisabled = mixColor(txtCol, canvasCol, light ? 0.62 : 0.65)

        accent = accCol
        accentSoft = withAlpha(accCol, light ? 0.14 : 0.16)
        accentBorder = withAlpha(accCol, light ? 0.50 : 0.44)
        accentText = light ? mixColor(accCol, targetDark, 0.12) : (luminance(accCol) > 0.65 ? targetLight : mixColor(accCol, targetLight, 0.22))

        primary = light ? accCol : txtCol
        primaryHover = mixColor(primary, light ? targetDark : targetLight, light ? 0.10 : 0.25)
        primaryPressed = mixColor(primary, light ? targetDark : targetLight, light ? 0.18 : 0.12)
        primaryText = luminance(primary) > 0.55 ? Qt.color("#09090b") : Qt.color("#ffffff")

        okText = light ? Qt.color("#15803d") : Qt.color("#86efac")
        warnText = light ? Qt.color("#b45309") : Qt.color("#fcd34d")
        dangerText = light ? Qt.color("#b91c1c") : Qt.color("#fca5a5")

        scrollThumb = light ? Qt.rgba(0, 0, 0, 0.20) : Qt.rgba(1, 1, 1, 0.20)
        scrollThumbHover = light ? Qt.rgba(0, 0, 0, 0.36) : Qt.rgba(1, 1, 1, 0.40)
        playheadColor = light ? accCol : Qt.color("#ffffff")
        playheadBandColor = light ? withAlpha(accCol, 0.14) : Qt.rgba(1, 1, 1, 0.12)

        clipBg = mixColor(surfCol, towardOpposite, light ? 0.06 : 0.05)
        clipBgHover = mixColor(surfCol, towardOpposite, light ? 0.11 : 0.10)
        textClipBg = mixColor(clipBg, Qt.color("#6366f1"), light ? 0.10 : 0.12)
        textClipBgHover = mixColor(textClipBg, towardOpposite, 0.06)
        shapeClipBg = mixColor(clipBg, Qt.color("#f59e0b"), light ? 0.10 : 0.12)
        shapeClipBgHover = mixColor(shapeClipBg, towardOpposite, 0.06)
        clipBorderSelected = light ? accCol : txtCol
        scrubTrackBg = mixColor(surfCol, towardOpposite, light ? 0.12 : 0.07)
        sliderTrackBg = mixColor(surfCol, towardOpposite, light ? 0.14 : 0.09)
        sliderKnobBg = light ? accCol : txtCol

        rulerTickMinor = light ? "rgba(17, 24, 39, 0.18)" : "rgba(255, 255, 255, 0.22)"
        rulerTickMedium = light ? "rgba(17, 24, 39, 0.32)" : "rgba(255, 255, 255, 0.36)"
        rulerTickMajor = light ? "rgba(17, 24, 39, 0.54)" : "rgba(255, 255, 255, 0.56)"
        rulerLabelMinor = light ? "#6b7280" : "#71717a"
        rulerLabelMajor = light ? "#374151" : "#a1a1aa"
        clipHeaderOverlay = light ? Qt.rgba(1, 1, 1, 0.80) : Qt.rgba(0.06, 0.06, 0.07, 0.80)
        checkerLight = light ? "#e5e7eb" : "#2a2a2f"
        checkerDark = light ? "#d1d5db" : "#18181b"

        audioClipBg = mixColor(surfCol, towardOpposite, light ? 0.05 : 0.05)
        audioClipBgHover = mixColor(surfCol, towardOpposite, light ? 0.10 : 0.10)
        audioClipBorder = borderStrong
        audioWaveColor = light ? mixColor(txtCol, canvasCol, 0.35) : Qt.color("#d4d4d8")
        audioWaveMuted = light ? "#9ca3af" : "#52525b"
        audioWaveCenterLine = light ? Qt.rgba(0, 0, 0, 0.12) : Qt.rgba(1, 1, 1, 0.14)
        snapGuideColor = accCol
        zoomTrackBg = timelineRulerBg
        zoomThumbBg = mixColor(surfCol, towardOpposite, light ? 0.18 : 0.14)
        zoomThumbHover = mixColor(surfCol, towardOpposite, light ? 0.28 : 0.22)

        if (typeof appController !== "undefined" && appController.syncWindowTitleBarColor) {
            appController.syncWindowTitleBarColor(canvasCol.toString(), !light)
        }
    }

    readonly property var trackPalette: [
        "#a1a1aa",
        "#5eead4",
        "#a78bfa",
        "#fbbf24",
        "#fb7185",
        "#34d399"
    ]
    readonly property var trackClipBgPalette: [
        "#1e1e22",
        "#192221",
        "#201e26",
        "#242019",
        "#251c1f",
        "#19231f"
    ]
    readonly property var trackClipBgHoverPalette: [
        "#29292f",
        "#22302e",
        "#2b2834",
        "#302a20",
        "#322429",
        "#21302a"
    ]

    function trackAccent(trackIndex) {
        const idx = Math.abs(trackIndex) % trackPalette.length
        return trackPalette[idx]
    }

    function trackClipBg(trackIndex, hovered) {
        if (isLightTheme) {
            const base = Qt.color(trackAccent(trackIndex))
            return mixColor(bgSurface, base, hovered ? 0.20 : 0.12)
        }
        const idx = Math.abs(trackIndex) % trackClipBgPalette.length
        return hovered ? trackClipBgHoverPalette[idx] : trackClipBgPalette[idx]
    }

    readonly property string fontDisplay: "Space Grotesk, Segoe UI Variable, Segoe UI"
    readonly property string fontSans: "IBM Plex Sans, Segoe UI Variable, Segoe UI"
    readonly property string fontMono: "JetBrains Mono, Cascadia Mono, Consolas"

    readonly property int fontSizeXs: 12
    readonly property int fontSizeSm: 13
    readonly property int fontSizeMd: 14
    readonly property int fontSizeBase: 15
    readonly property int fontSizeTitle: 17

    readonly property int spaceXs: 5
    readonly property int spaceSm: 9
    readonly property int spaceMd: 14
    readonly property int spaceLg: 18
    readonly property int spaceXl: 26

    readonly property int radiusXs: 5
    readonly property int radiusSm: 7
    readonly property int radiusMd: 9
    readonly property int radiusLg: 12

    readonly property int topBarHeight: 48
    readonly property int panelHeaderHeight: 36
    readonly property int leftPanelWidth: 380
    readonly property int mediaBinWidth: 300
    readonly property int inspectorWidth: 280
    readonly property int transportBarHeight: 44
    readonly property int timelineHeight: 256
    readonly property int timelineCollapsedHeight: 40
    readonly property int timelineHeaderHeight: 42
    readonly property int timelineRulerHeight: 30
    readonly property int trackGutterWidth: 126
    readonly property int layerRowHeight: 50
    readonly property int layerGutterWidth: 256
    readonly property int trackRowHeight: 68
    readonly property int videoRowHeight: 62
    readonly property int audioRowHeight: 52
    readonly property int trackDividerHeight: 4
    readonly property int splitHandleHitSize: 9
    readonly property int splitTimelineHandleHitSize: 12
    readonly property int zoomBarHeight: 18
    readonly property int previewTabsHeight: 38

    readonly property color layerColorVideo: "#3b82f6"
    readonly property color layerColorImage: "#14b8a6"
    readonly property color layerColorShape: "#a855f7"
    readonly property color layerColorText: "#f59e0b"
    readonly property color layerColorAudio: "#22c55e"
    readonly property color layerColorNull: "#f97316"
    readonly property color layerColorCamera: "#06b6d4"
    readonly property color layerColorMask: "#eab308"

    readonly property int animFast: 90
    readonly property int animNormal: 150
    readonly property int animPopup: 170
    readonly property int animEase: Easing.OutCubic
    readonly property int animEaseIn: Easing.InCubic
}
