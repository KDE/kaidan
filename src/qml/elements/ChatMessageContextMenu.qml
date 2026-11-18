// SPDX-FileCopyrightText: 2020 Melvin Keskin <melvo@olomono.de>
// SPDX-FileCopyrightText: 2020 Yury Gubich <blue@macaw.me>
// SPDX-FileCopyrightText: 2021 Linus Jahn <lnj@kaidan.im>
// SPDX-FileCopyrightText: 2022 Jonah Brüchert <jbb@kaidan.im>
// SPDX-FileCopyrightText: 2023 Tibor Csötönyi <work@taibsu.de>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

import im.kaidan.kaidan

/**
 * This is a context menu with entries used for chat messages.
 */
Kirigami.Dialog {
	id: root

	required property Item message
	property var file: null
	readonly property bool localFileAvailable: file && file.locallyAvailable
	property bool currentIndexResetOnClosing: true
	readonly property bool removalPending: message.removalPending
	readonly property bool removalFailed: message.removalFailed
	readonly property bool removalRetryable: removalFailed && message.chatController.messageModel.canRetryMessageRetraction(message.modelIndex)

	padding: Kirigami.Units.smallSpacing
	background: Kirigami.ShadowedRectangle {
		color: primaryBackgroundColor
		radius: height / 2
		shadow.color: Qt.darker(color, 2)
		shadow.size: 6
	}
	header: null
	footer: null
	// Ensure that the whole content is always inside of the visible area.
	onImplicitWidthChanged: position(x, y)
	onClosed: {
		if (currentIndexResetOnClosing) {
			message.messageListView.restorePreviousCurrentIndex()
		}

		if (root.message.chatController.messageBodyToForward) {
			pageStack.get(0).forceActiveFocus()
		}

		destroy()
	}

	Behavior on implicitWidth {
		SmoothedAnimation {
			duration: Kirigami.Units.longDuration
		}
	}

	RowLayout {
		id: contentArea
		// Fix no buttons being shown.
		implicitHeight: 1

		ChatMessageContextMenuButton {
			text: qsTr("Remove file")
			icon.source: "list-remove-symbolic"
			contextMenu: root
			shown: root.localFileAvailable
			onClicked: root.message.chatController.messageModel.deleteFile(root.message.msgId, file)
		}

		ChatMessageContextMenuButton {
			text: qsTr("Open file in folder")
			icon.source: "folder-symbolic"
			contextMenu: root
			shown: root.localFileAvailable
			onClicked: MediaUtils.openFileInFolder(root.file.localFileUrl)
		}

		Kirigami.Separator {
			visible: root.localFileAvailable
			Layout.fillHeight: true
		}

		ChatMessageContextMenuButton {
			text: {
				if (root.removalFailed) {
					return qsTr("Retry removal")
				}

				// A message that could not be encrypted is only sent unencrypted after the user has
				// disabled the encryption for the chat.
				if (root.message.encryption !== Encryption.NoEncryption && !root.message.chatController.isEncryptionEnabled) {
					return qsTr("Resend unencrypted")
				}

				return qsTr("Resend")
			}
			icon.source: "view-refresh-symbolic"
			contextMenu: root
			shown: root.removalRetryable || (!root.removalPending && !root.removalFailed && root.message.deliveryState === Enums.Error)
			onClicked: {
				if (root.removalFailed) {
					root.message.chatController.messageModel.retryMessageRetraction(root.message.modelIndex)
				} else {
					root.message.chatController.messageModel.resendMessage(root.message.modelIndex)
				}
			}
		}

		ChatMessageContextMenuButton {
			text: qsTr("React")
			icon.source:  "emoji-people-symbolic"
			iconFallback: "smiley-add"
			contextMenu: root
			shown: {
				// Do not allow to send reactions if the message has not yet got a stanza ID from
				// the server to be referenced by.
				if (root.message.isGroupChatMessage &&
					root.message.deliveryState !== Enums.Sent &&
					root.message.deliveryState !== Enums.Delivered) {
					return false
				}

				return !root.removalPending && !root.removalFailed && !root.message.displayedReactions.length && !root.message.groupChatInvitationJid && !root.message.chatController.rosterItem.isDeletedGroupChat
			}
			onClicked: {
				root.message.openReactionEmojiPicker()
				root.currentIndexResetOnClosing = false
			}
		}

		ChatMessageContextMenuButton {
			text: qsTr("Reply")
			icon.source: "mail-reply-sender-symbolic"
			contextMenu: root
			shown: {
				// Do not allow to reply if the message has not yet got a stanza ID from the
				// server to be referenced by.
				if (root.message.isGroupChatMessage &&
					root.message.deliveryState !== Enums.Sent &&
					root.message.deliveryState !== Enums.Delivered) {
					return false
				}

				return !root.removalPending && !root.removalFailed && !root.message.groupChatInvitationJid && !root.message.chatController.rosterItem.isDeletedGroupChat
			}
			onClicked: root.message.sendingPane.prepareReply(root.message.senderJid, root.message.groupChatSenderId, root.message.senderName, root.message.msgId, root.message.messageBody)
		}

		ChatMessageContextMenuButton {
			text: qsTr("Quote")
			icon.source: "mail-reply-all-symbolic"
			contextMenu: root
			shown: !root.removalPending && !root.removalFailed && root.message.messageBody && !root.message.groupChatInvitationJid && !root.message.chatController.rosterItem.isDeletedGroupChat
			onClicked: root.message.sendingPane.prepareQuote(root.message.messageBody)
		}

		ChatMessageContextMenuButton {
			text: qsTr("Forward")
			icon.source: "mail-forward-symbolic"
			contextMenu: root
			shown: root.message.messageBody
			onClicked: {
				root.message.chatController.messageBodyToForward = root.message.messageBody

				if (!pageStack.wideMode) {
					pageStack.goBack()
				}
			}
		}

		ChatMessageContextMenuButton {
			text: qsTr("Copy")
			icon.source: "edit-copy-symbolic"
			contextMenu: root
			shown: root.message.messageBody || root.message.spoilerHint
			onClicked: {
				if (!root.message.isSpoiler || root.message && root.message.isShowingSpoiler) {
					Utils.copyToClipboard(root.message.messageBody)
				} else {
					Utils.copyToClipboard(root.message.spoilerHint)
				}
			}
		}

		ChatMessageContextMenuButton {
			text: qsTr("Edit")
			icon.source: "document-edit-symbolic"
			contextMenu: root
			shown: root.message.chatController.messageModel.canCorrectMessage(root.message.modelIndex)
			onClicked: {
				root.message.sendingPane.prepareCorrection(root.message.msgId, root.message.replyToJid, root.message.replyToGroupChatParticipantId, root.message.replyToName, root.message.replyId, root.message.replyQuote, root.message.messageBody, root.message.spoilerHint)
				root.currentIndexResetOnClosing = false
			}
		}

		ChatMessageContextMenuButton {
			text: qsTr("Mark")
			icon.source: "mail-mark-important-symbolic"
			contextMenu: root
			shown: !root.message.marked
			onClicked: root.message.chatController.messageModel.setMessageMarked(root.message.modelIndex, true)
		}

		ChatMessageContextMenuButton {
			text: qsTr("Block and report")
			icon.source: "mail-mark-junk-symbolic"
			contextMenu: root
			shown: !root.message.isOwn
				&& !root.message.isGroupChatMessage
				&& !root.message.groupChatInvitationJid
				&& root.message.stanzaId
				&& root.message.chatController.account.settings.blockingReportsSupported
			onClicked: {
				root.message.openBlockingReportDialog()
				root.currentIndexResetOnClosing = false
			}
		}

		ChatMessageContextMenuButton {
			text: root.message.chatController.messageModel.canRetractMessage(root.message.modelIndex) ? qsTr("Remove") : qsTr("Remove from this device")
			icon.source: "edit-delete-symbolic"
			contextMenu: root
			shown: !root.removalPending
			onClicked: {
				root.currentIndexResetOnClosing = false

				if (root.message.messageListView.currentIndex === root.message.messageListView.previousCurrentIndex) {
					// Ensure that no message is highlighted after removing the message if it was already highlighted before opening the context menu.
					// That is needed because the current index would otherwise be set to the original index of the removed message.
					root.message.messageListView.resetCurrentIndex()
				} else {
					// Ensure that the previous current item is highlighted again after root.message is removed from the model.
					// That cannot be done on closing the context menu because if the message is removed from its ListView afterwards, the current index is set to the original index of the removed message.
					root.message.messageListView.restorePreviousCurrentIndex()
				}

				root.message.sendingPane.cancelOngoingCorrection(root.message.msgId)
				root.message.sendingPane.cancelOngoingReply(root.message.msgId)

				root.message.chatController.messageModel.removeMessage(root.message.msgId)
			}
		}
	}

	function expandButtons() {
		const contentAreaChildren = contentArea.children

		for (let i in contentAreaChildren) {
			let child = contentAreaChildren[i]

			if (child instanceof ChatMessageContextMenuButton) {
				let expansionTimer = child.expansionTimer
				expansionTimer.interval = Kirigami.Units.veryShortDuration * 0.1
				expansionTimer.start()
			}
		}
	}

	function show(mouseArea, selectedFile) {
		message.messageListView.setCurrentIndex(root.message.modelIndex)

		if (selectedFile === undefined) {
			file = null
		} else {
			file = selectedFile
		}

		const absolutePosition = mouseArea.mapToGlobal(mouseArea.mouseX, mouseArea.mouseY)
		position(absolutePosition.x, absolutePosition.y)

		expandButtons()
		open()
	}

	function position(xPosition, yPosition) {
		const messageListView = message.messageListView
		const messageListViewRightEdgeX = messageListView.mapToGlobal(messageListView.x, messageListView.y).x + messageListView.width
		const rightEdgeX = xPosition + implicitWidth

		if (rightEdgeX >= messageListViewRightEdgeX) {
			const hiddenWidth = rightEdgeX - messageListViewRightEdgeX
			x = Math.round(xPosition - hiddenWidth)
		} else {
			x = Math.round(xPosition)
		}

		y = Math.round(yPosition)
	}
}
