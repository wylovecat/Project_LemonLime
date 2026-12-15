/*
 * SPDX-FileCopyrightText: 2026 Project LemonLime
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 */

// Translation wiring: which catalogues the language picker offers, and whether the
// Qt widgets LemonLime does not translate itself (dialog buttons, message boxes)
// follow the chosen UI language.
//
// The test builds its own `lang/` next to the test binary, because that directory
// is one of the places the translator searches.  It needs the project's own
// catalogue from the build tree and, for the Qt part, a `qtbase_<locale>.qm` from
// the Qt installation; the Qt part is skipped when the installation has none.

#include "base/LemonLog.hpp"
#include "base/LemonTranslator.hpp"
#include "base/LemonUtils.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLibraryInfo>
#include <QtTest>

#include <memory>

#define LEMON_MODULE_NAME "TranslationsTest"

class TranslationsTest : public QObject {
	Q_OBJECT

	QString langDir;

	// The directory the application searches first: <appdir>/lang.
	auto applicationLangDirectory() const -> QString {
		return QCoreApplication::applicationDirPath() + QStringLiteral("/lang");
	}

	auto copyFile(const QString &from, const QString &to) -> bool {
		QFile::remove(to);
		return QFile::copy(from, to);
	}

	// A Qt catalogue for `locale`, or an empty string when this Qt installation has
	// none (a distribution may split its translations into a separate package).
	static auto qtCatalogueFor(const QString &locale) -> QString {
		const QDir translations(QLibraryInfo::path(QLibraryInfo::TranslationsPath));

		for (const auto &name : {QStringLiteral("qtbase_") + locale, QStringLiteral("qt_") + locale}) {
			const auto path = translations.filePath(name + QStringLiteral(".qm"));

			if (QFileInfo::exists(path))
				return path;
		}

		return {};
	}

	// Whether a Qt catalogue for `locale` exists anywhere this build can reach it:
	// an installed Qt, or the copy embedded into the executable (the static build
	// has no Qt installation at all).
	static auto qtCatalogueAvailable(const QString &locale) -> bool {
		if (! qtCatalogueFor(locale).isEmpty())
			return true;
#ifdef LEMON_TEST_EMBEDDED_QT_TRANSLATIONS
		const QDir resource(QStringLiteral(":/lang"));
		return Lemon::common::FileExistsIn(resource,
		                                   QStringLiteral("qtbase_") + locale + QStringLiteral(".qm"));
#else
		return false;
#endif
	}

  private slots:
	void initTestCase() {
		langDir = applicationLangDirectory();
		QVERIFY(QDir().mkpath(langDir));

		// The application's own catalogues, as the build tree produced them.
		const QDir build(QStringLiteral(TEST_PROJECT_QM_DIR));

		for (const auto &name : {QStringLiteral("zh_CN"), QStringLiteral("en_US")}) {
			const auto source = build.filePath(name + QStringLiteral(".qm"));
			QVERIFY2(QFileInfo::exists(source), qPrintable(QStringLiteral("missing ") + source));
			QVERIFY(copyFile(source, langDir + QStringLiteral("/") + name + QStringLiteral(".qm")));
		}

		// A Qt catalogue is present in a search path, so the language list has
		// something to filter out.  Any .qm works: only the file name matters here.
		QVERIFY(
		    copyFile(build.filePath(QStringLiteral("zh_CN.qm")), langDir + QStringLiteral("/qtbase_de.qm")));
	}

	void cleanupTestCase() {
		for (const auto &name :
		     {QStringLiteral("zh_CN.qm"), QStringLiteral("en_US.qm"), QStringLiteral("qtbase_de.qm")})
			QFile::remove(langDir + QStringLiteral("/") + name);
	}

	void qtCataloguesAreNotOfferedAsUiLanguages() {
		Lemon::common::LemonTranslator translator;
		const auto languages = translator.GetAvailableLanguages();

		QVERIFY2(languages.contains(QStringLiteral("zh_CN")), qPrintable(languages.join(',')));
		QVERIFY2(! languages.contains(QStringLiteral("qtbase_de")), qPrintable(languages.join(',')));

		for (const auto &language : languages)
			QVERIFY2(! language.startsWith(QStringLiteral("qtbase_")) &&
			             ! language.startsWith(QStringLiteral("qt_")),
			         qPrintable(language));
	}

	void installingALanguageLoadsQtWidgetsToo() {
		if (! qtCatalogueAvailable(QStringLiteral("zh_CN")))
			QSKIP("no qtbase_zh_CN.qm, neither installed nor embedded");

		Lemon::common::LemonTranslator translator;
		QVERIFY(translator.InstallTranslation(QStringLiteral("zh_CN")));

		// Qt draws the standard buttons itself; this string comes from qtbase.
		const auto close = QCoreApplication::translate("QPlatformTheme", "Close");
		QVERIFY2(close != QStringLiteral("Close"), qPrintable(QStringLiteral("still English: ") + close));
	}

	void switchingLanguagesReplacesTheQtCatalogue() {
		Lemon::common::LemonTranslator translator;
		QVERIFY(translator.InstallTranslation(QStringLiteral("zh_CN")));

		// en_US keeps the Qt strings English: no qtbase_en_US catalogue exists, and
		// the previous language's catalogue must not stay installed.
		QVERIFY(translator.InstallTranslation(QStringLiteral("en_US")));
		QCOMPARE(QCoreApplication::translate("QPlatformTheme", "Close"), QStringLiteral("Close"));

		QVERIFY(translator.InstallTranslation(QStringLiteral("zh_CN")));
	}

#ifdef LEMON_TEST_EMBEDDED_QT_TRANSLATIONS
	void embeddedCataloguesAreUsable() {
		// This is the path the static single-file build depends on: no Qt
		// installation exists on the target, so :/lang is the only place the
		// catalogues can come from.
		const QDir resource(QStringLiteral(":/lang"));
		QVERIFY(Lemon::common::FileExistsIn(resource, QStringLiteral("qtbase_zh_CN.qm")));

		// Deliberately no comparison against an installed Qt catalogue: the build
		// this resource exists for - the static single file - has no Qt installation
		// next to it, which is exactly why the catalogue is embedded.  The assertion
		// is that the embedded copy alone is enough to translate a Qt string.
		QTranslator translator;
		QVERIFY(translator.load(QStringLiteral("qtbase_zh_CN"), QStringLiteral(":/lang")));
		QVERIFY(QCoreApplication::installTranslator(&translator));
		QVERIFY(QCoreApplication::translate("QPlatformTheme", "Close") != QStringLiteral("Close"));
		QCoreApplication::removeTranslator(&translator);
	}
#endif

	void missingLanguageIsReported() {
		Lemon::common::LemonTranslator translator;
		QVERIFY(! translator.InstallTranslation(QStringLiteral("xx_XX")));
	}
};

QTEST_GUILESS_MAIN(TranslationsTest)
#include "main.moc"
