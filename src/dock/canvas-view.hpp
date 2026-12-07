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

#include <QElapsedTimer>
#include <QImage>
#include <QGraphicsObject>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QTimer>

#include <string>
#include <unordered_map>
#include <vector>

class QGraphicsLineItem;
class QGraphicsRectItem;

class QTextDocument;

namespace mdfx {

class CanvasView;

class LayerItem final : public QGraphicsObject {
	Q_OBJECT

public:
	enum Handle {
		None = -1,
		TopLeft = 0,
		Top,
		TopRight,
		Right,
		BottomRight,
		Bottom,
		BottomLeft,
		Left,
	};

	LayerItem(const Layer &layer, bool locked, CanvasView *view);

	void syncFromLayer(const Layer &layer, bool locked, bool selected);
	// boundingRect() depends on the view zoom (handle size): call when the view transform changes.
	void viewScaleChanged();
	const std::string &layerId() const { return id_; }
	const Layer &layer() const { return layer_; }
	LayerRect currentRect() const;

	// Animation preview: draws the layer with this pose (no frame, tag or handles) until clearPose()
	void setPose(const LayerPose &pose);
	// Same, for an animation by line, word or letter: each piece of the text with its own pose
	void setPieces(const LayerAnim &anim, bool entering, double elapsed);
	void clearPose();

	QRectF boundingRect() const override;
	void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override;

protected:
	void hoverMoveEvent(QGraphicsSceneHoverEvent *event) override;
	void mousePressEvent(QGraphicsSceneMouseEvent *event) override;
	void mouseMoveEvent(QGraphicsSceneMouseEvent *event) override;
	void mouseReleaseEvent(QGraphicsSceneMouseEvent *event) override;
	void mouseDoubleClickEvent(QGraphicsSceneMouseEvent *event) override;

private:
	Handle hitHandle(const QPointF &local_pos) const;
	QRectF handleRect(Handle h) const;
	qreal handleHalfSize() const;
	void setupDocument(QTextDocument &doc) const;
	void buildPieceCache();

	std::string id_;
	Layer layer_;
	bool locked_ = false;
	bool selected_ = false;
	CanvasView *view_ = nullptr;
	bool posed_ = false;
	LayerPose pose_;
	// Animation by pieces: the text drawn once into an image, its words as laid out, the moment
	bool pieces_ = false;
	LayerAnim piece_anim_;
	bool piece_entering_ = true;
	double piece_elapsed_ = 0.0;
	QImage piece_img_;
	std::vector<TextRun> piece_runs_;

	// Drag / resize state
	bool dragging_ = false;
	Handle active_handle_ = None;
	QPointF press_scene_;
	LayerRect start_rect_;
};

class CanvasView final : public QGraphicsView {
	Q_OBJECT

public:
	explicit CanvasView(QWidget *parent = nullptr);

	void setComposition(const Composition &comp, const std::string &selected_id);
	void fitCanvas();

	// ▶ in the Animate tab: plays every layer's entrance (or exit) on the canvas, then puts them back.
	// Only the dock: the source in OBS is not touched.
	void playAnimation(bool entering);
	void stopAnimation();

	// Snap calculation called by LayerItem during drag/resize (Alt disables snap)
	LayerRect snapMove(const std::string &id, const LayerRect &candidate, bool disable_snap);
	LayerRect snapResize(const std::string &id, const LayerRect &candidate, LayerItem::Handle handle,
			     bool disable_snap);
	void clearSnapGuides();

	// Internal callbacks invoked by LayerItem
	void notifySelect(const std::string &id);
	void notifyPreviewRect(const std::string &id, const LayerRect &rect);
	void notifyCommitRect(const std::string &id, const LayerRect &before, const LayerRect &after);
	void notifyDoubleClick(const std::string &id, bool code);

signals:
	void layerSelected(const QString &layerId);
	void layerRectPreview(const QString &layerId, double x, double y, double w, double h);
	void layerRectCommitted(const QString &layerId, double ox, double oy, double ow, double oh, double nx,
				double ny, double nw, double nh);
	// code: Ctrl was held (open the full Markdown instead of the text alone)
	void layerDoubleClicked(const QString &layerId, bool code);
	void nudgeRequested(double dx, double dy);
	void deleteRequested();
	void duplicateRequested();

protected:
	void resizeEvent(QResizeEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;
	void keyPressEvent(QKeyEvent *event) override;
	void drawBackground(QPainter *painter, const QRectF &rect) override;

private:
	void showGuides(const std::vector<double> &xs, const std::vector<double> &ys);

	QGraphicsScene *scene_ = nullptr;
	QGraphicsRectItem *canvas_frame_ = nullptr;
	std::vector<QGraphicsLineItem *> guide_lines_;
	std::unordered_map<std::string, LayerItem *> items_;
	Composition comp_;
	std::string selected_id_;

	void tickAnimation();
	QTimer anim_timer_;
	QElapsedTimer anim_clock_;
	bool anim_entering_ = true;
};

} // namespace mdfx
