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

#include "fonts/font-registry.hpp"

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
	if (st.color == ColorFx::Crystal) {
		// Pale glass in the text color; the rim is stroked on top in paint_styled_text
		QLinearGradient g(bounds.topLeft(), bounds.bottomRight());
		QColor a = st.fill, b = st.fill;
		a.setAlpha(150);
		b.setAlpha(60);
		g.setColorAt(0, a);
		g.setColorAt(1, b);
		return g;
	}
	QLinearGradient g(bounds.topLeft(), bounds.topRight());
	if (st.color == ColorFx::Gradient) {
		// The default stops of {fx=gradient} (FxConfig::colors)
		const FxConfig def;
		for (int i = 0; i < def.color_count; ++i) {
			const uint32_t c = def.colors[i];
			g.setColorAt(i / double(def.color_count - 1),
				     QColor((c >> 24) & 0xFF, (c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF));
		}
	} else if (st.color == ColorFx::Rainbow) {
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
	const QString real = QString::fromStdString(fonts::family_alias(family.toStdString()));
	if (!real.isEmpty() && QFontDatabase::hasFamily(real))
		f.setFamilies({real});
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

	const double unit = std::max(1.0, pb.height());
	auto shifted = [&](double dx, double dy) {
		QTransform m;
		m.translate(dx, dy);
		return m.map(placed);
	};

	if (st.backdrop != BackdropFx::None) {
		const QRectF bg = pb.adjusted(-unit * 0.45, -unit * 0.26, unit * 0.45, unit * 0.26);
		if (st.backdrop == BackdropFx::Pill) {
			p.setPen(Qt::NoPen);
			p.setBrush(st.backdrop_color);
			p.drawRoundedRect(bg, bg.height() / 2, bg.height() / 2);
		} else if (st.backdrop == BackdropFx::Squircle) {
			// Same shape as the shader: superellipse corners (n = 4) of radius 0.8 * half height
			const double r = bg.height() * 0.4;
			const QPointF corners[4] = {{bg.right() - r, bg.bottom() - r},
						    {bg.left() + r, bg.bottom() - r},
						    {bg.left() + r, bg.top() + r},
						    {bg.right() - r, bg.top() + r}};
			QPainterPath path;
			constexpr int kSteps = 12;
			for (int k = 0; k < 4; ++k) {
				for (int i = 0; i <= kSteps; ++i) {
					const double t = (k + double(i) / kSteps) * 1.5707963267948966; // quarter turn
					const double c = std::cos(t), s = std::sin(t);
					const double x = std::copysign(std::sqrt(std::abs(c)), c);
					const double y = std::copysign(std::sqrt(std::abs(s)), s);
					const QPointF pt(corners[k].x() + r * x, corners[k].y() + r * y);
					if (k == 0 && i == 0)
						path.moveTo(pt);
					else
						path.lineTo(pt);
				}
			}
			path.closeSubpath();
			p.setPen(Qt::NoPen);
			p.setBrush(st.backdrop_color);
			p.drawPath(path);
		} else {
			const double r = std::min(bg.height() * 0.3, 14.0);
			QLinearGradient sheen(bg.topLeft(), bg.bottomLeft());
			sheen.setColorAt(0, QColor(255, 255, 255, 70));
			sheen.setColorAt(1, QColor(255, 255, 255, 28));
			p.setBrush(sheen);
			p.setPen(QPen(QColor(255, 255, 255, 110), 1.0));
			p.drawRoundedRect(bg, r, r);
		}
	}

	if (st.lift) {
		// soft shadow under the text: a few wide translucent strokes
		const QPainterPath sh = shifted(0, unit * 0.12);
		for (int i = 5; i >= 1; --i) {
			QPen pen(QColor(0, 0, 0, 22), i * unit * 0.05, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
			p.strokePath(sh, pen);
		}
		p.fillPath(sh, QColor(0, 0, 0, 70));
	}

	if (st.echo) {
		const double d = unit * 0.07;
		const double alphas[] = {0.15, 0.30, 0.55};
		for (int k = 3; k >= 1; --k) {
			QColor ec = st.color == ColorFx::None ? st.fill : QColor(255, 255, 255);
			ec.setAlphaF(static_cast<float>(alphas[3 - k]));
			p.fillPath(shifted(-d * 0.8 * k, -d * 0.6 * k), ec);
		}
	}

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

	if (st.glow || st.neon) {
		QColor halo = st.neon ? st.fill : (st.color == ColorFx::None ? st.fill : QColor(255, 255, 255));
		if (st.glow && st.color == ColorFx::None)
			halo = QColor(255, 255, 255);
		for (int i = 6; i >= 1; --i) {
			halo.setAlphaF(st.neon ? 0.12f : 0.07f);
			QPen pen(halo, i * std::max(1.5, unit * 0.035), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
			p.strokePath(placed, pen);
		}
	}

	if (st.flare) {
		// Anamorphic streak through the middle of the letters, fading toward the sides
		const double cy = pb.center().y();
		const double half = std::max(pb.width() * 1.2, unit * 2.0);
		QLinearGradient g(pb.center().x() - half, cy, pb.center().x() + half, cy);
		g.setColorAt(0.0, QColor(115, 184, 255, 0));
		g.setColorAt(0.5, QColor(170, 215, 255, 230));
		g.setColorAt(1.0, QColor(115, 184, 255, 0));
		const double th = std::max(1.0, unit * 0.05);
		p.fillRect(QRectF(pb.center().x() - half, cy - th / 2, half * 2, th), g);
		QLinearGradient soft = g;
		soft.setColorAt(0.5, QColor(115, 184, 255, 70));
		p.fillRect(QRectF(pb.center().x() - half, cy - th * 2.5, half * 2, th * 5), soft);
	}

	if (st.glitch) {
		const double d = unit * 0.05;
		p.save();
		p.setCompositionMode(QPainter::CompositionMode_Plus);
		p.fillPath(shifted(-d, 0), QColor(0, 220, 255, 200));
		p.fillPath(shifted(d, 0), QColor(255, 40, 90, 200));
		p.restore();
	}

	QBrush brush = fill_brush(st, pb);
	if (st.neon && st.color == ColorFx::None) {
		QColor core = st.fill;
		brush = QColor((core.red() + 255) / 2, (core.green() + 255) / 2, (core.blue() + 255) / 2);
	}
	if (st.hollow) {
		QPen pen(brush, std::max(1.2, unit * 0.04), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
		p.strokePath(placed, pen);
	} else if (st.glitch) {
		// main copy with one displaced slice
		const QRectF slice(pb.left() - unit, pb.top() + pb.height() * 0.45, pb.width() + 2 * unit,
				   pb.height() * 0.2);
		QPainterPath top, mid;
		top.addRect(pb.adjusted(-unit, -unit, unit, unit));
		mid.addRect(slice);
		p.fillPath(placed.intersected(top.subtracted(mid)), brush);
		p.fillPath(shifted(unit * 0.08, 0).intersected(mid), brush);
	} else {
		p.fillPath(placed, brush);
	}
	if (st.color == ColorFx::Crystal)
		p.strokePath(placed, QPen(QColor(255, 255, 255, 200), std::max(1.0, unit * 0.025)));
	if (st.trace) {
		// A stretch of each outline lit, with a warm glow: the light running along the letters
		QPainterPathStroker stroker;
		stroker.setWidth(std::max(1.0, unit * 0.03));
		const QPainterPath outline = stroker.createStroke(placed);
		QRectF lit = pb;
		lit.setRight(pb.left() + pb.width() * 0.55);
		QPainterPath clip;
		clip.addRect(lit);
		const QPainterPath seg = outline.intersected(clip);
		for (int i = 4; i >= 1; --i)
			p.strokePath(seg, QPen(QColor(255, 176, 59, 40), i * std::max(1.5, unit * 0.03), Qt::SolidLine,
					       Qt::RoundCap, Qt::RoundJoin));
		p.fillPath(seg, QColor(255, 255, 255));
	}
	p.restore();
	return pb;
}

} // namespace mdfx
