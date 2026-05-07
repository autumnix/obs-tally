#pragma once

#include "tally-manager.hpp"

#include <QColor>
#include <QDialog>

class QCheckBox;
class QPushButton;
class QSpinBox;

class TallySettingsDialog : public QDialog {
	Q_OBJECT
public:
	explicit TallySettingsDialog(QWidget *parent = nullptr);

private slots:
	void onProgramColorClicked();
	void onPreviewColorClicked();
	void onApply();

private:
	void loadFromConfig();
	void updateColorButtons();
	void setColorButton(QPushButton *button, const QColor &color);

	QCheckBox *m_enabled = nullptr;
	QPushButton *m_programColorButton = nullptr;
	QPushButton *m_previewColorButton = nullptr;
	QSpinBox *m_thickness = nullptr;
	QCheckBox *m_matchScene = nullptr;
	QCheckBox *m_matchProgramPreview = nullptr;
	QCheckBox *m_includeFullscreen = nullptr;

	QColor m_programColor;
	QColor m_previewColor;
};
