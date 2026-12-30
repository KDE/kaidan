// SPDX-FileCopyrightText: 2026 Linus Jahn <lnj@kaidan.im>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import org.freedesktop.gstreamer.Qt6D3D11VideoItem

/**
 * Video output for calls on Windows.
 *
 * This is a separate file loaded on demand because the QML module is provided by the GStreamer
 * plugin qml6d3d11sink which might not be installed.
 */
GstD3D11Qt6VideoItem {
	objectName: "callPageContactCameraArea"
}
