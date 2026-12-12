/*
 * SPDX-FileCopyrightText: 2026 Project LemonLime
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 */

#include "clijudge.h"
//
#include "base/LemonLog.hpp"
#include "base/compiler.h"
#include "base/settings.h"
#include "core/contest.h"
#include "core/contestant.h"
#include "core/task.h"
#include "core/testcase.h"
//
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QTextStream>
//
#include <atomic>
#include <csignal>
#include <functional>

#ifdef Q_OS_UNIX
#include <QSocketNotifier>
#include <sys/socket.h>
#include <unistd.h>
#endif

#define LEMON_MODULE_NAME "CliJudge"

namespace Lemon::Cli {

	namespace {
		std::atomic<bool> interrupted{false};
		std::function<void()> stopCallback;

		// A signal handler may only touch async-signal-safe state, so on Unix it
		// writes one byte into a socket pair and the real work happens in the
		// event loop.
#ifdef Q_OS_UNIX
		int signalFds[2] = {-1, -1};

		void unixSignalHandler(int) {
			interrupted.store(true);
			const char byte = 1;
			// The write end is non-blocking; a full pipe just means a stop is
			// already pending.
			[[maybe_unused]] const auto written = ::write(signalFds[0], &byte, 1);
		}
#else
		void consoleSignalHandler(int) {
			interrupted.store(true);

			if (stopCallback)
				stopCallback();
		}
#endif

		// Progress goes to stderr so `--format json --output -` stays parseable
		// while the round runs.
		auto progress() -> QTextStream & {
			static QTextStream stream(stderr);
			return stream;
		}
	} // namespace

	auto wasInterrupted() -> bool { return interrupted.load(); }

	void installInterruptHandler(const std::function<void()> &onStop) {
		stopCallback = onStop;
#ifdef Q_OS_UNIX

		if (::socketpair(AF_UNIX, SOCK_STREAM, 0, signalFds) != 0)
			return;

		::signal(SIGINT, unixSignalHandler);
		::signal(SIGTERM, unixSignalHandler);
		auto *notifier = new QSocketNotifier(signalFds[1], QSocketNotifier::Read);
		QObject::connect(notifier, &QSocketNotifier::activated, notifier,
		                 [notifier](QSocketDescriptor, QSocketNotifier::Type) {
			                 char byte = 0;
			                 [[maybe_unused]] const auto read = ::read(signalFds[1], &byte, 1);

			                 if (stopCallback)
				                 stopCallback();
			                 notifier->setEnabled(false);
		                 });
#else
		::signal(SIGINT, consoleSignalHandler);
#endif
	}

	void applyParallelism(Settings *settings, int jobs, bool preventSleep) {
		if (jobs > 0)
			settings->setMaxJudgingThreads(jobs);

		settings->setPreventSleepWhileJudging(preventSleep);
	}

	auto checkCanJudge(const Settings *settings, QString *error) -> bool {
		if (settings->getCompilerList().isEmpty()) {
			if (error)
				*error = QObject::tr(
				    "No compiler is configured.  Run the desktop LemonLime once and add one through "
				    "the compiler wizard, or point LEMON_CONFIG_DIR at a coffee.ini that already lists g++.");
			return false;
		}

		for (const auto *compiler : settings->getCompilerList()) {
			QString program;

			switch (compiler->getCompilerType()) {
				case Compiler::Typical:
					program = compiler->getCompilerLocation();
					break;
				case Compiler::InterpretiveWithByteCode:
				case Compiler::InterpretiveWithoutByteCode:
					program = compiler->getInterpreterLocation();
					break;
			}

			if (program.isEmpty()) {
				if (error)
					*error = QObject::tr("Compiler \"%1\" has no location configured")
					             .arg(compiler->getCompilerName());
				return false;
			}

			const QFileInfo info(program);

			if (! info.isExecutable() && QStandardPaths::findExecutable(info.fileName()).isEmpty()) {
				if (error)
					*error = QObject::tr("Compiler \"%1\" points at %2, which is not executable")
					             .arg(compiler->getCompilerName(), program);
				return false;
			}
		}

		return true;
	}

	auto unknownTaskIndices(const Contest &contest, const QVector<int> &taskFilter) -> QVector<int> {
		QVector<int> unknown;

		for (const int index : taskFilter)
			if (index < 0 || index >= contest.getTaskList().size())
				unknown.append(index);

		return unknown;
	}

	auto unknownContestants(const Contest &contest, const QStringList &names) -> QStringList {
		QStringList unknown;
		const auto known = contest.getContestantList();

		for (const auto &name : names) {
			const bool present = std::any_of(known.cbegin(), known.cend(), [&name](const Contestant *c) {
				return c->getContestantName() == name;
			});

			if (! present)
				unknown.append(name);
		}

		return unknown;
	}

	auto judgeContest(Contest &contest, const JudgeOptions &options, const Settings *settings) -> int {
		const auto unknownTasks = unknownTaskIndices(contest, options.taskFilter);

		if (! unknownTasks.isEmpty()) {
			progress() << QObject::tr("error: no such task index: %1 (the contest has %2)")
			                  .arg([&unknownTasks] {
				                  QStringList list;
				                  for (const int index : unknownTasks)
					                  list << QString::number(index);
				                  return list.join(", ");
			                  }())
			                  .arg(contest.getTaskList().size())
			           << Qt::endl;
			return ExitUsage;
		}

		const auto unknownNames = unknownContestants(contest, options.contestantFilter);

		if (! unknownNames.isEmpty()) {
			progress() << QObject::tr("error: no such contestant: %1").arg(unknownNames.join(", "))
			           << Qt::endl;
			return ExitUsage;
		}

		// Build the work list the way Contest::judgeAll() would, then narrow it down.
		QList<std::pair<QString, QVector<int>>> work;
		QVector<int> taskIndices;

		if (options.taskFilter.isEmpty()) {
			for (int i = 0; i < contest.getTaskList().size(); i++)
				taskIndices.append(i);
		} else {
			taskIndices = options.taskFilter;
		}

		for (const auto *contestant : contest.getContestantList()) {
			if (! options.contestantFilter.isEmpty() &&
			    ! options.contestantFilter.contains(contestant->getContestantName()))
				continue;

			work.append({contestant->getContestantName(), taskIndices});
		}

		if (work.isEmpty()) {
			progress() << QObject::tr("error: nothing to judge (no contestant matches)") << Qt::endl;
			return ExitNotAccepted;
		}

		installInterruptHandler([&contest] { contest.stopJudgingSlot(); });
		const int threads = settings ? settings->getMaxJudgingThreads() : 1;

		if (options.verbose) {
			progress() << QObject::tr("Judging %1 submission(s) x %2 task(s) with %3 thread(s)")
			                  .arg(work.size())
			                  .arg(taskIndices.size())
			                  .arg(threads)
			           << Qt::endl;
		}

		// The connections are scoped to this call so that a second round in the same
		// process (the tests do that) does not print everything twice.
		QList<QMetaObject::Connection> connections;
		// The desktop dialog turns these into per-case rows; on a terminal a single
		// line per submission is what a CI log needs.  Without --verbose the round
		// says nothing at all and the report is the whole output.
		connections << QObject::connect(&contest, &Contest::taskJudgingStarted, &contest,
		                                [verbose = options.verbose](const QString &title) {
			                                if (verbose)
				                                progress()
				                                    << QObject::tr("  started %1").arg(title) << Qt::endl;
		                                });
		connections << QObject::connect(&contest, &Contest::taskJudgingFinished, &contest,
		                                [verbose = options.verbose] {
			                                if (verbose)
				                                progress() << QObject::tr("  finished") << Qt::endl;
		                                });
		connections << QObject::connect(&contest, &Contest::compileError, &contest, [] {
			// ReportRender() shows the compile state per task; here it only has
			// to be known that the line is not a crash.
		});
		connections << QObject::connect(&contest, &Contest::dialogAlert, &contest,
		                                [](const QString &message) { DEBUG("judging:", message); });

		// judge() runs its own event loop and only returns once every submission is
		// done or the judge is stopped.
		contest.judge(work);

		for (const auto &connection : connections)
			QObject::disconnect(connection);

		if (wasInterrupted()) {
			progress() << QObject::tr("warning: judging was interrupted; the results of the "
			                          "finished submissions are kept")
			           << Qt::endl;
			return ExitInterrupted;
		}

		return ExitSuccess;
	}

} // namespace Lemon::Cli

namespace Lemon::Cli {

	auto checkContest(Contest &contest, const QString &contestDir, const Settings *settings)
	    -> QList<CheckFinding> {
		QList<CheckFinding> findings;

		QString compilerError;
		findings.append(
		    {QObject::tr("compilers"), checkCanJudge(settings, &compilerError),
		     compilerError.isEmpty() ? QObject::tr("configured compilers are executable") : compilerError});

		const QDir dataDir(QDir(contestDir).filePath(QStringLiteral("data")));
		const QDir sourceDir(QDir(contestDir).filePath(QStringLiteral("source")));
		findings.append({QObject::tr("data directory"), dataDir.exists(), dataDir.absolutePath()});
		findings.append({QObject::tr("source directory"), sourceDir.exists(), sourceDir.absolutePath()});

		for (const auto *task : contest.getTaskList()) {
			const auto name = task->getProblemTitle();

			// The online submission service writes "<sourceFileName>.<ext>" and the
			// judge looks for exactly that; a source file name that already carries
			// an extension produces "answer.cpp.cpp" and never matches.
			const bool extensionless = QFileInfo(task->getSourceFileName()).suffix().isEmpty();
			findings.append(
			    {QObject::tr("task %1: source file name").arg(name), extensionless,
			     extensionless ? task->getSourceFileName()
			                   : QObject::tr("\"%1\" already carries an extension; the judge would look for "
			                                 "\"%1.<ext>\". Use \"%2\" instead")
			                         .arg(task->getSourceFileName(),
			                              QFileInfo(task->getSourceFileName()).completeBaseName())});

			if (task->getTaskType() == Task::AnswersOnly)
				continue;

			// A compiler for the task is only a problem when the task has to be
			// compiled; the answer-file tasks are checked by the case judger.
			bool compiledHere = false;

			for (const auto *compiler : settings->getCompilerList()) {
				if (task->getCompilerConfiguration(compiler->getCompilerName()) == QLatin1String("disable"))
					continue;

				if (! QFileInfo(compiler->getCompilerLocation()).isExecutable() &&
				    QStandardPaths::findExecutable(compiler->getCompilerLocation()).isEmpty())
					continue;

				compiledHere = true;
				break;
			}

			findings.append({QObject::tr("task %1: compiler").arg(name), compiledHere,
			                 compiledHere ? QObject::tr("available")
			                              : QObject::tr("no enabled compiler is executable here")});

			for (int index = 0; index < task->getTestCaseList().size(); index++) {
				const auto *testCase = task->getTestCase(index);

				for (int file = 0; file < testCase->getInputFiles().size(); file++) {
					const auto input = testCase->getInputFiles().at(file);
					findings.append({QObject::tr("task %1: case %2 input").arg(name).arg(index + 1),
					                 QFileInfo::exists(dataDir.filePath(input)), input});
				}

				for (int file = 0; file < testCase->getOutputFiles().size(); file++) {
					const auto output = testCase->getOutputFiles().at(file);
					findings.append({QObject::tr("task %1: case %2 output").arg(name).arg(index + 1),
					                 QFileInfo::exists(dataDir.filePath(output)), output});
				}
			}
		}

		return findings;
	}

	auto renderCheckJson(const QList<CheckFinding> &findings) -> QString {
		QJsonArray array;
		bool allOk = true;

		for (const auto &finding : findings) {
			QJsonObject object;
			object.insert("subject", finding.subject);
			object.insert("ok", finding.ok);
			object.insert("detail", finding.detail);
			array.append(object);
			allOk = allOk && finding.ok;
		}

		QJsonObject root;
		root.insert("ok", allOk);
		root.insert("findings", array);
		return QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Indented));
	}

	auto prepareSelftest(Contest &contest, const QString &contestDir, int taskIndex,
	                     const QString &sourcePath, QString *error) -> bool {
		const auto *task = contest.getTask(taskIndex);

		if (task == nullptr) {
			if (error)
				*error = QObject::tr("no such task index: %1").arg(taskIndex);
			return false;
		}

		const QFileInfo source(sourcePath);

		if (! source.isFile() || ! source.isReadable()) {
			if (error)
				*error = QObject::tr("cannot read %1").arg(sourcePath);
			return false;
		}

		const auto contestantName = QString::fromLatin1(kSelftestContestant);
		const auto contestantDir = QDir(contestDir).filePath(Settings::sourcePath() + contestantName);

		if (! QDir().mkpath(contestantDir)) {
			if (error)
				*error = QObject::tr("cannot create %1").arg(contestantDir);
			return false;
		}

		const auto destination =
		    QDir(contestantDir).filePath(task->getSourceFileName() + QLatin1Char('.') + source.suffix());

		if (! QFile::copy(source.absoluteFilePath(), destination)) {
			// A rerun of the same command overwrites the previous self-test.
			if (! QFile::remove(destination) || ! QFile::copy(source.absoluteFilePath(), destination)) {
				if (error)
					*error = QObject::tr("cannot copy %1 to %2").arg(sourcePath, destination);
				return false;
			}
		}

		// refreshContestantList() discovers a contestant by its source directory, so
		// the entry for the self-test is created by asking the contest to rescan.
		contest.refreshContestantList();
		auto *contestant = contest.getContestant(contestantName);

		if (contestant == nullptr) {
			if (error)
				*error = QObject::tr("the self-test contestant could not be created");
			return false;
		}

		DEBUG("selftest source for task", taskIndex, "prepared at", destination);
		return true;
	}

} // namespace Lemon::Cli
