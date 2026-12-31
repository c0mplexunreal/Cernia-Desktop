import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../../theme"
import ".."

Flickable {
    id: root
    signal rigLayerInserted(string kind)

    clip: true
    contentHeight: contentCol.implicitHeight + Theme.spaceMd * 2
    boundsBehavior: Flickable.StopAtBounds

    ScrollBar.vertical: ScrollBar {
        policy: ScrollBar.AsNeeded
        width: 6
        contentItem: Rectangle {
            radius: 3
            color: parent.pressed || parent.hovered ? Theme.scrollThumbHover : Theme.scrollThumb
        }
        background: Item {}
    }

    ColumnLayout {
        id: contentCol
        width: Math.max(120, root.width - Theme.spaceMd * 2)
        x: Theme.spaceMd
        y: Theme.spaceMd
        spacing: Theme.spaceSm

        Text {
            Layout.fillWidth: true
            text: "RIG & CAMERA"
            font.family: Theme.fontSans
            font.pixelSize: Theme.fontSizeXs
            font.weight: Font.DemiBold
            font.letterSpacing: 0.5
            color: Theme.textMuted
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: nullRow.implicitHeight + 16
            radius: Theme.radiusMd
            color: nullMouse.containsMouse ? Theme.bgSurfaceHover : Theme.bgRecessed
            border.width: 1
            border.color: nullMouse.containsMouse ? Theme.layerColorNull : Theme.borderSubtle

            RowLayout {
                id: nullRow
                anchors.fill: parent
                anchors.margins: 8
                spacing: 10

                Rectangle {
                    Layout.preferredWidth: 34
                    Layout.preferredHeight: 34
                    radius: Theme.radiusSm
                    color: Theme.withAlpha(Theme.layerColorNull, 0.18)
                    border.width: 1
                    border.color: Theme.withAlpha(Theme.layerColorNull, 0.55)

                    Image {
                        anchors.centerIn: parent
                        width: 16
                        height: 16
                        source: "qrc:/qt/qml/Cernia/resources/icons/ic_null.svg"
                        sourceSize.width: 32
                        sourceSize.height: 32
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    Text {
                        text: "Null Object"
                        font.family: Theme.fontSans
                        font.pixelSize: Theme.fontSizeSm
                        font.weight: Font.DemiBold
                        color: Theme.textPrimary
                    }

                    Text {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        text: "Empty transform controller for parenting multiple layers together."
                        font.family: Theme.fontSans
                        font.pixelSize: 11
                        color: Theme.textMuted
                    }
                }

                Image {
                    Layout.preferredWidth: 12
                    Layout.preferredHeight: 12
                    source: "qrc:/qt/qml/Cernia/resources/icons/ic_plus.svg"
                    sourceSize.width: 24
                    sourceSize.height: 24
                    opacity: 0.75
                }
            }

            MouseArea {
                id: nullMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: {
                    appController.setActivePane("timeline")
                    if (appController.addNullLayerAtPlayhead() > 0) root.rigLayerInserted("null")
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: camRow.implicitHeight + 16
            radius: Theme.radiusMd
            color: camMouse.containsMouse ? Theme.bgSurfaceHover : Theme.bgRecessed
            border.width: 1
            border.color: camMouse.containsMouse ? Theme.layerColorCamera : Theme.borderSubtle

            RowLayout {
                id: camRow
                anchors.fill: parent
                anchors.margins: 8
                spacing: 10

                Rectangle {
                    Layout.preferredWidth: 34
                    Layout.preferredHeight: 34
                    radius: Theme.radiusSm
                    color: Theme.withAlpha(Theme.layerColorCamera, 0.18)
                    border.width: 1
                    border.color: Theme.withAlpha(Theme.layerColorCamera, 0.55)

                    Image {
                        anchors.centerIn: parent
                        width: 16
                        height: 16
                        source: "qrc:/qt/qml/Cernia/resources/icons/ic_camera.svg"
                        sourceSize.width: 32
                        sourceSize.height: 32
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    Text {
                        text: "Camera 2.5D"
                        font.family: Theme.fontSans
                        font.pixelSize: Theme.fontSizeSm
                        font.weight: Font.DemiBold
                        color: Theme.textPrimary
                    }

                    Text {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        text: "Drives program view pan, zoom, depth offset and rotation."
                        font.family: Theme.fontSans
                        font.pixelSize: 11
                        color: Theme.textMuted
                    }
                }

                Image {
                    Layout.preferredWidth: 12
                    Layout.preferredHeight: 12
                    source: "qrc:/qt/qml/Cernia/resources/icons/ic_plus.svg"
                    sourceSize.width: 24
                    sourceSize.height: 24
                    opacity: 0.75
                }
            }

            MouseArea {
                id: camMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: {
                    appController.setActivePane("timeline")
                    if (appController.addCameraLayerAtPlayhead() > 0) root.rigLayerInserted("camera")
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            Layout.topMargin: 2
            color: Theme.borderSubtle
        }

        RowLayout {
            Layout.fillWidth: true
            Text {
                Layout.fillWidth: true
                text: "ACTIVE RIG LAYERS"
                font.family: Theme.fontSans
                font.pixelSize: 10
                font.weight: Font.DemiBold
                font.letterSpacing: 0.6
                color: Theme.textMuted
            }

            AppButton {
                visible: appController.selectedClipParentId >= 0
                implicitHeight: 22
                leftPadding: 6
                rightPadding: 6
                text: "Clear Parent"
                variant: "ghost"
                onClicked: appController.setSelectedLayerParent(-1)
            }
        }

        Text {
            visible: appController.rigLayers.length === 0
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            text: "No Null or Camera layers yet. Click a card above to create one at the playhead."
            font.family: Theme.fontSans
            font.pixelSize: 11
            color: Theme.textMuted
        }

        Repeater {
            model: appController.rigLayers

            Rectangle {
                id: rigCard
                required property var modelData
                readonly property bool isCamera: modelData.kind === "camera"
                readonly property bool isParentOfSelected: appController.selectedClipParentId === modelData.id
                readonly property bool canParentSelected: appController.timelineModel.selectedClipId >= 0
                    && appController.timelineModel.selectedClipId !== modelData.id
                    && !appController.selectedClipIsAudio

                Layout.fillWidth: true
                implicitHeight: rigCardRow.implicitHeight + 12
                radius: Theme.radiusSm
                color: modelData.selected ? Theme.accentSoft : Theme.bgRecessed
                border.width: 1
                border.color: modelData.selected ? Theme.accentBorder : Theme.borderSubtle

                RowLayout {
                    id: rigCardRow
                    anchors.fill: parent
                    anchors.margins: 6
                    spacing: 8

                    Image {
                        Layout.preferredWidth: 14
                        Layout.preferredHeight: 14
                        source: rigCard.isCamera
                            ? "qrc:/qt/qml/Cernia/resources/icons/ic_camera.svg"
                            : "qrc:/qt/qml/Cernia/resources/icons/ic_null.svg"
                        sourceSize.width: 28
                        sourceSize.height: 28
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 1

                        Text {
                            Layout.fillWidth: true
                            text: rigCard.modelData.name
                            elide: Text.ElideRight
                            font.family: Theme.fontSans
                            font.pixelSize: Theme.fontSizeXs
                            font.weight: Font.DemiBold
                            color: Theme.textPrimary
                        }

                        Text {
                            Layout.fillWidth: true
                            text: rigCard.modelData.startText + " | " + rigCard.modelData.durationText
                            elide: Text.ElideRight
                            font.family: Theme.fontMono
                            font.pixelSize: 10
                            color: Theme.textMuted
                        }
                    }

                    AppButton {
                        visible: rigCard.canParentSelected
                        implicitHeight: 22
                        leftPadding: 6
                        rightPadding: 6
                        text: rigCard.isParentOfSelected ? "Unparent" : "Parent"
                        variant: "secondary"
                        activeTone: rigCard.isParentOfSelected ? "accent" : ""
                        tooltipText: rigCard.isParentOfSelected
                            ? "Detach selected layer from this rig"
                            : "Parent selected layer to this rig"
                        onClicked: appController.setSelectedLayerParent(
                            rigCard.isParentOfSelected ? -1 : rigCard.modelData.id)
                    }

                    AppButton {
                        implicitHeight: 22
                        leftPadding: 6
                        rightPadding: 6
                        text: rigCard.modelData.selected ? "Active" : "Select"
                        variant: "ghost"
                        activeTone: rigCard.modelData.selected ? "accent" : ""
                        onClicked: {
                            appController.setActivePane("timeline")
                            appController.timelineModel.setSelectedClipId(rigCard.modelData.id)
                        }
                    }
                }
            }
        }
    }
}
