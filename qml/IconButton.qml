import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Shapes

// Small button with a sign of the Windows 11 icon font. It is lit up under the mouse, and a click
// lights it up strongly and shrinks it, then fades back, so also a very short
// click can be seen
ToolButton {
    id: control

    // Character of the icon font "Segoe Fluent Icons"
    property string glyph: ""
    // Drawn sign for what the font does not have: SVG path in a square of 2048 units, as in the font
    property string drawing: ""
    // Explains the button to the mouse and to screen readers
    property string hint: ""
    // Colour of the sign
    property color glyphColor: Material.foreground

    // Strength of the click effect (1 = pressed, 0 = none)
    property real flash: 0

    implicitWidth: 40
    implicitHeight: 40
    padding: 0
    Accessible.name: hint
    ToolTip.visible: hovered && hint.length > 0
    ToolTip.delay: 600
    ToolTip.text: hint
    scale: 1 - 0.15 * flash

    onDownChanged: {
        if (down) {
            fade.stop()
            flash = 1
        } else {
            fade.start()
        }
    }

    NumberAnimation {
        id: fade
        target: control
        property: "flash"
        to: 0
        duration: 300
        easing.type: Easing.OutQuad
    }

    contentItem: Text {
        text: control.glyph
        textFormat: Text.PlainText
        font.family: "Segoe Fluent Icons"
        font.pixelSize: 17
        color: control.glyphColor
        opacity: control.enabled ? 1 : 0.35
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter

        Shape {
            anchors.centerIn: parent
            width: 17
            height: 17
            visible: control.drawing.length > 0
            preferredRendererType: Shape.CurveRenderer

            ShapePath {
                scale: Qt.size(17 / 2048, 17 / 2048)
                strokeWidth: -1
                fillColor: control.glyphColor
                fillRule: ShapePath.OddEvenFill
                PathSvg { path: control.drawing }
            }
        }
    }

    background: Rectangle {
        radius: 8
        color: control.Material.foreground
        opacity: Math.max(control.hovered && control.enabled ? 0.15 : 0, 0.45 * control.flash)
    }
}
