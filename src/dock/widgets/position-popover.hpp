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

#include "model/composition.hpp"

#include <QFrame>

class QDoubleSpinBox;
class QLabel;
class QSlider;
class QSpinBox;

namespace mdfx {

// Popover with the numeric details kept out of the main view: X/Y/W/H, opacity and line height.
class PositionPopover final : public QFrame {
	Q_OBJECT

public:
	explicit PositionPopover(QWidget *parent);

	void setLayer(const Layer &layer); // no signals
	void popupBelow(QWidget *anchor);

signals:
	void geometryEdited(double x, double y, double w, double h);
	void opacityEdited(int percent);
	void lineHeightEdited(double value);

private:
	void emitGeometry();

	bool syncing_ = false;
	QSpinBox *x_ = nullptr;
	QSpinBox *y_ = nullptr;
	QSpinBox *w_ = nullptr;
	QSpinBox *h_ = nullptr;
	QSlider *opacity_ = nullptr;
	QLabel *opacity_lbl_ = nullptr;
	QDoubleSpinBox *line_height_ = nullptr;
};

} // namespace mdfx
