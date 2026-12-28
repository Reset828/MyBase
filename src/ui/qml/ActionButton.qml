import QtQuick 2.15
import QtQuick.Controls 2.15
import "."

Button {
    id: control

    property bool primary: false
    property bool outlined: false
    property bool destructive: false
    property string hint: text
    readonly property bool compact: display === AbstractButton.IconOnly
    readonly property bool dangerHover: destructive && (hovered || down)

    hoverEnabled: true
    horizontalPadding: compact ? 8 : (primary || outlined ? 16 : 10)
    verticalPadding: 6
    spacing: 7
    icon.width: 18
    icon.height: 18
    font.family: Theme.font
    font.pixelSize: 13
    font.weight: primary ? Font.DemiBold : Font.Normal
    palette.buttonText: primary ? Theme.paper : dangerHover ? Theme.danger
                         : hovered || outlined ? Theme.accent : Theme.ink
    opacity: enabled ? 1 : 0.45
    Accessible.name: text
    ToolTip.visible: hovered && (compact || hint !== text)
    ToolTip.delay: 550
    ToolTip.text: hint

    background: Rectangle {
        implicitHeight: 36
        radius: 8
        color: {
            if (control.primary)
                return control.down ? Theme.accentPressed : control.hovered ? Theme.accentHover : Theme.accent
            if (control.dangerHover)
                return "#FCEDEC"
            if (control.down)
                return Theme.selected
            return control.hovered ? Theme.hover : Theme.paper
        }
        border.width: control.visualFocus ? 2 : control.outlined ? 1 : 0
        border.color: control.visualFocus ? (control.primary ? "#73BFAE" : Theme.accent) : Theme.line
        Behavior on color { ColorAnimation { duration: 100 } }
    }
}
