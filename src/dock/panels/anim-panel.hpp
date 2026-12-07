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

#include "model/layer-anim.hpp"

#include <QElapsedTimer>
#include <QTimer>
#include <QWidget>

#include <array>

class QLabel;
class QSlider;
class QToolButton;

namespace mdfx {

class CardButton;

// "Animar" tab: the entrance and exit of the selected layer. Entrada / Salida switch which one the
// cards and sliders edit; a card shows its animation while the mouse is over it; ▶ plays every
// layer's entrance (or exit) on the canvas.
class AnimPanel final : public QWidget {
	Q_OBJECT

public:
	explicit AnimPanel(QWidget *parent = nullptr);

	// Shows the animations of the selected layer; enabled = a layer is selected
	void setAnims(const LayerAnim &in, const LayerAnim &out, bool enabled);

signals:
	// commit_now: a card was chosen (own undo step); false while dragging a slider (merged undo step)
	void animEdited(const mdfx::LayerAnim &in, const mdfx::LayerAnim &out, bool commit_now);
	void previewRequested(bool entering);
	// Plays it on the real OBS source (seen in OBS's preview, and on air if it is live)
	void sourcePlayRequested(bool entering);

private:
	struct SliderRow {
		QWidget *row = nullptr;
		QSlider *slider = nullptr;
		QLabel *value = nullptr;
	};

	LayerAnim &current() { return entering_ ? in_ : out_; }
	void showSide(bool entering);
	void sync();
	SliderRow makeRow(QWidget *parent, const QString &label);

	LayerAnim in_, out_;
	bool entering_ = true;
	bool enabled_ = false;
	bool syncing_ = false;

	QToolButton *tab_in_ = nullptr;
	QToolButton *tab_out_ = nullptr;
	std::array<CardButton *, kAnimKindCount> cards_{};
	std::array<QToolButton *, kAnimUnitCount> units_{};
	QWidget *controls_ = nullptr;
	SliderRow duration_, delay_;
	QToolButton *play_ = nullptr;
	QToolButton *play_source_ = nullptr;
	QLabel *hint_ = nullptr;

	// Hovered card animation
	QTimer hover_timer_;
	QElapsedTimer hover_clock_;
};

} // namespace mdfx
