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

#include <QWidget>

#include <vector>

namespace mdfx {

class CardButton;
struct TextTemplate;

// "Texto" tab: add buttons with a real type hierarchy, then a 2-column grid of template cards.
class TextPanel final : public QWidget {
	Q_OBJECT

public:
	explicit TextPanel(QWidget *parent = nullptr);

signals:
	void addTitle();
	void addSubtitle();
	void addText();
	void addTable();
	void templateChosen(const mdfx::TextTemplate *tpl);

protected:
	void showEvent(QShowEvent *event) override;

private:
	bool fonts_requested_ = false;
	std::vector<CardButton *> cards_;
};

} // namespace mdfx
