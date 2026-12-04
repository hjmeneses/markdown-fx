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

#include <QFrame>
#include <QPointer>
#include <QToolButton>

class QButtonGroup;
class QLineEdit;
class QListWidget;
class QListWidgetItem;

namespace mdfx {

class FontPickerPopup;

// Canva-style font selector: Google Fonts catalog first (downloaded on demand), system fonts as a filter.
// Shows the current family in its own typeface.
class FontPicker final : public QToolButton {
	Q_OBJECT

public:
	explicit FontPicker(QWidget *parent = nullptr);

	QString family() const { return family_; }
	void setFamily(const QString &family); // no signal

signals:
	void familyChosen(const QString &family);

private:
	void openPopup();
	void refreshFace();

	QString family_;
	QPointer<FontPickerPopup> popup_;
};

class FontPickerPopup final : public QFrame {
	Q_OBJECT

public:
	FontPickerPopup(const QString &current, QWidget *parent);

signals:
	void familyChosen(const QString &family);

private:
	enum Filter {
		All = 99, // not -1: QButtonGroup::addButton(b, -1) auto-assigns an id
		System = 100,
	};

	void rebuildList();
	void refreshItem(const QString &family);
	void decorateItem(QListWidgetItem *item) const;
	void addHeader(const QString &text);
	void choose(QListWidgetItem *item);

	QString current_;
	QLineEdit *search_ = nullptr;
	QButtonGroup *chips_ = nullptr;
	QListWidget *list_ = nullptr;
};

} // namespace mdfx
