import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts
import QtQuick.Window
import "../theme"

Popup {
    id: root
    property bool createMode: false
    property string draftProjectName: "Untitled Project"
    property string draftSaveDir: ""
    property bool draftRememberDefault: false
    property string draftAspect: "16:9"
    property string draftTier: "1080p"
    property int draftWidth: 1920
    property int draftHeight: 1080
    property real draftFps: 30.0
    property string draftBackground: "#000000"
    property bool showMoreFps: false
    property bool customBgError: false

    signal settingsApplied(int width, int height, real fps, string background)
    signal projectCreated(string name, int width, int height, real fps, string background, string saveDir, bool rememberDefault)

    readonly property var aspectOptions: [
        { id: "16:9", label: "16:9", rw: 28, rh: 16 },
        { id: "9:16", label: "9:16", rw: 14, rh: 24 },
        { id: "4:5",  label: "4:5",  rw: 18, rh: 22 },
        { id: "1:1",  label: "1:1",  rw: 20, rh: 20 },
        { id: "4:3",  label: "4:3",  rw: 24, rh: 18 },
        { id: "custom", label: "Custom", rw: 0, rh: 0 }
    ]

    readonly property var resTable: ({
        "16:9": { "720p": [1280, 720],  "1080p": [1920, 1080], "1440p": [2560, 1440], "4K": [3840, 2160] },
        "9:16": { "720p": [720, 1280],  "1080p": [1080, 1920], "1440p": [1440, 2560], "4K": [2160, 3840] },
        "4:5":  { "720p": [720, 900],   "1080p": [1080, 1350], "1440p": [1440, 1800], "4K": [2160, 2700] },
        "1:1":  { "720p": [720, 720],   "1080p": [1080, 1080], "1440p": [1440, 1440], "4K": [2160, 2160] },
        "4:3":  { "720p": [960, 720],   "1080p": [1440, 1080], "1440p": [1920, 1440], "4K": [2880, 2160] }
    })

    readonly property var tierList: ["720p", "1080p", "1440p", "4K"]
    readonly property var quickFps: [24, 30, 50, 60]
    readonly property var extraFps: [23.976, 25, 29.97, 59.94, 120]
    readonly property var bgPresets: [
        { id: "#000000", label: "Black" },
        { id: "#ffffff", label: "White" },
        { id: "#d1d5db", label: "Light Gray" },
        { id: "transparent", label: "Transparent" }
    ]

    parent: Overlay.overlay
    anchors.centerIn: parent
    width: 492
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

    FolderDialog {
        id: saveDirDialog
        title: "Choose Project Save Location"
        onAccepted: {
            const path = selectedFolder.toString().replace(/^file:\/\/\//, "").replace(/^file:\/\//, "")
            if (path.length > 0) root.draftSaveDir = decodeURIComponent(path)
        }
    }

    function detectAspectAndTier(w, h) {
        const keys = ["16:9", "9:16", "4:5", "1:1", "4:3"]
        for (let i = 0; i < keys.length; ++i) {
            const a = keys[i]
            const map = resTable[a]
            for (let j = 0; j < tierList.length; ++j) {
                const t = tierList[j]
                if (map[t][0] === w && map[t][1] === h) {
                    draftAspect = a
                    draftTier = t
                    return
                }
            }
        }
        draftAspect = "custom"
    }

    function syncSizeFromPreset() {
        if (draftAspect === "custom") return
        const pair = resTable[draftAspect][draftTier]
        draftWidth = pair[0]
        draftHeight = pair[1]
        widthInput.text = draftWidth.toString()
        heightInput.text = draftHeight.toString()
    }

    function isValidHexBg(str) {
        return /^#[0-9a-fA-F]{6}$/.test(str.trim())
    }

    function formatFpsNum(f) {
        return Math.abs(f - Math.round(f)) < 0.005 ? Math.round(f).toString() : Number(f).toFixed(3).replace(/0+$/, "").replace(/\.$/, "")
    }

    function loadCommon(w, h, fps, bg) {
        draftWidth = Math.max(128, Math.min(7680, Math.round(w / 2) * 2))
        draftHeight = Math.max(128, Math.min(4320, Math.round(h / 2) * 2))
        draftFps = Math.max(1.0, Math.min(240.0, fps > 0 ? fps : 30.0))
        draftBackground = (bg && bg.length > 0) ? bg.toLowerCase() : "#000000"
        customBgError = false
        showMoreFps = extraFps.some(v => Math.abs(v - draftFps) < 0.02)
        detectAspectAndTier(draftWidth, draftHeight)
        widthInput.text = draftWidth.toString()
        heightInput.text = draftHeight.toString()
        fpsInput.text = formatFpsNum(draftFps)
        hexBgInput.text = draftBackground === "transparent" ? "#000000" : draftBackground
    }

    function openWith(w, h, fps, bg) {
        createMode = false
        loadCommon(w, h, fps, bg)
        open()
    }

    function openForCreate(defaultName, w, h, fps, bg, defaultDir) {
        createMode = true
        draftProjectName = (defaultName && defaultName.length > 0) ? defaultName : "Untitled Project"
        draftSaveDir = defaultDir || ""
        draftRememberDefault = false
        nameInput.text = draftProjectName
        loadCommon(w, h, fps, bg)
        open()
        nameInput.forceActiveFocus()
        nameInput.selectAll()
    }

    function restoreFocus() {
        const win = Window.window
        if (win && win.contentItem) win.contentItem.forceActiveFocus()
    }

    function applyDraft() {
        let finalBg = draftBackground
        if (finalBg !== "transparent" && !isValidHexBg(finalBg)) {
            customBgError = true
            return
        }
        customBgError = false

        const parsedW = root.draftAspect === "custom" ? parseInt(widthInput.text, 10) : root.draftWidth
        const parsedH = root.draftAspect === "custom" ? parseInt(heightInput.text, 10) : root.draftHeight
        const parsedF = root.showMoreFps ? parseFloat(fpsInput.text) : root.draftFps
        const finalW = Math.max(128, Math.min(7680, Math.round((isNaN(parsedW) ? draftWidth : parsedW) / 2) * 2))
        const finalH = Math.max(128, Math.min(4320, Math.round((isNaN(parsedH) ? draftHeight : parsedH) / 2) * 2))
        const finalF = Math.max(1.0, Math.min(240.0, isNaN(parsedF) ? draftFps : parsedF))

        if (root.createMode) {
            const finalName = nameInput.text.trim().length > 0 ? nameInput.text.trim() : "Untitled Project"
            root.projectCreated(finalName, finalW, finalH, finalF, finalBg, root.draftSaveDir, root.draftRememberDefault)
        } else {
            root.settingsApplied(finalW, finalH, finalF, finalBg)
        }
        root.close()
    }

    onClosed: restoreFocus()

    Overlay.modal: Rectangle { color: "#80000000" }
    background: Rectangle {
        color: Theme.bgPopover
        radius: Theme.radiusMd
        border.width: 1
        border.color: Theme.borderStrong
    }

    contentItem: ColumnLayout {
        spacing: Theme.spaceMd

        RowLayout {
            Layout.fillWidth: true
            Text {
                text: root.createMode ? "NEW PROJECT" : "SEQUENCE SETTINGS"
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontSizeXs
                font.weight: Font.DemiBold
                font.letterSpacing: 0.6
                color: Theme.accentText
            }
            Item { Layout.fillWidth: true }
            AppButton {
                implicitWidth: 24
                implicitHeight: 24
                iconSource: "qrc:/qt/qml/Cernia/resources/icons/ic_close.svg"
                iconSize: 12
                variant: "ghost"
                tooltipText: "Close"
                onClicked: root.close()
            }
        }

        ColumnLayout {
            visible: root.createMode
            Layout.fillWidth: true
            spacing: 6

            Text { text: "Project Name"; font.pixelSize: Theme.fontSizeXs; color: Theme.textMuted }
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 30
                radius: Theme.radiusXs
                color: Theme.bgRecessed
                border.width: 1
                border.color: nameInput.activeFocus ? Theme.accent : Theme.borderSubtle
                TextInput {
                    id: nameInput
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
                    text: root.draftProjectName
                    onAccepted: root.applyDraft()
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 2
                spacing: 6

                Text { text: "Save Location"; font.pixelSize: Theme.fontSizeXs; color: Theme.textMuted }
                Item { Layout.fillWidth: true }
                CheckBox {
                    id: rememberCheck
                    checked: root.draftRememberDefault
                    text: "Remember as default folder"
                    focusPolicy: Qt.NoFocus
                    onToggled: root.draftRememberDefault = checked
                    contentItem: Text {
                        text: rememberCheck.text
                        leftPadding: rememberCheck.indicator.width + 6
                        verticalAlignment: Text.AlignVCenter
                        font.family: Theme.fontSans
                        font.pixelSize: 10
                        color: Theme.textMuted
                    }
                    indicator: Rectangle {
                        implicitWidth: 14
                        implicitHeight: 14
                        y: (rememberCheck.height - height) / 2
                        radius: 3
                        color: rememberCheck.checked ? Theme.accent : Theme.bgRecessed
                        border.width: 1
                        border.color: rememberCheck.checked ? Theme.accent : Theme.borderStrong
                        Rectangle {
                            visible: rememberCheck.checked
                            anchors.centerIn: parent
                            width: 6
                            height: 6
                            radius: 1
                            color: Theme.bgCanvas
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 28
                    radius: Theme.radiusXs
                    color: Theme.bgRecessed
                    border.width: 1
                    border.color: Theme.borderSubtle
                    Text {
                        anchors.fill: parent
                        anchors.leftMargin: 8
                        anchors.rightMargin: 8
                        verticalAlignment: Text.AlignVCenter
                        elide: Text.ElideMiddle
                        text: root.draftSaveDir
                        font.family: Theme.fontMono
                        font.pixelSize: 10
                        color: Theme.textSecondary
                    }
                }
                AppButton {
                    implicitHeight: 28
                    text: "Browse..."
                    variant: "secondary"
                    onClicked: saveDirDialog.open()
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 6

            Text { text: "Aspect Ratio"; font.pixelSize: Theme.fontSizeXs; color: Theme.textMuted }

            RowLayout {
                Layout.fillWidth: true
                spacing: 6

                Repeater {
                    model: root.aspectOptions
                    Rectangle {
                        id: arCard
                        required property var modelData
                        readonly property bool active: root.draftAspect === modelData.id
                        Layout.fillWidth: true
                        Layout.preferredHeight: 54
                        radius: Theme.radiusSm
                        color: active ? Theme.accentSoft : (arMouse.containsMouse ? Theme.bgSurfaceHover : Theme.bgRecessed)
                        border.width: 1
                        border.color: active ? Theme.accent : Theme.borderSubtle

                        Column {
                            anchors.centerIn: parent
                            spacing: 4

                            Item {
                                anchors.horizontalCenter: parent.horizontalCenter
                                width: 30
                                height: 26

                                Rectangle {
                                    visible: arCard.modelData.id !== "custom"
                                    anchors.centerIn: parent
                                    width: arCard.modelData.rw
                                    height: arCard.modelData.rh
                                    radius: 2
                                    color: "transparent"
                                    border.width: 1.5
                                    border.color: arCard.active ? Theme.accentText : Theme.textSecondary
                                }

                                Image {
                                    visible: arCard.modelData.id === "custom"
                                    anchors.centerIn: parent
                                    width: 16
                                    height: 16
                                    source: "qrc:/qt/qml/Cernia/resources/icons/ic_edit.svg"
                                    sourceSize.width: 32
                                    sourceSize.height: 32
                                    opacity: arCard.active ? 1.0 : 0.75
                                }
                            }

                            Text {
                                anchors.horizontalCenter: parent.horizontalCenter
                                text: arCard.modelData.label
                                font.family: Theme.fontMono
                                font.pixelSize: 10
                                font.weight: arCard.active ? Font.DemiBold : Font.Normal
                                color: arCard.active ? Theme.accentText : Theme.textSecondary
                            }
                        }

                        MouseArea {
                            id: arMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                root.draftAspect = arCard.modelData.id
                                root.syncSizeFromPreset()
                            }
                        }
                    }
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 6

            RowLayout {
                Layout.fillWidth: true
                Text { text: "Resolution"; font.pixelSize: Theme.fontSizeXs; color: Theme.textMuted }
                Item { Layout.fillWidth: true }
                Text {
                    text: root.draftWidth + "x" + root.draftHeight
                    font.family: Theme.fontMono
                    font.pixelSize: 10
                    color: Theme.textSecondary
                }
            }

            RowLayout {
                visible: root.draftAspect !== "custom"
                Layout.fillWidth: true
                spacing: 6
                Repeater {
                    model: root.tierList
                    AppButton {
                        required property string modelData
                        Layout.fillWidth: true
                        implicitHeight: 28
                        text: modelData
                        variant: "secondary"
                        activeTone: root.draftTier === modelData ? "accent" : ""
                        onClicked: {
                            root.draftTier = modelData
                            root.syncSizeFromPreset()
                        }
                    }
                }
            }

            RowLayout {
                visible: root.draftAspect === "custom"
                Layout.fillWidth: true
                spacing: Theme.spaceSm
                Text { text: "Width"; font.pixelSize: Theme.fontSizeXs; color: Theme.textMuted }
                Rectangle {
                    Layout.preferredWidth: 88
                    Layout.preferredHeight: 28
                    radius: Theme.radiusXs
                    color: Theme.bgRecessed
                    border.width: 1
                    border.color: widthInput.activeFocus ? Theme.accent : Theme.borderSubtle
                    TextInput {
                        id: widthInput
                        anchors.fill: parent
                        anchors.leftMargin: 8
                        anchors.rightMargin: 8
                        verticalAlignment: Text.AlignVCenter
                        color: Theme.textPrimary
                        font.family: Theme.fontMono
                        font.pixelSize: Theme.fontSizeXs
                        selectByMouse: true
                        validator: IntValidator { bottom: 128; top: 7680 }
                        onTextEdited: {
                            const v = parseInt(text, 10)
                            if (!isNaN(v)) root.draftWidth = v
                        }
                        onAccepted: root.applyDraft()
                    }
                }
                Text { text: "Height"; font.pixelSize: Theme.fontSizeXs; color: Theme.textMuted }
                Rectangle {
                    Layout.preferredWidth: 88
                    Layout.preferredHeight: 28
                    radius: Theme.radiusXs
                    color: Theme.bgRecessed
                    border.width: 1
                    border.color: heightInput.activeFocus ? Theme.accent : Theme.borderSubtle
                    TextInput {
                        id: heightInput
                        anchors.fill: parent
                        anchors.leftMargin: 8
                        anchors.rightMargin: 8
                        verticalAlignment: Text.AlignVCenter
                        color: Theme.textPrimary
                        font.family: Theme.fontMono
                        font.pixelSize: Theme.fontSizeXs
                        selectByMouse: true
                        validator: IntValidator { bottom: 128; top: 4320 }
                        onTextEdited: {
                            const v = parseInt(text, 10)
                            if (!isNaN(v)) root.draftHeight = v
                        }
                        onAccepted: root.applyDraft()
                    }
                }
                Item { Layout.fillWidth: true }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 6

            RowLayout {
                Layout.fillWidth: true
                Text { text: "Frame Rate"; font.pixelSize: Theme.fontSizeXs; color: Theme.textMuted }
                Item { Layout.fillWidth: true }
                AppButton {
                    implicitHeight: 22
                    leftPadding: 6
                    rightPadding: 6
                    text: root.showMoreFps ? "Less" : "More FPS..."
                    variant: "ghost"
                    onClicked: root.showMoreFps = !root.showMoreFps
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Repeater {
                    model: root.quickFps
                    AppButton {
                        required property real modelData
                        Layout.fillWidth: true
                        implicitHeight: 28
                        text: root.formatFpsNum(modelData) + " fps"
                        variant: "secondary"
                        activeTone: Math.abs(root.draftFps - modelData) < 0.02 ? "accent" : ""
                        onClicked: {
                            root.draftFps = modelData
                            fpsInput.text = root.formatFpsNum(modelData)
                        }
                    }
                }
            }

            Flow {
                visible: root.showMoreFps
                Layout.fillWidth: true
                spacing: 6
                Repeater {
                    model: root.extraFps
                    AppButton {
                        required property real modelData
                        implicitHeight: 24
                        leftPadding: 8
                        rightPadding: 8
                        text: root.formatFpsNum(modelData)
                        variant: "secondary"
                        activeTone: Math.abs(root.draftFps - modelData) < 0.02 ? "accent" : ""
                        onClicked: {
                            root.draftFps = modelData
                            fpsInput.text = root.formatFpsNum(modelData)
                        }
                    }
                }
                Rectangle {
                    width: 82
                    height: 24
                    radius: Theme.radiusXs
                    color: Theme.bgRecessed
                    border.width: 1
                    border.color: fpsInput.activeFocus ? Theme.accent : Theme.borderSubtle
                    TextInput {
                        id: fpsInput
                        anchors.fill: parent
                        anchors.leftMargin: 6
                        anchors.rightMargin: 6
                        verticalAlignment: Text.AlignVCenter
                        color: Theme.textPrimary
                        font.family: Theme.fontMono
                        font.pixelSize: 10
                        selectByMouse: true
                        validator: DoubleValidator { bottom: 1.0; top: 240.0; decimals: 3 }
                        onTextEdited: {
                            const v = parseFloat(text)
                            if (!isNaN(v)) root.draftFps = v
                        }
                        onAccepted: root.applyDraft()
                    }
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 6

            Text { text: "Background"; font.pixelSize: Theme.fontSizeXs; color: Theme.textMuted }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Repeater {
                    model: root.bgPresets
                    Rectangle {
                        id: bgSwatch
                        required property var modelData
                        readonly property bool active: root.draftBackground === modelData.id
                        width: 28
                        height: 24
                        radius: Theme.radiusXs
                        color: modelData.id === "transparent" ? Theme.checkerDark : modelData.id
                        border.width: active ? 2 : 1
                        border.color: active ? Theme.accent : Theme.borderStrong
                        clip: true
                        Behavior on border.color { ColorAnimation { duration: Theme.animFast; easing.type: Theme.animEase } }

                        Canvas {
                            visible: bgSwatch.modelData.id === "transparent"
                            anchors.fill: parent
                            onPaint: {
                                const ctx = getContext("2d")
                                const s = 6
                                for (let y = 0; y < height; y += s) {
                                    for (let x = 0; x < width; x += s) {
                                        ctx.fillStyle = ((Math.floor(x / s) + Math.floor(y / s)) % 2 === 0) ? Theme.checkerLight : Theme.checkerDark
                                        ctx.fillRect(x, y, s, s)
                                    }
                                }
                            }
                        }

                        ToolTip.visible: swatchMouse.containsMouse
                        ToolTip.text: bgSwatch.modelData.label

                        MouseArea {
                            id: swatchMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                root.draftBackground = bgSwatch.modelData.id
                                root.customBgError = false
                                if (bgSwatch.modelData.id !== "transparent") {
                                    hexBgInput.text = bgSwatch.modelData.id
                                }
                            }
                        }
                    }
                }

                Rectangle {
                    Layout.preferredWidth: 88
                    Layout.preferredHeight: 24
                    radius: Theme.radiusXs
                    color: Theme.bgRecessed
                    border.width: 1
                    border.color: root.customBgError ? Theme.danger : (hexBgInput.activeFocus ? Theme.accent : Theme.borderSubtle)
                    TextInput {
                        id: hexBgInput
                        anchors.fill: parent
                        anchors.leftMargin: 8
                        anchors.rightMargin: 8
                        verticalAlignment: Text.AlignVCenter
                        color: Theme.textPrimary
                        font.family: Theme.fontMono
                        font.pixelSize: 10
                        selectByMouse: true
                        onTextEdited: {
                            root.draftBackground = text.trim().toLowerCase()
                            root.customBgError = !root.isValidHexBg(root.draftBackground)
                        }
                    }
                }

                Text {
                    visible: root.customBgError
                    text: "Use #RRGGBB"
                    font.pixelSize: 10
                    color: Theme.dangerText
                }

                Item { Layout.fillWidth: true }
            }
        }

        Rectangle { Layout.fillWidth: true; height: 1; color: Theme.borderSubtle }

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.spaceSm

            Text {
                Layout.fillWidth: true
                text: (Math.round(Math.max(128, root.draftWidth) / 2) * 2) + "x" +
                      (Math.round(Math.max(128, root.draftHeight) / 2) * 2) + " \u2022 " +
                      root.formatFpsNum(Math.max(1, root.draftFps)) + "fps"
                elide: Text.ElideRight
                font.family: Theme.fontMono
                font.pixelSize: 10
                color: Theme.textMuted
            }

            AppButton { text: "Cancel"; variant: "secondary"; onClicked: root.close() }
            AppButton {
                implicitHeight: root.createMode ? 32 : 28
                leftPadding: root.createMode ? 16 : 12
                rightPadding: root.createMode ? 16 : 12
                text: root.createMode ? "Create Project" : "Apply"
                variant: "primary"
                onClicked: root.applyDraft()
            }
        }
    }
}
