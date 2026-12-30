import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../theme"

Popup {
    id: root
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: 640
    height: 520
    modal: true
    padding: Theme.spaceLg
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    readonly property var sections: [
        {
            title: "PLAYBACK & NAVIGATION",
            items: [
                ["Space / K", "Play or Pause"],
                ["J / L", "Shuttle Reverse / Forward (1x, 2x)"],
                ["Left / Right", "Step -1 / +1 frame (Shift: 10 frames)"],
                ["Up / Down", "Jump to previous / next clip edge"],
                ["Home / End", "Jump to timeline start / end"],
                ["B", "Toggle Beat Marker at playhead"],
                ["[ / ]", "Jump to previous / next Beat Marker"]
            ]
        },
        {
            title: "EDITING & TRIM",
            items: [
                ["V / C", "Select tool / Razor cut tool"],
                ["S / Ctrl+K", "Split layer at playhead"],
                ["Q / W", "Split & delete left / right half (keep position)"],
                ["Shift+Q / Shift+W", "Split & ripple delete left / right half"],
                ["Shift+F", "Freeze Frame at playhead"],
                ["Delete / Backspace", "Delete selected keyframe(s) or layer"],
                ["Shift+Delete", "Ripple delete selected layer"],
                ["Ctrl+Z / Ctrl+Shift+Z", "Undo / Redo"]
            ]
        },
        {
            title: "LAYERS, GROUPS & KEYFRAMES",
            items: [
                ["T", "Add Text layer at playhead"],
                ["Ctrl+C / Ctrl+V / Ctrl+D", "Copy / Paste / Duplicate layer"],
                ["Ctrl+G / Ctrl+Shift+G", "Group / Ungroup selected layers"],
                ["Ctrl+L", "Link / Unlink selected clips"],
                ["Ctrl+Click Keyframe", "Multi-select keyframes for batch drag"],
                ["Ctrl+A", "Select all clips or media bin items"],
                ["M", "Mute active layer or source"]
            ]
        },
        {
            title: "TIMELINE, PROJECT & VIEW",
            items: [
                ["Ctrl+Scroll", "Zoom timeline at mouse cursor"],
                ["+ / - / \\", "Zoom in / out at playhead / Fit timeline"],
                ["Ctrl+S / Ctrl+Shift+S", "Save / Save Project As"],
                ["Ctrl+E", "Export Video dialog"],
                ["Ctrl+Shift+P", "Export current frame PNG"],
                ["F11", "Toggle fullscreen"],
                ["F1", "Show this keyboard shortcuts guide"]
            ]
        }
    ]

    enter: Transition {
        ParallelAnimation {
            NumberAnimation { property: "opacity"; from: 0.0; to: 1.0; duration: Theme.animPopup; easing.type: Theme.animEase }
            NumberAnimation { property: "scale"; from: 0.96; to: 1.0; duration: Theme.animPopup; easing.type: Theme.animEase }
        }
    }
    exit: Transition {
        ParallelAnimation {
            NumberAnimation { property: "opacity"; from: 1.0; to: 0.0; duration: Theme.animNormal; easing.type: Theme.animEaseIn }
            NumberAnimation { property: "scale"; from: 1.0; to: 0.97; duration: Theme.animNormal; easing.type: Theme.animEaseIn }
        }
    }

    Overlay.modal: Rectangle { color: "#88000000" }
    background: Rectangle {
        color: Theme.bgPopover
        radius: Theme.radiusLg
        border.width: 1
        border.color: Theme.borderStrong
    }

    contentItem: ColumnLayout {
        spacing: Theme.spaceMd

        RowLayout {
            Layout.fillWidth: true
            Text {
                Layout.fillWidth: true
                text: "KEYBOARD SHORTCUTS"
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontSizeSm
                font.weight: Font.DemiBold
                font.letterSpacing: 0.6
                color: Theme.textPrimary
            }
            AppButton {
                implicitWidth: 26
                implicitHeight: 26
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_close.svg"
                iconSize: 12
                variant: "ghost"
                onClicked: root.close()
            }
        }

        Flickable {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: width
            contentHeight: listCol.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            ColumnLayout {
                id: listCol
                width: parent.width - 10
                spacing: Theme.spaceMd

                Repeater {
                    model: root.sections
                    ColumnLayout {
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: 5

                        Text {
                            text: modelData.title
                            font.family: Theme.fontSans
                            font.pixelSize: 10
                            font.weight: Font.DemiBold
                            font.letterSpacing: 0.6
                            color: Theme.accentText
                        }

                        Repeater {
                            model: modelData.items
                            Rectangle {
                                required property var modelData
                                Layout.fillWidth: true
                                implicitHeight: 28
                                radius: Theme.radiusXs
                                color: Theme.bgRecessed
                                border.width: 1
                                border.color: Theme.borderSubtle

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 10
                                    anchors.rightMargin: 10
                                    Text {
                                        Layout.fillWidth: true
                                        text: modelData[1]
                                        font.family: Theme.fontSans
                                        font.pixelSize: Theme.fontSizeXs
                                        color: Theme.textSecondary
                                    }
                                    Rectangle {
                                        implicitWidth: keyLbl.implicitWidth + 14
                                        implicitHeight: 20
                                        radius: 4
                                        color: Theme.bgSurface
                                        border.width: 1
                                        border.color: Theme.borderStrong
                                        Text {
                                            id: keyLbl
                                            anchors.centerIn: parent
                                            text: modelData[0]
                                            font.family: Theme.fontMono
                                            font.pixelSize: 10
                                            color: Theme.textPrimary
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Item { Layout.fillWidth: true }
            AppButton {
                implicitHeight: 28
                text: "Close"
                variant: "primary"
                onClicked: root.close()
            }
        }
    }
}
