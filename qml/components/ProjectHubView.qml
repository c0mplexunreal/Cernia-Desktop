import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts
import QtQuick.Effects
import "../theme"

Rectangle {
    id: root
    signal newProjectRequested()
    signal openProjectRequested()
    signal settingsRequested()
    signal mediaToolsRequested()
    signal exportVideoRequested(string projectFilePath)

    property string searchQuery: ""
    property string sortMode: "recent"
    property string selectedProjectId: ""
    property string menuProjectId: ""
    property string menuProjectName: ""
    property string menuProjectPath: ""
    property bool exportBundleMode: true

    readonly property var filteredProjects: {
        const q = searchQuery.trim().toLowerCase()
        const src = appController.recentProjects || []
        const arr = []
        for (let i = 0; i < src.length; ++i) {
            const p = src[i]
            if (q.length === 0 || (p.name || "").toLowerCase().indexOf(q) >= 0) {
                arr.push(p)
            }
        }
        if (sortMode === "name") {
            arr.sort((a, b) => (a.name || "").localeCompare(b.name || ""))
        } else {
            arr.sort((a, b) => (b.updatedAt || "").localeCompare(a.updatedAt || ""))
        }
        return arr
    }

    color: Theme.bgCanvas

    FolderDialog {
        id: defaultDirDialog
        title: "Choose Default Projects Folder"
        onAccepted: appController.setDefaultProjectsRoot(selectedFolder)
    }

    FolderDialog {
        id: exportDirDialog
        title: "Choose Export Destination"
        onAccepted: {
            appController.exportHubProject(root.menuProjectId, selectedFolder, root.exportBundleMode)
            exportPopup.close()
        }
    }

    Popup {
        id: exportPopup
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: 390
        modal: true
        padding: Theme.spaceLg
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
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

        Overlay.modal: Rectangle { color: "#80000000" }
        background: Rectangle {
            color: Theme.bgPopover
            radius: Theme.radiusMd
            border.width: 1
            border.color: Theme.borderStrong
        }

        contentItem: ColumnLayout {
            spacing: Theme.spaceMd

            Text {
                text: "EXPORT PROJECT"
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontSizeXs
                font.weight: Font.DemiBold
                font.letterSpacing: 0.6
                color: Theme.accentText
            }

            Text {
                Layout.fillWidth: true
                elide: Text.ElideMiddle
                text: root.menuProjectName
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontSizeSm
                font.weight: Font.Medium
                color: Theme.textPrimary
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 46
                    radius: Theme.radiusSm
                    color: !root.exportBundleMode ? Theme.accentSoft : Theme.bgRecessed
                    border.width: 1
                    border.color: !root.exportBundleMode ? Theme.accent : Theme.borderSubtle
                    Behavior on color { ColorAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }
                    Behavior on border.color { ColorAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }

                    Column {
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.margins: 10
                        spacing: 1
                        Text { text: "Project file only (.cernia)"; font.pixelSize: Theme.fontSizeXs; font.weight: Font.DemiBold; color: Theme.textPrimary }
                        Text { text: "Exports JSON project file and poster image"; font.pixelSize: 10; color: Theme.textMuted }
                    }
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: root.exportBundleMode = false }
                }

                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 46
                    radius: Theme.radiusSm
                    color: root.exportBundleMode ? Theme.accentSoft : Theme.bgRecessed
                    border.width: 1
                    border.color: root.exportBundleMode ? Theme.accent : Theme.borderSubtle
                    Behavior on color { ColorAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }
                    Behavior on border.color { ColorAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }

                    Column {
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.margins: 10
                        spacing: 1
                        Text { text: "Portable bundle (.cernia + Media + Fonts)"; font.pixelSize: Theme.fontSizeXs; font.weight: Font.DemiBold; color: Theme.textPrimary }
                        Text { text: "Copies media and custom fonts with relative paths"; font.pixelSize: 10; color: Theme.textMuted }
                    }
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: root.exportBundleMode = true }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                AppButton { text: "Cancel"; variant: "secondary"; onClicked: exportPopup.close() }
                AppButton {
                    text: "Choose Folder..."
                    variant: "primary"
                    onClicked: exportDirDialog.open()
                }
            }
        }
    }

    Popup {
        id: renamePopup
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: 360
        modal: true
        padding: Theme.spaceLg
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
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

        Overlay.modal: Rectangle { color: "#80000000" }
        background: Rectangle {
            color: Theme.bgPopover
            radius: Theme.radiusMd
            border.width: 1
            border.color: Theme.borderStrong
        }

        contentItem: ColumnLayout {
            spacing: Theme.spaceMd

            Text {
                text: "RENAME PROJECT"
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontSizeXs
                font.weight: Font.DemiBold
                font.letterSpacing: 0.6
                color: Theme.accentText
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 30
                radius: Theme.radiusXs
                color: Theme.bgRecessed
                border.width: 1
                border.color: renameInput.activeFocus ? Theme.accent : Theme.borderSubtle

                TextInput {
                    id: renameInput
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    anchors.rightMargin: 8
                    verticalAlignment: Text.AlignVCenter
                    color: Theme.textPrimary
                    selectionColor: Theme.accentSoft
                    selectedTextColor: Theme.textPrimary
                    font.family: Theme.fontSans
                    font.pixelSize: Theme.fontSizeSm
                    selectByMouse: true
                    onAccepted: {
                        if (text.trim().length > 0) {
                            appController.renameHubProject(root.menuProjectId, text.trim())
                            renamePopup.close()
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                AppButton { text: "Cancel"; variant: "secondary"; onClicked: renamePopup.close() }
                AppButton {
                    text: "Rename"
                    variant: "primary"
                    enabled: renameInput.text.trim().length > 0
                    onClicked: {
                        appController.renameHubProject(root.menuProjectId, renameInput.text.trim())
                        renamePopup.close()
                    }
                }
            }
        }
    }

    Popup {
        id: deletePopup
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: 400
        modal: true
        padding: Theme.spaceLg
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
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

        Overlay.modal: Rectangle { color: "#80000000" }
        background: Rectangle {
            color: Theme.bgPopover
            radius: Theme.radiusMd
            border.width: 1
            border.color: Theme.dangerBorder
        }

        contentItem: ColumnLayout {
            spacing: Theme.spaceMd

            Text {
                text: "REMOVE OR DELETE PROJECT"
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontSizeXs
                font.weight: Font.DemiBold
                font.letterSpacing: 0.6
                color: Theme.dangerText
            }

            Text {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: "Choose what to do with \"" + root.menuProjectName + "\". Source video files are never deleted."
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontSizeSm
                color: Theme.textSecondary
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Item { Layout.fillWidth: true }
                AppButton { text: "Cancel"; variant: "secondary"; onClicked: deletePopup.close() }
                AppButton {
                    text: "Remove from Hub"
                    variant: "secondary"
                    onClicked: {
                        appController.deleteHubProject(root.menuProjectId, false)
                        deletePopup.close()
                    }
                }
                AppButton {
                    text: "Delete Files"
                    variant: "secondary"
                    activeTone: "danger"
                    onClicked: {
                        appController.deleteHubProject(root.menuProjectId, true)
                        deletePopup.close()
                    }
                }
            }
        }
    }

    Menu {
        id: cardMenu
        padding: 4
        background: Rectangle {
            implicitWidth: 176
            color: Theme.bgPopover
            radius: Theme.radiusSm
            border.width: 1
            border.color: Theme.borderStrong
        }

        MenuItem {
            text: "Rename"
            onTriggered: {
                renameInput.text = root.menuProjectName
                renamePopup.open()
                renameInput.forceActiveFocus()
                renameInput.selectAll()
            }
            contentItem: Text {
                text: parent.text
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontSizeXs
                color: parent.highlighted ? Theme.textPrimary : Theme.textSecondary
                verticalAlignment: Text.AlignVCenter
            }
            background: Rectangle { radius: Theme.radiusXs; color: parent.highlighted ? Theme.bgSurfaceHover : "transparent" }
        }

        MenuItem {
            text: "Duplicate"
            onTriggered: appController.duplicateHubProject(root.menuProjectId)
            contentItem: Text {
                text: parent.text
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontSizeXs
                color: parent.highlighted ? Theme.textPrimary : Theme.textSecondary
                verticalAlignment: Text.AlignVCenter
            }
            background: Rectangle { radius: Theme.radiusXs; color: parent.highlighted ? Theme.bgSurfaceHover : "transparent" }
        }

        MenuItem {
            text: "Export Project..."
            onTriggered: {
                root.exportBundleMode = true
                exportPopup.open()
            }
            contentItem: Text {
                text: parent.text
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontSizeXs
                color: parent.highlighted ? Theme.textPrimary : Theme.textSecondary
                verticalAlignment: Text.AlignVCenter
            }
            background: Rectangle { radius: Theme.radiusXs; color: parent.highlighted ? Theme.bgSurfaceHover : "transparent" }
        }

        MenuItem {
            text: "Export Video..."
            enabled: root.menuProjectPath !== ""
            onTriggered: root.exportVideoRequested(root.menuProjectPath)
            contentItem: Text {
                text: parent.text
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontSizeXs
                color: parent.highlighted ? Theme.textPrimary : Theme.textSecondary
                verticalAlignment: Text.AlignVCenter
            }
            background: Rectangle { radius: Theme.radiusXs; color: parent.highlighted ? Theme.bgSurfaceHover : "transparent" }
        }

        MenuItem {
            text: "Open Folder"
            onTriggered: appController.openProjectFolder(root.menuProjectId)
            contentItem: Text {
                text: parent.text
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontSizeXs
                color: parent.highlighted ? Theme.textPrimary : Theme.textSecondary
                verticalAlignment: Text.AlignVCenter
            }
            background: Rectangle { radius: Theme.radiusXs; color: parent.highlighted ? Theme.bgSurfaceHover : "transparent" }
        }

        MenuSeparator { contentItem: Rectangle { implicitHeight: 1; color: Theme.borderSubtle } }

        MenuItem {
            text: "Delete"
            onTriggered: deletePopup.open()
            contentItem: Text {
                text: parent.text
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontSizeXs
                color: Theme.dangerText
                verticalAlignment: Text.AlignVCenter
            }
            background: Rectangle { radius: Theme.radiusXs; color: parent.highlighted ? Theme.dangerSoft : "transparent" }
        }
    }

    Item {
        id: hubWallpaperLayer
        anchors.fill: parent
        visible: appController.hubWallpaperPath.length > 0
        clip: true

        Image {
            id: hubWpImg
            anchors.fill: parent
            source: appController.hubWallpaperPath.length > 0 ? ("file:///" + appController.hubWallpaperPath.replace(/\\/g, "/")) : ""
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            cache: true
            visible: false
        }

        MultiEffect {
            anchors.fill: hubWpImg
            source: hubWpImg
            blurEnabled: appController.wallpaperBlur > 0.5
            blur: Math.min(1.0, appController.wallpaperBlur / 32.0)
            blurMax: 32
            opacity: appController.wallpaperOpacity
        }

        Rectangle {
            anchors.fill: parent
            color: Theme.bgCanvas
            opacity: appController.wallpaperDim
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 54
            color: Theme.bgTopBar

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: Theme.spaceLg
                anchors.rightMargin: Theme.spaceLg
                spacing: Theme.spaceSm

                Rectangle {
                    Layout.preferredWidth: 28
                    Layout.preferredHeight: 28
                    radius: Theme.radiusSm
                    color: Theme.bgRecessed
                    border.width: 1
                    border.color: Theme.borderStrong

                    Image {
                        id: hubLogoImg
                        anchors.centerIn: parent
                        width: 17
                        height: 17
                        source: "qrc:/qt/qml/Cernia/resources/icons/cernia_logo.svg"
                        sourceSize.width: 34
                        sourceSize.height: 34
                        fillMode: Image.PreserveAspectFit
                        visible: false
                    }
                    MultiEffect {
                        anchors.fill: hubLogoImg
                        source: hubLogoImg
                        colorization: 1.0
                        colorizationColor: Theme.textPrimary
                    }
                }

                Text {
                    text: "Cernia"
                    font.family: Theme.fontDisplay
                    font.pixelSize: 17
                    font.weight: Font.Bold
                    color: Theme.textPrimary
                }

                AppButton {
                    visible: appController.updateAvailable
                    implicitHeight: 24
                    text: "Update " + appController.latestReleaseTag
                    variant: "secondary"
                    activeTone: "ok"
                    tooltipText: "Open GitHub Releases page to download " + appController.latestReleaseTag
                    onClicked: appController.openLatestReleasePage()
                }

                Item { Layout.fillWidth: true }

                Rectangle {
                    Layout.preferredWidth: 210
                    Layout.preferredHeight: 30
                    radius: Theme.radiusSm
                    color: Theme.bgRecessed
                    border.width: 1
                    border.color: searchInput.activeFocus ? Theme.accent : Theme.borderSubtle

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 8
                        anchors.rightMargin: 8
                        spacing: 6

                        Image {
                            width: 13
                            height: 13
                            source: "qrc:/qt/qml/Cernia/resources/icons/ic_search.svg"
                            sourceSize.width: 26
                            sourceSize.height: 26
                            opacity: 0.6
                        }

                        TextInput {
                            id: searchInput
                            Layout.fillWidth: true
                            color: Theme.textPrimary
                            selectionColor: Theme.accentSoft
                            selectedTextColor: Theme.textPrimary
                            font.family: Theme.fontSans
                            font.pixelSize: Theme.fontSizeXs
                            selectByMouse: true
                            onTextChanged: root.searchQuery = text

                            Text {
                                visible: searchInput.text.length === 0
                                anchors.verticalCenter: parent.verticalCenter
                                text: "Search projects..."
                                font.family: Theme.fontSans
                                font.pixelSize: Theme.fontSizeXs
                                color: Theme.textDisabled
                            }
                        }
                    }
                }

                AppButton {
                    implicitHeight: 30
                    text: root.sortMode === "recent" ? "Recent" : "Name"
                    variant: "secondary"
                    tooltipText: "Toggle sort order"
                    onClicked: root.sortMode = (root.sortMode === "recent" ? "name" : "recent")
                }

                AppButton {
                    implicitHeight: 30
                    leftPadding: 10
                    rightPadding: 10
                    text: "Tools"
                    variant: "secondary"
                    tooltipText: "Compress, Convert & Download Media"
                    onClicked: root.mediaToolsRequested()
                }

                AppButton {
                    implicitWidth: 30
                    implicitHeight: 30
                    iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_settings.svg"
                    iconSize: 14
                    variant: "ghost"
                    tooltipText: "Preferences & Updates"
                    onClicked: root.settingsRequested()
                }

                AppButton {
                    implicitHeight: 30
                    iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_folder_open.svg"
                    iconSize: 13
                    text: "Open Project..."
                    variant: "secondary"
                    tooltipText: "Open .cernia file (Ctrl+Shift+O)"
                    onClicked: root.openProjectRequested()
                }

                AppButton {
                    implicitHeight: 30
                    iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_plus.svg"
                    iconSize: 13
                    text: "New Project"
                    variant: "primary"
                    tooltipText: "Create a new project"
                    onClicked: root.newProjectRequested()
                }
            }

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 1
                color: Theme.borderSubtle
            }
        }

        Rectangle {
            visible: appController.exportStatusText.length > 0
            Layout.fillWidth: true
            Layout.margins: Theme.spaceLg
            Layout.bottomMargin: 0
            implicitHeight: expTxt.implicitHeight + Theme.spaceSm * 2
            radius: Theme.radiusSm
            color: appController.isExporting ? Theme.accentSoft : Theme.okSoft
            border.width: 1
            border.color: appController.isExporting ? Theme.accentBorder : Theme.okBorder

            Text {
                id: expTxt
                anchors.fill: parent
                anchors.margins: Theme.spaceSm
                text: appController.exportStatusText
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontSizeXs
                color: appController.isExporting ? Theme.accentText : Theme.okText
            }
        }

        Rectangle {
            visible: appController.projectErrorText.length > 0
            Layout.fillWidth: true
            Layout.margins: Theme.spaceLg
            Layout.bottomMargin: 0
            implicitHeight: hubErr.implicitHeight + Theme.spaceSm * 2
            radius: Theme.radiusSm
            color: Theme.dangerSoft
            border.width: 1
            border.color: Theme.dangerBorder

            Text {
                id: hubErr
                anchors.fill: parent
                anchors.margins: Theme.spaceSm
                text: appController.projectErrorText
                wrapMode: Text.WordWrap
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontSizeXs
                color: Theme.dangerText
            }
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.margins: Theme.spaceLg

            Column {
                visible: root.filteredProjects.length === 0
                anchors.centerIn: parent
                spacing: Theme.spaceMd

                Image {
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: 44
                    height: 44
                    opacity: 0.35
                    source: "qrc:/qt/qml/Cernia/resources/icons/cernia_logo.svg"
                    sourceSize.width: 88
                    sourceSize.height: 88
                    fillMode: Image.PreserveAspectFit
                }

                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: root.searchQuery.trim().length > 0 ? "No matching projects" : "No projects yet"
                    font.family: Theme.fontDisplay
                    font.pixelSize: Theme.fontSizeTitle
                    font.weight: Font.Medium
                    color: Theme.textSecondary
                }

                AppButton {
                    visible: root.searchQuery.trim().length === 0
                    anchors.horizontalCenter: parent.horizontalCenter
                    implicitHeight: 32
                    iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_plus.svg"
                    iconSize: 13
                    text: "New Project"
                    variant: "primary"
                    onClicked: root.newProjectRequested()
                }
            }

            GridView {
                id: projectGrid
                visible: root.filteredProjects.length > 0
                anchors.fill: parent
                clip: true
                model: root.filteredProjects

                readonly property int columns: Math.max(2, Math.floor((width + 12) / 248))
                cellWidth: Math.floor(width / columns)
                cellHeight: Math.round((cellWidth - 14) * 9 / 16) + 68

                ScrollBar.vertical: ScrollBar {
                    policy: ScrollBar.AsNeeded
                    width: 7
                    contentItem: Rectangle {
                        radius: 3.5
                        color: parent.pressed || parent.hovered ? Theme.scrollThumbHover : Theme.scrollThumb
                    }
                    background: Item {}
                }

                delegate: Item {
                    id: cardWrap
                    required property var modelData
                    width: projectGrid.cellWidth
                    height: projectGrid.cellHeight

                    readonly property bool selected: root.selectedProjectId === modelData.id

                    Rectangle {
                        anchors.fill: parent
                        anchors.rightMargin: 12
                        anchors.bottomMargin: 12
                        radius: Theme.radiusMd
                        color: cardMouse.containsMouse ? Theme.bgSurfaceHover : Theme.bgSurface
                        border.width: 1
                        border.color: cardWrap.selected || cardMouse.containsMouse ? Theme.accentBorder : Theme.borderSubtle
                        clip: true
                        scale: cardMouse.containsMouse ? 1.012 : 1.0

                        Behavior on scale { NumberAnimation { duration: Theme.animNormal; easing.type: Theme.animEase } }
                        Behavior on color { ColorAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }
                        Behavior on border.color { ColorAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }

                        MouseArea {
                            id: cardMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.selectedProjectId = cardWrap.modelData.id
                            onDoubleClicked: appController.openProjectFile(cardWrap.modelData.projectFilePath)
                        }

                        ColumnLayout {
                            anchors.fill: parent
                            spacing: 0

                            Rectangle {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                color: Theme.bgStageFrame
                                clip: true

                                Image {
                                    anchors.fill: parent
                                    visible: (cardWrap.modelData.posterUrl || "").length > 0
                                    source: cardWrap.modelData.posterUrl || ""
                                    fillMode: Image.PreserveAspectCrop
                                    asynchronous: true
                                    cache: false
                                }

                                Image {
                                    anchors.centerIn: parent
                                    visible: (cardWrap.modelData.posterUrl || "").length === 0
                                    width: 30
                                    height: 30
                                    opacity: 0.28
                                    source: "qrc:/qt/qml/Cernia/resources/icons/cernia_logo.svg"
                                    sourceSize.width: 60
                                    sourceSize.height: 60
                                    fillMode: Image.PreserveAspectFit
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 54
                                Layout.leftMargin: 10
                                Layout.rightMargin: 6
                                spacing: 4

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 2

                                    Text {
                                        Layout.fillWidth: true
                                        text: cardWrap.modelData.name
                                        elide: Text.ElideMiddle
                                        font.family: Theme.fontSans
                                        font.pixelSize: Theme.fontSizeSm
                                        font.weight: Font.DemiBold
                                        color: Theme.textPrimary
                                    }

                                    Text {
                                        Layout.fillWidth: true
                                        text: cardWrap.modelData.summaryText
                                        elide: Text.ElideRight
                                        font.family: Theme.fontMono
                                        font.pixelSize: 10
                                        color: Theme.textMuted
                                    }

                                    Text {
                                        Layout.fillWidth: true
                                        text: cardWrap.modelData.updatedText
                                        elide: Text.ElideRight
                                        font.family: Theme.fontMono
                                        font.pixelSize: 9
                                        color: Theme.textDisabled
                                    }
                                }

                                AppButton {
                                    Layout.preferredWidth: 26
                                    Layout.preferredHeight: 26
                                    Layout.alignment: Qt.AlignVCenter
                                    iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_more.svg"
                                    iconSize: 14
                                    variant: "ghost"
                                    tooltipText: "Project actions"
                                    onClicked: {
                                        root.menuProjectId = cardWrap.modelData.id
                                        root.menuProjectName = cardWrap.modelData.name
                                        root.menuProjectPath = cardWrap.modelData.projectFilePath
                                        cardMenu.popup(this, -148, height)
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
