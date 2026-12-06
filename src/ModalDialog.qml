import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Single-surface Omarchy modal overlay (dimmed scrim + crisp bordered card)
// with zero Material header/footer chrome overhang.
Item {
    id: modal

    property string title: ""
    property int cardWidth: 420
    property bool opened: false
    default property alias content: body.data
    property alias footer: footerRow.data

    signal aboutToShow()
    signal dismissed()

    function open() {
        aboutToShow()
        opened = true
    }

    function close() {
        if (!opened)
            return
        opened = false
        if (Window.window && Window.window.contentItem)
            Window.window.contentItem.forceActiveFocus()
        dismissed()
    }

    anchors.fill: parent
    visible: opened
    z: 20

    Rectangle {
        anchors.fill: parent
        color: Qt.rgba(0, 0, 0, theme.light ? 0.34 : 0.58)
    }

    MouseArea {
        anchors.fill: parent
        onClicked: modal.close()
    }

    Rectangle {
        id: card
        anchors.centerIn: parent
        width: Math.min(modal.cardWidth, parent.width - 32)
        implicitHeight: layout.implicitHeight + 44
        height: Math.min(implicitHeight, parent.height - 32)
        radius: Math.max(6, theme.radius)
        color: theme.background
        border.width: 1
        border.color: Qt.alpha(theme.foreground, 0.16)

        MouseArea { anchors.fill: parent }

        ColumnLayout {
            id: layout
            anchors.fill: parent
            anchors.margins: 22
            spacing: 16

            Label {
                Layout.fillWidth: true
                text: modal.title
                color: theme.foreground
                font.pixelSize: 16
                font.weight: Font.DemiBold
                elide: Text.ElideRight
            }

            ColumnLayout {
                id: body
                Layout.fillWidth: true
                spacing: 12
            }

            RowLayout {
                id: footerRow
                Layout.fillWidth: true
                Layout.topMargin: 4
                spacing: 8
            }
        }
    }
}
