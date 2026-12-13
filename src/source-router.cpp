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
	item.id = uuid ? uuid : (name ? name : "");
	item.name = name ? name : item.id;
	item.is_scene = obs_source_get_type(source) == OBS_SOURCE_TYPE_SCENE;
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

SourceRouter::SourceRouter() = default;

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
	program.is_program = true;
	list.push_back(std::move(program));

	obs_enum_sources(CollectSource, &list);
	obs_enum_scenes(CollectSource, &list);
	return list;
}

void SourceRouter::SetHandler(AudioHandler new_handler)
{
	std::lock_guard<std::mutex> lock(mutex);
	handler = std::move(new_handler);
}

bool SourceRouter::Start(const std::string &source_id)
{
	Stop();

	if (source_id.empty())
		return false;

	if (source_id == vmic::kProgramSourceId) {
		audio_t *audio = obs_get_audio();
		if (!audio)
			return false;
		audio_output_connect(audio, 0, nullptr, OnProgramAudio, this);
		std::lock_guard<std::mutex> lock(mutex);
		program_connected = true;
		current_id = source_id;
		return true;
	}

	obs_source_t *found = obs_get_source_by_uuid(source_id.c_str());
	if (!found)
		found = obs_get_source_by_name(source_id.c_str());
	if (!found || !SourceHasAudio(found)) {
		if (found)
			obs_source_release(found);
		return false;
	}

	obs_source_add_audio_capture_callback(found, OnSourceAudio, this);

	std::lock_guard<std::mutex> lock(mutex);
	source = found;
	current_id = source_id;
	return true;
}

void SourceRouter::Stop()
{
	obs_source_t *to_release = nullptr;
	bool disconnect_program = false;

	{
		std::lock_guard<std::mutex> lock(mutex);
		to_release = source;
		source = nullptr;
		disconnect_program = program_connected;
		program_connected = false;
		current_id.clear();
	}

	if (to_release) {
		obs_source_remove_audio_capture_callback(to_release, OnSourceAudio, this);
		obs_source_release(to_release);
	}

	if (disconnect_program) {
		audio_t *audio = obs_get_audio();
		if (audio)
			audio_output_disconnect(audio, 0, OnProgramAudio, this);
	}
}

bool SourceRouter::IsRunning() const
{
	std::lock_guard<std::mutex> lock(mutex);
	return source != nullptr || program_connected;
}

std::string SourceRouter::CurrentId() const
{
	std::lock_guard<std::mutex> lock(mutex);
	return current_id;
}

void SourceRouter::OnSourceAudio(void *param, obs_source_t *, const struct audio_data *audio_data, bool muted)
{
	static_cast<SourceRouter *>(param)->Forward(audio_data, muted);
}

void SourceRouter::OnProgramAudio(void *param, size_t, struct audio_data *data)
{
	static_cast<SourceRouter *>(param)->Forward(data, false);
}

void SourceRouter::Forward(const struct audio_data *audio, bool muted)
{
	AudioHandler local;
	{
		std::lock_guard<std::mutex> lock(mutex);
		local = handler;
	}
	if (local && audio)
		local(audio, muted);
}
