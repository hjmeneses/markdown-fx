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

#include "undo-commands.hpp"

#include <utility>

namespace mdfx {

CompositionCommand::CompositionCommand(const QString &text, Composition before, Composition after,
				       std::string selected_before, std::string selected_after, ApplyFn apply_fn,
				       int merge_id)
	: QUndoCommand(text),
	  before_(std::move(before)),
	  after_(std::move(after)),
	  selected_before_(std::move(selected_before)),
	  selected_after_(std::move(selected_after)),
	  apply_fn_(std::move(apply_fn)),
	  merge_id_(merge_id)
{
}

void CompositionCommand::undo()
{
	if (apply_fn_)
		apply_fn_(before_, selected_before_);
}

void CompositionCommand::redo()
{
	if (apply_fn_)
		apply_fn_(after_, selected_after_);
}

bool CompositionCommand::mergeWith(const QUndoCommand *other)
{
	if (merge_id_ == UndoNoMerge || other->id() != merge_id_)
		return false;
	const auto *o = static_cast<const CompositionCommand *>(other);
	if (o->selected_after_ != selected_after_)
		return false;
	after_ = o->after_;
	selected_after_ = o->selected_after_;
	return true;
}

} // namespace mdfx
