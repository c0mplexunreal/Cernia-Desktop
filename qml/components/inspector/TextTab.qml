import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../../theme"
import ".."

Item {
    id: root
    signal importFontRequested()
    signal textInserted()

    property string searchQuery: ""
    property string selectedFontFamily: appController.selectedClipIsText
        ? appController.selectedClipFontFamily
        : (appController.availableFonts && appController.availableFonts.indexOf("Segoe UI") >= 0
            ? "Segoe UI"
            : (appController.availableFonts.length > 0 ? appController.availableFonts[0] : "Segoe UI"))

    readonly property var filteredFonts: {
        const all = appController.availableFonts || []
        const q = root.searchQuery.trim().toLowerCase()
        if (q.length === 0) return all
        const out = []
        for (let i = 0; i < all.length; ++i) {
            if (all[i].toLowerCase().indexOf(q) >= 0) out.push(all[i])
        }
        return out
    }

    readonly property var stylePresets: [
        { name: "Title", sample: "TITLE", size: 84, bold: true, color: "#ffffff", outline: "#000000", outlineW: 0, bg: "transparent" },
        { name: "Subtitle", sample: "Subtitle text", size: 42, bold: false, color: "#e4e4e7", outline: "#000000", outlineW: 0, bg: "transparent" },
        { name: "Bold Outline", sample: "IMPACT", size: 78, bold: true, color: "#ffffff", outline: "#000000", outlineW: 6, bg: "transparent" },
        { name: "Caption Box", sample: "Caption", size: 40, bold: true, color: "#ffffff", outline: "#000000", outlineW: 0, bg: "#b309090b" },
        { name: "Minimal", sample: "minimal", size: 48, bold: false, color: "#f4f4f5", outline: "#000000", outlineW: 0, bg: "transparent" },
        { name: "Accent Tag", sample: "NEW", size: 54, bold: true, color: "#09090b", outline: "#000000", outlineW: 0, bg: "#f59e0b" }
    ]

    function addPreset(p) {
        appController.setActivePane("timeline")
        const id = appController.addTextClipAtPlayhead(p.sample)
        if (id > 0) {
            appController.setSelectedClipText(
                p.sample,
                root.selectedFontFamily,
                p.size,
                p.bold,
                p.color,
                p.outline,
                p.outlineW,
                p.bg,
                1,
                true)
            root.textInserted()
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.spaceMd
        spacing: Theme.spaceSm

        RowLayout {
            Layout.fillWidth: true
            spacing: 6

            AppButton {
                Layout.fillWidth: true
                implicitHeight: 30
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_text.svg"
                iconSize: 13
                text: "Add Text"
                variant: "primary"
                tooltipText: "Add text layer at playhead (T)"
                onClicked: {
                    appController.setActivePane("timeline")
                    const id = appController.addTextClipAtPlayhead("Title")
                    if (id > 0) {
                        if (root.selectedFontFamily.length > 0) {
                            appController.setSelectedClipText(
                                "Title",
                                root.selectedFontFamily,
                                64,
                                true,
                                "#ffffff",
                                "#000000",
                                4,
                                "transparent",
                                1,
                                true)
                        }
                        root.textInserted()
                    }
                }
            }

            AppButton {
                implicitHeight: 30
                leftPadding: 8
                rightPadding: 8
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_plus.svg"
                iconSize: 11
                text: "Font"
                variant: "secondary"
                tooltipText: "Import custom font (.ttf / .otf)"
                onClicked: root.importFontRequested()
            }
        }

        Text {
            Layout.fillWidth: true
            text: "STYLE PRESETS"
            font.family: Theme.fontSans
            font.pixelSize: 10
            font.weight: Font.DemiBold
            font.letterSpacing: 0.6
            color: Theme.textMuted
        }

        GridLayout {
            Layout.fillWidth: true
            columns: 2
            columnSpacing: 6
            rowSpacing: 6

            Repeater {
                model: root.stylePresets

                Rectangle {
                    id: presetCard
                    required property var modelData
                    Layout.fillWidth: true
                    Layout.preferredHeight: 46
                    radius: Theme.radiusSm
                    color: presetMouse.containsMouse ? Theme.bgSurfaceHover : Theme.bgRecessed
                    border.width: 1
                    border.color: presetMouse.containsMouse ? Theme.borderStrong : Theme.borderSubtle

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 6
                        spacing: 1

                        Rectangle {
                            Layout.alignment: Qt.AlignHCenter
                            radius: 3
                            color: presetCard.modelData.bg === "transparent" ? "transparent" : presetCard.modelData.bg
                            implicitWidth: sampleText.implicitWidth + (presetCard.modelData.bg === "transparent" ? 0 : 10)
                            implicitHeight: sampleText.implicitHeight + 2

                            Text {
                                id: sampleText
                                anchors.centerIn: parent
                                text: presetCard.modelData.sample
                                font.family: root.selectedFontFamily
                                font.pixelSize: 13
                                font.weight: presetCard.modelData.bold ? Font.Bold : Font.Normal
                                color: presetCard.modelData.color
                                style: presetCard.modelData.outlineW > 0 ? Text.Outline : Text.Normal
                                styleColor: presetCard.modelData.outline
                            }
                        }

                        Text {
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            text: presetCard.modelData.name
                            elide: Text.ElideRight
                            font.family: Theme.fontSans
                            font.pixelSize: 10
                            color: Theme.textMuted
                        }
                    }

                    MouseArea {
                        id: presetMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.addPreset(presetCard.modelData)
                    }
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: Theme.borderSubtle
        }

        RowLayout {
            Layout.fillWidth: true
            Text {
                Layout.fillWidth: true
                text: "FONTS (" + root.filteredFonts.length + " / " + (appController.availableFonts ? appController.availableFonts.length : 0) + ")"
                font.family: Theme.fontSans
                font.pixelSize: 10
                font.weight: Font.DemiBold
                font.letterSpacing: 0.6
                color: Theme.textMuted
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 28
            radius: Theme.radiusXs
            color: Theme.bgRecessed
            border.width: 1
            border.color: fontSearchField.activeFocus ? Theme.accent : Theme.borderSubtle

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 7
                anchors.rightMargin: 6
                spacing: 6

                Image {
                    Layout.preferredWidth: 12
                    Layout.preferredHeight: 12
                    source: "qrc:/qt/qml/Cernia/resources/icons/ic_search.svg"
                    sourceSize.width: 24
                    sourceSize.height: 24
                    opacity: 0.6
                }

                TextInput {
                    id: fontSearchField
                    Layout.fillWidth: true
                    color: Theme.textPrimary
                    selectionColor: Theme.accentSoft
                    selectedTextColor: Theme.textPrimary
                    font.family: Theme.fontSans
                    font.pixelSize: Theme.fontSizeXs
                    clip: true
                    onTextChanged: root.searchQuery = text

                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: "Search installed fonts..."
                        color: Theme.textMuted
                        font: fontSearchField.font
                        visible: fontSearchField.text.length === 0
                    }
                }

                AppButton {
                    visible: fontSearchField.text.length > 0
                    implicitWidth: 18
                    implicitHeight: 18
                    iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_close.svg"
                    iconSize: 9
                    variant: "ghost"
                    onClicked: {
                        fontSearchField.text = ""
                        root.searchQuery = ""
                    }
                }
            }
        }

        ListView {
            id: fontListView
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: 2
            model: root.filteredFonts

            ScrollBar.vertical: ScrollBar {
                id: fontScroll
                policy: ScrollBar.AsNeeded
                width: 6
                contentItem: Rectangle {
                    radius: 3
                    color: parent.pressed || parent.hovered ? Theme.scrollThumbHover : Theme.scrollThumb
                }
                background: Item {}
            }

            delegate: Rectangle {
                id: fontRow
                required property var modelData
                readonly property bool isSelected: (appController.selectedClipIsText
                    ? appController.selectedClipFontFamily
                    : root.selectedFontFamily) === modelData

                width: Math.max(120, fontListView.width - (fontScroll.visible ? 10 : 0))
                height: 36
                radius: Theme.radiusXs
                color: isSelected
                    ? Theme.accentSoft
                    : (fontRowMouse.containsMouse ? Theme.bgSurfaceHover : Theme.bgRecessed)
                border.width: 1
                border.color: isSelected ? Theme.accentBorder : "transparent"

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    anchors.rightMargin: 8
                    spacing: 8

                    Text {
                        Layout.preferredWidth: 26
                        text: "Aa"
                        font.family: fontRow.modelData
                        font.pixelSize: 15
                        color: fontRow.isSelected ? Theme.accentText : Theme.textSecondary
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0

                        Text {
                            Layout.fillWidth: true
                            text: fontRow.modelData
                            elide: Text.ElideRight
                            font.family: fontRow.modelData
                            font.pixelSize: 12
                            color: fontRow.isSelected ? Theme.textPrimary : Theme.textSecondary
                        }

                        Text {
                            Layout.fillWidth: true
                            text: fontRow.modelData
                            elide: Text.ElideRight
                            font.family: Theme.fontSans
                            font.pixelSize: 9
                            color: Theme.textMuted
                        }
                    }
                }

                MouseArea {
                    id: fontRowMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        root.selectedFontFamily = fontRow.modelData
                        if (appController.selectedClipIsText) {
                            appController.setSelectedClipText(
                                appController.selectedClipText,
                                fontRow.modelData,
                                appController.selectedClipFontSize,
                                appController.selectedClipFontBold,
                                appController.selectedClipTextColor,
                                appController.selectedClipOutlineColor,
                                appController.selectedClipOutlineWidth,
                                appController.selectedClipBgColor,
                                appController.selectedClipTextAlign,
                                true)
                        }
                    }
                }
            }
        }
    }
}
