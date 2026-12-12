/*
 * SPDX-FileCopyrightText: 2026 Project LemonLime
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 */

#include "cliexport.h"
//
#include "base/LemonLog.hpp"
#include "component/exportutil/exportutil.h"
#include "core/contest.h"
#include "core/contestant.h"
#include "core/task.h"
//
#include <QFile>
#include <QSaveFile>
#include <QTextStream>
//
#include <algorithm>
#include <vector>

#define LEMON_MODULE_NAME "CliExport"

namespace Lemon::Cli {

	namespace {
		struct Ranked {
			Contestant *contestant;
			int totalScore;
			int rank;
		};

		// The ranking the GUI uses for HTML, CSV and XLS: highest total score first,
		// ties broken by name, equal scores sharing a rank, and a contestant who was
		// never judged (-1) ranked behind everyone else.
		auto rankContestants(const QList<Contestant *> &contestants) -> std::vector<Ranked> {
			std::vector<Ranked> entries;
			entries.reserve(contestants.size());

			for (auto *contestant : contestants)
				entries.push_back({contestant, contestant->getTotalScore(), 0});

			std::ranges::sort(entries, [](const Ranked &left, const Ranked &right) {
				if (left.totalScore != right.totalScore)
					return left.totalScore > right.totalScore;
				return left.contestant->getContestantName() < right.contestant->getContestantName();
			});

			for (size_t i = 0; i < entries.size(); i++)
				entries[i].rank = i > 0 && entries[i].totalScore == entries[i - 1].totalScore
				                      ? entries[i - 1].rank
				                      : int(i) + 1;
			return entries;
		}

		auto writeCsv(QTextStream &out, Contest &contest) -> void {
			const auto taskList = contest.getTaskList();
			out << "\"" << QObject::tr("Rank") << "\"" << "," << "\"" << QObject::tr("Name") << "\"" << ",";

			for (auto *task : taskList)
				out << "\"" << task->getProblemTitle() << "\"" << ",";

			out << "\"" << QObject::tr("Total Score") << "\"" << Qt::endl;

			for (const auto &entry : rankContestants(contest.getContestantList())) {
				out << "\"" << entry.rank << "\"" << ",";
				out << "\"" << entry.contestant->getContestantName() << "\"" << ",";

				for (int i = 0; i < taskList.size(); i++) {
					const int score = entry.contestant->getTaskScore(i);
					out << "\"" << (score != -1 ? QString::number(score) : QObject::tr("Invalid")) << "\""
					    << ",";
				}

				out << "\""
				    << (entry.totalScore != -1 ? QString::number(entry.totalScore) : QObject::tr("Invalid"))
				    << "\"" << Qt::endl;
			}
		}
	} // namespace

	auto defaultExtension(ExportFormat format) -> QString {
		switch (format) {
			case ExportFormat::Html:
			case ExportFormat::HtmlSmall:
				return QStringLiteral("html");
			case ExportFormat::Csv:
				return QStringLiteral("csv");
		}
		return QStringLiteral("txt");
	}

	auto exportResult(Contest &contest, const ExportOptions &options, const QString &filePath, QString *error)
	    -> bool {
		QSaveFile file(filePath);

		if (! file.open(QFile::WriteOnly)) {
			if (error)
				*error = QObject::tr("Cannot write %1: %2").arg(filePath, file.errorString());
			return false;
		}

		{
			QTextStream out(&file);

			switch (options.format) {
				case ExportFormat::Html:
					ExportUtil::writeHtml(out, &contest);
					break;
				case ExportFormat::HtmlSmall:
					ExportUtil::writeSmallerHtml(out, &contest);
					break;
				case ExportFormat::Csv:
					writeCsv(out, contest);
					break;
			}
		}

		if (! file.commit()) {
			if (error)
				*error = QObject::tr("Cannot write %1: %2").arg(filePath, file.errorString());
			return false;
		}

		LOG("Scoreboard written to", filePath);
		return true;
	}

} // namespace Lemon::Cli
