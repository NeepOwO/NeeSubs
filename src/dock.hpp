/*
OBS Virtual Mic
Copyright (C) 2026 OBS Virtual Mic contributors

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
*/

#pragma once

#include <obs-frontend-api.h>
#include <obs.h>

#include "caption-source.hpp"
#include <QListWidget>
#include <QLabel>
#include <QCheckBox>
#include <QPushButton>
#include <QWidget>

#include <memory>
#include <QStringList>

class SourceRouter;
class Output;

class VirtualMicDock : public QWidget {
	Q_OBJECT

public:
	explicit VirtualMicDock(QWidget *parent = nullptr);
	~VirtualMicDock() override;

	void Save(obs_data_t *obj) const;
	void Load(obs_data_t *obj);

private slots:
	void RefreshLists();
	void ToggleRunning();

private:
	static void FrontendEvent(enum obs_frontend_event event, void *private_data);
	static void SaveCallback(obs_data_t *save_data, bool saving, void *private_data);
	static void OnSourceSignal(void *param, calldata_t *data);

	void ConnectSourceSignals();
	void DisconnectSourceSignals();
	void UpdateStatus();
	void StartForStream();
	bool StartCapture();
	void StopCapture();
	QStringList Selected() const;

	QListWidget *sources = nullptr;
	QPushButton *start_button = nullptr;
	QPushButton *refresh_button = nullptr;
	QCheckBox *stream_start = nullptr;
	QCheckBox *caption_start = nullptr;
	QLabel *status_label = nullptr;

	std::unique_ptr<SourceRouter> router;
	std::unique_ptr<Output> sink;

	CaptionSource captions;
	QStringList pending;
	bool started_by_stream = false;
	bool finished_loading = false;
};
