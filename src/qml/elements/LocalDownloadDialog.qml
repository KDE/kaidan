// SPDX-FileCopyrightText: 2026 Linus Jahn <lnj@kaidan.im>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import org.kde.kirigamiaddons.formcard as FormCard

/**
 * Dialog for confirming the download of a file from a device within the local network.
 *
 * The sender of the file chooses the address. Requesting it could trigger an action on that device.
 */
Dialog {
	id: root

	property string host
	property var download

	title: qsTr("Download from local network?")

	ConfirmationArea {
		confirmationButton.text: qsTr("Download anyway")
		confirmationButton.onClicked: {
			root.download()
			root.close()
		}

		FormCard.FormTextDelegate {
			text: root.host
			description: qsTr("The sender wants you to download a file from this device or your local network. That could trigger unwanted actions there. Only continue if you know that address.")
		}
	}
}
