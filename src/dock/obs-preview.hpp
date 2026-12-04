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

#include <obs.hpp>

#include <QWidget>

#include <mutex>

class ObsPreviewWidget : public QWidget {
	Q_OBJECT

public:
	explicit ObsPreviewWidget(QWidget *parent = nullptr);
	~ObsPreviewWidget() override;

	void setSource(obs_source_t *source);
	void destroyDisplay();

	QPaintEngine *paintEngine() const override { return nullptr; }

protected:
	void showEvent(QShowEvent *event) override;
	void hideEvent(QHideEvent *event) override;
	void resizeEvent(QResizeEvent *event) override;

private:
	void ensureDisplay();
	static void drawCallback(void *data, uint32_t cx, uint32_t cy);

	obs_display_t *display_ = nullptr;
	std::mutex source_mutex_;
	OBSWeakSource weak_source_;
};
