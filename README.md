<!--
SPDX-FileCopyrightText: 2016 Linus Jahn <lnj@kaidan.im>

SPDX-License-Identifier: CC0-1.0
-->

# Kaidan - Modern Chat App for Every Device

[![Support chat](https://search.jabbercat.org/api/1.0/badge?address=kaidan@muc.kaidan.im)](https://i.kaidan.im/#kaidan@muc.kaidan.im?join)
[![REUSE status](https://api.reuse.software/badge/invent.kde.org/network/kaidan)](https://api.reuse.software/info/invent.kde.org/network/kaidan)
[![Donations](https://img.shields.io/liberapay/patrons/kaidan.svg?logo=liberapay)](https://liberapay.com/kaidan)

![Kaidan screenshot][kaidan-screenshot]

<!-- markdownlint-disable MD033 -->
<a href="https://repology.org/project/kaidan/versions">
    <img src="https://repology.org/badge/vertical-allrepos/kaidan.svg" alt="Packaging status" align="right">
</a>
<!-- markdownlint-enable MD033 -->

## About

[Kaidan][kaidan-website] is a simple, user-friendly and modern chat client. It
uses the open communication protocol [XMPP (Jabber)][xmpp]. The user interface
makes use of [Kirigami][kirigami-website] and [QtQuick][qtquick], while the
back-end of Kaidan is entirely written in C++ using [Qt][qt] and the Qt-based
XMPP library [QXmpp][qxmpp]. The credentials are stored using [QtKeychain][qtkeychain].

Kaidan runs on mobile and desktop systems including Linux, Windows, macOS,
Android, Plasma Mobile and Ubuntu Touch.
Unfortunately, we are not able to provide builds for all platforms at the moment
due to little developer resources.

Kaidan does *not* have all basic features yet and has still some stability
issues. Do not expect it to be as good as the currently dominating instant
messaging clients.

If you are interested in the technical features, you can have a
look at Kaidan's [overview page][overview] including XEPs and RFCs.

## Using and Building Kaidan

Downloadable builds are available on [Kaidan's download page][downloads].
Instructions for using ready-made (nightly / stable) builds and for building
Kaidan yourself can be found in our [Wiki][wiki].

## Dependencies

Kaidan requires some dependencies and makes use of some optional dependencies if they are available.

### Required Dependencies

The following dependencies are needed by Kaidan:

* [GStreamer Good Plug-ins (gst-plugins-good)][gst-plugins-good] (containing [qml6glsink][qml6glsink]) >= 1.20
* [ICU (International Components for Unicode)][icu] >= 61
* [KDE Frameworks][kf] >= 6.11.0 - [ECM (extra-cmake-modules)][ecm] | [KCoreAddons][kcoreaddons] | [KIO][kio] | [KIconThemes][kiconthemes] (for Windows) | [KItemModels][kitemmodels] | [KWindowSystem][kwindowsystem] | [Kirigami][kirigami-repo] | [Prison][prison]
* [KDSingleApplication][kdsingleapplication]
* [KQuickImageEditor][kquickimageeditor] >= 0.5.0
* [Kirigami Addons][kirigami-addons] >= 1.8.0
* [Qt][qt-build-sources] >= 6.10.0 - Concurrent | Core | Multimedia | Location | Positioning | Qml | Qt6GuiPrivate | Quick | QuickControls2 | Sql | Svg | Xml
* [QtKeychain][qtkeychain] >= 0.15
* [QXmpp][qxmpp] (with OMEMO, GStreamer) >= 1.18.0

### Optional Dependencies

The following dependencies can improve the user experience:

* [FFmpeg Thumbnailer][ffmpegthumbs]
* [KDE Frameworks][kf] >= 6.11.0 - [KCrash][kcrash] | [KNotifications][knotifications] (`-DUSE_KNOTIFICATIONS=OFF` to disable)

## Contributing

If you are interested in contributing to Kaidan, please have a look at our
[contribution guidelines][contributing]. If you want to improve Kaidan's
website, feel free to visit its [project site][kaidan-website-repo].

## Security Contact

If you have found a security issue in Kaidan or related projects, you can find
information on how to proceed in our [security.txt][securitytxt] or at the
[KDE Security website][kdesecurity].

[contributing]: CONTRIBUTING.md
[downloads]: https://www.kaidan.im/download/
[ecm]: https://api.kde.org/ecm/manual/ecm.7.html
[ffmpegthumbs]: https://apps.kde.org/de/ffmpegthumbs/
[gst-plugins-good]: https://gitlab.freedesktop.org/gstreamer/gstreamer/-/tree/main/subprojects/gst-plugins-good
[icu]: https://icu.unicode.org
[kaidan-screenshot]: https://www.kaidan.im/images/screenshots/screenshot-horizontal.png
[kaidan-website]: https://kaidan.im
[kaidan-website-repo]: https://invent.kde.org/websites/kaidan-im
[kcoreaddons]: https://invent.kde.org/frameworks/kcoreaddons
[kcrash]: https://api.kde.org/kcrash-index.html
[kdesecurity]: https://kde.org/info/security/
[kdsingleapplication]: https://github.com/KDAB/KDSingleApplication
[kf]: https://develop.kde.org/products/frameworks/
[kiconthemes]: https://api.kde.org/kiconthemes-index.html
[kio]: https://api.kde.org/kio-index.html
[kirigami-addons]: https://invent.kde.org/libraries/kirigami-addons
[kirigami-repo]: https://invent.kde.org/frameworks/kirigami
[kirigami-website]: https://kde.org/products/kirigami/
[kitemmodels]: https://api.kde.org/kitemmodels-index.html
[knotifications]: https://api.kde.org/knotifications-index.html
[kquickimageeditor]: https://invent.kde.org/libraries/kquickimageeditor
[kwindowsystem]: https://api.kde.org/kwindowsystem-index.html
[overview]: https://xmpp.org/software/clients/kaidan/
[prison]: https://api.kde.org/prison-index.html
[qml6glsink]: https://gstreamer.freedesktop.org/documentation/qml6/qml6glsink.html
[qt]: https://www.qt.io/
[qt-build-sources]: https://doc.qt.io/qt-6/build-sources.html
[qtkeychain]: https://github.com/frankosterfeld/qtkeychain
[qtquick]: https://wiki.qt.io/Qt_Quick
[qxmpp]: https://invent.kde.org/libraries/qxmpp
[securitytxt]: https://www.kaidan.im/.well-known/security.txt
[wiki]: https://invent.kde.org/network/kaidan/-/wikis/home
[xmpp]: https://xmpp.org
