import QtQuick
import "../theme"

Rectangle {
    id: root
    property string text: ""
    property string tone: "neutral"

    implicitHeight: 24
    implicitWidth: row.implicitWidth + Theme.spaceSm * 2
    radius: Theme.radiusSm
    border.width: 1

    color: {
        if (tone === "ok") return Theme.okSoft
        if (tone === "warn") return Theme.warnSoft
        if (tone === "danger") return Theme.dangerSoft
        if (tone === "accent") return Theme.accentSoft
        return Theme.bgRecessed
    }

    border.color: {
        if (tone === "ok") return Theme.okBorder
        if (tone === "warn") return Theme.warnBorder
        if (tone === "danger") return Theme.dangerBorder
        if (tone === "accent") return Theme.accentBorder
        return Theme.borderSubtle
    }

    Behavior on color { ColorAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }
    Behavior on border.color { ColorAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }

    Row {
        id: row
        anchors.centerIn: parent
        spacing: 6

        Rectangle {
            width: 6
            height: 6
            radius: 3
            anchors.verticalCenter: parent.verticalCenter
            color: {
                if (root.tone === "ok") return Theme.ok
                if (root.tone === "warn") return Theme.warn
                if (root.tone === "danger") return Theme.danger
                if (root.tone === "accent") return Theme.accent
                return Theme.textMuted
            }
        }

        Text {
            text: root.text
            anchors.verticalCenter: parent.verticalCenter
            font.family: Theme.fontMono
            font.pixelSize: Theme.fontSizeXs
            font.weight: Font.DemiBold
            color: {
                if (root.tone === "ok") return Theme.okText
                if (root.tone === "warn") return Theme.warnText
                if (root.tone === "danger") return Theme.dangerText
                if (root.tone === "accent") return Theme.accentText
                return Theme.textSecondary
            }
        }
    }
}
