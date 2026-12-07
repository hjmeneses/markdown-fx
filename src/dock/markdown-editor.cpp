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
#include <QRegularExpression>
#include <QTextBlock>
#include <QTextDocument>
#include <QVBoxLayout>

#include <algorithm>
#include <map>
#include <utility>
#include <vector>

namespace mdfx {
namespace {

QString T(const char *key)
{
	return QString::fromUtf8(obs_module_text(key));
}

const QRegularExpression &heading_re()
{
	static const QRegularExpression re(QStringLiteral("^ {0,3}#{1,6}[ \\t]"));
	return re;
}

// "# Title {fx=wavy speed=0.4}" -> text "# Title", tag "{fx=wavy speed=0.4}"
const QRegularExpression &tag_re()
{
	static const QRegularExpression re(QStringLiteral("[ \\t]+(\\{fx=[^{}\\n]*\\})[ \\t]*$"));
	return re;
}

bool is_fence(const QString &line)
{
	const QString t = line.trimmed();
	return t.startsWith(QStringLiteral("```")) || t.startsWith(QStringLiteral("~~~"));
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
	edit_->setTabChangesFocus(false);
	col->addWidget(edit_, 1);

	hint_ = new QLabel(this);
	hint_->setObjectName("mdfxHint");
	hint_->setWordWrap(true);
	col->addWidget(hint_);
	applyMode();

	connect(edit_, &QPlainTextEdit::textChanged, this, [this] {
		if (!syncing_ && !layer_id_.isEmpty())
			emit markdownEdited(layer_id_, composedMarkdown());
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
	if (composedMarkdown() != markdown) {
		const int cursor = edit_->textCursor().position();
		loadText(markdown);
		if (same_layer) {
			QTextCursor c = edit_->textCursor();
			c.setPosition(std::min(cursor, static_cast<int>(markdown.size())));
			edit_->setTextCursor(c);
		}
	}
	setEnabled(!layer_id.isEmpty());
	syncing_ = false;
}

void MarkdownEditor::openFor(const QString &layer_id, const QString &name, const QString &markdown, bool text_only)
{
	if (text_only != text_only_) {
		// Switching mode reloads the text with or without the tags
		text_only_ = text_only;
		applyMode();
		syncing_ = true;
		loadText(markdown);
		syncing_ = false;
	}
	setLayer(layer_id, name, markdown);
	show();
	raise();
	activateWindow();
	edit_->setFocus();
}

void MarkdownEditor::applyMode()
{
	setWindowTitle(T(text_only_ ? "Dock.EditText" : "Dock.EditMarkdown"));
	hint_->setText(T(text_only_ ? "Dock.TextHint" : "Dock.MarkdownHint"));
	edit_->setPlaceholderText(text_only_ ? QStringLiteral("# Título")
					     : QStringLiteral("# Título {fx=wavy+rainbow}"));
}

void MarkdownEditor::loadText(const QString &markdown)
{
	tags_.clear();
	if (!text_only_) {
		edit_->setPlainText(markdown);
		return;
	}
	// Each heading's tag comes off its line; an anchor at the line's start remembers where it goes
	const QStringList lines = markdown.split(QLatin1Char('\n'));
	QStringList shown;
	std::vector<QString> tags(static_cast<size_t>(lines.size()));
	bool in_fence = false;
	for (int i = 0; i < lines.size(); ++i) {
		QString line = lines[i];
		if (is_fence(line))
			in_fence = !in_fence;
		if (!in_fence && heading_re().match(line).hasMatch()) {
			const QRegularExpressionMatch m = tag_re().match(line);
			if (m.hasMatch()) {
				tags[static_cast<size_t>(i)] = m.captured(1);
				line.truncate(m.capturedStart(0));
			}
		}
		shown << line;
	}
	edit_->setPlainText(shown.join(QLatin1Char('\n')));
	QTextBlock block = edit_->document()->begin();
	for (size_t i = 0; i < tags.size() && block.isValid(); ++i, block = block.next()) {
		if (tags[i].isEmpty())
			continue;
		QTextCursor anchor(edit_->document());
		anchor.setPosition(block.position());
		tags_.emplace_back(anchor, tags[i]);
	}
}

QString MarkdownEditor::composedMarkdown() const
{
	if (!text_only_)
		return edit_->toPlainText();

	// Each tag goes to the heading line its anchor is on now. Two anchors can meet on one line when a
	// heading is deleted: the one at the very start of the line (that line's own) wins, else the later
	// one. A tag whose line is no longer a heading is left out.
	struct Pick {
		int score = -1;
		QString tag;
	};
	std::map<int, Pick> picks; // block number -> tag
	QTextDocument *doc = edit_->document();
	for (const auto &[anchor, tag] : tags_) {
		const QTextBlock b = doc->findBlock(anchor.position());
		if (!b.isValid())
			continue;
		const int score = anchor.position() == b.position() ? 1 : 0;
		Pick &p = picks[b.blockNumber()];
		if (score >= p.score)
			p = {score, tag};
	}

	QStringList lines;
	for (QTextBlock block = doc->begin(); block.isValid(); block = block.next()) {
		QString line = block.text();
		auto it = picks.find(block.blockNumber());
		if (it != picks.end() && heading_re().match(line).hasMatch())
			line += QLatin1Char(' ') + it->second.tag;
		lines << line;
	}
	return lines.join(QLatin1Char('\n'));
}
} // namespace mdfx
