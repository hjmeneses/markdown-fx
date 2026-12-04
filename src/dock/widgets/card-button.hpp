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

#include <QAbstractButton>
#include <QColor>

#include <functional>

namespace mdfx {

// Shared dock palette (kept in step with data/theme/dock.qss).
namespace theme {
inline const QColor kCard(0x26, 0x27, 0x33);
inline const QColor kCardHover(0x2E, 0x30, 0x3E);
inline const QColor kBorder(255, 255, 255, 22);
inline const QColor kBorderHover(255, 255, 255, 70);
inline const QColor kAccent(0x8B, 0x5C, 0xF6);
inline const QColor kText(0xE8, 0xE9, 0xEE);
inline const QColor kMuted(0x9A, 0x9C, 0xAB);
} // namespace theme

// Rounded card with custom-painted content and an optional caption, used for templates and effects.
// Hover shows a subtle border; the checked state shows the accent border.
class CardButton final : public QAbstractButton {
	Q_OBJECT

public:
	using PaintFn = std::function<void(QPainter &, const QRectF &content, bool hovered)>;

	CardButton(const QString &caption, PaintFn paint, QWidget *parent = nullptr);

	void setAspect(double height_over_width)
	{
		aspect_ = height_over_width;
		updateGeometry();
	}
	void setTint(const QColor &tint)
	{
		tint_ = tint;
		update();
	}

	QSize sizeHint() const override;
	QSize minimumSizeHint() const override;
	bool hasHeightForWidth() const override { return true; }
	int heightForWidth(int w) const override;

protected:
	void paintEvent(QPaintEvent *event) override;
	void enterEvent(QEnterEvent *event) override;
	void leaveEvent(QEvent *event) override;

private:
	int captionHeight() const;

	PaintFn paint_;
	QColor tint_;
	double aspect_ = 1.0;
	bool hovered_ = false;
};

} // namespace mdfx
