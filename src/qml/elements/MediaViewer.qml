// SPDX-FileCopyrightText: 2026 Filipe Azevedo <pasnox@gmail.com>
// SPDX-FileCopyrightText: 2026 Melvin Keskin <melvo@olomono.de>
// SPDX-FileCopyrightText: 2026 Linus Jahn <lnj@kaidan.im>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as Controls
import QtQuick.Window
import org.kde.kirigami as Kirigami

import im.kaidan.kaidan

/**
 * Viewer covering the whole window for browsing through the media of a chat.
 */
Controls.Popup {
	id: root

	property ChatController chatController
	property string fileId
	property bool mediaOnly: true
	property bool barsShown: true
	readonly property Item currentMediaItem: mediaListView.currentItem
	readonly property var currentFile: currentMediaItem?.file ?? null
	readonly property var currentMessage: currentMediaItem?.message ?? null
	readonly property bool currentFileLocallyAvailable: currentFile?.locallyAvailable ?? false
	readonly property bool currentFilePlayable: currentFileLocallyAvailable && (currentFile.type === Enums.MessageType.MessageAudio || currentFile.type === Enums.MessageType.MessageVideo)
	readonly property string currentSenderName: _senderName(currentMessage)
	readonly property string currentSenderJid: _senderJid(currentMessage)
	readonly property real backgroundOpacity: Kirigami.Settings.isMobile ? 1 : 0.95
	property bool _windowFullScreenedByViewer: false

	signal highlightMessageRequested(messageId: string)

	parent: Controls.Overlay.overlay
	x: 0
	y: 0
	width: parent ? parent.width : 0
	height: parent ? parent.height : 0
	padding: 0
	modal: true
	focus: true
	closePolicy: Controls.Popup.CloseOnEscape
	Controls.Overlay.modal: Item {}
	Kirigami.Theme.colorSet: Kirigami.Theme.Complementary
	Kirigami.Theme.inherit: false
	background: Rectangle {
		color: "black"
		opacity: root.backgroundOpacity * (1 - (root.currentMediaItem?.dismissProgress ?? 0) * 0.8)
	}
	enter: Transition {
		NumberAnimation {
			property: "opacity"
			from: 0
			to: 1
			duration: Kirigami.Units.longDuration
			easing.type: Easing.OutCubic
		}
	}
	exit: Transition {
		NumberAnimation {
			property: "opacity"
			to: 0
			duration: Kirigami.Units.longDuration
			easing.type: Easing.OutCubic
		}
	}
	contentItem: Item {
		ListView {
			id: mediaListView
			orientation: ListView.Horizontal
			highlightRangeMode: ListView.StrictlyEnforceRange
			snapMode: ListView.SnapOneItem
			highlightMoveDuration: Kirigami.Units.longDuration
			boundsBehavior: Flickable.StopAtBounds
			interactive: !(root.currentMediaItem?.zoomed ?? false)
			cacheBuffer: width
			anchors.fill: parent
			onCurrentIndexChanged: thumbnailListView.currentIndex = currentIndex
			model: FileProxyModel {
				id: fileProxyModel
				mode: root.mediaOnly ? FileProxyModel.Media : FileProxyModel.All
				locallyAvailableOnly: false
				sourceModel: FileModel {
					id: fileModel
					accountJid: root.chatController.account.settings.jid
					chatJid: root.chatController.jid
					// The views need to process the new rows first.
					onRowCountChanged: Qt.callLater(root.showInitialFile)
				}
			}
			delegate: MediaViewerItem {
				required property var model
				required property int index

				file: model.file
				message: model.message
				chatController: root.chatController
				isCurrent: ListView.isCurrentItem
				fitMargin: Kirigami.Settings.isMobile ? 0 : Kirigami.Units.gridUnit * 3
				width: ListView.view.width
				height: ListView.view.height
				onBackgroundTapped: {
					if (Kirigami.Settings.tabletMode) {
						root.barsShown = !root.barsShown
					} else {
						root.close()
					}
				}
				onMediumTapped: {
					if (Kirigami.Settings.tabletMode) {
						root.barsShown = !root.barsShown
					}
				}
				onDismissRequested: root.close()
			}
		}

		NavigationArea {
			forward: false
			anchors.left: parent.left
		}

		NavigationArea {
			forward: true
			anchors.right: parent.right
		}

		Bar {
			id: topBar
			atTop: true
			contentHeight: topBarContent.implicitHeight

			RowLayout {
				id: topBarContent
				spacing: Kirigami.Units.largeSpacing
				anchors {
					top: parent.top
					left: parent.left
					right: parent.right
					margins: Kirigami.Units.largeSpacing
				}

				ViewerButton {
					text: qsTr("Close media viewer")
					icon.name: "go-previous-symbolic"
					visible: Kirigami.Settings.isMobile
					onClicked: root.close()
				}

				Controls.AbstractButton {
					id: senderButton
					visible: root.currentMessage
					hoverEnabled: true
					Layout.fillWidth: true
					Layout.maximumWidth: implicitWidth
					contentItem: RowLayout {
						spacing: Kirigami.Units.largeSpacing

						Avatar {
							jid: root.currentSenderJid
							name: root.currentSenderName
							Layout.preferredWidth: Kirigami.Units.iconSizes.medium
							Layout.preferredHeight: Layout.preferredWidth
						}

						ColumnLayout {
							spacing: 0

							Controls.Label {
								text: root.currentSenderName
								color: "white"
								font.weight: Font.Medium
								elide: Text.ElideRight
								Layout.fillWidth: true
							}

							Controls.Label {
								text: root.currentMessage?.formattedTimestamp ?? ""
								color: Qt.rgba(1, 1, 1, 0.7)
								font: Kirigami.Theme.smallFont
								elide: Text.ElideRight
								Layout.fillWidth: true
							}
						}
					}
					background: Rectangle {
						color: "white"
						opacity: senderButton.hovered ? 0.1 : 0
						radius: roundedCornersRadius
						anchors.margins: - Kirigami.Units.smallSpacing
					}
					onClicked: root.goToMessage()

					Controls.ToolTip.text: qsTr("Go to message")
					Controls.ToolTip.visible: hovered && !Kirigami.Settings.isMobile
					Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
				}

				Item {
					Layout.fillWidth: true
				}

				ViewerButton {
					text: qsTr("Open in folder")
					icon.name: "folder-symbolic"
					visible: root.currentFileLocallyAvailable && !Kirigami.Settings.isMobile
					onClicked: MediaUtils.openFileInFolder(root.currentFile.localFileUrl)
				}

				ViewerButton {
					text: qsTr("Open externally")
					icon.name: "document-open-symbolic"
					visible: root.currentFileLocallyAvailable
					onClicked: {
						mediaPlayerControl.player.pause()
						Qt.openUrlExternally(root.currentFile.localFileUrl)
					}
				}

				ViewerButton {
					text: qsTr("Remove")
					icon.name: "edit-delete-symbolic"
					visible: root.currentFileLocallyAvailable
					onClicked: root.chatController.messageModel.deleteFile(root.currentMessage.referenceId, root.currentFile)
				}

				ViewerButton {
					readonly property bool fullScreen: applicationWindow().visibility === Window.FullScreen

					text: fullScreen ? qsTr("Exit full screen") : qsTr("Full screen")
					icon.name: fullScreen ? "view-restore-symbolic" : "view-fullscreen-symbolic"
					visible: !Kirigami.Settings.isMobile
					onClicked: root.toggleFullScreen()
				}

				ViewerButton {
					text: qsTr("Close media viewer")
					icon.name: "window-close-symbolic"
					visible: !Kirigami.Settings.isMobile
					onClicked: root.close()
				}
			}

			Controls.Label {
				id: positionLabel
				text: root.mediaOnly ? qsTr("%1 of %2").arg(mediaListView.currentIndex + 1).arg(mediaListView.count) : ""
				visible: mediaListView.count > 1 && parent.width > Kirigami.Units.gridUnit * 30
				color: Qt.rgba(1, 1, 1, 0.7)
				anchors.centerIn: topBarContent
			}
		}

		Bar {
			id: bottomBar
			atTop: false
			contentHeight: bottomBarContent.implicitHeight

			ColumnLayout {
				id: bottomBarContent
				spacing: Kirigami.Units.largeSpacing
				anchors {
					bottom: parent.bottom
					left: parent.left
					right: parent.right
					margins: Kirigami.Units.largeSpacing
				}

				Controls.Label {
					id: captionLabel
					text: {
						const parts = [root.currentFile?.description ?? "", root.currentMessage?.body ?? ""]
						return parts.filter(part => part.length).join("\n")
					}
					visible: text.length
					color: "white"
					wrapMode: Text.Wrap
					maximumLineCount: 4
					elide: Text.ElideRight
					horizontalAlignment: Text.AlignHCenter
					Layout.fillWidth: true
					Layout.maximumWidth: Kirigami.Units.gridUnit * 40
					Layout.alignment: Qt.AlignHCenter
				}

				MediaPlayerControl {
					id: mediaPlayerControl
					visible: root.currentFilePlayable
					player {
						source: root.currentFilePlayable ? root.currentFile.localFileUrl : ""
						videoOutput: root.currentMediaItem?.videoPlayable ? root.currentMediaItem.videoOutput : null
						autoPlay: true
					}
					durationText.visible: parent.width > Kirigami.Units.gridUnit * 15
					Layout.fillWidth: true
					Layout.maximumWidth: Kirigami.Units.gridUnit * 30
					Layout.alignment: Qt.AlignHCenter
				}

				ListView {
					id: thumbnailListView

					readonly property real thumbnailSize: Kirigami.Units.gridUnit * 2.5

					visible: count > 1
					orientation: ListView.Horizontal
					spacing: Kirigami.Units.smallSpacing
					highlightRangeMode: ListView.StrictlyEnforceRange
					preferredHighlightBegin: width / 2 - thumbnailSize / 2
					preferredHighlightEnd: width / 2 + thumbnailSize / 2
					highlightMoveDuration: Kirigami.Units.longDuration
					model: fileProxyModel
					clip: true
					Layout.fillWidth: true
					Layout.preferredHeight: thumbnailSize
					onCurrentIndexChanged: {
						const flickedByUser = moving

						if (flickedByUser && mediaListView.currentIndex !== currentIndex) {
							mediaListView.currentIndex = currentIndex
						}
					}
					delegate: Item {
						id: thumbnail

						required property var model
						required property int index
						readonly property bool isCurrent: ListView.isCurrentItem

						width: thumbnailListView.thumbnailSize
						height: width
						opacity: isCurrent ? 1 : thumbnailMouseArea.containsMouse ? 0.85 : 0.55

						Behavior on opacity {
							NumberAnimation {}
						}

						Rectangle {
							color: Qt.rgba(1, 1, 1, 0.1)
							radius: Kirigami.Units.cornerRadius
							anchors.fill: parent
						}

						Image {
							readonly property var file: thumbnail.model.file

							source: {
								if (file.locallyAvailable && file.type === Enums.MessageType.MessageImage) {
									return file.localFileUrl
								}

								if (file.locallyAvailable || file.hasThumbnail) {
									return ImageProvider.generatedFileImageUrl(file)
								}

								return ""
							}
							sourceSize.width: width
							sourceSize.height: height
							fillMode: Image.PreserveAspectCrop
							asynchronous: true
							autoTransform: true
							anchors.fill: parent
						}

						Kirigami.Icon {
							source: thumbnail.model.file.mimeTypeIcon
							visible: !thumbnail.model.file.locallyAvailable && !thumbnail.model.file.hasThumbnail
							anchors.fill: parent
							anchors.margins: Kirigami.Units.smallSpacing
						}

						Rectangle {
							color: "transparent"
							border.color: "white"
							border.width: 2
							radius: Kirigami.Units.cornerRadius
							visible: thumbnail.isCurrent
							anchors.fill: parent
						}

						MouseArea {
							id: thumbnailMouseArea
							hoverEnabled: true
							cursorShape: Qt.PointingHandCursor
							anchors.fill: parent
							onClicked: mediaListView.currentIndex = thumbnail.index
						}
					}
				}
			}
		}

		Keys.onPressed: (event) => {
			switch (event.key) {
			case Qt.Key_Left:
				mediaListView.decrementCurrentIndex()
				break
			case Qt.Key_Right:
				mediaListView.incrementCurrentIndex()
				break
			case Qt.Key_Home:
				mediaListView.currentIndex = 0
				break
			case Qt.Key_End:
				mediaListView.currentIndex = mediaListView.count - 1
				break
			case Qt.Key_Space:
				if (root.currentFilePlayable) {
					mediaPlayerControl.playButton.clicked()
				}
				break
			case Qt.Key_F:
			case Qt.Key_F11:
				if (!Kirigami.Settings.isMobile) {
					root.toggleFullScreen()
				}
				break
			default:
				return
			}

			event.accepted = true
		}

		MouseArea {
			acceptedButtons: Qt.BackButton | Qt.ForwardButton
			anchors.fill: parent
			onClicked: (event) => {
				if (event.button === Qt.BackButton) {
					mediaListView.decrementCurrentIndex()
				} else if (event.button === Qt.ForwardButton) {
					mediaListView.incrementCurrentIndex()
				}
			}
		}
	}

	Component.onCompleted: fileModel.loadFiles()
	onOpened: contentItem.forceActiveFocus()
	onClosed: {
		if (_windowFullScreenedByViewer) {
			applicationWindow().showNormal()
		}

		destroy()
	}

	component NavigationArea: MouseArea {
		id: navigationArea

		required property bool forward
		readonly property bool possible: forward ? mediaListView.currentIndex < mediaListView.count - 1 : mediaListView.currentIndex > 0

		visible: !Kirigami.Settings.tabletMode && possible
		hoverEnabled: true
		cursorShape: Qt.PointingHandCursor
		width: Math.min(Kirigami.Units.gridUnit * 5, root.width / 6)
		anchors.top: topBar.bottom
		anchors.bottom: bottomBar.top
		onClicked: forward ? mediaListView.incrementCurrentIndex() : mediaListView.decrementCurrentIndex()

		Rectangle {
			width: Kirigami.Units.iconSizes.large
			height: width
			radius: width / 2
			color: Qt.rgba(0, 0, 0, 0.5)
			opacity: navigationArea.containsMouse ? 1 : 0
			anchors.centerIn: parent

			Behavior on opacity {
				NumberAnimation {}
			}

			Kirigami.Icon {
				source: navigationArea.forward ? "go-next-symbolic" : "go-previous-symbolic"
				color: "white"
				isMask: true
				width: Kirigami.Units.iconSizes.smallMedium
				height: width
				anchors.centerIn: parent
			}
		}
	}

	component Bar: Rectangle {
		required property bool atTop
		property real contentHeight

		opacity: root.barsShown ? 1 : 0
		visible: opacity
		height: contentHeight + Kirigami.Units.largeSpacing * 4
		gradient: Gradient {
			GradientStop { position: 0; color: atTop ? Qt.rgba(0, 0, 0, 0.6) : "transparent" }
			GradientStop { position: 1; color: atTop ? "transparent" : Qt.rgba(0, 0, 0, 0.6) }
		}
		anchors {
			top: atTop ? parent.top : undefined
			bottom: atTop ? undefined : parent.bottom
			left: parent.left
			right: parent.right
		}

		Behavior on opacity {
			NumberAnimation {}
		}
	}

	component ViewerButton: Controls.ToolButton {
		display: Controls.AbstractButton.IconOnly
		icon.color: "white"
		Controls.ToolTip.text: text
		Controls.ToolTip.visible: hovered && !Kirigami.Settings.isMobile
		Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
	}

	function showInitialFile() {
		const index = Math.max(0, fileProxyModel.fileIndex(fileId).row)
		mediaListView.currentIndex = index
		mediaListView.positionViewAtIndex(index, ListView.Beginning)
		thumbnailListView.currentIndex = index
		thumbnailListView.positionViewAtIndex(index, ListView.Center)
	}

	function goToMessage() {
		if (currentMessage) {
			highlightMessageRequested(currentMessage.referenceId)
			close()
		}
	}

	function toggleFullScreen() {
		const window = applicationWindow()

		if (window.visibility === Window.FullScreen) {
			window.showNormal()
			_windowFullScreenedByViewer = false
		} else {
			window.showFullScreen()
			_windowFullScreenedByViewer = true
		}
	}

	function _senderName(message) {
		if (!message) {
			return ""
		}

		if (message.isOwn) {
			return chatController.account.settings.displayName
		}

		if (message.groupChatSenderId) {
			return message.groupChatSenderName
		}

		return chatController.rosterItem.displayName
	}

	function _senderJid(message) {
		if (!message) {
			return ""
		}

		if (message.isOwn) {
			return chatController.account.settings.jid
		}

		if (message.groupChatSenderId) {
			return message.groupChatSenderJid ? message.groupChatSenderJid : message.groupChatSenderId
		}

		return chatController.jid
	}
}
