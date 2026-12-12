/*
 * SPDX-FileCopyrightText: 2026 Project LemonLime
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 */

#pragma once
//

#include <QString>

class Contest;

// Scoreboard export for the command line.
//
// The GUI exports through ExportUtil, but its entry points are widget methods:
// they take a QWidget for the file dialog, put a wait cursor on the QApplication
// and finish with a QMessageBox.  ExportUtil does expose writeHtml() and
// writeSmallerHtml(), which take a QTextStream and no widget at all, so the two
// HTML exports go through the very same code the GUI uses.  CSV had no such path
// and is written here, following the same column layout and ranking rules.
namespace Lemon::Cli {

	enum class ExportFormat { Html, HtmlSmall, Csv };

	struct ExportOptions {
		ExportFormat format = ExportFormat::Html;
	};

	// The file name extension a format defaults to, without the dot.
	auto defaultExtension(ExportFormat format) -> QString;

	// Writes the scoreboard of `contest` to `filePath`.
	//
	// A CSV row is ranked exactly like the GUI's: by total score, with -1
	// ("not judged") at the bottom, and ties sharing the better rank.
	auto exportResult(Contest &contest, const ExportOptions &options, const QString &filePath, QString *error)
	    -> bool;

} // namespace Lemon::Cli
