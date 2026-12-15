/*
 * SPDX-FileCopyrightText: 2026 Project LemonLime
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 */

// Contracts of the command line front end (lemon-cli): how a contest is found and
// read, how the scoreboard renders, how a submitting round reports, and which exit
// code each outcome maps to.  The judging path is exercised for real against the
// TestContest1 fixture, so a change in TaskJudger or CaseJudger that breaks the
// command line is caught here too.
//
// The sub-command entry points are not called directly: they write to stdout and
// return process exit codes, which is exactly what these tests want to assert, so
// every test runs the real `lemon-cli` binary (LEMON_CLI_EXECUTABLE) and looks at
// its output.

#include "../common/judging_test_util.hpp"

#include "base/LemonLog.hpp"
#include "base/settings.h"
#include "cli/clicontest.h"
#include "cli/clijudge.h"
#include "cli/clioutput.h"
#include "core/contest.h"
#include "core/contestant.h"
#include "core/task.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

#define LEMON_MODULE_NAME "CliSmoke"

class CliSmokeTest : public QObject {
	Q_OBJECT

	// A private copy of the fixture: judging compiles into source/ and writes
	// results into the .cdf, and the checked-in copy has to stay clean.
	QTemporaryDir m_root;
	QString m_contestDir;
	// A settings directory of this test's own.  lemon-cli reads the same lemon.ini
	// the desktop application uses, and a fresh CI runner has none - judging would
	// then fail with "No compiler is configured" instead of testing anything.
	QString m_settingsDir;
	// False on a machine without a tool chain this test can drive (the Windows CI
	// runners have MSVC only, and LemonLime's compiler settings here are a plain
	// g++ command line).  The judging cases then skip instead of failing: everything
	// else - contest loading, the report formats, the exit codes - still runs.
	bool m_canJudge = false;

	struct RunResult {
		int exitCode = -1;
		QString out;
		QString err;
	};

	// Runs `lemon-cli <arguments>` and waits for it.  cwd is the contest
	// directory, because Settings::dataPath() is relative to it.
	RunResult run(const QStringList &arguments, int timeoutMs = 120000) {
		RunResult result;
		QProcess process;
		process.setProcessChannelMode(QProcess::SeparateChannels);
		QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
		environment.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
		// Portable mode makes the application read <dir>/LemonLime/lemon.ini, which
		// keeps the run away from whatever the machine's own settings say.
		environment.insert(QStringLiteral("LEMON_PORTABLE"), QStringLiteral("1"));
		process.setProcessEnvironment(environment);
		process.setWorkingDirectory(m_contestDir);
		process.start(QStringLiteral(LEMON_CLI_EXECUTABLE), arguments);

		if (! process.waitForStarted()) {
			result.err = QStringLiteral("cannot start lemon-cli: %1").arg(process.errorString());
			return result;
		}

		if (! process.waitForFinished(timeoutMs)) {
			process.kill();
			process.waitForFinished(5000);
			result.err = QStringLiteral("lemon-cli timed out");
			return result;
		}

		result.exitCode = process.exitStatus() == QProcess::NormalExit ? process.exitCode() : -1;
		result.out = QString::fromUtf8(process.readAllStandardOutput());
		result.err = QString::fromUtf8(process.readAllStandardError());

		return result;
	}

	auto cdfPath() const -> QString { return m_contestDir + QStringLiteral("/TestContest1.cdf"); }

	// Judges use their own copy of the fixture: a round writes the results into the
	// .cdf and the sources it compiled into source/, and later tests assert on the
	// pristine state.
	auto freshCopy(const QString &name) -> QString {
		const auto target = m_root.path() + QStringLiteral("/") + name;
		JudgingTestUtil::copyDirRecursive(m_contestDir, target);
		return target;
	}

  private slots:
	void initTestCase() {
		QVERIFY(m_root.isValid());
		m_contestDir = m_root.path() + QStringLiteral("/TestContest1");
		JudgingTestUtil::copyDirRecursive(QStringLiteral(TEST_DATA_DIR), m_contestDir);
		QVERIFY(QFileInfo::exists(cdfPath()));

		// lemon-cli resolves its settings against its own executable directory in
		// portable mode, so the file goes next to the binary under test.
		m_settingsDir = QFileInfo(QStringLiteral(LEMON_CLI_EXECUTABLE)).absolutePath();
		m_canJudge = writeSettings();

		if (! m_canJudge)
			qInfo("no g++ on this machine: the judging cases will be skipped");
	}

	// The compilers the fixture needs, written the way the desktop application
	// saves them (Settings::saveSettings).  The test binary is a GUI-less one, so
	// the file is written with QSettings directly instead of through Settings,
	// whose setters log and need a running application.
	auto writeSettings() -> bool {
		const QDir dir(m_settingsDir);

		if (! QDir().mkpath(dir.filePath(QStringLiteral("LemonLime"))))
			return false;

		QSettings settings(dir.filePath(QStringLiteral("LemonLime/lemon.ini")), QSettings::IniFormat);
		settings.clear();
		settings.setValue("UiLanguage", QStringLiteral("en_US"));
		settings.beginGroup(QStringLiteral("GeneralSettings"));
		settings.setValue("DefaultFullScore", 100);
		settings.setValue("DefaultTimeLimit", 1000);
		settings.setValue("DefaultExtraTimeRatio", 0.2);
		settings.setValue("DefaultMemoryLimit", 512);
		settings.setValue("CompileTimeLimit", 60000);
		settings.setValue("SpecialJudgeTimeLimit", 10000);
		settings.setValue("FileSizeLimit", 50);
		settings.setValue("MaximumRejudgeTimes", 1);
		settings.setValue("MaximumJudgingThreads", 2);
		settings.setValue("PreventSleepWhileJudging", false);
		settings.setValue("DefaultInputFileExtension", QStringLiteral("in"));
		settings.setValue("DefaultOutputFileExtension", QStringLiteral("out"));
		settings.setValue("InputFileExtensions", QStringList{QStringLiteral("in")});
		settings.setValue("OutputFileExtensions", QStringList{QStringLiteral("out"), QStringLiteral("ans")});
		settings.endGroup();

		const auto gpp = QStandardPaths::findExecutable(QStringLiteral("g++"));

		if (gpp.isEmpty())
			return false;

		settings.beginWriteArray(QStringLiteral("v1.2/CompilerSettings"));
		settings.setArrayIndex(0);
		settings.setValue("CompilerType", 0); // Compiler::Typical
		settings.setValue("CompilerName", QStringLiteral("g++"));
		settings.setValue("SourceExtensions", QStringList{QStringLiteral("cpp"), QStringLiteral("cc")});
		settings.setValue("CompilerLocation", gpp);
		settings.setValue("InterpreterLocation", QString());
		settings.setValue("BytecodeExtensions", QStringList());
		settings.setValue("TimeLimitRatio", 1.0);
		settings.setValue("MemoryLimitRatio", 1.0);
		settings.setValue("DisableMemoryLimitCheck", false);
		settings.setValue("InterpreterAsWatcher", false);
		settings.beginWriteArray("Configuration");
		settings.setArrayIndex(0);
		settings.setValue("Name", QStringLiteral("default"));
		settings.setValue("CompilerArguments", QStringLiteral("-o %s %s.* -O2 -lm"));
		settings.setValue("InterpreterArguments", QString());
		settings.endArray();
		settings.endArray();

		const auto python = QStandardPaths::findExecutable(QStringLiteral("python3"));

		if (! python.isEmpty()) {
			settings.beginWriteArray(QStringLiteral("v1.2/CompilerSettings"), 2);
			settings.setArrayIndex(1);
			settings.setValue("CompilerType", 2); // Compiler::InterpretiveWithoutByteCode
			settings.setValue("CompilerName", QStringLiteral("python"));
			settings.setValue("SourceExtensions", QStringList{QStringLiteral("py")});
			settings.setValue("CompilerLocation", QString());
			settings.setValue("InterpreterLocation", python);
			settings.setValue("BytecodeExtensions", QStringList());
			settings.setValue("TimeLimitRatio", 2.0);
			settings.setValue("MemoryLimitRatio", 1.0);
			settings.setValue("DisableMemoryLimitCheck", false);
			settings.setValue("InterpreterAsWatcher", false);
			settings.beginWriteArray("Configuration");
			settings.setArrayIndex(0);
			settings.setValue("Name", QStringLiteral("default"));
			settings.setValue("CompilerArguments", QString());
			settings.setValue("InterpreterArguments", QStringLiteral("%s.py"));
			settings.endArray();
			settings.endArray();
		}

		settings.sync();
		return settings.status() == QSettings::NoError;
	}

	// --- contest loading ---------------------------------------------------

	void findsTheContestFile() {
		const auto resolved = Lemon::Cli::resolveContestFile(m_contestDir, nullptr);
		QCOMPARE(resolved, QFileInfo(cdfPath()).absoluteFilePath());

		const auto same = Lemon::Cli::resolveContestFile(cdfPath(), nullptr);
		QCOMPARE(same, QFileInfo(cdfPath()).absoluteFilePath());
	}

	void rejectsAmbiguousOrMissingContests() {
		QString error;
		QVERIFY(Lemon::Cli::resolveContestFile(m_root.path() + QStringLiteral("/nowhere"), &error).isEmpty());
		QVERIFY(error.contains(QStringLiteral("No such contest")));

		const auto twoFiles = m_root.path() + QStringLiteral("/two");
		QVERIFY(QDir().mkpath(twoFiles));
		QVERIFY(QFile::copy(cdfPath(), twoFiles + QStringLiteral("/a.cdf")));
		QVERIFY(QFile::copy(cdfPath(), twoFiles + QStringLiteral("/b.cdf")));
		error.clear();
		QVERIFY(Lemon::Cli::resolveContestFile(twoFiles, &error).isEmpty());
		QVERIFY2(error.contains(QStringLiteral("a.cdf")) && error.contains(QStringLiteral("b.cdf")),
		         qPrintable(error));
	}

	void loadsJsonContestAndMakesItTheWorkingDirectory() {
		Settings settings;
		const auto previous = QDir::currentPath();
		QString error;
		auto loaded = Lemon::Cli::loadContest(m_contestDir, &settings, &error);
		QVERIFY2(loaded.contest != nullptr, qPrintable(error));
		QCOMPARE(loaded.contest->getContestTitle(), QStringLiteral("TestContest1"));
		QCOMPARE(loaded.contestDir, QFileInfo(m_contestDir).absoluteFilePath());
		QCOMPARE(QDir::currentPath(), QFileInfo(m_contestDir).absoluteFilePath());
		QDir::setCurrent(previous);
	}

	void understandsTheLegacyBinaryContainer() {
		// A file that is not JSON is read through the MagicNumber + QDataStream
		// container the pre-JSON LemonLime wrote; anything else in that shape has to
		// be reported as broken instead of being parsed as garbage.
		Settings settings;
		QString error;
		const auto scratch = m_root.path() + QStringLiteral("/legacy");
		QVERIFY(QDir().mkpath(scratch));
		QFile broken(scratch + QStringLiteral("/broken.cdf"));
		QVERIFY(broken.open(QFile::WriteOnly));
		broken.write("\x00\x01\x02\x03 not a contest");
		broken.close();
		auto loaded = Lemon::Cli::loadContest(scratch + QStringLiteral("/broken.cdf"), &settings, &error);
		QVERIFY(loaded.contest == nullptr);
		QVERIFY(error.contains(QStringLiteral("Broken contest file")));
	}

	void reportsBrokenJson() {
		Settings settings;
		const auto scratch = m_root.path() + QStringLiteral("/broken");
		QVERIFY(QDir().mkpath(scratch));
		QFile file(scratch + QStringLiteral("/half.cdf"));
		QVERIFY(file.open(QFile::WriteOnly));
		file.write("{\"contestTitle\": \"x\", ");
		file.close();

		QString error;
		auto loaded = Lemon::Cli::loadContest(scratch + QStringLiteral("/half.cdf"), &settings, &error);
		QVERIFY(loaded.contest == nullptr);
		QVERIFY2(error.contains(QStringLiteral("Broken contest file")), qPrintable(error));
	}

	void roundTripsAStoredContest() {
		Settings settings;
		const auto previous = QDir::currentPath();
		QString error;
		auto loaded = Lemon::Cli::loadContest(m_contestDir, &settings, &error);
		QVERIFY2(loaded.contest != nullptr, qPrintable(error));

		const auto target = m_root.path() + QStringLiteral("/resaved.cdf");
		QVERIFY2(Lemon::Cli::saveContest(loaded.contest.get(), target, &error), qPrintable(error));

		QFile file(target);
		QVERIFY(file.open(QFile::ReadOnly));
		QJsonObject again;
		QVERIFY(Lemon::Cli::parseContestJson(file.readAll(), &again, &error));
		QCOMPARE(again.value("contestTitle").toString(), QStringLiteral("TestContest1"));
		QCOMPARE(again.value("tasks").toArray().size(), 2);

		QDir::setCurrent(previous);
	}

	// --- rendering ---------------------------------------------------------

	void rendersStoredResultsAsTextAndJson() {
		Settings settings;
		const auto previous = QDir::currentPath();
		QString error;
		auto loaded = Lemon::Cli::loadContest(m_contestDir, &settings, &error);
		QVERIFY2(loaded.contest != nullptr, qPrintable(error));

		// Nothing has been judged yet: the board says so instead of printing an
		// empty table.
		auto result = Lemon::Cli::collectResult(*loaded.contest, {}, {});
		QCOMPARE(result.contestants.size(), 2);
		// Nothing was judged, so nothing can be "accepted" yet.
		QVERIFY(! result.allAccepted);
		const auto text = Lemon::Cli::renderText(result, false);
		QVERIFY2(text.contains(QStringLiteral("not judged")), qPrintable(text));
		QVERIFY(! text.contains(QStringLiteral("\x1b[")));

		const auto json = Lemon::Cli::renderJson(result);
		QJsonParseError parseError;
		const auto document = QJsonDocument::fromJson(json.toUtf8(), &parseError);
		QCOMPARE(parseError.error, QJsonParseError::NoError);
		QCOMPARE(document.object().value("contest").toString(), QStringLiteral("TestContest1"));
		QCOMPARE(document.object().value("contestants").toArray().size(), 2);

		QDir::setCurrent(previous);
	}

	void namesVerdictsInEnglish() {
		QCOMPARE(Lemon::Cli::verdictName(CorrectAnswer), QStringLiteral("Correct Answer"));
		QCOMPARE(Lemon::Cli::verdictName(WrongAnswer), QStringLiteral("Wrong Answer"));
		QCOMPARE(Lemon::Cli::verdictName(TimeLimitExceeded), QStringLiteral("Time Limit Exceeded"));
		QCOMPARE(Lemon::Cli::verdictName(CompileFailed), QStringLiteral("Compile Failed"));
		QCOMPARE(Lemon::Cli::compileStateName(CompileSuccessfully), QStringLiteral("Compiled Successfully"));
	}

	// --- exit codes and the real commands ----------------------------------

	void helpSucceeds() {
		const auto result = run({QStringLiteral("help")});
		QCOMPARE(result.exitCode, 0);
		QVERIFY(result.out.contains(QStringLiteral("judge")));
		QVERIFY(result.out.contains(QStringLiteral("Exit codes")));
	}

	void unknownCommandIsAUsageError() {
		const auto result = run({QStringLiteral("frobnicate")});
		QCOMPARE(result.exitCode, Lemon::Cli::ExitUsage);
		QVERIFY(result.err.contains(QStringLiteral("unknown command")));
	}

	void brokenContestExitsWithItsOwnCode() {
		const auto result = run({QStringLiteral("list"), m_root.path() + QStringLiteral("/missing.cdf")});
		QCOMPARE(result.exitCode, Lemon::Cli::ExitContestBroken);
		QVERIFY(result.err.contains(QStringLiteral("No such contest")));
	}

	void listPrintsTasksAndContestants() {
		const auto result = run({QStringLiteral("list"), cdfPath()});
		QCOMPARE(result.exitCode, 0);
		QVERIFY(result.out.contains(QStringLiteral("helloworld")));
		QVERIFY(result.out.contains(QStringLiteral("user1")));

		const auto asJson =
		    run({QStringLiteral("list"), cdfPath(), QStringLiteral("--format"), QStringLiteral("json")});
		QCOMPARE(asJson.exitCode, 0);
		QJsonParseError parseError;
		const auto document = QJsonDocument::fromJson(asJson.out.toUtf8(), &parseError);
		QCOMPARE(parseError.error, QJsonParseError::NoError);
		QCOMPARE(document.object().value("tasks").toArray().size(), 2);
		QCOMPARE(document.object().value("contestants").toArray().size(), 2);
	}

	void checkReportsTheFixtureAsJudgeable() {
		if (! m_canJudge)
			QSKIP("no g++ to judge with");

		const auto result = run({QStringLiteral("check"), cdfPath()});
		QCOMPARE(result.exitCode, Lemon::Cli::ExitSuccess);
		QVERIFY2(result.out.contains(QStringLiteral("the contest looks judgeable here")),
		         qPrintable(result.out));
	}

	void checkFlagsASourceNameWithExtension() {
		// "helloworld.cpp" as the task's source file name makes judging look for
		// "helloworld.cpp.cpp" and every submission turns into CompileFailed.
		const auto scratch = freshCopy(QStringLiteral("badname"));
		QFile file(scratch + QStringLiteral("/TestContest1.cdf"));
		QVERIFY(file.open(QFile::ReadOnly));
		auto data = file.readAll();
		file.close();
		data.replace("\"sourceFileName\":\"helloworld\"", "\"sourceFileName\":\"helloworld.cpp\"");
		QVERIFY(file.open(QFile::WriteOnly | QFile::Truncate));
		file.write(data);
		file.close();

		const auto result = run({QStringLiteral("check"), scratch + QStringLiteral("/TestContest1.cdf")});
		QCOMPARE(result.exitCode, Lemon::Cli::ExitNotAccepted);
		QVERIFY2(result.out.contains(QStringLiteral("already carries an extension")), qPrintable(result.out));
	}

	void judgingRoundReachesTheFixturesVerdicts() {
		if (! m_canJudge)
			QSKIP("no g++ to judge with");

		// The same matrix test1 asserts in the GUI, through the command line.
		const auto scratch = freshCopy(QStringLiteral("matrix"));
		const auto result = run({QStringLiteral("judge"), scratch + QStringLiteral("/TestContest1.cdf"),
		                         QStringLiteral("--format"), QStringLiteral("json")},
		                        300000);
		QVERIFY2(! result.err.contains(QStringLiteral("cannot start")), qPrintable(result.err));
		// user1 has a WA and a TLE, user2 has a submission the fixture never
		// supplies: the round is not accepted.
		QCOMPARE(result.exitCode, Lemon::Cli::ExitNotAccepted);

		QJsonParseError parseError;
		const auto document = QJsonDocument::fromJson(result.out.toUtf8(), &parseError);
		QVERIFY2(parseError.error == QJsonParseError::NoError, qPrintable(result.out.left(200)));
		const auto andrews = document.object().value("contestants").toArray();
		QCOMPARE(andrews.size(), 2);

		// user2 answers every helloworld case correctly.
		for (const auto &entry : andrews) {
			const auto object = entry.toObject();

			if (object.value("name").toString() != QStringLiteral("user2"))
				continue;

			const auto tasks = object.value("tasks").toArray();
			QCOMPARE(tasks.size(), 2);
			QCOMPARE(tasks.at(1).toObject().value("score").toInt(), 100);
			const auto cases = tasks.at(1).toObject().value("cases").toArray();
			QCOMPARE(cases.size(), 6);

			for (const auto &one : cases)
				QCOMPARE(one.toObject().value("resultName").toString(), QStringLiteral("Correct Answer"));
		}
	}

	void judgingWritesTheResultsBack() {
		if (! m_canJudge)
			QSKIP("no g++ to judge with");

		const auto scratch = freshCopy(QStringLiteral("saved"));
		const auto contest = scratch + QStringLiteral("/TestContest1.cdf");
		const auto result = run({QStringLiteral("judge"), contest, QStringLiteral("--quiet")}, 300000);
		QCOMPARE(result.exitCode, Lemon::Cli::ExitNotAccepted);

		QFile file(contest);
		QVERIFY(file.open(QFile::ReadOnly));
		const auto document = QJsonDocument::fromJson(file.readAll());
		QVERIFY(document.isObject());
		const auto contestants = document.object().value("contestants").toArray();
		QCOMPARE(contestants.size(), 2);
		// The saved file carries the judging result, not just the sources.
		QVERIFY(contestants.at(0).toObject().value("checkJudged").toArray().at(1).toBool());
	}

	void noSaveLeavesTheContestFileAlone() {
		if (! m_canJudge)
			QSKIP("no g++ to judge with");

		const auto scratch = freshCopy(QStringLiteral("nosave"));
		const auto contest = scratch + QStringLiteral("/TestContest1.cdf");
		QFile file(contest);
		QVERIFY(file.open(QFile::ReadOnly));
		const auto before = file.readAll();
		file.close();

		run({QStringLiteral("judge"), contest, QStringLiteral("--no-save"), QStringLiteral("--quiet")},
		    300000);

		QVERIFY(file.open(QFile::ReadOnly));
		QCOMPARE(file.readAll(), before);
	}

	void judgingIsRestrictedToTheSelectedSubmission() {
		if (! m_canJudge)
			QSKIP("no g++ to judge with");

		const auto scratch = freshCopy(QStringLiteral("filtered"));
		const auto contest = scratch + QStringLiteral("/TestContest1.cdf");
		const auto result = run({QStringLiteral("judge"), contest, QStringLiteral("--contestant"),
		                         QStringLiteral("user2"), QStringLiteral("--task"), QStringLiteral("1"),
		                         QStringLiteral("--format"), QStringLiteral("json")},
		                        300000);
		// user2 answers every helloworld case; the aplusb task was not judged.
		const auto document = QJsonDocument::fromJson(result.out.toUtf8());
		const auto contestants = document.object().value("contestants").toArray();
		QCOMPARE(contestants.size(), 1);
		QCOMPARE(contestants.at(0).toObject().value("name").toString(), QStringLiteral("user2"));
		const auto tasks = contestants.at(0).toObject().value("tasks").toArray();
		QCOMPARE(tasks.size(), 1);
		QCOMPARE(tasks.at(0).toObject().value("index").toInt(), 1);
	}

	void unknownSelectionIsAUsageError() {
		if (! m_canJudge)
			QSKIP("no g++ to judge with");

		const auto badContestant = run(
		    {QStringLiteral("judge"), cdfPath(), QStringLiteral("--contestant"), QStringLiteral("nobody")});
		QCOMPARE(badContestant.exitCode, Lemon::Cli::ExitUsage);

		const auto badTask =
		    run({QStringLiteral("judge"), cdfPath(), QStringLiteral("--task"), QStringLiteral("99")});
		QCOMPARE(badTask.exitCode, Lemon::Cli::ExitUsage);
	}

	void exportWritesCsvAndHtml() {
		const auto csv = m_root.path() + QStringLiteral("/score.csv");
		const auto csvRun = run({QStringLiteral("export"), cdfPath(), QStringLiteral("--format"),
		                         QStringLiteral("csv"), QStringLiteral("--output"), csv});
		QCOMPARE(csvRun.exitCode, 0);
		QFile file(csv);
		QVERIFY(file.open(QFile::ReadOnly));
		const auto content = QString::fromUtf8(file.readAll());
		file.close();
		QVERIFY2(
		    content.contains(QStringLiteral("\"Rank\",\"Name\",\"aplusb\",\"helloworld\",\"Total Score\"")),
		    qPrintable(content));
		QVERIFY(content.contains(QStringLiteral("user1")));

		const auto html = m_root.path() + QStringLiteral("/score.html");
		const auto htmlRun = run({QStringLiteral("export"), cdfPath(), QStringLiteral("--output"), html});
		QCOMPARE(htmlRun.exitCode, 0);
		QFile markupFile(html);
		QVERIFY(markupFile.open(QFile::ReadOnly));
		const auto markup = QString::fromUtf8(markupFile.readAll());
		QVERIFY2(markup.contains(QStringLiteral("<html>")), qPrintable(markup.left(160)));
		QVERIFY(markup.contains(QStringLiteral("TestContest1")));
	}

	void resultDoesNotJudge() {
		const auto result =
		    run({QStringLiteral("result"), cdfPath(), QStringLiteral("--format"), QStringLiteral("json")});
		QCOMPARE(result.exitCode, 0);
		const auto document = QJsonDocument::fromJson(result.out.toUtf8());
		const auto contestants = document.object().value("contestants").toArray();
		QCOMPARE(contestants.size(), 2);

		for (const auto &entry : contestants)
			for (const auto &task : entry.toObject().value("tasks").toArray())
				QVERIFY(! task.toObject().value("judged").toBool());
	}

#ifdef LEMON_ONLINE_SERVER
	void serverGeneratesUsersAndServesTheLoginPage() {
		// Port 0 lets the kernel pick one; the command prints the address it bound,
		// and the test polls it until the service answers.
		const auto scratch = freshCopy(QStringLiteral("served"));
		const auto contest = scratch + QStringLiteral("/TestContest1.cdf");

		QProcess process;
		QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
		environment.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
		// Portable mode makes the application read <dir>/LemonLime/lemon.ini, which
		// keeps the run away from whatever the machine's own settings say.
		environment.insert(QStringLiteral("LEMON_PORTABLE"), QStringLiteral("1"));
		process.setProcessEnvironment(environment);
		process.setWorkingDirectory(scratch);
		process.start(QStringLiteral(LEMON_CLI_EXECUTABLE),
		              {QStringLiteral("server"), contest, QStringLiteral("--host"),
		               QStringLiteral("127.0.0.1"), QStringLiteral("--port"), QStringLiteral("0"),
		               QStringLiteral("--generate-users"), QStringLiteral("2"),
		               QStringLiteral("--print-passwords"), QStringLiteral("--no-auto-judge")});
		QVERIFY(process.waitForStarted());
		QVERIFY(process.waitForReadyRead(60000));

		QString output;
		QString address;
		const auto deadline = QDeadlineTimer(60000);

		while (! deadline.hasExpired()) {
			output += QString::fromUtf8(process.readAllStandardOutput());

			const auto marker = output.indexOf(QStringLiteral("listening on http://"));

			if (marker >= 0) {
				const auto rest = output.mid(marker + int(qstrlen("listening on ")));
				address = rest.section(QLatin1Char(' '), 0, 0);
				break;
			}

			process.waitForReadyRead(500);
		}

		QVERIFY2(! address.isEmpty(), qPrintable(output));
		QVERIFY(output.contains(QStringLiteral("student01")));

		QVERIFY(QFileInfo::exists(scratch + QStringLiteral("/online_users.json")));
		QVERIFY(QFileInfo::exists(scratch + QStringLiteral("/online_users_passwords.csv")));

		process.kill();
		process.waitForFinished(10000);
	}
#endif

	void selftestJudgesAnOwnSource() {
		if (! m_canJudge)
			QSKIP("no g++ to judge with");

		const auto scratch = freshCopy(QStringLiteral("selftest"));
		const auto source = scratch + QStringLiteral("/hello.cpp");
		QFile file(source);
		QVERIFY(file.open(QFile::WriteOnly));
		// helloworld expects "AC" on every case.
		file.write("#include <cstdio>\nint main() { printf(\"AC\\n\"); return 0; }\n");
		file.close();

		const auto result = run({QStringLiteral("selftest"), scratch + QStringLiteral("/TestContest1.cdf"),
		                         source, QStringLiteral("--task"), QStringLiteral("1")},
		                        300000);
		QVERIFY2(result.exitCode == 0, qPrintable(result.out + result.err));
		QVERIFY2(result.out.contains(QStringLiteral("all accepted")), qPrintable(result.out));
	}
};

QTEST_GUILESS_MAIN(CliSmokeTest)
#include "main.moc"
