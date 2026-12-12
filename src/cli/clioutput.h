/*
 * SPDX-FileCopyrightText: 2026 Project LemonLime
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 */

#pragma once
//

#include "base/LemonType.hpp"

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVector>

class Contest;

// The result tables a front end shows, and the two shapes a command line run
// needs for them: a text table meant for people and a JSON document meant for
// scripts.  Nothing here touches a widget, so the same rendering serves
// `lemon-cli result`, `lemon-cli judge` and their --format json counterparts.
namespace Lemon::Cli {

	enum class OutputFormat { Text, Json };

	// One test case, as Contestant stores it.
	struct CaseResult {
		QString inputFile;
		// One verdict per judge run of this entry (normally exactly one).
		ResultState state = Skipped;
		int score = 0;
		int timeUsed = -1;
		qint64 memoryUsed = -1;
		// The judge's explanation, one line per element (usually empty).
		QString message;
	};

	struct TaskResult {
		int index = 0;
		QString title;
		int fullScore = 0;
		bool judged = false;
		CompileState compileState = NoValidSourceFile;
		QString compileMessage;
		QString sourceFile;
		// Indexed by subtask, then by the file inside that subtask.
		QList<QList<CaseResult>> cases;
		int score = 0;
		bool accepted = false;
	};

	struct ContestantResult {
		QString name;
		// The name right after it is scored, so a column stays aligned when the board
		// is printed for a single contestant.
		QList<TaskResult> tasks;
		int totalScore = 0;
	};

	struct ContestResult {
		QString contestTitle;
		QString contestFile;
		QList<QString> taskTitles;
		QList<int> taskFullScores;
		QList<int> taskTotalScores;
		QList<ContestantResult> contestants;
		// True only when every selected task of every selected contestant was
		// compiled and every case answered correctly.
		bool allAccepted = true;
	};

	// Collects the stored results of `contest`.  With a non-empty
	// `contestantFilter` only the named contestants are included, and with a
	// non-empty `taskFilter` only the named task indices.
	//
	// `contest` is not const because Contest::getContestantList() and friends are
	// not; nothing in here modifies it.
	auto collectResult(Contest &contest, const QStringList &contestantFilter, const QVector<int> &taskFilter)
	    -> ContestResult;

	// Renders `result` for people: a board, one section per contestant, and a
	// summary line.  Coloured with ANSI escapes only when `useColor` is set.
	auto renderText(const ContestResult &result, bool useColor) -> QString;

	// Renders `result` as the documented JSON document.  Verdict names are always
	// English so a script sees the same string on every machine.
	auto renderJson(const ContestResult &result) -> QString;

	// The stable English name of a verdict ("Correct Answer", "Wrong Answer", ...).
	// Deliberately independent of Settings::setTextAndColor(), which is translated
	// for the GUI.
	auto verdictName(ResultState state) -> QString;

	// The stable English name of a compile state.
	auto compileStateName(CompileState state) -> QString;

} // namespace Lemon::Cli
