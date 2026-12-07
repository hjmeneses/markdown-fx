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

#include "anim-panel.hpp"

#include "dock/widgets/card-button.hpp"
#include "dock/widgets/fx-preview.hpp"

#include <obs-module.h>

#include <QButtonGroup>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QScrollArea>
#include <QSlider>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace mdfx {
namespace {

QString T(const char *key)
{
	return QString::fromUtf8(obs_module_text(key));
}

const char *kind_key(AnimKind k)
{
	switch (k) {
	case AnimKind::None:
		return "Dock.Anim.None";
	case AnimKind::Fade:
		return "Dock.Anim.Fade";
	case AnimKind::Rise:
		return "Dock.Anim.Rise";
	case AnimKind::Drop:
		return "Dock.Anim.Drop";
	case AnimKind::SlideLeft:
		return "Dock.Anim.SlideLeft";
	case AnimKind::SlideRight:
		return "Dock.Anim.SlideRight";
	case AnimKind::Pop:
		return "Dock.Anim.Pop";
	case AnimKind::Zoom:
		return "Dock.Anim.Zoom";
	case AnimKind::Wipe:
		return "Dock.Anim.Wipe";
	case AnimKind::Blur:
		return "Dock.Anim.Blur";
	case AnimKind::Type:
		return "Dock.Anim.Type";
	}
	return "";
}

constexpr std::array<const char *, kAnimUnitCount> kUnitKeys = {"Dock.Anim.ByLayer", "Dock.Anim.ByLine",
								"Dock.Anim.ByWord", "Dock.Anim.ByLetter"};

// The card plays its animation as on a 400 x 160 layer, scaled down to the card
constexpr double kCardLayerW = 400.0;
constexpr double kCardLayerH = 160.0;
constexpr double kCardAnimSec = 0.9;
constexpr double kCardLoopSec = 1.9; // animation, then a pause in the final state

QFont card_font(const QRectF &area)
{
	QFont f = font_for_family(QStringLiteral("Segoe UI"), 800, false);
	f.setPixelSize(std::max(8, static_cast<int>(area.height() * 0.5)));
	return f;
}

// "Ag" in the card with a pose: moved, scaled, faded, wiped; the blur is drawn as soft copies.
// text / area: one letter in its own box when the card shows an animation by letter.
void paint_posed_ag(QPainter &p, const QRectF &area, const LayerPose &pose, const QString &text = QStringLiteral("Ag"),
		    double scale_ref = 0.0)
{
	const double s = (scale_ref > 0.0 ? scale_ref : area.width()) / kCardLayerW;
	const QFont f = card_font(scale_ref > 0.0 ? QRectF(0.0, 0.0, scale_ref, area.height()) : area);

	p.save();
	QRectF clip = area;
	clip.setWidth(area.width() * std::clamp(static_cast<double>(pose.reveal), 0.0, 1.0));
	p.setClipRect(clip);
	p.translate(area.center().x() + pose.tx * s, area.center().y() + pose.ty * s);
	p.scale(pose.scale, pose.scale);
	p.setFont(f);
	p.setPen(theme::kText);
	const QRectF box(-area.width() * 0.5, -area.height() * 0.5, area.width(), area.height());
	const double alpha = std::clamp(static_cast<double>(pose.alpha), 0.0, 1.0);
	const double blur = pose.blur * s;
	if (blur < 0.3) {
		p.setOpacity(alpha);
		p.drawText(box, Qt::AlignCenter, text);
	} else {
		p.setOpacity(alpha * 0.22);
		for (int i = 0; i < 8; ++i) {
			const double a = i * 0.7853981633974483; // pi / 4
			p.drawText(box.translated(std::cos(a) * blur, std::sin(a) * blur), Qt::AlignCenter, text);
		}
		p.setOpacity(alpha * 0.3);
		p.drawText(box, Qt::AlignCenter, text);
	}
	p.restore();
}

// The card's animation at time t: the whole "Ag", or "A" and "g" each with its own pose
void paint_card_anim(QPainter &p, const QRectF &area, const LayerAnim &a, bool entering, double t)
{
	// "Ag" is one word: by line or word it moves whole; the typewriter always shows its keys
	if (anim_effective_unit(a) != AnimUnit::Letter && a.kind != AnimKind::Type) {
		paint_posed_ag(p, area, anim_pose(a, entering, t, kCardLayerW, kCardLayerH));
		return;
	}
	const QFontMetricsF fm(card_font(area));
	const double wa = fm.horizontalAdvance(QStringLiteral("A"));
	const double wg = fm.horizontalAdvance(QStringLiteral("g"));
	const double x = area.center().x() - (wa + wg) * 0.5;
	const QRectF ra(x, area.y(), wa, area.height());
	const QRectF rg(x + wa, area.y(), wg, area.height());
	const double cw = kCardLayerW * wa / area.width();
	paint_posed_ag(p, ra, anim_unit_pose(a, entering, t, 0, 2, cw, kCardLayerH), QStringLiteral("A"), area.width());
	paint_posed_ag(p, rg, anim_unit_pose(a, entering, t, 1, 2, cw, kCardLayerH), QStringLiteral("g"), area.width());
}

} // namespace

AnimPanel::AnimPanel(QWidget *parent) : QWidget(parent)
{
	auto *outer = new QVBoxLayout(this);
	outer->setContentsMargins(0, 0, 0, 0);
	auto *scroll = new QScrollArea(this);
	scroll->setWidgetResizable(true);
	scroll->setFrameShape(QFrame::NoFrame);
	scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	outer->addWidget(scroll);

	auto *body = new QWidget(scroll);
	auto *col = new QVBoxLayout(body);
	col->setContentsMargins(10, 10, 10, 12);
	col->setSpacing(8);

	// Entrada | Salida
	auto *sides = new QFrame(body);
	sides->setObjectName("mdfxSideTabs");
	auto *sl = new QHBoxLayout(sides);
	sl->setContentsMargins(3, 3, 3, 3);
	sl->setSpacing(2);
	auto *group = new QButtonGroup(this);
	group->setExclusive(true);
	tab_in_ = new QToolButton(sides);
	tab_in_->setText(T("Dock.Anim.In"));
	tab_out_ = new QToolButton(sides);
	tab_out_->setText(T("Dock.Anim.Out"));
	for (auto *b : {tab_in_, tab_out_}) {
		b->setObjectName("mdfxSideTab");
		b->setCheckable(true);
		b->setCursor(Qt::PointingHandCursor);
		b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		group->addButton(b);
		sl->addWidget(b);
	}
	tab_in_->setChecked(true);
	col->addWidget(sides);

	auto *grid = new QGridLayout();
	grid->setSpacing(8);
	for (int i = 0; i < kAnimKindCount; ++i) {
		const auto kind = static_cast<AnimKind>(i);
		auto *card = new CardButton(
			T(kind_key(kind)),
			[this, kind](QPainter &p, const QRectF &area, bool hovered) {
				if (kind == AnimKind::None) {
					p.save();
					p.setOpacity(0.45);
					paint_posed_ag(p, area, LayerPose{});
					p.restore();
					return;
				}
				// Still: a moment early in the animation, which shows its movement. Hovered: it plays.
				LayerAnim a{kind, kCardAnimSec, 0.0, current().unit};
				double t = entering_ ? 0.2 : 0.55;
				if (hovered) {
					const double loop = std::fmod(hover_clock_.elapsed() / 1000.0, kCardLoopSec);
					t = loop - 0.15;
				}
				paint_card_anim(p, area, a, entering_, t);
			},
			body);
		card->setCheckable(true);
		card->setAspect(0.8);
		connect(card, &CardButton::clicked, this, [this, kind] {
			if (!enabled_)
				return;
			current().kind = kind;
			// The typewriter types letters unless told otherwise
			if (kind == AnimKind::Type && current().unit == AnimUnit::Layer)
				current().unit = AnimUnit::Letter;
			sync();
			emit animEdited(in_, out_, true);
		});
		grid->addWidget(card, i / 3, i % 3);
		cards_[static_cast<size_t>(i)] = card;
	}
	col->addLayout(grid);

	controls_ = new QWidget(body);
	controls_->setObjectName("mdfxSliderBox");
	auto *cl = new QVBoxLayout(controls_);
	cl->setContentsMargins(10, 8, 10, 10);
	cl->setSpacing(6);

	// Por: capa | línea | palabra | letra
	// The label on its own line and buttons that share whatever width there is: the row must never
	// be wider than the panel (it would widen the whole page and push the cards off the right edge)
	auto *by_row = new QWidget(controls_);
	auto *bh = new QVBoxLayout(by_row);
	bh->setContentsMargins(0, 0, 0, 4);
	bh->setSpacing(4);
	auto *by_label = new QLabel(T("Dock.Anim.By"), by_row);
	bh->addWidget(by_label);
	auto *units = new QFrame(by_row);
	units->setObjectName("mdfxSideTabs");
	auto *ul = new QHBoxLayout(units);
	ul->setContentsMargins(1, 2, 1, 2);
	ul->setSpacing(1);
	auto *ugroup = new QButtonGroup(this);
	ugroup->setExclusive(true);
	for (int i = 0; i < kAnimUnitCount; ++i) {
		auto *b = new QToolButton(units);
		b->setObjectName("mdfxUnitTab"); // a side tab with less padding: four words in a narrow panel
		b->setText(T(kUnitKeys[static_cast<size_t>(i)]));
		b->setCheckable(true);
		b->setCursor(Qt::PointingHandCursor);
		b->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
		b->setMinimumWidth(0);
		ugroup->addButton(b);
		ul->addWidget(b);
		const auto unit = static_cast<AnimUnit>(i);
		connect(b, &QToolButton::clicked, this, [this, unit] {
			if (!enabled_ || current().unit == unit)
				return;
			current().unit = unit;
			sync();
			for (auto *c : cards_)
				c->update(); // the cards show the new unit
			emit animEdited(in_, out_, true);
		});
		units_[static_cast<size_t>(i)] = b;
	}
	bh->addWidget(units);
	cl->addWidget(by_row);

	duration_ = makeRow(controls_, T("Dock.Anim.Duration")); // 0.1 .. 5.0 s
	duration_.slider->setRange(1, 50);
	delay_ = makeRow(controls_, T("Dock.Anim.Delay")); // 0.0 .. 5.0 s
	delay_.slider->setRange(0, 50);
	cl->addWidget(duration_.row);
	cl->addWidget(delay_.row);
	col->addWidget(controls_);

	play_ = new QToolButton(body);
	play_->setObjectName("mdfxPrimaryBtn");
	play_->setToolButtonStyle(Qt::ToolButtonTextOnly);
	play_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
	play_->setCursor(Qt::PointingHandCursor);
	col->addWidget(play_);

	play_source_ = new QToolButton(body);
	play_source_->setToolButtonStyle(Qt::ToolButtonTextOnly);
	play_source_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
	play_source_->setCursor(Qt::PointingHandCursor);
	play_source_->setToolTip(T("Dock.Anim.PlaySourceTip"));
	col->addWidget(play_source_);

	hint_ = new QLabel(body);
	hint_->setObjectName("mdfxHint");
	hint_->setWordWrap(true);
	col->addWidget(hint_);
	col->addStretch(1);

	scroll->setWidget(body);

	connect(tab_in_, &QToolButton::clicked, this, [this] { showSide(true); });
	connect(tab_out_, &QToolButton::clicked, this, [this] { showSide(false); });
	connect(play_, &QToolButton::clicked, this, [this] { emit previewRequested(entering_); });
	connect(play_source_, &QToolButton::clicked, this, [this] { emit sourcePlayRequested(entering_); });

	auto onSlider = [this] {
		if (syncing_ || !enabled_)
			return;
		current().duration = duration_.slider->value() / 10.0;
		current().delay = delay_.slider->value() / 10.0;
		sync();
		emit animEdited(in_, out_, false);
	};
	connect(duration_.slider, &QSlider::valueChanged, this, onSlider);
	connect(delay_.slider, &QSlider::valueChanged, this, onSlider);

	// Only the card under the mouse is repainted, and only while the panel is on screen
	hover_clock_.start();
	hover_timer_.setInterval(33);
	connect(&hover_timer_, &QTimer::timeout, this, [this] {
		if (!isVisible())
			return;
		for (auto *c : cards_) {
			if (c->underMouse())
				c->update();
		}
	});
	hover_timer_.start();

	setAnims(LayerAnim{}, LayerAnim{}, false);
}

AnimPanel::SliderRow AnimPanel::makeRow(QWidget *parent, const QString &label)
{
	SliderRow r;
	r.row = new QWidget(parent);
	auto *h = new QHBoxLayout(r.row);
	h->setContentsMargins(0, 0, 0, 0);
	h->setSpacing(8);
	auto *name = new QLabel(label, r.row);
	name->setMinimumWidth(70);
	r.slider = new QSlider(Qt::Horizontal, r.row);
	r.value = new QLabel(r.row);
	r.value->setMinimumWidth(40);
	r.value->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
	h->addWidget(name);
	h->addWidget(r.slider, 1);
	h->addWidget(r.value);
	return r;
}

void AnimPanel::setAnims(const LayerAnim &in, const LayerAnim &out, bool enabled)
{
	in_ = in;
	out_ = out;
	enabled_ = enabled;
	sync();
}

void AnimPanel::showSide(bool entering)
{
	entering_ = entering;
	sync();
	for (auto *c : cards_)
		c->update(); // the still frame differs between entrance and exit (and the unit between them)
}

void AnimPanel::sync()
{
	syncing_ = true;
	tab_in_->setChecked(entering_);
	tab_out_->setChecked(!entering_);

	const LayerAnim &a = current();
	for (int i = 0; i < kAnimKindCount; ++i) {
		cards_[static_cast<size_t>(i)]->setChecked(static_cast<int>(a.kind) == i);
		cards_[static_cast<size_t>(i)]->setEnabled(enabled_);
	}

	controls_->setVisible(enabled_ && a.active());
	for (int i = 0; i < kAnimUnitCount; ++i)
		units_[static_cast<size_t>(i)]->setChecked(static_cast<int>(anim_effective_unit(a)) == i);
	duration_.slider->setValue(static_cast<int>(std::lround(a.duration * 10.0)));
	delay_.slider->setValue(static_cast<int>(std::lround(a.delay * 10.0)));
	duration_.value->setText(QString::number(a.duration, 'f', 1) + " s");
	delay_.value->setText(QString::number(a.delay, 'f', 1) + " s");

	play_->setText(QStringLiteral("▶  ") + T(entering_ ? "Dock.Anim.PlayIn" : "Dock.Anim.PlayOut"));
	play_->setEnabled(enabled_);
	play_source_->setText(T(entering_ ? "Dock.Anim.PlaySourceIn" : "Dock.Anim.PlaySourceOut"));
	play_source_->setEnabled(enabled_);

	hint_->setText(!enabled_ ? T("Dock.Anim.HintNoLayer")
				 : T(entering_ ? "Dock.Anim.HintIn" : "Dock.Anim.HintOut"));
	syncing_ = false;
}

} // namespace mdfx
