/*
 * SPDX-FileCopyrightText: 2026 Project LemonLime
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 */

#pragma once
//

#include <QList>
#include <QString>
#include <QStringList>

#include <functional>

class Contest;
class Settings;

// Running a contest without a GUI.
//
// Contest::judge() already drives judging through an event loop of its own, so a
// command line run mainly has to (a) confirm that this machine can judge at all,
// (b) print progress while the round runs, and (c) report the outcome as an exit
// code once it is over.
namespace Lemon::Cli {

	// Exit codes shared by every command.  They follow the usual "sysexits" shape
	// (anything that is not 0 or 1) so a wrapper script can tell "the contest was
	// judged and something was not accepted" from "the tool could not do the job".
	enum ExitCode {
		ExitSuccess = 0,
		// The command ran, but the contest is not clean: a submission failed, a
		// file is missing, a check reported a problem.
		ExitNotAccepted = 1,
		// Judging was interrupted (SIGINT/SIGTERM).
		ExitInterrupted = 2,
		// A build without the embedded online submission service.
		ExitNotBuilt = 4,
		// The online submission service could not listen on the requested address.
		ExitUnavailable = 5,
		ExitUsage = 64,
		ExitContestBroken = 66,
		ExitInternal = 70,
	};

	struct JudgeOptions {
		// Contestant names to judge; empty means every contestant.
		QStringList contestantFilter;
		// Task indices to judge; empty means every task.
		QVector<int> taskFilter;
		// Print a line per finished submission on stderr.
		bool verbose = false;
	};

	// One line of `lemon-cli check`.
	struct CheckFinding {
		QString subject;
		bool ok = true;
		QString detail;
	};

	// Applies --jobs / --no-prevent-sleep to a settings object.  Kept separate so
	// the tests can exercise it without starting a judging round.
	void applyParallelism(Settings *settings, int jobs, bool preventSleep);

	// Judges the selected submissions of `contest` and prints progress on stderr.
	// Returns one of the ExitCode values.  `settings` is only used for progress
	// reporting and may be null.
	//
	// The selection is resolved against the contest before anything runs, so a
	// typo in --contestant is reported instead of silently judging nothing.
	auto judgeContest(Contest &contest, const JudgeOptions &options, const Settings *settings) -> int;

	// Registers SIGINT/SIGTERM so an interrupted round stops cleanly instead of
	// leaving the runner's temporary directories behind.  `onStop` runs on the
	// judging event loop.
	void installInterruptHandler(const std::function<void()> &onStop);

	// True once a signal was seen; the caller turns it into ExitInterrupted.
	auto wasInterrupted() -> bool;

	// A one-line "could this machine judge?" check: judging is pointless without a
	// configured compiler whose program exists, so the failure is reported before
	// the round starts instead of showing up as a compile error per submission.
	auto checkCanJudge(const Settings *settings, QString *error) -> bool;

	// The contestant the self-test runs under; it shows up as a normal entrant, so
	// the results can be reported through the same path as everybody else's.
	inline constexpr auto kSelftestContestant = "lemon-selftest";

	// The task indices that do not name an existing task, in input order.
	auto unknownTaskIndices(const Contest &contest, const QVector<int> &taskFilter) -> QVector<int>;

	// The contestant names that do not exist in the contest, in input order.
	auto unknownContestants(const Contest &contest, const QStringList &names) -> QStringList;

	// Everything `check` looks at: the per-contest-name source file convention,
	// the data files of every test case, and whether the configured compilers can
	// actually be started here.
	//
	// The first finding is always about the compilers, because that is what makes
	// every submission in the contest fail at once.
	auto checkContest(Contest &contest, const QString &contestDir, const Settings *settings)
	    -> QList<CheckFinding>;

	// Renders the findings as a JSON document: [{"subject", "ok", "detail"}, ...].
	auto renderCheckJson(const QList<CheckFinding> &findings) -> QString;

	// Judges one file of the user's own against the data of a task, the way
	// LemonLime's "custom test" used to (source/lemon-selftest + CaseJudger).  The
	// contestant is created if the contest has no such entry yet.
	//
	// On failure `error` explains why the file could not be judged at all.
	auto prepareSelftest(Contest &contest, const QString &contestDir, int taskIndex,
	                     const QString &sourcePath, QString *error) -> bool;

} // namespace Lemon::Cli