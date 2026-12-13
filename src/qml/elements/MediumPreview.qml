// SPDX-FileCopyrightText: 2024 Melvin Keskin <melvo@olomono.de>
// SPDX-FileCopyrightText: 2026 Filipe Azevedo <pasnox@gmail.com>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami

import im.kaidan.kaidan

ExtendedMessageContent {
	id: root

	property string name
	property string description
	property string size
	property url localFileUrl
	property int type
	property alias previewImage: previewImage
	property alias previewImageArea: previewImageArea
	property alias detailsArea: detailsArea
	property real minimumDetailsWidth: minimumWidth - detailsWidthLimitBase
	property real maximumDetailsWidth: maximumWidth - detailsWidthLimitBase
	readonly property real detailsWidthLimitBase: mainArea.leftPadding + previewImageArea.Layout.leftMargin + previewImageArea.width + contentArea.spacing + mainArea.rightPadding

	signal openMediaViewerRequested()

	contentArea.data: [
		Item {
			id: previewImageArea
			Layout.preferredWidth: Kirigami.Units.iconSizes.huge
			Layout.preferredHeight: Kirigami.Units.iconSizes.huge
			Layout.topMargin: Kirigami.Units.smallSpacing - mainArea.topPadding
			Layout.bottomMargin: Layout.topMargin
			Layout.leftMargin: Layout.topMargin

			RoundedImage {
				id: previewImage
				anchors.fill: parent
			}
		},

		ColumnLayout {
			id: detailsArea

			ColumnLayout {
				spacing: 0

				Controls.Label {
					text: nameTextMetrics.elidedText
					textFormat: Text.PlainText

					TextMetrics {
						id: nameTextMetrics
						text: root.name
						elide: Text.ElideMiddle
						elideWidth: root.maximumDetailsWidth
					}
				}

				ScalableText {
					text: root.size
					maximumLineCount: 1
					color: Kirigami.Theme.disabledTextColor
					scaleFactor: 0.9
				}
			}
		}
	]
}
