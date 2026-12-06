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

// QPainter backend of HtmlRasterizer (MDFX_RENDERER=qt): litehtml draws into a QImage in the render
// worker thread. QImage/QPainter/QFont are usable off the GUI thread on every platform OBS ships
// (they report ThreadedFontRendering). Downloaded Google Fonts are already in QFontDatabase: FontManager
// registers them there before it bumps the font epoch.

#include "html-rasterizer.hpp"
#include "layered-render.hpp"
#include "split-text.hpp"
#include "fonts/font-registry.hpp"

#include <obs-module.h>
#include <plugin-support.h>

#include <litehtml.h>

#include <QFont>
#include <QFontDatabase>
#include <QFontInfo>
#include <QFontMetricsF>
#include <QImage>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

namespace mdfx {
namespace {

QColor to_qcolor(const litehtml::web_color &c)
{
	return QColor(c.red, c.green, c.blue, c.alpha);
}

QString trim_quotes_and_space(const QString &s)
{
	QString t = s.trimmed();
	while (!t.isEmpty() && (t.front() == '"' || t.front() == '\''))
		t.remove(0, 1);
	while (!t.isEmpty() && (t.back() == '"' || t.back() == '\''))
		t.chop(1);
	return t.trimmed();
}

// CSS generic family -> a concrete family Qt has on this system.
QString generic_family(const QString &lower)
{
	if (lower == "sans-serif" || lower == "system-ui")
		return QFontDatabase::systemFont(QFontDatabase::GeneralFont).family();
	if (lower == "monospace")
		return QFontDatabase::systemFont(QFontDatabase::FixedFont).family();
	QFont probe;
	if (lower == "serif")
		probe.setStyleHint(QFont::Serif);
	else if (lower == "cursive")
		probe.setStyleHint(QFont::Cursive);
	else if (lower == "fantasy")
		probe.setStyleHint(QFont::Fantasy);
	else
		return {};
	probe.setFamilies({});
	return QFontInfo(probe).family();
}

// First family of a CSS font-family list that exists here; the system UI font otherwise.
QString resolve_font_family(const char *face_list)
{
	if (face_list && face_list[0]) {
		for (const QString &raw : QString::fromUtf8(face_list).split(',')) {
			const QString item = trim_quotes_and_space(raw);
			if (item.isEmpty())
				continue;
			const QString generic = generic_family(item.toLower());
			if (!generic.isEmpty())
				return generic;
			const QString real = QString::fromStdString(fonts::family_alias(item.toStdString()));
			if (QFontDatabase::hasFamily(real))
				return real;
		}
	}
	return QFontDatabase::systemFont(QFontDatabase::GeneralFont).family();
}

struct QtFont {
	QFont font;
	unsigned int decoration = litehtml::font_decoration_none;
	double ascent = 14.0;
};

class QtDocumentContainer final : public litehtml::document_container {
public:
	QtDocumentContainer(uint32_t width, uint32_t height)
		: width_(static_cast<int>(width)),
		  height_(static_cast<int>(height))
	{
	}

	void set_active_painter(QPainter *p)
	{
		painter_ = p;
		clip_depth_ = 0;
	}

	void flush_clips()
	{
		while (painter_ && clip_depth_ > 0) {
			painter_->restore();
			--clip_depth_;
		}
	}

	litehtml::uint_ptr create_font(const char *faceName, int size, int weight, litehtml::font_style italic,
				       unsigned int decoration, litehtml::font_metrics *fm) override
	{
		auto *f = new QtFont();
		f->decoration = decoration;

		QFont &font = f->font;
		font.setFamilies({resolve_font_family(faceName)});
		font.setPixelSize(std::clamp(size, 6, 1024));
		font.setWeight(static_cast<QFont::Weight>(std::clamp(weight, 100, 900))); // Qt 6: CSS scale
		font.setItalic(italic == litehtml::font_style_italic);
		font.setUnderline(decoration & litehtml::font_decoration_underline);
		font.setStrikeOut(decoration & litehtml::font_decoration_linethrough);
		font.setOverline(decoration & litehtml::font_decoration_overline);
		font.setKerning(true);
		font.setHintingPreference(QFont::PreferNoHinting); // match DirectWrite's unhinted layout
		font.setStyleStrategy(QFont::PreferAntialias);

		const QFontMetricsF m(font);
		f->ascent = m.ascent();

		if (fm) {
			fm->ascent = std::max(1, static_cast<int>(std::lround(m.ascent())));
			fm->descent = std::max(0, static_cast<int>(std::lround(m.descent())));
			fm->height = std::max(fm->ascent + fm->descent, static_cast<int>(std::lround(m.lineSpacing())));
			fm->x_height = std::max(1, static_cast<int>(std::lround(m.xHeight())));
			fm->draw_spaces = (decoration != litehtml::font_decoration_none);
		}
		return reinterpret_cast<litehtml::uint_ptr>(f);
	}

	void delete_font(litehtml::uint_ptr hFont) override { delete reinterpret_cast<QtFont *>(hFont); }

	// litehtml's split_text truncates characters past U+FFFF on Windows (see split-text.hpp)
	void split_text(const char *text, const std::function<void(const char *)> &on_word,
			const std::function<void(const char *)> &on_space) override
	{
		split_text_utf8(text, on_word, on_space);
	}

	int text_width(const char *text, litehtml::uint_ptr hFont) override
	{
		auto *f = reinterpret_cast<QtFont *>(hFont);
		if (!text || !text[0] || !f)
			return 0;
		return static_cast<int>(std::ceil(QFontMetricsF(f->font).horizontalAdvance(QString::fromUtf8(text))));
	}

	void draw_text(litehtml::uint_ptr hdc, const char *text, litehtml::uint_ptr hFont, litehtml::web_color color,
		       const litehtml::position &pos) override
	{
		auto *p = reinterpret_cast<QPainter *>(hdc);
		auto *f = reinterpret_cast<QtFont *>(hFont);
		if (!p || !text || !text[0] || !f || color.alpha == 0)
			return;
		p->setFont(f->font);
		p->setPen(to_qcolor(color));
		p->drawText(QPointF(pos.x, pos.y + f->ascent), QString::fromUtf8(text));
	}

	int pt_to_px(int pt) const override
	{
		return static_cast<int>(std::lround(static_cast<double>(pt) * 96.0 / 72.0));
	}

	int get_default_font_size() const override { return 16; }

	const char *get_default_font_name() const override { return "sans-serif"; }

	void draw_list_marker(litehtml::uint_ptr hdc, const litehtml::list_marker &marker) override
	{
		auto *p = reinterpret_cast<QPainter *>(hdc);
		if (!p || marker.color.alpha == 0)
			return;

		const QRectF r(marker.pos.x, marker.pos.y, marker.pos.width, marker.pos.height);
		const QColor color = to_qcolor(marker.color);
		const QPointF c = r.center();
		const qreal rx = std::max<qreal>(2.0, r.width() * 0.5);
		const qreal ry = std::max<qreal>(2.0, r.height() * 0.5);

		switch (marker.marker_type) {
		case litehtml::list_style_type_disc:
			p->setPen(Qt::NoPen);
			p->setBrush(color);
			p->drawEllipse(c, rx, ry);
			break;
		case litehtml::list_style_type_circle:
			p->setPen(QPen(color, 1.5));
			p->setBrush(Qt::NoBrush);
			p->drawEllipse(c, rx, ry);
			break;
		case litehtml::list_style_type_square:
			p->fillRect(r, color);
			break;
		case litehtml::list_style_type_none:
			break;
		default:
			if (marker.font) {
				const std::string label = std::to_string(marker.index) + ".";
				const int w = text_width(label.c_str(), marker.font);
				litehtml::position tpos = marker.pos;
				tpos.x = marker.pos.right() - w;
				tpos.width = w;
				draw_text(hdc, label.c_str(), marker.font, marker.color, tpos);
			}
			break;
		}
	}

	void load_image(const char *, const char *, bool) override {}

	void get_image_size(const char *, const char *, litehtml::size &sz) override
	{
		sz.width = 0;
		sz.height = 0;
	}

	void draw_background(litehtml::uint_ptr hdc, const std::vector<litehtml::background_paint> &bg) override
	{
		auto *p = reinterpret_cast<QPainter *>(hdc);
		if (!p || bg.empty())
			return;
		const auto &base = bg.back();
		if (base.color.alpha == 0)
			return;

		const QRectF rect(base.border_box.x, base.border_box.y, base.border_box.width, base.border_box.height);
		const auto &br = base.border_radius;
		const qreal rx = std::max({br.top_left_x, br.top_right_x, br.bottom_left_x, br.bottom_right_x});
		const qreal ry = std::max({br.top_left_y, br.top_right_y, br.bottom_left_y, br.bottom_right_y});

		if (rx > 0.0 || ry > 0.0) {
			QPainterPath path;
			path.addRoundedRect(rect, rx, ry);
			p->fillPath(path, to_qcolor(base.color));
		} else {
			p->fillRect(rect, to_qcolor(base.color));
		}
	}

	void draw_borders(litehtml::uint_ptr hdc, const litehtml::borders &borders, const litehtml::position &draw_pos,
			  bool) override
	{
		auto *p = reinterpret_cast<QPainter *>(hdc);
		if (!p)
			return;

		const qreal l = draw_pos.left(), t = draw_pos.top(), r = draw_pos.right(), b = draw_pos.bottom();
		auto edge = [&](const litehtml::border &e, const QRectF &rect) {
			if (e.width <= 0 || e.style == litehtml::border_style_none ||
			    e.style == litehtml::border_style_hidden || e.color.alpha == 0)
				return;
			p->fillRect(rect, to_qcolor(e.color));
		};
		edge(borders.top, QRectF(l, t, r - l, borders.top.width));
		edge(borders.bottom, QRectF(l, b - borders.bottom.width, r - l, borders.bottom.width));
		edge(borders.left, QRectF(l, t, borders.left.width, b - t));
		edge(borders.right, QRectF(r - borders.right.width, t, borders.right.width, b - t));
	}

	void set_caption(const char *) override {}
	void set_base_url(const char *) override {}
	void link(const std::shared_ptr<litehtml::document> &, const litehtml::element::ptr &) override {}
	void on_anchor_click(const char *, const litehtml::element::ptr &) override {}
	void set_cursor(const char *) override {}

	void transform_text(litehtml::string &text, litehtml::text_transform tt) override
	{
		if (text.empty() || tt == litehtml::text_transform_none)
			return;
		QString s = QString::fromStdString(text);
		if (tt == litehtml::text_transform_uppercase) {
			s = s.toUpper();
		} else if (tt == litehtml::text_transform_lowercase) {
			s = s.toLower();
		} else if (tt == litehtml::text_transform_capitalize) {
			bool start_word = true;
			for (QChar &ch : s) {
				if (ch.isSpace()) {
					start_word = true;
				} else if (start_word) {
					ch = ch.toUpper();
					start_word = false;
				}
			}
		}
		text = s.toStdString();
	}

	void import_css(litehtml::string &, const litehtml::string &, litehtml::string &) override {}

	void set_clip(const litehtml::position &pos, const litehtml::border_radiuses &) override
	{
		if (!painter_)
			return;
		painter_->save();
		painter_->setClipRect(QRectF(pos.x, pos.y, pos.width, pos.height), Qt::IntersectClip);
		++clip_depth_;
	}

	void del_clip() override
	{
		if (!painter_ || clip_depth_ <= 0)
			return;
		painter_->restore();
		--clip_depth_;
	}

	void get_client_rect(litehtml::position &client) const override
	{
		client.x = 0;
		client.y = 0;
		client.width = width_;
		client.height = height_;
	}

	litehtml::element::ptr create_element(const char *, const litehtml::string_map &,
					      const std::shared_ptr<litehtml::document> &) override
	{
		return nullptr;
	}

	void get_media_features(litehtml::media_features &media) const override
	{
		media.type = litehtml::media_type_screen;
		media.width = width_;
		media.height = height_;
		media.device_width = width_;
		media.device_height = height_;
		media.color = 8;
		media.monochrome = 0;
		media.color_index = 256;
		media.resolution = 96;
	}

	void get_language(litehtml::string &language, litehtml::string &culture) const override
	{
		language = "en";
		culture = "";
	}

private:
	int width_ = 0;
	int height_ = 0;
	QPainter *painter_ = nullptr;
	int clip_depth_ = 0;
};

bool rasterize_doc_to_bitmap(QtDocumentContainer &container, const litehtml::document::ptr &doc, uint32_t bmp_w,
			     uint32_t bmp_h, int draw_offset_x, int draw_offset_y, RenderedBitmap &out)
{
	if (bmp_w == 0 || bmp_h == 0)
		return false;

	// ARGB32_Premultiplied is B,G,R,A in memory on little-endian hosts: the layout the GPU upload expects.
	static_assert(Q_BYTE_ORDER == Q_LITTLE_ENDIAN, "QImage ARGB32 is only BGRA in memory on little-endian");
	QImage image(static_cast<int>(bmp_w), static_cast<int>(bmp_h), QImage::Format_ARGB32_Premultiplied);
	if (image.isNull()) {
		obs_log(LOG_ERROR, "QImage(%ux%u) allocation failed", bmp_w, bmp_h);
		return false;
	}
	image.fill(Qt::transparent);

	{
		QPainter painter(&image);
		painter.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
		container.set_active_painter(&painter);
		const litehtml::position clip(0, 0, static_cast<int>(bmp_w), static_cast<int>(bmp_h));
		doc->draw(reinterpret_cast<litehtml::uint_ptr>(&painter), draw_offset_x, draw_offset_y, &clip);
		container.flush_clips();
		container.set_active_painter(nullptr);
	}

	const size_t row_bytes = static_cast<size_t>(bmp_w) * 4u;
	out.width = bmp_w;
	out.height = bmp_h;
	out.bgra.resize(row_bytes * static_cast<size_t>(bmp_h));
	for (uint32_t y = 0; y < bmp_h; ++y)
		std::memcpy(out.bgra.data() + y * row_bytes, image.constScanLine(static_cast<int>(y)), row_bytes);
	return true;
}

} // namespace

struct HtmlRasterizer::Impl {
	bool ready = false;
};

HtmlRasterizer::HtmlRasterizer() : impl_(std::make_unique<Impl>()) {}

HtmlRasterizer::~HtmlRasterizer()
{
	shutdown();
}

bool HtmlRasterizer::initialize()
{
	impl_->ready = true;
	return true;
}

void HtmlRasterizer::shutdown()
{
	if (impl_)
		impl_->ready = false;
}

bool HtmlRasterizer::render_layered(const MarkdownDocument &md_doc, uint32_t width, uint32_t height,
				    LayeredRenderOutput &out)
{
	if (!impl_->ready || width == 0 || height == 0)
		return false;

	QtDocumentContainer container(width, height);
	return render_layered_document(
		container, md_doc, width, height,
		[&](const litehtml::document::ptr &doc, uint32_t w, uint32_t h, int ox, int oy, RenderedBitmap &bmp) {
			return rasterize_doc_to_bitmap(container, doc, w, h, ox, oy, bmp);
		},
		out);
}

} // namespace mdfx
