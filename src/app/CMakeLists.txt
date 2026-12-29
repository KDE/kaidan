# SPDX-FileCopyrightText: 2025 Laurent Montel <montel@kde.org>
#
# SPDX-License-Identifier: CC0-1.0

add_executable(${PROJECT_NAME} WIN32)
target_sources(${PROJECT_NAME} PRIVATE main.cpp)
target_link_libraries(${PROJECT_NAME} Kaidan::Core Kaidan::Qml KF6::CoreAddons)
ecm_create_qm_loader(${PROJECT_NAME} kaidan_qt)

# Set the app icon.
# It must be part of the executable, resources of static libraries are not linked on Windows.
include(ECMAddAppIcon)
file(GLOB ICONS_SRCS "${CMAKE_SOURCE_DIR}/misc/app-icons/*kaidan.png")
ecm_add_app_icon(${PROJECT_NAME} ICONS ${ICONS_SRCS})

ecm_qt_declare_logging_category(
    ${PROJECT_NAME}
    HEADER KaidanLog.h
    IDENTIFIER KAIDAN_LOG
    CATEGORY_NAME im.kaidan.kaidan
    DESCRIPTION "Kaidan"
    EXPORT KAIDAN
)

if (TARGET KF6::Crash)
    target_link_libraries(${PROJECT_NAME} KF6::Crash)
endif()

if (NOT ANDROID)
    target_link_libraries(${PROJECT_NAME} KDAB::kdsingleapplication KF6::WindowSystem)
endif()
if (NOT WIN32 AND NOT APPLE)
    target_link_libraries(${PROJECT_NAME} Qt::GuiPrivate)
endif()

if (WIN32 OR (APPLE AND NOT IOS))
    target_link_libraries(${PROJECT_NAME} KF6::IconThemes)
endif()
if (WIN32 OR (APPLE AND NOT IOS))
    target_link_libraries(${PROJECT_NAME} KF6::ColorScheme)
endif()

# Set a custom plist file for the app bundle
if(APPLE)
    if(IOS)
        set_target_properties(${PROJECT_NAME} PROPERTIES MACOSX_BUNDLE_INFO_PLIST ${CMAKE_SOURCE_DIR}/misc/ios/Info.plist)
    else()
        set_target_properties(${PROJECT_NAME} PROPERTIES
            MACOSX_BUNDLE_INFO_PLIST ${CMAKE_SOURCE_DIR}/misc/macos/Info.plist
            MACOSX_BUNDLE_BUNDLE_NAME "${APPLICATION_DISPLAY_NAME}"
            MACOSX_BUNDLE_BUNDLE_VERSION "${VERSION_STRING}"
            MACOSX_BUNDLE_SHORT_VERSION_STRING "${VERSION_STRING}"
            MACOSX_BUNDLE_LONG_VERSION_STRING "${VERSION_STRING}"
            MACOSX_BUNDLE_INFO_STRING "${APPLICATION_DISPLAY_NAME} ${VERSION_STRING}"
        )
    endif()
endif()

