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

#include "html-rasterizer.hpp"
#include "layer-style.hpp"
#include "markdown-html.hpp"

#include <condition_variable>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace mdfx {

struct RenderResult {
	std::string layer_id;
	uint64_t generation = 0;
	LayeredRenderOutput output;
	std::vector<HeadingAnnotation> annotations;
};

// Dedicated background render thread: sleeps on condition_variable (0% CPU at idle),
// coalesces rapid updates per layer_id, and hands off completed BGRA bitmaps to the OBS video thread.
class RenderWorker {
public:
	RenderWorker();
	~RenderWorker();

	RenderWorker(const RenderWorker &) = delete;
	RenderWorker &operator=(const RenderWorker &) = delete;

	void start();
	void stop();

	void submit(LayerRenderRequest request);
	void cancel_layer(const std::string &layer_id);
	std::vector<RenderResult> take_results();
	// Nothing queued and nothing being rasterized: every submitted layer has its result
	bool idle();

private:
	void run();

	std::mutex mutex_;
	std::condition_variable cv_;
	std::unordered_map<std::string, LayerRenderRequest> pending_;
	std::deque<std::string> queue_;
	std::vector<RenderResult> ready_;
	bool stopping_ = false;
	bool busy_ = false;
	std::thread thread_;
};

} // namespace mdfx
