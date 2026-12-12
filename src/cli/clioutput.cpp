/*
 * SPDX-FileCopyrightText: 2026 Project LemonLime
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 */

#include "clioutput.h"
//
#include "core/contest.h"
#include "core/contestant.h"
#include "core/task.h"
#include "core/testcase.h"
//
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>
#include <algorithm>

#define LEMON_MODULE_NAME "CliOutput"

namespace Lemon::Cli {

	namespace {
		// ANSI colours, chosen to line up with the GUI's result table: green for an
		// accepted case, red for a wrong one, and so on.
		struct Palette {
			const char *reset = "\x1b[0m";
			const char *bold = "\x1b[1m";
			const char *dim = "\x1b[2m";
			const char *green = "\x1b[32m";
			const char *red = "\x1b[31m";
			const char *yellow = "\x1b[33m";
			const char *blue = "\x1b[34m";
			const char *magenta = "\x1b[35m";
			const char *cyan = "\x1b[36m";
		};

		auto verdictColor(ResultState state, const Palette &palette) -> const char * {
			switch (state) {
				case CorrectAnswer:
					return palette.green;
				case WrongAnswer:
				case PresentationError:
					return palette.red;
				case PartlyCorrect:
					return palette.cyan;
				case TimeLimitExceeded:
				case OutputLimitExceeded:
					return palette.yellow;
				case MemoryLimitExceeded:
					return palette.blue;
				case Skipped:
					return palette.dim;
				default:
					return palette.magenta;
			}
		}

		auto decorate(const QString &text, const char *color, const Palette &palette, bool useColor)
		    -> QString {
			if (! useColor || color == nullptr)
				return text;
			return QString::fromLatin1(color) + text + QString::fromLatin1(palette.reset);
		}

		auto firstMessageLine(const CaseResult &result) -> QString {
			return result.message.trimmed().split(QLatin1Char('\n')).first();
		}

		auto firstLine(const QString &text) -> QString {
			return text.trimmed().split(QLatin1Char('\n')).first();
		}
	} // namespace

	auto verdictName(ResultState state) -> QString {
		switch (state) {
			case CorrectAnswer:
				return QStringLiteral("Correct Answer");
			case WrongAnswer:
				return QStringLiteral("Wrong Answer");
			case PartlyCorrect:
				return QStringLiteral("Partly Correct");
			case TimeLimitExceeded:
				return QStringLiteral("Time Limit Exceeded");
			case MemoryLimitExceeded:
				return QStringLiteral("Memory Limit Exceeded");
			case CannotStartProgram:
				return QStringLiteral("Cannot Start Program");
			case FileError:
				return QStringLiteral("File Error");
			case RunTimeError:
				return QStringLiteral("Run Time Error");
			case InvalidSpecialJudge:
				return QStringLiteral("Invalid Special Judge");
			case SpecialJudgeTimeLimitExceeded:
				return QStringLiteral("Special Judge Time Limit Exceeded");
			case SpecialJudgeRunTimeError:
				return QStringLiteral("Special Judge Run Time Error");
			case Skipped:
				return QStringLiteral("Skipped");
			case InteractorError:
				return QStringLiteral("Interactor Error");
			case PresentationError:
				return QStringLiteral("Presentation Error");
			case OutputLimitExceeded:
				return QStringLiteral("Output Limit Exceeded");
			case CompileFailed:
				return QStringLiteral("Compile Failed");
			case LastResultState:
				break;
		}
		return QStringLiteral("Unknown");
	}

	auto compileStateName(CompileState state) -> QString {
		switch (state) {
			case CompileSuccessfully:
				return QStringLiteral("Compiled Successfully");
			case NoValidSourceFile:
				return QStringLiteral("No Valid Source File");
			case CompileError:
				return QStringLiteral("Compile Error");
			case CompileTimeLimitExceeded:
				return QStringLiteral("Compile Time Limit Exceeded");
			case InvalidCompiler:
				return QStringLiteral("Invalid Compiler");
			case NoValidGraderFile:
				return QStringLiteral("No Valid Grader File");
		}
		return QStringLiteral("Unknown");
	}

	auto collectResult(Contest &contest, const QStringList &contestantFilter, const QVector<int> &taskFilter)
	    -> ContestResult {
		ContestResult result;
		result.contestTitle = contest.getContestTitle();

		const auto &taskList = contest.getTaskList();
		QVector<int> taskIndices;

		if (taskFilter.isEmpty()) {
			for (int i = 0; i < taskList.size(); i++)
				taskIndices.append(i);
		} else {
			for (const int index : taskFilter)
				if (index >= 0 && index < taskList.size() && ! taskIndices.contains(index))
					taskIndices.append(index);
		}

		for (const auto *task : taskList) {
			result.taskTitles.append(task->getProblemTitle());
			result.taskFullScores.append(task->getTotalScore());
		}

		for (const auto *contestant : contest.getContestantList()) {
			if (! contestantFilter.isEmpty() && ! contestantFilter.contains(contestant->getContestantName()))
				continue;

			ContestantResult entry;
			entry.name = contestant->getContestantName();

			for (const int taskIndex : taskIndices) {
				const auto *task = taskList.at(taskIndex);
				TaskResult taskResult;
				taskResult.index = taskIndex;
				taskResult.title = task->getProblemTitle();
				taskResult.fullScore = task->getTotalScore();
				taskResult.judged = contestant->getCheckJudged(taskIndex);
				taskResult.compileState = contestant->getCompileState(taskIndex);
				taskResult.compileMessage = contestant->getCompileMessage(taskIndex);
				taskResult.sourceFile = contestant->getSourceFile(taskIndex);

				if (taskResult.judged) {
					const auto &results = contestant->getResult(taskIndex);
					const auto &scores = contestant->getScore(taskIndex);
					const auto &times = contestant->getTimeUsed(taskIndex);
					const auto &memory = contestant->getMemoryUsed(taskIndex);
					const auto &messages = contestant->getMessage(taskIndex);
					const auto &inputs = contestant->getInputFiles(taskIndex);
					const int subtaskCount = std::max({results.size(), scores.size(), times.size(),
					                                   memory.size(), messages.size(), inputs.size()});

					for (int subtask = 0; subtask < subtaskCount; subtask++) {
						const int caseCount =
						    std::max({results.value(subtask).size(), scores.value(subtask).size(),
						              times.value(subtask).size(), memory.value(subtask).size(),
						              messages.value(subtask).size(), inputs.value(subtask).size()});
						QList<CaseResult> cases;

						for (int index = 0; index < caseCount; index++) {
							CaseResult one;
							if (index < results.at(subtask).size())
								one.state = results.at(subtask).at(index);
							one.score = scores.at(subtask).value(index, 0);
							one.timeUsed = times.at(subtask).value(index, -1);
							one.memoryUsed = memory.at(subtask).value(index, -1);
							if (index < messages.at(subtask).size())
								one.message = messages.at(subtask).at(index);
							one.inputFile = inputs.at(subtask).value(index);
							taskResult.score += one.score;
							cases.append(one);
						}

						taskResult.cases.append(cases);
					}
				}

				taskResult.accepted = taskResult.judged && taskResult.compileState == CompileSuccessfully;

				for (const auto &subtask : taskResult.cases)
					for (const auto &one : subtask)
						if (one.state != CorrectAnswer)
							taskResult.accepted = false;

				if (! taskResult.accepted)
					result.allAccepted = false;

				entry.totalScore += taskResult.score;
				entry.tasks.append(taskResult);
			}

			result.contestants.append(entry);
		}

		return result;
	}

	auto renderText(const ContestResult &result, bool useColor) -> QString {
		const Palette palette;
		QStringList lines;

		lines << QStringLiteral("%1  (%2)").arg(result.contestTitle, result.contestFile);
		lines << QString();
		int accepted = 0;
		int judged = 0;

		for (const auto &contestant : result.contestants) {
			lines << QStringLiteral("%1  total %2")
			             .arg(decorate(contestant.name, palette.bold, palette, useColor),
			                  QString::number(contestant.totalScore));

			for (const auto &task : contestant.tasks) {
				judged++;
				if (task.accepted)
					accepted++;

				QString status;

				if (! task.judged)
					status = QStringLiteral("not judged");
				else if (task.compileState != CompileSuccessfully)
					status = compileStateName(task.compileState);
				else
					status = QStringLiteral("%1 / %2").arg(task.score).arg(task.fullScore);

				lines << QStringLiteral("  #%1 %2  %3").arg(task.index).arg(task.title, status);

				if (task.judged && task.compileState != CompileSuccessfully) {
					if (! task.sourceFile.isEmpty())
						lines << QStringLiteral("    source: %1").arg(task.sourceFile);
					if (! task.compileMessage.isEmpty())
						lines << QStringLiteral("    %1").arg(firstLine(task.compileMessage));
				}

				int caseNumber = 0;

				for (const auto &subtask : task.cases) {
					for (const auto &one : subtask) {
						caseNumber++;
						// The verdict column is padded to the longest name so the
						// numbers behind it stay in one column.
						auto row = QStringLiteral("    case %1  %2  %3/%4  %5ms  %6KiB")
						               .arg(caseNumber, 3)
						               .arg(verdictName(one.state).leftJustified(26),
						                    QString::number(one.score), QString::number(task.fullScore))
						               .arg(one.timeUsed)
						               .arg(one.memoryUsed);
						const auto message = firstMessageLine(one);

						if (! message.isEmpty())
							row += QStringLiteral("  %1").arg(message);

						const auto *color = verdictColor(one.state, palette);
						lines << decorate(row, color, palette, useColor);
					}
				}
			}

			lines << QString();
		}

		lines << QStringLiteral("Summary: %1 contestant(s), %2 task column(s), %3 judged, %4 all accepted")
		             .arg(result.contestants.size())
		             .arg(result.taskFullScores.size())
		             .arg(judged)
		             .arg(accepted);
		lines << QStringLiteral("Verdict: %1")
		             .arg(result.allAccepted ? QStringLiteral("all accepted")
		                                     : QStringLiteral("not all accepted"));

		return lines.join(QLatin1Char('\n')) + QLatin1Char('\n');
	}

	auto renderJson(const ContestResult &result) -> QString {
		QJsonObject root;
		root.insert("contest", result.contestTitle);
		root.insert("contestFile", result.contestFile);

		QJsonArray tasks;
		for (int i = 0; i < result.taskTitles.size(); i++) {
			QJsonObject task;
			task.insert("index", i);
			task.insert("title", result.taskTitles.at(i));
			task.insert("fullScore", result.taskFullScores.value(i));
			tasks.append(task);
		}
		root.insert("tasks", tasks);

		QJsonArray contestants;

		for (const auto &contestant : result.contestants) {
			QJsonObject entry;
			entry.insert("name", contestant.name);
			entry.insert("totalScore", contestant.totalScore);
			QJsonArray taskArray;

			for (const auto &task : contestant.tasks) {
				QJsonObject one;
				one.insert("index", task.index);
				one.insert("title", task.title);
				one.insert("judged", task.judged);
				one.insert("accepted", task.accepted);
				one.insert("compiled", task.compileState == CompileSuccessfully);
				one.insert("compileState", int(task.compileState));
				one.insert("compileStateName", compileStateName(task.compileState));
				one.insert("compileMessage", task.compileMessage);
				one.insert("sourceFile", task.sourceFile);
				one.insert("score", task.score);
				one.insert("fullScore", task.fullScore);

				QJsonArray caseArray;
				int caseNumber = 0;

				for (const auto &subtask : task.cases) {
					for (const auto &item : subtask) {
						caseNumber++;
						QJsonObject caseObject;
						caseObject.insert("index", caseNumber);
						caseObject.insert("inputFile", item.inputFile);

						caseObject.insert("result", int(item.state));
						caseObject.insert("resultName", verdictName(item.state));
						caseObject.insert("score", item.score);
						caseObject.insert("timeUsed", item.timeUsed);
						caseObject.insert("memoryUsed", item.memoryUsed);
						caseObject.insert("message", item.message);
						caseArray.append(caseObject);
					}
				}

				one.insert("cases", caseArray);
				taskArray.append(one);
			}

			entry.insert("tasks", taskArray);
			contestants.append(entry);
		}

		root.insert("contestants", contestants);
		root.insert("allAccepted", result.allAccepted);
		return QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Indented));
	}

} // namespace Lemon::Cli