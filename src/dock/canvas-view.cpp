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

#include "canvas-view.hpp"

#include "fonts/font-registry.hpp"
#include "render/markdown-html.hpp"

#include <QAbstractTextDocumentLayout>
#include <QCursor>
#include <QGraphicsBlurEffect>
#include <QGraphicsLineItem>
#include <QGraphicsRectItem>
#include <QGraphicsSceneHoverEvent>
#include <QGraphicsSceneMouseEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QRegularExpression>
#include <QResizeEvent>
#include <QTextBlock>
#include <QTextBlockFormat>
#include <QTextBoundaryFinder>
#include <QTextLayout>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextOption>

#include <obs-module.h>
#include <algorithm>
#include <cctype>
#include <cmath>

namespace mdfx {
namespace {

constexpr double kSnapThresholdPx = 12.0;
constexpr double kMinLayerW = 40.0;
constexpr double kMinLayerH = 24.0;

QColor to_qcolor(const RgbaColor &c)
{
	return QColor(c.r, c.g, c.b, c.a);
}

// Builds clean Markdown text for QGraphicsView preview (strips trailing {fx=...} annotations so
// the canvas text matches what renders in OBS).
QString preview_markdown_text(const Layer &layer)
{
	// QTextDocument looks fonts up by the name Qt registered (see fonts::family_alias)
	LayerStyle style = layer.style;
	style.font_family = fonts::family_alias(style.font_family);
	MarkdownDocument doc = build_markdown_html(
		layer.markdown, style, static_cast<uint32_t>(std::max(16.0, std::round(layer.rect.width))),
		static_cast<uint32_t>(std::max(16.0, std::round(layer.rect.height))));
	QString html = QString::fromStdString(doc.html);

	// QTextDocument forces its own size on <h1>..<h6> and ignores any CSS font-size there
	// (rule or inline), so every title previewed at ~18pt whatever the layer size. Turn the
	// headings into paragraphs with px sizes derived from the layer font, matching the
	// em values of the real renderer (markdown-html.cpp).
	static const QRegularExpression open_re(QStringLiteral("<h([1-6])(?:\\s[^>]*)?>"));
	static const QRegularExpression close_re(QStringLiteral("</h([1-6])>"));
	html.replace(open_re, QStringLiteral("<p class=\"mdfx-qt-h\\1\">"));
	html.replace(close_re, QStringLiteral("</p>"));

	struct HeadingCss {
		int level;
		double em;
		double margin_em;
		int weight;
	};
	static constexpr HeadingCss kHeadings[] = {
		{1, 2.0, 0.3, 800}, {2, 1.5, 0.35, 700}, {3, 1.25, 0.4, 700},
		{4, 1.0, 0.5, 700}, {5, 1.0, 0.5, 700},  {6, 1.0, 0.5, 700},
	};
	const double base = static_cast<double>(layer.style.font_size);
	QString css;
	for (const auto &h : kHeadings) {
		const double size = base * h.em;
		// .mdfx-layer p.x outranks the template's ".mdfx-layer p" margin rule
		css += QStringLiteral(
			       ".mdfx-layer p.mdfx-qt-h%1{font-size:%2px;margin-top:%3px;margin-bottom:%3px;font-weight:%4;}\n")
			       .arg(h.level)
			       .arg(std::lround(size))
			       .arg(std::lround(size * h.margin_em))
			       .arg(h.weight);
	}
	html.replace(QStringLiteral("</style>"), css + QStringLiteral("</style>"));
	return html;
}

bool is_blank(const std::string &s)
{
	return std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isspace(c) != 0; });
}

QString fx_badge_summary(const std::string &markdown)
{
	int line = -1;
	FxConfig fx;
	if (!find_first_heading_fx(markdown, line, fx) || !fx.active())
		return {};
	QStringList tags;
	for (const auto &name : fx_chain_names(fx))
		tags << QString::fromStdString(name);
	return tags.join(" + ");
}

} // namespace

/* ============================================================================
 * LayerItem
 * ========================================================================== */

LayerItem::LayerItem(const Layer &layer, bool locked, CanvasView *view)
	: id_(layer.id),
	  layer_(layer),
	  locked_(locked),
	  view_(view)
{
	setAcceptHoverEvents(true);
	setPos(layer.rect.x, layer.rect.y);
}

void LayerItem::syncFromLayer(const Layer &layer, bool locked, bool selected)
{
	prepareGeometryChange();
	layer_ = layer;
	locked_ = locked;
	selected_ = selected;
	setPos(layer.rect.x, layer.rect.y);
	setVisible(true);
	update();
}

void LayerItem::viewScaleChanged()
{
	prepareGeometryChange();
	update();
}

LayerRect LayerItem::currentRect() const
{
	return layer_.rect;
}

void LayerItem::setPose(const LayerPose &pose)
{
	posed_ = true;
	pose_ = pose;
	setOpacity(std::clamp(static_cast<qreal>(pose.alpha), 0.0, 1.0));
	// Moved and scaled around the layer center, like the source does
	const qreal cx = layer_.rect.width * 0.5;
	const qreal cy = layer_.rect.height * 0.5;
	QTransform t;
	t.translate(cx + pose.tx, cy + pose.ty);
	t.scale(pose.scale, pose.scale);
	t.translate(-cx, -cy);
	setTransform(t);
	if (pose.blur > 0.0f) {
		auto *blur = qobject_cast<QGraphicsBlurEffect *>(graphicsEffect());
		if (!blur) {
			blur = new QGraphicsBlurEffect();
			setGraphicsEffect(blur); // the item owns it
		}
		// The radius is in screen px; the pose is in canvas px
		const qreal scale = view_ ? std::max<qreal>(0.05, view_->transform().m11()) : 1.0;
		blur->setBlurRadius(pose.blur * scale);
	} else if (graphicsEffect()) {
		setGraphicsEffect(nullptr);
	}
	update();
}

void LayerItem::setupDocument(QTextDocument &doc) const
{
	doc.setDocumentMargin(0.0);
	doc.setTextWidth(layer_.rect.width);
	doc.setHtml(preview_markdown_text(layer_));
	if (layer_.style.align == "justify") {
		// Qt's CSS parser drops "text-align: justify"; set it on the blocks directly.
		QTextCursor cur(&doc);
		cur.select(QTextCursor::Document);
		QTextBlockFormat bf;
		bf.setAlignment(Qt::AlignJustify);
		cur.mergeBlockFormat(bf);
	}
}

// The text drawn once into an image (at about the zoom of the view) and its words as laid out:
// every frame of the preview only cuts the image into pieces.
void LayerItem::buildPieceCache()
{
	QTextDocument doc;
	setupDocument(doc);
	const qreal zoom = view_ ? std::clamp(view_->transform().m11() * 2.0, 0.25, 2.0) : 1.0;
	const QSize size(std::max(1, static_cast<int>(std::ceil(layer_.rect.width * zoom))),
			 std::max(1, static_cast<int>(std::ceil(layer_.rect.height * zoom))));
	piece_img_ = QImage(size, QImage::Format_ARGB32_Premultiplied);
	piece_img_.fill(Qt::transparent);
	{
		QPainter p(&piece_img_);
		p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
		p.scale(zoom, zoom);
		doc.drawContents(&p, QRectF(0.0, 0.0, layer_.rect.width, layer_.rect.height));
	}
	piece_img_.setDevicePixelRatio(zoom);

	// Words: runs of non-space characters on each line, letters at grapheme borders
	piece_runs_.clear();
	auto *dl = doc.documentLayout();
	for (QTextBlock block = doc.begin(); block.isValid(); block = block.next()) {
		const QTextLayout *tl = block.layout();
		if (!tl)
			continue;
		const QPointF origin = dl->blockBoundingRect(block).topLeft();
		const QString text = block.text();
		for (int li = 0; li < tl->lineCount(); ++li) {
			const QTextLine line = tl->lineAt(li);
			const int end = line.textStart() + line.textLength();
			int i = line.textStart();
			while (i < end) {
				while (i < end && text.at(i).isSpace())
					++i;
				const int start = i;
				while (i < end && !text.at(i).isSpace())
					++i;
				if (i <= start)
					continue;
				TextRun run;
				const qreal x0 = line.cursorToX(start);
				const qreal x1 = line.cursorToX(i);
				run.x = static_cast<float>(origin.x() + std::min(x0, x1));
				run.y = static_cast<float>(origin.y() + line.y());
				run.w = static_cast<float>(std::abs(x1 - x0));
				run.h = static_cast<float>(line.height());
				QTextBoundaryFinder bf(QTextBoundaryFinder::Grapheme, text.mid(start, i - start));
				for (int b = bf.toNextBoundary(); b > 0 && b < i - start; b = bf.toNextBoundary())
					run.cuts.push_back(static_cast<float>(origin.x() + line.cursorToX(start + b)));
				piece_runs_.push_back(std::move(run));
			}
		}
	}
}

void LayerItem::setPieces(const LayerAnim &anim, bool entering, double elapsed)
{
	if (!pieces_) {
		// The pieces move past the layer box: a larger bounding rect while they play
		prepareGeometryChange();
		pieces_ = true;
		setOpacity(1.0);
		setTransform(QTransform());
		setGraphicsEffect(nullptr);
		buildPieceCache();
	}
	posed_ = true;
	pose_ = LayerPose{};
	piece_anim_ = anim;
	piece_entering_ = entering;
	piece_elapsed_ = elapsed;
	update();
}

void LayerItem::clearPose()
{
	if (pieces_) {
		prepareGeometryChange();
		pieces_ = false;
		piece_img_ = QImage();
		piece_runs_.clear();
	}
	if (!posed_)
		return;
	posed_ = false;
	pose_ = LayerPose{};
	setOpacity(1.0);
	setTransform(QTransform());
	setGraphicsEffect(nullptr);
	update();
}

qreal LayerItem::handleHalfSize() const
{
	const qreal scale = view_ ? std::max<qreal>(0.05, view_->transform().m11()) : 1.0;
	return 5.5 / scale;
}

QRectF LayerItem::handleRect(Handle h) const
{
	const qreal w = layer_.rect.width;
	const qreal ht = layer_.rect.height;
	const qreal hs = handleHalfSize();
	QPointF c;
	switch (h) {
	case TopLeft:
		c = {0, 0};
		break;
	case Top:
		c = {w * 0.5, 0};
		break;
	case TopRight:
		c = {w, 0};
		break;
	case Right:
		c = {w, ht * 0.5};
		break;
	case BottomRight:
		c = {w, ht};
		break;
	case Bottom:
		c = {w * 0.5, ht};
		break;
	case BottomLeft:
		c = {0, ht};
		break;
	case Left:
		c = {0, ht * 0.5};
		break;
	default:
		return {};
	}
	return QRectF(c.x() - hs, c.y() - hs, hs * 2.0, hs * 2.0);
}

LayerItem::Handle LayerItem::hitHandle(const QPointF &local_pos) const
{
	if (!selected_ || locked_)
		return None;
	for (int i = TopLeft; i <= Left; ++i) {
		auto h = static_cast<Handle>(i);
		QRectF r = handleRect(h);
		const qreal pad = handleHalfSize() * 0.6;
		r.adjust(-pad, -pad, pad, pad);
		if (r.contains(local_pos))
			return h;
	}
	return None;
}

QRectF LayerItem::boundingRect() const
{
	// While the pieces play they can travel up to 400 px (slide) or grow (pop) past the box
	const qreal m = pieces_ ? 420.0 : handleHalfSize() * 2.2;
	return QRectF(-m, -m, layer_.rect.width + m * 2.0, layer_.rect.height + m * 2.0);
}

void LayerItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *)
{
	const QRectF box(0.0, 0.0, layer_.rect.width, layer_.rect.height);
	const qreal inv_scale = view_ ? (1.0 / std::max<qreal>(0.05, view_->transform().m11())) : 1.0;

	if (pieces_) {
		// Each line, word or letter cut from the image and drawn with its own pose (no blur here)
		const std::vector<AnimRect> cells = anim_cells(piece_runs_, anim_effective_unit(piece_anim_),
							       AnimRect{0.0f, 0.0f, static_cast<float>(box.width()),
									static_cast<float>(box.height())});
		const qreal zoom = piece_img_.devicePixelRatio();
		for (size_t i = 0; i < cells.size(); ++i) {
			const AnimRect &c = cells[i];
			const LayerPose pose =
				anim_unit_pose(piece_anim_, piece_entering_, piece_elapsed_, i, cells.size(), c.w, c.h);
			if (pose.alpha <= 0.0f || pose.scale <= 0.0f || pose.reveal <= 0.0f)
				continue;
			const QRectF cell(c.x, c.y, c.w, c.h);
			painter->save();
			painter->setOpacity(std::clamp(layer_.opacity, 0.05, 1.0) *
					    std::clamp(static_cast<qreal>(pose.alpha), 0.0, 1.0));
			painter->translate(cell.center().x() + pose.tx, cell.center().y() + pose.ty);
			painter->scale(pose.scale, pose.scale);
			painter->translate(-cell.center());
			QRectF clip = cell;
			clip.setWidth(cell.width() * std::clamp(static_cast<qreal>(pose.reveal), 0.0, 1.0));
			painter->setClipRect(clip);
			const QRectF src(cell.x() * zoom, cell.y() * zoom, cell.width() * zoom, cell.height() * zoom);
			painter->drawImage(cell, piece_img_, src);
			painter->restore();
		}
		return;
	}

	painter->save();
	painter->setOpacity(std::clamp(layer_.opacity, 0.05, 1.0));

	painter->save();
	QRectF clip = box;
	if (posed_) // wipe: only the revealed part, from the left
		clip.setWidth(box.width() * std::clamp(static_cast<qreal>(pose_.reveal), 0.0, 1.0));
	painter->setClipRect(clip);
	if (!layer_.placeholder.empty() && is_blank(layer_.markdown)) {
		// PowerPoint-style prompt in the layer's own font; only the dock shows it.
		QFont f(QString::fromStdString(fonts::family_alias(layer_.style.font_family)));
		f.setPixelSize(std::max(1, layer_.style.font_size));
		f.setWeight(static_cast<QFont::Weight>(std::clamp(layer_.style.font_weight, 100, 900)));
		f.setItalic(layer_.style.italic);
		painter->setFont(f);
		painter->setPen(QColor(255, 255, 255, 110));
		Qt::Alignment h = Qt::AlignLeft;
		if (layer_.style.align == "center")
			h = Qt::AlignHCenter;
		else if (layer_.style.align == "right")
			h = Qt::AlignRight;
		else if (layer_.style.align == "justify")
			h = Qt::AlignJustify;
		const Qt::Alignment v = (layer_.placeholder == "title") ? Qt::AlignVCenter : Qt::AlignTop;
		const char *key = (layer_.placeholder == "title") ? "Dock.PlaceholderTitle" : "Dock.PlaceholderBody";
		painter->drawText(box, static_cast<int>(h | v) | Qt::TextWordWrap,
				  QString::fromUtf8(obs_module_text(key)));
	} else {
		// Render lightweight HTML preview inside layer rect
		QTextDocument doc;
		setupDocument(doc);
		doc.drawContents(painter, box);
	}
	painter->restore();

	painter->restore();

	// Playing an animation preview: the text alone, as it will look on stream
	if (posed_)
		return;

	// Subtle box border + selection frame + handles
	QPen borderPen(selected_ ? QColor(0x38, 0xBD, 0xF8) : QColor(255, 255, 255, 70));
	borderPen.setWidthF((selected_ ? 2.0 : 1.0) * inv_scale);
	if (!selected_)
		borderPen.setStyle(Qt::DashLine);
	painter->setPen(borderPen);
	painter->setBrush(Qt::NoBrush);
	painter->drawRect(box);

	// Small FX pill tag on top-left when selected or when layer has FX
	const QString fx_tag = fx_badge_summary(layer_.markdown);
	if (selected_ || !fx_tag.isEmpty()) {
		painter->save();
		QFont tagFont("Segoe UI");
		tagFont.setPixelSize(std::max(10, static_cast<int>(std::lround(11.0 * inv_scale))));
		tagFont.setBold(true);
		painter->setFont(tagFont);

		QString label = QString::fromStdString(layer_.name);
		if (!fx_tag.isEmpty())
			label += " · FX: " + fx_tag;
		if (locked_)
			label += " [🔒]";

		const QFontMetrics fm(tagFont);
		const qreal padX = 6.0 * inv_scale;
		const qreal padY = 2.0 * inv_scale;
		const QSizeF sz(fm.horizontalAdvance(label) + padX * 2.0, fm.height() + padY * 2.0);
		const QRectF pill(0.0, -sz.height() - 2.0 * inv_scale, sz.width(), sz.height());
		painter->setPen(Qt::NoPen);
		painter->setBrush(selected_ ? QColor(0x0E, 0xA5, 0xE9, 230) : QColor(0x1E, 0x29, 0x3B, 200));
		painter->drawRoundedRect(pill, 4.0 * inv_scale, 4.0 * inv_scale);
		painter->setPen(Qt::white);
		painter->drawText(pill, Qt::AlignCenter, label);
		painter->restore();
	}

	if (selected_ && !locked_) {
		QPen hp(QColor(0x0E, 0xA5, 0xE9));
		hp.setWidthF(1.5 * inv_scale);
		painter->setPen(hp);
		painter->setBrush(Qt::white);
		for (int i = TopLeft; i <= Left; ++i)
			painter->drawRect(handleRect(static_cast<Handle>(i)));
	}
}

void LayerItem::hoverMoveEvent(QGraphicsSceneHoverEvent *event)
{
	if (locked_) {
		setCursor(Qt::ArrowCursor);
		return;
	}
	switch (hitHandle(event->pos())) {
	case TopLeft:
	case BottomRight:
		setCursor(Qt::SizeFDiagCursor);
		break;
	case TopRight:
	case BottomLeft:
		setCursor(Qt::SizeBDiagCursor);
		break;
	case Top:
	case Bottom:
		setCursor(Qt::SizeVerCursor);
		break;
	case Left:
	case Right:
		setCursor(Qt::SizeHorCursor);
		break;
	default:
		setCursor(Qt::SizeAllCursor);
		break;
	}
}

void LayerItem::mousePressEvent(QGraphicsSceneMouseEvent *event)
{
	if (event->button() != Qt::LeftButton) {
		event->ignore();
		return;
	}
	if (view_)
		view_->notifySelect(id_);
	if (locked_) {
		event->accept();
		return;
	}
	active_handle_ = hitHandle(event->pos());
	dragging_ = true;
	press_scene_ = event->scenePos();
	start_rect_ = layer_.rect;
	event->accept();
}

void LayerItem::mouseMoveEvent(QGraphicsSceneMouseEvent *event)
{
	if (!dragging_ || locked_)
		return;

	const QPointF delta = event->scenePos() - press_scene_;
	const bool disable_snap = (event->modifiers() & Qt::AltModifier) != 0;
	LayerRect cand = start_rect_;

	if (active_handle_ == None) {
		cand.x = std::round(start_rect_.x + delta.x());
		cand.y = std::round(start_rect_.y + delta.y());
		if (view_)
			cand = view_->snapMove(id_, cand, disable_snap);
	} else {
		const double right = start_rect_.x + start_rect_.width;
		const double bottom = start_rect_.y + start_rect_.height;
		switch (active_handle_) {
		case Left:
		case TopLeft:
		case BottomLeft:
			cand.x = std::min(right - kMinLayerW, std::round(start_rect_.x + delta.x()));
			cand.width = right - cand.x;
			break;
		case Right:
		case TopRight:
		case BottomRight:
			cand.width = std::max(kMinLayerW, std::round(start_rect_.width + delta.x()));
			break;
		default:
			break;
		}
		switch (active_handle_) {
		case Top:
		case TopLeft:
		case TopRight:
			cand.y = std::min(bottom - kMinLayerH, std::round(start_rect_.y + delta.y()));
			cand.height = bottom - cand.y;
			break;
		case Bottom:
		case BottomLeft:
		case BottomRight:
			cand.height = std::max(kMinLayerH, std::round(start_rect_.height + delta.y()));
			break;
		default:
			break;
		}
		if (view_)
			cand = view_->snapResize(id_, cand, active_handle_, disable_snap);
	}

	prepareGeometryChange();
	layer_.rect = cand;
	setPos(cand.x, cand.y);
	update();

	if (view_)
		view_->notifyPreviewRect(id_, cand);
	event->accept();
}

void LayerItem::mouseReleaseEvent(QGraphicsSceneMouseEvent *event)
{
	if (!dragging_)
		return;
	dragging_ = false;
	active_handle_ = None;
	if (view_) {
		view_->clearSnapGuides();
		if (layer_.rect != start_rect_)
			view_->notifyCommitRect(id_, start_rect_, layer_.rect);
	}
	event->accept();
}

void LayerItem::mouseDoubleClickEvent(QGraphicsSceneMouseEvent *event)
{
	if (event->button() == Qt::LeftButton && view_) {
		// Ctrl (Cmd on macOS) + double click: the full Markdown, effect code included
		view_->notifyDoubleClick(id_, (event->modifiers() & Qt::ControlModifier) != 0);
		event->accept();
	}
}

/* ============================================================================
 * CanvasView
 * ========================================================================== */

CanvasView::CanvasView(QWidget *parent) : QGraphicsView(parent)
{
	scene_ = new QGraphicsScene(this);
	// Few items, and their bounding rect follows the view zoom: a BSP index can keep stale
	// entries for deleted layers and paint a dangling item (crash when switching sources).
	scene_->setItemIndexMethod(QGraphicsScene::NoIndex);
	setScene(scene_);
	setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);
	setViewportUpdateMode(QGraphicsView::FullViewportUpdate);
	setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	setFrameShape(QFrame::NoFrame);
	setFocusPolicy(Qt::StrongFocus);
	setMinimumHeight(200);

	canvas_frame_ = scene_->addRect(0, 0, 1920, 1080, QPen(QColor(255, 255, 255, 90), 2.0), Qt::NoBrush);
	canvas_frame_->setZValue(-1000.0);

	anim_timer_.setInterval(16);
	connect(&anim_timer_, &QTimer::timeout, this, &CanvasView::tickAnimation);
}

void CanvasView::playAnimation(bool entering)
{
	anim_entering_ = entering;
	anim_clock_.start();
	tickAnimation();
	anim_timer_.start();
}

void CanvasView::stopAnimation()
{
	anim_timer_.stop();
	for (auto &[_, item] : items_)
		item->clearPose();
}

void CanvasView::tickAnimation()
{
	const double elapsed = static_cast<double>(anim_clock_.elapsed()) / 1000.0;
	double total = 0.0;
	for (auto &[_, item] : items_) {
		const Layer &l = item->layer();
		const LayerAnim &a = anim_entering_ ? l.anim_in : l.anim_out;
		total = std::max(total, a.end());
		if (a.active() && anim_effective_unit(a) != AnimUnit::Layer)
			item->setPieces(a, anim_entering_, elapsed);
		else
			item->setPose(anim_pose(a, anim_entering_, elapsed, l.rect.width, l.rect.height));
	}
	// After an exit the empty canvas stays a moment, then everything comes back
	if (elapsed > total + (anim_entering_ ? 0.3 : 0.7))
		stopAnimation();
}

void CanvasView::setComposition(const Composition &comp, const std::string &selected_id)
{
	const bool canvas_resized =
		(comp_.canvas_width != comp.canvas_width || comp_.canvas_height != comp.canvas_height);
	comp_ = comp;
	selected_id_ = selected_id;

	const qreal cw = static_cast<qreal>(comp_.canvas_width);
	const qreal ch = static_cast<qreal>(comp_.canvas_height);
	canvas_frame_->setRect(0, 0, cw, ch);
	const qreal pad = std::max(cw, ch) * 0.06;
	scene_->setSceneRect(-pad, -pad, cw + pad * 2.0, ch + pad * 2.0);

	// Track live IDs
	std::unordered_map<std::string, bool> seen;
	int z = 0;
	for (const auto &l : comp_.layers) {
		seen[l.id] = true;
		const bool vis = effective_visible(comp_, l);
		const bool locked = effective_locked(comp_, l);
		const bool sel = (l.id == selected_id_);

		auto it = items_.find(l.id);
		if (!vis) {
			if (it != items_.end())
				it->second->setVisible(false);
			continue;
		}
		if (it == items_.end()) {
			auto *item = new LayerItem(l, locked, this);
			scene_->addItem(item);
			items_[l.id] = item;
			it = items_.find(l.id);
		}
		it->second->setZValue(static_cast<qreal>(z++));
		it->second->syncFromLayer(l, locked, sel);
	}

	for (auto it = items_.begin(); it != items_.end();) {
		if (seen.find(it->first) == seen.end()) {
			scene_->removeItem(it->second);
			delete it->second;
			it = items_.erase(it);
		} else {
			++it;
		}
	}

	if (canvas_resized)
		fitCanvas();
	viewport()->update();
}

void CanvasView::fitCanvas()
{
	if (comp_.canvas_width == 0 || comp_.canvas_height == 0)
		return;
	const qreal cw = static_cast<qreal>(comp_.canvas_width);
	const qreal ch = static_cast<qreal>(comp_.canvas_height);
	const qreal pad = std::max(cw, ch) * 0.04;
	fitInView(QRectF(-pad, -pad, cw + pad * 2.0, ch + pad * 2.0), Qt::KeepAspectRatio);
	for (auto &[id, item] : items_)
		item->viewScaleChanged();
}

LayerRect CanvasView::snapMove(const std::string &id, const LayerRect &candidate, bool disable_snap)
{
	clearSnapGuides();
	if (disable_snap)
		return candidate;

	const double cw = static_cast<double>(comp_.canvas_width);
	const double ch = static_cast<double>(comp_.canvas_height);

	std::vector<double> targets_x = {0.0, cw * 0.5, cw};
	std::vector<double> targets_y = {0.0, ch * 0.5, ch};
	for (const auto &other : comp_.layers) {
		if (other.id == id || !effective_visible(comp_, other))
			continue;
		targets_x.push_back(other.rect.x);
		targets_x.push_back(other.rect.x + other.rect.width * 0.5);
		targets_x.push_back(other.rect.x + other.rect.width);
		targets_y.push_back(other.rect.y);
		targets_y.push_back(other.rect.y + other.rect.height * 0.5);
		targets_y.push_back(other.rect.y + other.rect.height);
	}

	LayerRect out = candidate;
	std::vector<double> gx, gy;

	// Snap X (left, center, right)
	double best_dx = kSnapThresholdPx + 1.0;
	double snap_x_line = 0.0;
	bool snapped_x = false;
	const double edges_x[3] = {candidate.x, candidate.x + candidate.width * 0.5, candidate.x + candidate.width};
	for (double e : edges_x) {
		for (double t : targets_x) {
			const double d = t - e;
			if (std::fabs(d) < std::fabs(best_dx)) {
				best_dx = d;
				snap_x_line = t;
				snapped_x = true;
			}
		}
	}
	if (snapped_x && std::fabs(best_dx) <= kSnapThresholdPx) {
		out.x = std::round(candidate.x + best_dx);
		gx.push_back(snap_x_line);
	}

	// Snap Y (top, center, bottom)
	double best_dy = kSnapThresholdPx + 1.0;
	double snap_y_line = 0.0;
	bool snapped_y = false;
	const double edges_y[3] = {candidate.y, candidate.y + candidate.height * 0.5, candidate.y + candidate.height};
	for (double e : edges_y) {
		for (double t : targets_y) {
			const double d = t - e;
			if (std::fabs(d) < std::fabs(best_dy)) {
				best_dy = d;
				snap_y_line = t;
				snapped_y = true;
			}
		}
	}
	if (snapped_y && std::fabs(best_dy) <= kSnapThresholdPx) {
		out.y = std::round(candidate.y + best_dy);
		gy.push_back(snap_y_line);
	}

	showGuides(gx, gy);
	return out;
}

LayerRect CanvasView::snapResize(const std::string &id, const LayerRect &candidate, LayerItem::Handle handle,
				 bool disable_snap)
{
	clearSnapGuides();
	if (disable_snap)
		return candidate;

	const double cw = static_cast<double>(comp_.canvas_width);
	const double ch = static_cast<double>(comp_.canvas_height);

	std::vector<double> targets_x = {0.0, cw * 0.5, cw};
	std::vector<double> targets_y = {0.0, ch * 0.5, ch};
	for (const auto &other : comp_.layers) {
		if (other.id == id || !effective_visible(comp_, other))
			continue;
		targets_x.push_back(other.rect.x);
		targets_x.push_back(other.rect.x + other.rect.width);
		targets_y.push_back(other.rect.y);
		targets_y.push_back(other.rect.y + other.rect.height);
	}

	LayerRect out = candidate;
	std::vector<double> gx, gy;

	auto snap_val = [&](double val, const std::vector<double> &targets, double &snapped_to) -> bool {
		double best = kSnapThresholdPx + 1.0;
		bool found = false;
		for (double t : targets) {
			if (std::fabs(t - val) < best) {
				best = std::fabs(t - val);
				snapped_to = t;
				found = true;
			}
		}
		return found && best <= kSnapThresholdPx;
	};

	double st = 0.0;
	if (handle == LayerItem::Left || handle == LayerItem::TopLeft || handle == LayerItem::BottomLeft) {
		if (snap_val(out.x, targets_x, st)) {
			const double right = out.x + out.width;
			if (right - st >= kMinLayerW) {
				out.x = st;
				out.width = right - st;
				gx.push_back(st);
			}
		}
	} else if (handle == LayerItem::Right || handle == LayerItem::TopRight || handle == LayerItem::BottomRight) {
		if (snap_val(out.x + out.width, targets_x, st) && st - out.x >= kMinLayerW) {
			out.width = st - out.x;
			gx.push_back(st);
		}
	}

	if (handle == LayerItem::Top || handle == LayerItem::TopLeft || handle == LayerItem::TopRight) {
		if (snap_val(out.y, targets_y, st)) {
			const double bottom = out.y + out.height;
			if (bottom - st >= kMinLayerH) {
				out.y = st;
				out.height = bottom - st;
				gy.push_back(st);
			}
		}
	} else if (handle == LayerItem::Bottom || handle == LayerItem::BottomLeft || handle == LayerItem::BottomRight) {
		if (snap_val(out.y + out.height, targets_y, st) && st - out.y >= kMinLayerH) {
			out.height = st - out.y;
			gy.push_back(st);
		}
	}

	showGuides(gx, gy);
	return out;
}

void CanvasView::showGuides(const std::vector<double> &xs, const std::vector<double> &ys)
{
	const qreal inv_scale = 1.0 / std::max<qreal>(0.05, transform().m11());
	QPen pen(QColor(0xF4, 0x3F, 0x5E, 220));
	pen.setWidthF(1.5 * inv_scale);
	pen.setStyle(Qt::DashLine);

	const qreal cw = static_cast<qreal>(comp_.canvas_width);
	const qreal ch = static_cast<qreal>(comp_.canvas_height);
	for (double x : xs) {
		auto *line = scene_->addLine(x, 0.0, x, ch, pen);
		line->setZValue(10000.0);
		guide_lines_.push_back(line);
	}
	for (double y : ys) {
		auto *line = scene_->addLine(0.0, y, cw, y, pen);
		line->setZValue(10000.0);
		guide_lines_.push_back(line);
	}
}

void CanvasView::clearSnapGuides()
{
	for (auto *line : guide_lines_) {
		scene_->removeItem(line);
		delete line;
	}
	guide_lines_.clear();
}

void CanvasView::notifySelect(const std::string &id)
{
	if (selected_id_ == id)
		return;
	selected_id_ = id;
	emit layerSelected(QString::fromStdString(id));
}

void CanvasView::notifyPreviewRect(const std::string &id, const LayerRect &rect)
{
	emit layerRectPreview(QString::fromStdString(id), rect.x, rect.y, rect.width, rect.height);
}

void CanvasView::notifyCommitRect(const std::string &id, const LayerRect &before, const LayerRect &after)
{
	emit layerRectCommitted(QString::fromStdString(id), before.x, before.y, before.width, before.height, after.x,
				after.y, after.width, after.height);
}

void CanvasView::notifyDoubleClick(const std::string &id, bool code)
{
	emit layerDoubleClicked(QString::fromStdString(id), code);
}

void CanvasView::resizeEvent(QResizeEvent *event)
{
	QGraphicsView::resizeEvent(event);
	fitCanvas();
}

void CanvasView::mousePressEvent(QMouseEvent *event)
{
	// A click ends a preview: the layers go back in place before they can be dragged
	if (anim_timer_.isActive())
		stopAnimation();
	if (event->button() == Qt::LeftButton) {
		QGraphicsItem *hit = itemAt(event->pos());
		if (!hit || hit == canvas_frame_) {
			if (!selected_id_.empty()) {
				selected_id_.clear();
				emit layerSelected(QString());
			}
		}
	}
	QGraphicsView::mousePressEvent(event);
}

void CanvasView::keyPressEvent(QKeyEvent *event)
{
	const double step = (event->modifiers() & Qt::ShiftModifier) ? 10.0 : 1.0;
	switch (event->key()) {
	case Qt::Key_Left:
		emit nudgeRequested(-step, 0.0);
		event->accept();
		return;
	case Qt::Key_Right:
		emit nudgeRequested(step, 0.0);
		event->accept();
		return;
	case Qt::Key_Up:
		emit nudgeRequested(0.0, -step);
		event->accept();
		return;
	case Qt::Key_Down:
		emit nudgeRequested(0.0, step);
		event->accept();
		return;
	case Qt::Key_Delete:
	case Qt::Key_Backspace:
		emit deleteRequested();
		event->accept();
		return;
	case Qt::Key_Escape:
		if (!selected_id_.empty()) {
			selected_id_.clear();
			emit layerSelected(QString());
		}
		event->accept();
		return;
	case Qt::Key_D:
		if (event->modifiers() & Qt::ControlModifier) {
			emit duplicateRequested();
			event->accept();
			return;
		}
		break;
	default:
		break;
	}
	QGraphicsView::keyPressEvent(event);
}

void CanvasView::drawBackground(QPainter *painter, const QRectF &rect)
{
	painter->fillRect(rect, QColor(0x11, 0x13, 0x18));

	const QRectF canvas(0.0, 0.0, static_cast<qreal>(comp_.canvas_width), static_cast<qreal>(comp_.canvas_height));
	const QRectF visible = canvas.intersected(rect);
	if (visible.isEmpty())
		return;

	// Subtle dark checkerboard representing transparent OBS canvas
	painter->fillRect(visible, QColor(0x1B, 0x1E, 0x26));
	const qreal tile = 48.0;
	const int x0 = static_cast<int>(std::floor(visible.left() / tile));
	const int x1 = static_cast<int>(std::ceil(visible.right() / tile));
	const int y0 = static_cast<int>(std::floor(visible.top() / tile));
	const int y1 = static_cast<int>(std::ceil(visible.bottom() / tile));
	const QColor alt(0x23, 0x27, 0x31);
	for (int y = y0; y < y1; ++y) {
		for (int x = x0; x < x1; ++x) {
			if (((x + y) & 1) == 0)
				continue;
			QRectF cell(x * tile, y * tile, tile, tile);
			painter->fillRect(cell.intersected(canvas), alt);
		}
	}

	if (comp_.background.a > 0)
		painter->fillRect(visible, to_qcolor(comp_.background));
}

} // namespace mdfx
