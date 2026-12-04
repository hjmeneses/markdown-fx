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

#include "position-popover.hpp"

#include <obs-module.h>

#include <QDoubleSpinBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QScreen>
#include <QSlider>
#include <QSpinBox>

#include <algorithm>
#include <cmath>

namespace mdfx {
namespace {

QString T(const char *key)
{
	return QString::fromUtf8(obs_module_text(key));
}

QLabel *sectionLabel(const QString &text, QWidget *parent)
{
	auto *l = new QLabel(text.toUpper(), parent);
	l->setObjectName("mdfxSectionLabel");
	return l;
}

} // namespace

PositionPopover::PositionPopover(QWidget *parent) : QFrame(parent, Qt::Popup)
{
	setObjectName("mdfxPopover");
	setFrameShape(QFrame::StyledPanel);

	auto *grid = new QGridLayout(this);
	grid->setContentsMargins(12, 10, 12, 12);
	grid->setHorizontalSpacing(8);
	grid->setVerticalSpacing(6);

	auto spin = [this](int lo, int hi) {
		auto *s = new QSpinBox(this);
		s->setRange(lo, hi);
		s->setSuffix(" px");
		s->setKeyboardTracking(false);
		connect(s, QOverload<int>::of(&QSpinBox::valueChanged), this, &PositionPopover::emitGeometry);
		return s;
	};
	x_ = spin(-8192, 8192);
	y_ = spin(-8192, 8192);
	w_ = spin(40, 8192);
	h_ = spin(24, 8192);

	int row = 0;
	grid->addWidget(sectionLabel(T("Dock.Section.Geometry"), this), row++, 0, 1, 4);
	grid->addWidget(new QLabel("X", this), row, 0);
	grid->addWidget(x_, row, 1);
	grid->addWidget(new QLabel("Y", this), row, 2);
	grid->addWidget(y_, row++, 3);
	grid->addWidget(new QLabel(T("Dock.Width"), this), row, 0);
	grid->addWidget(w_, row, 1);
	grid->addWidget(new QLabel(T("Dock.Height"), this), row, 2);
	grid->addWidget(h_, row++, 3);

	grid->addWidget(sectionLabel(T("Dock.Opacity"), this), row++, 0, 1, 4);
	opacity_ = new QSlider(Qt::Horizontal, this);
	opacity_->setRange(0, 100);
	opacity_lbl_ = new QLabel("100%", this);
	opacity_lbl_->setMinimumWidth(40);
	opacity_lbl_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
	grid->addWidget(opacity_, row, 0, 1, 3);
	grid->addWidget(opacity_lbl_, row++, 3);

	grid->addWidget(sectionLabel(T("Source.LineHeight"), this), row++, 0, 1, 4);
	line_height_ = new QDoubleSpinBox(this);
	line_height_->setRange(0.8, 3.0);
	line_height_->setSingleStep(0.05);
	line_height_->setDecimals(2);
	grid->addWidget(line_height_, row++, 0, 1, 2);

	connect(opacity_, &QSlider::valueChanged, this, [this](int v) {
		opacity_lbl_->setText(QString("%1%").arg(v));
		if (!syncing_)
			emit opacityEdited(v);
	});
	connect(line_height_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double v) {
		if (!syncing_)
			emit lineHeightEdited(v);
	});
}

void PositionPopover::emitGeometry()
{
	if (syncing_)
		return;
	emit geometryEdited(x_->value(), y_->value(), w_->value(), h_->value());
}

void PositionPopover::setLayer(const Layer &layer)
{
	syncing_ = true;
	x_->setValue(static_cast<int>(std::lround(layer.rect.x)));
	y_->setValue(static_cast<int>(std::lround(layer.rect.y)));
	w_->setValue(static_cast<int>(std::lround(layer.rect.width)));
	h_->setValue(static_cast<int>(std::lround(layer.rect.height)));
	const int op = std::clamp(static_cast<int>(std::lround(layer.opacity * 100.0)), 0, 100);
	opacity_->setValue(op);
	opacity_lbl_->setText(QString("%1%").arg(op));
	line_height_->setValue(layer.style.line_height);
	syncing_ = false;
}

void PositionPopover::popupBelow(QWidget *anchor)
{
	adjustSize();
	QPoint pos = anchor->mapToGlobal(QPoint(anchor->width() - width(), anchor->height() + 4));
	if (const QScreen *screen = anchor->screen()) {
		const QRect avail = screen->availableGeometry();
		pos.setX(std::clamp(pos.x(), avail.left(), avail.right() - width()));
		if (pos.y() + height() > avail.bottom())
			pos.setY(anchor->mapToGlobal(QPoint(0, 0)).y() - height() - 4);
	}
	move(pos);
	show();
}

} // namespace mdfx
