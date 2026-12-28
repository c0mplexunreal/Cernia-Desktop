import QtQuick
import "../theme"

Rectangle {
    id: root
    property bool active: false
    property string message: "Drop video file to load"

    opacity: active ? 1.0 : 0.0
    visible: opacity > 0.01
    Behavior on opacity { NumberAnimation { duration: Theme.animNormal; easing.type: Theme.animEase } }
    anchors.fill: parent
    z: 100
    color: Theme.accentSoft
    border.width: 2
    border.color: Theme.accent

    Rectangle {
        anchors.centerIn: parent
        width: hintText.implicitWidth + Theme.spaceXl * 2
        height: 48
        radius: Theme.radiusMd
        color: Theme.bgPopover
        border.width: 1
        border.color: Theme.accentBorder
        scale: root.active ? 1.0 : 0.96
        Behavior on scale { NumberAnimation { duration: Theme.animNormal; easing.type: Theme.animEase } }

        Text {
            id: hintText
            anchors.centerIn: parent
            text: root.message
            font.family: Theme.fontDisplay
            font.pixelSize: Theme.fontSizeBase
            font.weight: Font.DemiBold
            color: Theme.accentText
        }
    }
}
