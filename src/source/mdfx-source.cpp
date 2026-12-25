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

#include "mdfx-source.hpp"
#include "canvas-color.h"

#include "fonts/font-catalog.hpp"
#include "fonts/font-registry.hpp"
#include "model/composition.hpp"
#include "model/fx-config.hpp"
#include "model/layer-anim.hpp"
#include "render/layer-style.hpp"
#include "render/render-worker.hpp"

#include <graphics/graphics.h>
#include <graphics/matrix4.h>
#include <graphics/vec2.h>
#include <graphics/vec4.h>
#include <obs-module.h>
#include <obs.hpp>
#include <plugin-support.h>
#include <util/platform.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace mdfx {
namespace {

constexpr uint32_t kDefaultWidth = 1920;
constexpr uint32_t kDefaultHeight = 1080;

RgbaColor rgba_from_obs_color(uint32_t c)
{
	RgbaColor out;
	out.r = static_cast<uint8_t>(c & 0xFFu);
	out.g = static_cast<uint8_t>((c >> 8) & 0xFFu);
	out.b = static_cast<uint8_t>((c >> 16) & 0xFFu);
	out.a = static_cast<uint8_t>((c >> 24) & 0xFFu);
	return out;
}

struct FxEffectParams {
	gs_eparam_t *image = nullptr;
	gs_eparam_t *glow_blur = nullptr;
	gs_eparam_t *tex_size = nullptr;
	gs_eparam_t *content_bounds = nullptr;
	gs_eparam_t *ink_bounds = nullptr;
	gs_eparam_t *ink_color = nullptr;
	gs_eparam_t *time_cycles = nullptr;
	gs_eparam_t *geometry_mode = nullptr;
	gs_eparam_t *color_mode = nullptr;
	gs_eparam_t *enable_hollow = nullptr;
	gs_eparam_t *enable_pulse = nullptr;
	gs_eparam_t *amplitude = nullptr;
	gs_eparam_t *frequency = nullptr;
	gs_eparam_t *phase = nullptr;
	gs_eparam_t *glitch_amount = nullptr;
	gs_eparam_t *stroke_px = nullptr;
	gs_eparam_t *echo_px = nullptr;
	gs_eparam_t *light_mode = nullptr;
	gs_eparam_t *glow_amount = nullptr;
	gs_eparam_t *shadow_amount = nullptr;
	gs_eparam_t *backdrop_mode = nullptr;
	gs_eparam_t *bg_color = nullptr;
	gs_eparam_t *layer_opacity = nullptr;
	gs_eparam_t *scene_bg = nullptr;
	gs_eparam_t *local_to_scene = nullptr;
	gs_eparam_t *scene_size = nullptr;
	gs_eparam_t *heading_origin = nullptr;
	gs_eparam_t *px_scale = nullptr;
	gs_eparam_t *glass_live = nullptr;
	gs_eparam_t *glass_blur = nullptr;
	gs_eparam_t *glass_refraction = nullptr;
	gs_eparam_t *flare_tex = nullptr;
	gs_eparam_t *flare_amount = nullptr;
	gs_eparam_t *flare_texel = nullptr;
	gs_eparam_t *flare_step = nullptr;
	gs_eparam_t *flare_len = nullptr;
	gs_eparam_t *grad_c[4] = {};
	gs_eparam_t *grad_count = nullptr;
	gs_eparam_t *grad_angle = nullptr;
	gs_eparam_t *grad_offset = nullptr;
	gs_eparam_t *grad_flow = nullptr;
};

// What the glass of this frame refracts (see MdfxSource::scene_rt)
struct GlassFrame {
	bool live = false;          // bg holds the scene under the source
	gs_texture_t *bg = nullptr; // nullptr when !live
	matrix4 xform = {};         // source px -> scene px
	float scene_w = 1.0f, scene_h = 1.0f;
	float px_scale = 1.0f; // source px per scene px
};

struct GpuHeading {
	int fx_id = 0;
	int draw_x = 0;
	int draw_y = 0;
	int content_x = 0;
	int content_y = 0;
	int content_w = 0;
	int content_h = 0;
	int ink_x = 0;
	int ink_y = 0;
	int ink_w = 0;
	int ink_h = 0;
	uint8_t ink_r = 255, ink_g = 255, ink_b = 255;
	FxConfig fx;
	float time_cycles = 0.0f;
	float flow_cycles = 0.0f; // gradient scroll, on its own clock (FxConfig::flow)

	gs_texture_t *texture = nullptr;
	uint32_t tex_width = 0;
	uint32_t tex_height = 0;

	gs_texrender_t *rt_fx = nullptr;
	gs_texrender_t *rt_blur = nullptr;

	// flare: half-size ping-pong targets of the streak, and the result for this frame's composite
	gs_texrender_t *rt_flare[2] = {nullptr, nullptr};
	gs_texture_t *flare_frame = nullptr;

	// trace: ribbons of the glyph outlines (built by the render worker) and the targets of the
	// light: core, then horizontal and vertical blur of its glow
	gs_vertbuffer_t *trace_vb = nullptr;
	std::vector<std::pair<uint32_t, uint32_t>> trace_strips;
	gs_texrender_t *rt_trace_core = nullptr;
	gs_texrender_t *rt_trace_a = nullptr;
	gs_texrender_t *rt_trace_b = nullptr;
};

void destroy_texrender(gs_texrender_t *&rt)
{
	if (rt) {
		gs_texrender_destroy(rt);
		rt = nullptr;
	}
}

void destroy_trace(GpuHeading &h)
{
	if (h.trace_vb) {
		gs_vertexbuffer_destroy(h.trace_vb);
		h.trace_vb = nullptr;
	}
	h.trace_strips.clear();
	destroy_texrender(h.rt_trace_core);
	destroy_texrender(h.rt_trace_a);
	destroy_texrender(h.rt_trace_b);
}

void destroy_gpu_heading(GpuHeading &h)
{
	if (h.texture) {
		gs_texture_destroy(h.texture);
		h.texture = nullptr;
	}
	if (h.rt_fx) {
		gs_texrender_destroy(h.rt_fx);
		h.rt_fx = nullptr;
	}
	if (h.rt_blur) {
		gs_texrender_destroy(h.rt_blur);
		h.rt_blur = nullptr;
	}
	destroy_texrender(h.rt_flare[0]);
	destroy_texrender(h.rt_flare[1]);
	h.flare_frame = nullptr;
	destroy_trace(h);
	h.tex_width = 0;
	h.tex_height = 0;
}

// trace: vertex buffer of the ribbons the render worker built for this heading
void upload_trace(GpuHeading &h, const HeadingSurface &src)
{
	destroy_trace(h);
	const size_t n = src.trace_xy.size() / 2;
	if (!src.fx.has_trace || n == 0 || src.trace_t.size() != n * 4 || src.trace_strips.empty())
		return;
	gs_vb_data *vbd = gs_vbdata_create();
	vbd->num = n;
	vbd->points = static_cast<vec3 *>(bmalloc(sizeof(vec3) * n));
	vbd->num_tex = 1;
	vbd->tvarray = static_cast<gs_tvertarray *>(bzalloc(sizeof(gs_tvertarray)));
	vbd->tvarray[0].width = 4;
	vbd->tvarray[0].array = bmalloc(sizeof(vec4) * n);
	auto *tv = static_cast<vec4 *>(vbd->tvarray[0].array);
	for (size_t i = 0; i < n; ++i) {
		vec3_set(&vbd->points[i], src.trace_xy[i * 2], src.trace_xy[i * 2 + 1], 0.0f);
		vec4_set(&tv[i], src.trace_t[i * 4], src.trace_t[i * 4 + 1], src.trace_t[i * 4 + 2],
			 src.trace_t[i * 4 + 3]);
	}
	h.trace_vb = gs_vertexbuffer_create(vbd, 0);
	if (h.trace_vb)
		h.trace_strips = src.trace_strips;
}

struct GpuLayer {
	uint64_t expected_generation = 0;
	gs_texture_t *body_texture = nullptr;
	uint32_t body_width = 0;
	uint32_t body_height = 0;
	std::vector<GpuHeading> headings;
	// While the layer is animating: the whole layer (body + headings), drawn then with its pose
	gs_texrender_t *rt_anim = nullptr;
	// Its words as laid out, for the animations by line, word or letter
	std::vector<TextRun> runs;
};

void destroy_gpu_layer(GpuLayer &gl)
{
	if (gl.body_texture) {
		gs_texture_destroy(gl.body_texture);
		gl.body_texture = nullptr;
	}
	destroy_texrender(gl.rt_anim);
	gl.body_width = 0;
	gl.body_height = 0;
	for (auto &h : gl.headings)
		destroy_gpu_heading(h);
	gl.headings.clear();
}

struct LayerRenderKey {
	uint32_t width = 0;
	uint32_t height = 0;
	std::string markdown;
	LayerStyle style;
	uint64_t generation = 0;
};

void upload_bgra_texture(gs_texture_t *&tex, uint32_t &tex_w, uint32_t &tex_h, const RenderedBitmap &bmp)
{
	if (bmp.width == 0 || bmp.height == 0 || bmp.bgra.size() != static_cast<size_t>(bmp.width) * bmp.height * 4u)
		return;

	if (!tex || tex_w != bmp.width || tex_h != bmp.height) {
		if (tex) {
			gs_texture_destroy(tex);
			tex = nullptr;
		}
		tex = gs_texture_create(bmp.width, bmp.height, GS_BGRA, 1, nullptr, GS_DYNAMIC);
		tex_w = bmp.width;
		tex_h = bmp.height;
	}
	if (tex) {
		gs_texture_set_image(tex, bmp.bgra.data(), bmp.width * 4u, false);
	}
}

enum class AnimPhase {
	Rest,     // every layer in place
	Entering, // entrance playing
	Leaving,  // exit playing
	Gone,     // exit finished: nothing is drawn until the next entrance
};

struct MdfxSource {
	obs_source_t *source = nullptr;
	RenderWorker worker;

	// Shared between source_update() and video thread
	std::mutex state_mutex;
	Composition comp;
	std::unordered_map<std::string, LayerRenderKey> render_keys;
	uint64_t next_generation = 1;
	uint64_t font_epoch = 0; // fonts::font_epoch() the current textures were requested with

	// GPU resources (accessed exclusively on OBS graphics thread)
	gs_effect_t *fx_effect = nullptr;
	gs_effect_t *trace_effect = nullptr;
	FxEffectParams fx_params;
	std::unordered_map<std::string, GpuLayer> gpu_layers;

	// Live glass (glass panel, crystal letters), ported from live-glass. A source only sees its own
	// pixels, so the scene it sits in is drawn again into scene_rt, without this source: when that
	// scene asks the source to draw, `capturing` makes it draw nothing. Between frames only a weak
	// reference to the scene is kept: releasing the last strong reference of a scene from the
	// video thread would destroy it there and hang OBS on exit.
	gs_texrender_t *scene_rt = nullptr;
	gs_texrender_t *canvas_rt = nullptr; // only on a 10-bit canvas (canvas-color.h)
	obs_weak_source_t *scene_weak = nullptr;
	matrix4 xform = {};         // source px -> scene px
	bool uses_scene = false;    // some heading has glass or crystal
	bool scene_found = false;   // the source is in a scene
	bool item_textured = false; // OBS draws the item (or its group) through its own texture
	bool capturing = false;
	bool wanted = false; // someone drew the source since the last capture
	bool has_bg = false; // the last capture worked
	uint32_t bg_w = 0, bg_h = 0;
	GlassFrame glass; // filled at the start of each video_render

	// Entrance / exit animation (model/layer-anim.hpp). Started from the UI thread (going live,
	// hotkeys) and the graphics thread (the transition); read by tick and render.
	std::mutex anim_mutex;
	AnimPhase anim_phase = AnimPhase::Rest;
	double anim_clock = 0.0;     // seconds since the entrance / exit started (own clock)
	bool anim_driven = false;    // the exit follows a hide transition instead of the clock
	float anim_t = 0.0f;         // where that transition is (0..1)
	uint64_t anim_driven_ns = 0; // when the transition last said so
	double anim_in_total = 0.0;  // longest delay + duration among the layers
	double anim_out_total = 0.0;
	gs_effect_t *anim_effect = nullptr;
	obs_hotkey_id hotkey_in = OBS_INVALID_HOTKEY_ID;
	obs_hotkey_id hotkey_out = OBS_INVALID_HOTKEY_ID;
};

void load_fx_effect(MdfxSource *ctx)
{
	char *effect_path = obs_module_file("effects/mdfx_fx.effect");
	if (!effect_path) {
		obs_log(LOG_ERROR, "Could not locate effects/mdfx_fx.effect");
		return;
	}

	char *err = nullptr;
	ctx->fx_effect = gs_effect_create_from_file(effect_path, &err);
	bfree(effect_path);

	if (!ctx->fx_effect) {
		obs_log(LOG_ERROR, "Failed to compile effects/mdfx_fx.effect: %s", err ? err : "(unknown error)");
		bfree(err);
		return;
	}
	if (err)
		bfree(err);

	auto param = [&](const char *name) {
		return gs_effect_get_param_by_name(ctx->fx_effect, name);
	};
	ctx->fx_params.image = param("image");
	ctx->fx_params.glow_blur = param("glow_blur");
	ctx->fx_params.tex_size = param("tex_size");
	ctx->fx_params.content_bounds = param("content_bounds");
	ctx->fx_params.ink_bounds = param("ink_bounds");
	ctx->fx_params.ink_color = param("ink_color");
	ctx->fx_params.time_cycles = param("time_cycles");
	ctx->fx_params.geometry_mode = param("geometry_mode");
	ctx->fx_params.color_mode = param("color_mode");
	ctx->fx_params.enable_hollow = param("enable_hollow");
	ctx->fx_params.enable_pulse = param("enable_pulse");
	ctx->fx_params.amplitude = param("amplitude");
	ctx->fx_params.frequency = param("frequency");
	ctx->fx_params.phase = param("phase");
	ctx->fx_params.glitch_amount = param("glitch_amount");
	ctx->fx_params.stroke_px = param("stroke_px");
	ctx->fx_params.echo_px = param("echo_px");
	ctx->fx_params.light_mode = param("light_mode");
	ctx->fx_params.glow_amount = param("glow_amount");
	ctx->fx_params.shadow_amount = param("shadow_amount");
	ctx->fx_params.backdrop_mode = param("backdrop_mode");
	ctx->fx_params.bg_color = param("bg_color");
	ctx->fx_params.layer_opacity = param("layer_opacity");
	ctx->fx_params.scene_bg = param("scene_bg");
	ctx->fx_params.local_to_scene = param("local_to_scene");
	ctx->fx_params.scene_size = param("scene_size");
	ctx->fx_params.heading_origin = param("heading_origin");
	ctx->fx_params.px_scale = param("px_scale");
	ctx->fx_params.glass_live = param("glass_live");
	ctx->fx_params.glass_blur = param("glass_blur");
	ctx->fx_params.glass_refraction = param("glass_refraction");
	ctx->fx_params.flare_tex = param("flare_tex");
	ctx->fx_params.flare_amount = param("flare_amount");
	ctx->fx_params.flare_texel = param("flare_texel");
	ctx->fx_params.flare_step = param("flare_step");
	ctx->fx_params.flare_len = param("flare_len");
	for (int i = 0; i < 4; ++i)
		ctx->fx_params.grad_c[i] = param(("grad_c" + std::to_string(i)).c_str());
	ctx->fx_params.grad_count = param("grad_count");
	ctx->fx_params.grad_angle = param("grad_angle");
	ctx->fx_params.grad_offset = param("grad_offset");
	ctx->fx_params.grad_flow = param("grad_flow");

	// trace: light-trace's own shader (Ribbon, Blur, Composite)
	char *trace_path = obs_module_file("effects/mdfx_trace.effect");
	if (trace_path) {
		char *terr = nullptr;
		ctx->trace_effect = gs_effect_create_from_file(trace_path, &terr);
		if (!ctx->trace_effect)
			obs_log(LOG_ERROR, "Failed to compile effects/mdfx_trace.effect: %s",
				terr ? terr : "(unknown error)");
		bfree(terr);
		bfree(trace_path);
	}
}

void load_anim_effect(MdfxSource *ctx)
{
	char *path = obs_module_file("effects/mdfx_anim.effect");
	if (!path) {
		obs_log(LOG_ERROR, "Could not locate effects/mdfx_anim.effect");
		return;
	}
	char *err = nullptr;
	ctx->anim_effect = gs_effect_create_from_file(path, &err);
	if (!ctx->anim_effect)
		obs_log(LOG_ERROR, "Failed to compile effects/mdfx_anim.effect: %s", err ? err : "(unknown error)");
	bfree(err);
	bfree(path);
}

// ------------------------------------------------------------------- entrance / exit animation

void play_in(MdfxSource *ctx)
{
	std::lock_guard<std::mutex> lock(ctx->anim_mutex);
	// Going live and a show transition both start it in the same moment: once is enough
	if (ctx->anim_phase == AnimPhase::Entering && ctx->anim_clock < 0.1)
		return;
	ctx->anim_phase = AnimPhase::Entering;
	ctx->anim_clock = 0.0;
	ctx->anim_driven = false;
}

void play_out(MdfxSource *ctx)
{
	std::lock_guard<std::mutex> lock(ctx->anim_mutex);
	if (ctx->anim_phase == AnimPhase::Leaving || ctx->anim_phase == AnimPhase::Gone)
		return;
	ctx->anim_phase = AnimPhase::Leaving;
	ctx->anim_clock = 0.0;
	ctx->anim_driven = false;
}

bool tick_anim_locked(MdfxSource *ctx, float seconds);

// UI thread, after an exit played to its end (hotkey or the dock): the source hides like the eye of the
// Sources list would, in every scene on screen (program, studio-mode preview, nested scenes and groups
// that are showing), so showing it again plays the entrance. A source not in any scene on screen stays
// empty until its next entrance, as before.
void hide_after_exit_task(void *param)
{
	OBSWeakSourceAutoRelease weak = static_cast<obs_weak_source_t *>(param);
	OBSSourceAutoRelease src = obs_weak_source_get_source(weak);
	auto *ctx = static_cast<MdfxSource *>(src ? obs_obj_get_data(src) : nullptr);
	if (!ctx)
		return;
	{
		std::lock_guard<std::mutex> lock(ctx->anim_mutex);
		if (ctx->anim_phase != AnimPhase::Gone)
			return; // an entrance started meanwhile
	}
	struct Ctx {
		obs_source_t *target;
		std::vector<OBSSceneItem> items;
	} c{src, {}};
	obs_enum_scenes(
		[](void *p, obs_source_t *scene_source) {
			auto *c = static_cast<Ctx *>(p);
			if (!obs_source_showing(scene_source))
				return true;
			obs_scene_t *scene = obs_scene_from_source(scene_source);
			if (!scene)
				scene = obs_group_from_source(scene_source);
			if (!scene)
				return true;
			obs_scene_enum_items(
				scene,
				[](obs_scene_t *, obs_sceneitem_t *item, void *p2) {
					auto *c2 = static_cast<Ctx *>(p2);
					if (obs_sceneitem_get_source(item) == c2->target && obs_sceneitem_visible(item))
						c2->items.emplace_back(item);
					return true;
				},
				c);
			return true;
		},
		&c);
	for (auto &item : c.items)
		obs_sceneitem_set_visible(item, false);
}

void tick_anim(MdfxSource *ctx, float seconds)
{
	bool hide = false;
	{
		std::lock_guard<std::mutex> lock(ctx->anim_mutex);
		hide = tick_anim_locked(ctx, seconds);
	}
	if (hide)
		obs_queue_task(OBS_TASK_UI, hide_after_exit_task, obs_source_get_weak_source(ctx->source), false);
}

// True when an exit has just ended (the source is now empty)
bool tick_anim_locked(MdfxSource *ctx, float seconds)
{
	ctx->anim_clock += seconds;
	switch (ctx->anim_phase) {
	case AnimPhase::Entering:
		if (ctx->anim_clock >= ctx->anim_in_total)
			ctx->anim_phase = AnimPhase::Rest;
		break;
	case AnimPhase::Leaving:
		if (ctx->anim_driven) {
			// The transition no longer draws the source (it ended or was cut): back in place, so
			// any other scene that shows this source keeps showing it
			if (os_gettime_ns() - ctx->anim_driven_ns > 300000000ull)
				ctx->anim_phase = AnimPhase::Rest;
		} else if (ctx->anim_clock >= ctx->anim_out_total) {
			ctx->anim_phase = AnimPhase::Gone;
			return true;
		}
		break;
	default:
		break;
	}
	return false;
}

// What render needs to pose the layers this frame
struct AnimFrame {
	AnimPhase phase = AnimPhase::Rest;
	double elapsed = 0.0;
};

AnimFrame anim_frame(MdfxSource *ctx)
{
	std::lock_guard<std::mutex> lock(ctx->anim_mutex);
	AnimFrame f;
	f.phase = ctx->anim_phase;
	f.elapsed = (ctx->anim_phase == AnimPhase::Leaving && ctx->anim_driven)
			    ? static_cast<double>(ctx->anim_t) * ctx->anim_out_total
			    : ctx->anim_clock;
	return f;
}

void source_activate(void *data)
{
	play_in(static_cast<MdfxSource *>(data));
}

void source_deactivate(void *data)
{
	auto *ctx = static_cast<MdfxSource *>(data);
	std::lock_guard<std::mutex> lock(ctx->anim_mutex);
	ctx->anim_phase = AnimPhase::Rest;
	ctx->anim_driven = false;
}

void hotkey_in(void *data, obs_hotkey_id, obs_hotkey_t *, bool pressed)
{
	if (pressed)
		play_in(static_cast<MdfxSource *>(data));
}

void hotkey_out(void *data, obs_hotkey_id, obs_hotkey_t *, bool pressed)
{
	if (pressed)
		play_out(static_cast<MdfxSource *>(data));
}

MdfxSource *mdfx_data(obs_source_t *source)
{
	if (!source)
		return nullptr;
	const char *id = obs_source_get_unversioned_id(source);
	if (!id || std::strcmp(id, "mdfx_source") != 0)
		return nullptr;
	return static_cast<MdfxSource *>(obs_obj_get_data(source));
}

// ------------------------------------------------------------------- live glass: where the source is

// Source px (uncropped) -> scene px (live-glass item_matrix)
void item_matrix(obs_scene_t *scene, obs_sceneitem_t *item, matrix4 *out)
{
	matrix4 m;
	obs_sceneitem_get_draw_transform(item, &m);
	obs_sceneitem_t *group = obs_sceneitem_get_group(scene, item);
	if (group) {
		matrix4 g;
		obs_sceneitem_get_draw_transform(group, &g);
		matrix4_mul(&m, &m, &g);
	}
	// The item is drawn already cropped: its origin is the corner of the crop
	obs_sceneitem_crop crop;
	obs_sceneitem_get_crop(item, &crop);
	matrix4 t;
	matrix4_identity(&t);
	t.t.x = -static_cast<float>(crop.left);
	t.t.y = -static_cast<float>(crop.top);
	matrix4_mul(out, &t, &m);
}

// Does OBS draw this item through its own texture? (same rule as item_texture_enabled in
// obs-scene.c). That texture is reset once per frame in the scene tick.
bool item_uses_texture(obs_sceneitem_t *item)
{
	obs_sceneitem_crop c;
	obs_sceneitem_get_crop(item, &c);
	obs_source_t *src = obs_sceneitem_get_source(item);
	const bool nested_scene = obs_source_get_type(src) == OBS_SOURCE_TYPE_SCENE && !obs_source_is_group(src);
	return c.left || c.top || c.right || c.bottom || obs_sceneitem_get_bounds_crop(item) ||
	       obs_sceneitem_get_scale_filter(item) != OBS_SCALE_DISABLE ||
	       obs_sceneitem_get_blending_method(item) == OBS_BLEND_METHOD_SRGB_OFF ||
	       obs_sceneitem_get_blending_mode(item) != OBS_BLEND_NORMAL || nested_scene;
}

// Looks for the source in a scene (and its groups); keeps the scene (weak) and the matrix
bool find_in_scene(MdfxSource *ctx, obs_source_t *scene_source, const char *name)
{
	obs_scene_t *scene = obs_scene_from_source(scene_source);
	if (!scene)
		return false;
	obs_sceneitem_t *item = obs_scene_find_source_recursive(scene, name);
	if (!item)
		return false;
	item_matrix(scene, item, &ctx->xform);
	obs_sceneitem_t *group = obs_sceneitem_get_group(scene, item);
	ctx->item_textured = item_uses_texture(item) || (group && item_uses_texture(group));
	obs_weak_source_release(ctx->scene_weak);
	ctx->scene_weak = obs_source_get_weak_source(scene_source);
	ctx->scene_found = true;
	return true;
}

// Only collects weak references: searching inside each scene here would lock the scene while OBS
// holds the source list. Groups are skipped: the glass refracts the scene outside the group.
bool collect_scene_cb(void *param, obs_source_t *source)
{
	if (obs_source_is_group(source))
		return true;
	static_cast<std::vector<obs_weak_source_t *> *>(param)->push_back(obs_source_get_weak_source(source));
	return true;
}

// First a scene that is active (on air or inside the one on air), then any scene
void find_target(MdfxSource *ctx)
{
	ctx->scene_found = false;
	if (obs_source_removed(ctx->source))
		return;
	const char *name = obs_source_get_name(ctx->source);
	if (!name || !*name)
		return;

	std::vector<obs_weak_source_t *> scenes;
	obs_enum_scenes(collect_scene_cb, &scenes);
	for (int pass = 0; pass < 2 && !ctx->scene_found; ++pass) {
		for (obs_weak_source_t *w : scenes) {
			obs_source_t *s = obs_weak_source_get_source(w);
			if (!s)
				continue;
			const bool ok = (pass == 1 || obs_source_active(s)) && find_in_scene(ctx, s, name);
			obs_source_release(s);
			if (ok)
				break;
		}
	}
	for (obs_weak_source_t *w : scenes)
		obs_weak_source_release(w);
}

// Draws the scene without this source into scene_rt.
//
// Normally from video_tick, outside the source's own drawing. When OBS draws the item through its
// own texture (crop, scale filter, blend mode, nested scene) it is done from video_render instead:
// that texture is reset in the scene tick, and capturing in the tick left the source empty for the
// frame (see live-glass capture_background).
void capture_background(MdfxSource *ctx)
{
	obs_source_t *scene = ctx->scene_found ? obs_weak_source_get_source(ctx->scene_weak) : nullptr;
	if (!scene) {
		ctx->has_bg = false;
		return;
	}
	const uint32_t cw = obs_source_get_width(scene);
	const uint32_t ch = obs_source_get_height(scene);
	if (cw && ch && ctx->scene_rt) {
		ctx->capturing = true;
		gs_texrender_reset(ctx->scene_rt);
		if (gs_texrender_begin(ctx->scene_rt, cw, ch)) {
			vec4 clear;
			vec4_zero(&clear);
			gs_clear(GS_CLEAR_COLOR, &clear, 0.0f, 0);
			gs_ortho(0.0f, static_cast<float>(cw), 0.0f, static_cast<float>(ch), -100.0f, 100.0f);
			gs_blend_state_push();
			gs_reset_blend_state();
			obs_source_video_render(scene);
			gs_blend_state_pop();
			gs_texrender_end(ctx->scene_rt);
			ctx->bg_w = cw;
			ctx->bg_h = ch;
			ctx->has_bg = true;
		}
		ctx->capturing = false;
	}
	// Strong reference only during the capture, never from one frame to the next
	obs_source_release(scene);
}

bool any_heading_uses_scene(const MdfxSource *ctx)
{
	for (const auto &[_, gl] : ctx->gpu_layers)
		for (const auto &h : gl.headings)
			if (h.fx.needs_scene())
				return true;
	return false;
}

// Once per frame: find the scene and capture it, only while some heading has glass or crystal and
// the source is showing or was drawn since the last capture (screenshot, projector).
void tick_glass(MdfxSource *ctx)
{
	ctx->uses_scene = any_heading_uses_scene(ctx);
	const bool wanted = ctx->wanted;
	ctx->wanted = false;
	if (!ctx->uses_scene) {
		ctx->scene_found = false;
		ctx->has_bg = false;
		return;
	}
	find_target(ctx);
	if (!ctx->scene_found) {
		ctx->has_bg = false;
		return;
	}
	if (ctx->item_textured || (!wanted && !obs_source_showing(ctx->source)))
		return;
	obs_enter_graphics();
	capture_background(ctx);
	obs_leave_graphics();
}

// Start of video_render: capture now if the item is textured, then fix what this frame refracts
void begin_glass_frame(MdfxSource *ctx)
{
	ctx->wanted = true;
	if (ctx->uses_scene && ctx->scene_found && ctx->item_textured)
		capture_background(ctx);

	GlassFrame &g = ctx->glass;
	g = GlassFrame{};
	gs_texture_t *bg = ctx->scene_rt ? gs_texrender_get_texture(ctx->scene_rt) : nullptr;
	if (!ctx->uses_scene || !ctx->scene_found || !ctx->has_bg || !bg || !ctx->bg_w || !ctx->bg_h)
		return;
	g.live = true;
	g.bg = bg;
	g.xform = ctx->xform;
	g.scene_w = static_cast<float>(ctx->bg_w);
	g.scene_h = static_cast<float>(ctx->bg_h);
	const float det = g.xform.x.x * g.xform.y.y - g.xform.x.y * g.xform.y.x;
	const float scene_px = std::sqrt(std::fabs(det));
	g.px_scale = scene_px > 1e-6f ? 1.0f / scene_px : 1.0f;
}

void set_heading_uniforms(const FxEffectParams &p, const GpuHeading &h, float opacity, const GlassFrame &g,
			  float origin_x, float origin_y)
{
	const float tw = static_cast<float>(std::max<uint32_t>(1u, h.tex_width));
	const float th = static_cast<float>(std::max<uint32_t>(1u, h.tex_height));

	vec2 tsize;
	vec2_set(&tsize, tw, th);
	gs_effect_set_vec2(p.tex_size, &tsize);

	vec4 bounds;
	vec4_set(&bounds, static_cast<float>(h.content_x) / tw, static_cast<float>(h.content_y) / th,
		 static_cast<float>(std::max(1, h.content_w)) / tw, static_cast<float>(std::max(1, h.content_h)) / th);
	gs_effect_set_vec4(p.content_bounds, &bounds);

	vec4 ink;
	vec4_set(&ink, static_cast<float>(h.ink_x) / tw, static_cast<float>(h.ink_y) / th,
		 static_cast<float>(h.ink_w) / tw, static_cast<float>(h.ink_h) / th);
	gs_effect_set_vec4(p.ink_bounds, &ink);
	vec4 ink_col;
	vec4_set(&ink_col, h.ink_r / 255.0f, h.ink_g / 255.0f, h.ink_b / 255.0f, 1.0f);
	gs_effect_set_vec4(p.ink_color, &ink_col);

	const FxConfig &fx = h.fx;
	gs_effect_set_float(p.time_cycles, h.time_cycles);
	gs_effect_set_float(p.geometry_mode, fx.has_wavy ? 1.0f : fx.has_glitch ? 2.0f : 0.0f);
	gs_effect_set_float(p.color_mode, static_cast<float>(static_cast<int>(fx.color_fx)));
	for (int i = 0; i < 4; ++i) {
		const uint32_t c = fx.colors[i];
		vec4 gc;
		vec4_set(&gc, ((c >> 24) & 0xFF) / 255.0f, ((c >> 16) & 0xFF) / 255.0f, ((c >> 8) & 0xFF) / 255.0f,
			 (c & 0xFF) / 255.0f);
		gs_effect_set_vec4(p.grad_c[i], &gc);
	}
	gs_effect_set_float(p.grad_count, static_cast<float>(std::clamp(fx.color_count, 2, 4)));
	gs_effect_set_float(p.grad_angle, fx.angle * 0.017453292f);
	gs_effect_set_float(p.grad_offset, h.flow_cycles);
	gs_effect_set_float(p.grad_flow, fx.flow != 0.0f ? 1.0f : 0.0f);
	gs_effect_set_float(p.enable_hollow, fx.has_hollow ? 1.0f : 0.0f);
	gs_effect_set_float(p.enable_pulse, (fx.has_pulse && fx.speed > 0.0f) ? 1.0f : 0.0f);
	gs_effect_set_float(p.amplitude, fx.amplitude);
	gs_effect_set_float(p.frequency, fx.frequency);
	gs_effect_set_float(p.phase, fx.phase);
	gs_effect_set_float(p.glitch_amount, fx.glitch);
	gs_effect_set_float(p.stroke_px, fx.stroke);
	gs_effect_set_float(p.echo_px, fx.has_echo ? fx.echo : 0.0f);
	gs_effect_set_float(p.light_mode, fx.has_glow ? 1.0f : fx.has_neon ? 2.0f : 0.0f);
	gs_effect_set_float(p.glow_amount, (fx.has_glow || fx.has_neon) ? fx.glow : 0.0f);
	gs_effect_set_float(p.shadow_amount, fx.has_lift ? fx.shadow : 0.0f);
	gs_effect_set_float(p.backdrop_mode, static_cast<float>(static_cast<int>(fx.backdrop)));
	vec4 bg;
	vec4_set(&bg, ((fx.bg >> 24) & 0xFFu) / 255.0f, ((fx.bg >> 16) & 0xFFu) / 255.0f,
		 ((fx.bg >> 8) & 0xFFu) / 255.0f, (fx.bg & 0xFFu) / 255.0f);
	gs_effect_set_vec4(p.bg_color, &bg);
	gs_effect_set_float(p.layer_opacity, opacity);

	// Live glass. Every texture the shader reads must be set or D3D11 drops the draw, so without a
	// scene the heading texture stands in (glass_live = 0 and the shader never samples it).
	gs_effect_set_texture(p.scene_bg, g.bg ? g.bg : h.texture);
	gs_effect_set_matrix4(p.local_to_scene, &g.xform);
	vec2 v;
	vec2_set(&v, g.scene_w, g.scene_h);
	gs_effect_set_vec2(p.scene_size, &v);
	vec2_set(&v, origin_x, origin_y);
	gs_effect_set_vec2(p.heading_origin, &v);
	gs_effect_set_float(p.px_scale, g.px_scale);
	gs_effect_set_float(p.glass_live, (g.live && fx.needs_scene()) ? 1.0f : 0.0f);
	gs_effect_set_float(p.glass_blur, fx.blur);
	gs_effect_set_float(p.glass_refraction, fx.refraction);

	// Flare: the streak of this frame, or the heading texture as a stand-in when off (see scene_bg)
	gs_effect_set_texture(p.flare_tex, h.flare_frame ? h.flare_frame : h.texture);
	gs_effect_set_float(p.flare_amount, (fx.has_flare && h.flare_frame) ? fx.flare : 0.0f);
	vec2_set(&v, 1.0f / tw, 1.0f / th);
	gs_effect_set_vec2(p.flare_texel, &v);
	gs_effect_set_float(p.flare_step, 1.0f);
	gs_effect_set_float(p.flare_len, 1.0f);
}

// flare: half-size bright copy of pass 1, then five streak passes (steps 1, 3, 9, 27, 81) that
// ping-pong between rt_flare[0] and [1]. Returns the streak, or nullptr.
gs_texture_t *render_flare(MdfxSource *ctx, GpuHeading &h, gs_texture_t *fx_tex, float opacity, float dx, float dy)
{
	const uint32_t sw = std::max(1u, h.tex_width / 2);
	const uint32_t sh = std::max(1u, h.tex_height / 2);
	const float len = flare_length_px(h.content_h) * 0.5f; // in half-size texels

	auto pass = [&](gs_texrender_t *&rt, gs_texture_t *src, float src_w, float src_h, const char *tech,
			float step) -> gs_texture_t * {
		if (!rt)
			rt = gs_texrender_create(GS_RGBA16F, GS_ZS_NONE);
		if (!rt || !src)
			return nullptr;
		gs_texrender_reset(rt);
		if (!gs_texrender_begin(rt, sw, sh))
			return nullptr;
		vec4 clear_col;
		vec4_zero(&clear_col);
		gs_clear(GS_CLEAR_COLOR, &clear_col, 0.0f, 0);
		gs_ortho(0.0f, static_cast<float>(sw), 0.0f, static_cast<float>(sh), -100.0f, 100.0f);
		gs_matrix_push();
		gs_matrix_identity();
		gs_blend_state_push();
		gs_enable_blending(false);
		set_heading_uniforms(ctx->fx_params, h, opacity, ctx->glass, dx, dy);
		gs_effect_set_texture(ctx->fx_params.image, src);
		vec2 texel;
		vec2_set(&texel, 1.0f / src_w, 1.0f / src_h);
		gs_effect_set_vec2(ctx->fx_params.flare_texel, &texel);
		gs_effect_set_float(ctx->fx_params.flare_step, step);
		gs_effect_set_float(ctx->fx_params.flare_len, len);
		while (gs_effect_loop(ctx->fx_effect, tech))
			gs_draw_sprite(src, 0, sw, sh);
		gs_blend_state_pop();
		gs_matrix_pop();
		gs_texrender_end(rt);
		return gs_texrender_get_texture(rt);
	};

	gs_texture_t *t = pass(h.rt_flare[0], fx_tex, static_cast<float>(h.tex_width), static_cast<float>(h.tex_height),
			       "FlareBright", 0.0f);
	const float steps[] = {1.0f, 3.0f, 9.0f, 27.0f, 81.0f};
	int dst = 1;
	for (float step : steps) {
		if (!t)
			return nullptr;
		t = pass(h.rt_flare[dst], t, static_cast<float>(sw), static_cast<float>(sh), "FlareStreak", step);
		dst ^= 1;
	}
	return t;
}

// trace: the ribbons into a target (core in rgb, glow contribution in a), a separable blur of the
// glow, and the sum over the heading (light-trace lt_render with its defaults). Glow in the text color.
void draw_trace(MdfxSource *ctx, GpuHeading &h, float dx, float dy, float opacity)
{
	gs_effect_t *e = ctx->trace_effect;
	if (!e || !h.fx.has_trace || !h.trace_vb || h.trace_strips.empty())
		return;
	const uint32_t cw = h.tex_width, ch = h.tex_height;
	const float lw = trace_line_width(h.content_h);
	const float sigma = trace_glow_sigma(h.content_h);
	auto set_f = [e](const char *name, float v) {
		gs_effect_set_float(gs_effect_get_param_by_name(e, name), v);
	};
	auto begin = [&](gs_texrender_t *&rt) {
		if (!rt)
			rt = gs_texrender_create(GS_RGBA16F, GS_ZS_NONE);
		if (!rt)
			return false;
		gs_texrender_reset(rt);
		if (!gs_texrender_begin(rt, cw, ch))
			return false;
		vec4 clear_col;
		vec4_zero(&clear_col);
		gs_clear(GS_CLEAR_COLOR, &clear_col, 0.0f, 0);
		gs_ortho(0.0f, static_cast<float>(cw), 0.0f, static_cast<float>(ch), -100.0f, 100.0f);
		return true;
	};

	// 1. Core: the ribbons, the brightest one wins where they overlap (blend op max)
	if (!begin(h.rt_trace_core))
		return;
	gs_matrix_push();
	gs_matrix_identity();
	vec4 white;
	vec4_set(&white, 1.0f, 1.0f, 1.0f, 1.0f);
	gs_blend_state_push();
	gs_enable_blending(true);
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_ONE);
	gs_blend_op(GS_BLEND_OP_MAX);
	gs_load_vertexbuffer(h.trace_vb);
	gs_load_indexbuffer(nullptr);
	set_f("head", h.time_cycles - std::floor(h.time_cycles));
	set_f("looping", 1.0f);
	// Each outline's light starts 1/N of a turn after the previous one (outlines come in reading order):
	// a wave across the letters, and the lights never all pass the dense strokes at once (a white flash)
	set_f("stagger", 1.0f / static_cast<float>(std::max<size_t>(1, h.trace_strips.size())));
	set_f("trail", h.fx.trail);
	set_f("residual", 0.15f);
	set_f("line_width", lw);
	set_f("start", 0.0f);
	set_f("time", h.time_cycles);
	set_f("flicker", 0.0f);
	set_f("distortion", 0.0f);
	set_f("energy_speed", 1.0f);
	gs_effect_set_vec4(gs_effect_get_param_by_name(e, "core_color"), &white);
	while (gs_effect_loop(e, "Ribbon")) {
		for (const auto &[first, count] : h.trace_strips)
			gs_draw(GS_TRISTRIP, first, count);
	}
	gs_load_vertexbuffer(nullptr);
	gs_blend_op(GS_BLEND_OP_ADD);
	gs_blend_state_pop();
	gs_matrix_pop();
	gs_texrender_end(h.rt_trace_core);
	gs_texture_t *core = gs_texrender_get_texture(h.rt_trace_core);
	if (!core)
		return;

	// 2. Glow: separable gaussian of the alpha channel
	auto blur = [&](gs_texrender_t *&rt, gs_texture_t *src, float bx, float by) -> gs_texture_t * {
		if (!src || !begin(rt))
			return nullptr;
		vec2 texel, dir;
		vec2_set(&texel, 1.0f / static_cast<float>(cw), 1.0f / static_cast<float>(ch));
		vec2_set(&dir, bx, by);
		gs_effect_set_texture(gs_effect_get_param_by_name(e, "image"), src);
		gs_effect_set_vec2(gs_effect_get_param_by_name(e, "texel"), &texel);
		gs_effect_set_vec2(gs_effect_get_param_by_name(e, "blur_dir"), &dir);
		set_f("sigma", sigma);
		set_f("blur_step", std::max(3.0f * sigma / 32.0f, 0.25f));
		gs_blend_state_push();
		gs_blend_function(GS_BLEND_ONE, GS_BLEND_ZERO);
		while (gs_effect_loop(e, "Blur"))
			gs_draw_sprite(src, 0, cw, ch);
		gs_blend_state_pop();
		gs_texrender_end(rt);
		return gs_texrender_get_texture(rt);
	};
	gs_texture_t *glow = blur(h.rt_trace_b, blur(h.rt_trace_a, core, 1.0f, 0.0f), 0.0f, 1.0f);
	if (!glow)
		glow = core;

	// 3. Sum over the heading. A stroke of width lw blurred drops its peak to lw / (sqrt(2 pi) sigma)
	vec4 glow_col;
	vec4_set(&glow_col, h.ink_r / 255.0f, h.ink_g / 255.0f, h.ink_b / 255.0f, 1.0f);
	gs_matrix_push();
	gs_matrix_translate3f(dx, dy, 0.0f);
	gs_effect_set_texture(gs_effect_get_param_by_name(e, "image"), core);
	gs_effect_set_texture(gs_effect_get_param_by_name(e, "glow"), glow);
	gs_effect_set_vec4(gs_effect_get_param_by_name(e, "glow_color"), &glow_col);
	// Small headings: the counters are a few px wide and the glow of the strokes around fills them, so
	// the glow fades down to 40% under 160 px of heading height
	const float small = std::clamp(static_cast<float>(h.content_h) / 160.0f, 0.4f, 1.0f);
	set_f("glow_gain", glow == core ? 0.0f : 1.5f * 2.5066f * sigma / (lw + 1.0f) * small);
	set_f("opacity", opacity);
	gs_blend_state_push();
	gs_enable_blending(true);
	gs_blend_function_separate(GS_BLEND_ONE, GS_BLEND_ONE, GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	while (gs_effect_loop(e, "Composite"))
		gs_draw_sprite(core, 0, cw, ch);
	gs_blend_state_pop();
	gs_matrix_pop();
}

void draw_heading_fx(MdfxSource *ctx, GpuHeading &h, float layer_x, float layer_y, float opacity);

void draw_heading_gpu(MdfxSource *ctx, GpuHeading &h, float layer_x, float layer_y, float opacity)
{
	draw_heading_fx(ctx, h, layer_x, layer_y, opacity);
	if (h.texture && h.fx.has_trace)
		draw_trace(ctx, h, layer_x + static_cast<float>(h.draw_x), layer_y + static_cast<float>(h.draw_y),
			   opacity);
}

void draw_heading_fx(MdfxSource *ctx, GpuHeading &h, float layer_x, float layer_y, float opacity)
{
	h.flare_frame = nullptr;
	if (!h.texture || h.tex_width == 0 || h.tex_height == 0)
		return;

	const float dx = layer_x + static_cast<float>(h.draw_x);
	const float dy = layer_y + static_cast<float>(h.draw_y);

	if (!ctx->fx_effect) {
		gs_effect_t *def = obs_get_base_effect(OBS_EFFECT_DEFAULT);
		gs_effect_set_texture(gs_effect_get_param_by_name(def, "image"), h.texture);
		gs_matrix_push();
		gs_matrix_translate3f(dx, dy, 0.0f);
		gs_blend_state_push();
		gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
		while (gs_effect_loop(def, "Draw"))
			gs_draw_sprite(h.texture, 0, h.tex_width, h.tex_height);
		gs_blend_state_pop();
		gs_matrix_pop();
		return;
	}

	set_heading_uniforms(ctx->fx_params, h, opacity, ctx->glass, dx, dy);

	if (!h.fx.needs_composite()) {
		gs_effect_set_texture(ctx->fx_params.image, h.texture);
		gs_matrix_push();
		gs_matrix_translate3f(dx, dy, 0.0f);
		gs_blend_state_push();
		gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
		while (gs_effect_loop(ctx->fx_effect, "DrawFx"))
			gs_draw_sprite(h.texture, 0, h.tex_width, h.tex_height);
		gs_blend_state_pop();
		gs_matrix_pop();
		return;
	}

	if (!h.rt_fx)
		h.rt_fx = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	if (!h.rt_blur)
		h.rt_blur = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	if (!h.rt_fx || !h.rt_blur)
		return;

	const float w = static_cast<float>(h.tex_width);
	const float hh = static_cast<float>(h.tex_height);
	vec4 clear_col;
	vec4_zero(&clear_col);

	// Pass 1: geometry -> color -> hollow -> pulse (* layer_opacity) into rt_fx
	gs_texrender_reset(h.rt_fx);
	if (!gs_texrender_begin(h.rt_fx, h.tex_width, h.tex_height))
		return;
	gs_clear(GS_CLEAR_COLOR, &clear_col, 0.0f, 0);
	gs_ortho(0.0f, w, 0.0f, hh, -100.0f, 100.0f);
	gs_matrix_push();
	gs_matrix_identity();
	gs_blend_state_push();
	gs_enable_blending(false);
	gs_effect_set_texture(ctx->fx_params.image, h.texture);
	while (gs_effect_loop(ctx->fx_effect, "DrawFx"))
		gs_draw_sprite(h.texture, 0, h.tex_width, h.tex_height);
	gs_blend_state_pop();
	gs_matrix_pop();
	gs_texrender_end(h.rt_fx);

	gs_texture_t *fx_tex = gs_texrender_get_texture(h.rt_fx);
	if (!fx_tex)
		return;

	if (h.fx.has_flare && h.fx.flare > 0.0f)
		h.flare_frame = render_flare(ctx, h, fx_tex, opacity, dx, dy);

	// Pass 2: horizontal Gaussian blur of Pass 1 alpha (glow, neon, lift) -> rt_blur. Skipped when no
	// glow, neon or lift is on (pill, glass, echo, flare…): Pass 3 then reads none of it
	const bool needs_blur = h.fx.has_glow || h.fx.has_neon || (h.fx.has_lift && h.fx.shadow > 0.0f);
	gs_texture_t *blur_tex = fx_tex;
	if (needs_blur) {
		gs_texrender_reset(h.rt_blur);
		if (!gs_texrender_begin(h.rt_blur, h.tex_width, h.tex_height))
			return;
		gs_clear(GS_CLEAR_COLOR, &clear_col, 0.0f, 0);
		gs_ortho(0.0f, w, 0.0f, hh, -100.0f, 100.0f);
		gs_matrix_push();
		gs_matrix_identity();
		gs_blend_state_push();
		gs_enable_blending(false);
		// gs_technique_end() clears every parameter value: set them again for each pass
		set_heading_uniforms(ctx->fx_params, h, opacity, ctx->glass, dx, dy);
		gs_effect_set_texture(ctx->fx_params.image, fx_tex);
		while (gs_effect_loop(ctx->fx_effect, "GlowBlurH"))
			gs_draw_sprite(fx_tex, 0, h.tex_width, h.tex_height);
		gs_blend_state_pop();
		gs_matrix_pop();
		gs_texrender_end(h.rt_blur);

		blur_tex = gs_texrender_get_texture(h.rt_blur);
		if (!blur_tex)
			return;
	}

	// Pass 3: vertical blur + composite (backdrop, lift, echo, glow/neon, text) -> OBS
	gs_matrix_push();
	gs_matrix_translate3f(dx, dy, 0.0f);
	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	set_heading_uniforms(ctx->fx_params, h, opacity, ctx->glass, dx, dy);
	gs_effect_set_texture(ctx->fx_params.image, fx_tex);
	gs_effect_set_texture(ctx->fx_params.glow_blur, blur_tex);
	while (gs_effect_loop(ctx->fx_effect, "GlowComposite"))
		gs_draw_sprite(fx_tex, 0, h.tex_width, h.tex_height);
	gs_blend_state_pop();
	gs_matrix_pop();
}

// One layer at rest: its Markdown body, then its GPU FX headings, at (lx, ly) of the source
void draw_layer(MdfxSource *ctx, GpuLayer &gl, float lx, float ly, float op)
{
	if (gl.body_texture) {
		gs_matrix_push();
		gs_matrix_translate3f(lx, ly, 0.0f);
		gs_blend_state_push();
		gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
		if (ctx->fx_effect) {
			gs_effect_set_texture(ctx->fx_params.image, gl.body_texture);
			gs_effect_set_float(ctx->fx_params.layer_opacity, op);
			while (gs_effect_loop(ctx->fx_effect, "DrawPremul"))
				gs_draw_sprite(gl.body_texture, 0, gl.body_width, gl.body_height);
		} else {
			gs_effect_t *def = obs_get_base_effect(OBS_EFFECT_DEFAULT);
			gs_effect_set_texture(gs_effect_get_param_by_name(def, "image"), gl.body_texture);
			while (gs_effect_loop(def, "Draw"))
				gs_draw_sprite(gl.body_texture, 0, gl.body_width, gl.body_height);
		}
		gs_blend_state_pop();
		gs_matrix_pop();
	}

	for (auto &h : gl.headings)
		draw_heading_gpu(ctx, h, lx, ly, op);
}

// One piece of an animated layer: the rectangle [x0, x1) x [y0, y1) of the layer texture (texture px),
// drawn with its pose around its own center. ox, oy: where the texture's top-left sits in the source.
// The quad grows by the blur radius so the blur can spill out; the shader keeps the samples inside
// the piece, so neighbouring pieces never draw each other's pixels.
void draw_anim_piece(gs_effect_t *e, gs_texture_t *tex, uint32_t tw, uint32_t th, int x0, int y0, int x1, int y1,
		     const LayerPose &pose, float ox, float oy)
{
	if (pose.alpha <= 0.0f || pose.scale <= 0.0f || pose.reveal <= 0.0f || x1 <= x0 || y1 <= y0)
		return;
	const float cw = static_cast<float>(x1 - x0);
	const int pad = pose.blur > 0.5f ? static_cast<int>(std::ceil(pose.blur)) + 1 : 0;
	const int qx0 = std::max(0, x0 - pad), qy0 = std::max(0, y0 - pad);
	const int qx1 = std::min(static_cast<int>(tw), x1 + pad), qy1 = std::min(static_cast<int>(th), y1 + pad);
	if (qx1 <= qx0 || qy1 <= qy0)
		return;

	// The wipe runs over the piece, its soft edge entering and leaving it whole
	const float soft = std::max(std::min(24.0f, 0.5f * cw), 0.06f * cw);
	const float reveal_px = static_cast<float>(x0) - soft + pose.reveal * (cw + 2.0f * soft);

	vec2 size;
	vec2_set(&size, static_cast<float>(tw), static_cast<float>(th));
	vec4 cell;
	vec4_set(&cell, static_cast<float>(x0) / static_cast<float>(tw),
		 static_cast<float>(y0) / static_cast<float>(th), static_cast<float>(x1) / static_cast<float>(tw),
		 static_cast<float>(y1) / static_cast<float>(th));
	gs_effect_set_texture(gs_effect_get_param_by_name(e, "image"), tex);
	gs_effect_set_vec2(gs_effect_get_param_by_name(e, "tex_size"), &size);
	gs_effect_set_vec4(gs_effect_get_param_by_name(e, "cell"), &cell);
	gs_effect_set_float(gs_effect_get_param_by_name(e, "opacity"), std::clamp(pose.alpha, 0.0f, 1.0f));
	gs_effect_set_float(gs_effect_get_param_by_name(e, "reveal_px"), reveal_px);
	gs_effect_set_float(gs_effect_get_param_by_name(e, "soft_px"), soft);
	gs_effect_set_float(gs_effect_get_param_by_name(e, "blur_px"), pose.blur);

	const float cx = ox + static_cast<float>(x0 + x1) * 0.5f;
	const float cy = oy + static_cast<float>(y0 + y1) * 0.5f;
	gs_matrix_push();
	gs_matrix_translate3f(cx + pose.tx, cy + pose.ty, 0.0f);
	gs_matrix_scale3f(pose.scale, pose.scale, 1.0f);
	gs_matrix_translate3f(ox + static_cast<float>(qx0) - cx, oy + static_cast<float>(qy0) - cy, 0.0f);
	while (gs_effect_loop(e, "Draw"))
		gs_draw_sprite_subregion(tex, 0, static_cast<uint32_t>(qx0), static_cast<uint32_t>(qy0),
					 static_cast<uint32_t>(qx1 - qx0), static_cast<uint32_t>(qy1 - qy0));
	gs_matrix_pop();
}

// A layer in the middle of its entrance or exit. The layer is drawn as at rest into rt_anim (sized to
// everything it paints, glow padding of the headings included), and that texture is drawn in pieces
// (the whole layer, or each line, word or letter), each with its pose of the moment: moved and scaled
// around its center, faded, wiped and blurred.
void draw_layer_animated(MdfxSource *ctx, GpuLayer &gl, const Layer &layer, const LayerAnim &anim, bool entering,
			 double elapsed, float op)
{
	const float lx = static_cast<float>(layer.rect.x);
	const float ly = static_cast<float>(layer.rect.y);
	const AnimUnit unit = anim_effective_unit(anim);

	if (unit == AnimUnit::Layer) {
		const LayerPose pose = anim_pose(anim, entering, elapsed, layer.rect.width, layer.rect.height);
		if (pose.at_rest()) {
			draw_layer(ctx, gl, lx, ly, op);
			return;
		}
		if (pose.alpha <= 0.0f || pose.scale <= 0.0f || pose.reveal <= 0.0f)
			return;
		if (!ctx->anim_effect) {
			// No shader: at least the opacity and the movement
			gs_matrix_push();
			gs_matrix_translate3f(pose.tx, pose.ty, 0.0f);
			draw_layer(ctx, gl, lx, ly, op * pose.alpha);
			gs_matrix_pop();
			return;
		}
	} else if (!ctx->anim_effect) {
		// No shader, no pieces: the whole layer fades as the pieces would come in
		const LayerAnim fade{AnimKind::Fade, anim.duration, anim.delay};
		draw_layer(ctx, gl, lx, ly, op * anim_pose(fade, entering, elapsed, 1.0, 1.0).alpha);
		return;
	}

	// Bounds of what the layer paints, in layer px
	float x0 = 0.0f, y0 = 0.0f;
	float x1 = static_cast<float>(gl.body_width), y1 = static_cast<float>(gl.body_height);
	for (const auto &h : gl.headings) {
		if (!h.texture)
			continue;
		x0 = std::min(x0, static_cast<float>(h.draw_x));
		y0 = std::min(y0, static_cast<float>(h.draw_y));
		x1 = std::max(x1, static_cast<float>(h.draw_x) + static_cast<float>(h.tex_width));
		y1 = std::max(y1, static_cast<float>(h.draw_y) + static_cast<float>(h.tex_height));
	}
	const uint32_t w =
		static_cast<uint32_t>(std::clamp(std::ceil(x1 - x0), 0.0f, static_cast<float>(kMaxCanvasSize)));
	const uint32_t h =
		static_cast<uint32_t>(std::clamp(std::ceil(y1 - y0), 0.0f, static_cast<float>(kMaxCanvasSize)));
	if (w == 0 || h == 0)
		return;

	// The pieces and their poses; once every piece is at rest the layer draws as usual
	const std::vector<AnimRect> cells =
		anim_cells(gl.runs, unit, AnimRect{x0, y0, static_cast<float>(w), static_cast<float>(h)});
	std::vector<LayerPose> poses(cells.size());
	bool all_rest = true;
	for (size_t i = 0; i < cells.size(); ++i) {
		poses[i] = unit == AnimUnit::Layer
				   ? anim_pose(anim, entering, elapsed, layer.rect.width, layer.rect.height)
				   : anim_unit_pose(anim, entering, elapsed, i, cells.size(), cells[i].w, cells[i].h);
		all_rest = all_rest && poses[i].at_rest();
	}
	if (all_rest) {
		draw_layer(ctx, gl, lx, ly, op);
		return;
	}

	if (!gl.rt_anim)
		gl.rt_anim = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	if (!gl.rt_anim)
		return;

	gs_texrender_reset(gl.rt_anim);
	if (!gs_texrender_begin(gl.rt_anim, w, h))
		return;
	vec4 clear_col;
	vec4_zero(&clear_col);
	gs_clear(GS_CLEAR_COLOR, &clear_col, 0.0f, 0);
	// Source coordinates, so the layer draws exactly as at rest (live glass keeps its place too)
	gs_ortho(lx + x0, lx + x0 + static_cast<float>(w), ly + y0, ly + y0 + static_cast<float>(h), -100.0f, 100.0f);
	gs_matrix_push();
	gs_matrix_identity();
	draw_layer(ctx, gl, lx, ly, op);
	gs_matrix_pop();
	gs_texrender_end(gl.rt_anim);

	gs_texture_t *tex = gs_texrender_get_texture(gl.rt_anim);
	if (!tex)
		return;

	gs_blend_state_push();
	gs_blend_function(GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
	for (size_t i = 0; i < cells.size(); ++i) {
		// Borders rounded the same way on both sides of a cut: the pieces tile the texture exactly
		const AnimRect &c = cells[i];
		const int cx0 = static_cast<int>(std::lround(c.x - x0)), cy0 = static_cast<int>(std::lround(c.y - y0));
		const int cx1 = static_cast<int>(std::lround(c.x + c.w - x0));
		const int cy1 = static_cast<int>(std::lround(c.y + c.h - y0));
		draw_anim_piece(ctx->anim_effect, tex, w, h, cx0, cy0, cx1, cy1, poses[i], lx + x0, ly + y0);
	}
	gs_blend_state_pop();
}
// Migrates a legacy Hito 2/3 source (which had `markdown` instead of `mdfx_composition`) into a Composition.
Composition composition_from_settings(obs_data_t *settings)
{
	const char *json_cstr = obs_data_get_string(settings, "mdfx_composition");
	if (json_cstr && json_cstr[0] != '\0') {
		Composition parsed;
		if (parse_composition_json(json_cstr, parsed))
			return parsed;
	}

	const uint32_t w = std::clamp(static_cast<uint32_t>(obs_data_get_int(settings, "width")), 64u, kMaxCanvasSize);
	const uint32_t h = std::clamp(static_cast<uint32_t>(obs_data_get_int(settings, "height")), 64u, kMaxCanvasSize);
	const char *legacy_md = obs_data_get_string(settings, "markdown");
	if (legacy_md && legacy_md[0] != '\0') {
		Composition comp;
		comp.canvas_width = w;
		comp.canvas_height = h;
		Layer l;
		l.id = "layer-legacy";
		l.name = "Markdown";
		l.markdown = legacy_md;
		l.rect = {0.0, 0.0, static_cast<double>(w), static_cast<double>(h)};
		const char *font_cstr = obs_data_get_string(settings, "font_family");
		l.style.font_family = (font_cstr && font_cstr[0]) ? font_cstr : "Segoe UI";
		l.style.font_size = std::clamp(static_cast<int>(obs_data_get_int(settings, "font_size")), 8, 512);
		l.style.font_weight = std::clamp(static_cast<int>(obs_data_get_int(settings, "font_weight")), 100, 900);
		l.style.italic = obs_data_get_bool(settings, "font_italic");
		const auto col = static_cast<uint32_t>(obs_data_get_int(settings, "color"));
		l.style.foreground = col ? rgba_from_obs_color(col) : RgbaColor{255, 255, 255, 255};
		const double lh = obs_data_get_double(settings, "line_height");
		l.style.line_height = (lh >= 0.8 && lh <= 3.0) ? lh : 1.25;
		const char *align_cstr = obs_data_get_string(settings, "align");
		l.style.align = (align_cstr && align_cstr[0]) ? align_cstr : "left";
		comp.layers.push_back(std::move(l));
		return comp;
	}

	return default_composition(w, h);
}

const char *source_get_name(void *)
{
	return obs_module_text("Source.Name");
}

// Asks FontManager for catalog Google Fonts the composition uses but that are not cached yet
// (e.g. a scene collection imported from another PC). Until they arrive the renderer falls back to Segoe UI.
void request_missing_fonts(const Composition &comp)
{
	std::unordered_set<std::string> asked;
	for (const auto &l : comp.layers) {
		const std::string &family = l.style.font_family;
		if (asked.count(family) || !fonts::find_catalog_font(family) || fonts::has_family(family))
			continue;
		asked.insert(family);
		fonts::request_family(family);
	}
}

void source_update(void *data, obs_data_t *settings)
{
	auto *ctx = static_cast<MdfxSource *>(data);
	Composition next = composition_from_settings(settings);
	request_missing_fonts(next);

	std::vector<LayerRenderRequest> jobs_to_submit;
	std::vector<std::string> layers_to_cancel;

	{
		std::lock_guard<std::mutex> lock(ctx->state_mutex);

		// New fonts were registered since the last render: every layer has to be drawn again,
		// because its font name did not change but the font behind it did.
		const uint64_t epoch = fonts::font_epoch();
		if (epoch != ctx->font_epoch) {
			ctx->font_epoch = epoch;
			ctx->render_keys.clear();
		}

		std::unordered_set<std::string> alive_ids;
		alive_ids.reserve(next.layers.size());

		for (const auto &l : next.layers) {
			alive_ids.insert(l.id);
			const uint32_t rw = static_cast<uint32_t>(
				std::clamp(std::lround(l.rect.width), 16l, static_cast<long>(kMaxCanvasSize)));
			const uint32_t rh = static_cast<uint32_t>(
				std::clamp(std::lround(l.rect.height), 16l, static_cast<long>(kMaxCanvasSize)));

			auto it = ctx->render_keys.find(l.id);
			const bool needs_render = (it == ctx->render_keys.end()) || it->second.width != rw ||
						  it->second.height != rh || it->second.markdown != l.markdown ||
						  it->second.style != l.style;

			if (needs_render) {
				const uint64_t gen = ctx->next_generation++;
				ctx->render_keys[l.id] = LayerRenderKey{rw, rh, l.markdown, l.style, gen};

				LayerRenderRequest req;
				req.layer_id = l.id;
				req.generation = gen;
				req.width = rw;
				req.height = rh;
				req.markdown = l.markdown;
				req.style = l.style;
				jobs_to_submit.push_back(std::move(req));
			}
		}

		for (auto it = ctx->render_keys.begin(); it != ctx->render_keys.end();) {
			if (alive_ids.find(it->first) == alive_ids.end()) {
				layers_to_cancel.push_back(it->first);
				it = ctx->render_keys.erase(it);
			} else {
				++it;
			}
		}

		double in_total = 0.0, out_total = 0.0;
		for (const auto &l : next.layers) {
			in_total = std::max(in_total, l.anim_in.end());
			out_total = std::max(out_total, l.anim_out.end());
		}
		{
			std::lock_guard<std::mutex> anim_lock(ctx->anim_mutex);
			ctx->anim_in_total = in_total;
			ctx->anim_out_total = out_total;
		}

		ctx->comp = std::move(next);
	}

	for (const auto &id : layers_to_cancel)
		ctx->worker.cancel_layer(id);
	for (auto &job : jobs_to_submit)
		ctx->worker.submit(std::move(job));
}

void *source_create(obs_data_t *settings, obs_source_t *source)
{
	auto *ctx = new MdfxSource();
	ctx->source = source;

	// Ensure newly created sources always persist a valid `mdfx_composition` JSON
	const char *existing = obs_data_get_string(settings, "mdfx_composition");
	if (!existing || existing[0] == '\0') {
		Composition initial = composition_from_settings(settings);
		obs_data_set_string(settings, "mdfx_composition", serialize_composition_json(initial).c_str());
	}

	obs_enter_graphics();
	load_fx_effect(ctx);
	load_anim_effect(ctx);
	ctx->scene_rt = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	obs_leave_graphics();

	ctx->hotkey_in =
		obs_hotkey_register_source(source, "mdfx.anim_in", obs_module_text("Anim.HotkeyIn"), hotkey_in, ctx);
	ctx->hotkey_out =
		obs_hotkey_register_source(source, "mdfx.anim_out", obs_module_text("Anim.HotkeyOut"), hotkey_out, ctx);

	ctx->worker.start();
	source_update(ctx, settings);
	return ctx;
}

void source_destroy(void *data)
{
	auto *ctx = static_cast<MdfxSource *>(data);
	obs_hotkey_unregister(ctx->hotkey_in);
	obs_hotkey_unregister(ctx->hotkey_out);
	ctx->worker.stop();

	obs_enter_graphics();
	for (auto &[_, gl] : ctx->gpu_layers)
		destroy_gpu_layer(gl);
	ctx->gpu_layers.clear();
	if (ctx->fx_effect) {
		gs_effect_destroy(ctx->fx_effect);
		ctx->fx_effect = nullptr;
	}
	if (ctx->trace_effect) {
		gs_effect_destroy(ctx->trace_effect);
		ctx->trace_effect = nullptr;
	}
	if (ctx->anim_effect) {
		gs_effect_destroy(ctx->anim_effect);
		ctx->anim_effect = nullptr;
	}
	gs_texrender_destroy(ctx->scene_rt);
	ctx->scene_rt = nullptr;
	gs_texrender_destroy(ctx->canvas_rt);
	ctx->canvas_rt = nullptr;
	obs_leave_graphics();
	obs_weak_source_release(ctx->scene_weak);
	ctx->scene_weak = nullptr;

	delete ctx;
}

uint32_t source_get_width(void *data)
{
	auto *ctx = static_cast<MdfxSource *>(data);
	std::lock_guard<std::mutex> lock(ctx->state_mutex);
	return ctx->comp.canvas_width;
}

uint32_t source_get_height(void *data)
{
	auto *ctx = static_cast<MdfxSource *>(data);
	std::lock_guard<std::mutex> lock(ctx->state_mutex);
	return ctx->comp.canvas_height;
}

void source_get_defaults(obs_data_t *settings)
{
	obs_data_set_default_int(settings, "width", kDefaultWidth);
	obs_data_set_default_int(settings, "height", kDefaultHeight);
	obs_data_set_default_string(
		settings, "mdfx_composition",
		serialize_composition_json(default_composition(kDefaultWidth, kDefaultHeight)).c_str());
}

obs_properties_t *source_get_properties(void *)
{
	obs_properties_t *props = obs_properties_create();
	obs_properties_add_text(props, "mdfx_hint", obs_module_text("Source.UseDockHint"), OBS_TEXT_INFO);
	obs_properties_add_text(props, "mdfx_composition", obs_module_text("Source.CompositionJson"),
				OBS_TEXT_MULTILINE);
	return props;
}

// Re-renders every layer when FontManager registered new font files (checked once per frame).
void rerender_if_fonts_changed(MdfxSource *ctx)
{
	const uint64_t epoch = fonts::font_epoch();
	std::vector<LayerRenderRequest> jobs;
	{
		std::lock_guard<std::mutex> lock(ctx->state_mutex);
		if (epoch == ctx->font_epoch)
			return;
		ctx->font_epoch = epoch;
		for (const auto &l : ctx->comp.layers) {
			auto it = ctx->render_keys.find(l.id);
			if (it == ctx->render_keys.end())
				continue;
			LayerRenderKey &key = it->second;
			key.generation = ctx->next_generation++;

			LayerRenderRequest req;
			req.layer_id = l.id;
			req.generation = key.generation;
			req.width = key.width;
			req.height = key.height;
			req.markdown = key.markdown;
			req.style = key.style;
			jobs.push_back(std::move(req));
		}
	}
	for (auto &job : jobs)
		ctx->worker.submit(std::move(job));
}

void source_video_tick(void *data, float seconds)
{
	auto *ctx = static_cast<MdfxSource *>(data);
	rerender_if_fonts_changed(ctx);

	for (auto &[_, gl] : ctx->gpu_layers) {
		for (auto &h : gl.headings) {
			if (h.fx.color_fx == ColorFx::Gradient && h.fx.flow != 0.0f)
				h.flow_cycles = std::fmod(h.flow_cycles + seconds * h.fx.flow, 1000.0f);
			if (h.fx.speed > 0.0f) {
				h.time_cycles += seconds * h.fx.speed;
				if (h.time_cycles >= 1000.0f)
					h.time_cycles = std::fmod(h.time_cycles, 1000.0f);
			}
		}
	}

	tick_glass(ctx);
	tick_anim(ctx, seconds);
}

void source_video_render(void *data, gs_effect_t *)
{
	auto *ctx = static_cast<MdfxSource *>(data);

	// Inside our own capture of the scene (live glass): the source is not part of its background
	if (ctx->capturing)
		return;
	begin_glass_frame(ctx);

	// Snapshot active composition & expected generations quickly under lock
	Composition comp_snapshot;
	std::unordered_map<std::string, uint64_t> expected_gens;
	{
		std::lock_guard<std::mutex> lock(ctx->state_mutex);
		comp_snapshot = ctx->comp;
		for (const auto &[id, key] : ctx->render_keys)
			expected_gens[id] = key.generation;
	}

	// Remove GPU textures for deleted layers
	for (auto it = ctx->gpu_layers.begin(); it != ctx->gpu_layers.end();) {
		if (expected_gens.find(it->first) == expected_gens.end()) {
			destroy_gpu_layer(it->second);
			it = ctx->gpu_layers.erase(it);
		} else {
			++it;
		}
	}

	// Drain newly rasterized layers from worker thread and upload to GPU
	auto results = ctx->worker.take_results();
	for (auto &res : results) {
		auto gen_it = expected_gens.find(res.layer_id);
		if (gen_it == expected_gens.end())
			continue; // layer deleted while rendering

		auto &gl = ctx->gpu_layers[res.layer_id];
		if (res.generation < gl.expected_generation)
			continue; // stale result
		gl.expected_generation = res.generation;

		upload_bgra_texture(gl.body_texture, gl.body_width, gl.body_height, res.output.body);
		gl.runs = std::move(res.output.runs);

		std::unordered_map<int, std::pair<float, float>> prev_time; // time_cycles, flow_cycles
		for (const auto &old_h : gl.headings)
			prev_time[old_h.fx_id] = {old_h.time_cycles, old_h.flow_cycles};

		const auto &src_headings = res.output.headings;
		while (gl.headings.size() > src_headings.size()) {
			destroy_gpu_heading(gl.headings.back());
			gl.headings.pop_back();
		}
		if (gl.headings.size() < src_headings.size())
			gl.headings.resize(src_headings.size());

		for (size_t i = 0; i < src_headings.size(); ++i) {
			const auto &src = src_headings[i];
			auto &dst = gl.headings[i];
			dst.fx_id = src.fx_id;
			dst.draw_x = src.draw_x;
			dst.draw_y = src.draw_y;
			dst.content_x = src.content_x;
			dst.content_y = src.content_y;
			dst.content_w = src.content_w;
			dst.content_h = src.content_h;
			dst.ink_x = src.ink_x;
			dst.ink_y = src.ink_y;
			dst.ink_w = src.ink_w;
			dst.ink_h = src.ink_h;
			dst.ink_r = src.ink_r;
			dst.ink_g = src.ink_g;
			dst.ink_b = src.ink_b;
			dst.fx = src.fx;

			auto pit = prev_time.find(src.fx_id);
			dst.time_cycles = (pit != prev_time.end()) ? pit->second.first : 0.0f;
			dst.flow_cycles = (pit != prev_time.end()) ? pit->second.second : 0.0f;

			upload_bgra_texture(dst.texture, dst.tex_width, dst.tex_height, src.bitmap);
			upload_trace(dst, src);

			if (!dst.fx.needs_composite()) {
				if (dst.rt_fx) {
					gs_texrender_destroy(dst.rt_fx);
					dst.rt_fx = nullptr;
				}
				if (dst.rt_blur) {
					gs_texrender_destroy(dst.rt_blur);
					dst.rt_blur = nullptr;
				}
			}
		}
	}

	// After an exit (hotkey) nothing is drawn until the next entrance
	const AnimFrame anim = anim_frame(ctx);
	if (anim.phase == AnimPhase::Gone)
		return;

	const bool converted = canvas_begin(&ctx->canvas_rt, comp_snapshot.canvas_width, comp_snapshot.canvas_height);
	// On an HDR canvas OBS calls this with blending turned off: without this, each layer erased the
	// ones under it and the background
	gs_blend_state_push();
	gs_enable_blending(true);

	// Optional solid canvas background
	if (comp_snapshot.background.a > 0) {
		gs_effect_t *solid = obs_get_base_effect(OBS_EFFECT_SOLID);
		gs_eparam_t *color_param = gs_effect_get_param_by_name(solid, "color");
		vec4 bg;
		vec4_set(&bg, static_cast<float>(comp_snapshot.background.r) / 255.0f,
			 static_cast<float>(comp_snapshot.background.g) / 255.0f,
			 static_cast<float>(comp_snapshot.background.b) / 255.0f,
			 static_cast<float>(comp_snapshot.background.a) / 255.0f);
		gs_effect_set_vec4(color_param, &bg);
		gs_blend_state_push();
		gs_blend_function_separate(GS_BLEND_SRCALPHA, GS_BLEND_INVSRCALPHA, GS_BLEND_ONE, GS_BLEND_INVSRCALPHA);
		while (gs_effect_loop(solid, "Solid"))
			gs_draw_sprite(nullptr, 0, comp_snapshot.canvas_width, comp_snapshot.canvas_height);
		gs_blend_state_pop();
	}

	// Draw layers in z-order (bottom to top)
	for (const auto &layer : comp_snapshot.layers) {
		if (!effective_visible(comp_snapshot, layer) || layer.opacity <= 0.001)
			continue;

		auto it = ctx->gpu_layers.find(layer.id);
		if (it == ctx->gpu_layers.end())
			continue;

		auto &gl = it->second;
		const float lx = static_cast<float>(layer.rect.x);
		const float ly = static_cast<float>(layer.rect.y);
		const float op = static_cast<float>(std::clamp(layer.opacity, 0.0, 1.0));

		if (anim.phase == AnimPhase::Entering && layer.anim_in.active())
			draw_layer_animated(ctx, gl, layer, layer.anim_in, true, anim.elapsed, op);
		else if (anim.phase == AnimPhase::Leaving && layer.anim_out.active())
			draw_layer_animated(ctx, gl, layer, layer.anim_out, false, anim.elapsed, op);
		else
			draw_layer(ctx, gl, lx, ly, op);
	}

	gs_blend_state_pop();
	if (converted)
		canvas_end(ctx->canvas_rt);
}

} // namespace

void register_source()
{
	obs_source_info info = {};
	info.id = "mdfx_source";
	info.type = OBS_SOURCE_TYPE_INPUT;
	info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW;
	info.get_name = source_get_name;
	info.create = source_create;
	info.destroy = source_destroy;
	info.get_width = source_get_width;
	info.get_height = source_get_height;
	info.get_defaults = source_get_defaults;
	info.get_properties = source_get_properties;
	info.update = source_update;
	info.video_tick = source_video_tick;
	info.video_render = source_video_render;
	info.activate = source_activate;
	info.deactivate = source_deactivate;

	obs_register_source(&info);
}

bool anim_play_in(obs_source_t *source)
{
	MdfxSource *ctx = mdfx_data(source);
	if (!ctx)
		return false;
	play_in(ctx);
	return true;
}

bool anim_play_out(obs_source_t *source)
{
	MdfxSource *ctx = mdfx_data(source);
	if (!ctx)
		return false;
	play_out(ctx);
	return true;
}

bool anim_status(obs_source_t *source, AnimStatus &status, float &progress)
{
	MdfxSource *ctx = mdfx_data(source);
	if (!ctx)
		return false;
	std::lock_guard<std::mutex> lock(ctx->anim_mutex);
	progress = 1.0f;
	switch (ctx->anim_phase) {
	case AnimPhase::Entering:
		status = AnimStatus::Entering;
		if (ctx->anim_in_total > 0.0)
			progress = static_cast<float>(std::clamp(ctx->anim_clock / ctx->anim_in_total, 0.0, 1.0));
		break;
	case AnimPhase::Leaving:
		status = AnimStatus::Leaving;
		if (ctx->anim_driven)
			progress = ctx->anim_t;
		else if (ctx->anim_out_total > 0.0)
			progress = static_cast<float>(std::clamp(ctx->anim_clock / ctx->anim_out_total, 0.0, 1.0));
		break;
	case AnimPhase::Gone:
		status = AnimStatus::Gone;
		break;
	default:
		status = AnimStatus::Rest;
		break;
	}
	return true;
}

bool anim_reset(obs_source_t *source)
{
	MdfxSource *ctx = mdfx_data(source);
	if (!ctx)
		return false;
	std::lock_guard<std::mutex> lock(ctx->anim_mutex);
	ctx->anim_phase = AnimPhase::Rest;
	ctx->anim_driven = false;
	return true;
}

bool anim_ready(obs_source_t *source)
{
	MdfxSource *ctx = mdfx_data(source);
	if (!ctx)
		return false;
	{
		std::lock_guard<std::mutex> lock(ctx->state_mutex);
		// Before its first tick the source re-renders for the fonts; and every layer must be submitted
		if (ctx->font_epoch != fonts::font_epoch() || ctx->render_keys.size() < ctx->comp.layers.size())
			return false;
	}
	return ctx->worker.idle();
}

bool anim_drive_out(obs_source_t *source, float t)
{
	MdfxSource *ctx = mdfx_data(source);
	if (!ctx)
		return false;
	std::lock_guard<std::mutex> lock(ctx->anim_mutex);
	// Already gone (its exit played, and now it is being hidden with this transition): stays empty
	if (ctx->anim_phase == AnimPhase::Gone)
		return true;
	ctx->anim_phase = AnimPhase::Leaving;
	ctx->anim_driven = true;
	ctx->anim_t = std::clamp(t, 0.0f, 1.0f);
	ctx->anim_driven_ns = os_gettime_ns();
	return true;
}

} // namespace mdfx
