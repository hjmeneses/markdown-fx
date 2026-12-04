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

#include "card-button.hpp"

#include <QEnterEvent>
#include <QPainter>
#include <QPainterPath>

namespace mdfx {

CardButton::CardButton(const QString &caption, PaintFn paint, QWidget *parent)
	: QAbstractButton(parent),
	  paint_(std::move(paint)),
	  tint_(theme::kCard)
{
	setText(caption);
	setCursor(Qt::PointingHandCursor);
	setAttribute(Qt::WA_Hover);
	QSizePolicy sp(QSizePolicy::Expanding, QSizePolicy::Preferred);
	sp.setHeightForWidth(true);
	setSizePolicy(sp);
	setFocusPolicy(Qt::TabFocus);
}

int CardButton::captionHeight() const
{
	return text().isEmpty() ? 0 : fontMetrics().height() + 8;
}

int CardButton::heightForWidth(int w) const
{
	return static_cast<int>(w * aspect_) + captionHeight();
}

QSize CardButton::sizeHint() const
{
	return QSize(120, heightForWidth(120));
}

QSize CardButton::minimumSizeHint() const
{
	return QSize(64, heightForWidth(64));
}

void CardButton::enterEvent(QEnterEvent *event)
{
	hovered_ = true;
	update();
	QAbstractButton::enterEvent(event);
}

void CardButton::leaveEvent(QEvent *event)
{
	hovered_ = false;
	update();
	QAbstractButton::leaveEvent(event);
}

void CardButton::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing);
	p.setRenderHint(QPainter::TextAntialiasing);

	const int cap_h = captionHeight();
	const QRectF tile = QRectF(rect()).adjusted(1.5, 1.5, -1.5, -1.5 - cap_h);

	QColor bg = tint_;
	if (hovered_ && tint_ == theme::kCard)
		bg = theme::kCardHover;
	else if (hovered_)
		bg = tint_.lighter(115);

	QPainterPath path;
	path.addRoundedRect(tile, 8.0, 8.0);
	p.fillPath(path, bg);

	p.save();
	p.setClipPath(path);
	if (paint_)
		paint_(p, tile.adjusted(6, 6, -6, -6), hovered_);
	p.restore();

	QPen border(isChecked() ? theme::kAccent : (hovered_ ? theme::kBorderHover : theme::kBorder));
	border.setWidthF(isChecked() ? 2.0 : 1.0);
	p.setPen(border);
	p.setBrush(Qt::NoBrush);
	p.drawPath(path);

	if (hasFocus()) {
		QPen focus(theme::kAccent);
		focus.setStyle(Qt::DotLine);
		p.setPen(focus);
		p.drawRoundedRect(tile.adjusted(3, 3, -3, -3), 6.0, 6.0);
	}

	if (cap_h > 0) {
		p.setPen(isChecked() ? theme::kText : theme::kMuted);
		const QRectF cap(0, height() - cap_h, width(), cap_h);
		p.drawText(cap, Qt::AlignCenter, fontMetrics().elidedText(text(), Qt::ElideRight, width() - 4));
	}
}

} // namespace mdfx
