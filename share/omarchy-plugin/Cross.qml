import QtQuick
import QtQuick.Shapes

// The cross of Nepsis's own icon, in one color. The character ☦ won't do: the
// emoji font claims it, and makes a purple sign of it.
Shape {
    id: root

    property color color: "white"

    width: 28
    height: 38
    preferredRendererType: Shape.CurveRenderer

    ShapePath {
        strokeColor: root.color
        strokeWidth: 4
        fillColor: "transparent"
        capStyle: ShapePath.RoundCap
        PathSvg {
            path: "M14 2 V36 M8 7 H20 M2 15 H26 M7 26 L21 30"
        }
    }
}
