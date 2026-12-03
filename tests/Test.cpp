// SPDX-FileCopyrightText: 2025 Filipe Azevedo <pasnox@gmail.com>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Test.h"

// Qt
#include <QDir>
#include <QStandardPaths>

// Called before the members of the tests are constructed, which may already access their data
// (e.g., the database).
Test::Test(QObject *parent)
    : QObject(parent)
{
    QStandardPaths::setTestModeEnabled(true);

    // Remove old test data.
    const auto testDirectoryPath = QStandardPaths::writableLocation(QStandardPaths::StandardLocation::AppDataLocation);

    if (auto testDirectory = QDir(testDirectoryPath); testDirectory.exists() && !testDirectory.removeRecursively()) {
        qFatal("Could not remove the test data directory %s", qPrintable(testDirectoryPath));
    }
}

#include "moc_Test.cpp"
