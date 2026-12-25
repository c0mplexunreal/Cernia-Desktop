pragma Singleton
import QtQuick

QtObject {
    readonly property color bgCanvas: "#070d17"
    readonly property color bgTopBar: "#070d17"
    readonly property color bgSurface: "#0c1524"
    readonly property color bgRecessed: "#111e33"
    readonly property color bgPopover: "#09101d"
    readonly property color bgStageFrame: "#050a14"
    readonly property color bgStageBlack: "#000000"
    readonly property color bgSurfaceHover: "#162742"
    readonly property color bgSurfacePressed: "#1c3152"
    readonly property color bgDisabled: "#0e192b"
    readonly property color timelineRulerBg: "#0a1220"
    readonly property color trackLaneAlt: "#0a1322"

    readonly property color borderSubtle: "#2494c5ff"
    readonly property color borderStrong: "#577dd3fc"

    readonly property color textPrimary: "#f1f5f9"
    readonly property color textSecondary: "#cbd5e1"
    readonly property color textMuted: "#7f97b5"
    readonly property color textDisabled: "#526580"

    readonly property color accent: "#38bdf8"
    readonly property color accentSoft: "#2138bdf8"
    readonly property color accentBorder: "#6b38bdf8"
    readonly property color accentText: "#7dd3fc"

    readonly property color primary: "#2563eb"
    readonly property color primaryHover: "#1d4ed8"
    readonly property color primaryPressed: "#1e40af"
    readonly property color primaryText: "#ffffff"

    readonly property color ok: "#10b981"
    readonly property color okSoft: "#1f10b981"
    readonly property color okBorder: "#5c10b981"
    readonly property color okText: "#6ee7b7"

    readonly property color warn: "#f59e0b"
    readonly property color warnSoft: "#1ff59e0b"
    readonly property color warnBorder: "#5cf59e0b"
    readonly property color warnText: "#fcd34d"

    readonly property color danger: "#f43f5e"
    readonly property color dangerSoft: "#1ff43f5e"
    readonly property color dangerBorder: "#61f43f5e"
    readonly property color dangerText: "#fda4af"

    readonly property color scrollThumb: "#4794c5ff"
    readonly property color scrollThumbHover: "#8c38bdf8"
    readonly property color playheadColor: "#38bdf8"
    readonly property color playheadBandColor: "#2438bdf8"
    readonly property color clipBg: "#13233c"
    readonly property color clipBgHover: "#1a3052"
    readonly property color clipBorderSelected: "#38bdf8"
    readonly property color scrubTrackBg: "#111e33"
    readonly property color sliderTrackBg: "#111e33"
    readonly property color sliderKnobBg: "#f1f5f9"

    readonly property var trackPalette: [
        "#3b82f6",
        "#14b8a6",
        "#8b5cf6",
        "#f59e0b",
        "#f43f5e",
        "#10b981"
    ]
    readonly property var trackClipBgPalette: [
        "#122138",
        "#0f2626",
        "#1d1936",
        "#291f10",
        "#2b141e",
        "#0e261f"
    ]
    readonly property var trackClipBgHoverPalette: [
        "#182d4c",
        "#143434",
        "#28224a",
        "#362916",
        "#381b28",
        "#133329"
    ]

    function trackAccent(trackIndex) {
        const idx = Math.abs(trackIndex) % trackPalette.length
        return trackPalette[idx]
    }

    function trackClipBg(trackIndex, hovered) {
        const idx = Math.abs(trackIndex) % trackClipBgPalette.length
        return hovered ? trackClipBgHoverPalette[idx] : trackClipBgPalette[idx]
    }

    readonly property string fontDisplay: "Space Grotesk, Segoe UI Variable, Segoe UI"
    readonly property string fontSans: "IBM Plex Sans, Segoe UI Variable, Segoe UI"
    readonly property string fontMono: "JetBrains Mono, Cascadia Mono, Consolas"

    readonly property int fontSizeXs: 11
    readonly property int fontSizeSm: 12
    readonly property int fontSizeMd: 13
    readonly property int fontSizeBase: 14
    readonly property int fontSizeTitle: 15

    readonly property int spaceXs: 4
    readonly property int spaceSm: 8
    readonly property int spaceMd: 12
    readonly property int spaceLg: 16
    readonly property int spaceXl: 24

    readonly property int radiusXs: 4
    readonly property int radiusSm: 6
    readonly property int radiusMd: 8
    readonly property int radiusLg: 12

    readonly property int topBarHeight: 44
    readonly property int panelHeaderHeight: 32
    readonly property int leftPanelWidth: 276
    readonly property int mediaBinWidth: 276
    readonly property int inspectorWidth: 256
    readonly property int transportBarHeight: 40
    readonly property int timelineHeight: 236
    readonly property int timelineCollapsedHeight: 38
    readonly property int timelineHeaderHeight: 38
    readonly property int timelineRulerHeight: 28
    readonly property int trackGutterWidth: 122
    readonly property int trackRowHeight: 64
    readonly property int splitHandleHitSize: 9
    readonly property int splitTimelineHandleHitSize: 12
    readonly property int zoomBarHeight: 16
    readonly property int previewTabsHeight: 34
    readonly property color snapGuideColor: "#38bdf8"
    readonly property color razorGuideColor: "#f43f5e"
    readonly property color zoomTrackBg: "#0a1220"
    readonly property color zoomThumbBg: "#2b4772"
    readonly property color zoomThumbHover: "#3b629c"

    readonly property int animFast: 80
    readonly property int animNormal: 110
}
