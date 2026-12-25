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

// "Markdown FX: animación": a transition for the Show / Hide of a scene item. OBS stops drawing a
// hidden item at once; while its hide transition runs, it draws the transition instead, and this one
// draws the source as it is and poses its exit animation at the transition's progress, so the exit
// always fits the transition's duration. As a show transition it starts the entrance. Between two
// scenes (scene transition) it is a plain crossfade.

#include "mdfx-source.hpp"

#include <graphics/graphics.h>
#include <obs-module.h>
#include <plugin-support.h>

namespace mdfx {
namespace {

struct AnimTransition {
	obs_source_t *source = nullptr;
	gs_effect_t *effect = nullptr;
	gs_eparam_t *tex_a = nullptr;
	gs_eparam_t *tex_b = nullptr;
	gs_eparam_t *fade_t = nullptr;
};

const char *transition_get_name(void *)
{
	return obs_module_text("Transition.Name");
}

void *transition_create(obs_data_t *, obs_source_t *source)
{
	auto *ctx = new AnimTransition();
	ctx->source = source;

	char *path = obs_module_file("effects/mdfx_anim.effect");
	if (path) {
		obs_enter_graphics();
		char *err = nullptr;
		ctx->effect = gs_effect_create_from_file(path, &err);
		if (!ctx->effect)
			obs_log(LOG_ERROR, "transition: failed to compile mdfx_anim.effect: %s",
				err ? err : "(unknown error)");
		bfree(err);
		obs_leave_graphics();
		bfree(path);
	}
	if (ctx->effect) {
		ctx->tex_a = gs_effect_get_param_by_name(ctx->effect, "tex_a");
		ctx->tex_b = gs_effect_get_param_by_name(ctx->effect, "tex_b");
		ctx->fade_t = gs_effect_get_param_by_name(ctx->effect, "fade_t");
	}
	return ctx;
}

void transition_destroy(void *data)
{
	auto *ctx = static_cast<AnimTransition *>(data);
	if (ctx->effect) {
		obs_enter_graphics();
		gs_effect_destroy(ctx->effect);
		obs_leave_graphics();
	}
	delete ctx;
}

// Show: nothing -> the item (B). Hide: the item (A) -> nothing.
void transition_start(void *data)
{
	auto *ctx = static_cast<AnimTransition *>(data);
	obs_source_t *a = obs_transition_get_source(ctx->source, OBS_TRANSITION_SOURCE_A);
	obs_source_t *b = obs_transition_get_source(ctx->source, OBS_TRANSITION_SOURCE_B);
	if (!a && b)
		anim_play_in(b);
	obs_source_release(a);
	obs_source_release(b);
}

void render_cb(void *data, gs_texture_t *a, gs_texture_t *b, float t, uint32_t cx, uint32_t cy)
{
	auto *ctx = static_cast<AnimTransition *>(data);
	// 10-bit and HDR canvases are linear light: the textures are read as such, like the Fade of OBS
	const bool linear = gs_get_color_space() != GS_CS_SRGB;
	const auto set_texture = linear ? gs_effect_set_texture_srgb : gs_effect_set_texture;
	const bool previous = gs_framebuffer_srgb_enabled();
	gs_enable_framebuffer_srgb(linear);
	if (a && b && ctx->effect) {
		set_texture(ctx->tex_a, a);
		set_texture(ctx->tex_b, b);
		gs_effect_set_float(ctx->fade_t, t);
		while (gs_effect_loop(ctx->effect, "Fade"))
			gs_draw_sprite(nullptr, 0, cx, cy);
	} else if (a || b) {
		// One side only (show / hide of an item): it is drawn as it is, its animation does the rest
		gs_texture_t *tex = a ? a : b;
		gs_effect_t *def = obs_get_base_effect(OBS_EFFECT_DEFAULT);
		set_texture(gs_effect_get_param_by_name(def, "image"), tex);
		while (gs_effect_loop(def, "Draw"))
			gs_draw_sprite(tex, 0, cx, cy);
	}
	gs_enable_framebuffer_srgb(previous);
}

// The color space of the scenes (or of the item): without it an HDR canvas got its picture as SDR all
// the time, because the program goes through the chosen scene transition even at rest
gs_color_space transition_color_space(void *data, size_t count, const gs_color_space *preferred)
{
	auto *ctx = static_cast<AnimTransition *>(data);
	const gs_color_space own = obs_transition_video_get_color_space(ctx->source);
	gs_color_space space = own;
	for (size_t i = 0; i < count; ++i) {
		space = preferred[i];
		if (space == own)
			break;
	}
	return space;
}

void transition_video_render(void *data, gs_effect_t *)
{
	auto *ctx = static_cast<AnimTransition *>(data);
	obs_source_t *a = obs_transition_get_source(ctx->source, OBS_TRANSITION_SOURCE_A);
	obs_source_t *b = obs_transition_get_source(ctx->source, OBS_TRANSITION_SOURCE_B);
	// Hiding: pose the exit before the transition draws the source
	if (a && !b)
		anim_drive_out(a, obs_transition_get_time(ctx->source));
	obs_source_release(a);
	obs_source_release(b);

	obs_transition_video_render(ctx->source, render_cb);
}

float mix_a(void *, float t)
{
	return 1.0f - t;
}

float mix_b(void *, float t)
{
	return t;
}

bool transition_audio_render(void *data, uint64_t *ts_out, obs_source_audio_mix *audio, uint32_t mixers,
			     size_t channels, size_t sample_rate)
{
	auto *ctx = static_cast<AnimTransition *>(data);
	return obs_transition_audio_render(ctx->source, ts_out, audio, mixers, channels, sample_rate, mix_a, mix_b);
}

} // namespace

void register_transition()
{
	obs_source_info info = {};
	info.id = "mdfx_anim_transition";
	info.type = OBS_SOURCE_TYPE_TRANSITION;
	info.get_name = transition_get_name;
	info.create = transition_create;
	info.destroy = transition_destroy;
	info.video_render = transition_video_render;
	info.video_get_color_space = transition_color_space;
	info.audio_render = transition_audio_render;
	info.transition_start = transition_start;
	obs_register_source(&info);
}

} // namespace mdfx
