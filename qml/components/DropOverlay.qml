import QtQuick
import "../theme"

Rectangle {
    id: root
    property bool active: false
    property string message: "Drop video file to load"

    visible: active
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

