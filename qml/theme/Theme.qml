pragma Singleton
import QtQuick

QtObject {
    readonly property color bgCanvas: "#09090b"
    readonly property color bgTopBar: "#09090b"
    readonly property color bgSurface: "#121215"
    readonly property color bgRecessed: "#1a1a1e"
    readonly property color bgPopover: "#111113"
    readonly property color bgStageFrame: "#050506"
    readonly property color bgStageBlack: "#000000"
    readonly property color bgSurfaceHover: "#242429"
    readonly property color bgSurfacePressed: "#2e2e34"
    readonly property color bgDisabled: "#141417"
    readonly property color timelineRulerBg: "#0d0d0f"
    readonly property color trackLaneAlt: "#0f0f12"

    readonly property color borderSubtle: "#1affffff"
    readonly property color borderStrong: "#33ffffff"

    readonly property color textPrimary: "#f4f4f5"
    readonly property color textSecondary: "#c8c8ce"
    readonly property color textMuted: "#8a8a94"
    readonly property color textDisabled: "#55555e"

    readonly property color accent: "#e4e4e7"
    readonly property color accentSoft: "#22ffffff"
    readonly property color accentBorder: "#66ffffff"
    readonly property color accentText: "#ffffff"

    readonly property color primary: "#f4f4f5"
    readonly property color primaryHover: "#ffffff"
    readonly property color primaryPressed: "#d4d4d8"
    readonly property color primaryText: "#09090b"

    readonly property color ok: "#22c55e"
    readonly property color okSoft: "#1f22c55e"
    readonly property color okBorder: "#5c22c55e"
    readonly property color okText: "#86efac"

    readonly property color warn: "#f59e0b"
    readonly property color warnSoft: "#1ff59e0b"
    readonly property color warnBorder: "#5cf59e0b"
    readonly property color warnText: "#fcd34d"

    readonly property color danger: "#ef4444"
    readonly property color dangerSoft: "#1fef4444"
    readonly property color dangerBorder: "#61ef4444"
    readonly property color dangerText: "#fca5a5"

    readonly property color scrollThumb: "#33ffffff"
    readonly property color scrollThumbHover: "#66ffffff"
    readonly property color playheadColor: "#ffffff"
    readonly property color playheadBandColor: "#1fffffff"
    readonly property color clipBg: "#1c1c20"
    readonly property color clipBgHover: "#26262c"
    readonly property color textClipBg: "#20202a"
    readonly property color textClipBgHover: "#2a2a38"
    readonly property color clipBorderSelected: "#f4f4f5"
    readonly property color scrubTrackBg: "#1e1e22"
    readonly property color sliderTrackBg: "#222226"
    readonly property color sliderKnobBg: "#f4f4f5"

    readonly property string rulerTickMinor: "rgba(255, 255, 255, 0.22)"
    readonly property string rulerTickMedium: "rgba(255, 255, 255, 0.36)"
    readonly property string rulerTickMajor: "rgba(255, 255, 255, 0.56)"
    readonly property string rulerLabelMinor: "#71717a"
    readonly property string rulerLabelMajor: "#a1a1aa"
    readonly property color clipHeaderOverlay: "#cc101013"
    readonly property color checkerLight: "#2a2a2f"
    readonly property color checkerDark: "#18181b"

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
    readonly property int leftPanelWidth: 300
    readonly property int mediaBinWidth: 276
    readonly property int inspectorWidth: 256
    readonly property int transportBarHeight: 40
    readonly property int timelineHeight: 236
    readonly property int timelineCollapsedHeight: 38
    readonly property int timelineHeaderHeight: 38
    readonly property int timelineRulerHeight: 28
    readonly property int trackGutterWidth: 122
    readonly property int trackRowHeight: 64
    readonly property int videoRowHeight: 58
    readonly property int audioRowHeight: 48
    readonly property int trackDividerHeight: 4
    readonly property color audioClipBg: "#1e1e22"
    readonly property color audioClipBgHover: "#29292f"
    readonly property color audioClipBorder: "#33ffffff"
    readonly property color audioWaveColor: "#d4d4d8"
    readonly property color audioWaveMuted: "#52525b"
    readonly property color audioWaveCenterLine: "#24ffffff"
    readonly property int splitHandleHitSize: 9
    readonly property int splitTimelineHandleHitSize: 12
    readonly property int zoomBarHeight: 16
    readonly property int previewTabsHeight: 34
    readonly property color snapGuideColor: "#e4e4e7"
    readonly property color razorGuideColor: "#ef4444"
    readonly property color zoomTrackBg: "#0d0d0f"
    readonly property color zoomThumbBg: "#2c2c32"
    readonly property color zoomThumbHover: "#3e3e46"

    readonly property int animFast: 90
    readonly property int animNormal: 150
    readonly property int animPopup: 170
    readonly property int animEase: Easing.OutCubic
    readonly property int animEaseIn: Easing.InCubic
}
