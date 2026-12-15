/*
 * SPDX-FileCopyrightText: 2019-2020  Qv2ray Development Group
 *                         2020-2022  Project LemonLime
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 */

#pragma once
//
#include <QString>
#include <QTranslator>
#include <memory>
#include <optional>

namespace Lemon::common {
	class LemonTranslator {
	  public:
		explicit LemonTranslator();

	  public:
		/**
		 * @brief get the available languages.
		 * @return (if available) languages (zh_CN, en_US, ...)
		 */
		const inline QStringList GetAvailableLanguages() const { return languages; }
		/**
		 * @brief reload the translation from file
		 * @param code eg: zh_CN, ...
		 */
		bool InstallTranslation(const QString &);

	  private:
		QStringList languages;
		QStringList searchPaths;
		std::unique_ptr<QTranslator> pTranslator;
		// Qt's own strings (standard dialog buttons such as OK/Cancel, ...) live in
		// qtbase_<code>.qm, which is a separate catalogue from LemonLime's own.
		std::unique_ptr<QTranslator> pQtTranslator;
		void refreshTranslations();
		// Loads the Qt catalogue for `code` next to the application catalogue;
		// returns false when the build or the installation does not ship one.
		auto installQtTranslation(const QString &code) -> bool;
	};
	inline std::unique_ptr<common::LemonTranslator> LemonLimeTranslator;
} // namespace Lemon::common

using namespace Lemon::common;
