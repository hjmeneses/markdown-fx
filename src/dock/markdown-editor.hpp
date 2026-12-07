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

#include <QDialog>
#include <QString>
#include <QTextCursor>

#include <utility>
#include <vector>

class QLabel;
class QLineEdit;
class QPlainTextEdit;

namespace mdfx {

// Markdown editor kept out of the main view. Text mode (double click): the headings' {fx=...} code is
// hidden; each tag is anchored at the start of its heading (a QTextCursor, which the document moves as
// text is added or removed before it), so it follows the heading through Enter, Backspace or lines added
// above, and goes back on the line when the text is emitted. Code mode (the </>
// button, Ctrl + double click): the raw Markdown. Edits apply live; the dock merges consecutive
// keystrokes into one undo step.
class MarkdownEditor final : public QDialog {
	Q_OBJECT

public:
	explicit MarkdownEditor(QWidget *parent);

	// Loads a layer without emitting edits. Keeps the cursor when only the text changed from outside.
	void setLayer(const QString &layer_id, const QString &name, const QString &markdown);
	QString layerId() const { return layer_id_; }

	void openFor(const QString &layer_id, const QString &name, const QString &markdown, bool text_only);

signals:
	void markdownEdited(const QString &layer_id, const QString &markdown);
	void nameEdited(const QString &layer_id, const QString &name);

private:
	// The layer's Markdown as the editor holds it: the text, with the hidden tags put back in text mode
	QString composedMarkdown() const;
	void loadText(const QString &markdown);
	void applyMode();

	bool syncing_ = false;
	bool text_only_ = true;
	// Text mode: the hidden tags and where their headings start
	std::vector<std::pair<QTextCursor, QString>> tags_;
	QLabel *hint_ = nullptr;
	QString layer_id_;
	QLineEdit *name_ = nullptr;
	QPlainTextEdit *edit_ = nullptr;
};

} // namespace mdfx
