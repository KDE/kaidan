// SPDX-FileCopyrightText: 2026 Linus Jahn <lnj@kaidan.im>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import org.freedesktop.gstreamer.Qt6GLVideoItem

/**
 * Video output for calls.
 *
 * This is a separate file loaded on demand because the QML module is provided by the GStreamer
 * plugin qml6glsink which might not be installed.
 */
GstGLQt6VideoItem {
	objectName: "callPageContactCameraArea"
}
