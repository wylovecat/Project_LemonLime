/*
 * SPDX-FileCopyrightText: 2026 Project LemonLime
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 */

#include "clicontest.h"
//
#include "base/LemonLog.hpp"
#include "base/settings.h"
#include "core/contest.h"
//
#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QSaveFile>

#define LEMON_MODULE_NAME "CliContest"

namespace Lemon::Cli {

	namespace {
		// The pre-JSON contest format: a magic number, a checksum, the length and the
		// qCompress()ed QDataStream.  LemonLime still reads it so that an old contest
		// can be opened and converted by saving it again.
		auto isLegacyStream(const QByteArray &head) -> bool {
			return ! head.isEmpty() && ! head.startsWith('{') && ! head.startsWith('[');
		}
	} // namespace

	auto parseContestJson(const QByteArray &data, QJsonObject *object, QString *error) -> bool {
		QJsonParseError parseError;
		const auto document = QJsonDocument::fromJson(data, &parseError);

		if (parseError.error != QJsonParseError::NoError) {
			if (error)
				*error = QObject::tr("Broken contest file: %1 (at byte %2)")
				             .arg(parseError.errorString())
				             .arg(parseError.offset);
			return false;
		}

		if (! document.isObject()) {
			if (error)
				*error = QObject::tr("Broken contest file: the top level value is not an object");
			return false;
		}

		if (object)
			*object = document.object();
		return true;
	}

	auto resolveContestFile(const QString &path, QString *error) -> QString {
		const QFileInfo info(path);

		if (info.isFile())
			return info.absoluteFilePath();

		if (! info.exists()) {
			if (error)
				*error = QObject::tr("No such contest: %1").arg(path);
			return {};
		}

		if (! info.isDir()) {
			if (error)
				*error = QObject::tr("Not a contest file: %1").arg(path);
			return {};
		}

		// A contest directory is recognised by its .cdf.  Picking one out of several
		// would be a guess, and guessing wrong judges the wrong contest.
		const QDir dir(info.absoluteFilePath());
		const auto candidates = dir.entryList({"*.cdf"}, QDir::Files, QDir::Name);

		if (candidates.isEmpty()) {
			if (error)
				*error = QObject::tr("No .cdf contest file in %1").arg(dir.absolutePath());
			return {};
		}

		if (candidates.size() > 1) {
			if (error)
				*error = QObject::tr("%1 holds %2 contest files (%3); name the one to use")
				             .arg(dir.absolutePath())
				             .arg(candidates.size())
				             .arg(candidates.join(", "));
			return {};
		}

		return dir.absoluteFilePath(candidates.first());
	}

	auto loadContest(const QString &path, Settings *settings, QString *error) -> LoadedContest {
		const auto filePath = resolveContestFile(path, error);

		if (filePath.isEmpty())
			return {};

		QFile file(filePath);

		if (! file.open(QFile::ReadOnly)) {
			if (error)
				*error =
				    QObject::tr("Cannot open %1: %2").arg(QFileInfo(filePath).fileName(), file.errorString());
			return {};
		}

		const auto head = file.peek(1);
		auto contest = std::make_unique<Contest>();
		contest->setSettings(settings);

		if (! isLegacyStream(head)) {
			QJsonObject object;

			if (! parseContestJson(file.readAll(), &object, error))
				return {};

			if (contest->readFromJson(object) == -1) {
				if (error)
					*error = QObject::tr("Broken contest file: %1").arg(QFileInfo(filePath).fileName());
				return {};
			}
		} else {
			QDataStream in(&file);
			unsigned checkNumber = 0;
			in >> checkNumber;

			if (checkNumber != unsigned(MagicNumber)) {
				if (error)
					*error = QObject::tr("Broken contest file: %1 is neither JSON nor a LemonLime contest")
					             .arg(QFileInfo(filePath).fileName());
				return {};
			}

			quint16 checksum = 0;
			int length = 0;
			in >> checksum >> length;

			if (length < 0) {
				if (error)
					*error = QObject::tr("Broken contest file: %1 has an invalid length")
					             .arg(QFileInfo(filePath).fileName());
				return {};
			}

			QByteArray raw(length, Qt::Uninitialized);
			in.readRawData(raw.data(), length);

			if (qChecksum(QByteArrayView(raw)) != checksum) {
				if (error)
					*error = QObject::tr("Broken contest file: %1 fails its checksum")
					             .arg(QFileInfo(filePath).fileName());
				return {};
			}

			const auto data = qUncompress(raw);
			QDataStream stream(data);
			contest->readFromStream(stream);
		}

		const auto contestDir = QFileInfo(filePath).absolutePath();
		QDir::setCurrent(contestDir);
		LOG("Contest", contest->getContestTitle(), "loaded from", filePath);
		return {.contest = std::move(contest), .filePath = filePath, .contestDir = contestDir};
	}

	auto saveContest(const Contest *contest, const QString &filePath, QString *error) -> bool {
		QJsonObject object;
		const_cast<Contest *>(contest)->writeToJson(object);

		// A save must never truncate a contest into an unreadable one when the disk
		// fills up halfway: QSaveFile writes beside it and renames on success.
		QSaveFile file(filePath);

		if (! file.open(QFile::WriteOnly)) {
			if (error)
				*error = QObject::tr("Cannot write %1: %2").arg(filePath, file.errorString());
			return false;
		}

		file.write(QJsonDocument(object).toJson(QJsonDocument::Compact));

		if (! file.commit()) {
			if (error)
				*error = QObject::tr("Cannot write %1: %2").arg(filePath, file.errorString());
			return false;
		}

		return true;
	}

} // namespace Lemon::Cli
