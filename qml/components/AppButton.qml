import QtQuick
import QtQuick.Controls.Basic
import "../theme"

Button {
    id: control
    property string variant: "secondary"
    property string activeTone: ""
    property url iconSource: ""
    property int iconSize: 14
    property string tooltipText: ""

    readonly property bool iconOnly: control.text.length === 0 && control.iconSource.toString().length > 0
    readonly property color fgColor: {
        if (!control.enabled)
            return Theme.textDisabled
        if (control.activeTone === "accent")
            return Theme.accentText
        if (control.activeTone === "warn")
            return Theme.warnText
        if (control.activeTone === "danger")
            return Theme.dangerText
        if (control.variant === "primary")
            return Theme.primaryText
        return control.hovered || control.down ? Theme.textPrimary : Theme.textSecondary
    }

    implicitWidth: iconOnly ? 28 : Math.max(28, contentItem.implicitWidth + leftPadding + rightPadding)
    implicitHeight: 28
    leftPadding: iconOnly ? 0 : Theme.spaceSm + 2
    rightPadding: iconOnly ? 0 : Theme.spaceSm + 2
    spacing: 6
    focusPolicy: Qt.NoFocus
    hoverEnabled: true

    display: iconOnly ? AbstractButton.IconOnly : AbstractButton.TextBesideIcon
    icon.source: control.iconSource
    icon.width: control.iconSize
    icon.height: control.iconSize
    icon.color: control.fgColor

    palette.buttonText: control.fgColor
    font.family: control.variant === "primary" ? Theme.fontDisplay : Theme.fontSans
    font.pixelSize: Theme.fontSizeSm
    font.weight: control.variant === "primary" ? Font.DemiBold : Font.Medium

    ToolTip.visible: control.hovered && control.tooltipText.length > 0
    ToolTip.text: control.tooltipText
    ToolTip.delay: 350

    background: Rectangle {
        radius: Theme.radiusSm
        border.width: 1
        scale: control.enabled && control.down ? 0.97 : 1.0
        border.color: {
            if (!control.enabled)
                return control.variant === "ghost" ? "transparent" : Theme.borderSubtle
            if (control.activeTone === "accent")
                return Theme.accentBorder
            if (control.activeTone === "warn")
                return Theme.warnBorder
            if (control.activeTone === "danger")
                return Theme.dangerBorder
            if (control.variant === "primary")
                return control.down ? Theme.primaryPressed : (control.hovered ? Theme.primaryHover : Theme.primary)
            if (control.variant === "ghost")
                return control.hovered ? Theme.borderSubtle : "transparent"
            return control.hovered ? Theme.borderStrong : Theme.borderSubtle
        }
        color: {
            if (!control.enabled)
                return control.variant === "ghost" ? "transparent" : Theme.bgDisabled
            if (control.activeTone === "accent")
                return Theme.accentSoft
            if (control.activeTone === "warn")
                return Theme.warnSoft
            if (control.activeTone === "danger")
                return Theme.dangerSoft
            if (control.variant === "primary")
                return control.down ? Theme.primaryPressed : (control.hovered ? Theme.primaryHover : Theme.primary)
            if (control.variant === "ghost")
                return control.down ? Theme.bgSurfacePressed : (control.hovered ? Theme.bgSurfaceHover : "transparent")
            return control.down ? Theme.bgSurfacePressed : (control.hovered ? Theme.bgSurfaceHover : Theme.bgRecessed)
        }

        Behavior on scale { NumberAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }
        Behavior on color { ColorAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }
        Behavior on border.color { ColorAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }
    }
}
