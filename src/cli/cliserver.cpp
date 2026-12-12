/*
 * SPDX-FileCopyrightText: 2026 Project LemonLime
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 */

#include "cliserver.h"
//
#include "clijudge.h"
#include "core/contest.h"
//
#include "base/LemonLog.hpp"
//
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QTextStream>
//
#include <csignal>
#include <functional>

#ifdef Q_OS_UNIX
#include <QSocketNotifier>
#include <sys/socket.h>
#include <unistd.h>
#endif

#define LEMON_MODULE_NAME "CliServer"

#ifdef LEMON_ONLINE_SERVER

#include "server/SubmissionServer.h"
#include "server/UserStore.h"
//
#include <QHostAddress>

namespace Lemon::Cli {

	namespace {
		std::function<void()> serverStop;

#ifdef Q_OS_UNIX
		int serverFds[2] = {-1, -1};

		void serverSignalHandler(int) {
			const char byte = 1;
			[[maybe_unused]] const auto written = ::write(serverFds[0], &byte, 1);
		}
#endif

		auto console() -> QTextStream & {
			static QTextStream stream(stdout);
			return stream;
		}

		auto diagnostics() -> QTextStream & {
			static QTextStream stream(stderr);
			return stream;
		}

		// Same layout the dialog writes: the only place plaintext passwords are
		// persisted, so a teacher can hand them out after the accounts were made.
		auto writePlaintextCsv(UserStore *store, const QString &contestDir) -> bool {
			const auto path = QDir(contestDir).filePath(QStringLiteral("online_users_passwords.csv"));
			QFile file(path);

			if (! file.open(QFile::WriteOnly | QFile::Text))
				return false;

			QTextStream out(&file);
			out.setEncoding(QStringConverter::Utf8);
			out << "username,display_name,password\n";

			for (const auto &name : store->allUsernames())
				out << name << "," << store->displayNameOf(name) << "," << store->plaintextOf(name) << "\n";

			return true;
		}

		void installServerSignals() {
#ifdef Q_OS_UNIX

			if (::socketpair(AF_UNIX, SOCK_STREAM, 0, serverFds) != 0)
				return;

			::signal(SIGINT, serverSignalHandler);
			::signal(SIGTERM, serverSignalHandler);
			auto *notifier = new QSocketNotifier(serverFds[1], QSocketNotifier::Read);
			QObject::connect(notifier, &QSocketNotifier::activated, notifier,
			                 [notifier](QSocketDescriptor, QSocketNotifier::Type) {
				                 char byte = 0;
				                 [[maybe_unused]] const auto read = ::read(serverFds[1], &byte, 1);

				                 if (serverStop)
					                 serverStop();
				                 notifier->setEnabled(false);
			                 });
#else
			::signal(SIGINT, [](int) {
				if (serverStop)
					serverStop();
			});
#endif
		}
	} // namespace

	auto runServerCommand(Contest &contest, const QString &contestDir, const ServerOptions &options) -> int {
		SubmissionServer server;
		server.bindContest(&contest, contestDir);
		server.setAutoJudge(options.autoJudge);

		auto *store = server.userStore();

		if (store == nullptr) {
			diagnostics() << QObject::tr("error: the user store could not be opened") << Qt::endl;
			return ExitInternal;
		}

		if (options.generateUsers > 0) {
			const auto batch = store->generateBatch(options.generateUsers, options.userPrefix, 8);

			if (! store->saveToContestDir(contestDir)) {
				diagnostics() << QObject::tr("error: cannot save online_users.json in %1").arg(contestDir)
				              << Qt::endl;
				return ExitInternal;
			}

			if (! writePlaintextCsv(store, contestDir))
				diagnostics() << QObject::tr("warning: the plaintext password list could not be written")
				              << Qt::endl;

			console() << QObject::tr("Generated %1 account(s): ").arg(batch.size())
			          << QDir(contestDir).filePath(QStringLiteral("online_users_passwords.csv")) << Qt::endl;

			if (options.printPasswords) {
				for (const auto &user : batch)
					console() << user.username << " " << user.plaintextPassword << Qt::endl;
			}
		}

		QString error;

		if (! server.start(options.address, options.port, &error)) {
			diagnostics() << QObject::tr("error: cannot listen on %1:%2: %3")
			                     .arg(options.address.toString())
			                     .arg(options.port)
			                     .arg(error)
			              << Qt::endl;
			return ExitUnavailable;
		}

		QEventLoop loop;
		bool stopping = false;

		serverStop = [&loop, &server, &stopping] {
			if (stopping)
				return;

			stopping = true;
			server.stop();
			loop.quit();
		};

		installServerSignals();

		QObject::connect(&server, &SubmissionServer::submissionReceived, &server,
		                 [](const QString &username, const QString &task, int bytes) {
			                 console() << QObject::tr("submission %1 %2 %3 bytes")
			                                  .arg(username, task, QString::number(bytes))
			                           << Qt::endl;
		                 });

		console() << QObject::tr("Online submission service listening on http://%1:%2 (%3)")
		                 .arg(server.address().toString())
		                 .arg(server.port())
		                 .arg(contest.getContestTitle())
		          << Qt::endl;
		console() << QObject::tr("Press Ctrl-C to stop.") << Qt::endl;
		console().flush();

		loop.exec();

		serverStop = nullptr;
		console() << QObject::tr("Stopped.") << Qt::endl;
		return ExitSuccess;
	}

} // namespace Lemon::Cli

#else // LEMON_ONLINE_SERVER

namespace Lemon::Cli {
	auto runServerCommand(Contest &, const QString &, const ServerOptions &) -> int { return ExitNotBuilt; }
} // namespace Lemon::Cli

#endif // LEMON_ONLINE_SERVER
