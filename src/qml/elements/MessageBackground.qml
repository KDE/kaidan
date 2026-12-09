// SPDX-FileCopyrightText: 2021 Jan Blackquill <uhhadd@gmail.com>
// SPDX-FileCopyrightText: 2021 Linus Jahn <lnj@kaidan.im>
// SPDX-FileCopyrightText: 2023 Melvin Keskin <melvo@olomono.de>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Effects
import QtQuick.Layouts
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami

import im.kaidan.kaidan

Item {
	id: root

	property QtObject message
	property color color: message.isOwn ? rightMessageBubbleColor : primaryBackgroundColor
	property int tailSize: Kirigami.Units.largeSpacing
	property bool showTail: true
	property alias dummy: dummy
	readonly property alias metaInfo: metaInfo
	property bool highlighted
	readonly property color _highlightColor: {
		const accentColor = Kirigami.Theme.disabledTextColor
		return Qt.tint(color, Qt.rgba(accentColor.r, accentColor.g, accentColor.b, 0.35))
	}

	clip: true

	Item {
		id: tailBase
		clip: true
		visible: false
		anchors {
			top: parent.top
			bottom: parent.bottom
			left: root.message.isOwn ? mainBG.right : parent.left
			right: root.message.isOwn ? parent.right : mainBG.left
			leftMargin: root.message.isOwn ? -root.tailSize : -root.tailSize * 2
			rightMargin: root.message.isOwn ? -root.tailSize * 2 : -root.tailSize
		}

		Rectangle {
			color: root.highlighted ? root._highlightColor : mainBG.color
			anchors.fill: parent
			anchors.bottomMargin: mainBG.radius
			anchors.leftMargin: root.message.isOwn ? -root.tailSize : 0
			anchors.rightMargin: root.message.isOwn ? 0 : -root.tailSize

			Behavior on color {
				ColorAnimation {
					duration: Kirigami.Units.longDuration
					easing.type: Easing.InOutQuad
				}
			}
		}
	}

	Item {
		id: tailMask
		visible: false
		width: tailBase.width
		height: tailBase.height
		layer.enabled: true
		layer.smooth: true

		Kirigami.ShadowedRectangle {
			anchors.fill: parent
			anchors.leftMargin: root.message.isOwn ? root.tailSize : 0
			anchors.rightMargin: root.message.isOwn ? 0 : root.tailSize
			width: root.tailSize * 3
			color: "black"
			corners {
				topLeftRadius: root.message.isOwn ? root.tailSize * 10 : 0
				topRightRadius: root.message.isOwn ? 0 : root.tailSize * 10
				bottomRightRadius: 0
				bottomLeftRadius: 0
			}
		}
	}

	MultiEffect {
		source: root.showTail ? tailBase : null
		maskEnabled: true
		maskSource: tailMask
		maskInverted: true
		maskThresholdMin: 0.5
		maskSpreadAtMin: 1.0
		anchors.fill: tailBase
	}

	Rectangle {
		id: mainBG
		radius: roundedCornersRadius
		color: root.color
		border {
			color: root.highlighted ? root._highlightColor : parent.color
			width: 2

			Behavior on color {
				ColorAnimation {
					duration: Kirigami.Units.longDuration
					easing.type: Easing.InOutQuad
				}
			}
		}
		anchors.fill: parent
		anchors.leftMargin: root.message.isOwn ? 0 : root.tailSize
		anchors.rightMargin: root.message.isOwn ? root.tailSize : 0
	}

	RowLayout {
		id: metaInfo
		spacing: Kirigami.Units.smallSpacing
		anchors {
			bottom: parent.bottom
			right: mainBG.right
			margins: Kirigami.Units.smallSpacing
		}

		// warning for different encryption corner cases
		ScalableText {
			text: {
				if (!root.message.isEncrypted) {
					// Set a warning text for unencrypted messages. Messages that could not be decrypted are only marked by an icon.
					if (root.message.chatController.isEncryptionEnabled && !root.message.isUndecryptable) {
						// Encryption is set for the current chat but this message is unencrypted.
						return qsTr("Unencrypted")
					}
				} else if (root.message.chatController.isEncryptionEnabled && root.message.trustLevel === Message.TrustLevel.Untrusted) {
					// Encryption is set for the current chat but the key of this message's sender
					// is not trusted.
					return qsTr("Untrusted")
				}

				return ""
			}
			visible: text.length
			color: Kirigami.Theme.neutralTextColor
			font.italic: true
			scaleFactor: 0.9
		}

		ScalableText {
			text: root.message.errorText
			visible: text.length
			color: Kirigami.Theme.negativeTextColor
			scaleFactor: 0.9
		}

		ScalableText {
			text: root.message.time
			color: Kirigami.Theme.disabledTextColor
			opacity: 0.5
			scaleFactor: 0.9
		}

		Kirigami.Icon {
			source: root.message.isEncrypted ? "channel-secure-symbolic" : "channel-insecure-symbolic"
			Layout.preferredWidth: Kirigami.Units.iconSizes.small
			Layout.preferredHeight: Layout.preferredWidth
		}

		Kirigami.Icon {
			source: {
				const trustLevel = root.message.trustLevel

				if (trustLevel === Message.TrustLevel.Authenticated) {
					return "security-high-symbolic"
				}

				if (trustLevel === Message.TrustLevel.Trusted) {
					return "security-medium-symbolic"
				}

				return "security-low-symbolic"
			}
			visible: root.message.isEncrypted
			Layout.preferredWidth: Kirigami.Units.iconSizes.small
			Layout.preferredHeight: Layout.preferredWidth
		}

		Kirigami.Icon {
			source: "document-edit-symbolic"
			visible: message.edited
			Layout.preferredWidth: Kirigami.Units.iconSizes.small
			Layout.preferredHeight: Layout.preferredWidth
		}

		Kirigami.Icon {
			source: "edit-delete-symbolic"
			visible: message.removalPending || message.removalFailed
			Layout.preferredWidth: Kirigami.Units.iconSizes.small
			Layout.preferredHeight: Layout.preferredWidth
		}

		Kirigami.Icon {
			source: message.deliveryStateIcon
			visible: message.isOwn && source
			color: Kirigami.Theme.positiveTextColor
			isMask: message.deliveryState === Enums.DeliveryState.Delivered
			Layout.preferredWidth: Kirigami.Units.iconSizes.small
			Layout.preferredHeight: Layout.preferredWidth

			MouseArea {
				id: checkmarkMouseArea
				anchors.fill: parent
				hoverEnabled: true
			}

			Controls.ToolTip {
				text: message.deliveryStateName
				visible: checkmarkMouseArea.containsMouse
				delay: 500
			}
		}
	}

	Controls.Label {
		id: dummy
		text: Utils.messageBubblePaddingCharacter
	}
}
