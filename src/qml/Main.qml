// SPDX-FileCopyrightText: 2016 geobra <s.g.b@gmx.de>
// SPDX-FileCopyrightText: 2016 Marzanna <MRZA-MRZA@users.noreply.github.com>
// SPDX-FileCopyrightText: 2016 Linus Jahn <lnj@kaidan.im>
// SPDX-FileCopyrightText: 2016 Jonah Brüchert <jbb@kaidan.im>
// SPDX-FileCopyrightText: 2017 Ilya Bizyaev <bizyaev@zoho.com>
// SPDX-FileCopyrightText: 2018 Nicolas Fella <nicolas.fella@gmx.de>
// SPDX-FileCopyrightText: 2019 Melvin Keskin <melvo@olomono.de>
// SPDX-FileCopyrightText: 2023 Bhavy Airi <airiraghav@gmail.com>
// SPDX-FileCopyrightText: 2023 Filipe Azevedo <pasnox@gmail.com>
// SPDX-FileCopyrightText: 2023 Mathis Brüchert <mbb@kaidan.im>
// SPDX-FileCopyrightText: 2024 Filipe Azevedo <pasnox@gmail.com>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtQml.Models
import QtQuick.Controls.Material as Material
import org.kde.kirigami as Kirigami

import im.kaidan.kaidan

import "details"
import "elements"
import "registration"

Kirigami.ApplicationWindow {
	id: root

	property bool quitForced: false
	readonly property color primaryBackgroundColor: Kirigami.Theme.backgroundColor
	readonly property color secondaryBackgroundColor: {
		const accentColor = Kirigami.Theme.textColor
		return Qt.tint(primaryBackgroundColor, Qt.rgba(accentColor.r, accentColor.g, accentColor.b, 0.05))
	}
	readonly property color tertiaryBackgroundColor: {
		const accentColor = secondaryBackgroundColor
		return Qt.tint(primaryBackgroundColor, Qt.rgba(accentColor.r, accentColor.g, accentColor.b, 0.8))
	}
	readonly property real reducedBackgroundOpacity: 0.4
	// radius for using rounded corners
	readonly property int roundedCornersRadius: Kirigami.Units.smallSpacing * 2.5
	readonly property int largeButtonWidth: Kirigami.Units.gridUnit * 25
	readonly property int smallButtonWidth: Kirigami.Theme.defaultFont.pixelSize * 2.9

	minimumHeight: 300
	minimumWidth: 300
	pageStack.globalToolBar {
		style: Kirigami.ApplicationHeaderStyle.None
		preferredHeight: Kirigami.Units.iconSizes.large + Kirigami.Units.smallSpacing * 4
	}
	globalDrawer: GlobalDrawer {}
	onClosing: close => {
		// Disconnect from the server when the application window is closed but before the application
		// is quit.
		if (!quitForced) {
			if (AccountController.logOutAllAccountsToQuit()) {
				close.accepted = false
				forcedClosingTimer.start()
			}
		}
	}
	Component.onCompleted: {
		HostCompletionModel.rosterModel = RosterModel
		HostCompletionModel.aggregateKnownProviders()

		// Restore the latest application window state if it is stored.
		if (!Kirigami.Settings.isMobile) {
			const latestPosition = Settings.windowPosition
			root.x = latestPosition.x
			root.y = latestPosition.y

			// Limit the size to the available screen space.
			// The default size or the stored size (e.g., on another screen) might not fit onto the screen.
			const latestSize = Settings.windowSize
			const width = latestSize.width > 0 ? latestSize.width : Kirigami.Units.gridUnit * 85
			const height = latestSize.width > 0 ? latestSize.height : Kirigami.Units.gridUnit * 55
			root.width = Math.min(width, Screen.desktopAvailableWidth)
			root.height = Math.min(height, Screen.desktopAvailableHeight)

			// Use the whole screen if the window would not fit onto it.
			// Its frame is not part of the size and needs space as well.
			if (width >= Screen.desktopAvailableWidth || height >= Screen.desktopAvailableHeight) {
				root.visibility = Window.Maximized
			}
		}
	}
	Component.onDestruction: {
		// Store the application window state for restoring the latest state on the next start.
		if (!Kirigami.Settings.isMobile) {
			Settings.windowPosition = Qt.point(x, y)
			Settings.windowSize = Qt.size(width, height)
		}
	}

	StatusBar {
		color: Material.Material.color(Material.Material.Green, Material.Material.Shade700)
	}

	Component {
		id: rosterPage

		RosterPage {}
	}

	Component {
		id: emptyChatPage

		EmptyChatPage {}
	}

	Component {
		id: callPage

		CallPage {}
	}

	// Forces closing the application if the client does not disconnect from the server.
	// That can happen if there are connection problems.
	Timer {
		id: forcedClosingTimer
		interval: 5000
		onTriggered: {
			quitForced = true
			close()
		}
	}

	Connections {
		target: MainController

		function onRaiseWindowRequested() {
			if (!root.active) {
				Utils.restoreMinimizedWindow(root)
				root.raise()
				root.requestActivate()
			}
		}

		function onPassiveNotificationRequested(text, duration) {
			if (duration.length) {
				showPassiveNotification(text, duration)
			} else {
				passiveNotification(text)
			}
		}

		function onActiveCallChanged() {
			if (MainController.activeCall) {
				openPage(callPage)
			}
		}
	}

	Connections {
		target: AccountController

		function onAccountAvailable() {
			openChatView()
		}

		function onAccountAdded(account) {
			openChatView()
		}

		function onAllAccountsLoggedOutToQuit() {
			root.close()
		}
	}

	// Handle blocking-related passive notifications globally, exactly once per account.
	// This must not live inside a page or dialog: it has to react to (un)blocking regardless of
	// where it is triggered from (e.g., contact details or account details) without showing the
	// notification multiple times, and the undo action must survive the destruction of the dialog
	// from which (un)blocking was triggered.
	Instantiator {
		model: AccountController.accounts
		delegate: Connections {
			required property var modelData

			target: modelData.blockingController

			function onUnblocked(jid) {
				// Show a passive notification when a JID that is not in the roster is unblocked and
				// provide an option to undo that.
				// JIDs in the roster can be blocked again via their details.
				if (!RosterModel.hasItem(modelData.settings.jid, jid)) {
					showPassiveNotification(qsTr("Unblocked %1", "%1 is a JID").arg(jid), "long", qsTr("Undo"), () => {
						modelData.blockingController.block(jid)
					})
				}
			}

			function onBlockingFailed(jid, errorText) {
				showPassiveNotification(qsTr("Could not block %1: %2", "%1 is a JID, %2 an error message").arg(jid).arg(errorText))
			}

			function onUnblockingFailed(jid, errorText) {
				showPassiveNotification(qsTr("Could not unblock %1: %2", "%1 is a JID, %2 an error message").arg(jid).arg(errorText))
			}
		}
	}

	Connections {
		target: pageStack

		function onWideModeChanged() {
			showProperPageForNarrorWindow()
		}
	}

	Binding {
		target: ImageProvider
		property: "screenDevicePixelRatio"
		value: Screen.devicePixelRatio
	}

	function interactiveBackgroundColor(interactionItem, flat = true, inverted = false) {
		const color = flat || !inverted ? Kirigami.Theme.textColor : Kirigami.Theme.backgroundColor
		let colorOpacity

		if (!interactionItem.enabled) {
			colorOpacity = flat ? 0 : (inverted ? 0.8 : 0.3)
		} else if (interactionItem.down || interactionItem.pressed) {
			colorOpacity = flat ? 0.13 : (inverted ? 1 : 0.7)
		} else if (interactionItem.visualFocus) {
			colorOpacity = flat ? 0.1 : (inverted ? 0.97 : 0.65)
		} else if (!Kirigami.Settings.tabletMode && interactionItem.hovered) {
			colorOpacity = flat ? 0.07 : (inverted ? 0.95 : 0.55)
		} else if (interactionItem.checked) {
			colorOpacity = flat ? 0.05 : (inverted ? 0.93 : 0.6)
		} else {
			colorOpacity = flat ? 0 : (inverted ? 0.9 : 0.5)
		}

		return Qt.rgba(color.r, color.g, color.b, colorOpacity)
	}

	/**
	 * Returns a radius used for rectangles with rounded corners that is relative to the
	 * rectangle's dimensions.
	 *
	 * @param width width of the rectangle
	 * @param height height of the rectangle
	 */
	function relativeRoundedCornersRadius(width, height) {
		return Math.sqrt(width < height ? width : height)
	}

	/**
	 * Shows a passive notification for a long period.
	 */
	function passiveNotification(text) {
		showPassiveNotification(text, "long")
	}

	/**
	 * Opens the view with the roster and chat page.
	 */
	function openChatView() {
		popLayersAboveLowest()
		popAllPages()
		pushPage(rosterPage)
		resetChatView()
	}

	function resetChatView() {
		if (!Kirigami.Settings.isMobile) {
			pushPage(emptyChatPage)
		}

		showProperPageForNarrorWindow()
	}

	/**
	 * Creates and opens an overlay (e.g., Kirigami.OverlaySheet or Kirigami.Dialog) on desktop
	 * devices or a page (e.g., Kirigami.ScrollablePage) on mobile devices.
	 *
	 * @param overlayComponent component containing the overlay to be opened
	 * @param pageComponent component containing the page to be opened
	 * @param openPageAsLayer whether to open the page as a new layer
	 * @param properties properties to assign to the created view
	 *
	 * @return the opened overlay or page
	 */
	function openView(overlayComponent, pageComponent, openPageAsLayer = true, properties) {
		if (Kirigami.Settings.isMobile) {
			return openPageAsLayer ? openPage(pageComponent, properties) : pushPage(pageComponent, properties)
		} else {
			return openOverlay(overlayComponent, properties)
		}
	}

	function openOverlay(overlayComponent, properties) {
		let overlay = overlayComponent.createObject(root, properties)
		overlay.open()
		return overlay
	}

	function openPage(pageComponent, properties) {
		popLayersAboveLowest()
		return pushLayer(pageComponent, properties)
	}

	function showProperPageForNarrorWindow() {
		const currentPage = pageStack.currentItem

		if (!pageStack.wideMode && pageStack.layers.depth === 1 &&
			(currentPage instanceof EmptyChatPage ||
			 (currentPage instanceof ChatPage && currentPage.chatController.messageBodyToForward))) {
			pageStack.goBack()
		}
	}

	function pushLayer(layer, properties) {
		return pageStack.layers.push(layer, properties)
	}

	function popLayer() {
		pageStack.layers.pop()
	}

	/**
	 * Pops a given count of layers from the page stack.
	 *
	 * @param countOfLayersToPop count of layers which are popped
	 */
	function popLayers(countOfLayersToPop) {
		for (let i = 0; i < countOfLayersToPop; i++)
			popLayer()
	}

	/**
	 * Pops all layers except the layer with index 0 from the page stack.
	 */
	function popLayersAboveLowest() {
		while (pageStack.layers.depth > 1)
			popLayer()
	}

	function pushPage(pageComponent, properties) {
		return pageStack.push(pageComponent, properties)
	}

	function popPage() {
		pageStack.pop()
	}

	/**
	 * Pops all pages from the page stack.
	 */
	function popAllPages() {
		while (pageStack.depth > 0)
			pageStack.pop()
	}
}
