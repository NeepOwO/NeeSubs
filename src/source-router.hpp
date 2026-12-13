/*
OBS Virtual Mic
Copyright (C) 2026 OBS Virtual Mic contributors

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
*/

#pragma once

#include <obs.h>

#include <functional>
#include <mutex>
#include <string>
#include <vector>

class SourceRouter {
public:
	struct SourceItem {
		std::string id;
		std::string name;
		bool is_program = false;
		bool is_scene = false;
	};

	using AudioHandler = std::function<void(const struct audio_data *audio, bool muted)>;

	SourceRouter();
	~SourceRouter();

	SourceRouter(const SourceRouter &) = delete;
	SourceRouter &operator=(const SourceRouter &) = delete;

	static std::vector<SourceItem> Enumerate();

	void SetHandler(AudioHandler handler);
	bool Start(const std::string &source_id);
	void Stop();
	bool IsRunning() const;
	std::string CurrentId() const;

private:
	static void OnSourceAudio(void *param, obs_source_t *source, const struct audio_data *audio_data, bool muted);
	static void OnProgramAudio(void *param, size_t mix_idx, struct audio_data *data);

	void Forward(const struct audio_data *audio, bool muted);

	mutable std::mutex mutex;
	AudioHandler handler;
	obs_source_t *source = nullptr;
	std::string current_id;
	bool program_connected = false;
};
