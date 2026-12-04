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

#include "fx-preview.hpp"

#include <QFontDatabase>
#include <QFontMetricsF>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <cmath>

namespace mdfx {
namespace {

constexpr double kRefSize = 100.0;

// Glyph outlines at the reference size, baseline at y = 0. Wavy offsets each character on a sine.
QPainterPath text_path(const QString &text, const QFont &font, bool wavy)
{
	QPainterPath path;
	if (!wavy) {
		path.addText(0, 0, font, text);
		return path;
	}
	const QFontMetricsF fm(font);
	const double amp = kRefSize * 0.12;
	double x = 0;
	const int n = static_cast<int>(text.size());
	for (int i = 0; i < n; ++i) {
		const QString ch = text.mid(i, 1);
		const double y = amp * std::sin(6.2831853 * (static_cast<double>(i) / std::max(4, n)) * 1.2);
		path.addText(x, y, font, ch);
		x += fm.horizontalAdvance(ch);
	}
	return path;
}

QBrush fill_brush(const StyledText &st, const QRectF &bounds)
{
	if (st.color == ColorFx::None)
		return st.fill;
	QLinearGradient g(bounds.topLeft(), bounds.topRight());
	if (st.color == ColorFx::Rainbow) {
		// Same palette as the shader (data/effects/mdfx_fx.effect)
		const QColor stops[] = {"#ff1f4b", "#ff8a00", "#ffe600", "#38f000", "#00e1ff", "#2f6bff", "#b400ff"};
		for (int i = 0; i < 7; ++i)
			g.setColorAt(i / 6.0, stops[i]);
	} else {
		const QColor stops[] = {"#00ffa3", "#00d5ff", "#6c63ff", "#ff5ad8"};
		for (int i = 0; i < 4; ++i)
			g.setColorAt(i / 3.0, stops[i]);
	}
	return g;
}

} // namespace

QFont font_for_family(const QString &family, int weight, bool italic)
{
	QFont f;
	if (!family.isEmpty() && QFontDatabase::hasFamily(family))
		f.setFamilies({family});
	f.setWeight(static_cast<QFont::Weight>(std::clamp(weight, 100, 900)));
	f.setItalic(italic);
	return f;
}

QRectF paint_styled_text(QPainter &p, const QRectF &area, const StyledText &st)
{
	if (st.text.isEmpty() || area.width() < 4 || area.height() < 4)
		return {};

	QFont f = st.font;
	f.setPixelSize(static_cast<int>(kRefSize));
	QPainterPath path = text_path(st.text, f, st.wavy);
	const QRectF b = path.boundingRect();
	if (b.isEmpty())
		return {};

	const double scale = std::min(area.width() / b.width(), area.height() / b.height());
	const QSizeF size(b.width() * scale, b.height() * scale);
	double x = area.left();
	if (st.align & Qt::AlignHCenter)
		x = area.center().x() - size.width() / 2;
	else if (st.align & Qt::AlignRight)
		x = area.right() - size.width();
	const double y = area.center().y() - size.height() / 2;

	QTransform t;
	t.translate(x, y);
	t.scale(scale, scale);
	t.translate(-b.left(), -b.top());
	const QPainterPath placed = t.map(path);
	const QRectF pb = placed.boundingRect();

	p.save();
	p.setRenderHint(QPainter::Antialiasing);

	if (st.pulse) {
		// faint, slightly larger echo: reads as "beating"
		QTransform s;
		s.translate(pb.center().x(), pb.center().y());
		s.scale(1.14, 1.14);
		s.translate(-pb.center().x(), -pb.center().y());
		QColor echo = st.color == ColorFx::None ? st.fill : QColor(255, 255, 255);
		echo.setAlphaF(0.22f);
		p.fillPath(s.map(placed), echo);
	}

	if (st.glow) {
		QColor halo = st.color == ColorFx::None ? st.fill : QColor(255, 255, 255);
		for (int i = 6; i >= 1; --i) {
			halo.setAlphaF(0.07f);
			QPen pen(halo, i * std::max(1.5, pb.height() * 0.035), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
			p.strokePath(placed, pen);
		}
	}

	p.fillPath(placed, fill_brush(st, pb));
	p.restore();
	return pb;
}

} // namespace mdfx
