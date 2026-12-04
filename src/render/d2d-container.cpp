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

#include "d2d-container.hpp"

#include "fonts/font-registry.hpp"

#include <obs-module.h>
#include <plugin-support.h>

#ifdef _WIN32

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <d2d1.h>
#include <dwrite_3.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <litehtml.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cwctype>
#include <string>
#include <vector>

namespace mdfx {

using Microsoft::WRL::ComPtr;

namespace {

std::wstring utf8_to_wide(const char *str, int len = -1)
{
	if (!str || (len == 0) || (len < 0 && str[0] == '\0'))
		return {};
	const int needed = MultiByteToWideChar(CP_UTF8, 0, str, len, nullptr, 0);
	if (needed <= 0)
		return {};
	std::wstring out(static_cast<size_t>(needed), L'\0');
	MultiByteToWideChar(CP_UTF8, 0, str, len, out.data(), needed);
	if (len < 0 && !out.empty() && out.back() == L'\0')
		out.pop_back();
	return out;
}

std::string wide_to_utf8(const std::wstring &wstr)
{
	if (wstr.empty())
		return {};
	const int needed = WideCharToMultiByte(CP_UTF8, 0, wstr.data(), static_cast<int>(wstr.size()), nullptr, 0,
					       nullptr, nullptr);
	if (needed <= 0)
		return {};
	std::string out(static_cast<size_t>(needed), '\0');
	WideCharToMultiByte(CP_UTF8, 0, wstr.data(), static_cast<int>(wstr.size()), out.data(), needed, nullptr,
			    nullptr);
	return out;
}

D2D1_COLOR_F to_d2d_color(const litehtml::web_color &c)
{
	return D2D1::ColorF(static_cast<float>(c.red) / 255.0f, static_cast<float>(c.green) / 255.0f,
			    static_cast<float>(c.blue) / 255.0f, static_cast<float>(c.alpha) / 255.0f);
}

std::string trim_quotes_and_space(const std::string &s)
{
	size_t b = 0;
	while (b < s.size() && (s[b] == ' ' || s[b] == '\t' || s[b] == '"' || s[b] == '\''))
		++b;
	size_t e = s.size();
	while (e > b && (s[e - 1] == ' ' || s[e - 1] == '\t' || s[e - 1] == '"' || s[e - 1] == '\''))
		--e;
	return s.substr(b, e - b);
}

std::wstring map_generic_family(const std::string &name)
{
	std::string lower = name;
	for (char &c : lower)
		c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));

	if (lower == "sans-serif" || lower == "system-ui")
		return L"Segoe UI";
	if (lower == "serif")
		return L"Georgia";
	if (lower == "monospace")
		return L"Consolas";
	if (lower == "cursive")
		return L"Segoe Script";
	if (lower == "fantasy")
		return L"Impact";
	return utf8_to_wide(name.c_str());
}

std::wstring resolve_font_family(IDWriteFontCollection *collection, const char *face_list)
{
	if (face_list && face_list[0] != '\0' && collection) {
		const std::string list(face_list);
		size_t pos = 0;
		while (pos <= list.size()) {
			size_t comma = list.find(',', pos);
			std::string item = (comma == std::string::npos) ? list.substr(pos)
									: list.substr(pos, comma - pos);
			item = trim_quotes_and_space(item);
			if (!item.empty()) {
				std::wstring candidate = map_generic_family(item);
				UINT32 idx = 0;
				BOOL exists = FALSE;
				if (!candidate.empty() &&
				    SUCCEEDED(collection->FindFamilyName(candidate.c_str(), &idx, &exists)) && exists) {
					return candidate;
				}
			}
			if (comma == std::string::npos)
				break;
			pos = comma + 1;
		}
	}
	return L"Segoe UI";
}

struct D2DFont {
	ComPtr<IDWriteTextFormat> format;
	float size = 16.0f;
	unsigned int decoration = litehtml::font_decoration_none;
	int ascent = 14;
	int descent = 4;
	int height = 18;
};

struct D2DFactories {
	ComPtr<IWICImagingFactory> wic;
	ComPtr<ID2D1Factory> d2d;
	ComPtr<IDWriteFactory> dwrite;
	ComPtr<IDWriteFactory5> dwrite5; // null before Windows 10 1703: only system fonts then
	// System fonts plus the downloaded Google Fonts (see fonts/font-registry.hpp)
	ComPtr<IDWriteFontCollection> font_collection;
	uint64_t font_epoch = UINT64_MAX;
};

// Rebuilds the collection as "system font set + every cached .ttf" without installing anything.
void rebuild_font_collection(D2DFactories &f, uint64_t epoch)
{
	f.font_epoch = epoch;
	const std::vector<std::string> files = fonts::font_files();

	if (f.dwrite5 && !files.empty()) {
		ComPtr<IDWriteFontSetBuilder1> builder;
		ComPtr<IDWriteFontSet> system_set;
		if (SUCCEEDED(f.dwrite5->CreateFontSetBuilder(&builder)) &&
		    SUCCEEDED(f.dwrite5->GetSystemFontSet(&system_set)) &&
		    SUCCEEDED(builder->AddFontSet(system_set.Get()))) {
			int added = 0;
			for (const auto &path : files) {
				ComPtr<IDWriteFontFile> file;
				const std::wstring wpath = utf8_to_wide(path.c_str());
				if (SUCCEEDED(f.dwrite5->CreateFontFileReference(wpath.c_str(), nullptr, &file)) &&
				    SUCCEEDED(builder->AddFontFile(file.Get())))
					++added;
				else
					obs_log(LOG_WARNING, "DirectWrite could not load font file %s", path.c_str());
			}

			ComPtr<IDWriteFontSet> merged;
			ComPtr<IDWriteFontCollection1> collection;
			if (SUCCEEDED(builder->CreateFontSet(&merged)) &&
			    SUCCEEDED(f.dwrite5->CreateFontCollectionFromFontSet(merged.Get(), &collection))) {
				f.font_collection = collection;
				obs_log(LOG_DEBUG, "DirectWrite font collection rebuilt with %d downloaded files",
					added);
				return;
			}
		}
		obs_log(LOG_WARNING, "DirectWrite font set build failed; using system fonts only");
	}

	f.font_collection.Reset();
	if (FAILED(f.dwrite->GetSystemFontCollection(&f.font_collection)))
		obs_log(LOG_WARNING, "GetSystemFontCollection failed");
}

void set_visibility_recursive(const litehtml::element::ptr &el, litehtml::visibility vis)
{
	if (!el)
		return;
	el->css_w().set_visibility(vis);
	for (const auto &ch : el->children())
		set_visibility_recursive(ch, vis);
}

void isolate_element(const litehtml::element::ptr &root, const litehtml::element::ptr &target)
{
	set_visibility_recursive(root, litehtml::visibility_hidden);
	set_visibility_recursive(target, litehtml::visibility_visible);
	for (auto p = target ? target->parent() : nullptr; p; p = p->parent())
		p->css_w().set_visibility(litehtml::visibility_visible);
}

class D2DDocumentContainer final : public litehtml::document_container {
public:
	D2DDocumentContainer(D2DFactories &factories, uint32_t width, uint32_t height)
		: factories_(factories),
		  width_(static_cast<int>(width)),
		  height_(static_cast<int>(height))
	{
	}

	void set_active_target(ID2D1RenderTarget *rt)
	{
		active_rt_ = rt;
		clip_depth_ = 0;
	}

	void flush_clips()
	{
		while (active_rt_ && clip_depth_ > 0) {
			active_rt_->PopAxisAlignedClip();
			--clip_depth_;
		}
	}

	litehtml::uint_ptr create_font(const char *faceName, int size, int weight, litehtml::font_style italic,
				       unsigned int decoration, litehtml::font_metrics *fm) override
	{
		const float font_px = static_cast<float>(std::clamp(size, 6, 1024));
		const auto dw_weight = static_cast<DWRITE_FONT_WEIGHT>(std::clamp(weight, 100, 999));
		const DWRITE_FONT_STYLE dw_style = (italic == litehtml::font_style_italic) ? DWRITE_FONT_STYLE_ITALIC
											   : DWRITE_FONT_STYLE_NORMAL;

		const std::wstring family = resolve_font_family(factories_.font_collection.Get(), faceName);

		auto *font = new D2DFont();
		font->size = font_px;
		font->decoration = decoration;

		HRESULT hr = factories_.dwrite->CreateTextFormat(family.c_str(), factories_.font_collection.Get(),
								 dw_weight, dw_style, DWRITE_FONT_STRETCH_NORMAL,
								 font_px, L"", &font->format);
		if (FAILED(hr)) {
			hr = factories_.dwrite->CreateTextFormat(L"Segoe UI", nullptr, dw_weight, dw_style,
								 DWRITE_FONT_STRETCH_NORMAL, font_px, L"",
								 &font->format);
		}
		if (SUCCEEDED(hr) && font->format) {
			font->format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
		}

		int ascent = static_cast<int>(std::lround(font_px * 0.80f));
		int descent = static_cast<int>(std::lround(font_px * 0.20f));
		int height = static_cast<int>(std::lround(font_px * 1.20f));
		int x_height = static_cast<int>(std::lround(font_px * 0.50f));

		if (factories_.font_collection) {
			UINT32 idx = 0;
			BOOL exists = FALSE;
			if (SUCCEEDED(factories_.font_collection->FindFamilyName(family.c_str(), &idx, &exists)) &&
			    exists) {
				ComPtr<IDWriteFontFamily> dw_family;
				if (SUCCEEDED(factories_.font_collection->GetFontFamily(idx, &dw_family))) {
					ComPtr<IDWriteFont> dw_font;
					if (SUCCEEDED(dw_family->GetFirstMatchingFont(
						    dw_weight, DWRITE_FONT_STRETCH_NORMAL, dw_style, &dw_font))) {
						DWRITE_FONT_METRICS m = {};
						dw_font->GetMetrics(&m);
						if (m.designUnitsPerEm > 0) {
							const float scale =
								font_px / static_cast<float>(m.designUnitsPerEm);
							ascent = static_cast<int>(std::lround(m.ascent * scale));
							descent = static_cast<int>(std::lround(m.descent * scale));
							height = static_cast<int>(std::lround(
								(m.ascent + m.descent + m.lineGap) * scale));
							x_height = static_cast<int>(std::lround(m.xHeight * scale));
						}
					}
				}
			}
		}

		font->ascent = std::max(1, ascent);
		font->descent = std::max(0, descent);
		font->height = std::max(font->ascent + font->descent, height);

		if (fm) {
			fm->ascent = font->ascent;
			fm->descent = font->descent;
			fm->height = font->height;
			fm->x_height = std::max(1, x_height);
			fm->draw_spaces = (decoration != litehtml::font_decoration_none);
		}

		return reinterpret_cast<litehtml::uint_ptr>(font);
	}

	void delete_font(litehtml::uint_ptr hFont) override { delete reinterpret_cast<D2DFont *>(hFont); }

	int text_width(const char *text, litehtml::uint_ptr hFont) override
	{
		auto *font = reinterpret_cast<D2DFont *>(hFont);
		if (!text || !text[0] || !font || !font->format)
			return 0;

		const std::wstring wtext = utf8_to_wide(text);
		if (wtext.empty())
			return 0;

		ComPtr<IDWriteTextLayout> layout;
		HRESULT hr = factories_.dwrite->CreateTextLayout(wtext.c_str(), static_cast<UINT32>(wtext.size()),
								 font->format.Get(), 100000.0f, 100000.0f, &layout);
		if (FAILED(hr) || !layout)
			return 0;

		DWRITE_TEXT_METRICS metrics = {};
		if (FAILED(layout->GetMetrics(&metrics)))
			return 0;

		return static_cast<int>(std::ceil(metrics.widthIncludingTrailingWhitespace));
	}

	void draw_text(litehtml::uint_ptr hdc, const char *text, litehtml::uint_ptr hFont, litehtml::web_color color,
		       const litehtml::position &pos) override
	{
		auto *rt = reinterpret_cast<ID2D1RenderTarget *>(hdc);
		auto *font = reinterpret_cast<D2DFont *>(hFont);
		if (!rt || !text || !text[0] || !font || !font->format || color.alpha == 0)
			return;

		const std::wstring wtext = utf8_to_wide(text);
		if (wtext.empty())
			return;

		ComPtr<IDWriteTextLayout> layout;
		const float max_w = std::max(1.0f, static_cast<float>(pos.width) + 16.0f);
		const float max_h = std::max(1.0f, static_cast<float>(pos.height) + 16.0f);
		HRESULT hr = factories_.dwrite->CreateTextLayout(wtext.c_str(), static_cast<UINT32>(wtext.size()),
								 font->format.Get(), max_w, max_h, &layout);
		if (FAILED(hr) || !layout)
			return;

		const DWRITE_TEXT_RANGE full_range = {0, static_cast<UINT32>(wtext.size())};
		if (font->decoration & litehtml::font_decoration_underline)
			layout->SetUnderline(TRUE, full_range);
		if (font->decoration & litehtml::font_decoration_linethrough)
			layout->SetStrikethrough(TRUE, full_range);

		ComPtr<ID2D1SolidColorBrush> brush;
		if (FAILED(rt->CreateSolidColorBrush(to_d2d_color(color), &brush)) || !brush)
			return;

		const D2D1_POINT_2F origin = D2D1::Point2F(static_cast<float>(pos.x), static_cast<float>(pos.y));
		rt->DrawTextLayout(origin, layout.Get(), brush.Get(), D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);

		if (font->decoration & litehtml::font_decoration_overline) {
			const float y = static_cast<float>(pos.y) + 1.0f;
			rt->DrawLine(D2D1::Point2F(static_cast<float>(pos.x), y),
				     D2D1::Point2F(static_cast<float>(pos.right()), y), brush.Get(), 1.0f);
		}
	}

	int pt_to_px(int pt) const override
	{
		return static_cast<int>(std::lround(static_cast<double>(pt) * 96.0 / 72.0));
	}

	int get_default_font_size() const override { return 16; }

	const char *get_default_font_name() const override { return "Segoe UI"; }

	void draw_list_marker(litehtml::uint_ptr hdc, const litehtml::list_marker &marker) override
	{
		auto *rt = reinterpret_cast<ID2D1RenderTarget *>(hdc);
		if (!rt || marker.color.alpha == 0)
			return;

		ComPtr<ID2D1SolidColorBrush> brush;
		if (FAILED(rt->CreateSolidColorBrush(to_d2d_color(marker.color), &brush)) || !brush)
			return;

		const D2D1_RECT_F r =
			D2D1::RectF(static_cast<float>(marker.pos.left()), static_cast<float>(marker.pos.top()),
				    static_cast<float>(marker.pos.right()), static_cast<float>(marker.pos.bottom()));

		switch (marker.marker_type) {
		case litehtml::list_style_type_disc: {
			const float rx = std::max(2.0f, (r.right - r.left) * 0.5f);
			const float ry = std::max(2.0f, (r.bottom - r.top) * 0.5f);
			const D2D1_ELLIPSE e = D2D1::Ellipse(
				D2D1::Point2F((r.left + r.right) * 0.5f, (r.top + r.bottom) * 0.5f), rx, ry);
			rt->FillEllipse(e, brush.Get());
			break;
		}
		case litehtml::list_style_type_circle: {
			const float rx = std::max(2.0f, (r.right - r.left) * 0.5f);
			const float ry = std::max(2.0f, (r.bottom - r.top) * 0.5f);
			const D2D1_ELLIPSE e = D2D1::Ellipse(
				D2D1::Point2F((r.left + r.right) * 0.5f, (r.top + r.bottom) * 0.5f), rx, ry);
			rt->DrawEllipse(e, brush.Get(), 1.5f);
			break;
		}
		case litehtml::list_style_type_square:
			rt->FillRectangle(r, brush.Get());
			break;
		case litehtml::list_style_type_none:
			break;
		default: {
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
	}

	void load_image(const char *, const char *, bool) override {}

	void get_image_size(const char *, const char *, litehtml::size &sz) override
	{
		sz.width = 0;
		sz.height = 0;
	}

	void draw_background(litehtml::uint_ptr hdc, const std::vector<litehtml::background_paint> &bg) override
	{
		auto *rt = reinterpret_cast<ID2D1RenderTarget *>(hdc);
		if (!rt || bg.empty())
			return;

		const auto &base = bg.back();
		if (base.color.alpha == 0)
			return;

		ComPtr<ID2D1SolidColorBrush> brush;
		if (FAILED(rt->CreateSolidColorBrush(to_d2d_color(base.color), &brush)) || !brush)
			return;

		const D2D1_RECT_F rect = D2D1::RectF(static_cast<float>(base.border_box.left()),
						     static_cast<float>(base.border_box.top()),
						     static_cast<float>(base.border_box.right()),
						     static_cast<float>(base.border_box.bottom()));

		const float rx = static_cast<float>(
			std::max({base.border_radius.top_left_x, base.border_radius.top_right_x,
				  base.border_radius.bottom_left_x, base.border_radius.bottom_right_x}));
		const float ry = static_cast<float>(
			std::max({base.border_radius.top_left_y, base.border_radius.top_right_y,
				  base.border_radius.bottom_left_y, base.border_radius.bottom_right_y}));

		if (rx > 0.0f || ry > 0.0f) {
			rt->FillRoundedRectangle(D2D1::RoundedRect(rect, rx, ry), brush.Get());
		} else {
			rt->FillRectangle(rect, brush.Get());
		}
	}

	void draw_borders(litehtml::uint_ptr hdc, const litehtml::borders &borders, const litehtml::position &draw_pos,
			  bool) override
	{
		auto *rt = reinterpret_cast<ID2D1RenderTarget *>(hdc);
		if (!rt)
			return;

		const float l = static_cast<float>(draw_pos.left());
		const float t = static_cast<float>(draw_pos.top());
		const float r = static_cast<float>(draw_pos.right());
		const float b = static_cast<float>(draw_pos.bottom());

		auto draw_edge = [&](const litehtml::border &edge, const D2D1_RECT_F &rect) {
			if (edge.width <= 0 || edge.style == litehtml::border_style_none ||
			    edge.style == litehtml::border_style_hidden || edge.color.alpha == 0)
				return;
			ComPtr<ID2D1SolidColorBrush> brush;
			if (SUCCEEDED(rt->CreateSolidColorBrush(to_d2d_color(edge.color), &brush)) && brush)
				rt->FillRectangle(rect, brush.Get());
		};

		draw_edge(borders.top, D2D1::RectF(l, t, r, t + static_cast<float>(borders.top.width)));
		draw_edge(borders.bottom, D2D1::RectF(l, b - static_cast<float>(borders.bottom.width), r, b));
		draw_edge(borders.left, D2D1::RectF(l, t, l + static_cast<float>(borders.left.width), b));
		draw_edge(borders.right, D2D1::RectF(r - static_cast<float>(borders.right.width), t, r, b));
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

		std::wstring w = utf8_to_wide(text.c_str());
		if (tt == litehtml::text_transform_uppercase) {
			for (wchar_t &ch : w)
				ch = static_cast<wchar_t>(std::towupper(ch));
		} else if (tt == litehtml::text_transform_lowercase) {
			for (wchar_t &ch : w)
				ch = static_cast<wchar_t>(std::towlower(ch));
		} else if (tt == litehtml::text_transform_capitalize) {
			bool start_word = true;
			for (wchar_t &ch : w) {
				if (std::iswspace(ch)) {
					start_word = true;
				} else if (start_word) {
					ch = static_cast<wchar_t>(std::towupper(ch));
					start_word = false;
				}
			}
		}
		text = wide_to_utf8(w);
	}

	void import_css(litehtml::string &, const litehtml::string &, litehtml::string &) override {}

	void set_clip(const litehtml::position &pos, const litehtml::border_radiuses &) override
	{
		if (!active_rt_)
			return;
		const D2D1_RECT_F rect = D2D1::RectF(static_cast<float>(pos.left()), static_cast<float>(pos.top()),
						     static_cast<float>(pos.right()), static_cast<float>(pos.bottom()));
		active_rt_->PushAxisAlignedClip(rect, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
		++clip_depth_;
	}

	void del_clip() override
	{
		if (!active_rt_ || clip_depth_ <= 0)
			return;
		active_rt_->PopAxisAlignedClip();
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
	D2DFactories &factories_;
	int width_ = 0;
	int height_ = 0;
	ID2D1RenderTarget *active_rt_ = nullptr;
	int clip_depth_ = 0;
};

bool rasterize_doc_to_bitmap(D2DFactories &factories, D2DDocumentContainer &container,
			     const litehtml::document::ptr &doc, uint32_t bmp_w, uint32_t bmp_h, int draw_offset_x,
			     int draw_offset_y, RenderedBitmap &out)
{
	if (bmp_w == 0 || bmp_h == 0)
		return false;

	ComPtr<IWICBitmap> wic_bitmap;
	HRESULT hr = factories.wic->CreateBitmap(bmp_w, bmp_h, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnDemand,
						 &wic_bitmap);
	if (FAILED(hr) || !wic_bitmap) {
		obs_log(LOG_ERROR, "WIC CreateBitmap(%ux%u) failed (0x%08lX)", bmp_w, bmp_h,
			static_cast<unsigned long>(hr));
		return false;
	}

	const D2D1_RENDER_TARGET_PROPERTIES rt_props = D2D1::RenderTargetProperties(
		D2D1_RENDER_TARGET_TYPE_DEFAULT,
		D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96.0f, 96.0f);

	ComPtr<ID2D1RenderTarget> rt;
	hr = factories.d2d->CreateWicBitmapRenderTarget(wic_bitmap.Get(), rt_props, &rt);
	if (FAILED(hr) || !rt) {
		obs_log(LOG_ERROR, "CreateWicBitmapRenderTarget failed (0x%08lX)", static_cast<unsigned long>(hr));
		return false;
	}

	rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
	rt->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);

	container.set_active_target(rt.Get());
	rt->BeginDraw();
	rt->Clear(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.0f));

	const litehtml::position clip(0, 0, static_cast<int>(bmp_w), static_cast<int>(bmp_h));
	doc->draw(reinterpret_cast<litehtml::uint_ptr>(rt.Get()), draw_offset_x, draw_offset_y, &clip);
	container.flush_clips();
	container.set_active_target(nullptr);

	hr = rt->EndDraw();
	rt.Reset(); // Flush WIC bitmap before locking for pixel readout
	if (FAILED(hr)) {
		obs_log(LOG_ERROR, "D2D EndDraw failed (0x%08lX)", static_cast<unsigned long>(hr));
		return false;
	}

	const WICRect lock_rect = {0, 0, static_cast<INT>(bmp_w), static_cast<INT>(bmp_h)};
	ComPtr<IWICBitmapLock> lock;
	hr = wic_bitmap->Lock(&lock_rect, WICBitmapLockRead, &lock);
	if (FAILED(hr) || !lock)
		return false;

	UINT buf_size = 0;
	UINT stride = 0;
	BYTE *src_ptr = nullptr;
	if (FAILED(lock->GetStride(&stride)) || FAILED(lock->GetDataPointer(&buf_size, &src_ptr)) || !src_ptr)
		return false;

	const size_t row_bytes = static_cast<size_t>(bmp_w) * 4u;
	out.width = bmp_w;
	out.height = bmp_h;
	out.bgra.resize(row_bytes * static_cast<size_t>(bmp_h));

	if (stride == row_bytes) {
		std::memcpy(out.bgra.data(), src_ptr, out.bgra.size());
	} else {
		for (uint32_t y = 0; y < bmp_h; ++y) {
			std::memcpy(out.bgra.data() + static_cast<size_t>(y) * row_bytes,
				    src_ptr + static_cast<size_t>(y) * stride, row_bytes);
		}
	}

	return true;
}

} // namespace

struct HtmlRasterizer::Impl {
	D2DFactories factories;
	bool com_initialized = false;
	bool ready = false;
};

HtmlRasterizer::HtmlRasterizer() : impl_(std::make_unique<Impl>()) {}

HtmlRasterizer::~HtmlRasterizer()
{
	shutdown();
}

bool HtmlRasterizer::initialize()
{
	if (impl_->ready)
		return true;

	const HRESULT com_hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
	if (SUCCEEDED(com_hr)) {
		impl_->com_initialized = true;
	} else if (com_hr != RPC_E_CHANGED_MODE) {
		obs_log(LOG_ERROR, "CoInitializeEx failed (0x%08lX)", static_cast<unsigned long>(com_hr));
		return false;
	}

	HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
				      IID_PPV_ARGS(&impl_->factories.wic));
	if (FAILED(hr)) {
		obs_log(LOG_ERROR, "WICImagingFactory creation failed (0x%08lX)", static_cast<unsigned long>(hr));
		shutdown();
		return false;
	}

	hr = D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, impl_->factories.d2d.GetAddressOf());
	if (FAILED(hr)) {
		obs_log(LOG_ERROR, "D2D1CreateFactory failed (0x%08lX)", static_cast<unsigned long>(hr));
		shutdown();
		return false;
	}

	hr = DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
				 reinterpret_cast<IUnknown **>(impl_->factories.dwrite.GetAddressOf()));
	if (FAILED(hr)) {
		obs_log(LOG_ERROR, "DWriteCreateFactory failed (0x%08lX)", static_cast<unsigned long>(hr));
		shutdown();
		return false;
	}

	impl_->factories.dwrite.As(&impl_->factories.dwrite5);
	rebuild_font_collection(impl_->factories, fonts::font_epoch());

	impl_->ready = true;
	return true;
}

void HtmlRasterizer::shutdown()
{
	if (!impl_)
		return;

	impl_->factories.font_collection.Reset();
	impl_->factories.dwrite5.Reset();
	impl_->factories.dwrite.Reset();
	impl_->factories.d2d.Reset();
	impl_->factories.wic.Reset();
	impl_->ready = false;

	if (impl_->com_initialized) {
		CoUninitialize();
		impl_->com_initialized = false;
	}
}

// Tight ink bounds and alpha-weighted average color of a premultiplied BGRA heading bitmap.
static void measure_ink(HeadingSurface &surf)
{
	const auto &bmp = surf.bitmap;
	int x0 = static_cast<int>(bmp.width), y0 = static_cast<int>(bmp.height), x1 = -1, y1 = -1;
	double sr = 0.0, sg = 0.0, sb = 0.0, sa = 0.0;
	for (uint32_t y = 0; y < bmp.height; ++y) {
		const uint8_t *row = bmp.bgra.data() + static_cast<size_t>(y) * bmp.width * 4;
		for (uint32_t x = 0; x < bmp.width; ++x) {
			const uint8_t a = row[x * 4 + 3];
			if (a < 24)
				continue;
			x0 = std::min(x0, static_cast<int>(x));
			x1 = std::max(x1, static_cast<int>(x));
			y0 = std::min(y0, static_cast<int>(y));
			y1 = std::max(y1, static_cast<int>(y));
			// premultiplied: summed rgb / summed alpha = alpha-weighted straight color
			sb += row[x * 4 + 0];
			sg += row[x * 4 + 1];
			sr += row[x * 4 + 2];
			sa += a;
		}
	}
	if (x1 < 0)
		return;
	surf.ink_x = x0;
	surf.ink_y = y0;
	surf.ink_w = x1 - x0 + 1;
	surf.ink_h = y1 - y0 + 1;
	auto chan = [&](double v) {
		return static_cast<uint8_t>(std::clamp(v / sa * 255.0, 0.0, 255.0));
	};
	surf.ink_r = chan(sr);
	surf.ink_g = chan(sg);
	surf.ink_b = chan(sb);
}
bool HtmlRasterizer::render_layered(const MarkdownDocument &md_doc, uint32_t width, uint32_t height,
				    LayeredRenderOutput &out)
{
	if (!impl_->ready || width == 0 || height == 0)
		return false;

	const uint64_t epoch = fonts::font_epoch();
	if (epoch != impl_->factories.font_epoch)
		rebuild_font_collection(impl_->factories, epoch);

	D2DDocumentContainer container(impl_->factories, width, height);
	auto doc = litehtml::document::createFromString(md_doc.html.c_str(), &container);
	if (!doc || !doc->root())
		return false;

	doc->render(static_cast<int>(width));

	struct FoundHeading {
		const HeadingAnnotation *ann = nullptr;
		litehtml::element::ptr el;
		litehtml::position pos;
	};
	std::vector<FoundHeading> fx_headings;

	for (const auto &ann : md_doc.headings) {
		if (ann.fx_id < 0 || !ann.fx.active())
			continue;
		const std::string selector = ".mdfx-fx-" + std::to_string(ann.fx_id);
		auto el = doc->root()->select_one(selector);
		if (!el)
			continue;
		const litehtml::position pos = el->get_placement();
		if (pos.width <= 0 || pos.height <= 0)
			continue;
		fx_headings.push_back({&ann, el, pos});
	}

	// Pass 1: Static body (hide FX headings while preserving their exact layout space)
	for (const auto &fh : fx_headings)
		set_visibility_recursive(fh.el, litehtml::visibility_hidden);

	if (!rasterize_doc_to_bitmap(impl_->factories, container, doc, width, height, 0, 0, out.body))
		return false;

	// Pass 2: Rasterize each FX heading individually with padding for wavy/pulse/glow
	out.headings.clear();
	out.headings.reserve(fx_headings.size());

	for (const auto &fh : fx_headings) {
		isolate_element(doc->root(), fh.el);

		const int pad = compute_fx_padding(fh.ann->fx, fh.pos.width, fh.pos.height);
		const uint32_t bmp_w = static_cast<uint32_t>(std::clamp(fh.pos.width + pad * 2, 1, 8192));
		const uint32_t bmp_h = static_cast<uint32_t>(std::clamp(fh.pos.height + pad * 2, 1, 8192));

		HeadingSurface surf;
		surf.fx_id = fh.ann->fx_id;
		surf.draw_x = fh.pos.x - pad;
		surf.draw_y = fh.pos.y - pad;
		surf.content_x = pad;
		surf.content_y = pad;
		surf.content_w = fh.pos.width;
		surf.content_h = fh.pos.height;
		surf.fx = fh.ann->fx;

		if (rasterize_doc_to_bitmap(impl_->factories, container, doc, bmp_w, bmp_h, pad - fh.pos.x,
					    pad - fh.pos.y, surf.bitmap)) {
			measure_ink(surf);
			out.headings.push_back(std::move(surf));
		}
	}

	return true;
}

} // namespace mdfx

#else

namespace mdfx {

struct HtmlRasterizer::Impl {};

HtmlRasterizer::HtmlRasterizer() : impl_(std::make_unique<Impl>()) {}
HtmlRasterizer::~HtmlRasterizer() = default;
bool HtmlRasterizer::initialize()
{
	return false;
}
void HtmlRasterizer::shutdown() {}
bool HtmlRasterizer::render_layered(const MarkdownDocument &, uint32_t, uint32_t, LayeredRenderOutput &)
{
	return false;
}

} // namespace mdfx

#endif
