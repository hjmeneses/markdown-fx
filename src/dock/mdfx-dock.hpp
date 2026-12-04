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

#include "model/composition.hpp"

#include <obs.hpp>
#include <obs-frontend-api.h>

#include <QTimer>
#include <QUndoStack>
#include <QWidget>

#include <string>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QFontComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QSlider;
class QSpinBox;
class QToolButton;

class ObsPreviewWidget;

namespace mdfx {
class CanvasView;
}

class MdfxDock : public QWidget {
	Q_OBJECT

public:
	explicit MdfxDock(QWidget *parent = nullptr);
	~MdfxDock() override;

public slots:
	void scheduleSourceRefresh();
	void refreshSources();
	void onExternalSourceUpdated(quintptr srcPtr);

private:
	void buildUi();
	void connectSignals();
	void applyStylesheet();

	// Source management
	void selectSourceByName(const std::string &name);
	void createNewSource();
	void loadFromActiveSource();
	void pushToActiveSource(const mdfx::Composition &comp);
	void clearActiveSource();

	// Composition & Undo helpers
	mdfx::Layer *selectedLayer();
	const mdfx::Layer *selectedLayer() const;
	void applyState(const mdfx::Composition &comp, const std::string &selected_id, bool push_to_obs = true);
	void commitChange(const QString &label, const mdfx::Composition &next, const std::string &next_selected,
			  int merge_id = -1);

	// UI synchronization
	void syncAllUi();
	void syncLayerList();
	void syncInspector();
	void updateColorButton(const mdfx::RgbaColor &c);
	void updateFxControlsFromMarkdown(const std::string &markdown);
	void applyFxFromUi(bool commit_now);

	// Layer actions
	void addLayer(mdfx::Layer layer, const QString &undo_label);
	void duplicateSelectedLayer();
	void deleteSelectedLayer();
	void moveSelectedLayer(int delta);
	void toggleSelectedVisible();
	void toggleSelectedLocked();

	// OBS callbacks
	static void onFrontendEvent(enum obs_frontend_event event, void *data);
	static void onObsStructure(void *data, calldata_t *cd);
	static void onObsSourceUpdate(void *data, calldata_t *cd);

	// State
	bool alive_ = true;
	bool updating_ui_ = false;
	bool self_updating_obs_ = false;
	OBSWeakSource active_source_;
	std::string active_source_name_;
	std::string last_pushed_json_;
	mdfx::Composition comp_;
	std::string selected_id_;
	QUndoStack *undo_stack_ = nullptr;
	QTimer refresh_timer_;

	// Top bar
	QComboBox *source_combo_ = nullptr;
	QPushButton *btn_new_source_ = nullptr;
	QPushButton *btn_add_title_ = nullptr;
	QPushButton *btn_add_text_ = nullptr;
	QPushButton *btn_add_table_ = nullptr;
	QToolButton *btn_undo_ = nullptr;
	QToolButton *btn_redo_ = nullptr;
	QCheckBox *chk_live_ = nullptr;
	QPushButton *btn_apply_ = nullptr;
	QToolButton *btn_gpu_preview_ = nullptr;

	// Center workspace
	ObsPreviewWidget *gpu_preview_ = nullptr;
	mdfx::CanvasView *canvas_view_ = nullptr;
	QListWidget *layer_list_ = nullptr;
	QToolButton *btn_layer_up_ = nullptr;
	QToolButton *btn_layer_down_ = nullptr;
	QToolButton *btn_layer_vis_ = nullptr;
	QToolButton *btn_layer_lock_ = nullptr;
	QToolButton *btn_layer_dup_ = nullptr;
	QToolButton *btn_layer_del_ = nullptr;

	// Right inspector
	QWidget *inspector_body_ = nullptr;
	QLineEdit *edit_name_ = nullptr;
	QPlainTextEdit *edit_markdown_ = nullptr;
	QSpinBox *spin_x_ = nullptr;
	QSpinBox *spin_y_ = nullptr;
	QSpinBox *spin_w_ = nullptr;
	QSpinBox *spin_h_ = nullptr;
	QSlider *slider_opacity_ = nullptr;
	QLabel *lbl_opacity_ = nullptr;

	QFontComboBox *font_combo_ = nullptr;
	QSpinBox *spin_font_size_ = nullptr;
	QComboBox *combo_weight_ = nullptr;
	QToolButton *btn_italic_ = nullptr;
	QPushButton *btn_color_ = nullptr;
	QDoubleSpinBox *spin_line_height_ = nullptr;
	QToolButton *btn_align_left_ = nullptr;
	QToolButton *btn_align_center_ = nullptr;
	QToolButton *btn_align_right_ = nullptr;

	// FX cards & sliders
	QToolButton *fx_wavy_ = nullptr;
	QToolButton *fx_rainbow_ = nullptr;
	QToolButton *fx_aurora_ = nullptr;
	QToolButton *fx_pulse_ = nullptr;
	QToolButton *fx_glow_ = nullptr;

	QSlider *slider_fx_speed_ = nullptr;
	QLabel *lbl_fx_speed_ = nullptr;
	QSlider *slider_fx_amp_ = nullptr;
	QLabel *lbl_fx_amp_ = nullptr;
	QSlider *slider_fx_freq_ = nullptr;
	QLabel *lbl_fx_freq_ = nullptr;
	QSlider *slider_fx_phase_ = nullptr;
	QLabel *lbl_fx_phase_ = nullptr;
	QSlider *slider_fx_glow_ = nullptr;
	QLabel *lbl_fx_glow_ = nullptr;
};
