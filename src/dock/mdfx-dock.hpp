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

#include <array>
#include <functional>
#include <string>
#include <vector>

class QCheckBox;
class QComboBox;
class QGridLayout;
class QLabel;
class QListWidget;
class QPushButton;
class QSplitter;
class QStackedWidget;
class QToolButton;

class ObsPreviewWidget;

namespace mdfx {
class AnimPanel;
class CanvasView;
class ContextToolbar;
class EffectsPanel;
class MarkdownEditor;
class TextPanel;
struct TextTemplate;
} // namespace mdfx

// Canva-style text module: side panel (Text · Effects · Animate · Layers) + contextual bar over the canvas.
class MdfxDock : public QWidget {
	Q_OBJECT

public:
	explicit MdfxDock(QWidget *parent = nullptr);
	~MdfxDock() override;

public slots:
	void scheduleSourceRefresh();
	void refreshSources();
	void onExternalSourceUpdated(quintptr srcPtr);

protected:
	void resizeEvent(QResizeEvent *event) override;

private:
	enum SideTab { TabText = 0, TabEffects, TabAnim, TabLayers, TabCount };

	void buildUi();
	QWidget *buildLayersPage(QWidget *parent);
	void connectSignals();
	void applyStylesheet();
	void updateResponsiveLayout();
	void showSideTab(int tab);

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
	// Copies the composition, lets `fn` edit the selected layer and commits it as one undo step.
	void mutateSelected(const QString &label, int merge_id, const std::function<void(mdfx::Layer &)> &fn);

	// UI synchronization
	void syncAllUi();
	void syncLayerList();
	void syncSelectionUi();
	void applyFx(const mdfx::FxConfig &fx, bool commit_now);

	// Layer actions
	void addLayer(mdfx::Layer layer, const QString &undo_label);
	void insertTemplate(const mdfx::TextTemplate *tpl);
	void requestFonts(const std::vector<mdfx::Layer> &layers);
	void duplicateSelectedLayer();
	void deleteSelectedLayer();
	void moveSelectedLayer(int delta);
	void toggleSelectedVisible();
	void toggleSelectedLocked();
	// text_only: the headings' {fx=...} code hidden (double click); false: the full Markdown (</>, Ctrl + double click)
	void openMarkdownEditor(bool text_only);

	// ▶ with the GPU view open: the animation plays on a private copy of the source, rendered there
	// (what is on air is never touched), then the view goes back to the real source
	void playGpuAnimation(bool entering);
	void pollGpuAnimation(int token, bool entering, double total, int waited_ms);
	void endGpuAnimation();

	// OBS callbacks
	static void onFrontendEvent(enum obs_frontend_event event, void *data);
	static void onObsStructure(void *data, calldata_t *cd);
	static void onObsSourceUpdate(void *data, calldata_t *cd);

	// State
	bool alive_ = true;
	bool updating_ui_ = false;
	bool self_updating_obs_ = false;
	bool narrow_ = false;
	OBSWeakSource active_source_;
	std::string active_source_name_;
	std::string last_pushed_json_;
	mdfx::Composition comp_;
	std::string selected_id_;
	QUndoStack *undo_stack_ = nullptr;
	QTimer refresh_timer_;
	OBSSource anim_preview_src_;
	int anim_preview_token_ = 0;

	// Header
	QGridLayout *header_grid_ = nullptr;
	QWidget *header_a_ = nullptr;
	QWidget *header_b_ = nullptr;
	QComboBox *source_combo_ = nullptr;
	QPushButton *btn_new_source_ = nullptr;
	QToolButton *btn_undo_ = nullptr;
	QToolButton *btn_redo_ = nullptr;
	QCheckBox *chk_live_ = nullptr;
	QPushButton *btn_apply_ = nullptr;
	QToolButton *btn_gpu_preview_ = nullptr;

	// Side panel
	QSplitter *main_split_ = nullptr;
	QWidget *side_panel_ = nullptr;
	QWidget *workspace_ = nullptr;
	std::array<QToolButton *, TabCount> side_tabs_{};
	QStackedWidget *side_stack_ = nullptr;
	mdfx::TextPanel *text_panel_ = nullptr;
	mdfx::EffectsPanel *effects_panel_ = nullptr;
	mdfx::AnimPanel *anim_panel_ = nullptr;

	// Layers page
	QListWidget *layer_list_ = nullptr;
	QToolButton *btn_layer_up_ = nullptr;
	QToolButton *btn_layer_down_ = nullptr;
	QToolButton *btn_layer_vis_ = nullptr;
	QToolButton *btn_layer_lock_ = nullptr;
	QToolButton *btn_layer_dup_ = nullptr;
	QToolButton *btn_layer_del_ = nullptr;

	// Workspace
	mdfx::ContextToolbar *context_bar_ = nullptr;
	QLabel *empty_hint_ = nullptr;
	QSplitter *preview_split_ = nullptr; // GPU view | canvas
	ObsPreviewWidget *gpu_preview_ = nullptr;
	mdfx::CanvasView *canvas_view_ = nullptr;
	mdfx::MarkdownEditor *md_editor_ = nullptr;
};
