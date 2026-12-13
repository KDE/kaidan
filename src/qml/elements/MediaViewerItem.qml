// SPDX-FileCopyrightText: 2026 Linus Jahn <lnj@kaidan.im>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Effects
import QtQuick.Layouts
import QtQuick.Controls as Controls
import QtMultimedia as Multimedia
import org.kde.kirigami as Kirigami

import im.kaidan.kaidan

/**
 * Medium of MediaViewer that can be zoomed, panned and dragged vertically to dismiss the viewer.
 */
Item {
	id: root

	property var file
	property var message
	property ChatController chatController
	property bool isCurrent
	property real fitMargin: 0
	readonly property bool isImage: file.type === Enums.MessageType.MessageImage
	readonly property bool isVideo: file.type === Enums.MessageType.MessageVideo
	readonly property bool isVisual: isImage || isVideo
	readonly property bool videoPlayable: isVideo && file.locallyAvailable
	readonly property bool zoomable: isImage && file.locallyAvailable
	readonly property alias videoOutput: videoOutput
	readonly property bool zoomed: zoom > 1.001
	readonly property real maximumZoom: 8
	property real zoom: 1
	property real offsetX: 0
	property real offsetY: 0
	property real dismissOffset: 0
	readonly property real dismissProgress: Math.min(1, Math.abs(dismissOffset) / (height / 3))
	readonly property bool _dimensionsKnown: file.dimensions.width > 0 && file.dimensions.height > 0
	readonly property real _naturalWidth: _dimensionsKnown ? file.dimensions.width : Math.max(1, image.implicitWidth)
	readonly property real _naturalHeight: _dimensionsKnown ? file.dimensions.height : Math.max(1, image.implicitHeight)
	readonly property real _fitScale: {
		const scale = Math.min((width - fitMargin * 2) / _naturalWidth, (height - fitMargin * 2) / _naturalHeight)
		const enlargingWouldBlur = zoomable && _dimensionsKnown
		return enlargingWouldBlur ? Math.min(scale, 1) : scale
	}
	readonly property bool _directImageLoading: zoomable && !_directImageLoadingFailed
	property bool _directImageLoadingFailed: false
	property bool _highResolutionNeeded: false

	signal backgroundTapped()
	signal mediumTapped()
	signal dismissRequested()

	clip: true

	onIsCurrentChanged: {
		if (!isCurrent) {
			resetZoom()
		}
	}
	onWidthChanged: clampOffsets()
	onHeightChanged: clampOffsets()

	Item {
		id: medium
		visible: root.isVisual
		width: root._naturalWidth * root._fitScale
		height: root._naturalHeight * root._fitScale
		x: (root.width - width) / 2 + root.offsetX
		y: (root.height - height) / 2 + root.offsetY + root.dismissOffset
		scale: root.zoom
		transformOrigin: Item.Center

		Image {
			id: image
			source: {
				if (!root.file.locallyAvailable && !root.file.hasThumbnail) {
					return ""
				}

				if (root._directImageLoading) {
					return root.file.localFileUrl
				}

				return ImageProvider.generatedFileImageUrl(root.file)
			}
			sourceSize: {
				if (!root._dimensionsKnown) {
					return Qt.size(Math.ceil(root.width), Math.ceil(root.height))
				}

				if (root._highResolutionNeeded) {
					return Qt.size(4096, 4096)
				}

				return Qt.size(Math.ceil(medium.width), Math.ceil(medium.height))
			}
			asynchronous: true
			autoTransform: true
			retainWhileLoading: true
			smooth: true
			mipmap: root.zoom < 1
			anchors.fill: parent
			layer.enabled: !root.file.locallyAvailable && root.file.hasThumbnail && GraphicsInfo.api !== GraphicsInfo.Software
			layer.effect: MultiEffect {
				blurEnabled: true
				blur: 1
				blurMax: 48
				autoPaddingEnabled: false
			}
			onStatusChanged: {
				if (status === Image.Error && root._directImageLoading) {
					root._directImageLoadingFailed = true
				}
			}
		}

		Multimedia.VideoOutput {
			id: videoOutput
			visible: root.videoPlayable && root.isCurrent
			fillMode: Multimedia.VideoOutput.PreserveAspectFit
			endOfStreamPolicy: Multimedia.VideoOutput.KeepLastFrame
			anchors.fill: parent
		}
	}

	VideoPlayIndicator {
		visible: root.videoPlayable && !root.isCurrent
		width: Kirigami.Units.gridUnit * 3.5
		anchors.centerIn: medium
	}

	ColumnLayout {
		id: nonVisualFileDetails
		visible: !root.isVisual
		spacing: Kirigami.Units.largeSpacing
		width: Math.min(root.width - Kirigami.Units.gridUnit * 2, Kirigami.Units.gridUnit * 20)
		anchors.centerIn: parent
		anchors.verticalCenterOffset: root.dismissOffset

		Kirigami.Icon {
			source: root.file.mimeTypeIcon
			visible: !transferProgressBar.visible
			Layout.preferredWidth: Kirigami.Units.iconSizes.enormous * 2
			Layout.preferredHeight: Layout.preferredWidth
			Layout.alignment: Qt.AlignHCenter
		}

		Item {
			visible: transferProgressBar.visible
			Layout.preferredWidth: Kirigami.Units.iconSizes.enormous * 2
			Layout.preferredHeight: Layout.preferredWidth
			Layout.alignment: Qt.AlignHCenter
		}

		Kirigami.Heading {
			text: root.file.name
			level: 3
			wrapMode: Text.Wrap
			horizontalAlignment: Text.AlignHCenter
			Layout.fillWidth: true
		}

		Controls.Label {
			text: root.file.formattedSize
			color: Kirigami.Theme.disabledTextColor
			horizontalAlignment: Text.AlignHCenter
			Layout.fillWidth: true
		}

		Controls.Button {
			text: qsTr("Open externally")
			icon.name: "document-open-symbolic"
			visible: root.file.locallyAvailable && root.file.type !== Enums.MessageType.MessageAudio
			Layout.alignment: Qt.AlignHCenter
			onClicked: Qt.openUrlExternally(root.file.localFileUrl)
		}
	}

	MediumTransferProgressBar {
		id: transferProgressBar
		file: root.file
		deliveryState: root.message.deliveryState
		visible: shown
		width: Kirigami.Units.iconSizes.enormous
		height: width
		opacity: transferMouseArea.containsMouse ? 0.9 : 0.7
		anchors.centerIn: root.isVisual ? medium : parent
		anchors.verticalCenterOffset: root.isVisual ? 0 : - Kirigami.Units.gridUnit * 3 + root.dismissOffset

		MouseArea {
			id: transferMouseArea
			hoverEnabled: true
			cursorShape: Qt.PointingHandCursor
			anchors.fill: parent
			onClicked: {
				const fileSharingController = root.chatController.account.fileSharingController
				const chatJid = root.chatController.jid
				const messageId = root.message.referenceId

				if (root.file.transferState === File.TransferState.Pending || root.file.transferState === File.TransferState.Transferring) {
					fileSharingController.cancelTransfer(chatJid, messageId, root.file)
				} else if (!root.file.locallyAvailable) {
					fileSharingController.downloadFile(chatJid, messageId, root.file)
				} else {
					fileSharingController.sendFile(chatJid, messageId, root.file, root.message.isEncrypted)
				}
			}
		}
	}

	Controls.Label {
		id: pendingDownloadSizeLabel
		text: root.file.formattedSize
		visible: root.isVisual && !root.file.locallyAvailable && text.length
		color: "white"
		style: Text.Outline
		styleColor: Qt.rgba(0, 0, 0, 0.5)
		anchors.top: transferProgressBar.bottom
		anchors.topMargin: Kirigami.Units.smallSpacing
		anchors.horizontalCenter: transferProgressBar.horizontalCenter
	}

	WheelHandler {
		enabled: root.zoomable
		acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
		onWheel: (event) => {
			const factor = Math.pow(1.2, event.angleDelta.y / 120)
			root.zoomAt(point.position.x, point.position.y, root.zoom * factor)
		}
	}

	PinchHandler {
		id: pinchHandler

		property real _startZoom: 1

		enabled: root.zoomable
		target: null
		onActiveChanged: {
			if (active) {
				_startZoom = root.zoom
			} else if (root.zoom < 1) {
				root.resetZoom()
			}
		}
		onActiveScaleChanged: root.zoomAt(centroid.position.x, centroid.position.y, _startZoom * activeScale, true)
	}

	DragHandler {
		id: panHandler

		property point _previousTranslation

		enabled: root.zoomed
		target: null
		onActiveChanged: _previousTranslation = Qt.point(0, 0)
		onActiveTranslationChanged: {
			root.offsetX += activeTranslation.x - _previousTranslation.x
			root.offsetY += activeTranslation.y - _previousTranslation.y
			_previousTranslation = activeTranslation
			root.clampOffsets()
		}
	}

	DragHandler {
		id: dismissHandler
		enabled: !root.zoomed && !pinchHandler.active
		target: null
		xAxis.enabled: false
		onActiveTranslationChanged: root.dismissOffset = activeTranslation.y
		onActiveChanged: {
			if (!active) {
				if (root.dismissProgress >= 0.5) {
					root.dismissRequested()
				} else {
					dismissResetAnimation.start()
				}
			}
		}
	}

	NumberAnimation {
		id: dismissResetAnimation
		target: root
		property: "dismissOffset"
		to: 0
		duration: Kirigami.Units.shortDuration
		easing.type: Easing.OutCubic
	}

	TapHandler {
		onDoubleTapped: (eventPoint) => {
			if (!root.zoomable) {
				return
			}

			if (root.zoomed) {
				zoomAnimation.animate(1, 0, 0)
			} else {
				zoomAnimation.animateAt(eventPoint.position.x, eventPoint.position.y, 2.5)
			}
		}
		onSingleTapped: (eventPoint) => {
			const position = mapToItem(medium, eventPoint.position.x, eventPoint.position.y)
			const insideMedium = position.x >= 0 && position.y >= 0 && position.x <= medium.width && position.y <= medium.height

			if (root.isVisual && !insideMedium && !root.zoomed) {
				root.backgroundTapped()
			} else {
				root.mediumTapped()
			}
		}
	}

	ParallelAnimation {
		id: zoomAnimation

		property alias zoomTo: zoomPropertyAnimation.to
		property alias offsetXTo: offsetXAnimation.to
		property alias offsetYTo: offsetYAnimation.to

		NumberAnimation {
			id: zoomPropertyAnimation
			target: root
			property: "zoom"
			duration: Kirigami.Units.longDuration
			easing.type: Easing.OutCubic
		}

		NumberAnimation {
			id: offsetXAnimation
			target: root
			property: "offsetX"
			duration: Kirigami.Units.longDuration
			easing.type: Easing.OutCubic
		}

		NumberAnimation {
			id: offsetYAnimation
			target: root
			property: "offsetY"
			duration: Kirigami.Units.longDuration
			easing.type: Easing.OutCubic
		}

		function animate(zoom, offsetX, offsetY) {
			if (zoom > 1) {
				root._highResolutionNeeded = true
			}

			zoomTo = zoom
			offsetXTo = offsetX
			offsetYTo = offsetY
			restart()
		}

		function animateAt(x, y, zoom) {
			const offsets = root.offsetsForZoomAt(x, y, zoom)
			animate(zoom, offsets.x, offsets.y)
		}
	}

	function zoomAt(x, y, zoom, allowZoomingOut = false) {
		const newZoom = Math.min(Math.max(zoom, allowZoomingOut ? 0.5 : 1), maximumZoom)
		const offsets = offsetsForZoomAt(x, y, newZoom)

		if (newZoom > 1) {
			_highResolutionNeeded = true
		}

		zoomAnimation.stop()
		root.zoom = newZoom
		offsetX = offsets.x
		offsetY = offsets.y
		clampOffsets()
	}

	function offsetsForZoomAt(x, y, newZoom) {
		const relativeX = x - width / 2
		const relativeY = y - height / 2
		const factor = newZoom / zoom

		return clampedOffsets(relativeX - (relativeX - offsetX) * factor, relativeY - (relativeY - offsetY) * factor, newZoom)
	}

	function clampedOffsets(x, y, zoom) {
		const maximumX = Math.max(0, (medium.width * zoom - width) / 2)
		const maximumY = Math.max(0, (medium.height * zoom - height) / 2)

		return Qt.point(Math.min(Math.max(x, -maximumX), maximumX), Math.min(Math.max(y, -maximumY), maximumY))
	}

	function clampOffsets() {
		const offsets = clampedOffsets(offsetX, offsetY, zoom)
		offsetX = offsets.x
		offsetY = offsets.y
	}

	function resetZoom() {
		zoomAnimation.stop()
		zoom = 1
		offsetX = 0
		offsetY = 0
	}
}
