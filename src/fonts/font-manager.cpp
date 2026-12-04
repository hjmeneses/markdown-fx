/*
Markdown FX
Copyright (C) 2026 hjmeneses

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License along
with this program. If not, see <https://www.gnu.org/licenses/>
*/

#include "font-manager.hpp"

#include "font-catalog.hpp"
#include "font-registry.hpp"
#include "http-get.hpp"

#include <obs-module.h>
#include <plugin-support.h>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QMap>
#include <QRegularExpression>

#include <string>
#include <vector>

namespace mdfx {
namespace {

FontManager *g_instance = nullptr;

// The v1 CSS API skips weights a family does not have (css2 fails the whole request), and a
// non-browser User-Agent makes Google answer with .ttf URLs instead of .woff2.
constexpr const char *kCssApi = "https://fonts.googleapis.com/css?family=";
constexpr const char *kStyles = ":400,700,400italic,700italic";
constexpr const char *kUserAgent = "MDFX/1.0";

// "Bebas Neue-400.ttf", "Roboto-700i.ttf": the family is everything before the last '-'.
QString file_name_for(const QString &family, int weight, bool italic)
{
	return QString("%1-%2%3.ttf").arg(family).arg(weight).arg(italic ? "i" : "");
}

QString family_from_file_name(const QString &base_name)
{
	const qsizetype dash = base_name.lastIndexOf('-');
	return dash > 0 ? base_name.left(dash) : QString();
}

// Runs on a pool thread: fetches the CSS, then every .ttf it lists. Writes each file as .part and
// renames it, so an interrupted download never leaves a truncated .ttf in the cache.
QStringList download_family(const QString &family, const QString &dir, QString &error)
{
	QString query = family;
	query.replace(' ', '+');
	const std::string css_url = std::string(kCssApi) + query.toStdString() + kStyles;

	std::string css;
	std::string err;
	if (!fonts::http_get(css_url, kUserAgent, css, err)) {
		error = QString::fromStdString("CSS: " + err);
		return {};
	}

	static const QRegularExpression face_re(QStringLiteral("@font-face\\s*\\{([^}]*)\\}"));
	static const QRegularExpression style_re(QStringLiteral("font-style:\\s*(\\w+)"));
	static const QRegularExpression weight_re(QStringLiteral("font-weight:\\s*(\\d+)"));
	static const QRegularExpression url_re(QStringLiteral("url\\((https://[^)]+\\.ttf)\\)"));

	QStringList files;
	int offered = 0;
	auto it = face_re.globalMatch(QString::fromStdString(css));
	while (it.hasNext()) {
		const QString block = it.next().captured(1);
		const auto url = url_re.match(block);
		const auto weight = weight_re.match(block);
		if (!url.hasMatch() || !weight.hasMatch())
			continue;
		++offered;
		const bool italic = style_re.match(block).captured(1) == QLatin1String("italic");
		const QString target = QDir(dir).filePath(file_name_for(family, weight.captured(1).toInt(), italic));

		std::string data;
		if (!fonts::http_get(url.captured(1).toStdString(), kUserAgent, data, err) || data.empty()) {
			error = QString::fromStdString(err);
			continue;
		}
		const QString part = target + ".part";
		QFile f(part);
		const bool written = f.open(QIODevice::WriteOnly) &&
				     f.write(data.data(), static_cast<qint64>(data.size())) ==
					     static_cast<qint64>(data.size());
		f.close();
		QFile::remove(target);
		if (written && QFile::rename(part, target))
			files.append(target);
		else
			QFile::remove(part);
	}

	if (offered == 0)
		error = QStringLiteral("no .ttf files offered");
	return files;
}

} // namespace

void FontManager::create()
{
	if (!g_instance)
		g_instance = new FontManager();
}

void FontManager::destroy()
{
	delete g_instance;
	g_instance = nullptr;
}

FontManager *FontManager::instance()
{
	return g_instance;
}

FontManager::FontManager()
{
	pool_.setMaxThreadCount(2);

	char *path = obs_module_config_path("fonts");
	const QString raw = QString::fromUtf8(path ? path : "");
	bfree(path);
	// Portable OBS returns a path relative to the working directory; DirectWrite needs absolute paths.
	if (!raw.isEmpty()) {
		cache_dir_ = QDir::cleanPath(QDir(raw).absolutePath());
		QDir().mkpath(cache_dir_);
	}

	// Sources ask for missing catalog fonts from any thread; hop onto the UI thread.
	fonts::set_request_handler([this](const std::string &family) {
		const QString f = QString::fromStdString(family);
		QMetaObject::invokeMethod(this, [this, f] { ensureFont(f, false); }, Qt::QueuedConnection);
	});
}

FontManager::~FontManager()
{
	fonts::set_request_handler(nullptr);
	// Downloads post their result to this object: let them finish first (each request times out).
	pool_.waitForDone();
}

void FontManager::loadCache()
{
	if (cache_dir_.isEmpty())
		return;

	QDir dir(cache_dir_);
	for (const QString &part : dir.entryList({"*.part"}, QDir::Files))
		dir.remove(part); // leftovers of an interrupted download

	QMap<QString, QStringList> by_family;
	for (const QFileInfo &fi : dir.entryInfoList({"*.ttf"}, QDir::Files, QDir::Name)) {
		const QString family = family_from_file_name(fi.completeBaseName());
		if (!family.isEmpty())
			by_family[family].append(fi.absoluteFilePath());
	}

	for (auto it = by_family.cbegin(); it != by_family.cend(); ++it)
		registerFamily(it.key(), it.value());

	obs_log(LOG_INFO, "Fonts: %d cached Google Fonts families loaded from %s", static_cast<int>(by_family.size()),
		cache_dir_.toUtf8().constData());
}

FontManager::State FontManager::state(const QString &family) const
{
	return states_.value(key(family), State::NotCached);
}

bool FontManager::isCatalogFamily(const QString &family) const
{
	return fonts::find_catalog_font(family.trimmed().toStdString()) != nullptr;
}

void FontManager::setState(const QString &family, State s)
{
	states_[key(family)] = s;
	emit fontStateChanged(family);
}

void FontManager::ensureFont(const QString &requested, bool user_initiated)
{
	const auto *entry = fonts::find_catalog_font(requested.trimmed().toStdString());
	if (!entry || cache_dir_.isEmpty())
		return;

	const QString family = QString::fromUtf8(entry->family); // canonical spelling
	const State s = state(family);
	if (s == State::Ready || s == State::Downloading)
		return;
	if (s == State::Failed && !user_initiated)
		return;

	setState(family, State::Downloading);
	obs_log(LOG_INFO, "Fonts: downloading Google Font '%s'", family.toUtf8().constData());

	const QString dir = cache_dir_;
	pool_.start([this, family, dir] {
		QString error;
		const QStringList files = download_family(family, dir, error);
		QMetaObject::invokeMethod(
			this, [this, family, files, error] { onDownloadFinished(family, files, error); },
			Qt::QueuedConnection);
	});
}

void FontManager::onDownloadFinished(const QString &family, const QStringList &files, const QString &error)
{
	if (files.isEmpty()) {
		obs_log(LOG_WARNING, "Fonts: could not download '%s': %s", family.toUtf8().constData(),
			error.toUtf8().constData());
		setState(family, State::Failed);
		return;
	}
	if (!error.isEmpty())
		obs_log(LOG_WARNING, "Fonts: '%s' partially downloaded: %s", family.toUtf8().constData(),
			error.toUtf8().constData());

	registerFamily(family, files);
	obs_log(LOG_INFO, "Fonts: '%s' ready (%d files)", family.toUtf8().constData(), static_cast<int>(files.size()));
}

void FontManager::registerFamily(const QString &family, const QStringList &paths)
{
	std::vector<std::string> utf8_paths;
	utf8_paths.reserve(static_cast<size_t>(paths.size()));
	QStringList registered;
	for (const QString &p : paths) {
		const int id = QFontDatabase::addApplicationFont(p);
		if (id < 0)
			obs_log(LOG_WARNING, "Fonts: Qt could not load %s", p.toUtf8().constData());
		else
			registered += QFontDatabase::applicationFontFamilies(id);
		utf8_paths.push_back(p.toStdString());
	}
	// Static instances cut from a variable font name themselves after the default instance
	// ("Montserrat Thin"). DirectWrite reads the typographic family, but fontconfig (Linux) and
	// Core Text can register the legacy name, and then "Montserrat" would fall back to another font.
	// QFont::insertSubstitution would fix it too, but its table has no lock and render workers read it.
	if (!registered.isEmpty() && !registered.contains(family, Qt::CaseInsensitive)) {
		fonts::set_family_alias(family.toStdString(), registered.front().toStdString());
		obs_log(LOG_INFO, "Fonts: '%s' is registered as '%s'", family.toUtf8().constData(),
			registered.front().toUtf8().constData());
	}
	fonts::add_family_files(family.toStdString(), utf8_paths);
	setState(family, State::Ready);
}

} // namespace mdfx
