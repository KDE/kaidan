// SPDX-FileCopyrightText: 2026 Linus Jahn <lnj@kaidan.im>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Shapes
import org.kde.kirigami as Kirigami

Rectangle {
	implicitWidth: Kirigami.Units.gridUnit * 2.5
	height: width
	radius: width / 2
	color: Qt.rgba(0, 0, 0, 0.45)

	Shape {
		id: triangle

		readonly property real triangleHeight: parent.width * 0.38
		readonly property real triangleWidth: triangleHeight * 0.9

		width: triangleWidth
		height: triangleHeight
		preferredRendererType: Shape.CurveRenderer
		anchors.centerIn: parent
		// optical centering of the triangle
		anchors.horizontalCenterOffset: triangleWidth / 8

		ShapePath {
			fillColor: "white"
			strokeColor: "white"
			strokeWidth: triangle.triangleHeight / 8
			joinStyle: ShapePath.RoundJoin
			startX: 0
			startY: 0

			PathLine { x: triangle.triangleWidth; y: triangle.triangleHeight / 2 }
			PathLine { x: 0; y: triangle.triangleHeight }
			PathLine { x: 0; y: 0 }
		}
	}
}
