import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../../theme"
import ".."

ColumnLayout {
    spacing: Theme.spaceSm

    RowLayout {
        Layout.fillWidth: true
        spacing: 6

        Text {
            Layout.fillWidth: true
            text: "SPEED"
            font.family: Theme.fontSans
            font.pixelSize: Theme.fontSizeXs
            font.weight: Font.DemiBold
            font.letterSpacing: 0.6
            color: Theme.accentText
        }
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 6

        Image {
            id: turtleIcon
            Layout.preferredWidth: 18
            Layout.preferredHeight: 18
            source: "qrc:/qt/qml/Cernia/resources/icons/ic_turtle.svg"
            sourceSize.width: 36
            sourceSize.height: 36
            fillMode: Image.PreserveAspectFit

            MouseArea {
                id: turtleHover
                anchors.fill: parent
                hoverEnabled: true
                acceptedButtons: Qt.NoButton
            }

            ToolTip.visible: turtleHover.containsMouse
            ToolTip.text: "0.05x Slowest"
            ToolTip.delay: 250
        }

        AppSlider {
            Layout.fillWidth: true
            label: ""
            labelWidth: 0
            keyframeProp: "speed"
            from: 0.05
            to: 4.0
            stepSize: 0.05
            decimals: 2
            suffix: "x"
            defaultValue: 1.0
            value: appController.selectedClipSpeed
            onEditStarted: appController.timelineModel.beginUndoGroup()
            onEditFinished: appController.timelineModel.endUndoGroup()
            onValueEdited: (v, commit) => appController.setSelectedClipSpeed(v, commit)
        }

        Image {
            id: rabbitIcon
            Layout.preferredWidth: 18
            Layout.preferredHeight: 18
            source: "qrc:/qt/qml/Cernia/resources/icons/ic_rabbit.svg"
            sourceSize.width: 36
            sourceSize.height: 36
            fillMode: Image.PreserveAspectFit

            MouseArea {
                id: rabbitHover
                anchors.fill: parent
                hoverEnabled: true
                acceptedButtons: Qt.NoButton
            }

            ToolTip.visible: rabbitHover.containsMouse
            ToolTip.text: "4.00x Fastest"
            ToolTip.delay: 250
        }
    }

    GridLayout {
        Layout.fillWidth: true
        columns: 3
        columnSpacing: 6
        rowSpacing: 6

        Repeater {
            model: [0.05, 0.25, 0.5, 1.0, 2.0, 4.0]

            AppButton {
                required property var modelData
                Layout.fillWidth: true
                Layout.preferredHeight: 26
                text: modelData.toFixed(2) + "x"
                activeTone: Math.abs(appController.selectedClipSpeed - modelData) < 0.001 ? "accent" : ""
                onClicked: appController.setSelectedClipSpeed(modelData, true)
            }
        }
    }

    InfoRow {
        Layout.fillWidth: true
        label: "Duration"
        value: appController.selectedClipDurationText
        labelWidth: 56
    }
}
