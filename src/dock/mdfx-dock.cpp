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
#include "obs-preview.hpp"
#include "undo-commands.hpp"

#include <obs-module.h>
#include <plugin-support.h>

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFontComboBox>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QSplitter>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <vector>

namespace {

constexpr const char *kSourceId = "mdfx_source";
constexpr const char *kStructureSignals[] = {"source_create", "source_remove", "source_rename"};

QString T(const char *key)
{
	return QString::fromUtf8(obs_module_text(key));
}

QToolButton *makeFxCard(const QString &label, QWidget *parent)
{
	auto *b = new QToolButton(parent);
	b->setText(label);
	b->setCheckable(true);
	b->setObjectName("mdfxFxCard");
	b->setCursor(Qt::PointingHandCursor);
	b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	b->setMinimumHeight(30);
	return b;
}

} // namespace

MdfxDock::MdfxDock(QWidget *parent) : QWidget(parent)
{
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
	root->setContentsMargins(6, 6, 6, 6);
	root->setSpacing(6);

	// ── Top Toolbar ───────────────────────────────────────────────────────
	auto *topBar = new QFrame(this);
	topBar->setObjectName("mdfxToolbar");
	auto *tb = new QVBoxLayout(topBar);
	tb->setContentsMargins(6, 6, 6, 6);
	tb->setSpacing(5);

	auto *row1 = new QHBoxLayout();
	row1->setSpacing(4);
	source_combo_ = new QComboBox(topBar);
	source_combo_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	btn_new_source_ = new QPushButton(T("Dock.NewSource"), topBar);
	btn_new_source_->setCursor(Qt::PointingHandCursor);
	btn_gpu_preview_ = new QToolButton(topBar);
	btn_gpu_preview_->setText(T("Dock.GpuPreview"));
	btn_gpu_preview_->setCheckable(true);
	btn_gpu_preview_->setChecked(false);
	btn_gpu_preview_->setCursor(Qt::PointingHandCursor);
	row1->addWidget(source_combo_, 1);
	row1->addWidget(btn_new_source_);
	row1->addWidget(btn_gpu_preview_);
	tb->addLayout(row1);

	auto *row2 = new QHBoxLayout();
	row2->setSpacing(4);
	btn_add_title_ = new QPushButton(T("Dock.AddTitle"), topBar);
	btn_add_text_ = new QPushButton(T("Dock.AddText"), topBar);
	btn_add_table_ = new QPushButton(T("Dock.AddTable"), topBar);
	for (auto *b : {btn_add_title_, btn_add_text_, btn_add_table_})
		b->setCursor(Qt::PointingHandCursor);

	btn_undo_ = new QToolButton(topBar);
	btn_undo_->setText("↶");
	btn_undo_->setToolTip(T("Dock.Undo"));
	btn_undo_->setEnabled(false);

	btn_redo_ = new QToolButton(topBar);
	btn_redo_->setText("↷");
	btn_redo_->setToolTip(T("Dock.Redo"));
	btn_redo_->setEnabled(false);

	chk_live_ = new QCheckBox(T("Dock.Live"), topBar);
	chk_live_->setChecked(true);

	btn_apply_ = new QPushButton(T("Dock.Apply"), topBar);
	btn_apply_->setObjectName("mdfxPrimaryBtn");
	btn_apply_->setCursor(Qt::PointingHandCursor);

	row2->addWidget(btn_add_title_);
	row2->addWidget(btn_add_text_);
	row2->addWidget(btn_add_table_);
	row2->addSpacing(6);
	row2->addWidget(btn_undo_);
	row2->addWidget(btn_redo_);
	row2->addStretch(1);
	row2->addWidget(chk_live_);
	row2->addWidget(btn_apply_);
	tb->addLayout(row2);

	root->addWidget(topBar);

	// ── Main Splitter (Left: Preview + Canvas + Layers | Right: Inspector) ─
	auto *mainSplit = new QSplitter(Qt::Horizontal, this);
	mainSplit->setChildrenCollapsible(false);

	// Left Pane
	auto *leftWidget = new QWidget(mainSplit);
	auto *leftLayout = new QVBoxLayout(leftWidget);
	leftLayout->setContentsMargins(0, 0, 0, 0);
	leftLayout->setSpacing(6);

	gpu_preview_ = new ObsPreviewWidget(leftWidget);
	gpu_preview_->setVisible(false);
	gpu_preview_->setFixedHeight(170);
	leftLayout->addWidget(gpu_preview_);

	canvas_view_ = new mdfx::CanvasView(leftWidget);
	leftLayout->addWidget(canvas_view_, 3);

	// Layer list panel
	auto *layersBox = new QGroupBox(T("Dock.Layers"), leftWidget);
	auto *ll = new QVBoxLayout(layersBox);
	ll->setContentsMargins(6, 6, 6, 6);
	ll->setSpacing(4);

	auto *layerBtns = new QHBoxLayout();
	layerBtns->setSpacing(3);
	auto makeLBtn = [&](const QString &txt, const QString &tip) {
		auto *b = new QToolButton(layersBox);
		b->setText(txt);
		b->setToolTip(tip);
		b->setCursor(Qt::PointingHandCursor);
		layerBtns->addWidget(b);
		return b;
	};
	btn_layer_up_ = makeLBtn("↑", T("Dock.LayerUp"));
	btn_layer_down_ = makeLBtn("↓", T("Dock.LayerDown"));
	btn_layer_vis_ = makeLBtn("👁", T("Dock.LayerVisible"));
	btn_layer_lock_ = makeLBtn("🔒", T("Dock.LayerLock"));
	btn_layer_dup_ = makeLBtn("⧉", T("Dock.LayerDuplicate"));
	btn_layer_del_ = makeLBtn("🗑", T("Dock.LayerDelete"));
	layerBtns->addStretch(1);
	ll->addLayout(layerBtns);

	layer_list_ = new QListWidget(layersBox);
	layer_list_->setMaximumHeight(130);
	ll->addWidget(layer_list_);
	leftLayout->addWidget(layersBox, 1);

	mainSplit->addWidget(leftWidget);

	// Right Inspector Pane
	auto *scroll = new QScrollArea(mainSplit);
	scroll->setWidgetResizable(true);
	scroll->setFrameShape(QFrame::NoFrame);
	scroll->setMinimumWidth(260);

	inspector_body_ = new QWidget(scroll);
	auto *insp = new QVBoxLayout(inspector_body_);
	insp->setContentsMargins(4, 0, 4, 8);
	insp->setSpacing(8);

	// 1) Content & Markdown
	auto *contentBox = new QGroupBox(T("Dock.Section.Content"), inspector_body_);
	auto *cl = new QVBoxLayout(contentBox);
	cl->setSpacing(5);
	edit_name_ = new QLineEdit(contentBox);
	edit_name_->setPlaceholderText(T("Dock.LayerName"));
	edit_markdown_ = new QPlainTextEdit(contentBox);
	edit_markdown_->setMinimumHeight(90);
	edit_markdown_->setMaximumHeight(150);
	edit_markdown_->setPlaceholderText("# Título {fx=wavy+rainbow}");
	cl->addWidget(edit_name_);
	cl->addWidget(edit_markdown_);
	insp->addWidget(contentBox);

	// 2) Geometry & Opacity
	auto *geoBox = new QGroupBox(T("Dock.Section.Geometry"), inspector_body_);
	auto *gl = new QGridLayout(geoBox);
	gl->setSpacing(4);
	auto makeSpin = [&](int lo, int hi) {
		auto *s = new QSpinBox(geoBox);
		s->setRange(lo, hi);
		return s;
	};
	spin_x_ = makeSpin(-8192, 8192);
	spin_y_ = makeSpin(-8192, 8192);
	spin_w_ = makeSpin(40, 8192);
	spin_h_ = makeSpin(24, 8192);
	gl->addWidget(new QLabel("X", geoBox), 0, 0);
	gl->addWidget(spin_x_, 0, 1);
	gl->addWidget(new QLabel("Y", geoBox), 0, 2);
	gl->addWidget(spin_y_, 0, 3);
	gl->addWidget(new QLabel("W", geoBox), 1, 0);
	gl->addWidget(spin_w_, 1, 1);
	gl->addWidget(new QLabel("H", geoBox), 1, 2);
	gl->addWidget(spin_h_, 1, 3);

	auto *opRow = new QHBoxLayout();
	opRow->addWidget(new QLabel(T("Dock.Opacity"), geoBox));
	slider_opacity_ = new QSlider(Qt::Horizontal, geoBox);
	slider_opacity_->setRange(0, 100);
	lbl_opacity_ = new QLabel("100%", geoBox);
	lbl_opacity_->setMinimumWidth(36);
	lbl_opacity_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
	opRow->addWidget(slider_opacity_, 1);
	opRow->addWidget(lbl_opacity_);
	gl->addLayout(opRow, 2, 0, 1, 4);
	insp->addWidget(geoBox);

	// 3) Typography & Style
	auto *styleBox = new QGroupBox(T("Dock.Section.Style"), inspector_body_);
	auto *sl = new QGridLayout(styleBox);
	sl->setSpacing(5);

	font_combo_ = new QFontComboBox(styleBox);
	sl->addWidget(font_combo_, 0, 0, 1, 4);

	spin_font_size_ = new QSpinBox(styleBox);
	spin_font_size_->setRange(8, 256);
	spin_font_size_->setSuffix(" px");

	combo_weight_ = new QComboBox(styleBox);
	combo_weight_->addItem("400", 400);
	combo_weight_->addItem("600", 600);
	combo_weight_->addItem("700", 700);
	combo_weight_->addItem("800", 800);
	combo_weight_->addItem("900", 900);

	btn_italic_ = new QToolButton(styleBox);
	btn_italic_->setText("I");
	QFont ifont = btn_italic_->font();
	ifont.setItalic(true);
	ifont.setBold(true);
	btn_italic_->setFont(ifont);
	btn_italic_->setCheckable(true);
	btn_italic_->setFixedWidth(28);

	btn_color_ = new QPushButton(styleBox);
	btn_color_->setCursor(Qt::PointingHandCursor);
	btn_color_->setMinimumWidth(52);

	sl->addWidget(spin_font_size_, 1, 0);
	sl->addWidget(combo_weight_, 1, 1);
	sl->addWidget(btn_italic_, 1, 2);
	sl->addWidget(btn_color_, 1, 3);

	spin_line_height_ = new QDoubleSpinBox(styleBox);
	spin_line_height_->setRange(0.8, 3.0);
	spin_line_height_->setSingleStep(0.05);
	spin_line_height_->setDecimals(2);

	btn_align_left_ = new QToolButton(styleBox);
	btn_align_left_->setText("⯇");
	btn_align_left_->setToolTip(T("Source.Align.Left"));
	btn_align_left_->setCheckable(true);

	btn_align_center_ = new QToolButton(styleBox);
	btn_align_center_->setText("≡");
	btn_align_center_->setToolTip(T("Source.Align.Center"));
	btn_align_center_->setCheckable(true);

	btn_align_right_ = new QToolButton(styleBox);
	btn_align_right_->setText("⯈");
	btn_align_right_->setToolTip(T("Source.Align.Right"));
	btn_align_right_->setCheckable(true);

	auto *alignRow = new QHBoxLayout();
	alignRow->setSpacing(2);
	alignRow->addWidget(btn_align_left_);
	alignRow->addWidget(btn_align_center_);
	alignRow->addWidget(btn_align_right_);

	sl->addWidget(new QLabel(T("Source.LineHeight"), styleBox), 2, 0);
	sl->addWidget(spin_line_height_, 2, 1);
	sl->addLayout(alignRow, 2, 2, 1, 2);
	insp->addWidget(styleBox);

	// 4) Heading FX Cards & Sliders
	auto *fxBox = new QGroupBox(T("Dock.Section.Fx"), inspector_body_);
	auto *fxl = new QVBoxLayout(fxBox);
	fxl->setSpacing(6);

	auto *cardsGrid = new QGridLayout();
	cardsGrid->setSpacing(4);
	fx_wavy_ = makeFxCard(T("Dock.Fx.Wavy"), fxBox);
	fx_rainbow_ = makeFxCard(T("Dock.Fx.Rainbow"), fxBox);
	fx_aurora_ = makeFxCard(T("Dock.Fx.Aurora"), fxBox);
	fx_pulse_ = makeFxCard(T("Dock.Fx.Pulse"), fxBox);
	fx_glow_ = makeFxCard(T("Dock.Fx.Glow"), fxBox);
	cardsGrid->addWidget(fx_wavy_, 0, 0);
	cardsGrid->addWidget(fx_rainbow_, 0, 1);
	cardsGrid->addWidget(fx_aurora_, 1, 0);
	cardsGrid->addWidget(fx_pulse_, 1, 1);
	cardsGrid->addWidget(fx_glow_, 2, 0, 1, 2);
	fxl->addLayout(cardsGrid);

	auto addFxSlider = [&](const QString &label, int lo, int hi, QSlider *&sliderOut, QLabel *&valOut) {
		auto *row = new QHBoxLayout();
		row->setSpacing(6);
		auto *nameLbl = new QLabel(label, fxBox);
		nameLbl->setMinimumWidth(72);
		sliderOut = new QSlider(Qt::Horizontal, fxBox);
		sliderOut->setRange(lo, hi);
		valOut = new QLabel(fxBox);
		valOut->setMinimumWidth(42);
		valOut->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
		row->addWidget(nameLbl);
		row->addWidget(sliderOut, 1);
		row->addWidget(valOut);
		fxl->addLayout(row);
	};

	addFxSlider(T("Dock.Fx.Speed"), 0, 300, slider_fx_speed_, lbl_fx_speed_); // 0.00 .. 3.00 cycles/s
	addFxSlider(T("Dock.Fx.Amplitude"), 0, 64, slider_fx_amp_, lbl_fx_amp_);
	addFxSlider(T("Dock.Fx.Frequency"), 0, 40, slider_fx_freq_, lbl_fx_freq_); // 0.0 .. 4.0
	addFxSlider(T("Dock.Fx.Phase"), 0, 100, slider_fx_phase_, lbl_fx_phase_);  // 0.00 .. 1.00
	addFxSlider(T("Dock.Fx.GlowAmt"), 0, 100, slider_fx_glow_, lbl_fx_glow_);  // 0.00 .. 1.00

	insp->addWidget(fxBox);
	insp->addStretch(1);

	scroll->setWidget(inspector_body_);
	mainSplit->addWidget(scroll);
	mainSplit->setStretchFactor(0, 3);
	mainSplit->setStretchFactor(1, 2);

	root->addWidget(mainSplit, 1);
}

void MdfxDock::applyStylesheet()
{
	setStyleSheet(R"(
		#mdfxToolbar {
			border: 1px solid rgba(255, 255, 255, 0.10);
			border-radius: 6px;
		}
		#mdfxPrimaryBtn {
			background: #0284c7;
			color: white;
			font-weight: 600;
			border-radius: 4px;
			padding: 4px 10px;
		}
		#mdfxPrimaryBtn:hover { background: #0ea5e9; }
		#mdfxFxCard {
			border: 1px solid rgba(255, 255, 255, 0.16);
			border-radius: 6px;
			padding: 4px 6px;
			font-weight: 600;
		}
		#mdfxFxCard:checked {
			background: rgba(14, 165, 233, 0.28);
			border-color: #38bdf8;
			color: #e0f2fe;
		}
	)");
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

	// Top bar
	connect(source_combo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) {
		if (updating_ui_ || idx < 0)
			return;
		selectSourceByName(source_combo_->itemData(idx).toString().toStdString());
	});
	connect(btn_new_source_, &QPushButton::clicked, this, &MdfxDock::createNewSource);
	connect(btn_gpu_preview_, &QToolButton::toggled, this, [this](bool on) {
		gpu_preview_->setVisible(on);
		if (on) {
			OBSSourceAutoRelease src = active_source_ ? obs_weak_source_get_source(active_source_) : nullptr;
			gpu_preview_->setSource(src);
		}
	});
	connect(btn_apply_, &QPushButton::clicked, this, [this] { pushToActiveSource(comp_); });

	connect(btn_add_title_, &QPushButton::clicked, this, [this] {
		addLayer(mdfx::make_title_layer(comp_.canvas_width, comp_.canvas_height), T("Dock.AddTitle"));
	});
	connect(btn_add_text_, &QPushButton::clicked, this, [this] {
		addLayer(mdfx::make_text_layer(comp_.canvas_width, comp_.canvas_height), T("Dock.AddText"));
	});
	connect(btn_add_table_, &QPushButton::clicked, this, [this] {
		addLayer(mdfx::make_table_layer(comp_.canvas_width, comp_.canvas_height), T("Dock.AddTable"));
	});

	// Canvas interactions
	connect(canvas_view_, &mdfx::CanvasView::layerSelected, this, [this](const QString &id) {
		selected_id_ = id.toStdString();
		syncLayerList();
		syncInspector();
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
			updating_ui_ = true;
			spin_x_->setValue(static_cast<int>(std::lround(x)));
			spin_y_->setValue(static_cast<int>(std::lround(y)));
			spin_w_->setValue(static_cast<int>(std::lround(w)));
			spin_h_->setValue(static_cast<int>(std::lround(h)));
			updating_ui_ = false;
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

	connect(canvas_view_, &mdfx::CanvasView::layerDoubleClicked, this, [this](const QString &id) {
		selected_id_ = id.toStdString();
		syncAllUi();
		edit_markdown_->setFocus();
		edit_markdown_->selectAll();
	});

	connect(canvas_view_, &mdfx::CanvasView::nudgeRequested, this, [this](double dx, double dy) {
		auto *l = selectedLayer();
		if (!l || mdfx::effective_locked(comp_, *l))
			return;
		mdfx::Composition next = comp_;
		for (auto &nl : next.layers) {
			if (nl.id == l->id) {
				nl.rect.x += dx;
				nl.rect.y += dy;
				break;
			}
		}
		commitChange(T("Dock.Section.Geometry"), next, l->id, mdfx::UndoMergeGeometry);
	});
	connect(canvas_view_, &mdfx::CanvasView::deleteRequested, this, &MdfxDock::deleteSelectedLayer);
	connect(canvas_view_, &mdfx::CanvasView::duplicateRequested, this, &MdfxDock::duplicateSelectedLayer);

	// Layer list controls
	connect(layer_list_, &QListWidget::currentRowChanged, this, [this](int row) {
		if (updating_ui_ || row < 0)
			return;
		auto *item = layer_list_->item(row);
		if (!item)
			return;
		selected_id_ = item->data(Qt::UserRole).toString().toStdString();
		canvas_view_->setComposition(comp_, selected_id_);
		syncInspector();
	});
	connect(btn_layer_up_, &QToolButton::clicked, this, [this] { moveSelectedLayer(+1); });
	connect(btn_layer_down_, &QToolButton::clicked, this, [this] { moveSelectedLayer(-1); });
	connect(btn_layer_vis_, &QToolButton::clicked, this, &MdfxDock::toggleSelectedVisible);
	connect(btn_layer_lock_, &QToolButton::clicked, this, &MdfxDock::toggleSelectedLocked);
	connect(btn_layer_dup_, &QToolButton::clicked, this, &MdfxDock::duplicateSelectedLayer);
	connect(btn_layer_del_, &QToolButton::clicked, this, &MdfxDock::deleteSelectedLayer);

	// Inspector: Name & Markdown
	connect(edit_name_, &QLineEdit::textEdited, this, [this](const QString &txt) {
		if (updating_ui_ || !selectedLayer())
			return;
		mdfx::Composition next = comp_;
		for (auto &l : next.layers) {
			if (l.id == selected_id_) {
				l.name = txt.toStdString();
				break;
			}
		}
		commitChange(T("Dock.LayerName"), next, selected_id_, mdfx::UndoMergeStyle);
	});

	connect(edit_markdown_, &QPlainTextEdit::textChanged, this, [this] {
		if (updating_ui_ || !selectedLayer())
			return;
		const std::string md = edit_markdown_->toPlainText().toStdString();
		if (md == selectedLayer()->markdown)
			return;
		mdfx::Composition next = comp_;
		for (auto &l : next.layers) {
			if (l.id == selected_id_) {
				l.markdown = md;
				break;
			}
		}
		commitChange("Markdown", next, selected_id_, mdfx::UndoMergeMarkdown);
	});

	// Inspector: Geometry & Opacity
	auto onGeoChanged = [this] {
		if (updating_ui_ || !selectedLayer())
			return;
		mdfx::Composition next = comp_;
		for (auto &l : next.layers) {
			if (l.id == selected_id_) {
				l.rect.x = spin_x_->value();
				l.rect.y = spin_y_->value();
				l.rect.width = spin_w_->value();
				l.rect.height = spin_h_->value();
				break;
			}
		}
		commitChange(T("Dock.Section.Geometry"), next, selected_id_, mdfx::UndoMergeGeometry);
	};
	for (auto *s : {spin_x_, spin_y_, spin_w_, spin_h_})
		connect(s, QOverload<int>::of(&QSpinBox::valueChanged), this, onGeoChanged);

	connect(slider_opacity_, &QSlider::valueChanged, this, [this](int val) {
		lbl_opacity_->setText(QString("%1%").arg(val));
		if (updating_ui_ || !selectedLayer())
			return;
		mdfx::Composition next = comp_;
		for (auto &l : next.layers) {
			if (l.id == selected_id_) {
				l.opacity = static_cast<double>(val) / 100.0;
				break;
			}
		}
		commitChange(T("Dock.Opacity"), next, selected_id_, mdfx::UndoMergeOpacity);
	});

	// Inspector: Style
	auto onStyleChanged = [this] {
		if (updating_ui_ || !selectedLayer())
			return;
		mdfx::Composition next = comp_;
		for (auto &l : next.layers) {
			if (l.id == selected_id_) {
				l.style.font_family = font_combo_->currentFont().family().toStdString();
				l.style.font_size = spin_font_size_->value();
				l.style.font_weight = combo_weight_->currentData().toInt();
				l.style.italic = btn_italic_->isChecked();
				l.style.line_height = spin_line_height_->value();
				break;
			}
		}
		commitChange(T("Dock.Section.Style"), next, selected_id_, mdfx::UndoMergeStyle);
	};
	connect(font_combo_, &QFontComboBox::currentFontChanged, this, onStyleChanged);
	connect(spin_font_size_, QOverload<int>::of(&QSpinBox::valueChanged), this, onStyleChanged);
	connect(combo_weight_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, onStyleChanged);
	connect(btn_italic_, &QToolButton::toggled, this, onStyleChanged);
	connect(spin_line_height_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, onStyleChanged);

	connect(btn_color_, &QPushButton::clicked, this, [this] {
		const auto *l = selectedLayer();
		if (!l)
			return;
		const QColor init(l->style.foreground.r, l->style.foreground.g, l->style.foreground.b,
				  l->style.foreground.a);
		const QColor chosen =
			QColorDialog::getColor(init, this, T("Source.Color"), QColorDialog::ShowAlphaChannel);
		if (!chosen.isValid())
			return;
		mdfx::Composition next = comp_;
		for (auto &nl : next.layers) {
			if (nl.id == selected_id_) {
				nl.style.foreground = {
					static_cast<uint8_t>(chosen.red()),
					static_cast<uint8_t>(chosen.green()),
					static_cast<uint8_t>(chosen.blue()),
					static_cast<uint8_t>(chosen.alpha()),
				};
				break;
			}
		}
		commitChange(T("Source.Color"), next, selected_id_, mdfx::UndoNoMerge);
	});

	auto connectAlign = [&](QToolButton *btn, const char *val) {
		connect(btn, &QToolButton::clicked, this, [this, val] {
			if (updating_ui_ || !selectedLayer())
				return;
			mdfx::Composition next = comp_;
			for (auto &l : next.layers) {
				if (l.id == selected_id_) {
					l.style.align = val;
					break;
				}
			}
			commitChange(T("Source.Align"), next, selected_id_, mdfx::UndoNoMerge);
		});
	};
	connectAlign(btn_align_left_, "left");
	connectAlign(btn_align_center_, "center");
	connectAlign(btn_align_right_, "right");

	// Inspector: FX Cards (rainbow & aurora are mutually exclusive)
	connect(fx_rainbow_, &QToolButton::toggled, this, [this](bool on) {
		if (updating_ui_)
			return;
		if (on && fx_aurora_->isChecked()) {
			QSignalBlocker b(fx_aurora_);
			fx_aurora_->setChecked(false);
		}
		applyFxFromUi(true);
	});
	connect(fx_aurora_, &QToolButton::toggled, this, [this](bool on) {
		if (updating_ui_)
			return;
		if (on && fx_rainbow_->isChecked()) {
			QSignalBlocker b(fx_rainbow_);
			fx_rainbow_->setChecked(false);
		}
		applyFxFromUi(true);
	});
	for (auto *card : {fx_wavy_, fx_pulse_, fx_glow_}) {
		connect(card, &QToolButton::toggled, this, [this] {
			if (!updating_ui_)
				applyFxFromUi(true);
		});
	}
	for (auto *sl : {slider_fx_speed_, slider_fx_amp_, slider_fx_freq_, slider_fx_phase_, slider_fx_glow_}) {
		connect(sl, &QSlider::valueChanged, this, [this] {
			if (!updating_ui_)
				applyFxFromUi(false);
		});
	}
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

/* ============================================================================
 * UI Sync
 * ========================================================================== */

void MdfxDock::syncAllUi()
{
	canvas_view_->setComposition(comp_, selected_id_);
	syncLayerList();
	syncInspector();
}

void MdfxDock::syncLayerList()
{
	updating_ui_ = true;
	layer_list_->clear();
	// Show top-most layer first (standard design tool order)
	int selected_row = -1;
	for (int i = static_cast<int>(comp_.layers.size()) - 1; i >= 0; --i) {
		const auto &l = comp_.layers[static_cast<size_t>(i)];
		QString label = QString::fromStdString(l.name);
		if (!l.visible)
			label = "[oculto] " + label;
		if (l.locked)
			label += " 🔒";
		auto *item = new QListWidgetItem(label, layer_list_);
		item->setData(Qt::UserRole, QString::fromStdString(l.id));
		if (l.id == selected_id_)
			selected_row = layer_list_->count() - 1;
	}
	if (selected_row >= 0)
		layer_list_->setCurrentRow(selected_row);
	updating_ui_ = false;
}

void MdfxDock::syncInspector()
{
	const auto *l = selectedLayer();
	inspector_body_->setEnabled(l != nullptr);
	if (!l)
		return;

	updating_ui_ = true;

	if (edit_name_->text().toStdString() != l->name)
		edit_name_->setText(QString::fromStdString(l->name));

	if (edit_markdown_->toPlainText().toStdString() != l->markdown)
		edit_markdown_->setPlainText(QString::fromStdString(l->markdown));

	spin_x_->setValue(static_cast<int>(std::lround(l->rect.x)));
	spin_y_->setValue(static_cast<int>(std::lround(l->rect.y)));
	spin_w_->setValue(static_cast<int>(std::lround(l->rect.width)));
	spin_h_->setValue(static_cast<int>(std::lround(l->rect.height)));

	const int op_pct = std::clamp(static_cast<int>(std::lround(l->opacity * 100.0)), 0, 100);
	slider_opacity_->setValue(op_pct);
	lbl_opacity_->setText(QString("%1%").arg(op_pct));

	font_combo_->setCurrentFont(QFont(QString::fromStdString(l->style.font_family)));
	spin_font_size_->setValue(l->style.font_size);

	int widx = combo_weight_->findData(l->style.font_weight);
	if (widx < 0)
		widx = 0;
	combo_weight_->setCurrentIndex(widx);
	btn_italic_->setChecked(l->style.italic);
	updateColorButton(l->style.foreground);
	spin_line_height_->setValue(l->style.line_height);

	btn_align_left_->setChecked(l->style.align == "left");
	btn_align_center_->setChecked(l->style.align == "center");
	btn_align_right_->setChecked(l->style.align == "right");

	updateFxControlsFromMarkdown(l->markdown);

	updating_ui_ = false;
}

void MdfxDock::updateColorButton(const mdfx::RgbaColor &c)
{
	const QString hex = QString::fromStdString(mdfx::rgba_to_hex(c));
	const int luma = (c.r * 299 + c.g * 587 + c.b * 114) / 1000;
	const char *fg = (luma > 135) ? "#111" : "#fff";
	btn_color_->setText(hex.left(7));
	btn_color_->setStyleSheet(
		QString("background: rgba(%1,%2,%3,%4); color: %5; border: 1px solid rgba(255,255,255,0.25); "
			"border-radius: 4px; padding: 3px 6px;")
			.arg(c.r)
			.arg(c.g)
			.arg(c.b)
			.arg(c.a)
			.arg(fg));
}

void MdfxDock::updateFxControlsFromMarkdown(const std::string &markdown)
{
	int line = -1;
	mdfx::FxConfig fx;
	mdfx::find_first_heading_fx(markdown, line, fx);

	fx_wavy_->setChecked(fx.has_wavy);
	fx_rainbow_->setChecked(fx.color_fx == mdfx::ColorFx::Rainbow);
	fx_aurora_->setChecked(fx.color_fx == mdfx::ColorFx::Aurora);
	fx_pulse_->setChecked(fx.has_pulse);
	fx_glow_->setChecked(fx.has_glow);

	const int sp = std::clamp(static_cast<int>(std::lround(fx.speed * 100.0f)), 0, 300);
	const int am = std::clamp(static_cast<int>(std::lround(fx.amplitude)), 0, 64);
	const int fr = std::clamp(static_cast<int>(std::lround(fx.frequency * 10.0f)), 0, 40);
	const int ph = std::clamp(static_cast<int>(std::lround(fx.phase * 100.0f)), 0, 100);
	const int gl = std::clamp(static_cast<int>(std::lround(fx.glow * 100.0f)), 0, 100);

	slider_fx_speed_->setValue(sp);
	slider_fx_amp_->setValue(am);
	slider_fx_freq_->setValue(fr);
	slider_fx_phase_->setValue(ph);
	slider_fx_glow_->setValue(gl);

	lbl_fx_speed_->setText(QString::number(fx.speed, 'f', 2));
	lbl_fx_amp_->setText(QString("%1 px").arg(am));
	lbl_fx_freq_->setText(QString::number(fx.frequency, 'f', 1));
	lbl_fx_phase_->setText(QString::number(fx.phase, 'f', 2));
	lbl_fx_glow_->setText(QString::number(fx.glow, 'f', 2));
}

void MdfxDock::applyFxFromUi(bool commit_now)
{
	const auto *l = selectedLayer();
	if (!l)
		return;

	mdfx::FxConfig fx;
	fx.has_wavy = fx_wavy_->isChecked();
	if (fx_rainbow_->isChecked())
		fx.color_fx = mdfx::ColorFx::Rainbow;
	else if (fx_aurora_->isChecked())
		fx.color_fx = mdfx::ColorFx::Aurora;
	fx.has_pulse = fx_pulse_->isChecked();
	fx.has_glow = fx_glow_->isChecked();

	fx.speed = static_cast<float>(slider_fx_speed_->value()) / 100.0f;
	fx.amplitude = static_cast<float>(slider_fx_amp_->value());
	fx.frequency = static_cast<float>(slider_fx_freq_->value()) / 10.0f;
	fx.phase = static_cast<float>(slider_fx_phase_->value()) / 100.0f;
	fx.glow = static_cast<float>(slider_fx_glow_->value()) / 100.0f;

	lbl_fx_speed_->setText(QString::number(fx.speed, 'f', 2));
	lbl_fx_amp_->setText(QString("%1 px").arg(slider_fx_amp_->value()));
	lbl_fx_freq_->setText(QString::number(fx.frequency, 'f', 1));
	lbl_fx_phase_->setText(QString::number(fx.phase, 'f', 2));
	lbl_fx_glow_->setText(QString::number(fx.glow, 'f', 2));

	std::string md = l->markdown;
	int line = -1;
	mdfx::FxConfig dummy;
	if (!mdfx::find_first_heading_fx(md, line, dummy)) {
		if (!fx.active())
			return;
		// Promote first line to ATX heading so toggling an FX card works immediately
		if (md.empty())
			md = "# Título";
		else
			md = "# " + md;
		line = 0;
	}

	const std::string patched = mdfx::patch_heading_fx(md, line, fx);
	if (patched == l->markdown)
		return;

	mdfx::Composition next = comp_;
	for (auto &nl : next.layers) {
		if (nl.id == selected_id_) {
			nl.markdown = patched;
			break;
		}
	}
	commitChange(T("Dock.Section.Fx"), next, selected_id_, commit_now ? mdfx::UndoNoMerge : mdfx::UndoMergeFx);
}
