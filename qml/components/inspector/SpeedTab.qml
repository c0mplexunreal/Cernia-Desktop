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

    AppSlider {
        Layout.fillWidth: true
        label: ""
        labelWidth: 0
        leadingIcon: "qrc:/qt/qml/Cernia/resources/icons/ic_turtle.svg"
        leadingTooltip: "0.05x Slowest"
        trailingIcon: "qrc:/qt/qml/Cernia/resources/icons/ic_rabbit.svg"
        trailingTooltip: "4.00x Fastest"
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
