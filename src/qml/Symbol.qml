import QtQuick
import QtQuick.Shapes

// An icon from the outline of an SVG, 24 by 24 units, in one color.
Item {
    id: symbol

    required property string path
    required property color color

    Shape {
        width: 24
        height: 24
        scale: symbol.width / width
        transformOrigin: Item.TopLeft
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            fillColor: symbol.color
            strokeWidth: -1

            PathSvg {
                path: symbol.path
            }
        }
    }
}
