#include "tally-settings.hpp"

#include <obs-module.h>

#include <QCheckBox>
#include <QColorDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

namespace {

QString tr(const char *key)
{
	return QString::fromUtf8(obs_module_text(key));
}

} // namespace

TallySettingsDialog::TallySettingsDialog(QWidget *parent) : QDialog(parent)
{
	setWindowTitle(tr("TallyOBS.Settings.Title"));
	setMinimumWidth(420);

	auto *layout = new QVBoxLayout(this);
	auto *form = new QFormLayout();

	m_enabled = new QCheckBox(tr("TallyOBS.Settings.Enable"), this);
	layout->addWidget(m_enabled);

	m_programColorButton = new QPushButton(this);
	m_programColorButton->setMinimumWidth(120);
	connect(m_programColorButton, &QPushButton::clicked, this,
		&TallySettingsDialog::onProgramColorClicked);
	form->addRow(tr("TallyOBS.Settings.ProgramColor"), m_programColorButton);

	m_previewColorButton = new QPushButton(this);
	m_previewColorButton->setMinimumWidth(120);
	connect(m_previewColorButton, &QPushButton::clicked, this,
		&TallySettingsDialog::onPreviewColorClicked);
	form->addRow(tr("TallyOBS.Settings.PreviewColor"), m_previewColorButton);

	m_thickness = new QSpinBox(this);
	m_thickness->setRange(1, 64);
	form->addRow(tr("TallyOBS.Settings.Thickness"), m_thickness);

	m_matchScene = new QCheckBox(tr("TallyOBS.Settings.IncludeWindowedScene"), this);
	m_matchProgramPreview =
		new QCheckBox(tr("TallyOBS.Settings.IncludeProgramPreview"), this);
	m_includeFullscreen = new QCheckBox(tr("TallyOBS.Settings.IncludeFullscreen"), this);

	layout->addLayout(form);
	layout->addWidget(m_matchScene);
	layout->addWidget(m_matchProgramPreview);
	layout->addWidget(m_includeFullscreen);

	auto *buttons = new QDialogButtonBox(
		QDialogButtonBox::Ok | QDialogButtonBox::Apply | QDialogButtonBox::Cancel, this);
	connect(buttons, &QDialogButtonBox::accepted, this, [this] {
		onApply();
		accept();
	});
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	connect(buttons->button(QDialogButtonBox::Apply), &QPushButton::clicked, this,
		&TallySettingsDialog::onApply);
	layout->addWidget(buttons);

	loadFromConfig();
}

void TallySettingsDialog::loadFromConfig()
{
	const TallyConfig &cfg = TallyManager::instance().config();
	m_enabled->setChecked(cfg.enabled);
	m_programColor = cfg.programColor;
	m_previewColor = cfg.previewColor;
	m_thickness->setValue(cfg.thicknessPx);
	m_matchScene->setChecked(cfg.matchScene);
	m_matchProgramPreview->setChecked(cfg.matchProgramPreview);
	m_includeFullscreen->setChecked(cfg.includeFullscreen);
	updateColorButtons();
}

void TallySettingsDialog::setColorButton(QPushButton *button, const QColor &color)
{
	const QString textColor = color.lightness() < 128 ? QStringLiteral("#fff")
							  : QStringLiteral("#000");
	button->setText(color.name().toUpper());
	button->setStyleSheet(QStringLiteral("QPushButton { background-color: %1; color: %2; "
					     "border: 1px solid #888; padding: 4px 10px; }")
				      .arg(color.name(), textColor));
}

void TallySettingsDialog::updateColorButtons()
{
	setColorButton(m_programColorButton, m_programColor);
	setColorButton(m_previewColorButton, m_previewColor);
}

void TallySettingsDialog::onProgramColorClicked()
{
	const QColor c = QColorDialog::getColor(m_programColor, this,
						tr("TallyOBS.Settings.ProgramColor"));
	if (c.isValid()) {
		m_programColor = c;
		updateColorButtons();
	}
}

void TallySettingsDialog::onPreviewColorClicked()
{
	const QColor c = QColorDialog::getColor(m_previewColor, this,
						tr("TallyOBS.Settings.PreviewColor"));
	if (c.isValid()) {
		m_previewColor = c;
		updateColorButtons();
	}
}

void TallySettingsDialog::onApply()
{
	TallyConfig cfg;
	cfg.enabled = m_enabled->isChecked();
	cfg.programColor = m_programColor;
	cfg.previewColor = m_previewColor;
	cfg.thicknessPx = m_thickness->value();
	cfg.matchScene = m_matchScene->isChecked();
	cfg.matchProgramPreview = m_matchProgramPreview->isChecked();
	cfg.includeFullscreen = m_includeFullscreen->isChecked();
	TallyManager::instance().setConfig(cfg);
}
