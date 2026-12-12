/*
 * SPDX-FileCopyrightText: 2011-2018 Project Lemon, Zhipeng Jia
 * SPDX-FileCopyrightText: 2018-2019 Project LemonPlus, Dust1404
 * SPDX-FileCopyrightText: 2019-2022 Project LemonLime
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 */

#include "lemon.h"
#include "spdlog/sinks/stdout_color_sinks.h"
//
#include "base/LemonBase.hpp"
#include "base/LemonBaseApplication.hpp"
#include "base/LemonLog.hpp"
#include "base/LemonPortable.hpp"
#include "spdlog/sinks/daily_file_sink.h"
//
#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QPixmap>
#include <QProcess>
#include <QSplashScreen>
#include <chrono>
#include <cstdio>

#define LEMON_MODULE_NAME "Main"

namespace {
	// `lemon --cli <command> ...` is the console front end: run the lemon-cli
	// binary that sits next to this one and hand over its output and exit code.
	//
	// It is a separate process on purpose.  This binary is a GUI application - on
	// Windows it is built for the Windows subsystem - so its stdout is not
	// connected to the terminal that started it, and it owns the single-instance
	// lock a command line run must not take; neither problem exists for
	// lemon-cli.
	//
	// Returns -1 when the command line does not ask for the console front end, so
	// main() can go on starting the window.
	auto runCli(const QStringList &arguments) -> int {
		const int marker = int(arguments.indexOf(QStringLiteral("--cli")));

		if (marker < 1)
			return -1;

		// The application object does not exist yet, but the portable helper knows
		// where the executable lives on every platform.
		QString executable = QDir(Lemon::Portable::appDir()).filePath(QStringLiteral("lemon-cli"));
#ifdef Q_OS_WIN
		executable += QStringLiteral(".exe");
#endif

		if (! QFileInfo::exists(executable)) {
			// Nothing has been created yet at this point, so reporting the missing
			// binary does not leave an instance lock behind.
			fprintf(stderr,
			        "lemon --cli: %s was not found next to the application; run lemon-cli directly.\n",
			        qPrintable(QDir::toNativeSeparators(executable)));
			return 127;
		}

		QProcess process;
		process.setProcessChannelMode(QProcess::ForwardedChannels);
		process.start(executable, QStringList(arguments.cbegin() + marker, arguments.cend()));

		if (! process.waitForStarted()) {
			fprintf(stderr, "lemon --cli: cannot start %s: %s\n", qPrintable(executable),
			        qPrintable(process.errorString()));
			return 127;
		}

		// The console front end blocks for as long as the command runs (a judging
		// round, a server), so wait without a timeout.
		process.waitForFinished(-1);
		return process.exitStatus() == QProcess::NormalExit ? process.exitCode() : 127;
	}
} // namespace

void initLogger() {
	auto console_sink = std::make_shared<spdlog::sinks::stdout_color_sink_mt>();
	console_sink->set_level(spdlog::level::warn);
	QDir logDir(Lemon::Portable::logDirectory());
	logDir.mkpath(".");
	// retain last 30 days logs
	auto file_sink = std::make_shared<spdlog::sinks::daily_file_sink_mt>(
	    (logDir.path() + QDir::separator() + "lemonlime-log.txt").toStdString(), 0, 0, false, 30);
	file_sink->set_level(spdlog::level::trace);
	Lemon::base::logger =
	    std::make_shared<spdlog::logger>(spdlog::logger("lemonlime", {console_sink, file_sink}));
	// flush_every() below registers the default logger, so make the application's
	// logger the default one; otherwise the file sink would only be flushed when
	// the process exits normally and a killed process would leave an empty log.
	spdlog::set_default_logger(Lemon::base::logger);
	spdlog::flush_every(std::chrono::seconds(5));
}

int main(int argc, char *argv[]) {

	QCoreApplication::setApplicationName("Lemonlime");

	// The console front end is dispatched before the application object and the
	// single-instance lock exist, so "lemon --cli judge ..." works while a window
	// is open.
	{
		QStringList arguments;

		for (int i = 0; i < argc; ++i)
			arguments << QString::fromLocal8Bit(argv[i]);

		const int cliCode = runCli(arguments);

		if (cliCode >= 0)
			return cliCode;
	}

	// The logger has to exist before the application object is constructed:
	// Lemon::LemonApplicationInterface's constructor already logs. The portable
	// layout is decided here as well, because it selects the log directory.
	initLogger();

	Lemon::LemonBaseApplication app(argc, argv);

	// QSettings fixes its format and path when the first QSettings object is
	// created (inside app.Initialize() below), so portable mode has to be
	// configured before that.
	Lemon::Portable::Initialize();

	LOG("portable mode:", Lemon::Portable::isEnabled() ? "enabled" : "disabled");
	LOG("log directory:", Lemon::Portable::logDirectory());

	const auto bundledTools = Lemon::Portable::bundledToolDirectories();

	if (! bundledTools.isEmpty())
		LOG("bundled toolchain:", bundledTools.join(';'));

	app.Initialize();

	if (app.sendMessage("")) {
		app.activeWindow();
		return 0;
	}

#ifdef Q_OS_LINUX
	// fonts.setFamily("Noto Sans CJK SC");
#endif
#ifdef Q_OS_WIN32
	QFont fonts;
	fonts.setFamily("Microsoft YaHei");
	fonts.setHintingPreference(QFont::PreferNoHinting);
	SingleApplication::setFont(fonts);
#endif
#ifdef Q_OS_MAC
	// fonts.setFamily("PingFangSC-Regular");
#endif
	Q_INIT_RESOURCE(resource);
	QPixmap pixmap(":/logo/splash2.png");
	QSplashScreen screen(pixmap.scaled(450, 191, Qt::KeepAspectRatio, Qt::SmoothTransformation));
	LemonLime w;
	qint64 startTime = QDateTime::currentMSecsSinceEpoch();
	int splashTime = w.getSplashTime();

	if (splashTime > 0) {
		screen.show();

		do {
			SingleApplication::processEvents();
		} while (QDateTime::currentMSecsSinceEpoch() - startTime <= splashTime);

		screen.finish(&w);
	}

	w.activateWindow();
	w.show();
	w.welcome();
	return app.exec();
}
