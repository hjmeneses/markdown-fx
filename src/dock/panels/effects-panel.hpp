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

#pragma once

#include "model/fx-config.hpp"

#include <QWidget>

#include <array>

class QLabel;
class QSlider;

namespace mdfx {

class CardButton;

// "Efectos" tab: square cards (None, Wave, Rainbow, Aurora, Pulse, Glow) that combine like the {fx=...}
// chain, and below them only the sliders of the effect last touched.
class EffectsPanel final : public QWidget {
	Q_OBJECT

public:
	enum Card { None = 0, Wavy, Rainbow, Aurora, Pulse, Glow, CardCount };

	explicit EffectsPanel(QWidget *parent = nullptr);

	// Shows the effects of the selected layer's first heading; enabled = a layer is selected.
	void setFx(const FxConfig &fx, bool enabled);

signals:
	// commit_now: a card was toggled (own undo step); false while dragging a slider (merged undo step)
	void fxEdited(const mdfx::FxConfig &fx, bool commit_now);

private:
	struct SliderRow {
		QWidget *row = nullptr;
		QSlider *slider = nullptr;
		QLabel *value = nullptr;
	};

	void onCardClicked(Card card);
	void syncCards();
	void syncSliders();
	bool isOn(Card card) const;
	SliderRow makeRow(const QString &label, int lo, int hi);

	FxConfig fx_;
	Card focus_ = None;
	bool syncing_ = false;

	std::array<CardButton *, CardCount> cards_{};
	QLabel *hint_ = nullptr;
	QLabel *focus_title_ = nullptr;
	QWidget *sliders_box_ = nullptr;
	SliderRow amp_, freq_, speed_, glow_;
};

} // namespace mdfx
