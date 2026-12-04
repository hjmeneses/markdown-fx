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

#include "font-picker.hpp"

#include "fonts/font-catalog.hpp"
#include "fonts/font-manager.hpp"
#include "fonts/font-registry.hpp"

#include <obs-module.h>

#include <QButtonGroup>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QVBoxLayout>

#include <algorithm>

namespace mdfx {
namespace {

constexpr int kRoleFamily = Qt::UserRole;
constexpr int kRoleGoogle = Qt::UserRole + 1;

QString T(const char *key)
{
	return QString::fromUtf8(obs_module_text(key));
}

// Name Qt registered the family under (it can differ from the catalog name, see font-registry.hpp).
QString qt_family(const QString &family)
{
	return QString::fromStdString(fonts::family_alias(family.toStdString()));
}

bool family_available(const QString &family)
{
	return QFontDatabase::hasFamily(qt_family(family));
}

// Small status glyphs drawn in code: cloud (not downloaded), dots (downloading), check (ready), cross (failed).
QIcon status_icon(FontManager::State s)
{
	QPixmap pm(16, 16);
	pm.fill(Qt::transparent);
	QPainter p(&pm);
	p.setRenderHint(QPainter::Antialiasing);
	QPen pen(QColor(170, 176, 190), 1.4);
	p.setPen(pen);
	switch (s) {
	case FontManager::State::NotCached: {
		QPainterPath cloud;
		cloud.addEllipse(QRectF(2.5, 6.5, 6, 6));
		cloud.addEllipse(QRectF(5.5, 3.5, 7, 7));
		cloud.addRoundedRect(QRectF(2.5, 9, 11, 3.5), 1.5, 1.5);
		p.drawPath(cloud.simplified());
		break;
	}
	case FontManager::State::Downloading:
		p.setPen(Qt::NoPen);
		p.setBrush(QColor(124, 92, 255));
		for (int i = 0; i < 3; ++i)
			p.drawEllipse(QPointF(3.5 + i * 4.5, 8), 1.6, 1.6);
		break;
	case FontManager::State::Ready:
		pen.setColor(QColor(80, 200, 140));
		pen.setWidthF(1.8);
		p.setPen(pen);
		p.drawPolyline(QPolygonF({QPointF(3.5, 8.5), QPointF(6.5, 11.5), QPointF(12.5, 4.5)}));
		break;
	case FontManager::State::Failed:
		pen.setColor(QColor(230, 90, 90));
		p.setPen(pen);
		p.drawLine(QPointF(4, 4), QPointF(12, 12));
		p.drawLine(QPointF(12, 4), QPointF(4, 12));
		break;
	}
	return QIcon(pm);
}

} // namespace

/* ---------------------------------------------------------------- FontPicker */

FontPicker::FontPicker(QWidget *parent) : QToolButton(parent)
{
	setObjectName("mdfxFontPicker");
	setCursor(Qt::PointingHandCursor);
	setToolButtonStyle(Qt::ToolButtonTextOnly);
	setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	setMinimumWidth(110);
	connect(this, &QToolButton::clicked, this, &FontPicker::openPopup);

	if (auto *fm = FontManager::instance()) {
		connect(fm, &FontManager::fontStateChanged, this, [this](const QString &f) {
			if (f.compare(family_, Qt::CaseInsensitive) == 0)
				refreshFace();
		});
	}
}

void FontPicker::setFamily(const QString &family)
{
	family_ = family;
	refreshFace();
}

void FontPicker::refreshFace()
{
	QString label = family_.isEmpty() ? QStringLiteral("Segoe UI") : family_;
	QFont f = QWidget::font();
	if (family_available(label))
		f.setFamilies({qt_family(label)});
	setFont(f);

	auto *fm = FontManager::instance();
	if (fm && fm->isCatalogFamily(label) && fm->state(label) == FontManager::State::Downloading)
		label += QStringLiteral("  …");
	setText(label + QStringLiteral("  ▾"));
	setToolTip(family_);
}

void FontPicker::openPopup()
{
	if (popup_) {
		popup_->close();
		return;
	}
	popup_ = new FontPickerPopup(family_, this);
	connect(popup_, &FontPickerPopup::familyChosen, this, [this](const QString &f) {
		setFamily(f);
		if (auto *fm = FontManager::instance())
			fm->ensureFont(f, true);
		emit familyChosen(f);
	});

	const QSize size(380, 420);
	QPoint pos = mapToGlobal(QPoint(0, height() + 2));
	if (const QScreen *screen = this->screen()) {
		const QRect avail = screen->availableGeometry();
		if (pos.y() + size.height() > avail.bottom())
			pos.setY(mapToGlobal(QPoint(0, 0)).y() - size.height() - 2);
		pos.setX(std::clamp(pos.x(), avail.left(), avail.right() - size.width()));
	}
	popup_->resize(size);
	popup_->move(pos);
	popup_->show();
}

/* ----------------------------------------------------------- FontPickerPopup */

FontPickerPopup::FontPickerPopup(const QString &current, QWidget *parent) : QFrame(parent, Qt::Popup), current_(current)
{
	setObjectName("mdfxFontPopup");
	setAttribute(Qt::WA_DeleteOnClose);
	setFrameShape(QFrame::StyledPanel);

	auto *root = new QVBoxLayout(this);
	root->setContentsMargins(8, 8, 8, 8);
	root->setSpacing(6);

	search_ = new QLineEdit(this);
	search_->setPlaceholderText(T("Font.Search"));
	search_->setClearButtonEnabled(true);
	root->addWidget(search_);

	auto *chipRow = new QHBoxLayout();
	chipRow->setSpacing(4);
	chips_ = new QButtonGroup(this);
	chips_->setExclusive(true);
	auto addChip = [&](const QString &text, int id) {
		auto *b = new QToolButton(this);
		b->setObjectName("mdfxChip");
		b->setText(text);
		b->setCheckable(true);
		b->setCursor(Qt::PointingHandCursor);
		chips_->addButton(b, id);
		chipRow->addWidget(b);
	};
	addChip(T("Font.Category.All"), All);
	for (int c = static_cast<int>(fonts::FontCategory::Display); c <= static_cast<int>(fonts::FontCategory::Mono);
	     ++c)
		addChip(T(fonts::category_locale_key(static_cast<fonts::FontCategory>(c))), c);
	addChip(T("Font.Category.System"), System);
	chipRow->addStretch(1);
	chips_->button(All)->setChecked(true);

	auto *chipHost = new QWidget(this);
	chipHost->setLayout(chipRow);
	chipRow->setContentsMargins(0, 0, 0, 0);
	root->addWidget(chipHost);

	list_ = new QListWidget(this);
	list_->setObjectName("mdfxFontList");
	list_->setUniformItemSizes(false);
	list_->setIconSize(QSize(16, 16));
	list_->setLayoutDirection(Qt::LeftToRight);
	root->addWidget(list_, 1);

	connect(search_, &QLineEdit::textChanged, this, &FontPickerPopup::rebuildList);
	connect(chips_, &QButtonGroup::idClicked, this, &FontPickerPopup::rebuildList);
	connect(list_, &QListWidget::itemClicked, this, &FontPickerPopup::choose);
	connect(list_, &QListWidget::itemActivated, this, &FontPickerPopup::choose);

	if (auto *fm = FontManager::instance())
		connect(fm, &FontManager::fontStateChanged, this, &FontPickerPopup::refreshItem);

	rebuildList();
	search_->setFocus();
}

void FontPickerPopup::addHeader(const QString &text)
{
	auto *item = new QListWidgetItem(text.toUpper(), list_);
	item->setFlags(Qt::NoItemFlags);
	QFont f = list_->font();
	f.setPointSizeF(std::max(6.0, f.pointSizeF() - 1.5));
	f.setBold(true);
	f.setLetterSpacing(QFont::AbsoluteSpacing, 1.0);
	item->setFont(f);
	item->setForeground(QColor(140, 146, 160));
}

void FontPickerPopup::decorateItem(QListWidgetItem *item) const
{
	const QString family = item->data(kRoleFamily).toString();
	const bool google = item->data(kRoleGoogle).toBool();

	QFont f = list_->font();
	f.setPointSizeF(f.pointSizeF() + 3.0);
	if (family_available(family))
		f.setFamilies({qt_family(family)});
	item->setFont(f);

	if (google) {
		auto *fm = FontManager::instance();
		const auto st = fm ? fm->state(family) : FontManager::State::NotCached;
		item->setIcon(status_icon(st));
		item->setToolTip(st == FontManager::State::Ready         ? T("Font.State.Ready")
				 : st == FontManager::State::Downloading ? T("Font.State.Downloading")
				 : st == FontManager::State::Failed      ? T("Font.State.Failed")
									 : T("Font.State.NotCached"));
	}
}

void FontPickerPopup::rebuildList()
{
	list_->clear();
	const QString needle = search_->text().trimmed();
	const int filter = chips_->checkedId();
	QListWidgetItem *current_item = nullptr;

	auto matches = [&](const QString &family) {
		return needle.isEmpty() || family.contains(needle, Qt::CaseInsensitive);
	};
	auto addFamily = [&](const QString &family, bool google) {
		auto *item = new QListWidgetItem(family, list_);
		item->setData(kRoleFamily, family);
		item->setData(kRoleGoogle, google);
		decorateItem(item);
		if (family.compare(current_, Qt::CaseInsensitive) == 0)
			current_item = item;
	};

	// Google Fonts first, grouped by category
	if (filter != System) {
		for (int c = static_cast<int>(fonts::FontCategory::Display);
		     c <= static_cast<int>(fonts::FontCategory::Mono); ++c) {
			if (filter != All && filter != c)
				continue;
			bool header = false;
			for (const auto &f : fonts::google_font_catalog()) {
				if (static_cast<int>(f.category) != c)
					continue;
				const QString family = QString::fromUtf8(f.family);
				if (!matches(family))
					continue;
				if (!header) {
					addHeader(T(fonts::category_locale_key(f.category)));
					header = true;
				}
				addFamily(family, true);
			}
		}
	}

	// System fonts: only with the "System" chip, or while searching
	if (filter == System || (filter == All && !needle.isEmpty())) {
		bool header = false;
		for (const QString &family : QFontDatabase::families()) {
			if (family.startsWith('@') || QFontDatabase::isPrivateFamily(family) || !matches(family))
				continue;
			if (fonts::find_catalog_font(family.toStdString()))
				continue; // already listed above (downloaded Google Fonts are app fonts too)
			if (!header) {
				addHeader(T("Font.Category.System"));
				header = true;
			}
			addFamily(family, false);
		}
	}

	if (current_item) {
		list_->setCurrentItem(current_item);
		list_->scrollToItem(current_item, QAbstractItemView::PositionAtCenter);
	}
}

void FontPickerPopup::refreshItem(const QString &family)
{
	for (int i = 0; i < list_->count(); ++i) {
		QListWidgetItem *item = list_->item(i);
		if (item->data(kRoleFamily).toString().compare(family, Qt::CaseInsensitive) == 0)
			decorateItem(item);
	}
}

void FontPickerPopup::choose(QListWidgetItem *item)
{
	if (!item || !(item->flags() & Qt::ItemIsEnabled))
		return;
	const QString family = item->data(kRoleFamily).toString();
	if (family.isEmpty())
		return;
	emit familyChosen(family);
	close();
}

} // namespace mdfx
