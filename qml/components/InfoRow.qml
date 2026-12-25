import QtQuick
import QtQuick.Controls.Basic
import "../theme"

Row {
    id: root
    property string label: ""
    property string value: "-"
    property bool monospace: true
    property bool singleLineElideMiddle: false
    property string tooltipText: ""
    property int labelWidth: 86

    width: parent ? parent.width : 240
    spacing: Theme.spaceSm

    Text {
        width: root.labelWidth
        text: root.label
        elide: Text.ElideRight
        font.family: Theme.fontSans
        font.pixelSize: Theme.fontSizeXs
        color: Theme.textMuted
        verticalAlignment: Text.AlignTop
    }

    Text {
        id: valueLabel
        width: Math.max(0, root.width - root.labelWidth - root.spacing)
        text: root.value
        wrapMode: root.singleLineElideMiddle ? Text.NoWrap : Text.WordWrap
        maximumLineCount: root.singleLineElideMiddle ? 1 : 2
        elide: root.singleLineElideMiddle ? Text.ElideMiddle : Text.ElideRight
        font.family: root.monospace ? Theme.fontMono : Theme.fontSans
        font.pixelSize: Theme.fontSizeXs
        font.weight: Font.Medium
        color: root.value === "-" ? Theme.textDisabled : Theme.textPrimary
        verticalAlignment: Text.AlignTop

        MouseArea {
            id: hoverArea
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.NoButton
        }

        ToolTip.visible: hoverArea.containsMouse && (valueLabel.truncated || root.tooltipText.length > 0)
        ToolTip.text: root.tooltipText.length > 0 ? root.tooltipText : root.value
        ToolTip.delay: 250
    }
}
