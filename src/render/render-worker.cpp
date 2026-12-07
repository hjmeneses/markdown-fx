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

#include "render-worker.hpp"

#include <obs-module.h>
#include <plugin-support.h>

#include <utility>

namespace mdfx {

RenderWorker::RenderWorker() = default;

RenderWorker::~RenderWorker()
{
	stop();
}

void RenderWorker::start()
{
	std::lock_guard<std::mutex> lock(mutex_);
	if (thread_.joinable())
		return;
	stopping_ = false;
	thread_ = std::thread(&RenderWorker::run, this);
}

void RenderWorker::stop()
{
	{
		std::lock_guard<std::mutex> lock(mutex_);
		stopping_ = true;
		pending_.clear();
		queue_.clear();
		ready_.clear();
	}
	cv_.notify_all();
	if (thread_.joinable())
		thread_.join();
}

void RenderWorker::submit(LayerRenderRequest request)
{
	{
		std::lock_guard<std::mutex> lock(mutex_);
		if (stopping_)
			return;
		const std::string id = request.layer_id;
		const bool already_queued = (pending_.find(id) != pending_.end());
		pending_[id] = std::move(request);
		if (!already_queued)
			queue_.push_back(id);
	}
	cv_.notify_one();
}

void RenderWorker::cancel_layer(const std::string &layer_id)
{
	std::lock_guard<std::mutex> lock(mutex_);
	pending_.erase(layer_id);
}

std::vector<RenderResult> RenderWorker::take_results()
{
	std::lock_guard<std::mutex> lock(mutex_);
	std::vector<RenderResult> out;
	out.swap(ready_);
	return out;
}

bool RenderWorker::idle()
{
	std::lock_guard<std::mutex> lock(mutex_);
	return pending_.empty() && !busy_;
}

void RenderWorker::run()
{
	HtmlRasterizer rasterizer;
	if (!rasterizer.initialize()) {
		obs_log(LOG_ERROR, "RenderWorker failed to initialize Direct2D/DirectWrite rasterizer");
		return;
	}

	for (;;) {
		LayerRenderRequest job;
		{
			std::unique_lock<std::mutex> lock(mutex_);
			busy_ = false; // the previous job is done (its result, if any, is in ready_)
			cv_.wait(lock, [this] { return stopping_ || !pending_.empty(); });
			if (stopping_)
				break;

			bool found = false;
			while (!queue_.empty()) {
				std::string next_id = std::move(queue_.front());
				queue_.pop_front();
				auto it = pending_.find(next_id);
				if (it != pending_.end()) {
					job = std::move(it->second);
					pending_.erase(it);
					found = true;
					busy_ = true;
					break;
				}
			}
			if (!found)
				continue;
		}

		// An exception escaping this thread calls std::terminate and takes OBS down with it.
		MarkdownDocument doc;
		LayeredRenderOutput layered;
		bool ok = false;
		try {
			doc = build_markdown_html(job.markdown, job.style, job.width, job.height);
			ok = rasterizer.render_layered(doc, job.width, job.height, layered);
		} catch (const std::exception &e) {
			obs_log(LOG_ERROR, "RenderWorker exception on layer '%s': %s", job.layer_id.c_str(), e.what());
		} catch (...) {
			obs_log(LOG_ERROR, "RenderWorker unknown exception on layer '%s'", job.layer_id.c_str());
		}
		if (!ok) {
			obs_log(LOG_WARNING, "RenderWorker failed to rasterize layer '%s' (%ux%u)",
				job.layer_id.c_str(), job.width, job.height);
			continue;
		}

		RenderResult res;
		res.layer_id = job.layer_id;
		res.generation = job.generation;
		res.output = std::move(layered);
		res.annotations = std::move(doc.headings);

		{
			std::lock_guard<std::mutex> lock(mutex_);
			if (!stopping_) {
				// Coalesce completed results per layer_id if multiple finished before video_render drained
				bool replaced = false;
				for (auto &existing : ready_) {
					if (existing.layer_id == res.layer_id) {
						existing = std::move(res);
						replaced = true;
						break;
					}
				}
				if (!replaced)
					ready_.push_back(std::move(res));
			}
		}
	}

	rasterizer.shutdown();
}

} // namespace mdfx
