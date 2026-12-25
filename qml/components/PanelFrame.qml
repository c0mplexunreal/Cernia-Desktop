import QtQuick
import "../theme"

Rectangle {
    id: root
    property string title: ""
    property bool active: false
    property alias headerActions: actionsContainer.data
    default property alias content: bodyContainer.data

    color: Theme.bgSurface
    clip: true

    Rectangle {
        id: headerBar
        visible: root.title.length > 0
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: root.title.length > 0 ? Theme.panelHeaderHeight : 0
        color: Theme.bgSurface

        Rectangle {
            visible: root.active
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            height: 1
            color: Theme.accent
        }

        Text {
            anchors.left: parent.left
            anchors.leftMargin: Theme.spaceMd
            anchors.right: actionsContainer.left
            anchors.rightMargin: Theme.spaceSm
            anchors.verticalCenter: parent.verticalCenter
            text: root.title
            elide: Text.ElideRight
            font.family: Theme.fontSans
            font.pixelSize: Theme.fontSizeXs
            font.weight: Font.DemiBold
            font.letterSpacing: 0.6
            color: root.active ? Theme.accentText : Theme.textMuted
        }

        Row {
            id: actionsContainer
            anchors.right: parent.right
            anchors.rightMargin: Theme.spaceSm
            anchors.verticalCenter: parent.verticalCenter
            spacing: Theme.spaceXs
        }

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 1
            color: Theme.borderSubtle
        }
    }

    Item {
        id: bodyContainer
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: headerBar.visible ? headerBar.bottom : parent.top
        anchors.bottom: parent.bottom
        clip: true
    }
}
