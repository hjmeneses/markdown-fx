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

#include "mdfx-dock.hpp"

#include "canvas-view.hpp"
#include "markdown-editor.hpp"
#include "obs-preview.hpp"
#include "undo-commands.hpp"
#include "panels/anim-panel.hpp"
#include "source/mdfx-source.hpp"
#include "panels/effects-panel.hpp"
#include "panels/text-panel.hpp"
#include "widgets/card-button.hpp"
#include "widgets/context-toolbar.hpp"
#include "fonts/font-catalog.hpp"
#include "fonts/font-manager.hpp"
#include "model/templates.hpp"

#include <obs-module.h>
#include <plugin-support.h>

#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QFile>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPainter>
#include <QPushButton>
#include <QResizeEvent>
#include <QShortcut>
#include <QSplitter>
#include <QStackedWidget>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <set>
#include <vector>

namespace {

constexpr const char *kSourceId = "mdfx_source";
constexpr const char *kStructureSignals[] = {"source_create", "source_remove", "source_rename"};
constexpr int kNarrowWidth = 620; // below this the side panel goes under the canvas

QString T(const char *key)
{
	return QString::fromUtf8(obs_module_text(key));
}

QToolButton *iconButton(const QString &text, const QString &tip, QWidget *parent)
{
	auto *b = new QToolButton(parent);
	b->setText(text);
	b->setToolTip(tip);
	b->setCursor(Qt::PointingHandCursor);
	return b;
}

// Small padlock for locked layers in the list
QIcon lockIcon()
{
	QPixmap pm(32, 32);
	pm.setDevicePixelRatio(2.0);
	pm.fill(Qt::transparent);
	QPainter p(&pm);
	p.setRenderHint(QPainter::Antialiasing);
	p.setPen(QPen(mdfx::theme::kMuted, 1.4));
	p.setBrush(Qt::NoBrush);
	p.drawArc(QRectF(4.5, 2, 7, 8), 0, 180 * 16);
	p.drawLine(QPointF(4.5, 6), QPointF(4.5, 8));
	p.drawLine(QPointF(11.5, 6), QPointF(11.5, 8));
	p.setBrush(mdfx::theme::kMuted);
	p.drawRoundedRect(QRectF(3, 7.5, 10, 7), 1.5, 1.5);
	return QIcon(pm);
}

} // namespace

MdfxDock::MdfxDock(QWidget *parent) : QWidget(parent)
{
	setObjectName("mdfxDock");
	setAttribute(Qt::WA_StyledBackground);

	undo_stack_ = new QUndoStack(this);
	undo_stack_->setUndoLimit(100);

	comp_ = mdfx::default_composition(1920, 1080);

	buildUi();
	applyStylesheet();
	connectSignals();

	refresh_timer_.setSingleShot(true);
	refresh_timer_.setInterval(150);
	connect(&refresh_timer_, &QTimer::timeout, this, &MdfxDock::refreshSources);

	signal_handler_t *sh = obs_get_signal_handler();
	for (const char *s : kStructureSignals)
		signal_handler_connect(sh, s, onObsStructure, this);
	signal_handler_connect(sh, "source_update", onObsSourceUpdate, this);
	obs_frontend_add_event_callback(onFrontendEvent, this);

	scheduleSourceRefresh();
}

MdfxDock::~MdfxDock()
{
	alive_ = false;
	refresh_timer_.stop();

	signal_handler_t *sh = obs_get_signal_handler();
	for (const char *s : kStructureSignals)
		signal_handler_disconnect(sh, s, onObsStructure, this);
	signal_handler_disconnect(sh, "source_update", onObsSourceUpdate, this);
	obs_frontend_remove_event_callback(onFrontendEvent, this);

	clearActiveSource();
}

void MdfxDock::buildUi()
{
	auto *root = new QVBoxLayout(this);
	root->setContentsMargins(0, 0, 0, 0);
	root->setSpacing(0);

	// ── Header: source · undo/redo · live/apply ──────────────────────────
	auto *header = new QFrame(this);
	header->setObjectName("mdfxHeader");
	header_grid_ = new QGridLayout(header);
	header_grid_->setContentsMargins(8, 6, 8, 6);
	header_grid_->setHorizontalSpacing(6);
	header_grid_->setVerticalSpacing(4);
	header_a_ = new QWidget(header); // source picker
	header_b_ = new QWidget(header); // undo/redo · preview · live/apply
	auto *ha = new QHBoxLayout(header_a_);
	auto *hb = new QHBoxLayout(header_b_);
	for (auto *l : {ha, hb}) {
		l->setContentsMargins(0, 0, 0, 0);
		l->setSpacing(6);
	}

	source_combo_ = new QComboBox(header);
	source_combo_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	source_combo_->setMinimumWidth(120);
	btn_new_source_ = new QPushButton(T("Dock.NewSource"), header);
	btn_new_source_->setCursor(Qt::PointingHandCursor);

	btn_undo_ = iconButton("↶", T("Dock.Undo"), header);
	btn_redo_ = iconButton("↷", T("Dock.Redo"), header);
	btn_undo_->setEnabled(false);
	btn_redo_->setEnabled(false);

	btn_gpu_preview_ = iconButton(T("Dock.GpuPreview"), T("Dock.GpuPreviewTip"), header);
	btn_gpu_preview_->setCheckable(true);

	chk_live_ = new QCheckBox(T("Dock.Live"), header);
	chk_live_->setChecked(true);
	btn_apply_ = new QPushButton(T("Dock.Apply"), header);
	btn_apply_->setObjectName("mdfxPrimaryBtn");
	btn_apply_->setCursor(Qt::PointingHandCursor);

	ha->addWidget(source_combo_, 1);
	ha->addWidget(btn_new_source_);
	hb->addWidget(btn_undo_);
	hb->addWidget(btn_redo_);
	hb->addWidget(btn_gpu_preview_);
	hb->addStretch(1);
	hb->addWidget(chk_live_);
	hb->addWidget(btn_apply_);
	header_grid_->addWidget(header_a_, 0, 0);
	header_grid_->addWidget(header_b_, 0, 1);
	header_grid_->setColumnStretch(0, 1);
	root->addWidget(header);

	main_split_ = new QSplitter(Qt::Horizontal, this);
	main_split_->setChildrenCollapsible(false);
	main_split_->setHandleWidth(1);

	// ── Side panel: Text · Effects · Layers ──────────────────────────────
	side_panel_ = new QWidget(main_split_);
	side_panel_->setMinimumWidth(250);
	auto *sl = new QVBoxLayout(side_panel_);
	sl->setContentsMargins(8, 8, 8, 0);
	sl->setSpacing(6);

	auto *tabs = new QFrame(side_panel_);
	tabs->setObjectName("mdfxSideTabs");
	auto *tl = new QHBoxLayout(tabs);
	tl->setContentsMargins(3, 3, 3, 3);
	tl->setSpacing(2);
	auto *tabGroup = new QButtonGroup(this);
	tabGroup->setExclusive(true);
	const char *tab_keys[TabCount] = {"Dock.Tab.Text", "Dock.Tab.Effects", "Dock.Tab.Anim", "Dock.Tab.Layers"};
	for (int i = 0; i < TabCount; ++i) {
		auto *b = new QToolButton(tabs);
		b->setObjectName("mdfxSideTab");
		b->setText(T(tab_keys[i]));
		b->setCheckable(true);
		b->setCursor(Qt::PointingHandCursor);
		b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		tabGroup->addButton(b, i);
		tl->addWidget(b);
		side_tabs_[static_cast<size_t>(i)] = b;
	}
	sl->addWidget(tabs);

	side_stack_ = new QStackedWidget(side_panel_);
	text_panel_ = new mdfx::TextPanel(side_stack_);
	effects_panel_ = new mdfx::EffectsPanel(side_stack_);
	anim_panel_ = new mdfx::AnimPanel(side_stack_);
	side_stack_->addWidget(text_panel_);
	side_stack_->addWidget(effects_panel_);
	side_stack_->addWidget(anim_panel_);
	side_stack_->addWidget(buildLayersPage(side_stack_));
	sl->addWidget(side_stack_, 1);
	connect(tabGroup, &QButtonGroup::idClicked, this, &MdfxDock::showSideTab);

	// ── Workspace: contextual bar + canvas ───────────────────────────────
	workspace_ = new QWidget(main_split_);
	auto *wl = new QVBoxLayout(workspace_);
	wl->setContentsMargins(8, 8, 8, 8);
	wl->setSpacing(6);

	context_bar_ = new mdfx::ContextToolbar(workspace_);
	wl->addWidget(context_bar_);

	empty_hint_ = new QLabel(T("Dock.EmptyHint"), workspace_);
	empty_hint_->setObjectName("mdfxHint");
	empty_hint_->setAlignment(Qt::AlignCenter);
	empty_hint_->setMinimumHeight(context_bar_->sizeHint().height());
	wl->addWidget(empty_hint_);

	// GPU view above the canvas, split by a handle the user drags to size it
	preview_split_ = new QSplitter(Qt::Vertical, workspace_);
	preview_split_->setObjectName("mdfxPreviewSplit");
	preview_split_->setChildrenCollapsible(false);
	preview_split_->setHandleWidth(7);

	gpu_preview_ = new ObsPreviewWidget(preview_split_);
	gpu_preview_->setMinimumHeight(80);
	preview_split_->addWidget(gpu_preview_);

	canvas_view_ = new mdfx::CanvasView(preview_split_);
	canvas_view_->setMinimumHeight(120);
	preview_split_->addWidget(canvas_view_);
	preview_split_->setStretchFactor(0, 0);
	preview_split_->setStretchFactor(1, 1);
	preview_split_->setSizes({200, 400});
	gpu_preview_->setVisible(false);
	wl->addWidget(preview_split_, 1);

	main_split_->addWidget(side_panel_);
	main_split_->addWidget(workspace_);
	main_split_->setStretchFactor(0, 0);
	main_split_->setStretchFactor(1, 1);
	main_split_->setSizes({290, 600});
	root->addWidget(main_split_, 1);

	md_editor_ = new mdfx::MarkdownEditor(this);
	md_editor_->hide();

	showSideTab(TabText);
}

QWidget *MdfxDock::buildLayersPage(QWidget *parent)
{
	auto *page = new QWidget(parent);
	auto *ll = new QVBoxLayout(page);
	ll->setContentsMargins(2, 8, 2, 8);
	ll->setSpacing(6);

	auto *hdr = new QLabel(T("Dock.Layers").toUpper(), page);
	hdr->setObjectName("mdfxSectionLabel");
	ll->addWidget(hdr);

	auto *btns = new QHBoxLayout();
	btns->setSpacing(3);
	btn_layer_up_ = iconButton("↑", T("Dock.LayerUp"), page);
	btn_layer_down_ = iconButton("↓", T("Dock.LayerDown"), page);
	btn_layer_vis_ = iconButton(T("Dock.LayerVisibleShort"), T("Dock.LayerVisible"), page);
	btn_layer_lock_ = iconButton(T("Dock.LayerLockShort"), T("Dock.LayerLock"), page);
	btn_layer_dup_ = iconButton("⧉", T("Dock.LayerDuplicate"), page);
	btn_layer_del_ = iconButton("✕", T("Dock.LayerDelete"), page);
	for (auto *b :
	     {btn_layer_up_, btn_layer_down_, btn_layer_vis_, btn_layer_lock_, btn_layer_dup_, btn_layer_del_})
		btns->addWidget(b);
	btns->addStretch(1);
	ll->addLayout(btns);

	layer_list_ = new QListWidget(page);
	layer_list_->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);
	ll->addWidget(layer_list_, 1);

	auto *hint = new QLabel(T("Dock.LayersHint"), page);
	hint->setObjectName("mdfxHint");
	hint->setWordWrap(true);
	ll->addWidget(hint);
	return page;
}

void MdfxDock::applyStylesheet()
{
	QFile qss(":/mdfx/dock.qss");
	if (qss.open(QIODevice::ReadOnly | QIODevice::Text))
		setStyleSheet(QString::fromUtf8(qss.readAll()));
	else
		obs_log(LOG_WARNING, "dock stylesheet resource not found");
}

void MdfxDock::showSideTab(int tab)
{
	tab = std::clamp(tab, 0, TabCount - 1);
	side_stack_->setCurrentIndex(tab);
	side_tabs_[static_cast<size_t>(tab)]->setChecked(true);
	context_bar_->setEffectsActive(tab == TabEffects);
}

void MdfxDock::resizeEvent(QResizeEvent *event)
{
	QWidget::resizeEvent(event);
	updateResponsiveLayout();
}

void MdfxDock::updateResponsiveLayout()
{
	const bool narrow = width() < kNarrowWidth;
	if (narrow == narrow_ && main_split_->count() == 2)
		return;
	narrow_ = narrow;

	// Header: one row, or the source picker above the actions
	header_grid_->removeWidget(header_a_);
	header_grid_->removeWidget(header_b_);
	header_grid_->addWidget(header_a_, 0, 0);
	header_grid_->addWidget(header_b_, narrow ? 1 : 0, narrow ? 0 : 1);
	header_grid_->setColumnStretch(1, 0);

	if (narrow) {
		// Canvas on top, panel underneath
		main_split_->setOrientation(Qt::Vertical);
		main_split_->insertWidget(0, workspace_);
		side_panel_->setMinimumWidth(0);
		main_split_->setSizes({std::max(200, height() / 2), std::max(200, height() / 2)});
	} else {
		main_split_->setOrientation(Qt::Horizontal);
		main_split_->insertWidget(0, side_panel_);
		side_panel_->setMinimumWidth(250);
		main_split_->setSizes({290, std::max(300, width() - 290)});
	}
}

void MdfxDock::connectSignals()
{
	// Undo / Redo shortcuts
	auto *scUndo = new QShortcut(QKeySequence::Undo, this);
	scUndo->setContext(Qt::WidgetWithChildrenShortcut);
	connect(scUndo, &QShortcut::activated, undo_stack_, &QUndoStack::undo);

	auto *scRedo = new QShortcut(QKeySequence::Redo, this);
	scRedo->setContext(Qt::WidgetWithChildrenShortcut);
	connect(scRedo, &QShortcut::activated, undo_stack_, &QUndoStack::redo);

	auto *scRedoAlt = new QShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Z), this);
	scRedoAlt->setContext(Qt::WidgetWithChildrenShortcut);
	connect(scRedoAlt, &QShortcut::activated, undo_stack_, &QUndoStack::redo);

	auto *scApply = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_Return), this);
	scApply->setContext(Qt::WidgetWithChildrenShortcut);
	connect(scApply, &QShortcut::activated, this, [this] { pushToActiveSource(comp_); });

	connect(btn_undo_, &QToolButton::clicked, undo_stack_, &QUndoStack::undo);
	connect(btn_redo_, &QToolButton::clicked, undo_stack_, &QUndoStack::redo);
	connect(undo_stack_, &QUndoStack::canUndoChanged, btn_undo_, &QToolButton::setEnabled);
	connect(undo_stack_, &QUndoStack::canRedoChanged, btn_redo_, &QToolButton::setEnabled);

	// Header
	connect(source_combo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) {
		if (updating_ui_ || idx < 0)
			return;
		selectSourceByName(source_combo_->itemData(idx).toString().toStdString());
	});
	connect(btn_new_source_, &QPushButton::clicked, this, &MdfxDock::createNewSource);
	connect(btn_gpu_preview_, &QToolButton::toggled, this, [this](bool on) {
		gpu_preview_->setVisible(on);
		if (on) {
			OBSSourceAutoRelease src = active_source_ ? obs_weak_source_get_source(active_source_)
								  : nullptr;
			gpu_preview_->setSource(src);
		}
	});
	connect(btn_apply_, &QPushButton::clicked, this, [this] { pushToActiveSource(comp_); });

	// Text panel
	connect(text_panel_, &mdfx::TextPanel::addTitle, this, [this] {
		addLayer(mdfx::make_title_layer(comp_.canvas_width, comp_.canvas_height), T("Dock.AddTitle"));
	});
	connect(text_panel_, &mdfx::TextPanel::addSubtitle, this, [this] {
		addLayer(mdfx::make_subtitle_layer(comp_.canvas_width, comp_.canvas_height), T("Dock.AddSubtitle"));
	});
	connect(text_panel_, &mdfx::TextPanel::addText, this, [this] {
		addLayer(mdfx::make_text_layer(comp_.canvas_width, comp_.canvas_height), T("Dock.AddText"));
	});
	connect(text_panel_, &mdfx::TextPanel::addTable, this, [this] {
		addLayer(mdfx::make_table_layer(comp_.canvas_width, comp_.canvas_height), T("Dock.AddTable"));
	});
	connect(text_panel_, &mdfx::TextPanel::templateChosen, this, &MdfxDock::insertTemplate);

	// Effects panel
	connect(effects_panel_, &mdfx::EffectsPanel::fxEdited, this, &MdfxDock::applyFx);

	// Animate panel
	connect(anim_panel_, &mdfx::AnimPanel::animEdited, this,
		[this](const mdfx::LayerAnim &in, const mdfx::LayerAnim &out, bool commit_now) {
			const auto *l = selectedLayer();
			if (!l || (l->anim_in == in && l->anim_out == out))
				return;
			mutateSelected(T("Dock.Tab.Anim"), commit_now ? mdfx::UndoNoMerge : mdfx::UndoMergeAnim,
				       [&](mdfx::Layer &nl) {
					       nl.anim_in = in;
					       nl.anim_out = out;
				       });
		});
	connect(anim_panel_, &mdfx::AnimPanel::previewRequested, this, [this](bool entering) {
		canvas_view_->playAnimation(entering);
		playGpuAnimation(entering);
	});
	connect(anim_panel_, &mdfx::AnimPanel::sourcePlayRequested, this, [this](bool entering) {
		if (!active_source_)
			return;
		OBSSourceAutoRelease real = obs_weak_source_get_source(active_source_);
		if (!real)
			return;
		endGpuAnimation(); // the GPU view shows the real source
		// The source plays what the dock shows, even with "En vivo" off
		if (!chk_live_->isChecked())
			pushToActiveSource(comp_);
		if (entering) {
			mdfx::anim_play_in(real);
			return;
		}
		// At its end the source hides (the eye in the Sources list goes off), as with its hotkey
		mdfx::anim_play_out(real);
	});

	// Contextual bar
	using mdfx::ContextToolbar;
	connect(context_bar_, &ContextToolbar::fontChosen, this, [this](const QString &family) {
		mutateSelected(T("Dock.Font"), mdfx::UndoNoMerge,
			       [&](mdfx::Layer &l) { l.style.font_family = family.toStdString(); });
	});
	connect(context_bar_, &ContextToolbar::sizeEdited, this, [this](int px) {
		mutateSelected(T("Dock.FontSize"), mdfx::UndoMergeStyle,
			       [&](mdfx::Layer &l) { l.style.font_size = px; });
	});
	connect(context_bar_, &ContextToolbar::colorChosen, this, [this](const QColor &c) {
		mutateSelected(T("Source.Color"), mdfx::UndoNoMerge, [&](mdfx::Layer &l) {
			l.style.foreground = {static_cast<uint8_t>(c.red()), static_cast<uint8_t>(c.green()),
					      static_cast<uint8_t>(c.blue()), static_cast<uint8_t>(c.alpha())};
		});
	});
	connect(context_bar_, &ContextToolbar::boldToggled, this, [this](bool on) {
		mutateSelected(T("Dock.Bold"), mdfx::UndoNoMerge,
			       [&](mdfx::Layer &l) { l.style.font_weight = on ? 700 : 400; });
	});
	connect(context_bar_, &ContextToolbar::italicToggled, this, [this](bool on) {
		mutateSelected(T("Dock.Italic"), mdfx::UndoNoMerge, [&](mdfx::Layer &l) { l.style.italic = on; });
	});
	connect(context_bar_, &ContextToolbar::alignChosen, this, [this](const QString &align) {
		mutateSelected(T("Source.Align"), mdfx::UndoNoMerge,
			       [&](mdfx::Layer &l) { l.style.align = align.toStdString(); });
	});
	connect(context_bar_, &ContextToolbar::effectsClicked, this,
		[this] { showSideTab(side_stack_->currentIndex() == TabEffects ? TabText : TabEffects); });
	connect(context_bar_, &ContextToolbar::markdownClicked, this, [this] { openMarkdownEditor(false); });
	connect(context_bar_, &ContextToolbar::geometryEdited, this, [this](double x, double y, double w, double h) {
		mutateSelected(T("Dock.Section.Geometry"), mdfx::UndoMergeGeometry,
			       [&](mdfx::Layer &l) { l.rect = {x, y, w, h}; });
	});
	connect(context_bar_, &ContextToolbar::opacityEdited, this, [this](int pct) {
		mutateSelected(T("Dock.Opacity"), mdfx::UndoMergeOpacity,
			       [&](mdfx::Layer &l) { l.opacity = static_cast<double>(pct) / 100.0; });
	});
	connect(context_bar_, &ContextToolbar::lineHeightEdited, this, [this](double v) {
		mutateSelected(T("Source.LineHeight"), mdfx::UndoMergeStyle,
			       [&](mdfx::Layer &l) { l.style.line_height = v; });
	});

	// Markdown editor
	connect(md_editor_, &mdfx::MarkdownEditor::markdownEdited, this, [this](const QString &id, const QString &md) {
		if (id.toStdString() != selected_id_)
			return;
		mutateSelected("Markdown", mdfx::UndoMergeMarkdown,
			       [&](mdfx::Layer &l) { l.markdown = md.toStdString(); });
	});
	connect(md_editor_, &mdfx::MarkdownEditor::nameEdited, this, [this](const QString &id, const QString &name) {
		if (id.toStdString() != selected_id_)
			return;
		mutateSelected(T("Dock.LayerName"), mdfx::UndoMergeStyle,
			       [&](mdfx::Layer &l) { l.name = name.toStdString(); });
	});

	// Canvas interactions
	connect(canvas_view_, &mdfx::CanvasView::layerSelected, this, [this](const QString &id) {
		selected_id_ = id.toStdString();
		syncLayerList();
		syncSelectionUi();
		canvas_view_->setComposition(comp_, selected_id_);
	});

	connect(canvas_view_, &mdfx::CanvasView::layerRectPreview, this,
		[this](const QString &id, double x, double y, double w, double h) {
			const std::string sid = id.toStdString();
			for (auto &l : comp_.layers) {
				if (l.id == sid) {
					l.rect = {x, y, w, h};
					break;
				}
			}
			if (const auto *l = selectedLayer())
				context_bar_->setLayer(*l);
			if (chk_live_->isChecked())
				pushToActiveSource(comp_);
		});

	connect(canvas_view_, &mdfx::CanvasView::layerRectCommitted, this,
		[this](const QString &id, double ox, double oy, double ow, double oh, double nx, double ny, double nw,
		       double nh) {
			const std::string sid = id.toStdString();
			mdfx::Composition before = comp_;
			mdfx::Composition after = comp_;
			for (auto &l : before.layers) {
				if (l.id == sid) {
					l.rect = {ox, oy, ow, oh};
					break;
				}
			}
			for (auto &l : after.layers) {
				if (l.id == sid) {
					l.rect = {nx, ny, nw, nh};
					break;
				}
			}
			undo_stack_->push(new mdfx::CompositionCommand(
				T("Dock.Section.Geometry"), before, after, sid, sid,
				[this](const mdfx::Composition &c, const std::string &sel) {
					applyState(c, sel, chk_live_->isChecked());
				},
				mdfx::UndoNoMerge));
		});

	connect(canvas_view_, &mdfx::CanvasView::layerDoubleClicked, this, [this](const QString &id, bool code) {
		selected_id_ = id.toStdString();
		syncAllUi();
		openMarkdownEditor(!code);
	});

	connect(canvas_view_, &mdfx::CanvasView::nudgeRequested, this, [this](double dx, double dy) {
		auto *l = selectedLayer();
		if (!l || mdfx::effective_locked(comp_, *l))
			return;
		mutateSelected(T("Dock.Section.Geometry"), mdfx::UndoMergeGeometry, [&](mdfx::Layer &nl) {
			nl.rect.x += dx;
			nl.rect.y += dy;
		});
	});
	connect(canvas_view_, &mdfx::CanvasView::deleteRequested, this, &MdfxDock::deleteSelectedLayer);
	connect(canvas_view_, &mdfx::CanvasView::duplicateRequested, this, &MdfxDock::duplicateSelectedLayer);

	// Layers page
	connect(layer_list_, &QListWidget::currentRowChanged, this, [this](int row) {
		if (updating_ui_ || row < 0)
			return;
		auto *item = layer_list_->item(row);
		if (!item)
			return;
		selected_id_ = item->data(Qt::UserRole).toString().toStdString();
		canvas_view_->setComposition(comp_, selected_id_);
		syncSelectionUi();
	});
	connect(layer_list_, &QListWidget::itemChanged, this, [this](QListWidgetItem *item) {
		if (updating_ui_ || !item)
			return;
		const std::string id = item->data(Qt::UserRole).toString().toStdString();
		const std::string name = item->text().trimmed().toStdString();
		if (id != selected_id_ || name.empty())
			return;
		mutateSelected(T("Dock.LayerName"), mdfx::UndoNoMerge, [&](mdfx::Layer &l) { l.name = name; });
	});
	connect(btn_layer_up_, &QToolButton::clicked, this, [this] { moveSelectedLayer(+1); });
	connect(btn_layer_down_, &QToolButton::clicked, this, [this] { moveSelectedLayer(-1); });
	connect(btn_layer_vis_, &QToolButton::clicked, this, &MdfxDock::toggleSelectedVisible);
	connect(btn_layer_lock_, &QToolButton::clicked, this, &MdfxDock::toggleSelectedLocked);
	connect(btn_layer_dup_, &QToolButton::clicked, this, &MdfxDock::duplicateSelectedLayer);
	connect(btn_layer_del_, &QToolButton::clicked, this, &MdfxDock::deleteSelectedLayer);
}

/* ============================================================================
 * OBS Signals & Source Management
 * ========================================================================== */

void MdfxDock::onFrontendEvent(enum obs_frontend_event event, void *data)
{
	auto *d = static_cast<MdfxDock *>(data);
	switch (event) {
	case OBS_FRONTEND_EVENT_FINISHED_LOADING:
	case OBS_FRONTEND_EVENT_SCENE_LIST_CHANGED:
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED:
		d->scheduleSourceRefresh();
		break;
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP:
	case OBS_FRONTEND_EVENT_EXIT:
		d->refresh_timer_.stop();
		d->clearActiveSource();
		break;
	default:
		break;
	}
}

void MdfxDock::onObsStructure(void *data, calldata_t *)
{
	QMetaObject::invokeMethod(static_cast<MdfxDock *>(data), "scheduleSourceRefresh", Qt::QueuedConnection);
}

void MdfxDock::onObsSourceUpdate(void *data, calldata_t *cd)
{
	auto *src = static_cast<obs_source_t *>(calldata_ptr(cd, "source"));
	if (!src)
		return;
	const char *id = obs_source_get_unversioned_id(src);
	if (!id || std::string(id) != kSourceId)
		return;
	QMetaObject::invokeMethod(static_cast<MdfxDock *>(data), "onExternalSourceUpdated", Qt::QueuedConnection,
				  Q_ARG(quintptr, reinterpret_cast<quintptr>(src)));
}

void MdfxDock::scheduleSourceRefresh()
{
	if (alive_)
		refresh_timer_.start();
}

void MdfxDock::clearActiveSource()
{
	if (gpu_preview_)
		gpu_preview_->destroyDisplay();
	active_source_ = nullptr;
	active_source_name_.clear();
	last_pushed_json_.clear();
}

void MdfxDock::refreshSources()
{
	if (!alive_)
		return;

	std::vector<std::string> names;
	obs_enum_sources(
		[](void *param, obs_source_t *src) {
			const char *id = obs_source_get_unversioned_id(src);
			if (id && std::string(id) == kSourceId) {
				const char *name = obs_source_get_name(src);
				if (name && name[0])
					static_cast<std::vector<std::string> *>(param)->emplace_back(name);
			}
			return true;
		},
		&names);
	std::sort(names.begin(), names.end());

	// Follow the active source by reference, not by name: after a rename the old name is
	// gone from the list and the dock would jump to another source.
	if (active_source_) {
		OBSSourceAutoRelease cur = obs_weak_source_get_source(active_source_);
		const char *cur_name = cur ? obs_source_get_name(cur) : nullptr;
		if (cur_name && cur_name[0])
			active_source_name_ = cur_name;
	}

	updating_ui_ = true;
	source_combo_->clear();
	if (names.empty()) {
		source_combo_->addItem(T("Dock.NoSources"), QString());
	} else {
		for (const auto &n : names)
			source_combo_->addItem(QString::fromStdString(n), QString::fromStdString(n));
	}

	int idx = -1;
	if (!active_source_name_.empty()) {
		idx = source_combo_->findData(QString::fromStdString(active_source_name_));
	}
	if (idx < 0 && !names.empty())
		idx = 0;
	if (idx >= 0)
		source_combo_->setCurrentIndex(idx);
	updating_ui_ = false;

	if (!names.empty()) {
		const std::string chosen = source_combo_->currentData().toString().toStdString();
		if (chosen != active_source_name_ || !active_source_)
			selectSourceByName(chosen);
	} else {
		active_source_ = nullptr;
		active_source_name_.clear();
		if (gpu_preview_)
			gpu_preview_->setSource(nullptr);
		syncAllUi();
	}
}

void MdfxDock::playGpuAnimation(bool entering)
{
	endGpuAnimation();
	if (!gpu_preview_ || !gpu_preview_->isVisible() || !active_source_)
		return;
	OBSSourceAutoRelease real = obs_weak_source_get_source(active_source_);
	if (!real)
		return;
	// The composition as the dock has it (it may not be applied yet when "En vivo" is off)
	OBSDataAutoRelease settings = obs_data_create();
	obs_data_apply(settings, OBSDataAutoRelease(obs_source_get_settings(real)));
	obs_data_set_string(settings, "mdfx_composition", mdfx::serialize_composition_json(comp_).c_str());
	OBSSourceAutoRelease copy = obs_source_create_private(kSourceId, "mdfx-anim-preview", settings);
	if (!copy)
		return;
	anim_preview_src_ = copy.Get();

	double total = 0.0;
	for (const auto &l : comp_.layers)
		total = std::max(total, (entering ? l.anim_in : l.anim_out).end());
	pollGpuAnimation(anim_preview_token_, entering, total, 0);
}

// Waits until the copy has rasterized every layer, so the animation starts on its first frame
void MdfxDock::pollGpuAnimation(int token, bool entering, double total, int waited_ms)
{
	if (token != anim_preview_token_ || !anim_preview_src_)
		return;
	if (!mdfx::anim_ready(anim_preview_src_) && waited_ms < 3000) {
		QTimer::singleShot(30, this, [this, token, entering, total, waited_ms] {
			pollGpuAnimation(token, entering, total, waited_ms + 30);
		});
		return;
	}
	if (entering)
		mdfx::anim_play_in(anim_preview_src_);
	else
		mdfx::anim_play_out(anim_preview_src_);
	gpu_preview_->setSource(anim_preview_src_);
	// After an exit the empty source stays a moment, then the real one is back
	const int hold_ms = static_cast<int>((total + (entering ? 0.6 : 1.0)) * 1000.0);
	QTimer::singleShot(hold_ms, this, [this, token] {
		if (token == anim_preview_token_)
			endGpuAnimation();
	});
}

void MdfxDock::endGpuAnimation()
{
	++anim_preview_token_;
	if (!anim_preview_src_)
		return;
	if (gpu_preview_) {
		OBSSourceAutoRelease real = active_source_ ? obs_weak_source_get_source(active_source_) : nullptr;
		gpu_preview_->setSource(real);
	}
	anim_preview_src_ = nullptr;
}

void MdfxDock::selectSourceByName(const std::string &name)
{
	active_source_name_ = name;
	active_source_ = nullptr;
	last_pushed_json_.clear();
	undo_stack_->clear();

	if (name.empty()) {
		if (gpu_preview_)
			gpu_preview_->setSource(nullptr);
		syncAllUi();
		return;
	}

	OBSSourceAutoRelease src = obs_get_source_by_name(name.c_str());
	if (!src) {
		if (gpu_preview_)
			gpu_preview_->setSource(nullptr);
		syncAllUi();
		return;
	}

	active_source_ = OBSGetWeakRef(src);
	if (gpu_preview_)
		gpu_preview_->setSource(src);

	loadFromActiveSource();
}

void MdfxDock::createNewSource()
{
	OBSSourceAutoRelease scene_src = obs_frontend_get_current_scene();
	if (!scene_src)
		return;
	obs_scene_t *scene = obs_scene_from_source(scene_src);
	if (!scene)
		return;

	obs_video_info ovi = {};
	uint32_t w = 1920;
	uint32_t h = 1080;
	if (obs_get_video_info(&ovi) && ovi.base_width > 0 && ovi.base_height > 0) {
		w = ovi.base_width;
		h = ovi.base_height;
	}

	std::string base_name = "Markdown FX";
	std::string unique_name = base_name;
	for (int n = 2; n < 1000; ++n) {
		OBSSourceAutoRelease existing = obs_get_source_by_name(unique_name.c_str());
		if (!existing)
			break;
		unique_name = base_name + " " + std::to_string(n);
	}

	mdfx::Composition initial = mdfx::default_composition(w, h);
	OBSDataAutoRelease settings = obs_data_create();
	obs_data_set_int(settings, "width", w);
	obs_data_set_int(settings, "height", h);
	obs_data_set_string(settings, "mdfx_composition", mdfx::serialize_composition_json(initial).c_str());

	OBSSourceAutoRelease src = obs_source_create(kSourceId, unique_name.c_str(), settings, nullptr);
	if (!src)
		return;

	obs_scene_add(scene, src);
	active_source_name_ = unique_name;
	refreshSources();
}

void MdfxDock::loadFromActiveSource()
{
	OBSSourceAutoRelease src = active_source_ ? obs_weak_source_get_source(active_source_) : nullptr;
	if (!src)
		return;

	OBSDataAutoRelease settings = obs_source_get_settings(src);
	const char *json_cstr = settings ? obs_data_get_string(settings, "mdfx_composition") : nullptr;

	mdfx::Composition loaded;
	if (json_cstr && json_cstr[0] != '\0' && mdfx::parse_composition_json(json_cstr, loaded)) {
		comp_ = std::move(loaded);
		last_pushed_json_ = json_cstr;
	} else {
		const uint32_t w = std::max<uint32_t>(64u, obs_source_get_width(src));
		const uint32_t h = std::max<uint32_t>(64u, obs_source_get_height(src));
		comp_ = mdfx::default_composition(w, h);
	}

	selected_id_ = comp_.layers.empty() ? std::string() : comp_.layers.front().id;
	syncAllUi();
	canvas_view_->fitCanvas();
}

void MdfxDock::pushToActiveSource(const mdfx::Composition &comp)
{
	OBSSourceAutoRelease src = active_source_ ? obs_weak_source_get_source(active_source_) : nullptr;
	if (!src)
		return;

	const std::string json = mdfx::serialize_composition_json(comp);
	if (json == last_pushed_json_)
		return;

	last_pushed_json_ = json;
	self_updating_obs_ = true;
	OBSDataAutoRelease patch = obs_data_create();
	obs_data_set_string(patch, "mdfx_composition", json.c_str());
	obs_source_update(src, patch);
	self_updating_obs_ = false;
}

void MdfxDock::onExternalSourceUpdated(quintptr srcPtr)
{
	if (!alive_ || self_updating_obs_ || !active_source_)
		return;

	OBSSourceAutoRelease cur = obs_weak_source_get_source(active_source_);
	if (!cur || reinterpret_cast<quintptr>(cur.Get()) != srcPtr)
		return;

	OBSDataAutoRelease settings = obs_source_get_settings(cur);
	const char *json_cstr = settings ? obs_data_get_string(settings, "mdfx_composition") : nullptr;
	if (!json_cstr || std::string(json_cstr) == last_pushed_json_)
		return;

	loadFromActiveSource();
}

/* ============================================================================
 * Composition State & Undo
 * ========================================================================== */

mdfx::Layer *MdfxDock::selectedLayer()
{
	for (auto &l : comp_.layers) {
		if (l.id == selected_id_)
			return &l;
	}
	return nullptr;
}

const mdfx::Layer *MdfxDock::selectedLayer() const
{
	for (const auto &l : comp_.layers) {
		if (l.id == selected_id_)
			return &l;
	}
	return nullptr;
}

void MdfxDock::applyState(const mdfx::Composition &comp, const std::string &selected_id, bool push_to_obs)
{
	comp_ = comp;
	selected_id_ = selected_id;
	syncAllUi();
	if (push_to_obs)
		pushToActiveSource(comp_);
}

void MdfxDock::commitChange(const QString &label, const mdfx::Composition &next, const std::string &next_selected,
			    int merge_id)
{
	mdfx::Composition before = comp_;
	std::string sel_before = selected_id_;
	undo_stack_->push(new mdfx::CompositionCommand(
		label, std::move(before), next, std::move(sel_before), next_selected,
		[this](const mdfx::Composition &c, const std::string &sel) {
			applyState(c, sel, chk_live_->isChecked());
		},
		merge_id));
}

/* ============================================================================
 * Layer Operations
 * ========================================================================== */

void MdfxDock::addLayer(mdfx::Layer layer, const QString &undo_label)
{
	mdfx::Composition next = comp_;
	const std::string new_id = layer.id;
	next.layers.push_back(std::move(layer));
	commitChange(undo_label, next, new_id, mdfx::UndoNoMerge);
}

void MdfxDock::duplicateSelectedLayer()
{
	const auto *src = selectedLayer();
	if (!src)
		return;
	mdfx::Layer copy = *src;
	copy.id = mdfx::generate_layer_id("layer");
	copy.name += " (copia)";
	copy.rect.x += 24.0;
	copy.rect.y += 24.0;
	addLayer(std::move(copy), T("Dock.LayerDuplicate"));
}

void MdfxDock::deleteSelectedLayer()
{
	if (selected_id_.empty())
		return;
	mdfx::Composition next = comp_;
	size_t idx = next.layers.size();
	for (size_t i = 0; i < next.layers.size(); ++i) {
		if (next.layers[i].id == selected_id_) {
			idx = i;
			break;
		}
	}
	if (idx >= next.layers.size())
		return;
	next.layers.erase(next.layers.begin() + static_cast<ptrdiff_t>(idx));
	std::string next_sel;
	if (!next.layers.empty())
		next_sel = next.layers[std::min(idx, next.layers.size() - 1)].id;
	commitChange(T("Dock.LayerDelete"), next, next_sel, mdfx::UndoNoMerge);
}

void MdfxDock::moveSelectedLayer(int delta)
{
	if (selected_id_.empty() || comp_.layers.size() < 2)
		return;
	mdfx::Composition next = comp_;
	size_t idx = next.layers.size();
	for (size_t i = 0; i < next.layers.size(); ++i) {
		if (next.layers[i].id == selected_id_) {
			idx = i;
			break;
		}
	}
	if (idx >= next.layers.size())
		return;
	const int target = static_cast<int>(idx) + delta;
	if (target < 0 || target >= static_cast<int>(next.layers.size()))
		return;
	std::swap(next.layers[idx], next.layers[static_cast<size_t>(target)]);
	commitChange(T("Dock.Layers"), next, selected_id_, mdfx::UndoNoMerge);
}

void MdfxDock::toggleSelectedVisible()
{
	if (!selectedLayer())
		return;
	mdfx::Composition next = comp_;
	for (auto &l : next.layers) {
		if (l.id == selected_id_) {
			l.visible = !l.visible;
			break;
		}
	}
	commitChange(T("Dock.LayerVisible"), next, selected_id_, mdfx::UndoNoMerge);
}

void MdfxDock::toggleSelectedLocked()
{
	if (!selectedLayer())
		return;
	mdfx::Composition next = comp_;
	for (auto &l : next.layers) {
		if (l.id == selected_id_) {
			l.locked = !l.locked;
			break;
		}
	}
	commitChange(T("Dock.LayerLock"), next, selected_id_, mdfx::UndoNoMerge);
}

void MdfxDock::mutateSelected(const QString &label, int merge_id, const std::function<void(mdfx::Layer &)> &fn)
{
	if (updating_ui_ || !selectedLayer())
		return;
	mdfx::Composition next = comp_;
	for (auto &l : next.layers) {
		if (l.id == selected_id_) {
			fn(l);
			break;
		}
	}
	if (next == comp_)
		return;
	commitChange(label, next, selected_id_, merge_id);
}

void MdfxDock::insertTemplate(const mdfx::TextTemplate *tpl)
{
	if (!tpl || !tpl->build)
		return;
	mdfx::TemplateResult res = tpl->build(comp_.canvas_width, comp_.canvas_height);
	if (res.layers.empty())
		return;

	requestFonts(res.layers);

	mdfx::Composition next = comp_;
	if (res.group)
		next.groups.push_back(*res.group);
	const std::string first = res.layers.front().id;
	for (auto &l : res.layers)
		next.layers.push_back(std::move(l));
	commitChange(T(tpl->name_key.c_str()), next, first, mdfx::UndoNoMerge);
}

void MdfxDock::requestFonts(const std::vector<mdfx::Layer> &layers)
{
	auto *fm = mdfx::FontManager::instance();
	if (!fm)
		return;
	for (const auto &l : layers)
		fm->ensureFont(QString::fromStdString(l.style.font_family), true);
}

void MdfxDock::openMarkdownEditor(bool text_only)
{
	const auto *l = selectedLayer();
	if (!l)
		return;
	md_editor_->openFor(QString::fromStdString(l->id), QString::fromStdString(l->name),
			    QString::fromStdString(l->markdown), text_only);
}

/* ============================================================================
 * UI Sync
 * ========================================================================== */

void MdfxDock::syncAllUi()
{
	canvas_view_->setComposition(comp_, selected_id_);
	syncLayerList();
	syncSelectionUi();
}

void MdfxDock::syncLayerList()
{
	updating_ui_ = true;
	layer_list_->clear();
	static const QIcon lock = lockIcon();
	// Top-most layer first (standard design tool order)
	int selected_row = -1;
	for (int i = static_cast<int>(comp_.layers.size()) - 1; i >= 0; --i) {
		const auto &l = comp_.layers[static_cast<size_t>(i)];
		auto *item = new QListWidgetItem(QString::fromStdString(l.name), layer_list_);
		item->setData(Qt::UserRole, QString::fromStdString(l.id));
		item->setFlags(item->flags() | Qt::ItemIsEditable);
		if (!l.visible) {
			QFont f = item->font();
			f.setItalic(true);
			item->setFont(f);
			item->setForeground(mdfx::theme::kMuted);
		}
		if (l.locked)
			item->setIcon(lock);
		if (l.id == selected_id_)
			selected_row = layer_list_->count() - 1;
	}
	if (selected_row >= 0)
		layer_list_->setCurrentRow(selected_row);
	updating_ui_ = false;
}

void MdfxDock::syncSelectionUi()
{
	const auto *l = selectedLayer();
	context_bar_->setVisible(l != nullptr);
	empty_hint_->setVisible(l == nullptr);
	for (auto *b :
	     {btn_layer_up_, btn_layer_down_, btn_layer_vis_, btn_layer_lock_, btn_layer_dup_, btn_layer_del_})
		b->setEnabled(l != nullptr);

	if (!l) {
		effects_panel_->setFx(mdfx::FxConfig{}, false);
		anim_panel_->setAnims(mdfx::LayerAnim{}, mdfx::LayerAnim{}, false);
		if (md_editor_->isVisible())
			md_editor_->setLayer(QString(), QString(), QString());
		return;
	}

	updating_ui_ = true;
	context_bar_->setLayer(*l);
	updating_ui_ = false;

	int line = -1;
	mdfx::FxConfig fx;
	mdfx::find_first_heading_fx(l->markdown, line, fx);
	effects_panel_->setFx(fx, true);
	anim_panel_->setAnims(l->anim_in, l->anim_out, true);

	if (md_editor_->isVisible())
		md_editor_->setLayer(QString::fromStdString(l->id), QString::fromStdString(l->name),
				     QString::fromStdString(l->markdown));
}

void MdfxDock::applyFx(const mdfx::FxConfig &fx, bool commit_now)
{
	const auto *l = selectedLayer();
	if (!l)
		return;

	std::string md = l->markdown;
	int line = -1;
	mdfx::FxConfig current;
	if (!mdfx::find_first_heading_fx(md, line, current)) {
		if (!fx.active())
			return;
		// Effects live on headings: promote the first line so a card works right away
		md = md.empty() ? std::string("# Título") : "# " + md;
		line = 0;
	}
	// Keep parameters the panel does not show (phase) from the current annotation
	mdfx::FxConfig merged = fx;
	merged.phase = current.phase;

	const std::string patched = mdfx::patch_heading_fx(md, line, merged);
	if (patched == l->markdown)
		return;
	mutateSelected(T("Dock.Section.Fx"), commit_now ? mdfx::UndoNoMerge : mdfx::UndoMergeFx,
		       [&](mdfx::Layer &nl) { nl.markdown = patched; });
}
