#include "tally-manager.hpp"

#include "plugin-support.h"
#include "tally-projector.hpp"

#include <obs.h>
#include <obs-frontend-api.h>
#include <obs-module.h>
#include <util/config-file.h>

#include <QApplication>
#include <QEvent>
#include <QMetaObject>
#include <QString>
#include <QTimer>
#include <QWidget>

namespace {

const char *const kConfigSection = "TallyOBS";

// OBS sets className to "OBSProjector" for both windowed and fullscreen
// projector windows.
bool isProjectorWidget(const QWidget *w)
{
	if (!w || !w->isWindow())
		return false;
	const QMetaObject *mo = w->metaObject();
	return mo && QString::fromLatin1(mo->className()) == QStringLiteral("OBSProjector");
}

// Title formats (English):
//   "Windowed Projector (Scene) - SceneName"
//   "Windowed Projector (Preview) - SceneName"
//   "Windowed Projector (Program)"
//   "Windowed Projector (Source) - SourceName"
//   "Fullscreen Projector (Scene) - SceneName"   etc.
//   "Multiview Windowed - Horizontal Top"
//
// Returns the suffix scene/source name after the last " - ", or empty.
QString extractSubjectName(const QString &title)
{
	const int idx = title.lastIndexOf(QStringLiteral(" - "));
	if (idx < 0)
		return {};
	return title.mid(idx + 3).trimmed();
}

bool titleHasTag(const QString &title, const char *englishTag)
{
	// Check English tag literally; non-English locales fall back to scene-name match.
	return title.contains(QString::fromLatin1(englishTag), Qt::CaseInsensitive);
}

bool isMultiview(const QString &title)
{
	return title.contains(QStringLiteral("Multiview"), Qt::CaseInsensitive);
}

bool isFullscreen(const QWidget *w, const QString &title)
{
	if (w && w->isFullScreen())
		return true;
	return title.contains(QStringLiteral("Fullscreen"), Qt::CaseInsensitive);
}

QString currentSceneName()
{
	obs_source_t *src = obs_frontend_get_current_scene();
	QString name;
	if (src) {
		name = QString::fromUtf8(obs_source_get_name(src));
		obs_source_release(src);
	}
	return name;
}

QString currentPreviewName()
{
	obs_source_t *src = obs_frontend_get_current_preview_scene();
	QString name;
	if (src) {
		name = QString::fromUtf8(obs_source_get_name(src));
		obs_source_release(src);
	}
	return name;
}

} // namespace

TallyManager &TallyManager::instance()
{
	static TallyManager s;
	return s;
}

TallyManager::TallyManager() = default;

TallyManager::~TallyManager()
{
	stop();
}

void TallyManager::start()
{
	if (m_started)
		return;
	m_started = true;

	load();

	if (!m_scanTimer) {
		m_scanTimer = new QTimer(this);
		m_scanTimer->setInterval(500);
		connect(m_scanTimer.data(), &QTimer::timeout, this,
			&TallyManager::scanForProjectors);
		m_scanTimer->start();
	}

	scanForProjectors();
	refresh();

	obs_log(LOG_INFO, "TallyManager started");
}

void TallyManager::stop()
{
	if (!m_started)
		return;
	m_started = false;

	if (m_scanTimer) {
		m_scanTimer->stop();
		m_scanTimer->deleteLater();
		m_scanTimer = nullptr;
	}

	for (auto it = m_projectors.begin(); it != m_projectors.end(); ++it) {
		if (it.value())
			it.value()->deleteLater();
	}
	m_projectors.clear();

	obs_log(LOG_INFO, "TallyManager stopped");
}

void TallyManager::scanForProjectors()
{
	if (!m_started)
		return;

	QSet<QWidget *> seen;
	const auto topLevels = QApplication::topLevelWidgets();
	for (QWidget *w : topLevels) {
		if (!isProjectorWidget(w))
			continue;
		seen.insert(w);
		if (!m_projectors.contains(w))
			attachProjector(w);
	}

	// Drop projectors whose underlying window is gone or hidden permanently.
	QList<QWidget *> stale;
	for (auto it = m_projectors.begin(); it != m_projectors.end(); ++it) {
		QWidget *p = it.key();
		if (!p || !seen.contains(p))
			stale.append(p);
	}
	for (QWidget *p : stale)
		detachProjector(p);

	if (!stale.isEmpty() || seen.size() != m_projectors.size())
		refresh();
}

void TallyManager::attachProjector(QWidget *projector)
{
	if (!projector || m_projectors.contains(projector))
		return;

	auto *overlay = new TallyProjector(projector, m_config);
	m_projectors.insert(projector, overlay);

	connect(projector, &QObject::destroyed, this, [this, projector] {
		auto it = m_projectors.find(projector);
		if (it != m_projectors.end()) {
			if (it.value())
				it.value()->deleteLater();
			m_projectors.erase(it);
		}
	});

	obs_log(LOG_DEBUG, "attached projector: %s",
		projector->windowTitle().toUtf8().constData());
}

void TallyManager::detachProjector(QWidget *projector)
{
	auto it = m_projectors.find(projector);
	if (it == m_projectors.end())
		return;
	if (it.value())
		it.value()->deleteLater();
	m_projectors.erase(it);
}

void TallyManager::readCurrentScenes()
{
	m_studioMode = obs_frontend_preview_program_mode_active();
	m_programScene = currentSceneName();
	m_previewScene = m_studioMode ? currentPreviewName() : QString();
}

TallyState TallyManager::computeStateFor(const QWidget *projector) const
{
	if (!projector)
		return TallyState::None;

	const QString title = projector->windowTitle();
	if (title.isEmpty() || isMultiview(title))
		return TallyState::None;

	if (!m_config.includeFullscreen && isFullscreen(projector, title))
		return TallyState::None;

	if (m_config.matchProgramPreview) {
		if (titleHasTag(title, "(Program)"))
			return TallyState::Program;
		if (titleHasTag(title, "(Preview)") && m_studioMode)
			return TallyState::Preview;
	}

	if (!m_config.matchScene)
		return TallyState::None;

	const QString name = extractSubjectName(title);
	if (name.isEmpty())
		return TallyState::None;

	if (!m_programScene.isEmpty() && name == m_programScene)
		return TallyState::Program;
	if (m_studioMode && !m_previewScene.isEmpty() && name == m_previewScene)
		return TallyState::Preview;

	return TallyState::None;
}

void TallyManager::refresh()
{
	if (!m_started)
		return;

	readCurrentScenes();

	for (auto it = m_projectors.begin(); it != m_projectors.end(); ++it) {
		QWidget *projector = it.key();
		TallyProjector *overlay = it.value();
		if (!overlay || !projector)
			continue;
		overlay->setState(computeStateFor(projector));
	}
}

void TallyManager::setConfig(const TallyConfig &cfg)
{
	m_config = cfg;
	for (auto it = m_projectors.begin(); it != m_projectors.end(); ++it) {
		TallyProjector *overlay = it.value();
		if (overlay)
			overlay->applyConfig(m_config);
	}
	refresh();
	save();
}

static QString colorToString(const QColor &c)
{
	return QStringLiteral("%1,%2,%3").arg(c.red()).arg(c.green()).arg(c.blue());
}

static QColor colorFromString(const QString &s, const QColor &fallback)
{
	const QStringList parts = s.split(',', Qt::SkipEmptyParts);
	if (parts.size() != 3)
		return fallback;
	bool ok1, ok2, ok3;
	const int r = parts[0].toInt(&ok1);
	const int g = parts[1].toInt(&ok2);
	const int b = parts[2].toInt(&ok3);
	if (!ok1 || !ok2 || !ok3)
		return fallback;
	return QColor::fromRgb(r, g, b);
}

// obs_frontend_get_global_config() was deprecated in OBS 30 in favor of
// obs_frontend_get_user_config(). Use whichever the build's headers expose.
static config_t *plugin_config()
{
#if defined(OBS_FRONTEND_API_VERSION) && OBS_FRONTEND_API_VERSION >= 1
	if (auto *c = obs_frontend_get_user_config())
		return c;
#endif
	return obs_frontend_get_global_config();
}

void TallyManager::load()
{
	config_t *cfg = plugin_config();
	if (!cfg)
		return;

	config_set_default_bool(cfg, kConfigSection, "Enabled", true);
	config_set_default_string(cfg, kConfigSection, "ProgramColor",
				  colorToString(m_config.programColor).toUtf8().constData());
	config_set_default_string(cfg, kConfigSection, "PreviewColor",
				  colorToString(m_config.previewColor).toUtf8().constData());
	config_set_default_int(cfg, kConfigSection, "Thickness", m_config.thicknessPx);
	config_set_default_bool(cfg, kConfigSection, "MatchScene", true);
	config_set_default_bool(cfg, kConfigSection, "MatchProgramPreview", true);
	config_set_default_bool(cfg, kConfigSection, "IncludeFullscreen", true);

	m_config.enabled = config_get_bool(cfg, kConfigSection, "Enabled");
	m_config.programColor = colorFromString(
		QString::fromUtf8(config_get_string(cfg, kConfigSection, "ProgramColor")),
		m_config.programColor);
	m_config.previewColor = colorFromString(
		QString::fromUtf8(config_get_string(cfg, kConfigSection, "PreviewColor")),
		m_config.previewColor);
	m_config.thicknessPx =
		static_cast<int>(config_get_int(cfg, kConfigSection, "Thickness"));
	m_config.matchScene = config_get_bool(cfg, kConfigSection, "MatchScene");
	m_config.matchProgramPreview =
		config_get_bool(cfg, kConfigSection, "MatchProgramPreview");
	m_config.includeFullscreen = config_get_bool(cfg, kConfigSection, "IncludeFullscreen");
}

void TallyManager::save() const
{
	config_t *cfg = plugin_config();
	if (!cfg)
		return;

	config_set_bool(cfg, kConfigSection, "Enabled", m_config.enabled);
	config_set_string(cfg, kConfigSection, "ProgramColor",
			  colorToString(m_config.programColor).toUtf8().constData());
	config_set_string(cfg, kConfigSection, "PreviewColor",
			  colorToString(m_config.previewColor).toUtf8().constData());
	config_set_int(cfg, kConfigSection, "Thickness", m_config.thicknessPx);
	config_set_bool(cfg, kConfigSection, "MatchScene", m_config.matchScene);
	config_set_bool(cfg, kConfigSection, "MatchProgramPreview",
			m_config.matchProgramPreview);
	config_set_bool(cfg, kConfigSection, "IncludeFullscreen", m_config.includeFullscreen);

	config_save(cfg);
}
