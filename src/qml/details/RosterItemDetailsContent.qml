// SPDX-FileCopyrightText: 2023 Melvin Keskin <melvo@olomono.de>
// SPDX-FileCopyrightText: 2023 Filipe Azevedo <pasnox@gmail.com>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard

import im.kaidan.kaidan

import "../elements"

DetailsContent {
	id: root

	property ChatController chatController

	account: chatController.account
	automaticMediaDownloadsDelegate {
		model: [
			{
				display: qsTr("Account default"),
				value: RosterItem.AutomaticMediaDownloadsRule.Account
			},
			{
				display: qsTr("Never"),
				value: RosterItem.AutomaticMediaDownloadsRule.Never
			},
			{
				display: qsTr("Always"),
				value: RosterItem.AutomaticMediaDownloadsRule.Always
			}
		]
		textRole: "display"
		valueRole: "value"
		currentIndex: automaticMediaDownloadsDelegate.indexOf(root.chatController.rosterItem.automaticMediaDownloadsRule)
		onActivated: root.chatController.account.rosterController.setAutomaticMediaDownloadsRule(root.chatController.jid, automaticMediaDownloadsDelegate.currentValue)
	}
	vCardArea.visible: vCardRepeater.count
	vCardExpansionButton {
		visible: vCardRepeater.count > 3
		checked: !visible
	}
	encryptionArea.delegates: [
		FormCard.FormHeader {
			title: qsTr("Encryption")
		},

		FormComboBoxDelegate {
			text: qsTr("Selected encryption")
			description: qsTr("End-to-end encryption with OMEMO 2 ensures that nobody else than you and your chat partners can read or modify the data you exchange. Legacy OMEMO is used for devices not supporting OMEMO 2. It only encrypts the message text, not other data such as read markers or reactions. Files are not sent to those devices.")
			model: [
				{
					display: qsTr("Account default"),
					value: RosterItem.EncryptionRule.Account
				},
				{
					display: qsTr("OMEMO 2"),
					value: RosterItem.EncryptionRule.Omemo2
				},
				{
					display: qsTr("OMEMO 2 and legacy OMEMO"),
					value: RosterItem.EncryptionRule.Omemo2AndOmemo0
				},
				{
					display: qsTr("No encryption"),
					value: RosterItem.EncryptionRule.NoEncryption
				}
			]
			textRole: "display"
			valueRole: "value"
			currentIndex: indexOf(root.chatController.encryptionRule)
			onActivated: root.chatController.encryptionRule = currentValue
		}
	]
	rosterGoupListView {
		header: Loader {
			sourceComponent: root.chatController.account.settings.enabled ? rosterGroupComponent : null
			width: ListView.view.width

			Component {
				id: rosterGroupComponent

				FormCard.FormCard {
					Kirigami.Theme.colorSet: Kirigami.Theme.Window

					FormCard.AbstractFormDelegate {
						background: null
						contentItem: RowLayout {
							spacing: FormCard.FormCardUnits.horizontalSpacing

							Controls.TextField {
								id: rosterGroupField
								placeholderText: qsTr("New label")
								enabled: !rosterGroupBusyIndicator.visible
								Layout.fillWidth: true
								onAccepted: rosterGroupAdditionButton.clicked()
								onVisibleChanged: {
									if (visible) {
										clear()
										forceActiveFocus()
									}
								}
							}

							IconButton {
								id: rosterGroupAdditionButton
								text: qsTr("Add label")
								icon.source: "list-add-symbolic"
								enabled: rosterGroupField.text.length
								visible: !rosterGroupBusyIndicator.visible
								onClicked: {
									let groups = root.chatController.rosterItem.groups

									if (groups.includes(rosterGroupField.text)) {
										rosterGroupField.clear()
									} else if (enabled) {
										rosterGroupBusyIndicator.visible = true

										groups.push(rosterGroupField.text)
										root.chatController.account.rosterController.updateGroups(root.chatController.jid, groups)

										rosterGroupField.clear()
									}

									rosterGroupField.forceActiveFocus()
								}
							}

							Controls.BusyIndicator {
								id: rosterGroupBusyIndicator
								visible: false
								implicitWidth: rosterGroupAdditionButton.implicitWidth
								implicitHeight: rosterGroupAdditionButton.implicitHeight
							}

							Connections {
								target: root.chatController.account.rosterController

								function onGroupsChanged() {
									rosterGroupBusyIndicator.visible = false
									rosterGroupField.forceActiveFocus()
								}
							}
						}
					}
				}
			}
		}
		delegate: FormCard.FormSwitchDelegate {
			id: rosterGroupDelegate
			text: modelData
			enabled: root.chatController.account.settings.enabled
			checked: root.chatController.rosterItem.groups.includes(modelData)
			width: ListView.view.width
			onClicked: {
				let groups = root.chatController.rosterItem.groups

				if (checked) {
					groups.push(modelData)
				} else {
					groups.splice(groups.indexOf(modelData), 1)
				}

				root.chatController.account.rosterController.updateGroups(root.chatController.jid, groups)
			}

			Connections {
				target: root.chatController

				// TODO: Remove the following once fixed in Kirigami Addons.
				function onRosterItemChanged() {
					// Update the "checked" value of "rosterGroupDelegate" as a workaround because
					// "FormCard.FormSwitchDelegate" does not listen to changes of
					// "root.chatController.rosterItem.groups".
					rosterGroupDelegate.checked = root.chatController.rosterItem.groups.includes(modelData)
				}
			}
		}
	}
}
