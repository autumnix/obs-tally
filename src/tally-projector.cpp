#include "tally-projector.hpp"

#include <QEvent>
#include <QHideEvent>
#include <QMoveEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QResizeEvent>
#include <QShowEvent>
#include <QtGlobal>

TallyProjector::TallyProjector(QWidget *watched, const TallyConfig &cfg)
	: QWidget(nullptr,
		  Qt::FramelessWindowHint | Qt::Tool | Qt::WindowStaysOnTopHint |
			  Qt::WindowDoesNotAcceptFocus | Qt::WindowTransparentForInput),
	  m_watched(watched),
	  m_config(cfg)
{
	setAttribute(Qt::WA_TranslucentBackground);
	setAttribute(Qt::WA_TransparentForMouseEvents);
	setAttribute(Qt::WA_ShowWithoutActivating);
	setAttribute(Qt::WA_NoSystemBackground);
	setAttribute(Qt::WA_AlwaysStackOnTop);
	setFocusPolicy(Qt::NoFocus);

	if (m_watched) {
		m_watched->installEventFilter(this);
		syncToWatched();
	}
}

TallyProjector::~TallyProjector()
{
	if (m_watched)
		m_watched->removeEventFilter(this);
}

void TallyProjector::applyConfig(const TallyConfig &cfg)
{
	m_config = cfg;
	if (m_state == TallyState::None || !m_config.enabled) {
		hide();
	} else {
		syncToWatched();
		update();
	}
}

void TallyProjector::setState(TallyState state)
{
	const bool changed = (m_state != state);
	m_state = state;

	// Always re-sync against the watched window. If the projector was hidden
	// or minimized in place, syncToWatched() will hide the overlay even when
	// the matched tally state hasn't changed.
	if (m_state == TallyState::None || !m_config.enabled) {
		hide();
		return;
	}
	syncToWatched();
	if (changed) {
		raise();
		update();
	}
}

QColor TallyProjector::currentColor() const
{
	switch (m_state) {
	case TallyState::Program:
		return m_config.programColor;
	case TallyState::Preview:
		return m_config.previewColor;
	default:
		return Qt::transparent;
	}
}

void TallyProjector::paintEvent(QPaintEvent *)
{
	if (m_state == TallyState::None || !m_config.enabled)
		return;

	const int t = qMax(1, m_config.thicknessPx);
	const QRect r = rect();
	if (r.width() < t * 2 || r.height() < t * 2)
		return;

	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing, false);
	p.setCompositionMode(QPainter::CompositionMode_Source);

	QPen pen(currentColor());
	pen.setWidth(t);
	pen.setJoinStyle(Qt::MiterJoin);
	p.setPen(pen);
	p.setBrush(Qt::NoBrush);

	const qreal half = t / 2.0;
	p.drawRect(QRectF(half, half, r.width() - t, r.height() - t));
}

void TallyProjector::syncToWatched()
{
	if (!m_watched) {
		hide();
		return;
	}

	if (!m_watched->isVisible() || m_watched->isMinimized() ||
	    m_watched->isHidden()) {
		hide();
		return;
	}

	const QRect frame = m_watched->frameGeometry();
	if (!frame.isValid() || frame.isEmpty()) {
		hide();
		return;
	}
	setGeometry(frame);

	if (m_state != TallyState::None && m_config.enabled) {
		if (!isVisible())
			show();
		raise();
	}
}

bool TallyProjector::eventFilter(QObject *watched, QEvent *event)
{
	if (watched != m_watched)
		return QWidget::eventFilter(watched, event);

	switch (event->type()) {
	case QEvent::Move:
	case QEvent::Resize:
	case QEvent::Show:
	case QEvent::WindowStateChange:
	case QEvent::ScreenChangeInternal:
		syncToWatched();
		break;

	case QEvent::Hide:
	case QEvent::Close:
		hide();
		break;

	case QEvent::WindowActivate:
		// Re-raise so a click on the projector doesn't push us behind it.
		if (m_state != TallyState::None && m_config.enabled) {
			syncToWatched();
			raise();
		}
		break;

	default:
		break;
	}

	return QWidget::eventFilter(watched, event);
}
