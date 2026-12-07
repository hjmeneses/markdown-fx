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

#include <obs-module.h>
#include <obs-frontend-api.h>
#include <plugin-support.h>

#include <QMainWindow>

#include "dock/launcher-bar.hpp"
#include "dock/mdfx-dock.hpp"
#include "fonts/font-manager.hpp"
#include "source/mdfx-source.hpp"

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE(PLUGIN_NAME, "en-US")

const char *obs_module_description(void)
{
	return obs_module_text("Description");
}

bool obs_module_load(void)
{
	// Cached Google Fonts must be registered before OBS loads the scene collection and creates sources.
	mdfx::FontManager::create();
	mdfx::FontManager::instance()->loadCache();

	mdfx::register_source();
	mdfx::register_transition();

	auto *main = static_cast<QMainWindow *>(obs_frontend_get_main_window());
	auto *dock = new MdfxDock(main);
	if (!obs_frontend_add_dock_by_id("markdown-fx-dock", obs_module_text("Dock.Title"), dock)) {
		delete dock;
		obs_log(LOG_ERROR, "could not add the dock");
		return false;
	}

	// One button per Markdown FX source on air, to play their entrances and exits during a stream
	auto *launcher = new mdfx::LauncherBar(main);
	if (!obs_frontend_add_dock_by_id("markdown-fx-launcher", obs_module_text("Launcher.Title"), launcher)) {
		delete launcher;
		obs_log(LOG_WARNING, "could not add the launcher dock");
	}

	obs_log(LOG_INFO, "plugin loaded successfully (version %s)", PLUGIN_VERSION);
	return true;
}

void obs_module_unload(void)
{
	mdfx::FontManager::destroy();
	obs_log(LOG_INFO, "plugin unloaded");
}
