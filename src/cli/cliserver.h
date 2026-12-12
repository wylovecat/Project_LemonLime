/*
 * SPDX-FileCopyrightText: 2026 Project LemonLime
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 */

#pragma once
//

#include <QHostAddress>
#include <QString>

class Contest;

// The embedded online submission service, started from the command line.
//
// A classroom needs two things from it that the desktop dialog provides today:
// it must keep serving while nobody is logged in, and it must be startable from
// a script (systemd unit, a cron-less machine, a CI job).  `lemon-cli server`
// is that script-facing form; the dialog and the command line share the same
// SubmissionServer and UserStore classes.
namespace Lemon::Cli {

	struct ServerOptions {
		QHostAddress address = QHostAddress(QHostAddress::AnyIPv4);
		quint16 port = 8080;
		// Generate this many accounts before serving; 0 keeps the existing ones.
		int generateUsers = 0;
		QString userPrefix = QStringLiteral("student");
		bool autoJudge = true;
		// Print the generated passwords on stdout (they are also written to
		// online_users_passwords.csv, as the dialog does).
		bool printPasswords = false;
	};

	// Starts the service and blocks until the event loop is quit (SIGINT/SIGTERM).
	// Returns one of the ExitCode values.
	auto runServerCommand(Contest &contest, const QString &contestDir, const ServerOptions &options) -> int;

} // namespace Lemon::Cli