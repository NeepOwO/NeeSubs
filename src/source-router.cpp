/*
OBS Virtual Mic
Copyright (C) 2026 OBS Virtual Mic contributors

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
*/

#include "source-router.hpp"
#include "constants.hpp"
#include "plugin-support.h"

#include <obs-module.h>
#include <media-io/audio-io.h>

namespace {

bool SourceHasAudio(obs_source_t *source)
{
	if (!source || obs_source_removed(source))
		return false;
	return (obs_source_get_output_flags(source) & OBS_SOURCE_AUDIO) != 0;
}

bool CollectSource(void *param, obs_source_t *source)
{
	auto *list = static_cast<std::vector<SourceRouter::SourceItem> *>(param);
	if (!SourceHasAudio(source))
		return true;

	SourceRouter::SourceItem item;
	const char *uuid = obs_source_get_uuid(source);
	const char *name = obs_source_get_name(source);
	item.id = uuid ? uuid : "";
	item.name = name ? name : item.id;
	if (item.id.empty())
		return true;

	for (const auto &existing : *list) {
		if (existing.id == item.id)
			return true;
	}

	list->push_back(std::move(item));
	return true;
}

} // namespace



SourceRouter::~SourceRouter()
{
	Stop();
}

std::vector<SourceRouter::SourceItem> SourceRouter::Enumerate()
{
	std::vector<SourceItem> list;

	SourceItem program;
	program.id = vmic::kProgramSourceId;
	program.name = obs_module_text("VirtualMic.ProgramMix");
	list.push_back(std::move(program));

	obs_enum_sources(CollectSource, &list);

	return list;
}

bool SourceRouter::Start(const std::vector<std::string> &ids, unsigned rate)
{
	Stop();
	for (const auto &id : ids) {
		auto input = std::make_unique<Input>(rate);
		if (id == vmic::kProgramSourceId) {
			if (ids.size() != 1 || !audio_output_connect(obs_get_audio(), 0, nullptr, Program, input.get())) {
				Stop();
				return false;
			}
		} else {
			input->source = obs_get_source_by_uuid(id.c_str());
			if (!SourceHasAudio(input->source)) {
				obs_source_release(input->source);
				Stop();
				return false;
			}
			obs_source_add_audio_capture_callback(input->source, Capture, input.get());
		}
		inputs.push_back(std::move(input));
	}
	return !inputs.empty();
}

void SourceRouter::Stop()
{
	for (auto &input : inputs) {
		if (input->source) {
			obs_source_remove_audio_capture_callback(input->source, Capture, input.get());
			obs_source_release(input->source);
		} else if (auto *audio = obs_get_audio()) {
			audio_output_disconnect(audio, 0, Program, input.get());
		}
	}
	inputs.clear();
}

void SourceRouter::Capture(void *opaque, obs_source_t *source, const audio_data *data, bool muted)
{
	if (!data || !data->data[0])
		return;
	auto *left = reinterpret_cast<const float *>(data->data[0]);
	auto *right = reinterpret_cast<const float *>(data->data[1]);
	const float gain = muted ? 0.f : (source ? obs_source_get_volume(source) : 1.f);
	static_cast<Input *>(opaque)->queue.Push(left, right ? right : left, data->frames, gain);
}

void SourceRouter::Program(void *opaque, size_t, audio_data *data)
{
	Capture(opaque, nullptr, data, false);
}

void SourceRouter::Mix(float *out, size_t frames)
{
	std::fill_n(out, frames * 2, 0.f);
	for (auto &input : inputs)
		input->queue.Add(out, frames);
	for (size_t i = 0; i < frames * 2; ++i)
		out[i] = std::clamp(out[i], -1.f, 1.f);
}
