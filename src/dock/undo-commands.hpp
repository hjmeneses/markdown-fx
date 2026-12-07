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

#include <QUndoCommand>
#include <QString>

#include <functional>

namespace mdfx {

// Merge IDs so continuous edits (sliders, typing, arrow nudges) collapse into one Undo step.
enum UndoMergeId : int {
	UndoNoMerge = -1,
	UndoMergeMarkdown = 1001,
	UndoMergeStyle = 1002,
	UndoMergeGeometry = 1003,
	UndoMergeFx = 1004,
	UndoMergeOpacity = 1005,
	UndoMergeAnim = 1006,
};

class CompositionCommand final : public QUndoCommand {
public:
	using ApplyFn = std::function<void(const Composition &, const std::string &selected_id)>;

	CompositionCommand(const QString &text, Composition before, Composition after, std::string selected_before,
			   std::string selected_after, ApplyFn apply_fn, int merge_id = UndoNoMerge);

	void undo() override;
	void redo() override;
	int id() const override { return merge_id_; }
	bool mergeWith(const QUndoCommand *other) override;

private:
	Composition before_;
	Composition after_;
	std::string selected_before_;
	std::string selected_after_;
	ApplyFn apply_fn_;
	int merge_id_ = UndoNoMerge;
};

} // namespace mdfx
