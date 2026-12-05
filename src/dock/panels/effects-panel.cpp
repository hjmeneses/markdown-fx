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

#include "effects-panel.hpp"

#include "dock/widgets/card-button.hpp"
#include "dock/widgets/context-toolbar.hpp"
#include "dock/widgets/fx-preview.hpp"

#include <obs-module.h>

#include <QColorDialog>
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

using Card = EffectsPanel::Card;

const char *card_key(Card c)
{
	switch (c) {
	case EffectsPanel::None:
		return "Dock.Fx.None";
	case EffectsPanel::Wavy:
		return "Dock.Fx.Wavy";
	case EffectsPanel::Glitch:
		return "Dock.Fx.Glitch";
	case EffectsPanel::Rainbow:
		return "Dock.Fx.Rainbow";
	case EffectsPanel::Aurora:
		return "Dock.Fx.Aurora";
	case EffectsPanel::Crystal:
		return "Dock.Fx.Crystal";
	case EffectsPanel::Gradient:
		return "Dock.Fx.Gradient";
	case EffectsPanel::Hollow:
		return "Dock.Fx.Hollow";
	case EffectsPanel::Pulse:
		return "Dock.Fx.Pulse";
	case EffectsPanel::Echo:
		return "Dock.Fx.Echo";
	case EffectsPanel::Glow:
		return "Dock.Fx.Glow";
	case EffectsPanel::Neon:
		return "Dock.Fx.Neon";
	case EffectsPanel::Flare:
		return "Dock.Fx.Flare";
	case EffectsPanel::Trace:
		return "Dock.Fx.Trace";
	case EffectsPanel::Lift:
		return "Dock.Fx.Lift";
	case EffectsPanel::Pill:
		return "Dock.Fx.Pill";
	case EffectsPanel::Glass:
		return "Dock.Fx.Glass";
	case EffectsPanel::Squircle:
		return "Dock.Fx.Squircle";
	default:
		return "";
	}
}

constexpr Card kEffectCards[] = {EffectsPanel::Wavy,   EffectsPanel::Glitch,  EffectsPanel::Rainbow,
				 EffectsPanel::Aurora, EffectsPanel::Crystal, EffectsPanel::Gradient,
				 EffectsPanel::Hollow, EffectsPanel::Pulse,   EffectsPanel::Echo,
				 EffectsPanel::Glow,   EffectsPanel::Neon,    EffectsPanel::Flare,
				 EffectsPanel::Trace,  EffectsPanel::Lift,    EffectsPanel::Pill,
				 EffectsPanel::Glass,  EffectsPanel::Squircle};

void paint_ag(QPainter &p, const QRectF &area, Card c)
{
	StyledText st;
	st.text = "Ag";
	st.font = font_for_family("Segoe UI", 800, false);
	st.wavy = c == EffectsPanel::Wavy;
	st.glitch = c == EffectsPanel::Glitch;
	st.color = c == EffectsPanel::Rainbow    ? ColorFx::Rainbow
		   : c == EffectsPanel::Aurora   ? ColorFx::Aurora
		   : c == EffectsPanel::Crystal  ? ColorFx::Crystal
		   : c == EffectsPanel::Gradient ? ColorFx::Gradient
						 : ColorFx::None;
	st.hollow = c == EffectsPanel::Hollow;
	st.pulse = c == EffectsPanel::Pulse;
	st.echo = c == EffectsPanel::Echo;
	st.glow = c == EffectsPanel::Glow;
	st.neon = c == EffectsPanel::Neon;
	st.flare = c == EffectsPanel::Flare;
	st.trace = c == EffectsPanel::Trace;
	st.lift = c == EffectsPanel::Lift;
	st.backdrop = c == EffectsPanel::Pill       ? BackdropFx::Pill
		      : c == EffectsPanel::Glass    ? BackdropFx::Glass
		      : c == EffectsPanel::Squircle ? BackdropFx::Squircle
						    : BackdropFx::None;
	if (c == EffectsPanel::None)
		st.fill = QColor(200, 202, 212);
	if (c == EffectsPanel::Neon)
		st.fill = QColor(255, 79, 216);
	if (c == EffectsPanel::Echo)
		st.fill = QColor(255, 196, 0);
	const double m = area.height() * (st.backdrop != BackdropFx::None ? 0.3 : 0.2);
	paint_styled_text(p, area.adjusted(m, m, -m, -m), st);
}

QColor rgba_to_qcolor(uint32_t c)
{
	return QColor((c >> 24) & 0xFF, (c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF);
}

uint32_t qcolor_to_rgba(const QColor &c)
{
	return (static_cast<uint32_t>(c.red()) << 24) | (static_cast<uint32_t>(c.green()) << 16) |
	       (static_cast<uint32_t>(c.blue()) << 8) | static_cast<uint32_t>(c.alpha());
}

} // namespace

EffectsPanel::EffectsPanel(QWidget *parent) : QWidget(parent)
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

	auto *hdr = new QLabel(T("Dock.Section.Fx").toUpper(), body);
	hdr->setObjectName("mdfxSectionLabel");
	col->addWidget(hdr);

	auto *grid = new QGridLayout();
	grid->setSpacing(8);
	for (int i = 0; i < CardCount; ++i) {
		const auto c = static_cast<Card>(i);
		auto *card = new CardButton(
			T(card_key(c)), [c](QPainter &p, const QRectF &area, bool) { paint_ag(p, area, c); }, body);
		card->setCheckable(true);
		card->setAspect(0.8);
		connect(card, &CardButton::clicked, this, [this, c] { onCardClicked(c); });
		grid->addWidget(card, i / 3, i % 3);
		cards_[static_cast<size_t>(i)] = card;
	}
	col->addLayout(grid);

	hint_ = new QLabel(body);
	hint_->setObjectName("mdfxHint");
	hint_->setWordWrap(true);
	col->addWidget(hint_);

	sliders_box_ = new QWidget(body);
	sliders_box_->setObjectName("mdfxSliderBox");
	auto *sl = new QVBoxLayout(sliders_box_);
	sl->setContentsMargins(10, 8, 10, 10);
	sl->setSpacing(6);
	focus_title_ = new QLabel(sliders_box_);
	focus_title_->setObjectName("mdfxSliderTitle");
	sl->addWidget(focus_title_);

	amp_ = makeRow(T("Dock.Fx.Amplitude"), 0, 64);             // px
	freq_ = makeRow(T("Dock.Fx.Frequency"), 0, 40);            // 0.0 .. 4.0
	speed_ = makeRow(T("Dock.Fx.Speed"), 0, 300);              // 0.00 .. 3.00 cycles/s
	glow_ = makeRow(T("Dock.Fx.GlowAmt"), 0, 100);             // 0.00 .. 1.00
	glitch_ = makeRow(T("Dock.Fx.Intensity"), 0, 100);         // 0.00 .. 1.00
	stroke_ = makeRow(T("Dock.Fx.Stroke"), 1, 24);             // 0.5 .. 12 px
	echo_ = makeRow(T("Dock.Fx.Distance"), 1, 64);             // px
	shadow_ = makeRow(T("Dock.Fx.Shadow"), 0, 100);            // 0.00 .. 1.00
	blur_ = makeRow(T("Dock.Fx.Blur"), 0, 40);                 // scene px
	refraction_ = makeRow(T("Dock.Fx.Refraction"), -100, 100); // scene px
	flare_ = makeRow(T("Dock.Fx.FlareAmt"), 0, 100);           // 0.00 .. 1.00
	trail_ = makeRow(T("Dock.Fx.Trail"), 5, 100);              // 0.05 .. 1.00

	bg_row_ = new QWidget(sliders_box_);
	auto *bgl = new QHBoxLayout(bg_row_);
	bgl->setContentsMargins(0, 0, 0, 0);
	bgl->setSpacing(8);
	auto *bgName = new QLabel(T("Dock.Fx.BgColor"), bg_row_);
	bgName->setMinimumWidth(78);
	bg_swatch_ = new ColorSwatch(bg_row_);
	bgl->addWidget(bgName);
	bgl->addWidget(bg_swatch_);
	bgl->addStretch(1);
	bg_alpha_ = makeRow(T("Dock.Fx.BgOpacity"), 0, 100);

	grad_row_ = new QWidget(sliders_box_);
	auto *gl = new QHBoxLayout(grad_row_);
	gl->setContentsMargins(0, 0, 0, 0);
	gl->setSpacing(4);
	auto *gradName = new QLabel(T("Dock.Fx.Colors"), grad_row_);
	gradName->setMinimumWidth(78);
	gl->addWidget(gradName);
	for (auto &sw : grad_swatches_) {
		sw = new ColorSwatch(grad_row_);
		sw->setFixedSize(24, 24);
		gl->addWidget(sw);
	}
	grad_remove_ = new QToolButton(grad_row_);
	grad_remove_->setText(QStringLiteral("−"));
	grad_remove_->setToolTip(T("Dock.Fx.RemoveColor"));
	grad_add_ = new QToolButton(grad_row_);
	grad_add_->setText(QStringLiteral("+"));
	grad_add_->setToolTip(T("Dock.Fx.AddColor"));
	for (auto *b : {grad_remove_, grad_add_}) {
		b->setFixedSize(22, 22); // compact: the row must fit with 4 stops in a narrow dock
		b->setAutoRaise(true);
		b->setStyleSheet(QStringLiteral("padding: 0px;")); // the dock's padding would hide the sign
		gl->addWidget(b);
	}
	gl->addStretch(1);
	angle_ = makeRow(T("Dock.Fx.Angle"), 0, 360);  // degrees
	flow_ = makeRow(T("Dock.Fx.Flow"), -200, 200); // -2.00 .. 2.00 cycles/s

	sl->addWidget(bg_row_);
	sl->addWidget(grad_row_);
	for (auto *r : {&amp_, &freq_, &glitch_, &stroke_, &echo_, &glow_, &shadow_, &bg_alpha_, &blur_, &refraction_,
			&flare_, &trail_, &angle_, &flow_, &speed_})
		sl->addWidget(r->row);
	col->addWidget(sliders_box_);
	col->addStretch(1);

	scroll->setWidget(body);

	auto onSlider = [this] {
		if (syncing_)
			return;
		fx_.amplitude = static_cast<float>(amp_.slider->value());
		fx_.frequency = static_cast<float>(freq_.slider->value()) / 10.0f;
		fx_.speed = static_cast<float>(speed_.slider->value()) / 100.0f;
		fx_.glow = static_cast<float>(glow_.slider->value()) / 100.0f;
		fx_.glitch = static_cast<float>(glitch_.slider->value()) / 100.0f;
		fx_.stroke = static_cast<float>(stroke_.slider->value()) / 2.0f;
		fx_.echo = static_cast<float>(echo_.slider->value());
		fx_.shadow = static_cast<float>(shadow_.slider->value()) / 100.0f;
		fx_.blur = static_cast<float>(blur_.slider->value());
		fx_.refraction = static_cast<float>(refraction_.slider->value());
		fx_.flare = static_cast<float>(flare_.slider->value()) / 100.0f;
		fx_.trail = static_cast<float>(trail_.slider->value()) / 100.0f;
		fx_.angle = static_cast<float>(angle_.slider->value());
		fx_.flow = static_cast<float>(flow_.slider->value()) / 100.0f;
		QColor bg = rgba_to_qcolor(fx_.bg);
		bg.setAlpha(std::clamp(static_cast<int>(std::lround(bg_alpha_.slider->value() * 2.55)), 0, 255));
		fx_.bg = qcolor_to_rgba(bg);
		syncSliders();
		emit fxEdited(fx_, false);
	};
	for (auto *r : {&amp_, &freq_, &speed_, &glow_, &glitch_, &stroke_, &echo_, &shadow_, &bg_alpha_, &blur_,
			&refraction_, &flare_, &trail_, &angle_, &flow_})
		connect(r->slider, &QSlider::valueChanged, this, onSlider);

	for (int i = 0; i < 4; ++i) {
		connect(grad_swatches_[i], &QToolButton::clicked, this, [this, i] {
			const QColor picked = QColorDialog::getColor(rgba_to_qcolor(fx_.colors[i]), this,
								     T("Dock.Fx.Colors"),
								     QColorDialog::ShowAlphaChannel);
			if (!picked.isValid())
				return;
			fx_.colors[i] = qcolor_to_rgba(picked);
			syncSliders();
			emit fxEdited(fx_, true);
		});
	}
	connect(grad_add_, &QToolButton::clicked, this, [this] {
		if (fx_.color_count >= 4)
			return;
		// the new stop starts as the last one; the user picks its color
		fx_.colors[fx_.color_count] = fx_.colors[fx_.color_count - 1];
		++fx_.color_count;
		syncSliders();
		emit fxEdited(fx_, true);
	});
	connect(grad_remove_, &QToolButton::clicked, this, [this] {
		if (fx_.color_count <= 2)
			return;
		--fx_.color_count;
		for (int i = fx_.color_count; i < 4; ++i)
			fx_.colors[i] = fx_.colors[fx_.color_count - 1];
		syncSliders();
		emit fxEdited(fx_, true);
	});

	connect(bg_swatch_, &QToolButton::clicked, this, [this] {
		const QColor picked = QColorDialog::getColor(rgba_to_qcolor(fx_.bg), this, T("Dock.Fx.BgColor"),
							     QColorDialog::ShowAlphaChannel);
		if (!picked.isValid())
			return;
		fx_.bg = qcolor_to_rgba(picked);
		syncSliders();
		emit fxEdited(fx_, true);
	});

	setFx(FxConfig{}, false);
}

EffectsPanel::SliderRow EffectsPanel::makeRow(const QString &label, int lo, int hi)
{
	SliderRow r;
	r.row = new QWidget(sliders_box_);
	auto *h = new QHBoxLayout(r.row);
	h->setContentsMargins(0, 0, 0, 0);
	h->setSpacing(8);
	auto *name = new QLabel(label, r.row);
	name->setMinimumWidth(78);
	r.slider = new QSlider(Qt::Horizontal, r.row);
	r.slider->setRange(lo, hi);
	r.value = new QLabel(r.row);
	r.value->setMinimumWidth(44);
	r.value->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
	h->addWidget(name);
	h->addWidget(r.slider, 1);
	h->addWidget(r.value);
	return r;
}

bool EffectsPanel::isOn(Card card) const
{
	switch (card) {
	case None:
		return !fx_.active();
	case Wavy:
		return fx_.has_wavy;
	case Glitch:
		return fx_.has_glitch;
	case Rainbow:
		return fx_.color_fx == ColorFx::Rainbow;
	case Aurora:
		return fx_.color_fx == ColorFx::Aurora;
	case Crystal:
		return fx_.color_fx == ColorFx::Crystal;
	case Gradient:
		return fx_.color_fx == ColorFx::Gradient;
	case Hollow:
		return fx_.has_hollow;
	case Pulse:
		return fx_.has_pulse;
	case Echo:
		return fx_.has_echo;
	case Glow:
		return fx_.has_glow;
	case Neon:
		return fx_.has_neon;
	case Flare:
		return fx_.has_flare;
	case Trace:
		return fx_.has_trace;
	case Lift:
		return fx_.has_lift;
	case Pill:
		return fx_.backdrop == BackdropFx::Pill;
	case Glass:
		return fx_.backdrop == BackdropFx::Glass;
	case Squircle:
		return fx_.backdrop == BackdropFx::Squircle;
	default:
		return false;
	}
}

// Cards of the same group replace each other (wavy|glitch, rainbow|aurora|crystal, glow|neon, pill|glass|squircle)
void EffectsPanel::setOn(Card card, bool on)
{
	switch (card) {
	case Wavy:
		fx_.has_wavy = on;
		if (on)
			fx_.has_glitch = false;
		break;
	case Glitch:
		fx_.has_glitch = on;
		if (on)
			fx_.has_wavy = false;
		break;
	case Rainbow:
		fx_.color_fx = on ? ColorFx::Rainbow : ColorFx::None;
		break;
	case Aurora:
		fx_.color_fx = on ? ColorFx::Aurora : ColorFx::None;
		break;
	case Crystal:
		fx_.color_fx = on ? ColorFx::Crystal : ColorFx::None;
		break;
	case Gradient:
		fx_.color_fx = on ? ColorFx::Gradient : ColorFx::None;
		break;
	case Hollow:
		fx_.has_hollow = on;
		break;
	case Pulse:
		fx_.has_pulse = on;
		break;
	case Echo:
		fx_.has_echo = on;
		break;
	case Glow:
		fx_.has_glow = on;
		if (on)
			fx_.has_neon = false;
		break;
	case Neon:
		fx_.has_neon = on;
		if (on)
			fx_.has_glow = false;
		break;
	case Flare:
		fx_.has_flare = on;
		break;
	case Trace:
		fx_.has_trace = on;
		break;
	case Lift:
		fx_.has_lift = on;
		break;
	case Pill:
		fx_.backdrop = on ? BackdropFx::Pill : BackdropFx::None;
		break;
	case Glass:
		fx_.backdrop = on ? BackdropFx::Glass : BackdropFx::None;
		break;
	case Squircle:
		fx_.backdrop = on ? BackdropFx::Squircle : BackdropFx::None;
		break;
	default:
		break;
	}
}

void EffectsPanel::refocus()
{
	focus_ = None;
	for (Card c : kEffectCards) {
		if (isOn(c)) {
			focus_ = c;
			break;
		}
	}
}

void EffectsPanel::setFx(const FxConfig &fx, bool enabled)
{
	const bool same_effects = fx_chain_names(fx) == fx_chain_names(fx_);
	fx_ = fx;
	setEnabled(enabled);

	// Keep the focused card while editing the same layer; otherwise focus its first effect.
	if (!same_effects || !isOn(focus_))
		refocus();
	hint_->setText(enabled ? T("Dock.Fx.Hint") : T("Dock.Fx.SelectLayer"));
	syncCards();
	syncSliders();
}

void EffectsPanel::onCardClicked(Card card)
{
	if (card == None) {
		// Turns every effect off; the parameter values stay, so turning one back on restores its settings
		for (Card c : kEffectCards)
			setOn(c, false);
		focus_ = None;
	} else {
		const bool turning_on = !isOn(card);
		const FxConfig before = fx_;
		setOn(card, turning_on);
		if (turning_on && fx_.count() > kMaxFxEffects) {
			fx_ = before; // over the limit: leave everything as it was
			hint_->setText(T("Dock.Fx.MaxReached"));
			syncCards();
			return;
		}
		hint_->setText(T("Dock.Fx.Hint"));
		if (turning_on)
			focus_ = card;
		else if (focus_ == card)
			refocus();
	}
	syncCards();
	syncSliders();
	emit fxEdited(fx_, true);
}

void EffectsPanel::syncCards()
{
	for (int i = 0; i < CardCount; ++i)
		cards_[static_cast<size_t>(i)]->setChecked(isOn(static_cast<Card>(i)));
}

void EffectsPanel::syncSliders()
{
	auto setv = [](SliderRow &r, double v, const QString &text) {
		r.slider->setValue(
			std::clamp(static_cast<int>(std::lround(v)), r.slider->minimum(), r.slider->maximum()));
		r.value->setText(text);
	};
	syncing_ = true;
	setv(amp_, fx_.amplitude, QString("%1 px").arg(std::lround(fx_.amplitude)));
	setv(freq_, fx_.frequency * 10.0, QString::number(fx_.frequency, 'f', 1));
	setv(speed_, fx_.speed * 100.0, QString::number(fx_.speed, 'f', 2));
	setv(glow_, fx_.glow * 100.0, QString::number(fx_.glow, 'f', 2));
	setv(glitch_, fx_.glitch * 100.0, QString::number(fx_.glitch, 'f', 2));
	setv(stroke_, fx_.stroke * 2.0, QString("%1 px").arg(fx_.stroke, 0, 'f', 1));
	setv(echo_, fx_.echo, QString("%1 px").arg(std::lround(fx_.echo)));
	setv(shadow_, fx_.shadow * 100.0, QString::number(fx_.shadow, 'f', 2));
	setv(blur_, fx_.blur, QString("%1 px").arg(std::lround(fx_.blur)));
	setv(refraction_, fx_.refraction, QString("%1 px").arg(std::lround(fx_.refraction)));
	setv(flare_, fx_.flare * 100.0, QString::number(fx_.flare, 'f', 2));
	setv(trail_, fx_.trail * 100.0, QString::number(fx_.trail, 'f', 2));
	const QColor bg = rgba_to_qcolor(fx_.bg);
	setv(bg_alpha_, bg.alphaF() * 100.0, QString("%1%").arg(std::lround(bg.alphaF() * 100.0)));
	bg_swatch_->setColor(bg);
	setv(angle_, fx_.angle, QString("%1°").arg(std::lround(fx_.angle)));
	setv(flow_, fx_.flow * 100.0, QString::number(fx_.flow, 'f', 2));
	const int n = std::clamp(fx_.color_count, 2, 4);
	for (int i = 0; i < 4; ++i) {
		grad_swatches_[i]->setColor(rgba_to_qcolor(fx_.colors[i]));
		grad_swatches_[i]->setVisible(i < n);
	}
	grad_add_->setEnabled(n < 4);
	grad_remove_->setEnabled(n > 2);
	syncing_ = false;

	// Only the controls of the focused effect (speed is shared by every animated effect)
	const Card f = focus_;
	amp_.row->setVisible(f == Wavy);
	freq_.row->setVisible(f == Wavy);
	glitch_.row->setVisible(f == Glitch);
	stroke_.row->setVisible(f == Hollow);
	echo_.row->setVisible(f == Echo);
	glow_.row->setVisible(f == Glow || f == Neon);
	shadow_.row->setVisible(f == Lift);
	bg_row_->setVisible(f == Pill || f == Glass || f == Squircle);
	bg_alpha_.row->setVisible(f == Pill || f == Glass || f == Squircle);
	blur_.row->setVisible(f == Glass || f == Crystal);
	refraction_.row->setVisible(f == Glass || f == Crystal);
	flare_.row->setVisible(f == Flare);
	trail_.row->setVisible(f == Trace);
	grad_row_->setVisible(f == Gradient);
	angle_.row->setVisible(f == Gradient);
	flow_.row->setVisible(f == Gradient);
	speed_.row->setVisible(f == Wavy || f == Glitch || f == Rainbow || f == Aurora || f == Pulse || f == Trace);
	sliders_box_->setVisible(f != None && isEnabled());
	focus_title_->setText(T(card_key(f)));
}

} // namespace mdfx
