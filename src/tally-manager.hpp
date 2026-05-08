#pragma once

#include <QColor>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QString>

class QWidget;
class QTimer;
class TallyProjector;

enum class TallyState {
	None,
	Preview,
	Program,
};

struct TallyConfig {
	bool enabled = true;
	QColor programColor{220, 30, 30};
	QColor previewColor{30, 200, 50};
	int thicknessPx = 6;
	bool matchScene = true;	      // Scene/Source projectors
	bool matchProgramPreview = true; // Dedicated Program / Preview projectors
	bool includeFullscreen = true;
};

class TallyManager : public QObject {
	Q_OBJECT
public:
	static TallyManager &instance();

	void start();
	void stop();
	void refresh();

	const TallyConfig &config() const { return m_config; }
	void setConfig(const TallyConfig &cfg);

	void load();
	void save() const;

private:
	TallyManager();
	~TallyManager() override;

	void scanForProjectors();
	void attachProjector(QWidget *projector);
	void detachProjector(QWidget *projector);
	TallyState computeStateFor(const QWidget *projector) const;

	void readCurrentScenes();
	void refreshSceneNames();

	QHash<QWidget *, QPointer<TallyProjector>> m_projectors;
	QPointer<QTimer> m_scanTimer;

	QString m_programScene;
	QString m_previewScene;
	QStringList m_sceneNames;
	bool m_studioMode = false;

	TallyConfig m_config;
	bool m_started = false;
};
