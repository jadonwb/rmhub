import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Grouped keyboard shortcut overlay modeled after Folio's HelpOverlay and Signed's Hotkeys.
Rectangle {
    id: overlay

    property var groups: []
    signal dismissed()

    color: Qt.rgba(0, 0, 0, 0.58)

    MouseArea {
        anchors.fill: parent
        onClicked: overlay.dismissed()
    }

    Rectangle {
        id: card
        anchors.centerIn: parent
        width: Math.min(parent.width - 48, Math.max(520, content.implicitWidth + 56))
        height: Math.min(parent.height - 48, content.implicitHeight + 48)
        color: theme.background
        border.width: 1
        border.color: Qt.alpha(theme.foreground, 0.16)
        radius: Math.max(6, theme.radius)

        MouseArea { anchors.fill: parent }

        ColumnLayout {
            id: content
            anchors.fill: parent
            anchors.margins: 24
            spacing: 18

            RowLayout {
                Layout.fillWidth: true
                Label {
                    Layout.fillWidth: true
                    text: qsTr("Keyboard shortcuts")
                    color: theme.foreground
                    font.pixelSize: 16
                    font.weight: Font.DemiBold
                }
                Label {
                    text: qsTr("Escape closes")
                    color: Qt.alpha(theme.foreground, 0.55)
                    font.pixelSize: 12
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 32

                Repeater {
                    model: overlay.groups
                    delegate: ColumnLayout {
                        id: groupCol
                        required property var modelData
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignTop
                        spacing: 6

                        Label {
                            Layout.bottomMargin: 4
                            text: groupCol.modelData.title
                            color: Qt.alpha(theme.foreground, 0.55)
                            font.pixelSize: 11
                            font.letterSpacing: 1.2
                            font.capitalization: Font.AllUppercase
                            font.weight: Font.DemiBold
                        }

                        Repeater {
                            model: groupCol.modelData.items
                            delegate: RowLayout {
                                id: rowItem
                                required property var modelData
                                Layout.fillWidth: true
                                Layout.preferredHeight: 24
                                spacing: 14

                                Label {
                                    Layout.fillWidth: true
                                    text: rowItem.modelData.action
                                    color: theme.foreground
                                    font.pixelSize: 13
                                    elide: Text.ElideRight
                                }

                                Rectangle {
                                    implicitWidth: Math.max(24, keyLbl.implicitWidth + 12)
                                    implicitHeight: 21
                                    radius: Math.min(4, theme.radius > 0 ? theme.radius : 3)
                                    color: Qt.alpha(theme.foreground, 0.06)
                                    border.width: 1
                                    border.color: Qt.alpha(theme.foreground, 0.18)

                                    Label {
                                        id: keyLbl
                                        anchors.centerIn: parent
                                        text: rowItem.modelData.keys
                                        color: theme.accent
                                        font.pixelSize: 11
                                        font.family: "monospace"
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
