/*
 * SPDX-FileCopyrightText: 2026 Project LemonLime
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 */

#pragma once
//

#include <QString>
#include <memory>

class Contest;

namespace Lemon::Cli {

	// Where a contest file turned out to live, and what was in it.
	struct LoadedContest {
		std::unique_ptr<Contest> contest;
		// Absolute path of the .cdf/.json that was read.
		QString filePath;
		// The directory the contest is served from.  Settings::dataPath() and
		// Settings::sourcePath() are relative to it, so it is also the process
		// working directory after a successful load.
		QString contestDir;
	};

} // namespace Lemon::Cli
