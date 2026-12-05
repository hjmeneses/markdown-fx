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

#include <QColor>
#include <QFont>
#include <QString>

class QPainter;
class QRectF;

namespace mdfx {

// Static picture of a styled text, used by template and effect cards (a hint of the GPU effect, not a render).
struct StyledText {
	QString text;
	QFont font; // family / weight / italic; the size is fitted to the area
	QColor fill = Qt::white;
	ColorFx color = ColorFx::None;
	bool wavy = false;
	bool glow = false;
	bool pulse = false;
	bool glitch = false;
	bool hollow = false;
	bool echo = false;
	bool neon = false;
	bool flare = false;
	bool trace = false;
	bool lift = false;
	BackdropFx backdrop = BackdropFx::None;
	QColor backdrop_color = QColor(139, 92, 246);
	Qt::Alignment align = Qt::AlignCenter;
};

// Fits the text into `area` (keeping proportions) and paints it. Returns the painted bounds.
QRectF paint_styled_text(QPainter &p, const QRectF &area, const StyledText &st);

// Font for a family if Qt knows it (downloaded Google Fonts included), else the default UI font.
QFont font_for_family(const QString &family, int weight, bool italic);

} // namespace mdfx
