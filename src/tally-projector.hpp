#pragma once

#include "tally-manager.hpp"

#include <QColor>
#include <QPointer>
#include <QWidget>

class TallyProjector : public QWidget {
	Q_OBJECT
public:
	TallyProjector(QWidget *watched, const TallyConfig &cfg);
	~TallyProjector() override;

	QWidget *watched() const { return m_watched; }
	void applyConfig(const TallyConfig &cfg);
	void setState(TallyState state);
	TallyState state() const { return m_state; }

protected:
	void paintEvent(QPaintEvent *event) override;
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	void syncToWatched();
	QColor currentColor() const;

	QPointer<QWidget> m_watched;
	TallyConfig m_config;
	TallyState m_state = TallyState::None;
};
