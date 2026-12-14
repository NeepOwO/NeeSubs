/*
OBS Virtual Mic
Copyright (C) 2026 OBS Virtual Mic contributors

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
*/

#include <obs-frontend-api.h>
#include <obs-module.h>
#include <obs.h>

#include <QMainWindow>

#include "constants.hpp"
#include "dock.hpp"
#include "plugin-support.h"

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE(PLUGIN_NAME, "en-US")

MODULE_EXPORT const char *obs_module_description(void)
{
	return "Mix OBS audio into a virtual microphone and show live multilingual captions.";
}

MODULE_EXPORT const char *obs_module_name(void)
{
	return "NeeSubs";
}

bool obs_module_load(void)
{
	obs_log(LOG_INFO, "plugin loaded successfully (version %s)", PLUGIN_VERSION);

	auto *main_window = static_cast<QMainWindow *>(obs_frontend_get_main_window());
	auto *dock = new VirtualMicDock(main_window);
	if (!obs_frontend_add_dock_by_id(vmic::kDockId, obs_module_text("VirtualMic.DockTitle"), dock)) {
		obs_log(LOG_ERROR, "failed to add Virtual Microphone dock");
		delete dock;
		return false;
	}

	return true;
}

void obs_module_unload(void)
{
	obs_frontend_remove_dock(vmic::kDockId);
	obs_log(LOG_INFO, "plugin unloaded");
}
