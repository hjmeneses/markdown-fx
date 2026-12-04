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

#include "context-toolbar.hpp"

#include "card-button.hpp"
#include "font-picker.hpp"
#include "position-popover.hpp"

#include <obs-module.h>

#include <QButtonGroup>
#include <QColorDialog>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QPainter>
#include <QPainterPath>
#include <QResizeEvent>
#include <QSpinBox>

#include <algorithm>

namespace mdfx {
namespace {

QString T(const char *key)
{
	return QString::fromUtf8(obs_module_text(key));
}

// Alignment glyph: four lines aligned left / center / right, or full width (justify).
QIcon align_icon(Qt::Alignment a)
{
	const bool justify = (a & Qt::AlignJustify) == Qt::AlignJustify;
	QPixmap pm(18 * 2, 18 * 2);
	pm.setDevicePixelRatio(2.0);
	pm.fill(Qt::transparent);
	QPainter p(&pm);
	p.setRenderHint(QPainter::Antialiasing);
	QPen pen(theme::kText, 1.8, Qt::SolidLine, Qt::RoundCap);
	p.setPen(pen);
	const double widths[] = {12, 8, 12, 6};
	for (int i = 0; i < 4; ++i) {
		// justify: every line full width except the last, like a justified paragraph
		const double w = justify ? (i < 3 ? 12.0 : 7.0) : widths[i];
		double x0 = 3;
		if (a & Qt::AlignHCenter)
			x0 = 9 - w / 2;
		else if (a & Qt::AlignRight)
			x0 = 15 - w;
		const double y = 4.5 + i * 3.2;
		p.drawLine(QPointF(x0, y), QPointF(x0 + w, y));
	}
	return QIcon(pm);
}

QToolButton *tool(const QString &text, const QString &tip, QWidget *parent, bool checkable = false)
{
	auto *b = new QToolButton(parent);
	b->setObjectName("mdfxBarBtn");
	b->setText(text);
	b->setToolTip(tip);
	b->setCheckable(checkable);
	b->setCursor(Qt::PointingHandCursor);
	b->setAutoRaise(true);
	return b;
}

QFrame *divider(QWidget *parent)
{
	auto *d = new QFrame(parent);
	d->setObjectName("mdfxBarDivider");
	d->setFixedSize(1, 20);
	return d;
}

} // namespace

/* --------------------------------------------------------------- ColorSwatch */

ColorSwatch::ColorSwatch(QWidget *parent) : QToolButton(parent)
{
	setObjectName("mdfxSwatch");
	setCursor(Qt::PointingHandCursor);
	setFixedSize(28, 28);
	setAutoRaise(true);
}

void ColorSwatch::setColor(const QColor &c)
{
	color_ = c;
	setToolTip(c.name(QColor::HexArgb).toUpper());
	update();
}

void ColorSwatch::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing);
	const QRectF r = QRectF(rect()).adjusted(4, 4, -4, -4);

	// checkerboard under translucent colors
	if (color_.alpha() < 255) {
		p.save();
		QPainterPath clip;
		clip.addEllipse(r);
		p.setClipPath(clip);
		for (int y = 0; y < height(); y += 5)
			for (int x = 0; x < width(); x += 5)
				p.fillRect(x, y, 5, 5,
					   ((x + y) / 5) % 2 ? QColor(200, 200, 200) : QColor(255, 255, 255));
		p.restore();
	}
	p.setBrush(color_);
	p.setPen(QPen(underMouse() ? theme::kBorderHover.lighter() : QColor(255, 255, 255, 90), 1.5));
	p.drawEllipse(r);
}

/* ------------------------------------------------------------ ContextToolbar */

ContextToolbar::ContextToolbar(QWidget *parent) : QFrame(parent)
{
	setObjectName("mdfxContextBar");

	grid_ = new QGridLayout(this);
	grid_->setContentsMargins(8, 4, 8, 4);
	grid_->setHorizontalSpacing(4);
	grid_->setVerticalSpacing(2);
	// The bar may be narrower than one row: resizeEvent() moves the second group under the first.
	grid_->setSizeConstraint(QLayout::SetNoConstraint);
	group_a_ = new QWidget(this);
	group_b_ = new QWidget(this);
	auto *rowA = new QHBoxLayout(group_a_);
	auto *rowB = new QHBoxLayout(group_b_);
	for (auto *r : {rowA, rowB}) {
		r->setContentsMargins(0, 0, 0, 0);
		r->setSpacing(4);
	}

	font_ = new FontPicker(this);
	font_->setMaximumWidth(200);
	rowA->addWidget(font_, 1);

	size_ = new QSpinBox(this);
	size_->setObjectName("mdfxSizeSpin");
	size_->setRange(8, 256);
	size_->setToolTip(T("Dock.FontSize"));
	size_->setKeyboardTracking(false);
	size_->setFixedWidth(58);
	rowA->addWidget(size_);

	color_ = new ColorSwatch(this);
	rowA->addWidget(color_);

	rowA->addWidget(divider(this));

	bold_ = tool("B", T("Dock.Bold"), this, true);
	QFont bf = bold_->font();
	bf.setBold(true);
	bold_->setFont(bf);
	italic_ = tool("I", T("Dock.Italic"), this, true);
	QFont itf = italic_->font();
	itf.setItalic(true);
	itf.setBold(true);
	italic_->setFont(itf);
	rowA->addWidget(bold_);
	rowA->addWidget(italic_);

	divider_ab_ = divider(this);
	rowB->addWidget(divider_ab_);

	align_left_ = tool(QString(), T("Source.Align.Left"), this, true);
	align_center_ = tool(QString(), T("Source.Align.Center"), this, true);
	align_right_ = tool(QString(), T("Source.Align.Right"), this, true);
	align_left_->setIcon(align_icon(Qt::AlignLeft));
	align_center_->setIcon(align_icon(Qt::AlignHCenter));
	align_right_->setIcon(align_icon(Qt::AlignRight));
	align_justify_ = tool(QString(), T("Source.Align.Justify"), this, true);
	align_justify_->setIcon(align_icon(Qt::AlignJustify));
	auto *alignGroup = new QButtonGroup(this);
	alignGroup->setExclusive(true);
	for (auto *b : {align_left_, align_center_, align_right_, align_justify_}) {
		alignGroup->addButton(b);
		rowB->addWidget(b);
	}

	rowB->addWidget(divider(this));

	effects_ = tool(T("Dock.Effects"), T("Dock.EffectsTip"), this, true);
	QFont ef = effects_->font();
	ef.setBold(true);
	effects_->setFont(ef);
	rowB->addWidget(effects_);

	rowB->addStretch(1);

	position_ = tool(T("Dock.Position"), T("Dock.PositionTip"), this);
	code_ = tool("</>", T("Dock.EditMarkdown"), this);
	code_->setFont(QFont(QStringList{"Cascadia Code", "Consolas"}, effects_->font().pointSize()));
	rowB->addWidget(position_);
	rowB->addWidget(code_);

	popover_ = new PositionPopover(this);
	popover_->hide();

	arrange(false);

	// Signals
	connect(font_, &FontPicker::familyChosen, this, &ContextToolbar::fontChosen);
	connect(size_, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int v) {
		if (!syncing_)
			emit sizeEdited(v);
	});
	connect(color_, &QToolButton::clicked, this, [this] {
		const QColor chosen = QColorDialog::getColor(color_->color(), window(), T("Source.Color"),
							     QColorDialog::ShowAlphaChannel);
		if (chosen.isValid() && chosen != color_->color()) {
			color_->setColor(chosen);
			emit colorChosen(chosen);
		}
	});
	connect(bold_, &QToolButton::toggled, this, [this](bool on) {
		if (!syncing_)
			emit boldToggled(on);
	});
	connect(italic_, &QToolButton::toggled, this, [this](bool on) {
		if (!syncing_)
			emit italicToggled(on);
	});
	connect(align_left_, &QToolButton::clicked, this, [this] { emit alignChosen("left"); });
	connect(align_center_, &QToolButton::clicked, this, [this] { emit alignChosen("center"); });
	connect(align_right_, &QToolButton::clicked, this, [this] { emit alignChosen("right"); });
	connect(align_justify_, &QToolButton::clicked, this, [this] { emit alignChosen("justify"); });
	connect(effects_, &QToolButton::clicked, this, &ContextToolbar::effectsClicked);
	connect(code_, &QToolButton::clicked, this, &ContextToolbar::markdownClicked);
	connect(position_, &QToolButton::clicked, this, [this] { popover_->popupBelow(position_); });
	connect(popover_, &PositionPopover::geometryEdited, this, &ContextToolbar::geometryEdited);
	connect(popover_, &PositionPopover::opacityEdited, this, &ContextToolbar::opacityEdited);
	connect(popover_, &PositionPopover::lineHeightEdited, this, &ContextToolbar::lineHeightEdited);
}

void ContextToolbar::setLayer(const Layer &layer)
{
	syncing_ = true;
	font_->setFamily(QString::fromStdString(layer.style.font_family));
	size_->setValue(layer.style.font_size);
	const auto &c = layer.style.foreground;
	color_->setColor(QColor(c.r, c.g, c.b, c.a));
	bold_->setChecked(layer.style.font_weight >= 600);
	italic_->setChecked(layer.style.italic);
	align_left_->setChecked(layer.style.align == "left");
	align_center_->setChecked(layer.style.align == "center");
	align_right_->setChecked(layer.style.align == "right");
	align_justify_->setChecked(layer.style.align == "justify");
	popover_->setLayer(layer);
	syncing_ = false;
}

void ContextToolbar::arrange(bool stacked)
{
	stacked_ = stacked;
	grid_->removeWidget(group_a_);
	grid_->removeWidget(group_b_);
	if (stacked) {
		grid_->addWidget(group_a_, 0, 0);
		grid_->addWidget(group_b_, 1, 0);
	} else {
		grid_->addWidget(group_a_, 0, 0);
		grid_->addWidget(group_b_, 0, 1);
	}
	divider_ab_->setVisible(!stacked);
	setMinimumWidth(std::max(group_a_->minimumSizeHint().width(), group_b_->minimumSizeHint().width()) + 16);
}

void ContextToolbar::resizeEvent(QResizeEvent *event)
{
	QFrame::resizeEvent(event);
	const int one_row = group_a_->sizeHint().width() + group_b_->sizeHint().width() + 24;
	const bool stacked = width() < one_row;
	if (stacked != stacked_)
		arrange(stacked);
}

void ContextToolbar::setEffectsActive(bool active)
{
	effects_->setChecked(active);
}

} // namespace mdfx
