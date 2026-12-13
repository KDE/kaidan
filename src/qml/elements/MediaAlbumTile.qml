// SPDX-FileCopyrightText: 2026 Linus Jahn <lnj@kaidan.im>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Effects
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami

import im.kaidan.kaidan

/**
 * Image or video cropped to the size of a MediaAlbum tile.
 */
Rectangle {
	id: root

	property var file
	property Item message
	readonly property bool previewAvailable: file.locallyAvailable || file.hasThumbnail
	readonly property bool dimensionsKnown: file.dimensions.width > 0 && file.dimensions.height > 0
	readonly property bool highlighted: mouseArea.containsMouse || message.contextMenu?.file === file
	readonly property real indicatorSize: Math.min(Kirigami.Units.iconSizes.huge, width / 2, height / 2)
	// Loading the image itself in the needed size results in a higher quality than generated previews.
	readonly property bool _directImageLoading: file.locallyAvailable && file.type === Enums.MessageType.MessageImage && !_directImageLoadingFailed
	property bool _directImageLoadingFailed: false

	signal openMediaViewerRequested()
	signal previewAspectRatioDetermined(aspectRatio: real)

	color: Qt.darker(secondaryBackgroundColor, 1.1)

	Image {
		source: {
			if (!root.previewAvailable) {
				return ""
			}

			if (root._directImageLoading) {
				return root.file.localFileUrl
			}

			return ImageProvider.generatedFileImageUrl(root.file)
		}
		asynchronous: true
		autoTransform: true
		fillMode: Image.PreserveAspectCrop
		retainWhileLoading: true
		sourceSize.width: width
		sourceSize.height: height
		opacity: status === Image.Ready ? 1 : 0
		anchors.fill: parent
		layer.enabled: !root.file.locallyAvailable && root.file.hasThumbnail && GraphicsInfo.api !== GraphicsInfo.Software
		layer.effect: MultiEffect {
			blurEnabled: true
			blur: 1
			blurMax: 32
			autoPaddingEnabled: false
		}
		onStatusChanged: {
			if (status === Image.Error && root._directImageLoading) {
				root._directImageLoadingFailed = true
			} else if (status === Image.Ready && !root.dimensionsKnown && implicitWidth > 0 && implicitHeight > 0) {
				root.previewAspectRatioDetermined(implicitWidth / implicitHeight)
			}
		}

		Behavior on opacity {
			NumberAnimation {}
		}
	}

	Kirigami.Icon {
		source: root.file.mimeTypeIcon
		visible: !root.previewAvailable && !transferProgressBar.visible
		width: root.indicatorSize
		height: width
		anchors.centerIn: parent
	}

	Rectangle {
		id: highlightDarkening
		color: "black"
		opacity: root.highlighted ? 0.2 : 0
		anchors.fill: parent

		Behavior on opacity {
			NumberAnimation {}
		}
	}

	VideoPlayIndicator {
		visible: root.file.type === Enums.MessageType.MessageVideo && !transferProgressBar.shown
		width: Math.min(implicitWidth, root.width / 2, root.height / 2)
		anchors.centerIn: parent
	}

	MediumTransferProgressBar {
		id: transferProgressBar
		file: root.file
		deliveryState: root.message.deliveryState
		opacity: shown ? (root.highlighted ? 0.9 : 0.7) : 0
		visible: opacity
		width: root.indicatorSize
		height: width
		anchors.centerIn: parent
	}

	Rectangle {
		id: pendingDownloadSizeBadge
		visible: !root.file.locallyAvailable && sizeText.text && width < root.width
		width: sizeText.implicitWidth + Kirigami.Units.smallSpacing * 2
		height: sizeText.implicitHeight + Kirigami.Units.smallSpacing
		radius: height / 2
		color: Qt.rgba(0, 0, 0, 0.5)
		anchors {
			left: parent.left
			bottom: parent.bottom
			margins: Kirigami.Units.smallSpacing
		}

		ScalableText {
			id: sizeText
			text: root.file.formattedSize
			color: "white"
			scaleFactor: 0.8
			maximumLineCount: 1
			anchors.centerIn: parent
		}
	}

	MouseArea {
		id: mouseArea
		hoverEnabled: true
		acceptedButtons: Qt.LeftButton | Qt.RightButton
		cursorShape: Qt.PointingHandCursor
		anchors.fill: parent
		onClicked: (event) => {
			if (event.button === Qt.RightButton) {
				root.message.showContextMenu(this, root.file)
				return
			}

			const fileSharingController = root.message.chatController.account.fileSharingController
			const chatJid = root.message.chatController.jid

			if (root.file.transferState === File.TransferState.Pending || root.file.transferState === File.TransferState.Transferring) {
				fileSharingController.cancelTransfer(chatJid, root.message.msgId, root.file)
			} else if (!root.file.locallyAvailable) {
				fileSharingController.downloadFile(chatJid, root.message.msgId, root.file)
			} else if (transferProgressBar.fileUploadNeeded) {
				fileSharingController.sendFile(chatJid, root.message.msgId, root.file, root.message.isEncrypted)
			} else {
				root.openMediaViewerRequested()
			}
		}
		onPressAndHold: root.message.showContextMenu(this, root.file)
	}
}
