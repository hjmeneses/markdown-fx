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
#include "dock/widgets/fx-preview.hpp"

#include <obs-module.h>

#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QScrollArea>
#include <QSlider>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace mdfx {
namespace {

QString T(const char *key)
{
	return QString::fromUtf8(obs_module_text(key));
}

const char *card_key(EffectsPanel::Card c)
{
	switch (c) {
	case EffectsPanel::None:
		return "Dock.Fx.None";
	case EffectsPanel::Wavy:
		return "Dock.Fx.Wavy";
	case EffectsPanel::Rainbow:
		return "Dock.Fx.Rainbow";
	case EffectsPanel::Aurora:
		return "Dock.Fx.Aurora";
	case EffectsPanel::Pulse:
		return "Dock.Fx.Pulse";
	case EffectsPanel::Glow:
		return "Dock.Fx.Glow";
	default:
		return "";
	}
}

void paint_ag(QPainter &p, const QRectF &area, EffectsPanel::Card c)
{
	StyledText st;
	st.text = "Ag";
	st.font = font_for_family("Segoe UI", 800, false);
	st.wavy = (c == EffectsPanel::Wavy);
	st.color = c == EffectsPanel::Rainbow ? ColorFx::Rainbow
		   : c == EffectsPanel::Aurora ? ColorFx::Aurora
					       : ColorFx::None;
	st.pulse = (c == EffectsPanel::Pulse);
	st.glow = (c == EffectsPanel::Glow);
	if (c == EffectsPanel::None)
		st.fill = QColor(200, 202, 212);
	if (c == EffectsPanel::Glow)
		st.fill = QColor(255, 255, 255);
	const double m = area.height() * 0.2;
	paint_styled_text(p, area.adjusted(m, m, -m, -m), st);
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

	amp_ = makeRow(T("Dock.Fx.Amplitude"), 0, 64);   // px
	freq_ = makeRow(T("Dock.Fx.Frequency"), 0, 40);  // 0.0 .. 4.0
	speed_ = makeRow(T("Dock.Fx.Speed"), 0, 300);    // 0.00 .. 3.00 cycles/s
	glow_ = makeRow(T("Dock.Fx.GlowAmt"), 0, 100);   // 0.00 .. 1.00
	for (auto *r : {&amp_, &freq_, &speed_, &glow_})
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
		syncSliders();
		emit fxEdited(fx_, false);
	};
	for (auto *r : {&amp_, &freq_, &speed_, &glow_})
		connect(r->slider, &QSlider::valueChanged, this, onSlider);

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
	case Rainbow:
		return fx_.color_fx == ColorFx::Rainbow;
	case Aurora:
		return fx_.color_fx == ColorFx::Aurora;
	case Pulse:
		return fx_.has_pulse;
	case Glow:
		return fx_.has_glow;
	default:
		return false;
	}
}

void EffectsPanel::setFx(const FxConfig &fx, bool enabled)
{
	const bool same_effects = fx.has_wavy == fx_.has_wavy && fx.color_fx == fx_.color_fx &&
				  fx.has_pulse == fx_.has_pulse && fx.has_glow == fx_.has_glow;
	fx_ = fx;
	setEnabled(enabled);

	// Keep the focused card while editing the same layer; otherwise focus its first effect.
	if (!same_effects || !isOn(focus_)) {
		focus_ = None;
		for (Card c : {Wavy, Rainbow, Aurora, Pulse, Glow}) {
			if (isOn(c)) {
				focus_ = c;
				break;
			}
		}
	}
	hint_->setText(enabled ? T("Dock.Fx.Hint") : T("Dock.Fx.SelectLayer"));
	syncCards();
	syncSliders();
}

void EffectsPanel::onCardClicked(Card card)
{
	if (card == None) {
		// Turns every effect off; the slider values stay, so turning one back on restores its settings
		fx_.has_wavy = false;
		fx_.color_fx = ColorFx::None;
		fx_.has_pulse = false;
		fx_.has_glow = false;
		focus_ = None;
	} else {
		const bool turning_on = !isOn(card);
		switch (card) {
		case Wavy:
			fx_.has_wavy = turning_on;
			break;
		case Rainbow:
			fx_.color_fx = turning_on ? ColorFx::Rainbow : ColorFx::None; // excludes Aurora
			break;
		case Aurora:
			fx_.color_fx = turning_on ? ColorFx::Aurora : ColorFx::None;
			break;
		case Pulse:
			fx_.has_pulse = turning_on;
			break;
		case Glow:
			fx_.has_glow = turning_on;
			break;
		default:
			break;
		}
		if (turning_on) {
			focus_ = card;
		} else if (focus_ == card) {
			focus_ = None;
			for (Card c : {Wavy, Rainbow, Aurora, Pulse, Glow})
				if (isOn(c)) {
					focus_ = c;
					break;
				}
		}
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
	syncing_ = true;
	amp_.slider->setValue(std::clamp(static_cast<int>(std::lround(fx_.amplitude)), 0, 64));
	freq_.slider->setValue(std::clamp(static_cast<int>(std::lround(fx_.frequency * 10.0f)), 0, 40));
	speed_.slider->setValue(std::clamp(static_cast<int>(std::lround(fx_.speed * 100.0f)), 0, 300));
	glow_.slider->setValue(std::clamp(static_cast<int>(std::lround(fx_.glow * 100.0f)), 0, 100));
	amp_.value->setText(QString("%1 px").arg(amp_.slider->value()));
	freq_.value->setText(QString::number(fx_.frequency, 'f', 1));
	speed_.value->setText(QString::number(fx_.speed, 'f', 2));
	glow_.value->setText(QString::number(fx_.glow, 'f', 2));
	syncing_ = false;

	// Only the sliders of the focused effect (speed is shared by every animated effect)
	amp_.row->setVisible(focus_ == Wavy);
	freq_.row->setVisible(focus_ == Wavy);
	speed_.row->setVisible(focus_ == Wavy || focus_ == Rainbow || focus_ == Aurora || focus_ == Pulse);
	glow_.row->setVisible(focus_ == Glow);
	sliders_box_->setVisible(focus_ != None && isEnabled());
	focus_title_->setText(T(card_key(focus_)));
}

} // namespace mdfx
