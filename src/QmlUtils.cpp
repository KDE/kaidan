// SPDX-FileCopyrightText: 2019 Linus Jahn <lnj@kaidan.im>
// SPDX-FileCopyrightText: 2019 Jonah Brüchert <jbb@kaidan.im>
// SPDX-FileCopyrightText: 2020 Melvin Keskin <melvo@olomono.de>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "QmlUtils.h"

// Qt
#include <QClipboard>
#include <QDir>
#include <QGeoCoordinate>
#include <QGuiApplication>
#include <QImage>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QWindow>
// Windows
#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
// QXmpp
#include <QXmppColorGeneration.h>
#include <QXmppUri.h>
// Kaidan
#include "Globals.h"
#include "KaidanCoreLog.h"
#include "QmlSingleton.h"
#include "SystemUtils.h"

const auto NEW_LINE = QStringLiteral("\n");
const auto QUOTE_PREFIX = QStringLiteral("> ");

constexpr QStringView GEO_URI_SCHEME = u"geo";
constexpr QStringView GEO_URI_COORDINATE_SEPARATOR = u",";

QmlUtils *QmlUtils::s_instance = nullptr;

QmlUtils *QmlUtils::instance()
{
    return s_instance;
}

QmlUtils::QmlUtils(QObject *parent)
    : QObject(parent)
{
    Q_ASSERT(!s_instance);
    s_instance = this;
}

QmlUtils::~QmlUtils()
{
    s_instance = nullptr;
}

QChar QmlUtils::messageBubblePaddingCharacter()
{
    return MESSAGE_BUBBLE_PADDING_CHARACTER;
}

QChar QmlUtils::emojiPrefix()
{
    return EMOJI_PREFIX;
}

QChar QmlUtils::emojiSeparator()
{
    return EMOJI_SEPARATOR;
}

QChar QmlUtils::groupChatUserMentionPrefix()
{
    return GROUP_CHAT_USER_MENTION_PREFIX;
}

QChar QmlUtils::groupChatUserMentionSeparator()
{
    return GROUP_CHAT_USER_MENTION_SEPARATOR;
}

QString QmlUtils::systemCountryCode()
{
    return SystemUtils::systemLocaleCodes().countryCode;
}

QString QmlUtils::getResourcePath(const QString &name)
{
    // We generally prefer to first search for files in application resources
    if (QFile::exists(QStringLiteral(":/") + name))
        return QStringLiteral("qrc:/") + name;

    // list of file paths where to search for the resource file
    QStringList pathList;
    // add relative path from binary (only works if installed)
    pathList << QCoreApplication::applicationDirPath() + QStringLiteral("/../share/") + QStringLiteral(APPLICATION_NAME);
    // get the standard app data locations for current platform
    pathList << QStandardPaths::standardLocations(QStandardPaths::AppDataLocation);
#ifndef NDEBUG
#ifdef DEBUG_SOURCE_PATH
    // add source directory (only for debug builds)
    pathList << QStringLiteral(DEBUG_SOURCE_PATH) + QStringLiteral("/data");
#endif
#endif

    // search for file in directories
    for (int i = 0; i < pathList.size(); i++) {
        // open directory
        QDir directory(pathList.at(i));
        // look up the file
        if (directory.exists(name)) {
            // found the file, return the path
            return QUrl::fromLocalFile(directory.absoluteFilePath(name)).toString();
        }
    }

    // no file found
    qCWarning(KAIDAN_CORE_LOG) << "Could not find media file:" << name;
    return QString();
}

QString QmlUtils::versionString()
{
    return QStringLiteral(VERSION_STRING);
}

QString QmlUtils::applicationDisplayName()
{
    return QStringLiteral(APPLICATION_DISPLAY_NAME);
}

QUrl QmlUtils::applicationWebsiteUrl()
{
    return QUrl(QStringLiteral(APPLICATION_WEBSITE_URL));
}

QUrl QmlUtils::applicationSourceCodeUrl()
{
    return QUrl(QStringLiteral(APPLICATION_SOURCE_CODE_URL));
}

QUrl QmlUtils::issueTrackingUrl()
{
    return QUrl(QStringLiteral(ISSUE_TRACKING_URL));
}

QUrl QmlUtils::donationUrl()
{
    return QUrl(QStringLiteral(DONATION_URL));
}

QUrl QmlUtils::mastodonUrl()
{
    return QUrl(QStringLiteral(MASTODON_URL));
}

QUrl QmlUtils::providerDetailsUrl(const QString &providerJid)
{
    return QUrl(PROVIDER_DETAILS_URL.arg(providerJid));
}

QString QmlUtils::invitationUrlString(const QString &uri)
{
    // "uri.mid(5)" removes "xmpp:".
    return QStringLiteral(INVITATION_URL) + uri.mid(5);
}

QString QmlUtils::jid(const QString &uriString)
{
    if (const auto uriParsingResult = QXmppUri::fromString(uriString); std::holds_alternative<QXmppUri>(uriParsingResult)) {
        return std::get<QXmppUri>(uriParsingResult).jid();
    }

    return {};
}

QUrl QmlUtils::groupChatUri(const QString &groupChatJid)
{
    return QUrl(groupChatUriString(groupChatJid));
}

QString QmlUtils::groupChatUriString(const QString &groupChatJid)
{
    QXmppUri uri;
    uri.setJid(groupChatJid);
    uri.setQuery(QXmpp::Uri::Join());
    return uri.toString();
}

bool QmlUtils::validateEncryptionKeyId(const QString &keyId)
{
    static QRegularExpression re(QStringLiteral("^[0-9A-F]{64}$"), QRegularExpression::CaseInsensitiveOption);
    return re.match(keyId).hasMatch();
}

QString QmlUtils::displayableEncryptionKeyId(QString keyId)
{
    keyId.remove(ENCRYPTION_KEY_ID_CHARACTER_GROUP_SEPARATOR.toString());
    keyId.remove(NEW_LINE);

    QStringList keyIdParts;

    for (int i = 0; i * ENCRYPTION_KEY_ID_CHARACTER_GROUP_SIZE < keyId.size(); i++) {
        keyIdParts.append(keyId.mid(i * ENCRYPTION_KEY_ID_CHARACTER_GROUP_SIZE, ENCRYPTION_KEY_ID_CHARACTER_GROUP_SIZE));
    }

    return keyIdParts.join(ENCRYPTION_KEY_ID_CHARACTER_GROUP_SEPARATOR);
}

QString QmlUtils::formattedEncryptionKeyId(const QString &keyId, const QColor &backgroundColor)
{
    const auto separator = ENCRYPTION_KEY_ID_CHARACTER_GROUP_SEPARATOR.toString();
    const auto lightness = backgroundColor.lightnessF() < 0.5 ? 75.0 : 40.0;
    QStringList coloredGroups;

    for (const auto &group : displayableEncryptionKeyId(keyId).split(separator)) {
        coloredGroups.append(QStringLiteral("<font color=\"%1\">%2</font>").arg(QXmppColorGeneration::generateColor(group, 60.0, lightness).name(), group));
    }

    return coloredGroups.join(separator);
}

QString QmlUtils::removeNewLinesFromString(const QString &input)
{
    return input.simplified();
}

QString QmlUtils::quote(QString text)
{
    return QUOTE_PREFIX + text.replace(NEW_LINE, NEW_LINE + QUOTE_PREFIX) + NEW_LINE;
}

void QmlUtils::copyToClipboard(const QUrl &url)
{
    copyToClipboard(url.toString());
}

void QmlUtils::copyToClipboard(const QString &text)
{
    QGuiApplication::clipboard()->setText(text);
}

void QmlUtils::copyToClipboard(const QImage &image)
{
    QGuiApplication::clipboard()->setImage(image);
}

QString QmlUtils::formattedDataSize(qint64 fileSize)
{
    if (fileSize < 0) {
        return tr("Unknown size");
    }

    return QLocale::system().formattedDataSize(fileSize, 0, QLocale::DataSizeSIFormat);
}

QColor QmlUtils::userColor(const QString &id, const QString &name)
{
    return QXmppColorGeneration::generateColor(id.isEmpty() ? name : id);
}

QString QmlUtils::osmUserAgent()
{
    return u"" APPLICATION_NAME + QChar(u'/') + u"" VERSION_STRING;
}

void QmlUtils::bringWindowToFront(QWindow *window)
{
    if (const auto states = window->windowStates(); states.testFlag(Qt::WindowMinimized)) {
        window->setWindowStates(states & ~Qt::WindowStates(Qt::WindowMinimized));
    }

#ifdef Q_OS_WIN
    // Windows only lets the process that received the last user input bring a window to the front.
    // Clicks on notifications are received by another process and would only make the taskbar entry blink.
    // That is avoided by temporarily sharing the input state with the foreground window.
    const auto currentThread = GetCurrentThreadId();
    const auto foregroundThread = GetWindowThreadProcessId(GetForegroundWindow(), nullptr);
    const bool attached = foregroundThread && foregroundThread != currentThread && AttachThreadInput(foregroundThread, currentThread, TRUE);

    if (attached) {
        const auto handle = reinterpret_cast<HWND>(window->winId());
        SetWindowPos(handle, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        SetWindowPos(handle, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
#endif

    window->raise();
    window->requestActivate();

#ifdef Q_OS_WIN
    if (attached) {
        AttachThreadInput(foregroundThread, currentThread, FALSE);
    }
#endif
}

QString QmlUtils::geoUri(const QGeoCoordinate &coordinate)
{
    QUrl uri;
    uri.setScheme(GEO_URI_SCHEME.toString());
    uri.setPath(QString::number(coordinate.latitude()) + GEO_URI_COORDINATE_SEPARATOR.toString() + QString::number(coordinate.longitude()));

    return uri.toString();
}

QGeoCoordinate QmlUtils::geoCoordinate(const QString &uriString)
{
    QUrl uri(uriString);

    if (uri.scheme() == GEO_URI_SCHEME) {
        const auto coordinateParts = uri.path().split(GEO_URI_COORDINATE_SEPARATOR.toString());

        if (coordinateParts.size() == 2) {
            return {coordinateParts.at(0).toDouble(), coordinateParts.at(1).toDouble()};
        }
    }

    return {};
}

QmlUtils *QmlUtils::create(QQmlEngine *, QJSEngine *)
{
    return qmlSingletonInstance<QmlUtils>();
}

#include "moc_QmlUtils.cpp"
