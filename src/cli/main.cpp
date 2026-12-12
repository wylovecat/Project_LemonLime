/*
 * SPDX-FileCopyrightText: 2026 Project LemonLime
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 */

#include "cliapplication.h"
//
#include "base/LemonLog.hpp"
#include "base/LemonPortable.hpp"
//
#include "spdlog/sinks/stdout_color_sinks.h"
//
#include <QCoreApplication>
#include <QDir>
//
#include <memory>

#define LEMON_MODULE_NAME "Main"

namespace {
	// Mirrors the logger the desktop application installs, minus the daily file:
	// a command line run must not compete with a running GUI for the log file, and
	// its output belongs on the terminal it was started from.
	void initCliLogger(const QStringList &arguments) {
		// Quiet by default: stdout carries the report, stderr only what went
		// wrong.  --verbose turns on the judging log the desktop application
		// writes to its log file.
		auto console_sink = std::make_shared<spdlog::sinks::stderr_color_sink_mt>();
		console_sink->set_level(arguments.contains(QStringLiteral("--verbose")) ? spdlog::level::debug
		                                                                        : spdlog::level::warn);
		Lemon::base::logger = std::make_shared<spdlog::logger>(spdlog::logger("lemonlime", {console_sink}));
		spdlog::set_default_logger(Lemon::base::logger);
	}
} // namespace

int main(int argc, char *argv[]) {
	// The application name decides where QSettings looks for lemon.ini.  It has to
	// match the desktop application, so both front ends read the same compilers and
	// limits.
	QCoreApplication::setApplicationName("Lemonlime");
	QCoreApplication app(argc, argv);
	const auto arguments = app.arguments();
	initCliLogger(arguments);

	// The portable layout has to be known before the first QSettings object exists.
	Lemon::Portable::Initialize();
	QDir().mkpath(Lemon::Portable::logDirectory());
	LOG("portable mode:", Lemon::Portable::isEnabled() ? "enabled" : "disabled");

	Lemon::Cli::CliApplication cli;
	const int code = cli.run(arguments);
	std::cout.flush();
	return code;
}
