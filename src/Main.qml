import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtQuick.Shapes

ApplicationWindow {
    id: win
    width: 1120
    height: 760
    minimumWidth: 740
    minimumHeight: 500
    visible: true
    title: "rmHub"
    color: theme.background

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft
    // 0 = Library (sidebar + in-app document viewer), 1 = Live Mirror (full window)
    property int mode: 0
    property real previewZoom: 1.0
    property bool helpVisible: false
    readonly property bool anyModalOpen: loginDialog.opened || folderDialog.opened
                                         || codeDialog.opened || deleteDialog.opened
    readonly property bool typing: searchField.activeFocus || anyModalOpen

    readonly property color chromeBg: theme.light
        ? Qt.darker(theme.background, 1.04)
        : Qt.lighter(theme.background, 1.16)
    readonly property color sidebarBg: theme.light
        ? Qt.darker(theme.background, 1.02)
        : Qt.lighter(theme.background, 1.08)
    readonly property color hairline: Qt.alpha(theme.foreground, theme.light ? 0.14 : 0.12)

    readonly property var icons: ({
        library: "M4 5 H10 L12 7 H20 V19 H4 Z",
        mirror: "M3 5 H21 V16 H3 Z M8 20 H16 M12 16 V20",
        upload: "M12 16 V4 M7 9 L12 4 L17 9 M4 20 H20",
        folderPlus: "M3 6 H10 L12 8 H21 V19 H3 Z M12 11 V16 M9.5 13.5 H14.5",
        key: "M8 14 A4 4 0 1 1 12 10 L21 10 L21 14 M17 10 V13",
        cloud: "M6 18 H18 A4 4 0 0 0 18.5 10 A5.5 5.5 0 0 0 8 8.5 A4.5 4.5 0 0 0 6 18 Z",
        download: "M12 4 V16 M7 11 L12 16 L17 11 M4 20 H20",
        trash: "M5 7 H19 M9 7 V4 H15 V7 M7 7 L8 20 H16 L17 7",
        refresh: "M19 12 A7 7 0 1 1 17 7 M19 4 V9 H14",
        copy: "M9 9 H19 V20 H9 Z M5 15 H4 V4 H15 V5",
        play: "M7 5 L19 12 L7 19 Z",
        folder: "M3 6 H10 L12 8 H21 V19 H3 Z",
        pdf: "M6 3 H14 L19 8 V21 H6 Z M14 3 V8 H19 M9 13 H16 M9 17 H14",
        epub: "M5 4 H16 A3 3 0 0 1 19 7 V20 H8 A3 3 0 0 0 5 17 Z M8 4 V17",
        note: "M6 3 H18 V21 H6 Z M9 8 H15 M9 12 H15 M9 16 H13"
    })

    onActiveChanged: backend.windowActive = active

    function formatSize(bytes) {
        if (!bytes || bytes <= 0)
            return "—"
        if (bytes < 1024)
            return bytes + " B"
        if (bytes < 1024 * 1024)
            return (bytes / 1024).toFixed(1) + " KB"
        return (bytes / (1024 * 1024)).toFixed(1) + " MB"
    }

    function iconForNode(item) {
        if (!item)
            return icons.note
        if (item.isFolder)
            return icons.folder
        if (item.docType === "pdf")
            return icons.pdf
        if (item.docType === "epub")
            return icons.epub
        return icons.note
    }

    function setZoom(val) {
        previewZoom = Math.max(0.5, Math.min(3.0, val))
    }

    // Keyboard shortcuts
    Shortcut { sequence: "?"; enabled: !win.typing; onActivated: win.helpVisible = !win.helpVisible }
    Shortcut { sequence: "Escape"; enabled: win.helpVisible; onActivated: win.helpVisible = false }
    Shortcut {
        sequence: "Escape"
        enabled: win.anyModalOpen
        onActivated: {
            loginDialog.close()
            folderDialog.close()
            codeDialog.close()
            deleteDialog.close()
        }
    }
    Shortcut { sequence: "Q"; enabled: !win.typing && !win.helpVisible; onActivated: Qt.quit() }
    Shortcut { sequence: "Ctrl+Q"; onActivated: Qt.quit() }
    Shortcut { sequence: "1"; enabled: !win.typing && !win.helpVisible; onActivated: win.mode = 0 }
    Shortcut { sequence: "2"; enabled: !win.typing && !win.helpVisible; onActivated: { win.mode = 1; if (backend.streamUrl !== "") backend.refreshStream() } }
    Shortcut { sequence: "M"; enabled: !win.typing && !win.helpVisible; onActivated: { win.mode = win.mode === 0 ? 1 : 0; if (win.mode === 1 && backend.streamUrl !== "") backend.refreshStream() } }
    Shortcut { sequence: "G"; enabled: !win.typing && !win.helpVisible; onActivated: loginDialog.open() }

    // Library shortcuts
    Shortcut { sequence: "/"; enabled: !win.typing && !win.helpVisible && win.mode === 0; onActivated: searchField.forceActiveFocus() }
    Shortcut { sequence: "Escape"; enabled: searchField.activeFocus; onActivated: { backend.searchQuery = ""; searchField.focus = false } }
    Shortcut { sequence: "Up"; enabled: !win.typing && !win.helpVisible && win.mode === 0; onActivated: list.decrementCurrentIndex() }
    Shortcut { sequence: "Down"; enabled: !win.typing && !win.helpVisible && win.mode === 0; onActivated: list.incrementCurrentIndex() }
    Shortcut { sequence: "Return"; enabled: !win.typing && !win.helpVisible && win.mode === 0 && list.count > 0; onActivated: backend.openItem(list.currentIndex) }
    Shortcut { sequence: "Backspace"; enabled: !win.typing && !win.helpVisible && win.mode === 0 && backend.canGoUp; onActivated: backend.goUp() }
    Shortcut { sequence: "U"; enabled: !win.typing && !win.helpVisible && win.mode === 0 && backend.authenticated; onActivated: backend.uploadFileDialog() }
    Shortcut { sequence: "N"; enabled: !win.typing && !win.helpVisible && win.mode === 0 && backend.authenticated; onActivated: folderDialog.open() }
    Shortcut { sequence: "D"; enabled: !win.typing && !win.helpVisible && win.mode === 0 && backend.authenticated && !backend.selectedItem.isFolder && backend.selectedIndex >= 0; onActivated: backend.downloadSelectedDialog() }
    Shortcut { sequence: "Delete"; enabled: !win.typing && !win.helpVisible && win.mode === 0 && backend.authenticated && backend.selectedIndex >= 0; onActivated: deleteDialog.open() }
    Shortcut { sequence: "C"; enabled: !win.typing && !win.helpVisible && backend.authenticated; onActivated: { backend.requestPairingCode(); codeDialog.open() } }
    Shortcut { sequences: ["PgUp", "["]; enabled: !win.typing && !win.helpVisible && win.mode === 0 && backend.previewPageCount > 1; onActivated: backend.previewPrevPage() }
    Shortcut { sequences: ["PgDown", "]"]; enabled: !win.typing && !win.helpVisible && win.mode === 0 && backend.previewPageCount > 1; onActivated: backend.previewNextPage() }
    Shortcut { sequences: ["Ctrl+=", "Ctrl++", StandardKey.ZoomIn]; enabled: !win.typing && win.mode === 0; onActivated: win.setZoom(win.previewZoom * 1.2) }
    Shortcut { sequences: ["Ctrl+-", StandardKey.ZoomOut]; enabled: !win.typing && win.mode === 0; onActivated: win.setZoom(win.previewZoom / 1.2) }
    Shortcut { sequence: "Ctrl+0"; enabled: !win.typing && win.mode === 0; onActivated: win.setZoom(1.0) }

    // Shared & Mirror shortcuts
    Shortcut { sequence: "R"; enabled: !win.typing && !win.helpVisible; onActivated: win.mode === 1 ? backend.refreshStream() : backend.refresh() }
    Shortcut { sequence: "L"; enabled: !win.typing && !win.helpVisible && win.mode === 1 && backend.streamUrl !== ""; onActivated: backend.liveMirror = !backend.liveMirror }
    Shortcut { sequences: [StandardKey.Copy]; enabled: !win.typing && !win.helpVisible && win.mode === 1; onActivated: backend.copyStreamImage() }

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            // Top bar (50px, mode-aware actions)
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 50
                color: win.chromeBg

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    spacing: 6

                    BarButton {
                        objectName: "libraryTab"
                        text: qsTr("Library")
                        icon: win.icons.library
                        key: "1"
                        active: win.mode === 0
                        onClicked: win.mode = 0
                    }

                    BarButton {
                        objectName: "mirrorTab"
                        text: qsTr("Live Mirror")
                        icon: win.icons.mirror
                        key: "2"
                        active: win.mode === 1
                        onClicked: {
                            win.mode = 1
                            if (backend.streamUrl !== "")
                                backend.refreshStream()
                        }
                    }

                    Item { Layout.fillWidth: true }

                    // Library-only toolbar actions
                    BarButton {
                        visible: win.mode === 0
                        text: qsTr("Upload")
                        icon: win.icons.upload
                        key: "U"
                        compact: true
                        enabled: backend.authenticated
                        onClicked: backend.uploadFileDialog()
                    }

                    BarButton {
                        visible: win.mode === 0
                        text: qsTr("New Folder")
                        icon: win.icons.folderPlus
                        key: "N"
                        compact: true
                        enabled: backend.authenticated
                        onClicked: folderDialog.open()
                    }

                    BarButton {
                        visible: win.mode === 0
                        text: qsTr("Pairing Code")
                        icon: win.icons.key
                        key: "C"
                        compact: true
                        enabled: backend.authenticated
                        onClicked: {
                            backend.requestPairingCode()
                            codeDialog.open()
                        }
                    }

                    // Live Mirror-only toolbar actions
                    BarButton {
                        visible: win.mode === 1
                        text: qsTr("Refresh")
                        icon: win.icons.refresh
                        key: "R"
                        compact: true
                        enabled: backend.streamUrl !== "" && (!backend.streamLoading || backend.liveMirror)
                        onClicked: backend.refreshStream()
                    }

                    BarButton {
                        visible: win.mode === 1
                        text: qsTr("Auto-refresh")
                        icon: win.icons.play
                        key: "L"
                        compact: true
                        active: backend.liveMirror
                        enabled: backend.streamUrl !== ""
                        onClicked: backend.liveMirror = !backend.liveMirror
                    }

                    BarButton {
                        visible: win.mode === 1
                        text: qsTr("Copy PNG")
                        icon: win.icons.copy
                        compact: true
                        enabled: backend.streamImageUrl.toString() !== ""
                        onClicked: backend.copyStreamImage()
                    }

                    Rectangle {
                        Layout.preferredWidth: 1
                        Layout.preferredHeight: 22
                        Layout.leftMargin: 2
                        Layout.rightMargin: 2
                        color: win.hairline
                    }

                    BarButton {
                        objectName: "connectButton"
                        text: backend.authenticated ? qsTr("Connected") : qsTr("Connect")
                        icon: win.icons.cloud
                        key: "G"
                        primary: !backend.authenticated
                        active: backend.authenticated
                        compact: true
                        onClicked: loginDialog.open()
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: win.hairline
            }

            // Error banner
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: backend.errorText !== "" ? 36 : 0
                visible: backend.errorText !== ""
                color: theme.colors.red || "#b91c1c"

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 16
                    anchors.rightMargin: 12
                    Label {
                        Layout.fillWidth: true
                        text: backend.errorText
                        color: "white"
                        elide: Text.ElideRight
                        font.pixelSize: 13
                    }
                    BarButton {
                        text: qsTr("Dismiss")
                        compact: true
                        onClicked: backend.clearError()
                    }
                }
            }

            // Full-window mode stack: Page 0 = Library + Viewer, Page 1 = Full-window Live Mirror
            StackLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                currentIndex: win.mode

                // PAGE 0: Library (Folio-style sidebar + Signed-style in-app document viewer)
                Item {
                    RowLayout {
                        anchors.fill: parent
                        spacing: 0

                        // Left sidebar (290px)
                        Rectangle {
                            Layout.preferredWidth: 290
                            Layout.fillHeight: true
                            color: win.sidebarBg

                            ColumnLayout {
                                anchors.fill: parent
                                anchors.margins: 12
                                spacing: 10

                                // Sidebar header (uppercase Folio style + Up + Refresh)
                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 6

                                    BarButton {
                                        visible: backend.canGoUp
                                        text: "←"
                                        compact: true
                                        onClicked: backend.goUp()
                                    }

                                    Label {
                                        Layout.fillWidth: true
                                        text: backend.breadcrumb
                                        color: Qt.alpha(theme.foreground, 0.6)
                                        font.pixelSize: 11
                                        font.letterSpacing: 1.1
                                        font.capitalization: Font.AllUppercase
                                        font.weight: Font.DemiBold
                                        elide: Text.ElideLeft
                                    }

                                    BarButton {
                                        icon: win.icons.refresh
                                        compact: true
                                        enabled: backend.authenticated && !backend.busy
                                        onClicked: backend.refresh()
                                    }
                                }

                                // Clean filter input
                                Rectangle {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 34
                                    radius: Math.min(6, theme.radius > 0 ? theme.radius : 4)
                                    color: Qt.alpha(theme.foreground, 0.05)
                                    border.width: 1
                                    border.color: searchField.activeFocus ? theme.accent : win.hairline

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 10
                                        anchors.rightMargin: 8
                                        spacing: 6

                                        TextInput {
                                            id: searchField
                                            objectName: "searchField"
                                            Layout.fillWidth: true
                                            color: theme.foreground
                                            selectionColor: theme.accent
                                            selectedTextColor: theme.accentForeground
                                            font.pixelSize: 13
                                            clip: true
                                            text: backend.searchQuery
                                            onTextEdited: backend.searchQuery = text

                                            Label {
                                                anchors.verticalCenter: parent.verticalCenter
                                                visible: searchField.text === "" && !searchField.activeFocus
                                                text: qsTr("Filter library…")
                                                color: Qt.alpha(theme.foreground, 0.45)
                                                font.pixelSize: 13
                                            }
                                        }

                                        Label {
                                            visible: !searchField.activeFocus && searchField.text === ""
                                            text: "/"
                                            font.pixelSize: 11
                                            font.family: "monospace"
                                            color: Qt.alpha(theme.foreground, 0.4)
                                        }
                                    }
                                }

                                // File & folder list
                                Item {
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true

                                    ListView {
                                        id: list
                                        objectName: "documentList"
                                        anchors.fill: parent
                                        clip: true
                                        spacing: 2
                                        model: backend.visibleItems
                                        currentIndex: backend.selectedIndex
                                        onCurrentIndexChanged: backend.selectedIndex = currentIndex

                                        delegate: Rectangle {
                                            id: rowDelegate
                                            required property int index
                                            required property var modelData
                                            width: ListView.view.width
                                            height: 40
                                            radius: Math.min(6, theme.radius > 0 ? theme.radius : 4)
                                            color: ListView.isCurrentItem
                                                ? Qt.alpha(theme.accent, theme.light ? 0.16 : 0.22)
                                                : (rowHover.hovered ? Qt.alpha(theme.foreground, 0.06) : "transparent")

                                            RowLayout {
                                                anchors.fill: parent
                                                anchors.leftMargin: 10
                                                anchors.rightMargin: 10
                                                spacing: 10

                                                Shape {
                                                    Layout.preferredWidth: 16
                                                    Layout.preferredHeight: 16
                                                    preferredRendererType: Shape.CurveRenderer
                                                    ShapePath {
                                                        scale: Qt.size(16 / 24, 16 / 24)
                                                        strokeColor: rowDelegate.modelData.isFolder
                                                            ? theme.accent
                                                            : Qt.alpha(theme.foreground, 0.72)
                                                        strokeWidth: 1.9
                                                        fillColor: "transparent"
                                                        capStyle: ShapePath.RoundCap
                                                        joinStyle: ShapePath.RoundJoin
                                                        PathSvg { path: win.iconForNode(rowDelegate.modelData) }
                                                    }
                                                }

                                                Label {
                                                    Layout.fillWidth: true
                                                    text: rowDelegate.modelData.name
                                                    color: rowDelegate.ListView.isCurrentItem
                                                        ? theme.foreground
                                                        : Qt.alpha(theme.foreground, 0.88)
                                                    font.pixelSize: 13
                                                    font.weight: rowDelegate.ListView.isCurrentItem ? Font.DemiBold : Font.Normal
                                                    elide: Text.ElideRight
                                                }

                                                Label {
                                                    visible: rowDelegate.modelData.isFolder
                                                    text: "›"
                                                    color: Qt.alpha(theme.foreground, 0.45)
                                                    font.pixelSize: 14
                                                }
                                            }

                                            HoverHandler { id: rowHover; cursorShape: Qt.PointingHandCursor }
                                            MouseArea {
                                                anchors.fill: parent
                                                onClicked: list.currentIndex = index
                                                onDoubleClicked: backend.openItem(index)
                                            }
                                        }
                                    }

                                    Label {
                                        anchors.centerIn: parent
                                        visible: list.count === 0
                                        width: parent.width - 24
                                        horizontalAlignment: Text.AlignHCenter
                                        wrapMode: Text.Wrap
                                        font.pixelSize: 13
                                        color: Qt.alpha(theme.foreground, 0.5)
                                        text: !backend.authenticated
                                            ? qsTr("Press G to connect to rmfakecloud")
                                            : (backend.searchQuery !== ""
                                               ? qsTr("No matching documents")
                                               : qsTr("Folder is empty — drop a PDF or EPUB here"))
                                    }
                                }
                            }
                        }

                        Rectangle {
                            Layout.preferredWidth: 1
                            Layout.fillHeight: true
                            color: win.hairline
                        }

                        // Right pane: In-app document preview / Folder summary / Connect prompt
                        Item {
                            Layout.fillWidth: true
                            Layout.fillHeight: true

                            // Document viewer (PDF, EPUB, Notebook)
                            ColumnLayout {
                                anchors.fill: parent
                                spacing: 0
                                visible: backend.selectedIndex >= 0 && !backend.selectedItem.isFolder

                                // Document sub-header
                                Rectangle {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 48
                                    color: win.chromeBg

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 16
                                        anchors.rightMargin: 12
                                        spacing: 8

                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 1
                                            Label {
                                                Layout.fillWidth: true
                                                text: backend.selectedItem.name || ""
                                                color: theme.foreground
                                                font.pixelSize: 14
                                                font.weight: Font.DemiBold
                                                elide: Text.ElideRight
                                            }
                                            Label {
                                                font.pixelSize: 11
                                                color: Qt.alpha(theme.foreground, 0.55)
                                                text: {
                                                    let s = (backend.selectedItem.docType || "").toUpperCase()
                                                    const sz = win.formatSize(backend.selectedItem.sizeBytes)
                                                    if (sz !== "—")
                                                        s += " · " + sz
                                                    if ((backend.selectedItem.lastModified || "") !== "")
                                                        s += " · " + backend.selectedItem.lastModified
                                                    return s
                                                }
                                            }
                                        }

                                        // Page navigation when multi-page
                                        Row {
                                            visible: backend.previewPageCount > 1
                                            spacing: 4
                                            BarButton {
                                                text: "‹"
                                                compact: true
                                                enabled: backend.previewPage > 1
                                                onClicked: backend.previewPrevPage()
                                            }
                                            Label {
                                                anchors.verticalCenter: parent.verticalCenter
                                                font.pixelSize: 12
                                                font.family: "monospace"
                                                color: theme.foreground
                                                text: qsTr("%1/%2").arg(backend.previewPage).arg(backend.previewPageCount)
                                            }
                                            BarButton {
                                                text: "›"
                                                compact: true
                                                enabled: backend.previewPage < backend.previewPageCount
                                                onClicked: backend.previewNextPage()
                                            }
                                        }

                                        BarButton {
                                            text: qsTr("Download PDF")
                                            icon: win.icons.download
                                            key: "D"
                                            primary: true
                                            compact: true
                                            onClicked: backend.downloadSelectedDialog()
                                        }

                                        BarButton {
                                            icon: win.icons.trash
                                            compact: true
                                            onClicked: deleteDialog.open()
                                        }
                                    }
                                }

                                Rectangle {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 1
                                    color: win.hairline
                                }

                                // Rendered page viewport
                                Item {
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true

                                    Flickable {
                                        id: previewFlick
                                        anchors.fill: parent
                                        clip: true
                                        contentWidth: Math.max(width, pageFrame.width + 48)
                                        contentHeight: Math.max(height, pageFrame.height + 48)
                                        boundsBehavior: Flickable.StopAtBounds
                                        ScrollBar.vertical: ScrollBar {}
                                        ScrollBar.horizontal: ScrollBar {}

                                        Item {
                                            width: previewFlick.contentWidth
                                            height: previewFlick.contentHeight

                                            Rectangle {
                                                id: pageFrame
                                                anchors.centerIn: parent
                                                visible: backend.previewImageUrl.toString() !== ""
                                                width: {
                                                    const fitW = Math.max(240, previewFlick.width - 56)
                                                    const fitH = Math.max(240, previewFlick.height - 48)
                                                    const ratio = previewImg.implicitHeight > 0
                                                        ? previewImg.implicitWidth / previewImg.implicitHeight
                                                        : 0.75
                                                    const baseW = Math.min(fitW, fitH * ratio)
                                                    return Math.round(baseW * win.previewZoom)
                                                }
                                                height: {
                                                    const ratio = previewImg.implicitWidth > 0
                                                        ? previewImg.implicitHeight / previewImg.implicitWidth
                                                        : 1.333
                                                    return Math.round(width * ratio)
                                                }
                                                color: "white"
                                                radius: 2
                                                border.width: 1
                                                border.color: Qt.alpha(theme.foreground, 0.14)

                                                Image {
                                                    id: previewImg
                                                    anchors.fill: parent
                                                    fillMode: Image.PreserveAspectFit
                                                    cache: false
                                                    smooth: true
                                                    source: backend.previewImageUrl
                                                }
                                            }
                                        }

                                        WheelHandler {
                                            acceptedModifiers: Qt.ControlModifier
                                            onWheel: function(event) {
                                                win.setZoom(win.previewZoom * (event.angleDelta.y > 0 ? 1.12 : 1 / 1.12))
                                            }
                                        }
                                    }

                                    Label {
                                        anchors.centerIn: parent
                                        visible: backend.previewImageUrl.toString() === ""
                                        color: Qt.alpha(theme.foreground, 0.55)
                                        font.pixelSize: 13
                                        text: backend.previewLoading
                                            ? qsTr("Rendering document preview…")
                                            : qsTr("Preview unavailable — press D to download PDF")
                                    }
                                }
                            }

                            // Folder detail view
                            ColumnLayout {
                                anchors.centerIn: parent
                                spacing: 14
                                visible: backend.selectedIndex >= 0 && !!backend.selectedItem.isFolder

                                Shape {
                                    Layout.alignment: Qt.AlignHCenter
                                    Layout.preferredWidth: 52
                                    Layout.preferredHeight: 52
                                    preferredRendererType: Shape.CurveRenderer
                                    ShapePath {
                                        scale: Qt.size(52 / 24, 52 / 24)
                                        strokeColor: theme.accent
                                        strokeWidth: 1.5
                                        fillColor: "transparent"
                                        capStyle: ShapePath.RoundCap
                                        joinStyle: ShapePath.RoundJoin
                                        PathSvg { path: win.icons.folder }
                                    }
                                }

                                Label {
                                    Layout.alignment: Qt.AlignHCenter
                                    text: backend.selectedItem.name || ""
                                    font.pixelSize: 20
                                    font.weight: Font.DemiBold
                                    color: theme.foreground
                                }

                                Label {
                                    Layout.alignment: Qt.AlignHCenter
                                    font.pixelSize: 13
                                    color: Qt.alpha(theme.foreground, 0.55)
                                    text: qsTr("%Ln items", "", backend.selectedItem.childCount || 0)
                                }

                                Row {
                                    Layout.alignment: Qt.AlignHCenter
                                    Layout.topMargin: 6
                                    spacing: 10

                                    BarButton {
                                        text: qsTr("Open Folder")
                                        key: "⏎"
                                        primary: true
                                        onClicked: backend.openItem(backend.selectedIndex)
                                    }

                                    BarButton {
                                        text: qsTr("Delete")
                                        icon: win.icons.trash
                                        onClicked: deleteDialog.open()
                                    }
                                }
                            }

                            // Empty / signed-out state (matching Signed)
                            ColumnLayout {
                                anchors.centerIn: parent
                                spacing: 12
                                visible: backend.selectedIndex < 0

                                Shape {
                                    Layout.alignment: Qt.AlignHCenter
                                    Layout.preferredWidth: 52
                                    Layout.preferredHeight: 52
                                    preferredRendererType: Shape.CurveRenderer
                                    ShapePath {
                                        scale: Qt.size(52 / 24, 52 / 24)
                                        strokeColor: Qt.alpha(theme.foreground, 0.35)
                                        strokeWidth: 1.5
                                        fillColor: "transparent"
                                        capStyle: ShapePath.RoundCap
                                        joinStyle: ShapePath.RoundJoin
                                        PathSvg { path: win.icons.cloud }
                                    }
                                }

                                Label {
                                    Layout.alignment: Qt.AlignHCenter
                                    font.pixelSize: 19
                                    font.weight: Font.DemiBold
                                    color: theme.foreground
                                    text: backend.authenticated
                                        ? qsTr("Drop a PDF or EPUB to upload")
                                        : qsTr("Connect to your rmfakecloud server")
                                }

                                Label {
                                    Layout.alignment: Qt.AlignHCenter
                                    font.pixelSize: 13
                                    color: Qt.alpha(theme.foreground, 0.55)
                                    text: backend.authenticated
                                        ? qsTr("Files sync to your tablet automatically without restarting it")
                                        : qsTr("Your session stays cached locally once signed in")
                                }

                                BarButton {
                                    Layout.alignment: Qt.AlignHCenter
                                    Layout.topMargin: 6
                                    visible: !backend.authenticated
                                    text: qsTr("Connect")
                                    icon: win.icons.cloud
                                    key: "G"
                                    primary: true
                                    onClicked: loginDialog.open()
                                }
                            }
                        }
                    }

                    // Drag-and-drop upload scrim across Library page
                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: 14
                        visible: libraryDrop.containsDrag && backend.authenticated
                        color: Qt.alpha(theme.background, 0.86)
                        border.width: 2
                        border.color: theme.accent
                        radius: Math.max(6, theme.radius)

                        Label {
                            anchors.centerIn: parent
                            text: qsTr("Drop PDF or EPUB to upload to %1").arg(backend.breadcrumb)
                            color: theme.foreground
                            font.pixelSize: 18
                            font.weight: Font.DemiBold
                        }
                    }

                    DropArea {
                        id: libraryDrop
                        anchors.fill: parent
                        enabled: win.mode === 0 && backend.authenticated
                        onEntered: function(drag) {
                            drag.accepted = drag.hasUrls
                        }
                        onDropped: function(drop) {
                            if (drop.hasUrls && drop.urls.length > 0)
                                backend.uploadUrls(drop.urls)
                        }
                    }
                }

                // PAGE 1: Full-window Live Mirror (no Library sidebar, no Library buttons!)
                Item {
                    Image {
                        anchors.fill: parent
                        anchors.margins: 20
                        fillMode: Image.PreserveAspectFit
                        cache: false
                        smooth: true
                        source: backend.streamImageUrl
                        visible: backend.streamImageUrl.toString() !== ""
                    }

                    ColumnLayout {
                        anchors.centerIn: parent
                        spacing: 12
                        visible: backend.streamImageUrl.toString() === ""

                        Shape {
                            Layout.alignment: Qt.AlignHCenter
                            Layout.preferredWidth: 52
                            Layout.preferredHeight: 52
                            preferredRendererType: Shape.CurveRenderer
                            ShapePath {
                                scale: Qt.size(52 / 24, 52 / 24)
                                strokeColor: Qt.alpha(theme.foreground, 0.35)
                                strokeWidth: 1.5
                                fillColor: "transparent"
                                capStyle: ShapePath.RoundCap
                                joinStyle: ShapePath.RoundJoin
                                PathSvg { path: win.icons.mirror }
                            }
                        }

                        Label {
                            Layout.alignment: Qt.AlignHCenter
                            font.pixelSize: 18
                            font.weight: Font.DemiBold
                            color: theme.foreground
                            text: backend.streamUrl === ""
                                ? qsTr("Live Mirror is not configured")
                                : (backend.streamLoading ? qsTr("Fetching live screen…") : qsTr("No live frame yet"))
                        }

                        Label {
                            Layout.alignment: Qt.AlignHCenter
                            font.pixelSize: 13
                            color: Qt.alpha(theme.foreground, 0.55)
                            text: backend.streamUrl === ""
                                ? qsTr("Add your goMarkableStream URL in Connection settings (G).")
                                : qsTr("Press R to grab a live frame from %1").arg(backend.streamUrl)
                        }

                        BarButton {
                            Layout.alignment: Qt.AlignHCenter
                            Layout.topMargin: 6
                            text: backend.streamUrl === "" ? qsTr("Connection Settings") : qsTr("Refresh")
                            key: backend.streamUrl === "" ? "G" : "R"
                            primary: true
                            onClicked: backend.streamUrl === "" ? loginDialog.open() : backend.refreshStream()
                        }
                    }
                }
            }

            // Bottom 30px Omarchy status bar (matching Signed & Folio)
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: win.hairline
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 30
                color: win.chromeBg

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 14
                    anchors.rightMargin: 10
                    spacing: 12

                    Label {
                        font.pixelSize: 12
                        color: Qt.alpha(theme.foreground, 0.7)
                        text: {
                            if (win.mode === 1)
                                return backend.streamUrl !== ""
                                    ? (backend.liveMirror ? qsTr("Live Mirror active · %1").arg(backend.streamUrl)
                                                          : qsTr("Live Mirror · %1").arg(backend.streamUrl))
                                    : qsTr("Live Mirror not configured")
                            if (!backend.authenticated)
                                return qsTr("Not connected")
                            let s = qsTr("%Ln documents synced", "", backend.totalDocuments)
                            if (backend.previewPageCount > 0)
                                s += " · " + qsTr("Page %1 of %2").arg(backend.previewPage).arg(backend.previewPageCount)
                            if (win.previewZoom !== 1.0)
                                s += " · " + Math.round(win.previewZoom * 100) + "%"
                            return s
                        }
                    }

                    Item { Layout.fillWidth: true }

                    Label {
                        font.pixelSize: 12
                        color: theme.accent
                        text: backend.statusText
                    }

                    Rectangle {
                        objectName: "helpButton"
                        Layout.preferredWidth: 22
                        Layout.preferredHeight: 22
                        radius: Math.min(5, theme.radius > 0 ? theme.radius : 4)
                        color: helpHover.hovered ? Qt.alpha(theme.foreground, 0.1) : "transparent"
                        border.width: 1
                        border.color: win.hairline

                        Label {
                            anchors.centerIn: parent
                            text: "?"
                            font.pixelSize: 12
                            font.family: "monospace"
                            color: helpHover.hovered ? theme.foreground : Qt.alpha(theme.foreground, 0.65)
                        }
                        HoverHandler { id: helpHover; cursorShape: Qt.PointingHandCursor }
                        TapHandler { onTapped: win.helpVisible = !win.helpVisible }
                    }
                }
            }
        }
    }

    // Connection / Login modal
    ModalDialog {
        id: loginDialog
        objectName: "loginDialog"
        title: qsTr("Connect to rmfakecloud")
        cardWidth: 440
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        function submit() {
            backend.login(serverField.text, userField.text, passField.text, streamField.text)
            close()
        }

        onAboutToShow: {
            serverField.text = backend.serverUrl
            userField.text = backend.username
            passField.text = ""
            streamField.text = backend.streamUrl
        }

        onOpenedChanged: {
            if (!opened)
                return
            Qt.callLater(function() {
                if (serverField.text === "")
                    serverField.focusInput()
                else if (userField.text === "")
                    userField.focusInput()
                else if (!backend.authenticated)
                    passField.focusInput()
                else
                    streamField.focusInput()
            })
        }

        FormField {
            id: serverField
            label: qsTr("Server URL")
            placeholderText: "https://cloud.example.ts.net:8443"
            input.KeyNavigation.tab: userField.input
            onAccepted: userField.focusInput()
        }

        FormField {
            id: userField
            label: qsTr("Username")
            input.KeyNavigation.tab: passField.input
            onAccepted: passField.focusInput()
        }

        FormField {
            id: passField
            label: qsTr("Password")
            placeholderText: backend.authenticated
                ? qsTr("Leave blank to keep current session")
                : ""
            echoMode: TextInput.Password
            input.KeyNavigation.tab: streamField.input
            onAccepted: loginDialog.submit()
        }

        FormField {
            id: streamField
            label: qsTr("goMarkableStream URL (optional)")
            placeholderText: "https://10.11.99.1:2001"
            onAccepted: loginDialog.submit()
        }

        footer: [
            BarButton {
                visible: backend.authenticated
                text: qsTr("Sign Out")
                compact: true
                onClicked: {
                    backend.logout()
                    loginDialog.close()
                }
            },
            Item { Layout.fillWidth: true },
            BarButton {
                text: qsTr("Cancel")
                onClicked: loginDialog.close()
            },
            BarButton {
                text: backend.authenticated ? qsTr("Save") : qsTr("Connect")
                primary: true
                onClicked: loginDialog.submit()
            }
        ]
    }

    // New folder modal
    ModalDialog {
        id: folderDialog
        objectName: "folderDialog"
        title: qsTr("New Folder")
        cardWidth: 380
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        function submit() {
            if (folderField.text.trim() === "")
                return
            backend.createFolder(folderField.text)
            close()
        }

        onAboutToShow: folderField.text = ""
        onOpenedChanged: {
            if (opened)
                Qt.callLater(function() { folderField.focusInput() })
        }

        FormField {
            id: folderField
            label: qsTr("Folder name")
            onAccepted: folderDialog.submit()
        }

        footer: [
            Item { Layout.fillWidth: true },
            BarButton {
                text: qsTr("Cancel")
                onClicked: folderDialog.close()
            },
            BarButton {
                text: qsTr("Create")
                primary: true
                enabled: folderField.text.trim() !== ""
                onClicked: folderDialog.submit()
            }
        ]
    }

    // Pairing code modal
    ModalDialog {
        id: codeDialog
        objectName: "codeDialog"
        title: qsTr("Device Pairing Code")
        cardWidth: 380
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: Qt.alpha(theme.foreground, 0.78)
            font.pixelSize: 13
            text: qsTr("Enter this one-time code on your tablet or rmapi client:")
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 64
            radius: Math.min(6, theme.radius > 0 ? theme.radius : 4)
            color: Qt.alpha(theme.foreground, 0.05)
            border.width: 1
            border.color: win.hairline

            Label {
                anchors.centerIn: parent
                font.pixelSize: 28
                font.bold: true
                font.family: "monospace"
                color: theme.accent
                text: backend.pairingCode !== "" ? backend.pairingCode : "…"
            }
        }

        footer: [
            BarButton {
                text: qsTr("Copy Code")
                icon: win.icons.copy
                enabled: backend.pairingCode !== ""
                primary: true
                onClicked: backend.copyPairingCode()
            },
            Item { Layout.fillWidth: true },
            BarButton {
                text: qsTr("Close")
                onClicked: codeDialog.close()
            }
        ]
    }

    // Delete confirmation modal
    ModalDialog {
        id: deleteDialog
        objectName: "deleteDialog"
        title: qsTr("Delete item?")
        cardWidth: 380
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: Qt.alpha(theme.foreground, 0.82)
            font.pixelSize: 13
            text: qsTr("Remove \"%1\" from your rmfakecloud library?").arg(backend.selectedItem.name || "")
        }

        footer: [
            Item { Layout.fillWidth: true },
            BarButton {
                text: qsTr("Cancel")
                onClicked: deleteDialog.close()
            },
            BarButton {
                text: qsTr("Delete")
                primary: true
                onClicked: {
                    backend.deleteSelected()
                    deleteDialog.close()
                }
            }
        ]
    }

    // Grouped keyboard shortcuts overlay
    HelpOverlay {
        id: help
        objectName: "help"
        anchors.fill: parent
        z: 30
        visible: win.helpVisible
        onDismissed: win.helpVisible = false
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true
        groups: [
            {
                title: qsTr("Navigation & Library"),
                items: [
                    { action: qsTr("Library / Live Mirror"), keys: "1 / 2" },
                    { action: qsTr("Filter library"), keys: "/" },
                    { action: qsTr("Select item"), keys: "↑ / ↓" },
                    { action: qsTr("Open folder"), keys: "⏎" },
                    { action: qsTr("Parent folder"), keys: "Backspace" },
                    { action: qsTr("Upload PDF or EPUB"), keys: "U" },
                    { action: qsTr("Create folder"), keys: "N" }
                ]
            },
            {
                title: qsTr("Viewer & Actions"),
                items: [
                    { action: qsTr("Previous / next page"), keys: "PgUp / PgDn" },
                    { action: qsTr("Zoom in / out / fit"), keys: "Ctrl+= / − / 0" },
                    { action: qsTr("Download selected PDF"), keys: "D" },
                    { action: qsTr("Delete selected item"), keys: "Del" },
                    { action: qsTr("Device pairing code"), keys: "C" },
                    { action: qsTr("Connect / settings"), keys: "G" },
                    { action: qsTr("Refresh / auto-mirror"), keys: "R / L" }
                ]
            }
        ]
    }
}
