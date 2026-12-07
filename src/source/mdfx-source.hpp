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

#include <obs.h>

namespace mdfx {

void register_source();
// The "Markdown FX: animación" transition (mdfx-transition.cpp), for the show / hide of scene items
void register_transition();

// Entrance / exit animations, called by that transition. Both return false (and do nothing) when the
// source is not a Markdown FX source.
// Starts the entrance animation of every layer (as when the source goes live)
bool anim_play_in(obs_source_t *source);
// Poses the exit at t (0..1) of the hide transition: the exit of every layer is fitted into it
bool anim_drive_out(obs_source_t *source, float t);
// Starts the exit of every layer (as its hotkey); when it ends the source hides in the scenes on screen
bool anim_play_out(obs_source_t *source);
// Ends any animation: every layer back in place
bool anim_reset(obs_source_t *source);
// Every layer of the composition is rasterized (its result waits for the next render): a source just
// created can play an animation from its first frame. False while it is still rasterizing.
bool anim_ready(obs_source_t *source);

enum class AnimStatus { Rest, Entering, Leaving, Gone };
// Where the source's animation is: its phase and how far into it (0..1). False if not a Markdown FX source.
bool anim_status(obs_source_t *source, AnimStatus &status, float &progress);

} // namespace mdfx
