/*
 * SPDX-FileCopyrightText: 2026 Project LemonLime
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 */

#include "cliapplication.h"
//
#include "base/LemonLog.hpp"
#include "base/settings.h"
#include "clicontest.h"
#include "cliexport.h"
#include "clijudge.h"
#include "clioutput.h"
#include "cliserver.h"
//
#include "core/contest.h"
#include "core/contestant.h"
#include "core/task.h"
//
#include <QCommandLineParser>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QTextStream>
//
#include <algorithm>
#include <iostream>

#define LEMON_MODULE_NAME "Cli"

namespace Lemon::Cli {

	namespace {
		auto out() -> QTextStream & {
			static QTextStream stream(stdout);
			return stream;
		}

		auto err() -> QTextStream & {
			static QTextStream stream(stderr);
			return stream;
		}

		auto usageError(const QString &message, const QString &hint = {}) -> int {
			err() << QObject::tr("error: %1").arg(message) << Qt::endl;

			if (! hint.isEmpty())
				err() << hint << Qt::endl;

			return ExitUsage;
		}

		auto parseOutputFormat(const QString &text, OutputFormat *format) -> bool {
			if (text.compare(QLatin1String("text"), Qt::CaseInsensitive) == 0) {
				*format = OutputFormat::Text;
				return true;
			}

			if (text.compare(QLatin1String("json"), Qt::CaseInsensitive) == 0) {
				*format = OutputFormat::Json;
				return true;
			}

			return false;
		}

		auto parseExportFormat(const QString &text, ExportFormat *format) -> bool {
			if (text.compare(QLatin1String("html"), Qt::CaseInsensitive) == 0) {
				*format = ExportFormat::Html;
				return true;
			}

			if (text.compare(QLatin1String("html-small"), Qt::CaseInsensitive) == 0 ||
			    text.compare(QLatin1String("html_small"), Qt::CaseInsensitive) == 0) {
				*format = ExportFormat::HtmlSmall;
				return true;
			}

			if (text.compare(QLatin1String("csv"), Qt::CaseInsensitive) == 0) {
				*format = ExportFormat::Csv;
				return true;
			}

			return false;
		}

		// Delivers a rendered report either to stdout ("-" too) or to --output.
		auto emitReport(const QString &text, const QString &outputPath, int successCode) -> int {
			if (outputPath.isEmpty() || outputPath == QLatin1String("-")) {
				out() << text << Qt::flush;
				return successCode;
			}

			QFile file(outputPath);

			if (! file.open(QFile::WriteOnly | QFile::Text)) {
				err() << QObject::tr("error: cannot write %1: %2").arg(outputPath, file.errorString())
				      << Qt::endl;
				return ExitInternal;
			}

			QTextStream stream(&file);
			stream.setEncoding(QStringConverter::Utf8);
			stream << text;

			if (stream.status() != QTextStream::Ok) {
				err() << QObject::tr("error: cannot write %1").arg(outputPath) << Qt::endl;
				return ExitInternal;
			}

			return successCode;
		}

		auto splitList(const QStringList &values) -> QStringList {
			QStringList result;

			for (const auto &value : values)
				for (const auto &part : value.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
					const auto trimmed = part.trimmed();

					if (! trimmed.isEmpty() && ! result.contains(trimmed))
						result.append(trimmed);
				}

			return result;
		}

		// Colour is off unless the user asked for it: a report going into a log file
		// or a pipe must not grow escape sequences.  --color auto opts in to the
		// terminal guess, --color always to unconditional escapes.
		auto shouldUseColor(const QString &mode) -> bool {
			if (mode.compare(QLatin1String("always"), Qt::CaseInsensitive) == 0)
				return true;

			if (mode.compare(QLatin1String("never"), Qt::CaseInsensitive) == 0)
				return false;

			return ! qEnvironmentVariableIsEmpty("TERM") && qgetenv("TERM") != QByteArrayLiteral("dumb") &&
			       qEnvironmentVariableIsEmpty("NO_COLOR");
		}

		auto makeResult(const LoadedContest &loaded, const QStringList &contestants,
		                const QVector<int> &tasks) -> ContestResult {
			auto result = collectResult(*loaded.contest, contestants, tasks);
			result.contestFile = loaded.filePath;
			return result;
		}
	} // namespace

	CliApplication::CliApplication() = default;

	CliApplication::~CliApplication() = default;

	auto CliApplication::commandSettings() -> Settings * {
		if (! settingsOwner) {
			settingsOwner = std::make_unique<Settings>();
			// Deliberately loadSettings(): a command line run uses the compilers and
			// limits the teacher configured in the desktop application.
			settingsOwner->loadSettings();
		}

		return settingsOwner.get();
	}

	auto CliApplication::readContest(const QString &path) -> std::optional<LoadedContest> {
		QString error;
		auto loaded = loadContest(path, commandSettings(), &error);

		if (! loaded.contest) {
			err() << QObject::tr("error: %1").arg(error) << Qt::endl;
			return std::nullopt;
		}

		LoadedContest result;
		result.filePath = loaded.filePath;
		result.contestDir = loaded.contestDir;
		result.contest = std::move(loaded.contest);
		LOG("contest", result.filePath, "loaded");
		return result;
	}

	auto CliApplication::run(const QStringList &arguments) -> int {
		QStringList args = arguments;
		auto programName = args.isEmpty() ? QStringLiteral("lemon-cli") : args.takeFirst();

		// `lemon --cli ...` hands the tail of its own command line over with the
		// marker still in place.
		if (! args.isEmpty() && args.first() == QLatin1String("--cli")) {
			programName = QStringLiteral("lemon-cli");
			args.removeFirst();
		}

		if (args.isEmpty()) {
			printUsage(programName);
			return ExitSuccess;
		}

		const auto command = args.takeFirst();

		if (command == QLatin1String("help") || command == QLatin1String("--help") ||
		    command == QLatin1String("-h")) {
			printUsage(programName);
			return ExitSuccess;
		}

		if (command == QLatin1String("--version") || command == QLatin1String("version")) {
			out() << "LemonLime " << LEMON_VERSION_STRING << " (" << LEMON_VERSION_BUILD << ")" << Qt::endl;
			return ExitSuccess;
		}

		// The sub-commands parse `args` with QCommandLineParser, which expects the
		// program name in front of the real arguments.  Keep it there: without it a
		// single leftover word is taken for the program name and no positional
		// argument is reported at all.
		args.prepend(programName);

		if (command == QLatin1String("judge"))
			return runJudge(args);

		if (command == QLatin1String("list"))
			return runList(args);

		if (command == QLatin1String("result"))
			return runResult(args);

		if (command == QLatin1String("export"))
			return runExport(args);

		if (command == QLatin1String("server"))
			return runServer(args);

		if (command == QLatin1String("check"))
			return runCheck(args);

		if (command == QLatin1String("selftest"))
			return runSelftest(args);

		return usageError(QObject::tr("unknown command: %1").arg(command),
		                  QObject::tr("Run \"%1 help\" for the list of commands.").arg(programName));
	}

	auto CliApplication::printUsage(const QString &program) const -> void {
		out() << QObject::tr("%1 - LemonLime, judged from the command line").arg(program) << Qt::endl;
		out() << QObject::tr("Usage: %1 <command> [options]").arg(program) << Qt::endl << Qt::endl;
		out() << QObject::tr("Commands:") << Qt::endl;
		out() << QObject::tr("  judge <contest>    Judge the submissions and print the scoreboard")
		      << Qt::endl;
		out() << QObject::tr("  list <contest>     List the tasks and the contestants") << Qt::endl;
		out() << QObject::tr("  result <contest>   Print the stored results without judging") << Qt::endl;
		out() << QObject::tr("  export <contest>   Write the scoreboard as html, html-small or csv")
		      << Qt::endl;
		out() << QObject::tr("  server <contest>   Run the online submission service without the GUI")
		      << Qt::endl;
		out() << QObject::tr("  check <contest>    Check that the contest can be judged on this machine")
		      << Qt::endl;
		out() << QObject::tr("  selftest <contest> <source>") << Qt::endl;
		out() << QObject::tr("                     Judge one file of your own against a task's data")
		      << Qt::endl;
		out() << Qt::endl;
		out() << QObject::tr("Options shared by the reporting commands:") << Qt::endl;
		out() << QObject::tr("  --format text|json Output format (default: text)") << Qt::endl;
		out() << QObject::tr("  --output FILE      Write the report to FILE instead of stdout") << Qt::endl;
		out() << QObject::tr("  --color MODE       auto, always or never (default: never)") << Qt::endl;
		out() << QObject::tr("  --contestant NAME  Restrict to this contestant (repeatable, comma separated)")
		      << Qt::endl;
		out() << QObject::tr("  --task N           Restrict to this task index, 0 based (repeatable)")
		      << Qt::endl;
		out() << QObject::tr("  --verbose, --quiet Progress on stderr") << Qt::endl;
		out() << QObject::tr("  --version          Print the version and exit") << Qt::endl;
		out() << Qt::endl;
		out() << QObject::tr("Exit codes:") << Qt::endl;
		out() << QObject::tr("  0 success            1 not all accepted     2 interrupted") << Qt::endl;
		out() << QObject::tr("  4 no online service  5 cannot listen        64 usage error") << Qt::endl;
		out() << QObject::tr("  66 broken contest    70 internal error") << Qt::endl;
		out().flush();
	}

} // namespace Lemon::Cli

namespace Lemon::Cli {

	auto CliApplication::runJudge(const QStringList &arguments) -> int {
		QCommandLineParser parser;
		parser.setApplicationDescription(QObject::tr("Judge the submissions of a contest."));
		parser.addHelpOption();
		parser.addPositionalArgument(QStringLiteral("contest"), QObject::tr("Contest file or directory"));
		const QCommandLineOption contestantsOption(
		    QStringLiteral("contestant"),
		    QObject::tr("Judge only this contestant (repeatable, comma separated)"), QStringLiteral("name"));
		const QCommandLineOption tasksOption(QStringLiteral("task"),
		                                     QObject::tr("Judge only this task index, 0 based (repeatable)"),
		                                     QStringLiteral("index"));
		const QCommandLineOption formatOption(QStringLiteral("format"), QObject::tr("text or json"),
		                                      QStringLiteral("format"), QStringLiteral("text"));
		const QCommandLineOption outputOption(
		    QStringLiteral("output"), QObject::tr("Write the report to this file"), QStringLiteral("file"));
		const QCommandLineOption colorOption(QStringLiteral("color"), QObject::tr("auto, always or never"),
		                                     QStringLiteral("mode"), QStringLiteral("never"));
		const QCommandLineOption noSaveOption(
		    QStringLiteral("no-save"), QObject::tr("Do not write the results back to the contest file"));
		const QCommandLineOption jobsOption(
		    QStringLiteral("jobs"), QObject::tr("Test cases judged at the same time"), QStringLiteral("n"));
		const QCommandLineOption noSleepOption(QStringLiteral("no-prevent-sleep"),
		                                       QObject::tr("Do not keep the machine awake while judging"));
		const QCommandLineOption verboseOption(QStringLiteral("verbose"), QObject::tr("Progress on stderr"));
		const QCommandLineOption quietOption(QStringLiteral("quiet"), QObject::tr("No progress"));
		parser.addOptions({contestantsOption, tasksOption, formatOption, outputOption, colorOption,
		                   noSaveOption, jobsOption, noSleepOption, verboseOption, quietOption});

		if (! parser.parse(arguments))
			return usageError(parser.errorText());

		if (parser.isSet(QStringLiteral("help"))) {
			parser.showHelp();
			out().flush();
			return ExitSuccess;
		}

		// Everything that is not an option is the contest path.
		const auto positional = parser.positionalArguments();
		const QString contestPath = positional.isEmpty() ? QString() : positional.last();

		if (contestPath.isEmpty())
			return usageError(QObject::tr("judge needs a contest file or directory"));

		OutputFormat format;

		if (! parseOutputFormat(parser.value(formatOption), &format))
			return usageError(QObject::tr("unknown --format: %1").arg(parser.value(formatOption)));

		int jobs = 0;

		if (parser.isSet(jobsOption)) {
			bool ok = false;
			jobs = parser.value(jobsOption).toInt(&ok);

			if (! ok || jobs < 1)
				return usageError(QObject::tr("--jobs needs a positive number"));
		}

		QVector<int> taskFilter;

		for (const auto &value : parser.values(tasksOption)) {
			bool ok = false;
			const int index = value.toInt(&ok);

			if (! ok)
				return usageError(QObject::tr("--task needs a task index, got \"%1\"").arg(value));

			taskFilter.append(index);
		}

		const auto loaded = readContest(contestPath);

		if (! loaded)
			return ExitContestBroken;

		QString judgeError;

		if (! checkCanJudge(commandSettings(), &judgeError)) {
			err() << QObject::tr("error: %1").arg(judgeError) << Qt::endl;
			return ExitInternal;
		}

		applyParallelism(commandSettings(), jobs, ! parser.isSet(noSleepOption));

		JudgeOptions options;
		options.contestantFilter = splitList(parser.values(contestantsOption));
		options.taskFilter = taskFilter;
		options.verbose = parser.isSet(verboseOption) && ! parser.isSet(quietOption);

		const int judgeCode = judgeContest(*loaded->contest, options, commandSettings());

		if (judgeCode != ExitSuccess && judgeCode != ExitInterrupted)
			return judgeCode;

		if (! parser.isSet(noSaveOption)) {
			QString saveError;

			if (! saveContest(loaded->contest.get(), loaded->filePath, &saveError))
				err() << QObject::tr("warning: %1").arg(saveError) << Qt::endl;
		}

		const auto result = makeResult(*loaded, options.contestantFilter, options.taskFilter);
		const auto report = format == OutputFormat::Json
		                        ? renderJson(result)
		                        : renderText(result, shouldUseColor(parser.value(colorOption)));
		const int reportCode = emitReport(report, parser.value(outputOption), ExitSuccess);

		if (reportCode != ExitSuccess)
			return reportCode;

		// A judging round that was interrupted keeps the results it already has, so
		// the report above is still useful; the exit code says it is incomplete.
		return judgeCode == ExitInterrupted ? ExitInterrupted
		                                    : (result.allAccepted ? ExitSuccess : ExitNotAccepted);
	}

	auto CliApplication::runList(const QStringList &arguments) -> int {
		QCommandLineParser parser;
		parser.setApplicationDescription(QObject::tr("List the tasks and contestants of a contest."));
		parser.addHelpOption();
		parser.addPositionalArgument(QStringLiteral("contest"), QObject::tr("Contest file or directory"));
		const QCommandLineOption formatOption(QStringLiteral("format"), QObject::tr("text or json"),
		                                      QStringLiteral("format"), QStringLiteral("text"));
		const QCommandLineOption tasksOnlyOption(QStringLiteral("tasks-only"),
		                                         QObject::tr("Do not list contestants"));
		const QCommandLineOption contestantsOnlyOption(QStringLiteral("contestants-only"),
		                                               QObject::tr("Do not list tasks"));
		parser.addOptions({formatOption, tasksOnlyOption, contestantsOnlyOption});

		if (! parser.parse(arguments))
			return usageError(parser.errorText());

		if (parser.isSet(QStringLiteral("help"))) {
			parser.showHelp();
			out().flush();
			return ExitSuccess;
		}

		const auto positional = parser.positionalArguments();
		const QString contestPath = positional.isEmpty() ? QString() : positional.last();

		if (contestPath.isEmpty())
			return usageError(QObject::tr("list needs a contest file or directory"));

		OutputFormat format;

		if (! parseOutputFormat(parser.value(formatOption), &format))
			return usageError(QObject::tr("unknown --format: %1").arg(parser.value(formatOption)));

		const auto loaded = readContest(contestPath);

		if (! loaded)
			return ExitContestBroken;

		const auto &tasks = loaded->contest->getTaskList();
		const auto contestants = loaded->contest->getContestantList();
		const bool showTasks = ! parser.isSet(contestantsOnlyOption);
		const bool showContestants = ! parser.isSet(tasksOnlyOption);

		if (format == OutputFormat::Json) {
			QJsonArray taskArray;

			for (int i = 0; i < tasks.size(); i++) {
				const auto *task = tasks.at(i);
				QJsonObject object;
				object.insert("index", i);
				object.insert("title", task->getProblemTitle());
				object.insert("sourceFileName", task->getSourceFileName());
				object.insert("fullScore", task->getTotalScore());
				object.insert("testCases", task->getTestCaseList().size());
				taskArray.append(object);
			}

			QJsonArray contestantArray;

			for (const auto *contestant : contestants)
				contestantArray.append(contestant->getContestantName());

			QJsonObject root;
			root.insert("contest", loaded->contest->getContestTitle());
			root.insert("contestFile", loaded->filePath);
			root.insert("tasks", taskArray);
			root.insert("contestants", contestantArray);
			out() << QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Indented)) << Qt::flush;
			return ExitSuccess;
		}

		out() << QStringLiteral("%1  (%2)").arg(loaded->contest->getContestTitle(), loaded->filePath)
		      << Qt::endl;

		if (showTasks) {
			out() << QObject::tr("tasks:") << Qt::endl;

			for (int i = 0; i < tasks.size(); i++) {
				const auto *task = tasks.at(i);
				out() << QStringLiteral("  #%1 %2  source %3  %4 case(s)  score %5")
				             .arg(i)
				             .arg(task->getProblemTitle(), task->getSourceFileName())
				             .arg(task->getTestCaseList().size())
				             .arg(task->getTotalScore())
				      << Qt::endl;
			}
		}

		if (showContestants) {
			out() << QObject::tr("contestants:") << Qt::endl;

			for (const auto *contestant : contestants)
				out() << QStringLiteral("  %1").arg(contestant->getContestantName()) << Qt::endl;
		}

		out().flush();
		return ExitSuccess;
	}

	auto CliApplication::runResult(const QStringList &arguments) -> int {
		QCommandLineParser parser;
		parser.setApplicationDescription(QObject::tr("Print the stored results of a contest."));
		parser.addHelpOption();
		parser.addPositionalArgument(QStringLiteral("contest"), QObject::tr("Contest file or directory"));
		const QCommandLineOption formatOption(QStringLiteral("format"), QObject::tr("text or json"),
		                                      QStringLiteral("format"), QStringLiteral("text"));
		const QCommandLineOption outputOption(
		    QStringLiteral("output"), QObject::tr("Write the report to this file"), QStringLiteral("file"));
		const QCommandLineOption colorOption(QStringLiteral("color"), QObject::tr("auto, always or never"),
		                                     QStringLiteral("mode"), QStringLiteral("never"));
		const QCommandLineOption contestantsOption(
		    QStringLiteral("contestant"), QObject::tr("Only this contestant"), QStringLiteral("name"));
		const QCommandLineOption tasksOption(QStringLiteral("task"), QObject::tr("Only this task index"),
		                                     QStringLiteral("index"));
		parser.addOptions({formatOption, outputOption, colorOption, contestantsOption, tasksOption});

		if (! parser.parse(arguments))
			return usageError(parser.errorText());

		if (parser.isSet(QStringLiteral("help"))) {
			parser.showHelp();
			out().flush();
			return ExitSuccess;
		}

		const auto positional = parser.positionalArguments();
		const QString contestPath = positional.isEmpty() ? QString() : positional.last();

		if (contestPath.isEmpty())
			return usageError(QObject::tr("result needs a contest file or directory"));

		OutputFormat format;

		if (! parseOutputFormat(parser.value(formatOption), &format))
			return usageError(QObject::tr("unknown --format: %1").arg(parser.value(formatOption)));

		QVector<int> taskFilter;

		for (const auto &value : parser.values(tasksOption)) {
			bool ok = false;
			const int index = value.toInt(&ok);

			if (! ok)
				return usageError(QObject::tr("--task needs a task index, got \"%1\"").arg(value));

			taskFilter.append(index);
		}

		const auto loaded = readContest(contestPath);

		if (! loaded)
			return ExitContestBroken;

		const auto filter = splitList(parser.values(contestantsOption));
		const auto unknownNames = unknownContestants(*loaded->contest, filter);

		if (! unknownNames.isEmpty())
			return usageError(QObject::tr("no such contestant: %1").arg(unknownNames.join(", ")));

		const auto unknownTasks = unknownTaskIndices(*loaded->contest, taskFilter);

		if (! unknownTasks.isEmpty())
			return usageError(QObject::tr("no such task index: %1").arg([&unknownTasks] {
				QStringList list;
				for (const int index : unknownTasks)
					list << QString::number(index);
				return list.join(", ");
			}()));

		const auto result = makeResult(*loaded, filter, taskFilter);
		const auto report = format == OutputFormat::Json
		                        ? renderJson(result)
		                        : renderText(result, shouldUseColor(parser.value(colorOption)));
		return emitReport(report, parser.value(outputOption), ExitSuccess);
	}

	auto CliApplication::runExport(const QStringList &arguments) -> int {
		QCommandLineParser parser;
		parser.setApplicationDescription(QObject::tr("Export the scoreboard of a contest."));
		parser.addHelpOption();
		parser.addPositionalArgument(QStringLiteral("contest"), QObject::tr("Contest file or directory"));
		const QCommandLineOption formatOption(QStringLiteral("format"),
		                                      QObject::tr("html, html-small or csv"),
		                                      QStringLiteral("format"), QStringLiteral("html"));
		const QCommandLineOption outputOption(QStringLiteral("output"),
		                                      QObject::tr("Destination file (default: next to the contest)"),
		                                      QStringLiteral("file"));
		parser.addOptions({formatOption, outputOption});

		if (! parser.parse(arguments))
			return usageError(parser.errorText());

		if (parser.isSet(QStringLiteral("help"))) {
			parser.showHelp();
			out().flush();
			return ExitSuccess;
		}

		const auto positional = parser.positionalArguments();
		const QString contestPath = positional.isEmpty() ? QString() : positional.last();

		if (contestPath.isEmpty())
			return usageError(QObject::tr("export needs a contest file or directory"));

		ExportFormat format;

		if (! parseExportFormat(parser.value(formatOption), &format))
			return usageError(QObject::tr("unknown --format: %1").arg(parser.value(formatOption)));

		const auto loaded = readContest(contestPath);

		if (! loaded)
			return ExitContestBroken;

		auto destination = parser.value(outputOption);

		if (destination.isEmpty())
			destination = QDir(loaded->contestDir)
			                  .filePath(QFileInfo(loaded->filePath).completeBaseName() + QLatin1Char('.') +
			                            defaultExtension(format));

		QString error;

		if (! exportResult(*loaded->contest, {.format = format}, destination, &error)) {
			err() << QObject::tr("error: %1").arg(error) << Qt::endl;
			return ExitInternal;
		}

		out() << destination << Qt::flush;
		return ExitSuccess;
	}

} // namespace Lemon::Cli

namespace Lemon::Cli {

	auto CliApplication::runServer(const QStringList &arguments) -> int {
		QCommandLineParser parser;
		parser.setApplicationDescription(
		    QObject::tr("Run the embedded online submission service without the desktop UI."));
		parser.addHelpOption();
		parser.addPositionalArgument(QStringLiteral("contest"), QObject::tr("Contest file or directory"));
		const QCommandLineOption hostOption(QStringLiteral("host"), QObject::tr("Address to listen on"),
		                                    QStringLiteral("address"), QStringLiteral("0.0.0.0"));
		const QCommandLineOption portOption(QStringLiteral("port"),
		                                    QObject::tr("Port to listen on (0 picks one)"),
		                                    QStringLiteral("port"), QStringLiteral("8080"));
		const QCommandLineOption generateOption(QStringLiteral("generate-users"),
		                                        QObject::tr("Generate this many accounts before serving"),
		                                        QStringLiteral("n"), QStringLiteral("0"));
		const QCommandLineOption prefixOption(QStringLiteral("user-prefix"),
		                                      QObject::tr("Username prefix for generated accounts"),
		                                      QStringLiteral("prefix"), QStringLiteral("student"));
		const QCommandLineOption noAutoJudgeOption(QStringLiteral("no-auto-judge"),
		                                           QObject::tr("Do not judge a submission when it arrives"));
		const QCommandLineOption printPasswordsOption(QStringLiteral("print-passwords"),
		                                              QObject::tr("Print the generated passwords on stdout"));
		parser.addOptions(
		    {hostOption, portOption, generateOption, prefixOption, noAutoJudgeOption, printPasswordsOption});

		if (! parser.parse(arguments))
			return usageError(parser.errorText());

		if (parser.isSet(QStringLiteral("help"))) {
			parser.showHelp();
			out().flush();
			return ExitSuccess;
		}

		const auto positional = parser.positionalArguments();
		const QString contestPath = positional.isEmpty() ? QString() : positional.last();

		if (contestPath.isEmpty())
			return usageError(QObject::tr("server needs a contest file or directory"));

		QHostAddress address;

		if (! address.setAddress(parser.value(hostOption)))
			return usageError(QObject::tr("not an address: %1").arg(parser.value(hostOption)));

		bool portOk = false;
		const int port = parser.value(portOption).toInt(&portOk);

		if (! portOk || port < 0 || port > 65535)
			return usageError(QObject::tr("--port needs a number between 0 and 65535"));

		bool generateOk = false;
		const int generate = parser.value(generateOption).toInt(&generateOk);

		if (! generateOk || generate < 0)
			return usageError(QObject::tr("--generate-users needs a number that is zero or more"));

		const auto loaded = readContest(contestPath);

		if (! loaded)
			return ExitContestBroken;

		ServerOptions options;
		options.address = address;
		options.port = quint16(port);
		options.generateUsers = generate;
		options.userPrefix = parser.value(prefixOption);
		options.autoJudge = ! parser.isSet(noAutoJudgeOption);
		options.printPasswords = parser.isSet(printPasswordsOption);
		return runServerCommand(*loaded->contest, loaded->contestDir, options);
	}

	auto CliApplication::runCheck(const QStringList &arguments) -> int {
		QCommandLineParser parser;
		parser.setApplicationDescription(
		    QObject::tr("Check that a contest can be judged on this machine, without judging it."));
		parser.addHelpOption();
		parser.addPositionalArgument(QStringLiteral("contest"), QObject::tr("Contest file or directory"));
		const QCommandLineOption formatOption(QStringLiteral("format"), QObject::tr("text or json"),
		                                      QStringLiteral("format"), QStringLiteral("text"));
		const QCommandLineOption outputOption(
		    QStringLiteral("output"), QObject::tr("Write the report to this file"), QStringLiteral("file"));
		parser.addOptions({formatOption, outputOption});

		if (! parser.parse(arguments))
			return usageError(parser.errorText());

		if (parser.isSet(QStringLiteral("help"))) {
			parser.showHelp();
			out().flush();
			return ExitSuccess;
		}

		const auto positional = parser.positionalArguments();
		const QString contestPath = positional.isEmpty() ? QString() : positional.last();

		if (contestPath.isEmpty())
			return usageError(QObject::tr("check needs a contest file or directory"));

		OutputFormat format;

		if (! parseOutputFormat(parser.value(formatOption), &format))
			return usageError(QObject::tr("unknown --format: %1").arg(parser.value(formatOption)));

		const auto loaded = readContest(contestPath);

		if (! loaded)
			return ExitContestBroken;

		const auto findings = checkContest(*loaded->contest, loaded->contestDir, commandSettings());
		const bool ok = std::none_of(findings.cbegin(), findings.cend(),
		                             [](const CheckFinding &finding) { return ! finding.ok; });

		if (format == OutputFormat::Json)
			return emitReport(renderCheckJson(findings), parser.value(outputOption),
			                  ok ? ExitSuccess : ExitNotAccepted);

		QStringList lines;

		for (const auto &finding : findings)
			lines << QStringLiteral("%1 %2: %3")
			             .arg(finding.ok ? QStringLiteral("ok  ") : QStringLiteral("FAIL"), finding.subject,
			                  finding.detail);

		lines << (ok ? QObject::tr("the contest looks judgeable here")
		             : QObject::tr("the contest cannot be judged on this machine as it stands"));
		return emitReport(lines.join(QLatin1Char('\n')) + QLatin1Char('\n'), parser.value(outputOption),
		                  ok ? ExitSuccess : ExitNotAccepted);
	}

	auto CliApplication::runSelftest(const QStringList &arguments) -> int {
		QCommandLineParser parser;
		parser.setApplicationDescription(
		    QObject::tr("Judge a source file of your own against the data of one task."));
		parser.addHelpOption();
		parser.addPositionalArgument(QStringLiteral("contest"), QObject::tr("Contest file or directory"));
		parser.addPositionalArgument(QStringLiteral("source"), QObject::tr("Source file to judge"));
		const QCommandLineOption taskOption(QStringLiteral("task"), QObject::tr("Task index, 0 based"),
		                                    QStringLiteral("index"), QStringLiteral("0"));
		const QCommandLineOption formatOption(QStringLiteral("format"), QObject::tr("text or json"),
		                                      QStringLiteral("format"), QStringLiteral("text"));
		const QCommandLineOption outputOption(
		    QStringLiteral("output"), QObject::tr("Write the report to this file"), QStringLiteral("file"));
		const QCommandLineOption colorOption(QStringLiteral("color"), QObject::tr("auto, always or never"),
		                                     QStringLiteral("mode"), QStringLiteral("never"));
		parser.addOptions({taskOption, formatOption, outputOption, colorOption});

		if (! parser.parse(arguments))
			return usageError(parser.errorText());

		if (parser.isSet(QStringLiteral("help"))) {
			parser.showHelp();
			out().flush();
			return ExitSuccess;
		}

		const auto positional = parser.positionalArguments();

		if (positional.size() < 2)
			return usageError(QObject::tr("selftest needs a contest and a source file"));

		const QString contestPath = positional.at(positional.size() - 2);

		bool taskOk = false;
		const int taskIndex = parser.value(taskOption).toInt(&taskOk);

		if (! taskOk || taskIndex < 0)
			return usageError(QObject::tr("--task needs a task index"));

		OutputFormat format;

		if (! parseOutputFormat(parser.value(formatOption), &format))
			return usageError(QObject::tr("unknown --format: %1").arg(parser.value(formatOption)));

		const auto loaded = readContest(contestPath);

		if (! loaded)
			return ExitContestBroken;

		if (taskIndex >= loaded->contest->getTaskList().size())
			return usageError(QObject::tr("no such task index: %1").arg(taskIndex));

		QString judgeError;

		if (! checkCanJudge(commandSettings(), &judgeError)) {
			err() << QObject::tr("error: %1").arg(judgeError) << Qt::endl;
			return ExitInternal;
		}

		QString selftestError;

		if (! prepareSelftest(*loaded->contest, loaded->contestDir, taskIndex, positional.last(),
		                      &selftestError)) {
			err() << QObject::tr("error: %1").arg(selftestError) << Qt::endl;
			return ExitInternal;
		}

		JudgeOptions options;
		options.contestantFilter = {QString::fromLatin1(kSelftestContestant)};
		options.taskFilter = {taskIndex};
		const int judgeCode = judgeContest(*loaded->contest, options, commandSettings());

		if (judgeCode != ExitSuccess && judgeCode != ExitInterrupted)
			return judgeCode;

		const auto result = makeResult(*loaded, options.contestantFilter, options.taskFilter);
		const auto report = format == OutputFormat::Json
		                        ? renderJson(result)
		                        : renderText(result, shouldUseColor(parser.value(colorOption)));
		const int reportCode = emitReport(report, parser.value(outputOption), ExitSuccess);

		if (reportCode != ExitSuccess)
			return reportCode;

		return result.allAccepted ? ExitSuccess : ExitNotAccepted;
	}

} // namespace Lemon::Cli
