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

#include "obs-preview.hpp"

#include <graphics/graphics.h>
#include <graphics/vec4.h>

#include <QResizeEvent>
#include <QShowEvent>

#include <algorithm>
#include <cmath>

ObsPreviewWidget::ObsPreviewWidget(QWidget *parent) : QWidget(parent)
{
	setAttribute(Qt::WA_PaintOnScreen);
	setAttribute(Qt::WA_StaticContents);
	setAttribute(Qt::WA_NoSystemBackground);
	setAttribute(Qt::WA_OpaquePaintEvent);
	setAttribute(Qt::WA_DontCreateNativeAncestors);
	setAttribute(Qt::WA_NativeWindow);
	setMinimumHeight(130);
}

ObsPreviewWidget::~ObsPreviewWidget()
{
	destroyDisplay();
}

void ObsPreviewWidget::setSource(obs_source_t *source)
{
	std::lock_guard<std::mutex> lock(source_mutex_);
	weak_source_ = source ? OBSGetWeakRef(source) : OBSWeakSource{};
}

void ObsPreviewWidget::destroyDisplay()
{
	if (display_) {
		obs_display_remove_draw_callback(display_, drawCallback, this);
		obs_display_destroy(display_);
		display_ = nullptr;
	}
	std::lock_guard<std::mutex> lock(source_mutex_);
	weak_source_ = nullptr;
}

void ObsPreviewWidget::ensureDisplay()
{
	if (display_ || !isVisible())
		return;

	const qreal dpr = devicePixelRatioF();
	const uint32_t cx = static_cast<uint32_t>(std::max<int>(1, static_cast<int>(std::lround(width() * dpr))));
	const uint32_t cy = static_cast<uint32_t>(std::max<int>(1, static_cast<int>(std::lround(height() * dpr))));

	gs_init_data init = {};
	init.cx = cx;
	init.cy = cy;
	init.format = GS_BGRA;
	init.zsformat = GS_ZS_NONE;
#ifdef _WIN32
	init.window.hwnd = reinterpret_cast<void *>(winId());
#elif defined(__APPLE__)
	init.window.view = reinterpret_cast<id>(winId());
#else
	init.window.id = static_cast<uint32_t>(winId());
#endif

	display_ = obs_display_create(&init, 0xFF14171C);
	if (display_)
		obs_display_add_draw_callback(display_, drawCallback, this);
}

void ObsPreviewWidget::showEvent(QShowEvent *event)
{
	QWidget::showEvent(event);
	ensureDisplay();
}

void ObsPreviewWidget::hideEvent(QHideEvent *event)
{
	if (display_) {
		obs_display_remove_draw_callback(display_, drawCallback, this);
		obs_display_destroy(display_);
		display_ = nullptr;
	}
	QWidget::hideEvent(event);
}

void ObsPreviewWidget::resizeEvent(QResizeEvent *event)
{
	QWidget::resizeEvent(event);
	if (!display_) {
		ensureDisplay();
		return;
	}
	const qreal dpr = devicePixelRatioF();
	const uint32_t cx = static_cast<uint32_t>(std::max<int>(1, static_cast<int>(std::lround(width() * dpr))));
	const uint32_t cy = static_cast<uint32_t>(std::max<int>(1, static_cast<int>(std::lround(height() * dpr))));
	obs_display_resize(display_, cx, cy);
}

void ObsPreviewWidget::drawCallback(void *data, uint32_t cx, uint32_t cy)
{
	auto *self = static_cast<ObsPreviewWidget *>(data);

	OBSSourceAutoRelease src;
	{
		std::lock_guard<std::mutex> lock(self->source_mutex_);
		if (self->weak_source_)
			src = obs_weak_source_get_source(self->weak_source_);
	}

	if (!src || cx == 0 || cy == 0)
		return;

	const uint32_t src_w = std::max<uint32_t>(1u, obs_source_get_width(src));
	const uint32_t src_h = std::max<uint32_t>(1u, obs_source_get_height(src));

	const float scale = std::min(static_cast<float>(cx) / static_cast<float>(src_w),
				     static_cast<float>(cy) / static_cast<float>(src_h));
	const int view_w = std::max(1, static_cast<int>(std::lround(src_w * scale)));
	const int view_h = std::max(1, static_cast<int>(std::lround(src_h * scale)));
	const int view_x = (static_cast<int>(cx) - view_w) / 2;
	const int view_y = (static_cast<int>(cy) - view_h) / 2;

	gs_viewport_push();
	gs_projection_push();
	gs_set_viewport(view_x, view_y, view_w, view_h);
	gs_ortho(0.0f, static_cast<float>(src_w), 0.0f, static_cast<float>(src_h), -100.0f, 100.0f);

	obs_source_video_render(src);

	gs_projection_pop();
	gs_viewport_pop();
}
