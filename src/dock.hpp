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

#include <QComboBox>
#include <QLabel>
#include <QPushButton>
#include <QWidget>

#include <memory>
#include <string>

class SourceRouter;
class WasapiSink;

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
	void RestoreSelection();
	void UpdateStatus();
	void ApplyLoadedState();
	bool StartCapture();
	void StopCapture();
	std::string SelectedSourceId() const;
	std::string SelectedDeviceId() const;

	QComboBox *source_combo = nullptr;
	QComboBox *device_combo = nullptr;
	QPushButton *start_button = nullptr;
	QPushButton *refresh_button = nullptr;
	QLabel *status_label = nullptr;

	std::unique_ptr<SourceRouter> router;
	std::unique_ptr<WasapiSink> sink;

	std::string pending_source_id;
	std::string pending_device_id;
	bool pending_running = false;
	bool finished_loading = false;
};
