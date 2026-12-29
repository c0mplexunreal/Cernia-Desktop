import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../theme"

Popup {
    id: effectBrowser
    signal effectChosen(string effectType)

    property var categoriesModel: []
    property var catalogModel: []
    property string selectedCategoryId: ""
    property string searchText: ""
    onSelectedCategoryIdChanged: if (effectScroll) effectScroll.contentY = 0
    onSearchTextChanged: if (effectScroll) effectScroll.contentY = 0

    readonly property bool browsingCategories: searchText.trim().length === 0 && selectedCategoryId === ""
    readonly property var shownEffects: {
        const query = searchText.trim().toLowerCase()
        let list = catalogModel
        if (selectedCategoryId !== "") {
            list = list.filter(function(item) { return item.categoryId === selectedCategoryId })
        }
        if (query.length > 0) {
            list = list.filter(function(item) {
                const haystack = (item.name + " " + item.description + " " + categoryName(item.categoryId)).toLowerCase()
                return haystack.indexOf(query) >= 0
            })
        }
        return list
    }

    function categoryName(categoryId) {
        for (let i = 0; i < categoriesModel.length; ++i) {
            if (categoriesModel[i].id === categoryId) return categoriesModel[i].name
        }
        return ""
    }

    function refresh() {
        categoriesModel = appController.effectCategories()
        catalogModel = appController.effectCatalog()
        selectedCategoryId = ""
        searchText = ""
        if (effectSearchField) effectSearchField.text = ""
    }

    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(860, parent ? parent.width - 48 : 860)
    height: Math.min(640, parent ? parent.height - 56 : 640)
    modal: true
    padding: 0
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    onOpened: refresh()
    onClosed: effectSearchField.focus = false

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

    background: Rectangle {
        color: Theme.bgPopover
        radius: Theme.radiusLg
        border.width: 1
        border.color: Theme.borderStrong
    }

    contentItem: ColumnLayout {
        width: effectBrowser.availableWidth
        height: effectBrowser.availableHeight
        spacing: 0

        RowLayout {
            id: effectHeader
            Layout.fillWidth: true
            Layout.leftMargin: 16
            Layout.rightMargin: 16
            Layout.topMargin: 14
            Layout.bottomMargin: 10
            spacing: 10

            Image {
                Layout.preferredWidth: 18
                Layout.preferredHeight: 18
                source: "qrc:/qt/qml/Cernia/resources/icons/ic_fx.svg"
                fillMode: Image.PreserveAspectFit
                sourceSize.width: 36
                sourceSize.height: 36
            }

            Text {
                text: "ADD EFFECT"
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontSizeXs
                font.weight: Font.DemiBold
                font.letterSpacing: 0.8
                color: Theme.accentText
            }

            Rectangle {
                id: effectSearchBox
                Layout.fillWidth: true
                Layout.maximumWidth: 340
                Layout.preferredHeight: 32
                radius: Theme.radiusSm
                color: Theme.bgRecessed
                border.width: 1
                border.color: effectSearchField.activeFocus ? Theme.accentBorder : Theme.borderSubtle

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    anchors.rightMargin: 4
                    spacing: 6

                    Image {
                        Layout.preferredWidth: 14
                        Layout.preferredHeight: 14
                        source: "qrc:/qt/qml/Cernia/resources/icons/ic_search.svg"
                        fillMode: Image.PreserveAspectFit
                        sourceSize.width: 28
                        sourceSize.height: 28
                        opacity: 0.7
                    }

                    TextField {
                        id: effectSearchField
                        Layout.fillWidth: true
                        Layout.preferredHeight: 28
                        placeholderText: "Search effects..."
                        placeholderTextColor: Theme.textMuted
                        color: Theme.textPrimary
                        font.family: Theme.fontSans
                        font.pixelSize: Theme.fontSizeSm
                        selectByMouse: true
                        background: Rectangle { color: "transparent" }
                        onTextChanged: effectBrowser.searchText = text
                    }

                    AppButton {
                        visible: effectSearchField.text.length > 0
                        implicitWidth: 22
                        implicitHeight: 22
                        iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_close.svg"
                        iconSize: 10
                        variant: "ghost"
                        tooltipText: "Clear Search"
                        onClicked: effectSearchField.text = ""
                    }
                }
            }

            Item { Layout.fillWidth: true }

            AppButton {
                id: effectCloseButton
                implicitWidth: 28
                implicitHeight: 28
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_close.svg"
                iconSize: 14
                variant: "ghost"
                tooltipText: "Close"
                onClicked: effectBrowser.close()
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            Layout.leftMargin: 16
            Layout.rightMargin: 16
            color: Theme.borderSubtle
        }

        Flickable {
            id: effectScroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.topMargin: 12
            Layout.bottomMargin: 12
            clip: true
            contentWidth: width
            contentHeight: effectContent.implicitHeight + 8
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
                id: effectContent
                x: 16
                y: 4
                width: Math.max(160, effectScroll.width - 32)
                spacing: 12

                GridLayout {
                    id: categoryGrid
                    visible: effectBrowser.browsingCategories
                    Layout.fillWidth: true
                    columns: 3
                    columnSpacing: 10
                    rowSpacing: 10

                    Repeater {
                        id: categoryRepeater
                        model: effectBrowser.categoriesModel

                        delegate: Rectangle {
                            id: categoryCard
                            required property var modelData
                            required property int index
                            Layout.fillWidth: true
                            Layout.preferredHeight: 162
                            radius: Theme.radiusMd
                            color: categoryMouse.containsMouse ? Theme.bgSurfaceHover : Theme.bgRecessed
                            border.width: 1
                            border.color: categoryMouse.containsMouse ? Theme.accentBorder : Theme.borderSubtle
                            clip: true

                            ColumnLayout {
                                anchors.fill: parent
                                anchors.margins: 10
                                spacing: 8

                                Rectangle {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 72
                                    radius: Theme.radiusSm
                                    color: "#141418"
                                    clip: true

                                    Image {
                                        anchors.fill: parent
                                        source: categoryCard.modelData.illustration
                                        fillMode: Image.PreserveAspectFit
                                        sourceSize.width: 240
                                        sourceSize.height: 144
                                    }
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 6

                                    Text {
                                        Layout.fillWidth: true
                                        text: categoryCard.modelData.name
                                        elide: Text.ElideRight
                                        font.family: Theme.fontSans
                                        font.pixelSize: Theme.fontSizeSm
                                        font.weight: Font.DemiBold
                                        color: Theme.textPrimary
                                    }

                                    Rectangle {
                                        Layout.preferredWidth: 26
                                        Layout.preferredHeight: 18
                                        radius: 9
                                        color: Theme.accentSoft
                                        border.width: 1
                                        border.color: Theme.borderSubtle

                                        Text {
                                            anchors.centerIn: parent
                                            text: categoryCard.modelData.count
                                            font.family: Theme.fontMono
                                            font.pixelSize: 10
                                            color: Theme.textSecondary
                                        }
                                    }
                                }

                                Text {
                                    Layout.fillWidth: true
                                    text: categoryCard.modelData.description
                                    maximumLineCount: 2
                                    elide: Text.ElideRight
                                    wrapMode: Text.WordWrap
                                    font.family: Theme.fontSans
                                    font.pixelSize: Theme.fontSizeXs
                                    color: Theme.textMuted
                                }

                                Item { Layout.fillHeight: true }
                            }

                            MouseArea {
                                id: categoryMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: effectBrowser.selectedCategoryId = categoryCard.modelData.id
                            }
                        }
                    }
                }

                ColumnLayout {
                    visible: !effectBrowser.browsingCategories
                    Layout.fillWidth: true
                    spacing: 10

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        AppButton {
                            id: categoryBackButton
                            visible: effectBrowser.selectedCategoryId !== ""
                            implicitHeight: 28
                            iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_arrow_left.svg"
                            iconSize: 13
                            text: "All 12 Categories"
                            variant: "secondary"
                            onClicked: {
                                effectBrowser.selectedCategoryId = ""
                                effectSearchField.text = ""
                            }
                        }

                        Text {
                            Layout.fillWidth: true
                            text: effectBrowser.selectedCategoryId !== ""
                                ? effectBrowser.categoryName(effectBrowser.selectedCategoryId)
                                : (effectBrowser.searchText.trim().length > 0 ? "Search Results" : "All Effects")
                            elide: Text.ElideRight
                            font.family: Theme.fontSans
                            font.pixelSize: Theme.fontSizeSm
                            font.weight: Font.DemiBold
                            color: Theme.textPrimary
                        }

                        Text {
                            text: effectBrowser.shownEffects.length + " effects"
                            font.family: Theme.fontMono
                            font.pixelSize: Theme.fontSizeXs
                            color: Theme.textMuted
                        }
                    }

                    GridLayout {
                        id: effectsGrid
                        Layout.fillWidth: true
                        columns: 3
                        columnSpacing: 10
                        rowSpacing: 10

                        Repeater {
                            id: effectsRepeater
                            model: effectBrowser.shownEffects

                            delegate: Rectangle {
                                id: effectCard
                                required property var modelData
                                Layout.fillWidth: true
                                Layout.preferredHeight: 222
                                radius: Theme.radiusMd
                                color: effectMouse.containsMouse ? Theme.bgSurfaceHover : Theme.bgRecessed
                                border.width: 1
                                border.color: effectMouse.containsMouse ? Theme.accentBorder : Theme.borderSubtle
                                clip: true

                                ColumnLayout {
                                    anchors.fill: parent
                                    anchors.margins: 8
                                    spacing: 6

                                    Item {
                                        Layout.fillWidth: true
                                        Layout.preferredHeight: 142

                                        Image {
                                            anchors.fill: parent
                                            source: effectCard.modelData.previewUrl
                                            asynchronous: true
                                            cache: true
                                            smooth: true
                                            mipmap: true
                                            fillMode: Image.Stretch
                                            sourceSize.width: 260
                                            sourceSize.height: 160
                                        }

                                        Rectangle {
                                            visible: effectBrowser.selectedCategoryId === ""
                                            anchors.top: parent.top
                                            anchors.right: parent.right
                                            anchors.margins: 6
                                            width: cardCatLabel.implicitWidth + 10
                                            height: 18
                                            radius: 9
                                            color: "#cc111319"
                                            border.width: 1
                                            border.color: Theme.borderSubtle

                                            Text {
                                                id: cardCatLabel
                                                anchors.centerIn: parent
                                                text: effectBrowser.categoryName(effectCard.modelData.categoryId)
                                                font.family: Theme.fontSans
                                                font.pixelSize: 9
                                                color: Theme.textSecondary
                                            }
                                        }
                                    }

                                    Text {
                                        Layout.fillWidth: true
                                        text: effectCard.modelData.name
                                        elide: Text.ElideRight
                                        font.family: Theme.fontSans
                                        font.pixelSize: Theme.fontSizeSm
                                        font.weight: Font.DemiBold
                                        color: Theme.textPrimary
                                    }

                                    Text {
                                        Layout.fillWidth: true
                                        text: effectCard.modelData.description
                                        maximumLineCount: 2
                                        elide: Text.ElideRight
                                        wrapMode: Text.WordWrap
                                        font.family: Theme.fontSans
                                        font.pixelSize: 10
                                        color: Theme.textMuted
                                    }

                                    Item { Layout.fillHeight: true }
                                }

                                MouseArea {
                                    id: effectMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: {
                                        effectBrowser.effectChosen(effectCard.modelData.type)
                                        effectBrowser.close()
                                    }
                                }
                            }
                        }
                    }

                    Text {
                        visible: effectBrowser.shownEffects.length === 0
                        Layout.fillWidth: true
                        text: "No effects match your search."
                        font.family: Theme.fontSans
                        font.pixelSize: Theme.fontSizeXs
                        color: Theme.textMuted
                    }
                }
            }
        }
    }
}
