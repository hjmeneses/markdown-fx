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

#include <obs-frontend-api.h>
#include <obs.hpp>

#include <QTimer>
#include <QToolButton>
#include <QWidget>

#include <cstdint>
#include <string>
#include <vector>

class QHBoxLayout;
class QLabel;

namespace mdfx {

// A source's button: its name, on (checked) while it is on air, and a thin bar along the bottom while
// its entrance or exit plays.
class LauncherButton final : public QToolButton {
	Q_OBJECT

public:
	explicit LauncherButton(QWidget *parent = nullptr);
	// progress < 0: not animating
	void setProgress(float progress);

protected:
	void paintEvent(QPaintEvent *event) override;

private:
	float progress_ = -1.0f;
};

// "Markdown FX: lanzador": a thin bar with one button per Markdown FX source of the scene on air
// (program; in studio mode too). A click on a hidden source shows it and plays its entrance; on a
// visible one it plays its exit, and the source hides when the exit ends (the exit plays even when no
// hide transition is set). Clicks while a source is animating are ignored. The ✎ button shows the main
// Markdown FX dock, so that one can stay closed during a stream. Sources that do not fit go to "⋯".
class LauncherBar final : public QWidget {
	Q_OBJECT

public:
	explicit LauncherBar(QWidget *parent = nullptr);
	~LauncherBar() override;

protected:
	void resizeEvent(QResizeEvent *event) override;

private:
	struct Entry {
		OBSWeakSource source;
		OBSWeakSource parent_scene; // the scene or group holding the item
		int64_t item_id = 0;
		std::string name;
		LauncherButton *button = nullptr;
	};

	static void onFrontendEvent(enum obs_frontend_event event, void *data);
	void clearButtons();
	void refresh();
	void relayout();
	void toggle(size_t index);
	void showMainDock();
	OBSSceneItem findItem(const Entry &e) const;

	QHBoxLayout *row_ = nullptr;
	QToolButton *panel_btn_ = nullptr;
	QToolButton *more_btn_ = nullptr;
	QLabel *empty_ = nullptr;
	std::vector<Entry> entries_;
	std::string signature_; // items on air last time: rebuild the buttons only when it changes
	QTimer timer_;
};

} // namespace mdfx
