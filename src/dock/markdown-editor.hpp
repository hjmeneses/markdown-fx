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

class QLabel;
class QLineEdit;
class QPlainTextEdit;

namespace mdfx {

// Raw Markdown editor kept out of the main view: opens on double click or with the </> button.
// Edits apply live; the dock merges consecutive keystrokes into one undo step.
class MarkdownEditor final : public QDialog {
	Q_OBJECT

public:
	explicit MarkdownEditor(QWidget *parent);

	// Loads a layer without emitting edits. Keeps the cursor when only the text changed from outside.
	void setLayer(const QString &layer_id, const QString &name, const QString &markdown);
	QString layerId() const { return layer_id_; }

	void openFor(const QString &layer_id, const QString &name, const QString &markdown);

signals:
	void markdownEdited(const QString &layer_id, const QString &markdown);
	void nameEdited(const QString &layer_id, const QString &name);

private:
	bool syncing_ = false;
	QString layer_id_;
	QLineEdit *name_ = nullptr;
	QPlainTextEdit *edit_ = nullptr;
};

} // namespace mdfx
