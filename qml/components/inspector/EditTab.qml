import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../../theme"
import ".."

ColumnLayout {
    signal importFontRequested()
    spacing: Theme.spaceSm

    ColumnLayout {
        visible: appController.selectedClipIsText
        Layout.fillWidth: true
        spacing: Theme.spaceSm

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 64
            color: Theme.bgRecessed
            radius: Theme.radiusXs
            border.width: 1
            border.color: clipTextArea.activeFocus ? Theme.accent : Theme.borderSubtle
            clip: true

            Connections {
                target: appController.timelineModel
                function onSelectedClipIdChanged() {
                    clipTextArea.focus = false
                }
            }

            TextArea {
                id: clipTextArea
                anchors.fill: parent
                anchors.margins: 4
                padding: 0
                color: Theme.textPrimary
                selectionColor: Theme.accentSoft
                selectedTextColor: Theme.textPrimary
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontSizeSm
                wrapMode: TextEdit.Wrap
                background: null

                Binding {
                    target: clipTextArea
                    property: "text"
                    value: appController.selectedClipText
                    when: !clipTextArea.activeFocus
                }

                onActiveFocusChanged: {
                    if (activeFocus) appController.timelineModel.beginUndoGroup()
                    else appController.timelineModel.endUndoGroup()
                }

                onTextChanged: {
                    if (activeFocus) appController.setSelectedClipText(
                        text,
                        appController.selectedClipFontFamily,
                        appController.selectedClipFontSize,
                        appController.selectedClipFontBold,
                        appController.selectedClipTextColor,
                        appController.selectedClipOutlineColor,
                        appController.selectedClipOutlineWidth,
                        appController.selectedClipBgColor,
                        appController.selectedClipTextAlign,
                        false)
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spaceSm

            ComboBox {
                id: fontCombo
                Layout.fillWidth: true
                Layout.minimumWidth: 80
                implicitHeight: 26
                model: appController.availableFonts

                Binding {
                    target: fontCombo
                    property: "currentIndex"
                    value: {
                        const idx = fontCombo.model.indexOf(appController.selectedClipFontFamily)
                        return idx >= 0 ? idx : 0
                    }
                    when: !fontCombo.popup.visible
                }

                onActivated: (index) => appController.setSelectedClipText(
                    appController.selectedClipText,
                    model[index],
                    appController.selectedClipFontSize,
                    appController.selectedClipFontBold,
                    appController.selectedClipTextColor,
                    appController.selectedClipOutlineColor,
                    appController.selectedClipOutlineWidth,
                    appController.selectedClipBgColor,
                    appController.selectedClipTextAlign,
                    true)

                background: Rectangle {
                    color: Theme.bgRecessed
                    radius: Theme.radiusXs
                    border.width: 1
                    border.color: fontCombo.popup.visible ? Theme.accent : Theme.borderSubtle
                }

                contentItem: Text {
                    leftPadding: 6
                    text: fontCombo.displayText
                    color: Theme.textPrimary
                    font.family: Theme.fontSans
                    font.pixelSize: Theme.fontSizeSm
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                }

                indicator: Image {
                    x: fontCombo.width - width - 7
                    y: (fontCombo.height - height) / 2
                    width: 12
                    height: 12
                    source: "qrc:/qt/qml/Cernia/resources/icons/ic_chevron_down.svg"
                    sourceSize.width: 24
                    sourceSize.height: 24
                    opacity: 0.7
                }

                delegate: ItemDelegate {
                    width: fontCombo.popup.width - 8
                    implicitHeight: 26
                    contentItem: Text {
                        text: modelData
                        color: Theme.textPrimary
                        font.family: Theme.fontSans
                        font.pixelSize: Theme.fontSizeSm
                        verticalAlignment: Text.AlignVCenter
                    }
                    background: Rectangle {
                        radius: Theme.radiusXs
                        color: parent.hovered ? Theme.bgSurfaceHover : "transparent"
                    }
                }

                popup: Popup {
                    y: fontCombo.height + 2
                    width: fontCombo.width
                    implicitHeight: Math.min(260, contentItem.implicitHeight + 8)
                    padding: 4

                    contentItem: ListView {
                        clip: true
                        implicitHeight: contentHeight
                        model: fontCombo.popup.visible ? fontCombo.delegateModel : null
                        currentIndex: fontCombo.highlightedIndex
                        ScrollIndicator.vertical: ScrollIndicator {}
                    }

                    background: Rectangle {
                        color: Theme.bgPopover
                        radius: Theme.radiusSm
                        border.width: 1
                        border.color: Theme.borderStrong
                    }
                }
            }

            AppButton {
                text: "B"
                activeTone: appController.selectedClipFontBold ? "accent" : ""
                tooltipText: "Bold"
                onClicked: appController.setSelectedClipText(
                    appController.selectedClipText,
                    appController.selectedClipFontFamily,
                    appController.selectedClipFontSize,
                    !appController.selectedClipFontBold,
                    appController.selectedClipTextColor,
                    appController.selectedClipOutlineColor,
                    appController.selectedClipOutlineWidth,
                    appController.selectedClipBgColor,
                    appController.selectedClipTextAlign,
                    true)
            }

            AppButton {
                text: "I"
                activeTone: appController.selectedClipFontItalic ? "accent" : ""
                tooltipText: "Italic"
                onClicked: appController.setSelectedClipTypography(
                    !appController.selectedClipFontItalic,
                    appController.selectedClipLetterSpacing,
                    appController.selectedClipLineHeight,
                    true)
            }

            AppButton {
                implicitWidth: 26
                implicitHeight: 26
                leftPadding: 0
                rightPadding: 0
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_plus.svg"
                iconSize: 12
                variant: "secondary"
                tooltipText: "Import Custom Font (.ttf / .otf)"
                onClicked: importFontRequested()
            }
        }

        AppSlider {
            Layout.fillWidth: true
            label: "Tracking"
            keyframeProp: "letterSpacing"
            from: -10
            to: 40
            stepSize: 0.5
            decimals: 1
            suffix: "px"
            centeredZero: true
            value: appController.selectedClipLetterSpacing
            defaultValue: 0.0
            onEditStarted: appController.timelineModel.beginUndoGroup()
            onEditFinished: appController.timelineModel.endUndoGroup()
            onValueEdited: (v, commit) => appController.setSelectedClipTypography(
                appController.selectedClipFontItalic,
                v,
                appController.selectedClipLineHeight,
                commit)
        }

        AppSlider {
            Layout.fillWidth: true
            label: "Line H"
            keyframeProp: "lineHeight"
            from: 0.7
            to: 2.5
            stepSize: 0.05
            decimals: 2
            suffix: "x"
            value: appController.selectedClipLineHeight
            defaultValue: 1.18
            onEditStarted: appController.timelineModel.beginUndoGroup()
            onEditFinished: appController.timelineModel.endUndoGroup()
            onValueEdited: (v, commit) => appController.setSelectedClipTypography(
                appController.selectedClipFontItalic,
                appController.selectedClipLetterSpacing,
                v,
                commit)
        }

        AppSlider {
            Layout.fillWidth: true
            label: "Size"
            keyframeProp: "fontSize"
            from: 16
            to: 240
            stepSize: 1
            decimals: 0
            suffix: "px"
            value: appController.selectedClipFontSize
            defaultValue: 64
            onEditStarted: appController.timelineModel.beginUndoGroup()
            onEditFinished: appController.timelineModel.endUndoGroup()
            onValueEdited: (v, commit) => appController.setSelectedClipText(
                appController.selectedClipText,
                appController.selectedClipFontFamily,
                Math.round(v),
                appController.selectedClipFontBold,
                appController.selectedClipTextColor,
                appController.selectedClipOutlineColor,
                appController.selectedClipOutlineWidth,
                appController.selectedClipBgColor,
                appController.selectedClipTextAlign,
                commit)
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spaceXs

            Repeater {
                model: [{ label: "L", align: 0 }, { label: "C", align: 1 }, { label: "R", align: 2 }]

                AppButton {
                    required property var modelData
                    Layout.fillWidth: true
                    text: modelData.label
                    activeTone: appController.selectedClipTextAlign === modelData.align ? "accent" : ""
                    onClicked: appController.setSelectedClipText(
                        appController.selectedClipText,
                        appController.selectedClipFontFamily,
                        appController.selectedClipFontSize,
                        appController.selectedClipFontBold,
                        appController.selectedClipTextColor,
                        appController.selectedClipOutlineColor,
                        appController.selectedClipOutlineWidth,
                        appController.selectedClipBgColor,
                        modelData.align,
                        true)
                }
            }
        }
    }

    ColumnLayout {
        id: shapeSection
        visible: appController.selectedClipIsShape
        Layout.fillWidth: true
        spacing: Theme.spaceSm

        readonly property bool isCustomVector: appController.selectedClipShapeType === "vectorPath" || appController.selectedClipShapeType === "freehand"

        function shapeLabel(t) {
            const labels = {
                rect: "Rectangle",
                roundedRect: "Rounded Rect",
                ellipse: "Ellipse",
                triangle: "Triangle",
                diamond: "Diamond",
                pentagon: "Pentagon",
                hexagon: "Hexagon",
                octagon: "Octagon",
                polygon: "Polygon",
                star: "Star",
                arrow: "Arrow",
                plus: "Plus",
                heart: "Heart",
                ring: "Ring",
                pie: "Pie",
                speechBubble: "Speech Bubble",
                line: "Line",
                vectorPath: "Vector Path",
                freehand: "Freehand"
            }
            return labels[t] || t
        }

        RowLayout {
            Layout.fillWidth: true
            Text {
                text: "SHAPE"
                font.family: Theme.fontSans
                font.pixelSize: 10
                font.weight: Font.DemiBold
                font.letterSpacing: 0.6
                color: Theme.textMuted
            }
            Item { Layout.fillWidth: true }
            Text {
                text: shapeSection.shapeLabel(appController.selectedClipShapeType)
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontSizeXs
                font.weight: Font.DemiBold
                color: Theme.textPrimary
            }
        }

        RowLayout {
            visible: shapeSection.isCustomVector
            Layout.fillWidth: true
            spacing: 6

            AppButton {
                Layout.fillWidth: true
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_pen.svg"
                iconSize: 13
                text: appController.previewDrawMode === "editPoints" ? "Done Editing" : "Edit Points"
                activeTone: appController.previewDrawMode === "editPoints" ? "accent" : ""
                onClicked: appController.setPreviewDrawMode(
                    appController.previewDrawMode === "editPoints" ? "" : "editPoints")
            }

            AppButton {
                text: appController.selectedClipVectorClosed ? "Closed" : "Open"
                variant: "secondary"
                activeTone: appController.selectedClipVectorClosed ? "accent" : ""
                onClicked: appController.setSelectedLayerVectorPath(
                    appController.selectedClipVectorPathData,
                    !appController.selectedClipVectorClosed,
                    true)
            }
        }

        AppSlider {
            visible: !shapeSection.isCustomVector
            Layout.fillWidth: true
            label: "Width"
            keyframeProp: "shapeWidth"
            from: 16
            to: 1920
            stepSize: 1
            decimals: 0
            suffix: "px"
            value: appController.selectedClipShapeWidth
            defaultValue: 360
            onEditStarted: appController.timelineModel.beginUndoGroup()
            onEditFinished: appController.timelineModel.endUndoGroup()
            onValueEdited: (v, commit) => appController.setSelectedLayerShape(
                appController.selectedClipShapeType,
                Math.round(v),
                appController.selectedClipShapeHeight,
                appController.selectedClipCornerRadius,
                commit)
        }

        AppSlider {
            visible: !shapeSection.isCustomVector
            Layout.fillWidth: true
            label: "Height"
            keyframeProp: "shapeHeight"
            from: 16
            to: 1080
            stepSize: 1
            decimals: 0
            suffix: "px"
            value: appController.selectedClipShapeHeight
            defaultValue: 360
            onEditStarted: appController.timelineModel.beginUndoGroup()
            onEditFinished: appController.timelineModel.endUndoGroup()
            onValueEdited: (v, commit) => appController.setSelectedLayerShape(
                appController.selectedClipShapeType,
                appController.selectedClipShapeWidth,
                Math.round(v),
                appController.selectedClipCornerRadius,
                commit)
        }

        AppSlider {
            visible: appController.selectedClipShapeType === "roundedRect" || appController.selectedClipShapeType === "speechBubble"
            Layout.fillWidth: true
            label: "Corner"
            keyframeProp: "cornerRadius"
            from: 0
            to: 240
            stepSize: 1
            decimals: 0
            suffix: "px"
            value: appController.selectedClipCornerRadius
            defaultValue: 32
            onEditStarted: appController.timelineModel.beginUndoGroup()
            onEditFinished: appController.timelineModel.endUndoGroup()
            onValueEdited: (v, commit) => appController.setSelectedLayerShape(
                appController.selectedClipShapeType,
                appController.selectedClipShapeWidth,
                appController.selectedClipShapeHeight,
                Math.round(v),
                commit)
        }

        AppSlider {
            visible: appController.selectedClipShapeType === "polygon"
            Layout.fillWidth: true
            label: "Sides"
            from: 3
            to: 24
            stepSize: 1
            decimals: 0
            suffix: ""
            value: appController.selectedClipPolygonSides
            defaultValue: 6
            onEditStarted: appController.timelineModel.beginUndoGroup()
            onEditFinished: appController.timelineModel.endUndoGroup()
            onValueEdited: (v, commit) => appController.setSelectedLayerPolygonSides(Math.round(v), commit)
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            Layout.topMargin: 2
            color: Theme.borderSubtle
        }

        Text {
            text: "TRIM PATH"
            font.family: Theme.fontSans
            font.pixelSize: 10
            font.weight: Font.DemiBold
            font.letterSpacing: 0.6
            color: Theme.textMuted
        }

        AppSlider {
            Layout.fillWidth: true
            label: "Start"
            keyframeProp: "trimStart"
            from: 0.0
            to: 1.0
            displayMultiplier: 100
            stepSize: 0.01
            decimals: 0
            suffix: "%"
            value: appController.selectedClipTrimStart
            defaultValue: 0.0
            onEditStarted: appController.timelineModel.beginUndoGroup()
            onEditFinished: appController.timelineModel.endUndoGroup()
            onValueEdited: (v, commit) => appController.setSelectedLayerTrimPath(
                v,
                appController.selectedClipTrimEnd,
                appController.selectedClipTrimOffset,
                commit)
        }

        AppSlider {
            Layout.fillWidth: true
            label: "End"
            keyframeProp: "trimEnd"
            from: 0.0
            to: 1.0
            displayMultiplier: 100
            stepSize: 0.01
            decimals: 0
            suffix: "%"
            value: appController.selectedClipTrimEnd
            defaultValue: 1.0
            onEditStarted: appController.timelineModel.beginUndoGroup()
            onEditFinished: appController.timelineModel.endUndoGroup()
            onValueEdited: (v, commit) => appController.setSelectedLayerTrimPath(
                appController.selectedClipTrimStart,
                v,
                appController.selectedClipTrimOffset,
                commit)
        }

        AppSlider {
            Layout.fillWidth: true
            label: "Offset"
            keyframeProp: "trimOffset"
            from: -360
            to: 360
            stepSize: 1
            decimals: 0
            suffix: "°"
            centeredZero: true
            value: appController.selectedClipTrimOffset
            defaultValue: 0.0
            onEditStarted: appController.timelineModel.beginUndoGroup()
            onEditFinished: appController.timelineModel.endUndoGroup()
            onValueEdited: (v, commit) => appController.setSelectedLayerTrimPath(
                appController.selectedClipTrimStart,
                appController.selectedClipTrimEnd,
                Math.round(v),
                commit)
        }
    }

    ColumnLayout {
        visible: !appController.selectedClipIsText && !appController.selectedClipIsShape
        Layout.fillWidth: true
        spacing: Theme.spaceSm

        AppSlider {
            visible: !appController.selectedClipIsNull && !appController.selectedClipIsCamera
            Layout.fillWidth: true
            label: "Volume"
            keyframeProp: "volume"
            from: 0
            to: 2
            displayMultiplier: 100
            decimals: 0
            suffix: "%"
            value: appController.selectedClipVolume
            defaultValue: 1.0
            onEditStarted: appController.timelineModel.beginUndoGroup()
            onEditFinished: appController.timelineModel.endUndoGroup()
            onValueEdited: (v, commit) => appController.setSelectedClipTransform(
                appController.selectedClipScale,
                appController.selectedClipOffsetX,
                appController.selectedClipOffsetY,
                appController.selectedClipOpacity,
                v,
                commit)
        }

        AppButton {
            visible: !appController.selectedClipIsNull && !appController.selectedClipIsCamera
            Layout.fillWidth: true
            text: appController.selectedClipLayerMuted ? "Mute: ON" : "Mute: OFF"
            activeTone: appController.selectedClipLayerMuted ? "warn" : ""
            onClicked: appController.setLayerMuted(
                appController.timelineModel.selectedClipId,
                !appController.selectedClipLayerMuted)
        }

        InfoRow {
            visible: appController.selectedClipIsNull || appController.selectedClipIsCamera
            Layout.fillWidth: true
            label: "Type"
            value: appController.selectedClipTypeName
            monospace: false
            labelWidth: 56
        }

        Text {
            visible: appController.selectedClipIsNull || appController.selectedClipIsCamera
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            text: appController.selectedClipIsCamera
                ? "Camera layers drive the program view. Use Move & Transform to position the camera."
                : "Null layers are transform controls for parenting other layers. Use Move & Transform."
            font.family: Theme.fontSans
            font.pixelSize: Theme.fontSizeXs
            color: Theme.textMuted
        }

        InfoRow {
            Layout.fillWidth: true
            label: "Start"
            value: appController.selectedClipStartText
            labelWidth: 56
        }

        InfoRow {
            Layout.fillWidth: true
            label: "Duration"
            value: appController.selectedClipDurationText
            labelWidth: 56
        }
    }
}
