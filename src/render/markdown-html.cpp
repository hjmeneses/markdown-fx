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

#include "markdown-html.hpp"

#include <md4c-html.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <sstream>

namespace mdfx {
namespace {

bool is_ascii_space(char c)
{
	return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

std::string trim(const std::string &s)
{
	size_t b = 0;
	while (b < s.size() && is_ascii_space(s[b]))
		++b;
	size_t e = s.size();
	while (e > b && is_ascii_space(s[e - 1]))
		--e;
	return s.substr(b, e - b);
}

std::string css_rgba(const RgbaColor &c)
{
	char buf[64];
	std::snprintf(buf, sizeof(buf), "rgba(%u,%u,%u,%.3f)", static_cast<unsigned>(c.r), static_cast<unsigned>(c.g),
		      static_cast<unsigned>(c.b), static_cast<double>(c.a) / 255.0);
	return buf;
}

std::string sanitize_css_font(const std::string &family)
{
	std::string out;
	out.reserve(family.size());
	for (char c : family) {
		if (c == '"' || c == '\'' || c == ';' || c == '{' || c == '}' || c == '<' || c == '>' || c == '\n' ||
		    c == '\r')
			continue;
		out.push_back(c);
	}
	std::string t = trim(out);
	return t.empty() ? "Segoe UI" : t;
}

std::string sanitize_align(const std::string &align)
{
	if (align == "center" || align == "right" || align == "justify")
		return align;
	return "left";
}

// Parses a trailing `{key=value ...}` annotation on an ATX heading line, matching obs-markdown-fx/md.js.
bool parse_heading_annotation(const std::string &text, std::string &clean_text,
			      std::map<std::string, std::string> &attrs)
{
	size_t end = text.size();
	while (end > 0 && is_ascii_space(text[end - 1]))
		--end;
	if (end == 0 || text[end - 1] != '}')
		return false;

	size_t open = text.rfind('{', end - 1);
	if (open == std::string::npos || open == 0)
		return false;

	if (!is_ascii_space(text[open - 1]))
		return false;
	size_t ws_start = open;
	while (ws_start > 0 && is_ascii_space(text[ws_start - 1]))
		--ws_start;
	if (ws_start > 0 && text[ws_start - 1] == '\\')
		return false;

	std::string body = trim(text.substr(open + 1, end - 1 - (open + 1)));
	if (body.empty() || body.find('{') != std::string::npos || body.find('}') != std::string::npos)
		return false;

	size_t i = 0;
	auto is_key_char = [](char c) {
		return (c >= 'a' && c <= 'z') || c == '_';
	};
	while (i < body.size() && is_key_char(body[i]))
		++i;
	if (i == 0)
		return false;
	while (i < body.size() && is_ascii_space(body[i]))
		++i;
	if (i >= body.size() || body[i] != '=')
		return false;

	std::map<std::string, std::string> parsed;
	size_t pos = 0;
	while (pos < body.size()) {
		while (pos < body.size() && is_ascii_space(body[pos]))
			++pos;
		if (pos >= body.size())
			break;

		size_t key_start = pos;
		while (pos < body.size() && is_key_char(body[pos]))
			++pos;
		std::string key = body.substr(key_start, pos - key_start);

		size_t eq_pos = pos;
		while (eq_pos < body.size() && is_ascii_space(body[eq_pos]))
			++eq_pos;
		if (key.empty() || eq_pos >= body.size() || body[eq_pos] != '=') {
			while (pos < body.size() && !is_ascii_space(body[pos]))
				++pos;
			continue;
		}
		pos = eq_pos + 1;
		while (pos < body.size() && is_ascii_space(body[pos]))
			++pos;

		std::string value;
		if (pos < body.size() && body[pos] == '"') {
			++pos;
			size_t val_start = pos;
			while (pos < body.size() && body[pos] != '"')
				++pos;
			value = body.substr(val_start, pos - val_start);
			if (pos < body.size() && body[pos] == '"')
				++pos;
		} else {
			size_t val_start = pos;
			while (pos < body.size() && !is_ascii_space(body[pos]) && body[pos] != '"')
				++pos;
			value = body.substr(val_start, pos - val_start);
		}
		parsed[key] = value;
	}

	if (parsed.empty())
		return false;

	clean_text = text.substr(0, ws_start);
	attrs = std::move(parsed);
	return true;
}

std::string make_sentinel(int fx_id)
{
	return "MDFXFXSENTINEL" + std::to_string(fx_id) + "END";
}

// Strips trailing {fx=...} from ATX headings outside fenced code blocks, validates FX,
// and injects an internal sentinel right inside each active FX heading so MD4C's output
// can be tagged accurately regardless of nesting or setext headings.
std::string preprocess_headings(const std::string &markdown, std::vector<HeadingAnnotation> &headings)
{
	std::string out;
	out.reserve(markdown.size() + 64);

	bool in_fence = false;
	char fence_char = '\0';
	size_t fence_len = 0;

	int next_fx_id = 0;
	int line_num = 0;
	size_t pos = 0;
	while (pos <= markdown.size()) {
		size_t nl = markdown.find('\n', pos);
		bool has_nl = (nl != std::string::npos);
		std::string line = has_nl ? markdown.substr(pos, nl - pos) : markdown.substr(pos);
		if (!line.empty() && line.back() == '\r')
			line.pop_back();

		size_t lead = 0;
		while (lead < line.size() && lead < 3 && line[lead] == ' ')
			++lead;

		if (lead < line.size() && (line[lead] == '`' || line[lead] == '~')) {
			char fc = line[lead];
			size_t k = lead;
			while (k < line.size() && line[k] == fc)
				++k;
			size_t run = k - lead;
			if (run >= 3) {
				if (!in_fence) {
					in_fence = true;
					fence_char = fc;
					fence_len = run;
				} else if (fc == fence_char && run >= fence_len && trim(line.substr(k)).empty()) {
					in_fence = false;
				}
			}
		}

		if (!in_fence && lead < line.size() && line[lead] == '#') {
			size_t h = lead;
			while (h < line.size() && line[h] == '#' && (h - lead) < 6)
				++h;
			int level = static_cast<int>(h - lead);
			if (h < line.size() && (line[h] == ' ' || line[h] == '\t')) {
				size_t content_start = h;
				while (content_start < line.size() &&
				       (line[content_start] == ' ' || line[content_start] == '\t'))
					++content_start;
				std::string raw_text = line.substr(content_start);
				std::string clean_text;
				std::map<std::string, std::string> attrs;
				if (parse_heading_annotation(raw_text, clean_text, attrs)) {
					FxValidationResult val = validate_fx_attrs(attrs);
					HeadingAnnotation ann;
					ann.line = line_num;
					ann.level = level;
					ann.text = clean_text;
					ann.attrs = std::move(attrs);
					ann.fx = val.config;
					ann.diags = std::move(val.diags);
					if (ann.fx.active()) {
						ann.fx_id = next_fx_id++;
						line = line.substr(0, content_start) + make_sentinel(ann.fx_id) +
						       clean_text;
					} else {
						line = line.substr(0, content_start) + clean_text;
					}
					headings.push_back(std::move(ann));
				}
			}
		}

		out += line;
		if (has_nl)
			out.push_back('\n');

		if (!has_nl)
			break;
		pos = nl + 1;
		++line_num;
	}

	return out;
}

void md4c_output_cb(const MD_CHAR *text, MD_SIZE size, void *userdata)
{
	auto *out = static_cast<std::string *>(userdata);
	out->append(text, size);
}

void replace_all(std::string &s, const std::string &from, const std::string &to)
{
	size_t pos = 0;
	while ((pos = s.find(from, pos)) != std::string::npos) {
		s.replace(pos, from.size(), to);
		pos += to.size();
	}
}

void postprocess_task_checkboxes(std::string &body)
{
	replace_all(body, "<input type=\"checkbox\" class=\"task-list-item-checkbox\" disabled checked>",
		    "<span class=\"md-check md-check-on\">&#x2611;</span> ");
	replace_all(body, "<input type=\"checkbox\" class=\"task-list-item-checkbox\" disabled>",
		    "<span class=\"md-check\">&#x2610;</span> ");
}

void postprocess_fx_headings(std::string &body, const std::vector<HeadingAnnotation> &headings)
{
	for (const auto &ann : headings) {
		if (ann.fx_id < 0)
			continue;
		const std::string tag_open = "<h" + std::to_string(ann.level) + ">";
		const std::string needle = tag_open + make_sentinel(ann.fx_id);
		const std::string replacement = "<h" + std::to_string(ann.level) + " class=\"mdfx-fx mdfx-fx-" +
						std::to_string(ann.fx_id) + "\">";
		size_t pos = body.find(needle);
		if (pos != std::string::npos) {
			body.replace(pos, needle.size(), replacement);
		} else {
			// Fallback: strip sentinel if MD4C did not emit the expected heading tag
			replace_all(body, make_sentinel(ann.fx_id), "");
		}
	}
}

} // namespace

MarkdownDocument build_markdown_html(const std::string &markdown, const LayerStyle &style, uint32_t width,
				     uint32_t height)
{
	MarkdownDocument result;
	const std::string cleaned = preprocess_headings(markdown, result.headings);

	std::string body_html;
	body_html.reserve(cleaned.size() * 2 + 64);

	const unsigned parser_flags = MD_DIALECT_GITHUB | MD_FLAG_NOHTML;
	const unsigned render_flags = MD_HTML_FLAG_SKIP_UTF8_BOM;
	if (!cleaned.empty()) {
		md_html(cleaned.data(), static_cast<MD_SIZE>(cleaned.size()), md4c_output_cb, &body_html, parser_flags,
			render_flags);
		postprocess_task_checkboxes(body_html);
		postprocess_fx_headings(body_html, result.headings);
	}

	const std::string font = sanitize_css_font(style.font_family);
	const int font_size = std::clamp(style.font_size, 8, 512);
	const int font_weight = std::clamp(style.font_weight, 100, 900);
	const double line_height = std::clamp(style.line_height, 0.8, 3.0);
	const std::string color = css_rgba(style.foreground);
	const std::string align = sanitize_align(style.align);

	std::ostringstream oss;
	oss << "<!DOCTYPE html><html><head><meta charset=\"utf-8\"><style>\n"
	    << "html,body{margin:0;padding:0;background:transparent;width:" << width << "px;height:" << height
	    << "px;}\n"
	    << ".mdfx-layer{"
	    << "box-sizing:border-box;width:" << width << "px;height:" << height << "px;"
	    << "font-family:\"" << font << "\",\"Segoe UI\",sans-serif;"
	    << "font-size:" << font_size << "px;"
	    << "font-weight:" << font_weight << ";"
	    << "font-style:" << (style.italic ? "italic" : "normal") << ";"
	    << "color:" << color << ";"
	    << "line-height:" << line_height << ";"
	    << "text-align:" << align << ";"
	    << "}\n"
	    << ".mdfx-layer h1{font-size:2em;margin:0.3em 0;font-weight:800;}\n"
	    << ".mdfx-layer h2{font-size:1.5em;margin:0.35em 0;font-weight:700;}\n"
	    << ".mdfx-layer h3{font-size:1.25em;margin:0.4em 0;font-weight:700;}\n"
	    << ".mdfx-layer h4,.mdfx-layer h5,.mdfx-layer h6{font-size:1em;margin:0.5em 0;font-weight:700;}\n"
	    << ".mdfx-layer p{margin:0.5em 0;}\n"
	    << ".mdfx-layer ul,.mdfx-layer ol{margin:0.4em 0;padding-left:1.4em;}\n"
	    << ".mdfx-layer li{margin:0.15em 0;}\n"
	    << ".mdfx-layer li.task-list-item{list-style-type:none;margin-left:-1.2em;}\n"
	    << ".mdfx-layer .md-check{margin-right:0.25em;}\n"
	    << ".mdfx-layer blockquote{margin:0.5em 0;padding-left:0.8em;border-left:4px solid " << color << ";}\n"
	    << ".mdfx-layer code{font-family:\"Cascadia Code\",Consolas,monospace;font-size:0.9em;"
	    << "background-color:rgba(255,255,255,0.14);padding:2px 6px;border-radius:4px;}\n"
	    << ".mdfx-layer pre{margin:0.5em 0;padding:10px 14px;background-color:rgba(0,0,0,0.40);"
	    << "border-radius:6px;white-space:pre-wrap;}\n"
	    << ".mdfx-layer pre code{background-color:transparent;padding:0;border-radius:0;}\n"
	    // litehtml's master.css sets table{font-size:medium;font-weight:normal;font-style:normal} (the
	    // quirks-mode rule of old browsers): without inherit, tables ignore the layer's text size
	    << ".mdfx-layer table{border-collapse:collapse;margin:0.5em 0;"
	    << "font-size:inherit;font-weight:inherit;font-style:inherit;}\n"
	    << ".mdfx-layer th,.mdfx-layer td{padding:6px 14px;border-bottom:1px solid rgba(255,255,255,0.35);}\n"
	    << ".mdfx-layer th{font-weight:700;border-bottom:2px solid rgba(255,255,255,0.55);}\n"
	    << ".mdfx-layer hr{border:0;border-top:2px solid rgba(255,255,255,0.45);margin:0.8em 0;}\n"
	    << ".mdfx-layer a{color:" << color << ";text-decoration:underline;}\n"
	    << "</style></head><body><div class=\"mdfx-layer\">" << body_html << "</div></body></html>";

	result.html = oss.str();
	return result;
}

} // namespace mdfx
