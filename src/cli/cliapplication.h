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
#include <QString>
#include <QStringList>
#include <QVector>

#include <memory>
#include <optional>

class Settings;

// The command line front end of LemonLime.
//
// The class owns the QCommandLineParser and one Settings object (the same
// lemon.ini the desktop application uses), dispatches the sub-command and turns
// its outcome into a process exit code.  It never shows a window: everything a
// user has to read goes to stdout, everything a script has to react to goes to
// stderr with a non-zero exit code.
namespace Lemon::Cli {

	class CliApplication {
	  public:
		CliApplication();
		CliApplication(const CliApplication &) = delete;
		CliApplication &operator=(const CliApplication &) = delete;
		~CliApplication();

		// Parses `arguments` (argv, including the program name) and runs the
		// selected sub-command.  The return value is the process exit code:
		// 0 on success, 64 for a usage error, 66 for an unreadable contest.
		auto run(const QStringList &arguments) -> int;

	  private:
		auto commandSettings() -> Settings *;
		auto printUsage(const QString &program) const -> void;

		// Sub-commands.  Each one owns its own options; the shared ones (output
		// format, file, filters) are parsed by the helpers below.
		auto runJudge(const QStringList &arguments) -> int;
		auto runList(const QStringList &arguments) -> int;
		auto runResult(const QStringList &arguments) -> int;
		auto runExport(const QStringList &arguments) -> int;
		auto runServer(const QStringList &arguments) -> int;
		auto runCheck(const QStringList &arguments) -> int;
		auto runSelftest(const QStringList &arguments) -> int;

		// Reads a contest, printing the reason and returning nothing on failure.
		auto readContest(const QString &path) -> std::optional<LoadedContest>;

		std::unique_ptr<Settings> settingsOwner;
	};

} // namespace Lemon::Cli
