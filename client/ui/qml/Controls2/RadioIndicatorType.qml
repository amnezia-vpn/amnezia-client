import QtQuick
import QtQuick.Shapes

import Style 1.0

Item {
    id: root

    property bool checked: false

    implicitWidth: 24
    implicitHeight: 24

    Shape {
        anchors.fill: parent

        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            fillColor: root.checked ? AmneziaStyle.color.bgBase : AmneziaStyle.color.transparent
            strokeWidth: 1
            strokeColor: root.checked ? AmneziaStyle.color.accentDark : AmneziaStyle.color.iconDefault

            Behavior on strokeColor {
                ColorAnimation { duration: 150 }
            }

            PathAngleArc {
                centerX: root.width / 2
                centerY: root.height / 2
                radiusX: centerX - 1
                radiusY: centerY - 1
                startAngle: 0
                sweepAngle: 360
            }
        }
    }

    SelectionGlowType {
        anchors.fill: parent

        source: dot
        visible: root.checked
        color: AmneziaStyle.color.accentLight
    }

    Shape {
        id: dot

        anchors.fill: parent
        visible: root.checked
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            fillColor: AmneziaStyle.color.accentLight
            strokeWidth: -1

            PathAngleArc {
                centerX: root.width / 2
                centerY: root.height / 2
                radiusX: 6
                radiusY: 6
                startAngle: 0
                sweepAngle: 360
            }
        }
    }
}
