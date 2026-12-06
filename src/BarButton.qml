import QtQuick
import QtQuick.Controls
import QtQuick.Shapes

// Flat Omarchy top-bar button inspired by Signed's BarButton:
// optional 24x24 stroked SVG icon, label, and subtle inline keycap hint.
Rectangle {
    id: button

    property string text: ""
    property string icon: ""
    property string key: ""
    property bool primary: false
    property bool active: false
    property bool compact: false
    signal clicked()

    readonly property color idleBg: primary
        ? theme.accent
        : (active ? Qt.alpha(theme.accent, theme.light ? 0.16 : 0.22) : "transparent")
    readonly property color hoverBg: primary
        ? Qt.darker(theme.accent, 1.08)
        : (active ? Qt.alpha(theme.accent, theme.light ? 0.22 : 0.28) : Qt.alpha(theme.foreground, 0.08))
    readonly property color fgColor: primary
        ? theme.accentForeground
        : (active ? theme.accent : theme.foreground)

    implicitWidth: row.implicitWidth + (compact ? 14 : 20)
    implicitHeight: 32
    radius: Math.min(6, theme.radius > 0 ? theme.radius : 4)
    color: (hover.hovered && enabled) ? hoverBg : idleBg
    border.width: active && !primary ? 1 : 0
    border.color: active && !primary ? Qt.alpha(theme.accent, 0.7) : "transparent"
    opacity: enabled ? 1.0 : 0.38

    HoverHandler {
        id: hover
        cursorShape: button.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
    }
    TapHandler {
        enabled: button.enabled
        onTapped: button.clicked()
    }

    Row {
        id: row
        anchors.centerIn: parent
        spacing: button.compact ? 5 : 7

        Shape {
            visible: button.icon !== ""
            width: 15
            height: 15
            anchors.verticalCenter: parent.verticalCenter
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                scale: Qt.size(15 / 24, 15 / 24)
                strokeColor: button.fgColor
                strokeWidth: 2
                fillColor: "transparent"
                capStyle: ShapePath.RoundCap
                joinStyle: ShapePath.RoundJoin
                PathSvg { path: button.icon }
            }
        }

        Label {
            visible: button.text !== ""
            anchors.verticalCenter: parent.verticalCenter
            text: button.text
            color: button.fgColor
            font.pixelSize: 13
            font.weight: (button.primary || button.active) ? Font.DemiBold : Font.Normal
        }

        Label {
            visible: button.key !== ""
            anchors.verticalCenter: parent.verticalCenter
            text: button.key
            color: button.primary
                ? Qt.alpha(theme.accentForeground, 0.65)
                : Qt.alpha(theme.foreground, 0.45)
            font.pixelSize: 11
            font.family: "monospace"
        }
    }
}
