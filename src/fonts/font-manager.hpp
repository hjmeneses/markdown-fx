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

#pragma once

#include <QHash>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QThreadPool>

namespace mdfx {

// Google Fonts on demand: downloads the .ttf files of a catalog family into the plugin config folder,
// registers them in Qt (picker preview) and in the font registry (DirectWrite renderer).
// Lives on the Qt UI thread; downloads run on its own thread pool.
class FontManager final : public QObject {
	Q_OBJECT

public:
	enum class State {
		NotCached,
		Downloading,
		Ready,
		Failed,
	};

	static void create();
	static void destroy();
	static FontManager *instance();

	// Registers the fonts already in the cache folder (works offline).
	void loadCache();

	State state(const QString &family) const;
	bool isCatalogFamily(const QString &family) const;

	// Starts the download if the family is in the catalog and not cached yet.
	// Automatic requests (from sources) do not retry a family that already failed; user requests do.
	void ensureFont(const QString &family, bool user_initiated = true);

	QString cacheDir() const { return cache_dir_; }

signals:
	void fontStateChanged(const QString &family);

private:
	FontManager();
	~FontManager() override;

	void setState(const QString &family, State s);
	void onDownloadFinished(const QString &family, const QStringList &files, const QString &error);
	void registerFamily(const QString &family, const QStringList &paths);

	static QString key(const QString &family) { return family.trimmed().toLower(); }

	QString cache_dir_;
	QHash<QString, State> states_;
	QThreadPool pool_;
};

} // namespace mdfx
