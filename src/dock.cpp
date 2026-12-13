/*
OBS Virtual Mic
Copyright (C) 2026 OBS Virtual Mic contributors

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
*/

#include "dock.hpp"
#include "constants.hpp"
#include "plugin-support.h"
#include "source-router.hpp"
#include "wasapi-sink.hpp"

#include <obs-module.h>

#include <QHBoxLayout>
#include <QSignalBlocker>
#include <QVBoxLayout>

VirtualMicDock::VirtualMicDock(QWidget *parent) : QWidget(parent)
{
	router = std::make_unique<SourceRouter>();
	sink = std::make_unique<WasapiSink>();

	router->SetHandler([this](const struct audio_data *audio, bool muted) { sink->PushAudio(audio, muted); });

	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(8, 8, 8, 8);

	auto *source_label = new QLabel(QString::fromUtf8(obs_module_text("VirtualMic.Source")), this);
	source_combo = new QComboBox(this);
	source_combo->setMinimumWidth(180);

	auto *device_label = new QLabel(QString::fromUtf8(obs_module_text("VirtualMic.Device")), this);
	device_combo = new QComboBox(this);
	device_combo->setMinimumWidth(180);

	start_button = new QPushButton(QString::fromUtf8(obs_module_text("VirtualMic.Start")), this);
	refresh_button = new QPushButton(QString::fromUtf8(obs_module_text("VirtualMic.Refresh")), this);
	status_label = new QLabel(this);
	status_label->setWordWrap(true);

	auto *buttons = new QHBoxLayout();
	buttons->addWidget(start_button);
	buttons->addWidget(refresh_button);

	layout->addWidget(source_label);
	layout->addWidget(source_combo);
	layout->addWidget(device_label);
	layout->addWidget(device_combo);
	layout->addLayout(buttons);
	layout->addWidget(status_label);
	layout->addStretch();

	connect(start_button, &QPushButton::clicked, this, &VirtualMicDock::ToggleRunning);
	connect(refresh_button, &QPushButton::clicked, this, &VirtualMicDock::RefreshLists);

	ConnectSourceSignals();
	obs_frontend_add_event_callback(FrontendEvent, this);
	obs_frontend_add_save_callback(SaveCallback, this);

	RefreshLists();
	UpdateStatus();
}

VirtualMicDock::~VirtualMicDock()
{
	obs_frontend_remove_save_callback(SaveCallback, this);
	obs_frontend_remove_event_callback(FrontendEvent, this);
	DisconnectSourceSignals();
	StopCapture();
}

void VirtualMicDock::Save(obs_data_t *obj) const
{
	obs_data_set_string(obj, "source_id", SelectedSourceId().c_str());
	obs_data_set_string(obj, "device_id", SelectedDeviceId().c_str());
	obs_data_set_bool(obj, "running", sink->IsRunning());
}

void VirtualMicDock::Load(obs_data_t *obj)
{
	pending_source_id = obs_data_get_string(obj, "source_id");
	pending_device_id = obs_data_get_string(obj, "device_id");
	pending_running = obs_data_get_bool(obj, "running");
	RestoreSelection();
	if (finished_loading)
		ApplyLoadedState();
}

void VirtualMicDock::RefreshLists()
{
	const std::string source_id = pending_source_id.empty() ? SelectedSourceId() : pending_source_id;
	const std::string device_id = pending_device_id.empty() ? SelectedDeviceId() : pending_device_id;

	{
		const QSignalBlocker blocker(source_combo);
		source_combo->clear();
		for (const auto &item : SourceRouter::Enumerate()) {
			QString label = QString::fromUtf8(item.name.c_str());
			if (item.is_scene)
				label += QString::fromUtf8(obs_module_text("VirtualMic.SceneSuffix"));
			source_combo->addItem(label, QString::fromUtf8(item.id.c_str()));
		}
	}

	{
		const QSignalBlocker blocker(device_combo);
		device_combo->clear();
		device_combo->addItem(QString::fromUtf8(obs_module_text("VirtualMic.DeviceAuto")),
				      QString::fromUtf8(vmic::kAutoDeviceId));
		for (const auto &device : WasapiSink::EnumerateRenderDevices()) {
			QString label = QString::fromUtf8(device.name.c_str());
			if (device.preferred)
				label += QString::fromUtf8(obs_module_text("VirtualMic.PreferredSuffix"));
			device_combo->addItem(label, QString::fromUtf8(device.id.c_str()));
		}
	}

	pending_source_id = source_id;
	pending_device_id = device_id;
	RestoreSelection();
	UpdateStatus();
}

void VirtualMicDock::ToggleRunning()
{
	if (sink->IsRunning())
		StopCapture();
	else
		StartCapture();
	UpdateStatus();
}

void VirtualMicDock::FrontendEvent(enum obs_frontend_event event, void *private_data)
{
	auto *self = static_cast<VirtualMicDock *>(private_data);
	if (event == OBS_FRONTEND_EVENT_FINISHED_LOADING || event == OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED) {
		self->finished_loading = true;
		self->RefreshLists();
		self->ApplyLoadedState();
	} else if (event == OBS_FRONTEND_EVENT_EXIT) {
		self->StopCapture();
	}
}

void VirtualMicDock::SaveCallback(obs_data_t *save_data, bool saving, void *private_data)
{
	auto *self = static_cast<VirtualMicDock *>(private_data);
	if (saving) {
		obs_data_t *obj = obs_data_create();
		self->Save(obj);
		obs_data_set_obj(save_data, vmic::kPluginSettingsKey, obj);
		obs_data_release(obj);
	} else {
		obs_data_t *obj = obs_data_get_obj(save_data, vmic::kPluginSettingsKey);
		if (obj) {
			self->Load(obj);
			obs_data_release(obj);
		}
	}
}

void VirtualMicDock::OnSourceSignal(void *param, calldata_t *)
{
	auto *self = static_cast<VirtualMicDock *>(param);
	QMetaObject::invokeMethod(self, "RefreshLists", Qt::QueuedConnection);
}

void VirtualMicDock::ConnectSourceSignals()
{
	signal_handler_t *handler = obs_get_signal_handler();
	signal_handler_connect(handler, "source_create", OnSourceSignal, this);
	signal_handler_connect(handler, "source_destroy", OnSourceSignal, this);
	signal_handler_connect(handler, "source_rename", OnSourceSignal, this);
}

void VirtualMicDock::DisconnectSourceSignals()
{
	signal_handler_t *handler = obs_get_signal_handler();
	signal_handler_disconnect(handler, "source_create", OnSourceSignal, this);
	signal_handler_disconnect(handler, "source_destroy", OnSourceSignal, this);
	signal_handler_disconnect(handler, "source_rename", OnSourceSignal, this);
}

void VirtualMicDock::RestoreSelection()
{
	auto select = [](QComboBox *combo, const std::string &id) {
		if (id.empty())
			return;
		const int index = combo->findData(QString::fromUtf8(id.c_str()));
		if (index >= 0)
			combo->setCurrentIndex(index);
	};

	select(source_combo, pending_source_id);
	select(device_combo, pending_device_id);
}

void VirtualMicDock::UpdateStatus()
{
	const bool running = sink->IsRunning();
	start_button->setText(QString::fromUtf8(
		obs_module_text(running ? "VirtualMic.Stop" : "VirtualMic.Start")));
	source_combo->setEnabled(!running);
	device_combo->setEnabled(!running);

	if (running) {
		const QString device = QString::fromUtf8(sink->ActiveDeviceName().c_str());
		status_label->setText(
			QString::fromUtf8(obs_module_text("VirtualMic.Status.Running")).arg(device));
		return;
	}

	const std::string error = sink->LastError();
	if (!error.empty()) {
		status_label->setText(QString::fromUtf8(obs_module_text("VirtualMic.Status.Error"))
					      .arg(QString::fromUtf8(error.c_str())));
		return;
	}

	if (WasapiSink::FindPreferredDeviceId().empty()) {
		status_label->setText(QString::fromUtf8(obs_module_text("VirtualMic.Status.NoDriver")));
		return;
	}

	status_label->setText(QString::fromUtf8(obs_module_text("VirtualMic.Status.Idle")));
}

void VirtualMicDock::ApplyLoadedState()
{
	RestoreSelection();
	if (pending_running && !sink->IsRunning())
		StartCapture();
	UpdateStatus();
}

bool VirtualMicDock::StartCapture()
{
	const std::string device_id = SelectedDeviceId();
	if (!sink->Start(device_id)) {
		UpdateStatus();
		return false;
	}

	const std::string source_id = SelectedSourceId();
	if (!router->Start(source_id)) {
		sink->Stop();
		status_label->setText(QString::fromUtf8(obs_module_text("VirtualMic.Status.NoSource")));
		return false;
	}

	pending_source_id = source_id;
	pending_device_id = device_id;
	pending_running = true;
	return true;
}

void VirtualMicDock::StopCapture()
{
	pending_running = false;
	router->Stop();
	sink->Stop();
}

std::string VirtualMicDock::SelectedSourceId() const
{
	return source_combo->currentData().toString().toUtf8().constData();
}

std::string VirtualMicDock::SelectedDeviceId() const
{
	const QString id = device_combo->currentData().toString();
	return id.isEmpty() ? std::string(vmic::kAutoDeviceId) : id.toUtf8().constData();
}
