#include "plugin-support.h"
#include "tally-manager.hpp"
#include "tally-settings.hpp"

#include <obs-module.h>
#include <obs-frontend-api.h>
#include <util/config-file.h>

#include <QAction>
#include <QApplication>
#include <QMainWindow>
#include <QMetaObject>
#include <QPointer>

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE("tally-obs", "en-US")

MODULE_EXPORT const char *obs_module_name(void)
{
	return obs_module_text("TallyOBS");
}

MODULE_EXPORT const char *obs_module_description(void)
{
	return "Draws a colored border around projector windows showing the live or preview scene";
}

namespace {

QPointer<TallySettingsDialog> g_settings_dialog;

void on_settings_menu_clicked()
{
	if (!g_settings_dialog) {
		auto *parent = static_cast<QMainWindow *>(obs_frontend_get_main_window());
		g_settings_dialog = new TallySettingsDialog(parent);
		g_settings_dialog->setAttribute(Qt::WA_DeleteOnClose, false);
	}
	g_settings_dialog->show();
	g_settings_dialog->raise();
	g_settings_dialog->activateWindow();
}

void on_frontend_event(enum obs_frontend_event event, void *)
{
	switch (event) {
	case OBS_FRONTEND_EVENT_FINISHED_LOADING:
		QMetaObject::invokeMethod(qApp, [] { TallyManager::instance().start(); },
					  Qt::QueuedConnection);
		break;

	case OBS_FRONTEND_EVENT_PREVIEW_SCENE_CHANGED:
	case OBS_FRONTEND_EVENT_SCENE_CHANGED:
	case OBS_FRONTEND_EVENT_STUDIO_MODE_ENABLED:
	case OBS_FRONTEND_EVENT_STUDIO_MODE_DISABLED:
	case OBS_FRONTEND_EVENT_SCENE_LIST_CHANGED:
	case OBS_FRONTEND_EVENT_TRANSITION_STOPPED:
		QMetaObject::invokeMethod(qApp, [] { TallyManager::instance().refresh(); },
					  Qt::QueuedConnection);
		break;

	case OBS_FRONTEND_EVENT_EXIT:
		QMetaObject::invokeMethod(qApp, [] { TallyManager::instance().stop(); },
					  Qt::QueuedConnection);
		break;

	default:
		break;
	}
}

} // namespace

bool obs_module_load(void)
{
	obs_log(LOG_INFO, "loaded version %s", PLUGIN_VERSION);

	obs_frontend_add_event_callback(on_frontend_event, nullptr);

	obs_frontend_push_ui_translation(obs_module_get_string);
	const char *menu_label = obs_module_text("TallyOBS.MenuItem");
	obs_frontend_pop_ui_translation();

	auto *menu_action = static_cast<QAction *>(obs_frontend_add_tools_menu_qaction(menu_label));
	if (menu_action) {
		QObject::connect(menu_action, &QAction::triggered, on_settings_menu_clicked);
	}

	return true;
}

void obs_module_unload(void)
{
	obs_frontend_remove_event_callback(on_frontend_event, nullptr);

	if (g_settings_dialog) {
		g_settings_dialog->close();
		g_settings_dialog->deleteLater();
		g_settings_dialog = nullptr;
	}

	// stop() is also called on OBS_FRONTEND_EVENT_EXIT; this is a safety net
	// for any code path that unloads the module without firing that event.
	TallyManager::instance().stop();

	obs_log(LOG_INFO, "unloaded");
}
