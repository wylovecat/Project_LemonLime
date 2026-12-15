/*
 * SPDX-FileCopyrightText: 2019-2020  Qv2ray Development Group
 *                         2020-2022  Project LemonLime
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 */

#include "LemonTranslator.hpp"
//
#include <algorithm>
#include <utility>
//
#include <QCoreApplication>
#include <QFileInfo>
#include <QLibraryInfo>
//
#include <base/LemonBase.hpp>
#include <base/LemonLog.hpp>
#include <base/LemonUtils.hpp>
//

#define LEMON_MODULE_NAME "Translator"

using namespace Lemon;

// path searching list.
auto getLanguageSearchPaths() -> QStringList {
	// Configuration Path
	QStringList list = LemonAssetsPaths("lang");
#ifdef LEMON_EMBED_TRANSLATIONS
	// If the translations have been embedded.
	list << QString(":/translation/");
#endif
#ifdef LEMON_TRANSLATION_PATH
	// Platform-specific dir, if specified.
	list << QString(LEMON_TRANSLATION_PATH);
#endif
	return list;
}

namespace Lemon::common {
	namespace {
		// Directories that may hold Qt's own catalogues (qtbase_<locale>.qm): the Qt
		// installation's translations directory, the bundle's own translations/
		// (windeployqt and the portable packages put them there) and, last, the same
		// places LemonLime's own .qm files live.
		//
		// These are deliberately kept out of getLanguageSearchPaths(): that list also
		// feeds the UI language picker, and Qt's directory holds the catalogues of its
		// own tools (assistant_*, designer_*, linguist_*) which are not UI languages.
		auto qtCatalogueDirectories(const QStringList &searchPaths) -> QStringList {
			QStringList list;
			list << QLibraryInfo::path(QLibraryInfo::TranslationsPath);
			list << QCoreApplication::applicationDirPath() + "/translations";
#ifdef Q_OS_MAC
			// macdeployqt puts them under Contents/Resources/translations.
			list << QCoreApplication::applicationDirPath() + "/../Resources/translations";
#endif
			list << searchPaths;
			QStringList existing;

			for (const auto &path : std::as_const(list))
				if (! path.isEmpty() && QFileInfo(path).isDir() && ! existing.contains(path))
					existing << path;

			return existing;
		}
	} // namespace

	LemonTranslator::LemonTranslator() { refreshTranslations(); }

	void LemonTranslator::refreshTranslations() {
		searchPaths = getLanguageSearchPaths();
		languages.clear();
		for (const auto &path : std::as_const(searchPaths)) {
			languages << QDir(path).entryList({"*.qm"}, QDir::Hidden | QDir::Files);
		}
		std::transform(languages.begin(), languages.end(), languages.begin(),
		               [](QString &fileName) { return fileName.replace(".qm", ""); });
		// Keep Qt's own catalogues (qt_*.qm / qtbase_*.qm) out of the language list;
		// they are loaded alongside the application translation, not chosen as a UI language.
		languages.erase(std::remove_if(languages.begin(), languages.end(),
		                               [](const QString &name) {
			                               return name.startsWith("qt_") || name.startsWith("qtbase_");
		                               }),
		                languages.end());
		languages.removeDuplicates();
		DEBUG("Found translations: " + languages.join(" "));
	}

	auto LemonTranslator::InstallTranslation(const QString &code) -> bool {
		for (const auto &path : std::as_const(searchPaths)) {
			if (FileExistsIn(QDir(path), code + ".qm")) {
				DEBUG("Found " + code + " in folder: " + path);
				QTranslator *translatorNew = new QTranslator();
				bool success = translatorNew->load(code + ".qm", path);
				if (! success) {
					LOG("Cannot load translation: " + code);
					return false;
				}
				if (pTranslator) {
					LOG("Removed translations");
					qApp->removeTranslator(pTranslator.get());
				}
				this->pTranslator.reset(translatorNew);
				qApp->installTranslator(pTranslator.get());
				LOG("Successfully installed a translator for " + code);

				// Load Qt's own translation catalogue (standard dialog buttons, etc.)
				// so widgets not covered by LemonLime's .qm also follow the UI language.
				installQtTranslation(code);
				return true;
			}
		}
		return false;
	}

	auto LemonTranslator::installQtTranslation(const QString &code) -> bool {
		// Unload the catalogue of the previous language first: two Qt catalogues
		// installed at once would both answer, in an order the user cannot see.
		if (pQtTranslator) {
			qApp->removeTranslator(pQtTranslator.get());
			pQtTranslator.reset();
		}

		// qtbase_<locale>.qm carries the strings of the widgets Qt draws itself
		// (dialog buttons, message boxes, file dialogs).  qt_<locale>.qm is a
		// metacatalogue that only resolves when the catalogues it depends on - the
		// qtbase one among them - sit next to it, so it is the second choice.
		static const QStringList prefixes{QStringLiteral("qtbase_"), QStringLiteral("qt_")};

		for (const auto &directory : qtCatalogueDirectories(searchPaths)) {
			for (const auto &prefix : std::as_const(prefixes)) {
				const auto name = prefix + code;

				if (! FileExistsIn(QDir(directory), name + ".qm"))
					continue;

				auto *qtTranslator = new QTranslator();

				if (! qtTranslator->load(name + ".qm", directory)) {
					LOG("Cannot load Qt translation", name, "from", directory);
					delete qtTranslator;
					continue;
				}

				pQtTranslator.reset(qtTranslator);
				qApp->installTranslator(pQtTranslator.get());
				LOG("Installed Qt translation", name, "from", directory);
				return true;
			}
		}

		DEBUG("No Qt translation catalogue for " + code + " was found");
		return false;
	}
} // namespace Lemon::common
