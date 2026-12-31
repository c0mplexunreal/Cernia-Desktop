import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../theme"

Item {
    id: root
    required property var dragHost
    required property var dragProxyItem
    signal importRequested()
    signal relinkRequested(int binIndex)

    property string searchQuery: ""
    property string typeFilter: "all"
    property string activeFolderId: "__all__"
    property string sortKey: "added"
    property bool sortAsc: true
    property bool gridView: false
    property int gridThumbSize: 92
    property int contextTargetBinIndex: -1
    property string folderDialogMode: "create"
    property string folderDialogTargetId: ""

    readonly property var displayItems: {
        const items = appController.mediaBinItems || []
        const q = root.searchQuery.trim().toLowerCase()
        const out = []
        for (let i = 0; i < items.length; ++i) {
            const it = items[i]
            const fId = it.folderId || ""
            if (root.activeFolderId === "__unfiled__") {
                if (fId.length > 0) continue
            } else if (root.activeFolderId !== "__all__") {
                if (fId !== root.activeFolderId) continue
            }
            if (root.typeFilter !== "all" && (it.mediaType || "") !== root.typeFilter) continue
            if (q.length > 0 && (it.fileName || "").toLowerCase().indexOf(q) < 0) continue
            out.push(it)
        }
        const mult = root.sortAsc ? 1 : -1
        out.sort(function(a, b) {
            let cmp = 0
            if (root.sortKey === "name") {
                cmp = (a.fileName || "").localeCompare(b.fileName || "")
            } else if (root.sortKey === "duration") {
                cmp = (a.durationMs || 0) - (b.durationMs || 0)
            } else if (root.sortKey === "size") {
                cmp = (a.fileSizeBytes || 0) - (b.fileSizeBytes || 0)
            } else if (root.sortKey === "type") {
                cmp = (a.mediaType || "").localeCompare(b.mediaType || "")
                if (cmp === 0) cmp = (a.fileName || "").localeCompare(b.fileName || "")
            } else {
                cmp = (a.addedOrder || 0) - (b.addedOrder || 0)
            }
            return cmp * mult
        })
        return out
    }

    function openFolderDialog(mode, folderId, initialName) {
        root.folderDialogMode = mode
        root.folderDialogTargetId = folderId || ""
        folderNameInput.text = initialName || ""
        folderDialog.open()
        folderNameInput.forceActiveFocus()
        folderNameInput.selectAll()
    }

    function startDragFromItem(area, modelData, mouseX, mouseY) {
        if (!root.dragHost || !root.dragProxyItem) return
        if (!modelData.hasVideo && !modelData.hasAudio) return
        const pt = area.mapToItem(root.dragHost, mouseX, mouseY)
        const paths = []
        const sel = appController.selectedBinIndices
        const items = appController.mediaBinItems
        if (sel.indexOf(modelData.binIndex) >= 0 && sel.length > 1) {
            for (let i = 0; i < sel.length; ++i) {
                const idx = sel[i]
                if (idx >= 0 && idx < items.length && !items[idx].missing && (items[idx].hasVideo || items[idx].hasAudio)) {
                    paths.push(items[idx].filePath)
                }
            }
        }
        if (paths.length === 0) paths.push(modelData.filePath)
        root.dragProxyItem.mediaPath = paths[0]
        root.dragProxyItem.mediaPaths = paths
        root.dragProxyItem.mediaName = paths.length > 1
            ? (modelData.fileName + " (+" + (paths.length - 1) + ")")
            : modelData.fileName
        root.dragProxyItem.mediaIsAudioOnly = paths.length === 1 && !modelData.hasVideo && modelData.hasAudio
        root.dragProxyItem.x = pt.x - root.dragProxyItem.width * 0.5
        root.dragProxyItem.y = pt.y - root.dragProxyItem.height * 0.5
        root.dragProxyItem.Drag.active = true
    }

    function moveDragTo(area, mouseX, mouseY) {
        if (!root.dragHost || !root.dragProxyItem) return
        const pt = area.mapToItem(root.dragHost, mouseX, mouseY)
        root.dragProxyItem.x = pt.x - root.dragProxyItem.width * 0.5
        root.dragProxyItem.y = pt.y - root.dragProxyItem.height * 0.5
    }

    function openItemMenu(binIdx) {
        root.contextTargetBinIndex = binIdx
        itemContextMenu.popup()
    }

    Connections {
        target: appController
        function onMediaFoldersChanged() {
            if (root.activeFolderId === "__all__" || root.activeFolderId === "__unfiled__") return
            const list = appController.mediaFolders || []
            for (let i = 0; i < list.length; ++i) {
                if (list[i].id === root.activeFolderId) return
            }
            root.activeFolderId = "__all__"
        }
    }

    clip: true

    TapHandler {
        onPressedChanged: {
            if (pressed) appController.setActivePane("mediaBin")
        }
    }

    DropArea {
        id: binExternalDrop
        anchors.fill: parent
        onEntered: (drag) => {
            if (drag.hasUrls) drag.accept(Qt.CopyAction)
            else drag.accepted = false
        }
        onDropped: (drop) => {
            if (drop.hasUrls && drop.urls.length > 0) {
                for (let i = 0; i < drop.urls.length; ++i) {
                    appController.openFileUrl(drop.urls[i])
                }
                drop.acceptProposedAction()
            }
        }
    }

    Popup {
        id: folderDialog
        parent: Overlay.overlay
        modal: true
        focus: true
        x: parent ? Math.round((parent.width - width) * 0.5) : 0
        y: parent ? Math.round((parent.height - height) * 0.5) : 0
        width: 280
        padding: 12
        background: Rectangle {
            color: Theme.bgPopover
            radius: Theme.radiusMd
            border.width: 1
            border.color: Theme.borderStrong
        }
        ColumnLayout {
            anchors.fill: parent
            spacing: 8
            Text {
                text: root.folderDialogMode === "rename" ? "Rename Folder" : "New Folder"
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontSizeSm
                font.weight: Font.DemiBold
                color: Theme.textPrimary
            }
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 30
                radius: Theme.radiusXs
                color: Theme.bgRecessed
                border.width: 1
                border.color: folderNameInput.activeFocus ? Theme.accent : Theme.borderSubtle
                TextInput {
                    id: folderNameInput
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    anchors.rightMargin: 8
                    verticalAlignment: Text.AlignVCenter
                    color: Theme.textPrimary
                    font.family: Theme.fontSans
                    font.pixelSize: Theme.fontSizeSm
                    onAccepted: folderConfirmBtn.clicked()
                }
            }
            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                AppButton {
                    text: "Cancel"
                    variant: "ghost"
                    onClicked: folderDialog.close()
                }
                AppButton {
                    id: folderConfirmBtn
                    text: root.folderDialogMode === "rename" ? "Rename" : "Create"
                    variant: "primary"
                    onClicked: {
                        const nm = folderNameInput.text.trim()
                        if (nm.length === 0) return
                        if (root.folderDialogMode === "rename") {
                            appController.renameMediaFolder(root.folderDialogTargetId, nm)
                        } else {
                            const newId = appController.createMediaFolder(nm)
                            if (newId.length > 0) root.activeFolderId = newId
                        }
                        folderDialog.close()
                    }
                }
            }
        }
    }

    Menu {
        id: folderContextMenu
        property string targetId: ""
        property string targetName: ""
        padding: 4
        background: Rectangle {
            implicitWidth: 160
            color: Theme.bgPopover
            radius: Theme.radiusSm
            border.width: 1
            border.color: Theme.borderStrong
        }
        MenuItem {
            text: "Rename Folder"
            onTriggered: root.openFolderDialog("rename", folderContextMenu.targetId, folderContextMenu.targetName)
        }
        MenuItem {
            text: "Delete Folder"
            onTriggered: appController.deleteMediaFolder(folderContextMenu.targetId)
        }
    }

    Menu {
        id: itemContextMenu
        padding: 4
        background: Rectangle {
            implicitWidth: 184
            color: Theme.bgPopover
            radius: Theme.radiusSm
            border.width: 1
            border.color: Theme.borderStrong
        }
        delegate: MenuItem {
            id: menuItem
            implicitHeight: visible ? 28 : 0
            height: visible ? 28 : 0
            font.family: Theme.fontSans
            font.pixelSize: Theme.fontSizeXs
            contentItem: Text {
                text: menuItem.text
                font: menuItem.font
                color: menuItem.highlighted ? Theme.textPrimary : Theme.textSecondary
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
            }
            background: Rectangle {
                radius: Theme.radiusXs
                color: menuItem.highlighted ? Theme.bgSurfaceHover : "transparent"
            }
        }
        MenuItem {
            text: "Add to Timeline"
            onTriggered: appController.addBinItemToTimeline(root.contextTargetBinIndex)
        }
        Menu {
            id: moveFolderMenu
            title: "Move to Folder"
            padding: 4
            background: Rectangle {
                implicitWidth: 160
                color: Theme.bgPopover
                radius: Theme.radiusSm
                border.width: 1
                border.color: Theme.borderStrong
            }
            MenuItem {
                text: "Unfiled (Root)"
                onTriggered: {
                    const targets = (appController.selectedBinIndices.indexOf(root.contextTargetBinIndex) >= 0 && appController.selectedBinCount > 1)
                        ? appController.selectedBinIndices
                        : [root.contextTargetBinIndex]
                    appController.moveBinItemsToFolder(targets, "")
                }
            }
            Instantiator {
                model: appController.mediaFolders
                delegate: MenuItem {
                    required property var modelData
                    text: modelData.name
                    onTriggered: {
                        const targets = (appController.selectedBinIndices.indexOf(root.contextTargetBinIndex) >= 0 && appController.selectedBinCount > 1)
                            ? appController.selectedBinIndices
                            : [root.contextTargetBinIndex]
                        appController.moveBinItemsToFolder(targets, modelData.id)
                    }
                }
                onObjectAdded: (idx, obj) => moveFolderMenu.insertItem(idx + 1, obj)
                onObjectRemoved: (idx, obj) => moveFolderMenu.removeItem(obj)
            }
        }
        MenuItem {
            text: "Remove from Bin"
            onTriggered: appController.removeBinItem(root.contextTargetBinIndex)
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.spaceSm
        spacing: 6

        RowLayout {
            Layout.fillWidth: true
            spacing: 4
            Text {
                Layout.fillWidth: true
                text: appController.mediaBinItems.length > 0
                    ? (appController.selectedBinCount > 1
                        ? (appController.selectedBinCount + " / " + appController.mediaBinItems.length + " selected")
                        : (root.displayItems.length + " / " + appController.mediaBinItems.length + (appController.mediaBinItems.length === 1 ? " item" : " items")))
                    : "MEDIA BIN"
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontSizeXs
                font.weight: Font.DemiBold
                font.letterSpacing: 0.4
                color: appController.selectedBinCount > 1 ? Theme.accentText : Theme.textMuted
                elide: Text.ElideRight
            }

            AppButton {
                visible: appController.selectedBinCount > 1
                implicitHeight: 24
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_plus.svg"
                iconSize: 11
                text: "Add"
                variant: "secondary"
                tooltipText: "Add selected files to Timeline"
                onClicked: appController.addSelectedBinItemsToTimeline()
            }

            AppButton {
                visible: appController.selectedBinCount > 1
                implicitWidth: 24
                implicitHeight: 24
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_trash.svg"
                iconSize: 12
                variant: "ghost"
                tooltipText: "Remove selected files (Del)"
                onClicked: appController.removeSelectedBinItems()
            }

            AppButton {
                implicitHeight: 24
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_import.svg"
                iconSize: 12
                text: "Import"
                variant: "secondary"
                tooltipText: "Import video, image or audio files (multi-select supported)"
                onClicked: root.importRequested()
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 4

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 26
                radius: Theme.radiusXs
                color: Theme.bgRecessed
                border.width: 1
                border.color: searchInput.activeFocus ? Theme.accent : Theme.borderSubtle

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 6
                    anchors.rightMargin: 4
                    spacing: 5

                    Image {
                        Layout.preferredWidth: 11
                        Layout.preferredHeight: 11
                        source: "qrc:/qt/qml/Cernia/resources/icons/ic_search.svg"
                        sourceSize.width: 22
                        sourceSize.height: 22
                        opacity: 0.6
                    }

                    TextInput {
                        id: searchInput
                        Layout.fillWidth: true
                        color: Theme.textPrimary
                        font.family: Theme.fontSans
                        font.pixelSize: Theme.fontSizeXs
                        clip: true
                        onTextChanged: root.searchQuery = text

                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: "Search media..."
                            color: Theme.textMuted
                            font: searchInput.font
                            visible: searchInput.text.length === 0
                        }
                    }

                    AppButton {
                        visible: searchInput.text.length > 0
                        implicitWidth: 16
                        implicitHeight: 16
                        iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_close.svg"
                        iconSize: 9
                        variant: "ghost"
                        onClicked: {
                            searchInput.text = ""
                            root.searchQuery = ""
                        }
                    }
                }
            }

            AppButton {
                implicitWidth: 26
                implicitHeight: 26
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_list.svg"
                iconSize: 13
                variant: "ghost"
                activeTone: !root.gridView ? "accent" : ""
                tooltipText: "List View"
                onClicked: root.gridView = false
            }

            AppButton {
                implicitWidth: 26
                implicitHeight: 26
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_grid.svg"
                iconSize: 13
                variant: "ghost"
                activeTone: root.gridView ? "accent" : ""
                tooltipText: "Grid View"
                onClicked: root.gridView = true
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 4

            Repeater {
                model: [
                    { id: "all", label: "All" },
                    { id: "video", label: "Video" },
                    { id: "audio", label: "Audio" },
                    { id: "image", label: "Image" }
                ]

                Rectangle {
                    id: typeChip
                    required property var modelData
                    readonly property bool active: root.typeFilter === modelData.id
                    implicitHeight: 22
                    implicitWidth: typeLbl.implicitWidth + 12
                    radius: Theme.radiusXs
                    color: active ? Theme.accentSoft : Theme.bgRecessed
                    border.width: 1
                    border.color: active ? Theme.accentBorder : Theme.borderSubtle

                    Text {
                        id: typeLbl
                        anchors.centerIn: parent
                        text: typeChip.modelData.label
                        font.family: Theme.fontSans
                        font.pixelSize: 10
                        font.weight: typeChip.active ? Font.DemiBold : Font.Medium
                        color: typeChip.active ? Theme.accentText : Theme.textMuted
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.typeFilter = typeChip.modelData.id
                    }
                }
            }

            Item { Layout.fillWidth: true }

            ComboBox {
                id: sortCombo
                Layout.preferredWidth: 78
                implicitHeight: 22
                model: [
                    { label: "Added", key: "added" },
                    { label: "Name", key: "name" },
                    { label: "Duration", key: "duration" },
                    { label: "Size", key: "size" },
                    { label: "Type", key: "type" }
                ]
                textRole: "label"
                currentIndex: 0
                onActivated: (idx) => root.sortKey = model[idx].key

                background: Rectangle {
                    color: Theme.bgRecessed
                    radius: Theme.radiusXs
                    border.width: 1
                    border.color: sortCombo.popup.visible ? Theme.accent : Theme.borderSubtle
                }
                contentItem: Text {
                    leftPadding: 6
                    rightPadding: 14
                    text: sortCombo.displayText
                    color: Theme.textSecondary
                    font.family: Theme.fontSans
                    font.pixelSize: 10
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                }
                indicator: Image {
                    x: sortCombo.width - width - 4
                    y: (sortCombo.height - height) * 0.5
                    width: 10
                    height: 10
                    source: "qrc:/qt/qml/Cernia/resources/icons/ic_chevron_down.svg"
                    sourceSize.width: 20
                    sourceSize.height: 20
                    opacity: 0.7
                }
                popup: Popup {
                    y: sortCombo.height + 2
                    width: 100
                    padding: 4
                    implicitHeight: sortPopupList.implicitHeight + 8
                    contentItem: ListView {
                        id: sortPopupList
                        clip: true
                        implicitHeight: contentHeight
                        model: sortCombo.popup.visible ? sortCombo.delegateModel : null
                    }
                    background: Rectangle {
                        color: Theme.bgPopover
                        radius: Theme.radiusSm
                        border.width: 1
                        border.color: Theme.borderStrong
                    }
                }
                delegate: ItemDelegate {
                    width: 92
                    implicitHeight: 24
                    contentItem: Text {
                        text: modelData.label
                        color: Theme.textPrimary
                        font.family: Theme.fontSans
                        font.pixelSize: 11
                        verticalAlignment: Text.AlignVCenter
                    }
                    background: Rectangle {
                        radius: Theme.radiusXs
                        color: parent.hovered ? Theme.bgSurfaceHover : "transparent"
                    }
                }
            }

            AppButton {
                implicitWidth: 22
                implicitHeight: 22
                leftPadding: 0
                rightPadding: 0
                text: root.sortAsc ? "\u2191" : "\u2193"
                variant: "ghost"
                tooltipText: root.sortAsc ? "Sort Ascending" : "Sort Descending"
                onClicked: root.sortAsc = !root.sortAsc
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 4

            Flickable {
                Layout.fillWidth: true
                Layout.preferredHeight: 24
                contentWidth: folderRow.implicitWidth
                clip: true
                boundsBehavior: Flickable.StopAtBounds

                Row {
                    id: folderRow
                    spacing: 4
                    height: 24

                    Rectangle {
                        height: 22
                        width: allBinLbl.implicitWidth + 14
                        radius: Theme.radiusXs
                        color: root.activeFolderId === "__all__" ? Theme.accentSoft : Theme.bgRecessed
                        border.width: 1
                        border.color: root.activeFolderId === "__all__" ? Theme.accentBorder : Theme.borderSubtle
                        Text {
                            id: allBinLbl
                            anchors.centerIn: parent
                            text: "All Files"
                            font.family: Theme.fontSans
                            font.pixelSize: 10
                            color: root.activeFolderId === "__all__" ? Theme.accentText : Theme.textMuted
                        }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.activeFolderId = "__all__"
                        }
                    }

                    Rectangle {
                        visible: appController.mediaFolders.length > 0
                        height: 22
                        width: unfiledLbl.implicitWidth + 14
                        radius: Theme.radiusXs
                        color: root.activeFolderId === "__unfiled__" ? Theme.accentSoft : Theme.bgRecessed
                        border.width: 1
                        border.color: root.activeFolderId === "__unfiled__" ? Theme.accentBorder : Theme.borderSubtle
                        Text {
                            id: unfiledLbl
                            anchors.centerIn: parent
                            text: "Unfiled"
                            font.family: Theme.fontSans
                            font.pixelSize: 10
                            color: root.activeFolderId === "__unfiled__" ? Theme.accentText : Theme.textMuted
                        }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.activeFolderId = "__unfiled__"
                        }
                    }

                    Repeater {
                        model: appController.mediaFolders

                        Rectangle {
                            required property var modelData
                            readonly property bool active: root.activeFolderId === modelData.id
                            height: 22
                            width: fRow.implicitWidth + 14
                            radius: Theme.radiusXs
                            color: active ? Theme.accentSoft : Theme.bgRecessed
                            border.width: 1
                            border.color: active ? Theme.accentBorder : Theme.borderSubtle

                            Row {
                                id: fRow
                                anchors.centerIn: parent
                                spacing: 4
                                Image {
                                    width: 10
                                    height: 10
                                    anchors.verticalCenter: parent.verticalCenter
                                    source: "qrc:/qt/qml/Cernia/resources/icons/ic_folder.svg"
                                    sourceSize.width: 20
                                    sourceSize.height: 20
                                    opacity: 0.8
                                }
                                Text {
                                    text: modelData.name
                                    font.family: Theme.fontSans
                                    font.pixelSize: 10
                                    color: active ? Theme.accentText : Theme.textSecondary
                                    anchors.verticalCenter: parent.verticalCenter
                                }
                            }

                            MouseArea {
                                anchors.fill: parent
                                acceptedButtons: Qt.LeftButton | Qt.RightButton
                                cursorShape: Qt.PointingHandCursor
                                onClicked: (mouse) => {
                                    if (mouse.button === Qt.RightButton) {
                                        folderContextMenu.targetId = modelData.id
                                        folderContextMenu.targetName = modelData.name
                                        folderContextMenu.popup()
                                    } else {
                                        root.activeFolderId = modelData.id
                                    }
                                }
                            }
                        }
                    }
                }
            }

            AppButton {
                implicitWidth: 24
                implicitHeight: 22
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_folder.svg"
                iconSize: 12
                variant: "secondary"
                tooltipText: "Create virtual folder/bin"
                onClicked: root.openFolderDialog("create", "", "")
            }
        }

        RowLayout {
            visible: root.gridView
            Layout.fillWidth: true
            spacing: 6
            Text {
                text: "Thumb"
                font.family: Theme.fontSans
                font.pixelSize: 10
                color: Theme.textMuted
            }
            Slider {
                id: thumbSlider
                Layout.fillWidth: true
                from: 56
                to: 144
                stepSize: 4
                value: root.gridThumbSize
                onMoved: root.gridThumbSize = Math.round(value)
                background: Rectangle {
                    x: thumbSlider.leftPadding
                    y: thumbSlider.topPadding + thumbSlider.availableHeight * 0.5 - 2
                    width: thumbSlider.availableWidth
                    height: 4
                    radius: 2
                    color: Theme.sliderTrackBg
                }
                handle: Rectangle {
                    x: thumbSlider.leftPadding + thumbSlider.visualPosition * (thumbSlider.availableWidth - 10)
                    y: thumbSlider.topPadding + thumbSlider.availableHeight * 0.5 - 5
                    width: 10
                    height: 10
                    radius: 5
                    color: Theme.sliderKnobBg
                }
            }
            Text {
                text: root.gridThumbSize + "px"
                font.family: Theme.fontMono
                font.pixelSize: 10
                color: Theme.textMuted
            }
        }

        Rectangle {
            id: binDropzone
            visible: appController.mediaBinItems.length === 0
            Layout.fillWidth: true
            Layout.preferredHeight: Math.max(56, Math.min(112, root.height - 120))
            radius: Theme.radiusLg
            color: binDropMouse.containsMouse || binExternalDrop.containsDrag ? Theme.bgSurfaceHover : Theme.bgRecessed
            border.width: 1
            border.color: binDropMouse.containsMouse || binExternalDrop.containsDrag ? Theme.accent : Theme.borderStrong
            clip: true

            Column {
                anchors.centerIn: parent
                width: parent.width - Theme.spaceLg
                spacing: Theme.spaceXs
                Text {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    text: "Drop video file here"
                    elide: Text.ElideRight
                    font.family: Theme.fontSans
                    font.pixelSize: Theme.fontSizeSm
                    font.weight: Font.Medium
                    color: Theme.textPrimary
                }
                Text {
                    visible: binDropzone.height >= 72
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    text: "or click Import above"
                    elide: Text.ElideRight
                    font.family: Theme.fontSans
                    font.pixelSize: Theme.fontSizeXs
                    color: Theme.textMuted
                }
            }
            MouseArea {
                id: binDropMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: root.importRequested()
            }
        }

        Rectangle {
            visible: appController.errorMessage.length > 0
            Layout.fillWidth: true
            implicitHeight: errText.implicitHeight + Theme.spaceSm * 2
            radius: Theme.radiusMd
            color: Theme.dangerSoft
            border.width: 1
            border.color: Theme.dangerBorder
            Text {
                id: errText
                anchors.fill: parent
                anchors.margins: Theme.spaceSm
                text: appController.errorMessage
                wrapMode: Text.WordWrap
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontSizeXs
                color: Theme.dangerText
            }
        }

        Text {
            visible: appController.mediaBinItems.length > 0 && root.displayItems.length === 0
            Layout.fillWidth: true
            Layout.topMargin: Theme.spaceMd
            horizontalAlignment: Text.AlignHCenter
            text: "No files match the current filter"
            font.family: Theme.fontSans
            font.pixelSize: Theme.fontSizeXs
            color: Theme.textMuted
        }

        ListView {
            id: binList
            visible: !root.gridView && root.displayItems.length > 0
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: 6
            model: root.displayItems

            MouseArea {
                id: binMarqueeArea
                anchors.fill: parent
                z: -1
                property real startX: 0
                property real startY: 0
                property real curX: 0
                property real curY: 0
                property bool isMarquee: false
                property var baseSelection: []

                function updateBinMarquee() {
                    const topY = Math.min(startY, curY) + binList.contentY
                    const botY = Math.max(startY, curY) + binList.contentY
                    const hit = baseSelection.slice()
                    const rowStep = 54 + binList.spacing
                    const arr = root.displayItems
                    for (let i = 0; i < arr.length; ++i) {
                        const y0 = i * rowStep
                        const y1 = y0 + 54
                        if (y1 >= topY && y0 <= botY) {
                            const bIdx = arr[i].binIndex
                            if (hit.indexOf(bIdx) < 0) hit.push(bIdx)
                        }
                    }
                    appController.setSelectedBinIndices(hit)
                }

                onPressed: (mouse) => {
                    appController.setActivePane("mediaBin")
                    startX = mouse.x
                    startY = mouse.y
                    curX = mouse.x
                    curY = mouse.y
                    isMarquee = false
                    const addMod = (mouse.modifiers & (Qt.ControlModifier | Qt.ShiftModifier)) !== 0
                    baseSelection = addMod ? appController.selectedBinIndices.slice() : []
                }
                onPositionChanged: (mouse) => {
                    if (!pressed) return
                    curX = mouse.x
                    curY = mouse.y
                    if (!isMarquee && Math.hypot(curX - startX, curY - startY) >= 5) isMarquee = true
                    if (isMarquee) updateBinMarquee()
                }
                onReleased: {
                    if (!isMarquee && baseSelection.length === 0) appController.setSelectedBinIndices([])
                    isMarquee = false
                }
                onCanceled: isMarquee = false
            }

            Rectangle {
                visible: binMarqueeArea.isMarquee
                x: Math.min(binMarqueeArea.startX, binMarqueeArea.curX)
                y: Math.min(binMarqueeArea.startY, binMarqueeArea.curY)
                width: Math.abs(binMarqueeArea.curX - binMarqueeArea.startX)
                height: Math.abs(binMarqueeArea.curY - binMarqueeArea.startY)
                color: Theme.accentSoft
                border.width: 1
                border.color: Theme.accent
                radius: 2
                z: 50
            }

            ScrollBar.vertical: ScrollBar {
                id: binScrollBar
                policy: ScrollBar.AsNeeded
                width: 6
                contentItem: Rectangle {
                    radius: 3
                    color: parent.pressed || parent.hovered ? Theme.scrollThumbHover : Theme.scrollThumb
                }
                background: Item {}
            }

            delegate: Rectangle {
                id: binCard
                required property var modelData
                readonly property int binIdx: modelData.binIndex
                readonly property bool selected: appController.selectedBinIndices.indexOf(binIdx) >= 0

                width: Math.max(120, binList.width - (binScrollBar.visible ? 10 : 0))
                implicitHeight: 54
                radius: Theme.radiusMd
                color: binCard.modelData.missing
                    ? Theme.warnSoft
                    : (selected ? Theme.bgSurfaceHover : Theme.bgRecessed)
                border.width: 1
                border.color: binCard.modelData.missing
                    ? Theme.warnBorder
                    : (selected ? Theme.accentBorder : Theme.borderSubtle)

                MouseArea {
                    id: cardDragArea
                    anchors.fill: parent
                    hoverEnabled: true
                    preventStealing: true
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    cursorShape: pressed ? Qt.ClosedHandCursor : Qt.PointingHandCursor
                    property point pressPos: Qt.point(0, 0)
                    property bool dragging: false
                    property bool pendingPlainSelect: false

                    onPressed: (mouse) => {
                        if (mouse.button === Qt.RightButton) {
                            if (!binCard.selected) appController.selectBinItem(binCard.binIdx)
                            root.openItemMenu(binCard.binIdx)
                            return
                        }
                        pressPos = Qt.point(mouse.x, mouse.y)
                        dragging = false
                        pendingPlainSelect = false
                        const ctrl = (mouse.modifiers & Qt.ControlModifier) !== 0
                        const shift = (mouse.modifiers & Qt.ShiftModifier) !== 0
                        if (ctrl || shift) {
                            appController.selectBinItemEx(binCard.binIdx, ctrl, shift)
                        } else if (binCard.selected && appController.selectedBinCount > 1) {
                            pendingPlainSelect = true
                        } else {
                            appController.selectBinItem(binCard.binIdx)
                        }
                    }
                    onPositionChanged: (mouse) => {
                        if (!(mouse.buttons & Qt.LeftButton)) return
                        if (!dragging && Math.hypot(mouse.x - pressPos.x, mouse.y - pressPos.y) > 6) {
                            dragging = true
                            pendingPlainSelect = false
                            root.startDragFromItem(cardDragArea, binCard.modelData, mouse.x, mouse.y)
                        }
                        if (dragging) root.moveDragTo(cardDragArea, mouse.x, mouse.y)
                    }
                    onReleased: {
                        if (dragging) {
                            if (root.dragProxyItem) {
                                root.dragProxyItem.Drag.drop()
                                root.dragProxyItem.Drag.active = false
                            }
                            dragging = false
                        } else if (pendingPlainSelect) {
                            appController.selectBinItem(binCard.binIdx)
                        }
                        pendingPlainSelect = false
                    }
                    onCanceled: {
                        if (dragging && root.dragProxyItem) root.dragProxyItem.Drag.active = false
                        dragging = false
                        pendingPlainSelect = false
                    }
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 6
                    anchors.rightMargin: 6
                    spacing: 6

                    Rectangle {
                        Layout.preferredWidth: 56
                        Layout.preferredHeight: 32
                        radius: Theme.radiusXs
                        color: Theme.bgStageFrame
                        border.width: 1
                        border.color: Theme.borderSubtle
                        clip: true

                        Image {
                            anchors.fill: parent
                            visible: !binCard.modelData.missing && binCard.modelData.hasVideo
                            source: binCard.modelData.thumbnailUrl || ""
                            fillMode: Image.PreserveAspectCrop
                            asynchronous: true
                            cache: false
                        }
                        Image {
                            anchors.centerIn: parent
                            visible: !binCard.modelData.missing && !binCard.modelData.hasVideo
                            width: 15
                            height: 15
                            source: "qrc:/qt/qml/Cernia/resources/icons/ic_volume.svg"
                            sourceSize.width: 30
                            sourceSize.height: 30
                            opacity: 0.7
                        }
                        Image {
                            anchors.centerIn: parent
                            visible: !!binCard.modelData.missing
                            width: 16
                            height: 16
                            source: "qrc:/qt/qml/Cernia/resources/icons/ic_alert.svg"
                            sourceSize.width: 32
                            sourceSize.height: 32
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Text {
                            Layout.fillWidth: true
                            text: binCard.modelData.fileName
                            elide: Text.ElideMiddle
                            font.family: Theme.fontSans
                            font.pixelSize: Theme.fontSizeXs
                            font.weight: Font.DemiBold
                            color: binCard.modelData.missing ? Theme.warnText : Theme.textPrimary
                        }
                        Text {
                            Layout.fillWidth: true
                            text: binCard.modelData.missing
                                ? "Missing file"
                                : (binCard.modelData.durationText + " | " + binCard.modelData.fileSizeText)
                            elide: Text.ElideRight
                            font.family: Theme.fontMono
                            font.pixelSize: 10
                            color: binCard.modelData.missing ? Theme.warnText : Theme.textMuted
                        }
                    }

                    AppButton {
                        visible: !!binCard.modelData.missing
                        implicitHeight: 22
                        leftPadding: 6
                        rightPadding: 6
                        text: "Relink"
                        variant: "secondary"
                        activeTone: "warn"
                        onClicked: root.relinkRequested(binCard.binIdx)
                    }

                    AppButton {
                        visible: !binCard.modelData.missing && (binCard.modelData.hasVideo || binCard.modelData.hasAudio)
                        Layout.preferredWidth: 24
                        Layout.preferredHeight: 24
                        iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_plus.svg"
                        iconSize: 12
                        variant: "ghost"
                        tooltipText: "Add to Timeline"
                        onClicked: appController.addBinItemToTimeline(binCard.binIdx)
                    }

                    AppButton {
                        Layout.preferredWidth: 24
                        Layout.preferredHeight: 24
                        iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_close.svg"
                        iconSize: 12
                        variant: "ghost"
                        tooltipText: "Remove from Media Bin (Del)"
                        onClicked: appController.removeBinItem(binCard.binIdx)
                    }
                }
            }
        }

        GridView {
            id: binGrid
            visible: root.gridView && root.displayItems.length > 0
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            readonly property int availW: Math.max(96, width - (gridScroll.visible ? 10 : 0))
            readonly property int cols: Math.max(1, Math.floor(availW / Math.max(64, root.gridThumbSize + 10)))
            cellWidth: Math.floor(availW / cols)
            cellHeight: Math.round(root.gridThumbSize * 0.62) + 34
            model: root.displayItems

            ScrollBar.vertical: ScrollBar {
                id: gridScroll
                policy: ScrollBar.AsNeeded
                width: 6
                contentItem: Rectangle {
                    radius: 3
                    color: parent.pressed || parent.hovered ? Theme.scrollThumbHover : Theme.scrollThumb
                }
                background: Item {}
            }

            delegate: Item {
                id: gridWrap
                required property var modelData
                width: binGrid.cellWidth
                height: binGrid.cellHeight

                Rectangle {
                    id: gridCard
                    readonly property int binIdx: gridWrap.modelData.binIndex
                    readonly property bool selected: appController.selectedBinIndices.indexOf(binIdx) >= 0

                    anchors.fill: parent
                    anchors.margins: 3
                    radius: Theme.radiusSm
                    color: gridWrap.modelData.missing
                        ? Theme.warnSoft
                        : (selected ? Theme.bgSurfaceHover : Theme.bgRecessed)
                    border.width: 1
                    border.color: gridWrap.modelData.missing
                        ? Theme.warnBorder
                        : (selected ? Theme.accentBorder : Theme.borderSubtle)

                    MouseArea {
                        id: gridDragArea
                        anchors.fill: parent
                        hoverEnabled: true
                        preventStealing: true
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        cursorShape: pressed ? Qt.ClosedHandCursor : Qt.PointingHandCursor
                        property point pressPos: Qt.point(0, 0)
                        property bool dragging: false
                        property bool pendingPlainSelect: false

                        onPressed: (mouse) => {
                            if (mouse.button === Qt.RightButton) {
                                if (!gridCard.selected) appController.selectBinItem(gridCard.binIdx)
                                root.openItemMenu(gridCard.binIdx)
                                return
                            }
                            pressPos = Qt.point(mouse.x, mouse.y)
                            dragging = false
                            pendingPlainSelect = false
                            const ctrl = (mouse.modifiers & Qt.ControlModifier) !== 0
                            const shift = (mouse.modifiers & Qt.ShiftModifier) !== 0
                            if (ctrl || shift) appController.selectBinItemEx(gridCard.binIdx, ctrl, shift)
                            else if (gridCard.selected && appController.selectedBinCount > 1) pendingPlainSelect = true
                            else appController.selectBinItem(gridCard.binIdx)
                        }
                        onPositionChanged: (mouse) => {
                            if (!(mouse.buttons & Qt.LeftButton)) return
                            if (!dragging && Math.hypot(mouse.x - pressPos.x, mouse.y - pressPos.y) > 6) {
                                dragging = true
                                pendingPlainSelect = false
                                root.startDragFromItem(gridDragArea, gridWrap.modelData, mouse.x, mouse.y)
                            }
                            if (dragging) root.moveDragTo(gridDragArea, mouse.x, mouse.y)
                        }
                        onReleased: {
                            if (dragging) {
                                if (root.dragProxyItem) {
                                    root.dragProxyItem.Drag.drop()
                                    root.dragProxyItem.Drag.active = false
                                }
                                dragging = false
                            } else if (pendingPlainSelect) {
                                appController.selectBinItem(gridCard.binIdx)
                            }
                            pendingPlainSelect = false
                        }
                        onCanceled: {
                            if (dragging && root.dragProxyItem) root.dragProxyItem.Drag.active = false
                            dragging = false
                            pendingPlainSelect = false
                        }
                    }

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 4
                        spacing: 3

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            radius: Theme.radiusXs
                            color: Theme.bgStageFrame
                            clip: true

                            Image {
                                anchors.fill: parent
                                visible: !gridWrap.modelData.missing && gridWrap.modelData.hasVideo
                                source: gridWrap.modelData.thumbnailUrl || ""
                                fillMode: Image.PreserveAspectCrop
                                asynchronous: true
                                cache: false
                            }
                            Image {
                                anchors.centerIn: parent
                                visible: !gridWrap.modelData.missing && !gridWrap.modelData.hasVideo
                                width: 18
                                height: 18
                                source: "qrc:/qt/qml/Cernia/resources/icons/ic_volume.svg"
                                sourceSize.width: 36
                                sourceSize.height: 36
                                opacity: 0.7
                            }
                            Image {
                                anchors.centerIn: parent
                                visible: !!gridWrap.modelData.missing
                                width: 18
                                height: 18
                                source: "qrc:/qt/qml/Cernia/resources/icons/ic_alert.svg"
                                sourceSize.width: 36
                                sourceSize.height: 36
                            }
                            Rectangle {
                                anchors.right: parent.right
                                anchors.bottom: parent.bottom
                                anchors.margins: 3
                                radius: 3
                                color: Theme.clipHeaderOverlay
                                implicitWidth: durBadge.implicitWidth + 6
                                implicitHeight: durBadge.implicitHeight + 2
                                Text {
                                    id: durBadge
                                    anchors.centerIn: parent
                                    text: gridWrap.modelData.durationText
                                    font.family: Theme.fontMono
                                    font.pixelSize: 9
                                    color: Theme.textPrimary
                                }
                            }
                        }

                        Text {
                            Layout.fillWidth: true
                            text: gridWrap.modelData.fileName
                            elide: Text.ElideMiddle
                            font.family: Theme.fontSans
                            font.pixelSize: 10
                            font.weight: Font.Medium
                            color: gridWrap.modelData.missing ? Theme.warnText : Theme.textPrimary
                        }
                    }
                }
            }
        }
    }

    Rectangle {
        visible: binExternalDrop.containsDrag && appController.mediaBinItems.length > 0
        anchors.fill: parent
        color: Theme.accentSoft
        border.width: 1
        border.color: Theme.accent
    }
}
