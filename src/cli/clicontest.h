/*
 * SPDX-FileCopyrightText: 2026 Project LemonLime
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 */

#pragma once
//

#include "loadedcontest.h"
//
#include <QJsonObject>
#include <QString>
#include <QStringList>

class Contest;
class Settings;

// Loading and saving a contest file used to live inside the GUI only
// (LemonLime::loadContest / LemonLime::saveContest).  A command line run needs
// the very same code - the two formats a contest can be stored in, the relative
// data/ and source/ paths, the error messages - without a widget in sight, so
// both front ends go through here.
//
// The helpers never show a message box: they report through an error string,
// which lets the GUI turn it into a QMessageBox and the CLI into a line on
// stderr plus an exit code.
namespace Lemon::Cli {

	// Reads the contest file at `path` (or the single .cdf inside it, when `path`
	// is a directory) and makes `contestDir` the current directory.
	//
	// Returns a null pointer on failure and fills `error` with a sentence that can
	// be shown to the user as is.
	auto loadContest(const QString &path, Settings *settings, QString *error) -> LoadedContest;

	// Resolves `path` to the contest file: the file itself when it names one, or
	// the only *.cdf in it when it names a directory.  `error` explains an
	// ambiguous or empty directory.
	auto resolveContestFile(const QString &path, QString *error) -> QString;

	// Writes `contest` to `filePath` in the compact JSON format the GUI uses.
	auto saveContest(const Contest *contest, const QString &filePath, QString *error) -> bool;

	// Parses contest JSON into an object, returning false with a reason that names
	// the byte offset of the problem.
	auto parseContestJson(const QByteArray &data, QJsonObject *object, QString *error) -> bool;

} // namespace Lemon::Cli
