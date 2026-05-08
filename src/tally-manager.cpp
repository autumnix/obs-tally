#include "tally-manager.hpp"

#include "plugin-support.h"
#include "tally-projector.hpp"

#include <obs.h>
#include <obs-frontend-api.h>
#include <obs-module.h>
#include <util/config-file.h>

#include <QApplication>
#include <QChar>
#include <QEvent>
#include <QMetaObject>
#include <QRegularExpression>
#include <QString>
#include <QStringList>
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

// Title parsing strategy.
//
// We never try to *parse* a scene name out of the title — scene names can
// contain ":" or " - " (e.g. "LIVE - CAM 1"), and the bracketing locale
// strings around them ("Projector - Scene: %1", "(Scene) - %1", etc.) vary
// between OBS versions and translations. Instead we ask OBS for the actual
// list of scene names and check whether the title ends with one of them.
// That single rule covers every locale and every OBS version we've seen,
// because the scene name is always the trailing token in the title.
//
// The dedicated Program/Preview/Multiview projectors have no scene name to
// match, so we fall back to a regex looking for those tags as a trailing
// segment of the title. Patterns cover both the modern OBS 32 format
// ("Projector - Program") and the older OBS <=31 format
// ("Windowed Projector (Program)" / "Fullscreen Projector (Program)").

struct ProjectorMatch {
	enum class Kind {
		Unknown,
		Multiview,
		ProgramTag,
		PreviewTag,
		Scene,
	};
	Kind kind = Kind::Unknown;
	QString sceneName; // populated when kind == Scene
};

// Returns true when `name` is a suffix of `title` AND is preceded by a
// separator character (so a scene named "CAM 1" doesn't get mis-matched
// inside a title like "...EYE CAM 1").
bool titleEndsWithName(const QString &title, const QString &name)
{
	if (name.isEmpty() || title.length() < name.length())
		return false;
	if (!title.endsWith(name))
		return false;
	const int prefixLen = title.length() - name.length();
	if (prefixLen == 0)
		return true; // pathological - the whole title is the name
	const QChar prev = title.at(prefixLen - 1);
	return prev.isSpace() || prev == QLatin1Char(':') || prev == QLatin1Char('-') ||
	       prev == QLatin1Char('(') || prev == QLatin1Char('/');
}

// English-locale tag regexes. Matches both modern "- Program" / ": Program"
// suffixes and older "(Program)" suffixes, with optional surrounding spaces.
// Future improvement: read these from a configurable list to support other
// locales without recompilation.
const QRegularExpression &multiviewRegex()
{
	static const QRegularExpression re(
		QStringLiteral("(?:\\(\\s*Multiview\\s*\\)|[-:]\\s*Multiview\\b|"
			       "\\bMultiview\\s+Windowed\\b)"),
		QRegularExpression::CaseInsensitiveOption);
	return re;
}

const QRegularExpression &programTagRegex()
{
	static const QRegularExpression re(
		QStringLiteral("(?:\\(\\s*Program\\s*\\)|[-:]\\s*Program)\\s*$"),
		QRegularExpression::CaseInsensitiveOption);
	return re;
}

const QRegularExpression &previewTagRegex()
{
	static const QRegularExpression re(
		QStringLiteral("(?:\\(\\s*Preview\\s*\\)|[-:]\\s*Preview)\\s*$"),
		QRegularExpression::CaseInsensitiveOption);
	return re;
}

ProjectorMatch matchProjectorTitle(const QString &rawTitle, const QStringList &knownScenes)
{
	ProjectorMatch out;
	const QString title = rawTitle.trimmed();
	if (title.isEmpty())
		return out;

	if (multiviewRegex().match(title).hasMatch()) {
		out.kind = ProjectorMatch::Kind::Multiview;
		return out;
	}

	// Pick the longest scene name that's a suffix of the title. Longest
	// wins so "CAM 10" beats "CAM 1" when both happen to be valid scenes.
	int bestLen = -1;
	for (const QString &name : knownScenes) {
		const int n = name.length();
		if (n <= bestLen)
			continue;
		if (!titleEndsWithName(title, name))
			continue;
		bestLen = n;
		out.sceneName = name;
	}
	if (!out.sceneName.isEmpty()) {
		out.kind = ProjectorMatch::Kind::Scene;
		return out;
	}

	if (programTagRegex().match(title).hasMatch()) {
		out.kind = ProjectorMatch::Kind::ProgramTag;
		return out;
	}
	if (previewTagRegex().match(title).hasMatch()) {
		out.kind = ProjectorMatch::Kind::PreviewTag;
		return out;
	}

	return out;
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

	bool changed = false;

	QSet<QWidget *> seen;
	const auto topLevels = QApplication::topLevelWidgets();
	for (QWidget *w : topLevels) {
		if (!isProjectorWidget(w))
			continue;
		seen.insert(w);
		if (!m_projectors.contains(w)) {
			attachProjector(w);
			changed = true;
		}
	}

	// Drop projectors whose underlying window is gone.
	QList<QWidget *> stale;
	for (auto it = m_projectors.begin(); it != m_projectors.end(); ++it) {
		QWidget *p = it.key();
		if (!p || !seen.contains(p))
			stale.append(p);
	}
	for (QWidget *p : stale) {
		detachProjector(p);
		changed = true;
	}

	if (changed)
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
	refreshSceneNames();
}

void TallyManager::refreshSceneNames()
{
	m_sceneNames.clear();
	struct obs_frontend_source_list scenes = {};
	obs_frontend_get_scenes(&scenes);
	m_sceneNames.reserve(static_cast<int>(scenes.sources.num));
	for (size_t i = 0; i < scenes.sources.num; i++) {
		const char *name = obs_source_get_name(scenes.sources.array[i]);
		if (name && *name)
			m_sceneNames << QString::fromUtf8(name);
	}
	obs_frontend_source_list_free(&scenes);
}

TallyState TallyManager::computeStateFor(const QWidget *projector) const
{
	if (!projector)
		return TallyState::None;

	const QString title = projector->windowTitle();
	if (!m_config.includeFullscreen && isFullscreen(projector, title))
		return TallyState::None;

	const ProjectorMatch match = matchProjectorTitle(title, m_sceneNames);

	switch (match.kind) {
	case ProjectorMatch::Kind::Multiview:
	case ProjectorMatch::Kind::Unknown:
		return TallyState::None;

	case ProjectorMatch::Kind::ProgramTag:
		return m_config.matchProgramPreview ? TallyState::Program : TallyState::None;

	case ProjectorMatch::Kind::PreviewTag:
		return (m_config.matchProgramPreview && m_studioMode) ? TallyState::Preview
								      : TallyState::None;

	case ProjectorMatch::Kind::Scene:
		if (!m_config.matchScene)
			return TallyState::None;
		if (!m_programScene.isEmpty() && match.sceneName == m_programScene)
			return TallyState::Program;
		if (m_studioMode && !m_previewScene.isEmpty() &&
		    match.sceneName == m_previewScene)
			return TallyState::Preview;
		return TallyState::None;
	}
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

void TallyManager::load()
{
	config_t *cfg = obs_frontend_get_user_config();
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
	config_t *cfg = obs_frontend_get_user_config();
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
