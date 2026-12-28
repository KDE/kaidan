// SPDX-FileCopyrightText: 2020 Jonah Brüchert <jbb@kaidan.im>
// SPDX-FileCopyrightText: 2020 Melvin Keskin <melvo@olomono.de>
// SPDX-FileCopyrightText: 2021 Linus Jahn <lnj@kaidan.im>
// SPDX-FileCopyrightText: 2022 Mathis Brüchert <mbb@kaidan.im>
// SPDX-FileCopyrightText: 2023 Bhavy Airi <airiraghav@gmail.com>
// SPDX-FileCopyrightText: 2023 Filipe Azevedo <pasnox@gmail.com>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as Controls
import QtMultimedia
import org.kde.kirigami as Kirigami

import im.kaidan.kaidan

/**
 * This is a pane for writing and sending chat messages.
 */
Controls.Pane {
	id: root

	property QtObject chatPage
	property alias messageArea: messageArea
	property EmojiPicker emojiPicker
	property GroupChatParticipantPicker participantPicker
	property var lastFixedCursorRectangle
	property int lastMessageLength: 0
	property MessageComposition composition: MessageComposition {
		chatController: root.chatPage.chatController
		body: messageArea.text
		spoilerHint: spoilerHintArea.text
		onIsDraftChanged: {
			if (isDraft) {
				if (replaceId) {
					prepareUiForCorrection(replaceId, replyToJid, replyToGroupChatParticipantId, replyToName, replyId, replyQuote, body, spoilerHint)
				} else {
					messageArea.text = body
					spoilerHintArea.text = spoilerHint

					// Position the cursor after the draft message's body.
					messageArea.cursorPosition = messageArea.text.length
				}
			}
		}
		onReplaceIdChanged: {
			if (!replaceId) {
				root.chatPage.messageListView.resetCurrentIndex()
			}
		}
		onPreparedForNewChat: {
			if (voiceMessageRecorder.recorderState === MediaRecorder.RecordingState) {
				voiceMessageRecorder.cancel()
			}

			if (isForwarding) {
				messageArea.text = body

				// Position the cursor after the forwarded message's body.
				messageArea.cursorPosition = messageArea.text.length
			}

			if (!isDraft && !isForwarding) {
				root.clearUi()
			}
		}
	}

	bottomInset: Kirigami.Units.largeSpacing
	leftInset: bottomInset
	rightInset: bottomInset
	topPadding: topInset + Kirigami.Units.smallSpacing
	bottomPadding: bottomInset + Kirigami.Units.smallSpacing
	leftPadding: leftInset + Kirigami.Units.smallSpacing
	rightPadding: rightInset + Kirigami.Units.smallSpacing
	background: Kirigami.ShadowedRectangle {
		shadow.color: Qt.darker(color, 1.2)
		shadow.size: 4
		color: primaryBackgroundColor
		radius: Kirigami.Units.gridUnit * 1.2
	}
	Component.onDestruction: composition.fileSelectionModel.deleteNewFiles()

	ColumnLayout {
		anchors.fill: parent
		spacing: 0

		ReferencedMessage {
			account: root.chatPage.chatController.account
			senderId: root.composition.replyToJid ? root.composition.replyToJid : root.composition.replyToGroupChatParticipantId
			senderName: root.composition.replyToName
			messageId: root.composition.replyId
			body: root.composition.replyQuote
			messageListView: root.chatPage.messageListView
			spacing: root.rightPadding - root.rightInset
			minimumWidth: root.width - root.leftPadding - spacing - replyCancelingButton.width - root.rightPadding
			maximumWidth: minimumWidth
			backgroundRadius: root.background.radius
			quoteBarVisible: false
			visible: root.composition.replyId
			Layout.bottomMargin: Kirigami.Units.largeSpacing

			IconButton {
				id: replyCancelingButton
				text: qsTr("Cancel reply")
				icon.source: "window-close-symbolic"
				onClicked: root.cancelReply()
			}
		}

		ListView {
			id: mediaList
			model: root.composition.fileSelectionModel
			delegate: MediumSendingPreview {
				selectionModel: mediaList.model
				modelData: model
				spacing: root.rightPadding - root.rightInset
				minimumWidth: root.width - root.leftPadding - root.rightPadding - (ListView.view.Controls.ScrollBar.vertical.visible ? ListView.view.Controls.ScrollBar.vertical.width + Kirigami.Units.largeSpacing : 0)
				maximumWidth: minimumWidth
				mainAreaBackground.radius: root.background.radius
				previewImage.radius: root.background.radius
			}
			visible: count
			spacing: Kirigami.Units.smallSpacing
			implicitWidth: contentWidth
			implicitHeight: Math.min(contentHeight, applicationWindow().height / 2)
			clip: true
			Controls.ScrollBar.vertical: Controls.ScrollBar {
				snapMode: Controls.ScrollBar.SnapAlways
			}
			Layout.fillWidth: true
			Layout.bottomMargin: Kirigami.Units.largeSpacing
		}

		RowLayout {
			visible: root.composition.isSpoiler
			spacing: 0

			FormattedTextArea {
				id: spoilerHintArea
				placeholderText: qsTr("Visible message part")
				selectByMouse: true
				background: null
				Layout.fillWidth: true
			}

			IconButton {
				text: qsTr("Cancel adding hidden message part")
				icon.source: "window-close-symbolic"
				onClicked: {
					root.composition.isSpoiler = false
					spoilerHintArea.clear()
					root.forceActiveFocus()
				}
			}
		}

		Kirigami.Separator {
			visible: root.composition.isSpoiler
			Layout.topMargin: Kirigami.Units.smallSpacing
			Layout.bottomMargin: Kirigami.Units.smallSpacing
			Layout.fillWidth: true
		}

		RowLayout {
			spacing: 0

			// emoji picker button
			IconButton {
				id: emojiButton
				text: root.emojiPicker ? qsTr("Cancel") : qsTr("Add an emoji")
				icon.source:  "emoji-people-symbolic"
				iconFallback: "smiley-symbolic"
				enabled: voiceMessageRecorder.recorderState !== MediaRecorder.RecordingState
				onClicked: {
					messageArea.selectWord()
					messageArea.select(messageArea.selectionStart - 1, messageArea.selectionEnd)

					const selectedWord = messageArea.selectedText
					const emojiPrefix = Utils.emojiPrefix

					if (selectedWord.startsWith(emojiPrefix)) {
						messageArea.remove(messageArea.selectionStart, messageArea.selectionEnd)
					} else {
						messageArea.deselect()
						const cursorPosition = messageArea.cursorPosition
						const emojiSeparator = Utils.emojiSeparator

						if (cursorPosition === 0 || selectedWord === emojiSeparator || selectedWord === "\n") {
							messageArea.insert(cursorPosition, emojiPrefix)
						} else {
							messageArea.insert(cursorPosition, emojiSeparator + emojiPrefix)
						}
					}
				}
			}

			// group chat participant mentioning button
			IconButton {
				text: qsTr("Mention a participant")
				icon.source: "avatar-default-symbolic"
				visible: root.chatPage.chatController.rosterItem.isGroupChat
				enabled: voiceMessageRecorder.recorderState !== MediaRecorder.RecordingState
				onClicked: {
					messageArea.selectWord()
					messageArea.select(messageArea.selectionStart - 1, messageArea.selectionEnd)

					const selectedWord = messageArea.selectedText
					const mentionPrefix = Utils.groupChatUserMentionPrefix

					if (selectedWord.startsWith(mentionPrefix)) {
						messageArea.remove(messageArea.selectionStart, messageArea.selectionEnd)
					} else {
						messageArea.deselect()
						const cursorPosition = messageArea.cursorPosition
						const mentionSeparator = Utils.groupChatUserMentionSeparator

						if (cursorPosition === 0 || selectedWord === mentionSeparator || selectedWord === "\n") {
							messageArea.insert(cursorPosition, mentionPrefix)
						} else {
							messageArea.insert(cursorPosition, mentionSeparator + mentionPrefix)
						}
					}
				}
			}

			FormattedTextArea {
				id: messageArea
				placeholderText: {
					if (root.composition.isSpoiler) {
						return root.chatPage.chatController.isEncryptionEnabled ? qsTr("Compose <b>encrypted </b> message with hidden part") : qsTr("Compose <b>unencrypted</b> message with hidden part")
					}

					if (voiceMessageRecorder.recorderState === MediaRecorder.RecordingState) {
						return ""
					}

					return root.chatPage.chatController.isEncryptionEnabled ? qsTr("Compose <b>encrypted</b> message") : qsTr("Compose <b>unencrypted</b> message")
				}
				background: null
				leftPadding: 0
				rightPadding: 0
				Layout.leftMargin: Style.isMaterial ? 6 : Kirigami.Units.smallSpacing
				Layout.rightMargin: Style.isMaterial ? 6 : Kirigami.Units.smallSpacing
				Layout.bottomMargin: Style.isMaterial ? -8 : 0
				Layout.fillWidth: true
				verticalAlignment: TextEdit.AlignVCenter
				enabled: voiceMessageRecorder.recorderState !== MediaRecorder.RecordingState
				onTextChanged: {
					handleShortcuts()

					// Remove text solely consisting of whitespace.
					// That forbids sending messages without any visible characters.
					if (text && !text.trim()) {
						clear()
					}

					// Skip events in which the text field was emptied (probably automatically after sending)
					if (text) {
						root.chatPage.chatController.chatStateController.setComposing()
					} else {
						root.chatPage.chatController.chatStateController.resetChatState()
					}
				}
				onActiveFocusChanged: {
					if (activeFocus) {
						handleShortcuts()
					}
				}
				Keys.onDownPressed: event => {
					if (emojiPicker) {
						if (emojiPicker.gridView.currentIndex === emojiPicker.gridView.count - 1) {
							emojiPicker.gridView.currentIndex = 0
						} else {
							emojiPicker.gridView.moveCurrentIndexDown()
						}
					} else if (participantPicker) {
						if (participantPicker.listView.currentIndex === participantPicker.listView.count - 1) {
							participantPicker.listView.currentIndex = 0
						} else {
							participantPicker.listView.incrementCurrentIndex()
						}
					} else {
						event.accepted = false
					}
				}
				Keys.onUpPressed: event => {
					if (emojiPicker) {
						if (emojiPicker.gridView.currentIndex === 0) {
							emojiPicker.gridView.currentIndex = emojiPicker.gridView.count - 1
						} else {
							emojiPicker.gridView.moveCurrentIndexUp()
						}
					} else if (participantPicker) {
						if (participantPicker.listView.currentIndex === 0) {
							participantPicker.listView.currentIndex = participantPicker.listView.count - 1
						} else {
							participantPicker.listView.decrementCurrentIndex()
						}
					} else {
						event.accepted = false
					}
				}
				Keys.onLeftPressed: event => {
					if (emojiPicker) {
						if (emojiPicker.gridView.currentIndex === 0) {
							emojiPicker.gridView.currentIndex = emojiPicker.gridView.count - 1
						} else {
							emojiPicker.gridView.moveCurrentIndexLeft()
						}
					} else if (participantPicker) {
						event.accepted = true
					} else {
						event.accepted = false
					}
				}
				Keys.onRightPressed: event => {
					if (emojiPicker) {
						if (emojiPicker.gridView.currentIndex === emojiPicker.gridView.count - 1) {
							emojiPicker.gridView.currentIndex = 0
						} else {
							emojiPicker.gridView.moveCurrentIndexRight()
						}
					} else if (participantPicker) {
						event.accepted = true
					} else {
						event.accepted = false
					}
				}
				Keys.onReturnPressed: event => {
					if (event.key === Qt.Key_Return) {
						if (event.modifiers & (Qt.ControlModifier | Qt.ShiftModifier)) {
							messageArea.insert(messageArea.cursorPosition, "\n")
						} else {
							if (emojiPicker) {
								emojiPicker.selectCurrentItem()
							} else if (participantPicker) {
								participantPicker.selectCurrentItem()
							} else {
								sendButton.clicked()
							}

							event.accepted = true
						}
					}
				}
				Keys.onEscapePressed: root.clear()

				function mentionParticipant(mention) {
					insert(cursorPosition, mention + Utils.groupChatUserMentionSeparator)
				}
			}

			RowLayout {
				id: expansionArea
				opacity: 0
				visible: opacity
				spacing: parent.spacing

				Behavior on opacity {
					NumberAnimation {}
				}

				IconButton {
					text: qsTr("Take a picture")
					icon.source: "camera-photo-symbolic"
					visible: root.chatPage.chatController.account.settings.httpUploadLimit
					onClicked: expansionArea.openDialog(imageCaptureDialog)
				}

				IconButton {
					text: qsTr("Record a video")
					icon.source: "camera-video-symbolic"
					visible: root.chatPage.chatController.account.settings.httpUploadLimit
					onClicked: expansionArea.openDialog(videoRecordingDialog)
				}

				IconButton {
					text: qsTr("Share files")
					icon.source: "folder-symbolic"
					visible: root.chatPage.chatController.account.settings.httpUploadLimit
					onClicked: {
						expansionArea.close()
						root.composition.fileSelectionModel.selectFile()
					}
				}

				IconButton {
					text: qsTr("Share your location")
					icon.source: "mark-location-symbolic"
					visible: root.chatPage.chatController.account.connection.state === Enums.StateConnected
					onClicked: expansionArea.openNewPage(geoLocationSharingPage)
				}

				IconButton {
					text: qsTr("Add hidden message part")
					icon.source: "eye-not-looking-symbolic"
					iconFallback: "password-show-off"
					visible: !root.composition.isSpoiler
					onClicked: {
						expansionArea.close()
						root.composition.isSpoiler = true
						spoilerHintArea.forceActiveFocus()
					}
				}

				Component {
					id: imageCaptureDialog

					ImageCaptureDialog {
						fileSelectionModel: root.composition.fileSelectionModel
					}
				}

				Component {
					id: videoRecordingDialog

					VideoRecordingDialog {
						fileSelectionModel: root.composition.fileSelectionModel
					}
				}

				Component {
					id: geoLocationSharingPage

					GeoLocationSharingPage {
						messageComposition: root.composition
						// Workaround because the position of messageListView's content changes on
						// opening/closing this page (for an unknown reason).
						Component.onDestruction: root.chatPage.messageListView.positionViewAtLatestMessage()
					}
				}

				function toggle() {
					opacity = opacity ? 0 : 1
				}

				function open() {
					opacity = 1
				}

				function close() {
					opacity = 0
				}

				function openDialog(dialogComponent) {
					close()
					openOverlay(dialogComponent)
				}

				function openNewPage(pageComponent) {
					close()
					openPage(pageComponent)
				}
			}

			// Expansion button
			IconButton {
				text: expansionArea.visible ? qsTr("Hide") :qsTr("More")
				icon.source: expansionArea.visible ? "window-close-symbolic" : "list-add-symbolic"
				opacity: !root.composition.replaceId && voiceMessageRecorder.recorderState !== MediaRecorder.RecordingState ? 1 : 0
				onClicked: expansionArea.toggle()
			}

			RowLayout {
				spacing: parent.spacing
				visible: voiceMessageButton.recordingWhileHolding
				Kirigami.Theme.colorSet: Kirigami.Theme.Window
				Kirigami.Theme.inherit: false
				Layout.rightMargin: Kirigami.Units.smallSpacing

				Text {
					text: qsTr("Slide to cancel")
					color: Kirigami.Theme.disabledTextColor
				}

				Kirigami.Icon {
					source: "go-previous-symbolic"
					color: Kirigami.Theme.disabledTextColor
					isMask: true
					implicitWidth: Kirigami.Units.iconSizes.small
					implicitHeight: Kirigami.Units.iconSizes.small
				}
			}

			// Voice message recording indicator
			RecordingIndicator {
				id: voiceMessageRecordingIndicator
				visible: voiceMessageRecorder.recorderState === MediaRecorder.RecordingState
				opacity: visible ? 1 : 0
				duration: voiceMessageRecorder.duration
				Layout.rightMargin: Kirigami.Units.smallSpacing

				Behavior on opacity {
					NumberAnimation {}
				}

				// Reset the displayed duration after finishing/canceling the recording.
				// Otherwise, the duration of the last recorded voice message would be shown before
				// the duration is reset by the new recording.
				Connections {
					target: voiceMessageRecorder

					property bool isReset: false

					function onRecorderStateChanged() {
						if (voiceMessageRecorder.recorderState === MediaRecorder.StoppedState) {
							voiceMessageRecordingIndicator.duration = 0
							isReset = true
						}
					}

					function onDurationChanged() {
						if (isReset) {
							isReset = false
							voiceMessageRecordingIndicator.duration = Qt.binding(() => { return voiceMessageRecorder.duration })
						}
					}
				}
			}

			// Voice message button
			IconButton {
				id: voiceMessageButton

				// Whether a voice message is recorded after a long press.
				// If true, the recorded voice message is sent once this button is released at its original position.
				// The recording can be canceled if this button is released after sliding it to the left.
				property bool recordingWhileHolding: false

				text: voiceMessageRecorder.recorderState === MediaRecorder.RecordingState ? qsTr("Send") : qsTr("Record a voice message")
				icon.source: voiceMessageRecorder.recorderState === MediaRecorder.RecordingState ? "media-playback-stop-symbolic" : MediaUtils.newMediaIconName(Enums.MessageType.MessageAudio)
				opacity: mediaDevices.audioInputs.length && root.chatPage.chatController.account.settings.httpUploadLimit && !root.composition.body && !root.composition.replaceId ? 1 : 0
				longPressBehaviorEnabled: false
				onClicked: {
					if (voiceMessageRecorder.recorderState === MediaRecorder.RecordingState) {
						voiceMessageRecorder.stop()
					} else {
						voiceMessageRecorder.startRecording()
						expansionArea.close()
					}
				}
				onPressAndHold: {
					if (voiceMessageRecorder.recorderState !== MediaRecorder.RecordingState) {
						recordingWhileHolding = true
						voiceMessageRecorder.startRecording()
						expansionArea.close()
					}
				}
				onReleased: {
					if (recordingWhileHolding) {
						voiceMessageRecorder.stop()
					}
				}

				DragHandler {
					id: voiceMessageButtonDragHandler
					target: null
					onActiveChanged: {
						if (!active) {
							if (cancelButton.visible) {
								voiceMessageRecorder.cancel()
							} else {
								voiceMessageRecorder.stop()
							}
						}
					}
				}
			}

			IconButton {
				id: sendButton
				text: qsTr("Send")
				icon.source: root.composition.replaceId ? "document-edit-symbolic" : "mail-send-symbolic"
				opacity: (mediaList.count && voiceMessageRecorder.recorderState !== MediaRecorder.RecordingState) || (root.composition.body && (!root.composition.replaceId || root.composition.body !== root.composition.originalBody || root.composition.replyId !== root.composition.originalReplyId)) ? 1 : 0
				onClicked: {
					// Do not allow sending via keys if hidden.
					if (!visible) {
						return
					}

					// Disable the button to prevent sending the same message multiple times.
					enabled = false

					// Send the message.
					if (root.composition.replaceId) {
						root.composition.correct()
					} else {
						root.composition.send()
					}

					root.clearUi()
					root.chatPage.messageListView.positionViewAtLatestMessage()

					// Enable the button again.
					enabled = true

					// Show the cursor even if another element like the sendButton (after clicking
					// on it) was focused before.
					root.forceActiveFocus()
				}
			}

			Item {
				id: voiceMessageCancelButtonPlaceholder
				implicitWidth: voiceMessageButtonDragHandler.centroid.scenePressPosition.x - voiceMessageButtonDragHandler.centroid.scenePosition.x
				visible: voiceMessageButton.recordingWhileHolding && !cancelButton.visible
			}

			// Button to cancel message correction or voice message recording
			IconButton {
				id: cancelButton
				text: qsTr("Cancel")
				visible: root.composition.replaceId || (voiceMessageRecorder.recorderState === MediaRecorder.RecordingState && (!voiceMessageButton.recordingWhileHolding || voiceMessageCancelButtonPlaceholder.implicitWidth >= width))
				icon.source: "window-close-symbolic"
				onClicked: {
					if (voiceMessageRecorder.recorderState === MediaRecorder.RecordingState) {
						voiceMessageRecorder.cancel()
					} else {
						root.clear()
					}
				}
			}

			Component {
				id: emojiPickerComponent

				EmojiPicker {
					x: root.calculateCursorFollowingDialogX(preferredWidth)
					y: root.calculateCursorFollowingDialogY(height)
					onEmojiSelected: emoji => insertEmoji(emoji)
					onOpened: messageArea.forceActiveFocus()
					onClosed: {
						const oldCursorPosition = messageArea.cursorPosition
						messageArea.selectWord()
						messageArea.select(messageArea.selectionStart - 1, messageArea.selectionEnd)

						if (messageArea.selectedText === Utils.emojiPrefix) {
							messageArea.remove(messageArea.selectionStart, messageArea.selectionEnd)
						} else {
							messageArea.deselect()
							messageArea.cursorPosition = oldCursorPosition
						}
					}
					Component.onCompleted: {
						root.lastFixedCursorRectangle = messageArea.cursorRectangle
						root.emojiPicker = this
					}

					function insertEmoji(emoji) {
						messageArea.remove(messageArea.cursorPosition - searchedText.length - Utils.emojiPrefix.length, messageArea.cursorPosition)
						messageArea.insert(messageArea.cursorPosition, emoji + Utils.emojiSeparator)
					}
				}
			}

			Component {
				id: participantPickerComponent

				GroupChatParticipantPicker {
					x: root.calculateCursorFollowingDialogX(preferredWidth)
					y: root.calculateCursorFollowingDialogY(height)
					account: root.chatPage.chatController.account
					chatJid: root.chatPage.chatController.jid
					textArea: messageArea
					Component.onCompleted: {
						root.lastFixedCursorRectangle = messageArea.cursorRectangle
						root.participantPicker = this
					}
				}
			}

			CaptureSession {
				id: voiceMessageCaptureSession
				audioInput: AudioInput {
					device: mediaDevices.defaultAudioInput
				}
				recorder: MediaRecorder {
					id: voiceMessageRecorder

					property bool canceled: false

					onRecorderStateChanged: {
						if (recorderState === MediaRecorder.StoppedState) {
							// Delete or send the recorded voice message once its data is completely
							// processed.
							if (canceled) {
								canceled = false
								MediaUtils.deleteFile(actualLocation)
							} else {
								root.composition.fileSelectionModel.addVoiceMessageFile(actualLocation)
								root.composition.send()
							}

							voiceMessageButton.recordingWhileHolding = false
							root.forceActiveFocus()
						}
					}
					onErrorOccurred: (error, errorString) => {
						// Ensure that an error occurring while recording results in deleting the
						// file that was recorded until that point once recorderStateChanged is
						// emitted.
						if (recorderState !== MediaRecorder.StoppedState) {
							canceled = true
						}

						passiveNotification(qsTr("Voice message could not be recorded: %1").arg(errorString))
					}

					function startRecording() {
						outputLocation = MediaUtils.newAudioFileUrl()
						record()
					}

					function cancel() {
						canceled = true
						stop()
					}
				}
			}

			MediaDevices {
				id: mediaDevices
			}
		}
	}

	// Shortcut to prepare a possible correction of a message older than the currently selected one.
	Shortcut {
		sequence: "Ctrl+Up"
		onActivated: {
			const correctableMessageIndex = root.chatPage.chatController.messageModel.nextCorrectableMessageIndex(root.chatPage.messageListView.currentIndex + 1)

			if (correctableMessageIndex !== -1) {
				root.prepareCorrectionByShortcut(correctableMessageIndex)
			}
		}
	}

	// Shortcut to prepare a possible correction of a message more recent than the currently selected one.
	Shortcut {
		sequence: "Ctrl+Down"
		onActivated: {
			const correctableMessageIndex = root.chatPage.chatController.messageModel.previousCorrectableMessageIndex(root.chatPage.messageListView.currentIndex - 1)

			if (correctableMessageIndex !== -1) {
				root.prepareCorrectionByShortcut(correctableMessageIndex)
			} else if (root.composition.replaceId) {
				root.clear()
			}
		}
	}

	/**
	 * Forces the active focus on desktop devices.
	 *
	 * The focus is not forced on mobile devices because the soft keyboard would otherwise pop up.
	 */
	function forceActiveFocus() {
		if (!Kirigami.Settings.isMobile) {
			messageArea.forceActiveFocus()
		}
	}

	function prepareQuote(body) {
		messageArea.insert(0, Utils.quote(body))
	}

	function prepareCorrection(replaceId, replyToJid, replyToGroupChatParticipantId, replyToName, replyId, replyQuote, body, spoilerHint) {
		composition.replaceId = replaceId
		composition.originalBody = body
		composition.isSpoiler = spoilerHint.length

		prepareReplyData(replyToJid, replyToGroupChatParticipantId, replyToName, replyId, replyQuote)
		prepareUiForCorrection(replaceId, replyToJid, replyToGroupChatParticipantId, replyToName, replyId, replyQuote, body, spoilerHint)
	}

	function prepareCorrectionByShortcut(correctableMessageIndex) {
		chatPage.messageListView.currentIndex = correctableMessageIndex
		const message = messageListView.currentItem
		prepareCorrection(message.msgId, message.replyToJid, message.replyToGroupChatParticipantId, message.replyToName, message.replyId, message.replyQuote, message.messageBody, message.spoilerHint)
	}

	function prepareUiForCorrection(replaceId, replyToJid, replyToGroupChatParticipantId, replyToName, replyId, replyQuote, body, spoilerHint) {
		messageArea.text = body
		spoilerHintArea.text = spoilerHint

		// Move the cursor to the end of the text being corrected and focus it.
		messageArea.cursorPosition = messageArea.text.length
		forceActiveFocus()
	}

	function setCurrentItemToMessageBeingCorrected() {
		const replaceId = composition.replaceId

		if (replaceId) {
			root.chatPage.messageListView.currentIndex = root.chatPage.chatController.messageModel.searchMessageById(replaceId)
		}
	}

	function cancelOngoingCorrection(messageId) {
		if (root.composition.replaceId === messageId) {
			clear()
		}
	}

	function prepareReply(replyToJid, replyToGroupChatParticipantId, replyToName, replyId, replyQuote) {
		prepareReplyData(replyToJid, replyToGroupChatParticipantId, replyToName, replyId, replyQuote)
		forceActiveFocus()
	}

	function prepareReplyData(replyToJid, replyToGroupChatParticipantId, replyToName, replyId, replyQuote) {
		composition.replyToJid = replyToJid
		composition.replyToGroupChatParticipantId = replyToGroupChatParticipantId
		composition.replyToName = replyToName
		composition.replyId = replyId
		composition.replyQuote = replyQuote
	}

	function cancelOngoingReply(messageId) {
		if (root.composition.replyId === messageId) {
			cancelReply()
		}
	}

	function cancelReply() {
		root.composition.replyToJid = ""
		root.composition.replyToGroupChatParticipantId = ""
		root.composition.replyToName = ""
		root.composition.replyId = ""
		root.composition.replyQuote = ""

		forceActiveFocus()
	}

	/**
	 * Handles characters used for special actions.
	 */
	function handleShortcuts() {
		const currentCharacter = messageArea.getText(messageArea.cursorPosition - 1, messageArea.cursorPosition)

		if (emojiPicker) {
			if (currentCharacter === "" || currentCharacter === " " || currentCharacter === "\n") {
				emojiPicker.close()
				return
			}

			const searchedEmojiText = emojiPicker.searchedText

			// Handle the deletion or addition of characters.
			if (lastMessageLength > messageArea.text.length) {
				emojiPicker.search(searchedEmojiText.substr(0, searchedEmojiText.length - 1))
			} else if (lastMessageLength < messageArea.text.length) {
				emojiPicker.search(searchedEmojiText + currentCharacter)
			}
		} else if (currentCharacter === Utils.emojiPrefix) {
			if (messageArea.cursorPosition !== 1) {
				const predecessorOfCurrentCharacter = messageArea.getText(messageArea.cursorPosition - 2, messageArea.cursorPosition - 1)
				if (predecessorOfCurrentCharacter === " " || predecessorOfCurrentCharacter === "\n") {
					openEmojiPicker()
				}
			} else {
				openEmojiPicker()
			}
		} else if (participantPicker) {
			if (currentCharacter === "" || currentCharacter === " " || currentCharacter === "\n") {
				participantPicker.close()
				return
			}

			const searchedParticipantText = participantPicker.searchedText

			// Handle the deletion or addition of characters.
			if (lastMessageLength > messageArea.text.length) {
				participantPicker.search(searchedParticipantText.substr(0, searchedParticipantText.length - 1))
			} else if (lastMessageLength < messageArea.text.length) {
				participantPicker.search(searchedParticipantText + currentCharacter)
			}
		} else if (root.chatPage.chatController.rosterItem.isGroupChat && currentCharacter === Utils.groupChatUserMentionPrefix) {
			if (messageArea.cursorPosition !== 1) {
				const predecessorOfCurrentCharacter = messageArea.getText(messageArea.cursorPosition - 2, messageArea.cursorPosition - 1)
				if (predecessorOfCurrentCharacter === " " || predecessorOfCurrentCharacter === "\n") {
					openParticipantPicker()
				}
			} else {
				openParticipantPicker()
			}
		}

		lastMessageLength = messageArea.text.length
	}

	function openEmojiPicker() {
		openOverlay(emojiPickerComponent)
	}

	function openParticipantPicker() {
		openOverlay(participantPickerComponent)
	}

	function calculateCursorFollowingDialogX(dialogWidth) {
		const cursorRectangle = lastFixedCursorRectangle
		const cursorX = leftPadding + messageArea.x + cursorRectangle.x

		if (chatPage.width > dialogWidth) {
			const cutOffWidth = cursorX + dialogWidth - chatPage.width
			const sceneX = mapToItem(null, cursorX, cursorRectangle.y).x

			return cutOffWidth > 0 ? sceneX - cutOffWidth : sceneX
		}

		return pageStack.wideMode ? chatPage.x : 0
	}

	function calculateCursorFollowingDialogY(dialogHeight) {
		// Used to trigger a reevaluation of y if the window's height changes.
		const windowHeight = applicationWindow().height
		const cursorRectangle = messageArea.cursorRectangle

		return mapToItem(null, cursorRectangle.x, cursorRectangle.y).y - dialogHeight
	}

	function clearUi() {
		messageArea.clear()
		spoilerHintArea.clear()
		expansionArea.close()
	}

	function clear() {
		composition.clear()
		clearUi()
	}
}
