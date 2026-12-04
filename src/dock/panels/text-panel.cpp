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

#include "text-panel.hpp"

#include "dock/widgets/card-button.hpp"
#include "dock/widgets/fx-preview.hpp"
#include "fonts/font-manager.hpp"
#include "model/templates.hpp"

#include <obs-module.h>

#include <QGridLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

namespace mdfx {
namespace {

QString T(const char *key)
{
	return QString::fromUtf8(obs_module_text(key));
}

QColor qcolor(const RgbaColor &c)
{
	return QColor(c.r, c.g, c.b, c.a);
}

// Wide "add" button whose label uses the size and weight of what it inserts.
// The size lives in dock.qss (#mdfxAddBtn[level="1|2|3"]): a stylesheet font would override setFont().
QPushButton *add_button(const QString &text, int level, QWidget *parent)
{
	auto *b = new QPushButton(text, parent);
	b->setObjectName("mdfxAddBtn");
	b->setProperty("level", level);
	b->setCursor(Qt::PointingHandCursor);
	b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	return b;
}

void paint_template(QPainter &p, const QRectF &area, const TemplatePreview &pv)
{
	const Qt::Alignment align = pv.align == "left" ? Qt::AlignLeft : Qt::AlignHCenter;
	const QRectF inner = area.adjusted(6, 4, -6, -4);

	StyledText title;
	title.text = QString::fromStdString(pv.title);
	title.font = font_for_family(QString::fromStdString(pv.title_family), pv.title_weight, pv.title_italic);
	title.fill = qcolor(pv.title_color);
	title.color = pv.color;
	title.wavy = pv.wavy;
	title.glow = pv.glow;
	title.align = align;

	if (pv.subtitle.empty()) {
		paint_styled_text(p, inner.adjusted(0, inner.height() * 0.18, 0, -inner.height() * 0.18), title);
		return;
	}

	const QRectF title_area(inner.left(), inner.top() + inner.height() * 0.12, inner.width(),
				inner.height() * 0.46);
	paint_styled_text(p, title_area, title);

	StyledText sub;
	sub.text = QString::fromStdString(pv.subtitle);
	sub.font = font_for_family(QString::fromStdString(pv.subtitle_family), 400, false);
	sub.fill = QColor(230, 232, 240, 210);
	sub.align = align;
	const QRectF sub_area(inner.left(), inner.top() + inner.height() * 0.64, inner.width(), inner.height() * 0.18);
	paint_styled_text(p, sub_area, sub);
}

} // namespace

TextPanel::TextPanel(QWidget *parent) : QWidget(parent)
{
	auto *outer = new QVBoxLayout(this);
	outer->setContentsMargins(0, 0, 0, 0);

	auto *scroll = new QScrollArea(this);
	scroll->setWidgetResizable(true);
	scroll->setFrameShape(QFrame::NoFrame);
	scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	outer->addWidget(scroll);

	auto *body = new QWidget(scroll);
	auto *col = new QVBoxLayout(body);
	col->setContentsMargins(10, 10, 10, 12);
	col->setSpacing(8);

	auto *btnTitle = add_button(T("Dock.AddTitleBig"), 1, body);
	auto *btnSubtitle = add_button(T("Dock.AddSubtitle"), 2, body);
	auto *btnText = add_button(T("Dock.AddBodyText"), 3, body);
	auto *btnTable = add_button(T("Dock.AddTableSmall"), 3, body);
	col->addWidget(btnTitle);
	col->addWidget(btnSubtitle);
	auto *smallRow = new QHBoxLayout();
	smallRow->setSpacing(8);
	smallRow->addWidget(btnText);
	smallRow->addWidget(btnTable);
	col->addLayout(smallRow);

	auto *hdr = new QLabel(T("Dock.Templates").toUpper(), body);
	hdr->setObjectName("mdfxSectionLabel");
	col->addSpacing(6);
	col->addWidget(hdr);

	auto *grid = new QGridLayout();
	grid->setSpacing(8);
	int i = 0;
	for (const auto &tpl : text_templates()) {
		const TextTemplate *ptr = &tpl;
		auto *card = new CardButton(
			T(tpl.name_key.c_str()),
			[ptr](QPainter &p, const QRectF &area, bool) { paint_template(p, area, ptr->preview); }, body);
		card->setAspect(0.62);
		card->setTint(qcolor(tpl.preview.tint));
		card->setToolTip(T(tpl.name_key.c_str()));
		connect(card, &CardButton::clicked, this, [this, ptr] { emit templateChosen(ptr); });
		grid->addWidget(card, i / 2, i % 2);
		cards_.push_back(card);
		++i;
	}
	col->addLayout(grid);
	col->addStretch(1);
	scroll->setWidget(body);

	connect(btnTitle, &QPushButton::clicked, this, &TextPanel::addTitle);
	connect(btnSubtitle, &QPushButton::clicked, this, &TextPanel::addSubtitle);
	connect(btnText, &QPushButton::clicked, this, &TextPanel::addText);
	connect(btnTable, &QPushButton::clicked, this, &TextPanel::addTable);

	if (auto *fm = FontManager::instance()) {
		connect(fm, &FontManager::fontStateChanged, this, [this] {
			for (auto *c : cards_)
				c->update();
		});
	}
}

void TextPanel::showEvent(QShowEvent *event)
{
	QWidget::showEvent(event);
	// The template previews use their real Google Fonts: fetch them the first time the gallery is shown.
	if (fonts_requested_)
		return;
	fonts_requested_ = true;
	if (auto *fm = FontManager::instance()) {
		for (const auto &tpl : text_templates())
			for (const auto &f : tpl.fonts)
				fm->ensureFont(QString::fromStdString(f), false);
	}
}

} // namespace mdfx
