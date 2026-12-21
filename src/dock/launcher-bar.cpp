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

#include "launcher-bar.hpp"

#include "source/mdfx-source.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>

#include <QDockWidget>
#include <QHBoxLayout>
#include <QLabel>
#include <QMainWindow>
#include <QMenu>
#include <QPainter>
#include <QSignalBlocker>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace mdfx {
namespace {

constexpr const char *kSourceId = "mdfx_source";
constexpr const char *kMainDockWidget = "mdfxDockHost"; // the Markdown FX dock's host widget, inside its QDockWidget
constexpr int kMaxDepth = 8;                            // nested scenes inside nested scenes...

QString T(const char *key)
{
	return QString::fromUtf8(obs_module_text(key));
}

// Every Markdown FX item that can be on air in `scene`: its own items, and those of the visible groups
// and nested scenes inside it
void collect_items(obs_scene_t *scene, std::vector<OBSSceneItem> &out, int depth)
{
	if (!scene || depth > kMaxDepth)
		return;
	struct Ctx {
		std::vector<OBSSceneItem> *out;
		int depth;
	} ctx{&out, depth};
	obs_scene_enum_items(
		scene,
		[](obs_scene_t *, obs_sceneitem_t *item, void *param) {
			auto *c = static_cast<Ctx *>(param);
			obs_source_t *src = obs_sceneitem_get_source(item);
			const char *id = src ? obs_source_get_unversioned_id(src) : nullptr;
			if (id && std::strcmp(id, kSourceId) == 0) {
				c->out->emplace_back(item);
			} else if (obs_sceneitem_visible(item)) {
				if (obs_sceneitem_is_group(item))
					collect_items(obs_sceneitem_group_get_scene(item), *c->out, c->depth + 1);
				else if (obs_scene_t *nested = obs_scene_from_source(src))
					collect_items(nested, *c->out, c->depth + 1);
			}
			return true;
		},
		&ctx);
}

obs_scene_t *scene_or_group(obs_source_t *source)
{
	if (!source)
		return nullptr;
	obs_scene_t *s = obs_scene_from_source(source);
	return s ? s : obs_group_from_source(source);
}

} // namespace

LauncherButton::LauncherButton(QWidget *parent) : QToolButton(parent)
{
	setCheckable(true);
	setToolButtonStyle(Qt::ToolButtonTextOnly);
	setCursor(Qt::PointingHandCursor);
}

void LauncherButton::setProgress(float progress)
{
	if (progress == progress_)
		return;
	progress_ = progress;
	update();
}

void LauncherButton::paintEvent(QPaintEvent *event)
{
	QToolButton::paintEvent(event);
	if (progress_ < 0.0f)
		return;
	QPainter p(this);
	const QRect r = rect().adjusted(3, 0, -3, -2);
	const int w = static_cast<int>(std::lround(r.width() * std::clamp(progress_, 0.0f, 1.0f)));
	p.fillRect(QRect(r.left(), r.bottom() - 2, w, 3), palette().color(QPalette::Highlight));
}

LauncherBar::LauncherBar(QWidget *parent) : QWidget(parent)
{
	row_ = new QHBoxLayout(this);
	row_->setContentsMargins(4, 4, 4, 4);
	row_->setSpacing(4);

	panel_btn_ = new QToolButton(this);
	panel_btn_->setText(T("Launcher.Panel"));
	panel_btn_->setToolTip(T("Launcher.PanelTip"));
	panel_btn_->setCursor(Qt::PointingHandCursor);
	connect(panel_btn_, &QToolButton::clicked, this, &LauncherBar::showMainDock);
	row_->addWidget(panel_btn_);

	empty_ = new QLabel(T("Launcher.Empty"), this);
	empty_->setEnabled(false); // the theme's dim text
	row_->addWidget(empty_);
	row_->addStretch(1);

	more_btn_ = new QToolButton(this);
	more_btn_->setText(QStringLiteral("⋯"));
	more_btn_->setToolTip(T("Launcher.More"));
	more_btn_->setPopupMode(QToolButton::InstantPopup);
	auto *menu = new QMenu(more_btn_);
	more_btn_->setMenu(menu);
	// The sources that did not fit, with their state at the moment the menu opens
	connect(menu, &QMenu::aboutToShow, this, [this, menu] {
		menu->clear();
		for (size_t i = 0; i < entries_.size(); ++i) {
			LauncherButton *b = entries_[i].button;
			if (b->isVisible())
				continue;
			QAction *a = menu->addAction(QString::fromStdString(entries_[i].name));
			a->setCheckable(true);
			a->setChecked(b->isChecked());
			a->setEnabled(b->isEnabled());
			connect(a, &QAction::triggered, this, [this, i] { toggle(i); });
		}
	});
	more_btn_->hide();
	row_->addWidget(more_btn_);

	setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);

	// Polled: the program scene, its items and their visibility change from many places (scene
	// switches, the eye in Sources, hotkeys, transitions); ten checks a second cost nothing
	timer_.setInterval(100);
	connect(&timer_, &QTimer::timeout, this, &LauncherBar::refresh);
	// Only while a scene collection is loaded: not during startup, a collection switch or exit
	obs_frontend_add_event_callback(onFrontendEvent, this);
}

LauncherBar::~LauncherBar()
{
	obs_frontend_remove_event_callback(onFrontendEvent, this);
}

void LauncherBar::onFrontendEvent(enum obs_frontend_event event, void *data)
{
	auto *self = static_cast<LauncherBar *>(data);
	switch (event) {
	case OBS_FRONTEND_EVENT_FINISHED_LOADING:
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED:
		self->timer_.start();
		self->refresh();
		break;
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGING:
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP:
	case OBS_FRONTEND_EVENT_SCRIPTING_SHUTDOWN:
	case OBS_FRONTEND_EVENT_EXIT:
		self->timer_.stop();
		self->clearButtons();
		break;
	default:
		break;
	}
}

void LauncherBar::clearButtons()
{
	// deleteLater: this can run from a button's own click
	for (auto &e : entries_)
		e.button->deleteLater();
	entries_.clear();
	signature_.clear();
	empty_->setVisible(true);
	more_btn_->hide();
}

OBSSceneItem LauncherBar::findItem(const Entry &e) const
{
	OBSSourceAutoRelease scene_src = obs_weak_source_get_source(e.parent_scene);
	obs_scene_t *scene = scene_or_group(scene_src);
	return scene ? OBSSceneItem(obs_scene_find_sceneitem_by_id(scene, e.item_id)) : OBSSceneItem();
}

void LauncherBar::refresh()
{
	std::vector<OBSSceneItem> items;
	OBSSourceAutoRelease program = obs_frontend_get_current_scene();
	collect_items(obs_scene_from_source(program), items, 0);

	// Rebuild the buttons only when the items on air changed (scene switch, item added, renamed...)
	std::string sig;
	for (const auto &item : items) {
		obs_scene_t *parent = obs_sceneitem_get_scene(item);
		const char *uuid = obs_source_get_uuid(obs_scene_get_source(parent));
		sig += uuid ? uuid : "";
		sig += '#' + std::to_string(obs_sceneitem_get_id(item)) + '#';
		const char *name = obs_source_get_name(obs_sceneitem_get_source(item));
		sig += name ? name : "";
		sig += '\n';
	}
	if (sig != signature_) {
		clearButtons();
		signature_ = sig;
		int pos = row_->indexOf(empty_) + 1;
		for (const auto &item : items) {
			Entry e;
			obs_source_t *src = obs_sceneitem_get_source(item);
			e.source = OBSGetWeakRef(src);
			e.parent_scene = OBSGetWeakRef(obs_scene_get_source(obs_sceneitem_get_scene(item)));
			e.item_id = obs_sceneitem_get_id(item);
			const char *name = obs_source_get_name(src);
			e.name = name ? name : "";
			e.button = new LauncherButton(this);
			const size_t index = entries_.size();
			// toggled, not clicked: a mouse click, the keyboard and accessibility (toggle()) all land here
			connect(e.button, &QToolButton::toggled, this, [this, index] { toggle(index); });
			row_->insertWidget(pos++, e.button);
			entries_.push_back(std::move(e));
		}
		empty_->setVisible(entries_.empty());
	}

	// State of every button: on air, animating
	for (auto &e : entries_) {
		OBSSceneItem item = findItem(e);
		OBSSourceAutoRelease src = obs_weak_source_get_source(e.source);
		AnimStatus status = AnimStatus::Rest;
		float progress = 1.0f;
		if (src)
			anim_status(src, status, progress);
		const bool on_air = item && obs_sceneitem_visible(item) && status != AnimStatus::Gone;
		const bool animating = status == AnimStatus::Entering || status == AnimStatus::Leaving;
		const QString label = QString::fromStdString(e.name);
		const QString text = (on_air ? QStringLiteral("● ") : QStringLiteral("○ ")) + label;
		if (e.button->text() != text)
			e.button->setText(text);
		{
			const QSignalBlocker block(e.button); // the state shown, not a request
			e.button->setChecked(on_air);
		}
		e.button->setProgress(animating ? progress : -1.0f);
		e.button->setToolTip(T(animating ? "Launcher.TipBusy"
				       : on_air  ? "Launcher.TipHide"
						 : "Launcher.TipShow"));
	}

	if (!sig.empty() || !entries_.empty())
		relayout();
	else
		more_btn_->hide();
}

void LauncherBar::relayout()
{
	// The buttons that fit, in order; the rest go to the "⋯" menu
	const QMargins m = row_->contentsMargins();
	const int spacing = row_->spacing();
	int avail = width() - m.left() - m.right() - panel_btn_->sizeHint().width() - spacing;
	int total = 0;
	for (const auto &e : entries_)
		total += e.button->sizeHint().width() + spacing;
	const bool overflow = total > avail;
	if (overflow)
		avail -= more_btn_->sizeHint().width() + spacing;
	int used = 0;
	bool full = false;
	for (auto &e : entries_) {
		const int w = e.button->sizeHint().width() + spacing;
		full = full || used + w > avail;
		e.button->setVisible(!full);
		if (!full)
			used += w;
	}
	more_btn_->setVisible(overflow);
}

void LauncherBar::resizeEvent(QResizeEvent *event)
{
	QWidget::resizeEvent(event);
	relayout();
}

void LauncherBar::toggle(size_t index)
{
	if (index >= entries_.size())
		return;
	const Entry &e = entries_[index];
	OBSSceneItem item = findItem(e);
	OBSSourceAutoRelease src = obs_weak_source_get_source(e.source);
	if (!item || !src) {
		const QSignalBlocker block(entries_[index].button);
		entries_[index].button->setChecked(false);
		return;
	}
	AnimStatus status = AnimStatus::Rest;
	float progress = 1.0f;
	anim_status(src, status, progress);
	// Mid-animation a click would cut it: let it finish
	if (status == AnimStatus::Entering || status == AnimStatus::Leaving) {
		QTimer::singleShot(0, this, &LauncherBar::refresh);
		return;
	}
	if (obs_sceneitem_visible(item) && status != AnimStatus::Gone) {
		// Its exit, then the source hides itself (eye off) when the exit ends
		anim_play_out(src);
	} else {
		if (!obs_sceneitem_visible(item))
			obs_sceneitem_set_visible(item, true);
		// Shown: the entrance (going live starts it too; it starts once)
		anim_play_in(src);
	}
	QTimer::singleShot(0, this, &LauncherBar::refresh);
}

void LauncherBar::showMainDock()
{
	auto *main = static_cast<QMainWindow *>(obs_frontend_get_main_window());
	auto *content = main ? main->findChild<QWidget *>(QString::fromLatin1(kMainDockWidget)) : nullptr;
	QDockWidget *dock = nullptr;
	for (QWidget *w = content; w && !dock; w = w->parentWidget())
		dock = qobject_cast<QDockWidget *>(w);
	if (!dock)
		return;
	dock->setVisible(true);
	dock->raise();
	if (dock->isFloating())
		dock->activateWindow();
}

} // namespace mdfx
