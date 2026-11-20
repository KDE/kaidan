// SPDX-FileCopyrightText: 2017 Jonah Brüchert <jbb@kaidan.im>
// SPDX-FileCopyrightText: 2017 Linus Jahn <lnj@kaidan.im>
// SPDX-FileCopyrightText: 2017 Ilya Bizyaev <bizyaev@zoho.com>
// SPDX-FileCopyrightText: 2021 Melvin Keskin <melvo@olomono.de>
// SPDX-FileCopyrightText: 2021 Mathis Brüchert <mbblp@protonmail.ch>
// SPDX-FileCopyrightText: 2023 Tibor Csötönyi <work@taibsu.de>
// SPDX-FileCopyrightText: 2023 Mathis Brüchert <mbb@kaidan.im>
// SPDX-FileCopyrightText: 2023 Filipe Azevedo <pasnox@gmail.com>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard

import im.kaidan.kaidan

import "fields"

ConfirmationArea {
	id: root

	property Account account
	property alias jidField: jidField
	property alias jid: jidField.text
	property alias name: nameField.text
	property string xmppUri

	confirmationButton {
		text: qsTr("Add")
		onClicked: {
			if (jidField.valid) {
				busy = true

				// If the user inserted an XMPP URI into jidField, process that URI including possible trust decisions.
				// Otherwise, simply add the contact.
				switch (account.rosterController.addContactWithUri(xmppUri, name)) {
				case RosterController.ContactAdditionWithUriResult.AddingContact:
					// Try to authenticate or distrust keys.
					switch (account.encryptionController.makeTrustDecisionsWithUri(xmppUri)) {
					case EncryptionController.TrustDecisionWithUriResult.MakingTrustDecisions:
						showPassiveNotification(qsTr("Trust decisions made for contact"), Kirigami.Units.veryLongDuration * 4)
						break
					case EncryptionController.TrustDecisionWithUriResult.JidUnexpected:
						break
					case EncryptionController.TrustDecisionWithUriResult.InvalidUri:
						break
					}

					break
				case RosterController.ContactAdditionWithUriResult.ContactExists:
					break
				case RosterController.ContactAdditionWithUriResult.InvalidUri:
					const accountJid = account.settings.jid

					if (RosterModel.hasItem(accountJid, jid)) {
						MainController.openChatPageRequested(accountJid, jid)
					} else {
						account.rosterController.addContact(jid, name)
					}

					break
				}
			} else {
				jidField.forceActiveFocusToCorrect()
			}
		}
	}
	loadingArea.description: qsTr("Adding contact…")

	JidField {
		id: jidField
		// TODO: Replace onTextChanged with onTextEdited and "else if" with "else" once Kirigami Addons > v1.12.1 is required by Kaidan.
		onTextChanged: {
			const xmppUriJid = Utils.jid(text)

			if (xmppUriJid) {
				// If the user inserts an XMPP URI into jidField, cache that URI in the background and set jidField.text to the URI's JID.
				root.xmppUri = text
				text = xmppUriJid
			} else if (text !== Utils.jid(root.xmppUri)) {
				// Reset a cached URI if jidField.text is changed afterwards.
				root.xmppUri = ""
			}
		}
		onAccepted: nameField.forceActiveFocus()
	}

	Field {
		id: nameField
		label: qsTr("Name (optional)")
		inputMethodHints: Qt.ImhPreferUppercase
		onAccepted: confirmationButton.animateClick()
	}

	Connections {
		target: RosterModel

		function onItemAdded(item) {
			const accountJid = item.accountJid
			const jid = item.jid

			if (accountJid === root.account.settings.jid && jid === root.jid) {
				MainController.openChatPageRequested(accountJid, jid)
			}
		}
	}
}
