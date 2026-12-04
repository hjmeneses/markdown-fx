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

#include "markdown-editor.hpp"

#include <obs-module.h>

#include <QFontDatabase>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QVBoxLayout>

#include <algorithm>

namespace mdfx {
namespace {

QString T(const char *key)
{
	return QString::fromUtf8(obs_module_text(key));
}

} // namespace

MarkdownEditor::MarkdownEditor(QWidget *parent) : QDialog(parent, Qt::Tool)
{
	setObjectName("mdfxMarkdownEditor");
	setWindowTitle(T("Dock.EditMarkdown"));
	resize(520, 360);

	auto *col = new QVBoxLayout(this);
	col->setContentsMargins(10, 10, 10, 10);
	col->setSpacing(6);

	name_ = new QLineEdit(this);
	name_->setPlaceholderText(T("Dock.LayerName"));
	col->addWidget(name_);

	edit_ = new QPlainTextEdit(this);
	QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
	mono.setPointSizeF(mono.pointSizeF() + 1.0);
	edit_->setFont(mono);
	edit_->setPlaceholderText("# Título {fx=wavy+rainbow}");
	edit_->setTabChangesFocus(false);
	col->addWidget(edit_, 1);

	auto *hint = new QLabel(T("Dock.MarkdownHint"), this);
	hint->setObjectName("mdfxHint");
	hint->setWordWrap(true);
	col->addWidget(hint);

	connect(edit_, &QPlainTextEdit::textChanged, this, [this] {
		if (!syncing_ && !layer_id_.isEmpty())
			emit markdownEdited(layer_id_, edit_->toPlainText());
	});
	connect(name_, &QLineEdit::textEdited, this, [this](const QString &t) {
		if (!syncing_ && !layer_id_.isEmpty())
			emit nameEdited(layer_id_, t);
	});
}

void MarkdownEditor::setLayer(const QString &layer_id, const QString &name, const QString &markdown)
{
	syncing_ = true;
	const bool same_layer = (layer_id == layer_id_);
	layer_id_ = layer_id;
	if (name_->text() != name)
		name_->setText(name);
	if (edit_->toPlainText() != markdown) {
		const int cursor = edit_->textCursor().position();
		edit_->setPlainText(markdown);
		if (same_layer) {
			QTextCursor c = edit_->textCursor();
			c.setPosition(std::min(cursor, static_cast<int>(markdown.size())));
			edit_->setTextCursor(c);
		}
	}
	setEnabled(!layer_id.isEmpty());
	syncing_ = false;
}

void MarkdownEditor::openFor(const QString &layer_id, const QString &name, const QString &markdown)
{
	setLayer(layer_id, name, markdown);
	show();
	raise();
	activateWindow();
	edit_->setFocus();
}

} // namespace mdfx
