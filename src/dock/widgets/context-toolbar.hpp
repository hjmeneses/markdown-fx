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
#include <QToolButton>

class QGridLayout;
class QSpinBox;

namespace mdfx {

class FontPicker;
class PositionPopover;

// Round color swatch (Canva style) that opens the color dialog.
class ColorSwatch final : public QToolButton {
	Q_OBJECT

public:
	explicit ColorSwatch(QWidget *parent = nullptr);
	void setColor(const QColor &c);
	QColor color() const { return color_; }

protected:
	void paintEvent(QPaintEvent *event) override;

private:
	QColor color_ = Qt::white;
};

// Compact bar shown over the canvas while a layer is selected:
// font · size · color · bold/italic · alignment · Effects · Position · </>
class ContextToolbar final : public QFrame {
	Q_OBJECT

public:
	explicit ContextToolbar(QWidget *parent = nullptr);

	void setLayer(const Layer &layer); // no signals
	void setEffectsActive(bool active);

signals:
	void fontChosen(const QString &family);
	void sizeEdited(int px);
	void colorChosen(const QColor &c);
	void boldToggled(bool on);
	void italicToggled(bool on);
	void alignChosen(const QString &align);
	void effectsClicked();
	void markdownClicked();
	void geometryEdited(double x, double y, double w, double h);
	void opacityEdited(int percent);
	void lineHeightEdited(double value);

protected:
	void resizeEvent(QResizeEvent *event) override;

private:
	// Two groups side by side, or stacked in two rows when the dock is narrow
	void arrange(bool stacked);

	bool syncing_ = false;
	bool stacked_ = false;
	QGridLayout *grid_ = nullptr;
	QWidget *group_a_ = nullptr;
	QWidget *group_b_ = nullptr;
	QWidget *divider_ab_ = nullptr;
	FontPicker *font_ = nullptr;
	QSpinBox *size_ = nullptr;
	ColorSwatch *color_ = nullptr;
	QToolButton *bold_ = nullptr;
	QToolButton *italic_ = nullptr;
	QToolButton *align_left_ = nullptr;
	QToolButton *align_center_ = nullptr;
	QToolButton *align_right_ = nullptr;
	QToolButton *align_justify_ = nullptr;
	QToolButton *effects_ = nullptr;
	QToolButton *position_ = nullptr;
	QToolButton *code_ = nullptr;
	PositionPopover *popover_ = nullptr;
};

} // namespace mdfx
