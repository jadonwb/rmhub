import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1020
    height: 700
    minimumWidth: 720
    minimumHeight: 480
    visible: true
    title: "rmHub"
    color: theme.background

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft
    // 0 = Library detail pane, 1 = Live screen mirror pane
    property int mode: 0
    readonly property bool typing: searchField.activeFocus || loginDialog.opened
                                   || folderDialog.opened || codeDialog.opened || deleteDialog.opened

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

    // Keyboard shortcuts
    Shortcut { sequence: "?"; enabled: !win.typing; onActivated: help.opened ? help.close() : help.open() }
    Shortcut { sequence: "Q"; enabled: !win.typing && !help.opened; onActivated: Qt.quit() }
    Shortcut { sequence: "/"; enabled: !win.typing; onActivated: searchField.forceActiveFocus() }
    Shortcut { sequence: "Escape"; enabled: searchField.activeFocus; onActivated: { backend.searchQuery = ""; searchField.focus = false } }
    Shortcut { sequence: "Up"; enabled: !win.typing && !help.opened; onActivated: list.decrementCurrentIndex() }
    Shortcut { sequence: "Down"; enabled: !win.typing && !help.opened; onActivated: list.incrementCurrentIndex() }
    Shortcut { sequence: "Return"; enabled: !win.typing && !help.opened && list.count > 0; onActivated: backend.openItem(list.currentIndex) }
    Shortcut { sequence: "Backspace"; enabled: !win.typing && !help.opened && backend.canGoUp; onActivated: backend.goUp() }
    Shortcut { sequence: "R"; enabled: !win.typing && !help.opened; onActivated: win.mode === 1 ? backend.refreshStream() : backend.refresh() }
    Shortcut { sequence: "U"; enabled: !win.typing && !help.opened && backend.authenticated; onActivated: backend.uploadFileDialog() }
    Shortcut { sequence: "N"; enabled: !win.typing && !help.opened && backend.authenticated; onActivated: folderDialog.open() }
    Shortcut { sequence: "D"; enabled: !win.typing && !help.opened && backend.authenticated && !backend.selectedItem.isFolder && backend.selectedIndex >= 0; onActivated: backend.downloadSelectedDialog() }
    Shortcut { sequence: "A"; enabled: !win.typing && !help.opened; onActivated: win.mode === 1 ? backend.annotateStreamInSketch() : backend.annotateSelectedInSketch() }
    Shortcut { sequence: "C"; enabled: !win.typing && !help.opened && backend.authenticated; onActivated: { backend.requestPairingCode(); codeDialog.open() } }
    Shortcut { sequence: "M"; enabled: !win.typing && !help.opened; onActivated: { win.mode = win.mode === 0 ? 1 : 0; if (win.mode === 1 && backend.streamUrl !== "") backend.refreshStream() } }
    Shortcut { sequence: "G"; enabled: !win.typing && !help.opened; onActivated: loginDialog.open() }

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            // Top bar
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 54
                color: theme.colors.lighter_background || theme.background

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    spacing: 8

                    Button {
                        id: libTab
                        objectName: "libraryTab"
                        text: qsTr("Library")
                        flat: win.mode !== 0
                        highlighted: win.mode === 0
                        Material.roundedScale: theme.radius
                        focusPolicy: Qt.NoFocus
                        Layout.preferredHeight: 34
                        onClicked: win.mode = 0
                        contentItem: Label {
                            text: libTab.text
                            font.pixelSize: 13
                            font.bold: libTab.highlighted
                            color: libTab.highlighted ? theme.accentForeground : theme.foreground
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                    }

                    Button {
                        id: mirrorTab
                        objectName: "mirrorTab"
                        text: qsTr("Live Mirror")
                        flat: win.mode !== 1
                        highlighted: win.mode === 1
                        Material.roundedScale: theme.radius
                        focusPolicy: Qt.NoFocus
                        Layout.preferredHeight: 34
                        onClicked: {
                            win.mode = 1
                            if (backend.streamUrl !== "")
                                backend.refreshStream()
                        }
                        contentItem: Label {
                            text: mirrorTab.text
                            font.pixelSize: 13
                            font.bold: mirrorTab.highlighted
                            color: mirrorTab.highlighted ? theme.accentForeground : theme.foreground
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                    }

                    Item { Layout.fillWidth: true }

                    Button {
                        text: qsTr("Upload")
                        flat: true
                        enabled: backend.authenticated
                        Material.roundedScale: theme.radius
                        focusPolicy: Qt.NoFocus
                        Layout.preferredHeight: 34
                        onClicked: backend.uploadFileDialog()
                    }

                    Button {
                        text: qsTr("New Folder")
                        flat: true
                        enabled: backend.authenticated
                        Material.roundedScale: theme.radius
                        focusPolicy: Qt.NoFocus
                        Layout.preferredHeight: 34
                        onClicked: folderDialog.open()
                    }

                    Button {
                        text: qsTr("Pairing Code")
                        flat: true
                        enabled: backend.authenticated
                        Material.roundedScale: theme.radius
                        focusPolicy: Qt.NoFocus
                        Layout.preferredHeight: 34
                        onClicked: {
                            backend.requestPairingCode()
                            codeDialog.open()
                        }
                    }

                    Button {
                        id: connectBtn
                        objectName: "connectButton"
                        text: backend.authenticated ? qsTr("Connected") : qsTr("Connect")
                        highlighted: !backend.authenticated
                        flat: backend.authenticated
                        Material.roundedScale: theme.radius
                        focusPolicy: Qt.NoFocus
                        Layout.preferredHeight: 34
                        onClicked: loginDialog.open()
                        contentItem: Label {
                            text: connectBtn.text
                            font.pixelSize: 13
                            font.bold: connectBtn.highlighted
                            color: connectBtn.highlighted ? theme.accentForeground : theme.accent
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: theme.colors.selection || theme.foreground
                opacity: 0.3
            }

            // Error banner
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: backend.errorText !== "" ? 38 : 0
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
                    Button {
                        text: qsTr("Dismiss")
                        flat: true
                        Material.roundedScale: theme.radius
                        focusPolicy: Qt.NoFocus
                        onClicked: backend.clearError()
                        contentItem: Label {
                            text: qsTr("Dismiss")
                            color: "white"
                            font.pixelSize: 12
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                    }
                }
            }

            // Main content area
            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 0

                // Left pane: navigation & document list
                Rectangle {
                    Layout.preferredWidth: 330
                    Layout.fillHeight: true
                    color: theme.colors.lighter_background || theme.background

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 8

                        // Breadcrumb + Up button
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            Button {
                                visible: backend.canGoUp
                                text: "←"
                                flat: true
                                Material.roundedScale: theme.radius
                                focusPolicy: Qt.NoFocus
                                Layout.preferredWidth: 32
                                Layout.preferredHeight: 30
                                onClicked: backend.goUp()
                            }

                            Label {
                                Layout.fillWidth: true
                                text: backend.breadcrumb
                                font.pixelSize: 13
                                font.bold: true
                                elide: Text.ElideLeft
                            }

                            Button {
                                text: qsTr("Refresh")
                                flat: true
                                enabled: backend.authenticated && !backend.busy
                                Material.roundedScale: theme.radius
                                focusPolicy: Qt.NoFocus
                                Layout.preferredHeight: 30
                                onClicked: backend.refresh()
                            }
                        }

                        // Filter input
                        TextField {
                            id: searchField
                            objectName: "searchField"
                            Layout.fillWidth: true
                            placeholderText: qsTr("Filter notebooks and PDFs")
                            text: backend.searchQuery
                            onTextEdited: backend.searchQuery = text
                        }

                        // List container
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
                                    required property int index
                                    required property var modelData
                                    width: ListView.view.width
                                    height: 48
                                    radius: Math.min(4, theme.radius)
                                    color: ListView.isCurrentItem ? (theme.colors.selection || "#2e3440") : "transparent"

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 10
                                        anchors.rightMargin: 10
                                        spacing: 8

                                        Rectangle {
                                            Layout.preferredWidth: 44
                                            Layout.preferredHeight: 22
                                            radius: Math.min(4, theme.radius)
                                            color: modelData.isFolder ? theme.accent : (theme.colors.selection || theme.background)
                                            Label {
                                                anchors.centerIn: parent
                                                font.pixelSize: 10
                                                font.bold: true
                                                color: modelData.isFolder ? theme.accentForeground : theme.foreground
                                                text: modelData.isFolder ? qsTr("DIR")
                                                    : (modelData.docType === "pdf" ? "PDF"
                                                       : (modelData.docType === "epub" ? "EPUB" : qsTr("NOTE")))
                                            }
                                        }

                                        Label {
                                            Layout.fillWidth: true
                                            text: modelData.name
                                            elide: Text.ElideRight
                                            font.pixelSize: 13
                                        }
                                    }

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
                                color: theme.colors.muted || theme.foreground
                                text: !backend.authenticated
                                    ? qsTr("Press G to connect to your rmfakecloud server")
                                    : (backend.searchQuery !== ""
                                       ? qsTr("No matching documents")
                                       : qsTr("Folder is empty. Press U to upload a PDF or EPUB."))
                            }
                        }

                        Label {
                            Layout.fillWidth: true
                            font.pixelSize: 12
                            color: theme.colors.muted || theme.foreground
                            elide: Text.ElideRight
                            text: backend.statusText !== ""
                                ? backend.statusText
                                : (backend.authenticated
                                   ? qsTr("%Ln documents synced", "", backend.totalDocuments)
                                   : qsTr("Not connected"))
                        }
                    }
                }

                Rectangle {
                    Layout.preferredWidth: 1
                    Layout.fillHeight: true
                    color: theme.colors.selection || theme.foreground
                    opacity: 0.3
                }

                // Right pane: StackLayout (0 = item detail, 1 = live screen mirror)
                StackLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    currentIndex: win.mode

                    // Page 0: Document details & actions
                    Item {
                        ColumnLayout {
                            anchors.fill: parent
                            anchors.margins: 32
                            spacing: 16
                            visible: backend.selectedIndex >= 0

                            Label {
                                Layout.fillWidth: true
                                text: backend.selectedItem.name || ""
                                font.pixelSize: 26
                                font.bold: true
                                wrapMode: Text.Wrap
                            }

                            RowLayout {
                                spacing: 20
                                Label {
                                    text: qsTr("Type: %1").arg(backend.selectedItem.docType || "")
                                    color: theme.colors.dark_foreground || theme.foreground
                                }
                                Label {
                                    visible: !backend.selectedItem.isFolder
                                    text: qsTr("Size: %1").arg(win.formatSize(backend.selectedItem.sizeBytes))
                                    color: theme.colors.dark_foreground || theme.foreground
                                }
                                Label {
                                    visible: (backend.selectedItem.lastModified || "") !== ""
                                    text: qsTr("Modified: %1").arg(backend.selectedItem.lastModified || "")
                                    color: theme.colors.dark_foreground || theme.foreground
                                }
                            }

                            RowLayout {
                                spacing: 10
                                Layout.topMargin: 8

                                Button {
                                    id: openFolderBtn
                                    visible: !!backend.selectedItem.isFolder
                                    text: qsTr("Open Folder")
                                    highlighted: true
                                    Material.roundedScale: theme.radius
                                    focusPolicy: Qt.NoFocus
                                    onClicked: backend.openItem(backend.selectedIndex)
                                    contentItem: Label {
                                        text: openFolderBtn.text
                                        color: theme.accentForeground
                                        font.bold: true
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                }

                                Button {
                                    id: downloadBtn
                                    visible: !backend.selectedItem.isFolder
                                    text: qsTr("Download PDF")
                                    highlighted: true
                                    Material.roundedScale: theme.radius
                                    focusPolicy: Qt.NoFocus
                                    onClicked: backend.downloadSelectedDialog()
                                    contentItem: Label {
                                        text: downloadBtn.text
                                        color: theme.accentForeground
                                        font.bold: true
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                }

                                Button {
                                    visible: !backend.selectedItem.isFolder
                                    text: qsTr("Annotate in Sketch")
                                    flat: true
                                    Material.roundedScale: theme.radius
                                    focusPolicy: Qt.NoFocus
                                    onClicked: backend.annotateSelectedInSketch()
                                }

                                Button {
                                    text: qsTr("Delete")
                                    flat: true
                                    Material.roundedScale: theme.radius
                                    focusPolicy: Qt.NoFocus
                                    onClicked: deleteDialog.open()
                                }
                            }

                            Item { Layout.fillHeight: true }
                        }

                        // Empty detail state
                        ColumnLayout {
                            anchors.centerIn: parent
                            spacing: 14
                            visible: backend.selectedIndex < 0

                            Label {
                                Layout.alignment: Qt.AlignHCenter
                                font.pixelSize: 20
                                text: backend.authenticated
                                    ? qsTr("Select a document or upload a PDF")
                                    : qsTr("Connect to your rmfakecloud server")
                            }

                            Button {
                                id: emptyCta
                                Layout.alignment: Qt.AlignHCenter
                                visible: !backend.authenticated
                                text: qsTr("Connect")
                                highlighted: true
                                Material.roundedScale: theme.radius
                                focusPolicy: Qt.NoFocus
                                onClicked: loginDialog.open()
                                contentItem: Label {
                                    text: emptyCta.text
                                    color: theme.accentForeground
                                    font.bold: true
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                }
                            }
                        }
                    }

                    // Page 1: Live Mirror (goMarkableStream)
                    Item {
                        ColumnLayout {
                            anchors.fill: parent
                            anchors.margins: 20
                            spacing: 12

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8

                                Label {
                                    Layout.fillWidth: true
                                    font.pixelSize: 16
                                    font.bold: true
                                    elide: Text.ElideRight
                                    text: backend.streamUrl !== ""
                                        ? qsTr("Live Mirror — %1").arg(backend.streamUrl)
                                        : qsTr("Live Mirror (not configured)")
                                }

                                Switch {
                                    text: qsTr("Auto-refresh")
                                    checked: backend.liveMirror
                                    enabled: backend.streamUrl !== ""
                                    focusPolicy: Qt.NoFocus
                                    onToggled: backend.liveMirror = checked
                                }

                                Button {
                                    text: qsTr("Refresh")
                                    flat: true
                                    enabled: backend.streamUrl !== "" && !backend.streamLoading
                                    Material.roundedScale: theme.radius
                                    focusPolicy: Qt.NoFocus
                                    onClicked: backend.refreshStream()
                                }

                                Button {
                                    text: qsTr("Copy PNG")
                                    flat: true
                                    enabled: backend.streamImageUrl.toString() !== ""
                                    Material.roundedScale: theme.radius
                                    focusPolicy: Qt.NoFocus
                                    onClicked: backend.copyStreamImage()
                                }

                                Button {
                                    id: annotateStreamBtn
                                    text: qsTr("Annotate in Sketch")
                                    highlighted: true
                                    enabled: backend.streamImageUrl.toString() !== ""
                                    Material.roundedScale: theme.radius
                                    focusPolicy: Qt.NoFocus
                                    onClicked: backend.annotateStreamInSketch()
                                    contentItem: Label {
                                        text: annotateStreamBtn.text
                                        color: theme.accentForeground
                                        font.bold: true
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                }
                            }

                            Item {
                                Layout.fillWidth: true
                                Layout.fillHeight: true

                                Image {
                                    anchors.fill: parent
                                    fillMode: Image.PreserveAspectFit
                                    cache: false
                                    smooth: true
                                    source: backend.streamImageUrl
                                    visible: backend.streamImageUrl.toString() !== ""
                                }

                                Label {
                                    anchors.centerIn: parent
                                    visible: backend.streamImageUrl.toString() === ""
                                    color: theme.colors.muted || theme.foreground
                                    text: backend.streamUrl === ""
                                        ? qsTr("Set a goMarkableStream URL in Connection settings (G).")
                                        : qsTr("Press R to grab a live frame from your tablet.")
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // Connection / Login dialog
    Dialog {
        id: loginDialog
        objectName: "loginDialog"
        anchors.centerIn: Overlay.overlay
        modal: true
        title: qsTr("Connect to rmfakecloud")
        Material.roundedScale: theme.radius
        background: Rectangle {
            color: theme.background
            border.color: theme.colors.selection
            radius: theme.radius
        }
        standardButtons: Dialog.Ok | Dialog.Cancel

        onOpened: {
            serverField.text = backend.serverUrl
            userField.text = backend.username
            passField.text = ""
            streamField.text = backend.streamUrl
            if (serverField.text === "")
                serverField.forceActiveFocus()
            else if (userField.text === "")
                userField.forceActiveFocus()
            else
                passField.forceActiveFocus()
        }

        onAccepted: backend.login(serverField.text, userField.text, passField.text, streamField.text)

        ColumnLayout {
            spacing: 12
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            TextField {
                id: serverField
                Layout.preferredWidth: 380
                placeholderText: qsTr("Server URL (e.g. https://cloud.example.ts.net:8443)")
                onAccepted: userField.forceActiveFocus()
            }

            TextField {
                id: userField
                Layout.preferredWidth: 380
                placeholderText: qsTr("Username")
                onAccepted: passField.forceActiveFocus()
            }

            TextField {
                id: passField
                Layout.preferredWidth: 380
                placeholderText: qsTr("Password")
                echoMode: TextInput.Password
                onAccepted: loginDialog.accept()
            }

            TextField {
                id: streamField
                Layout.preferredWidth: 380
                placeholderText: qsTr("Optional goMarkableStream URL (e.g. https://10.11.99.1:2001)")
                onAccepted: loginDialog.accept()
            }

            Button {
                visible: backend.authenticated
                text: qsTr("Sign Out")
                flat: true
                Material.roundedScale: theme.radius
                onClicked: {
                    backend.logout()
                    loginDialog.close()
                }
            }
        }
    }

    // New folder dialog
    Dialog {
        id: folderDialog
        objectName: "folderDialog"
        anchors.centerIn: Overlay.overlay
        modal: true
        title: qsTr("New Folder")
        Material.roundedScale: theme.radius
        background: Rectangle {
            color: theme.background
            border.color: theme.colors.selection
            radius: theme.radius
        }
        standardButtons: Dialog.Ok | Dialog.Cancel
        onOpened: { folderField.text = ""; folderField.forceActiveFocus() }
        onAccepted: if (folderField.text.trim() !== "") backend.createFolder(folderField.text)

        ColumnLayout {
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            TextField {
                id: folderField
                Layout.preferredWidth: 320
                placeholderText: qsTr("Folder name")
                onAccepted: folderDialog.accept()
            }
        }
    }

    // Pairing code dialog
    Dialog {
        id: codeDialog
        objectName: "codeDialog"
        anchors.centerIn: Overlay.overlay
        modal: true
        title: qsTr("Device Pairing Code")
        Material.roundedScale: theme.radius
        background: Rectangle {
            color: theme.background
            border.color: theme.colors.selection
            radius: theme.radius
        }
        standardButtons: Dialog.Close

        ColumnLayout {
            spacing: 12
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            Label {
                Layout.preferredWidth: 320
                wrapMode: Text.Wrap
                text: qsTr("Enter this one-time code on your tablet or rmapi client:")
            }

            Label {
                Layout.alignment: Qt.AlignHCenter
                font.pixelSize: 28
                font.bold: true
                color: theme.accent
                text: backend.pairingCode !== "" ? backend.pairingCode : "…"
            }

            Button {
                Layout.alignment: Qt.AlignHCenter
                text: qsTr("Copy Code")
                enabled: backend.pairingCode !== ""
                flat: true
                Material.roundedScale: theme.radius
                onClicked: backend.copyPairingCode()
            }
        }
    }

    // Delete confirmation dialog
    Dialog {
        id: deleteDialog
        objectName: "deleteDialog"
        anchors.centerIn: Overlay.overlay
        modal: true
        title: qsTr("Delete item?")
        Material.roundedScale: theme.radius
        background: Rectangle {
            color: theme.background
            border.color: theme.colors.selection
            radius: theme.radius
        }
        standardButtons: Dialog.Ok | Dialog.Cancel
        onAccepted: backend.deleteSelected()

        ColumnLayout {
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            Label {
                Layout.preferredWidth: 320
                wrapMode: Text.Wrap
                text: qsTr("Remove \"%1\" from your rmfakecloud library?").arg(backend.selectedItem.name || "")
            }
        }
    }

    // Shortcut overlay
    Popup {
        id: help
        objectName: "help"
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        padding: 24
        background: Rectangle {
            color: theme.background
            border.color: theme.colors.selection
            radius: theme.radius
        }

        ColumnLayout {
            spacing: 8
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            Repeater {
                model: [
                    { keys: "G", action: qsTr("Connect / sign in") },
                    { keys: "/", action: qsTr("Filter documents") },
                    { keys: "Up / Down", action: qsTr("Select item") },
                    { keys: "Return", action: qsTr("Open folder or download PDF") },
                    { keys: "Backspace", action: qsTr("Go to parent folder") },
                    { keys: "U", action: qsTr("Upload PDF or EPUB") },
                    { keys: "N", action: qsTr("Create folder") },
                    { keys: "D", action: qsTr("Download selected PDF") },
                    { keys: "A", action: qsTr("Annotate in Sketch") },
                    { keys: "C", action: qsTr("Generate device pairing code") },
                    { keys: "M", action: qsTr("Toggle Library / Live Mirror") },
                    { keys: "R", action: qsTr("Refresh") },
                    { keys: "?", action: qsTr("Show or hide the shortcuts") },
                    { keys: "Q", action: qsTr("Quit") }
                ]
                delegate: RowLayout {
                    required property var modelData
                    spacing: 24

                    Label {
                        Layout.preferredWidth: 110
                        text: modelData.keys
                        color: theme.accent
                        font.bold: true
                    }
                    Label { text: modelData.action }
                }
            }
        }
    }
}
