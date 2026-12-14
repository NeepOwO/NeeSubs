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
#include "output.hpp"

#include <obs-module.h>

#include <QHBoxLayout>
#include <QSignalBlocker>
#include <QVBoxLayout>

namespace {
#ifdef _WIN32
constexpr auto liveKey = "VirtualMic.Windows.Running";
constexpr auto driverKey = "VirtualMic.Windows.NoDriver";
#else
constexpr auto liveKey = "VirtualMic.Status.Running";
constexpr auto driverKey = "VirtualMic.Status.NoDriver";
#endif
}

VirtualMicDock::VirtualMicDock(QWidget *parent) : QWidget(parent)
{
	router = std::make_unique<SourceRouter>();
	sink = std::make_unique<Output>();

	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(8, 8, 8, 8);

	auto *source_label = new QLabel(QString::fromUtf8(obs_module_text("VirtualMic.Source")), this);
	sources = new QListWidget(this);
	connect(sources, &QListWidget::itemChanged, this, [this](QListWidgetItem *item) {
		const QSignalBlocker blocker(sources);
		if (item->checkState() == Qt::Checked) {
			for (int i = 0; i < sources->count(); ++i)
				if (sources->item(i) != item && (i == 0 || sources->row(item) == 0))
					sources->item(i)->setCheckState(Qt::Unchecked);
		}
		pending = Selected();
		UpdateStatus();
		obs_frontend_save();
	});

	start_button = new QPushButton(QString::fromUtf8(obs_module_text("VirtualMic.Start")), this);
	refresh_button = new QPushButton(QString::fromUtf8(obs_module_text("VirtualMic.Refresh")), this);
	status_label = new QLabel(this);
	status_label->setWordWrap(true);

	auto *buttons = new QHBoxLayout();
	buttons->addWidget(start_button);
	buttons->addWidget(refresh_button);

	layout->addWidget(source_label);
	layout->addWidget(sources, 1);
	stream_start = new QCheckBox(obs_module_text("VirtualMic.StreamStart"), this);
	layout->addWidget(stream_start);
	connect(stream_start, &QCheckBox::clicked, this, [this](bool checked) {
		if (!checked)
			started_by_stream = false;
		obs_frontend_save();
	});
	caption_start = new QCheckBox(obs_module_text("VirtualMic.CaptionStart"), this);
	caption_start->setChecked(true);
	layout->addWidget(caption_start);
	connect(caption_start, &QCheckBox::clicked, this, []() { obs_frontend_save(); });
	layout->addLayout(buttons);
	layout->addWidget(status_label);
	auto *open = new QPushButton(obs_module_text("VirtualMic.Captions"), this);
	layout->addWidget(open);
	auto *add = new QPushButton(obs_module_text("VirtualMic.AddCaptions"), this);
	layout->addWidget(add);
	connect(add, &QPushButton::clicked, this, [this]() {
		status_label->setText(obs_module_text(captions.Attach() ? "VirtualMic.CaptionAdded" : "VirtualMic.CaptionError"));
	});
	connect(open, &QPushButton::clicked, this, [this]() {
		if (!captions.Open())
			status_label->setText(obs_module_text("VirtualMic.CaptionError"));
	});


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
	obs_data_set_bool(obj, "caption_start", caption_start->isChecked());
	obs_data_set_string(obj, "caption_uuid", captions.Id().c_str());
	obs_data_set_string(obj, "source_id", Selected().join(',').toUtf8().constData());
	obs_data_set_bool(obj, "stream_start", stream_start->isChecked());
}

void VirtualMicDock::Load(obs_data_t *obj)
{
	StopCapture();
	obs_data_set_default_bool(obj, "caption_start", true);
	caption_start->setChecked(obs_data_get_bool(obj, "caption_start"));
	captions.Restore(obs_data_get_string(obj, "caption_uuid"));
	pending = QString::fromUtf8(obs_data_get_string(obj, "source_id")).split(',', Qt::SkipEmptyParts);
	stream_start->setChecked(obs_data_get_bool(obj, "stream_start"));
	RefreshLists();
	if (finished_loading && obs_frontend_streaming_active())
		StartForStream();
}

QStringList VirtualMicDock::Selected() const
{
	QStringList ids;
	for (int i = 0; i < sources->count(); ++i)
		if (sources->item(i)->checkState() == Qt::Checked)
			ids << sources->item(i)->data(Qt::UserRole).toString();
	return ids;
}

void VirtualMicDock::RefreshLists()
{
	const QSignalBlocker blocker(sources);
	sources->clear();
	for (const auto &item : SourceRouter::Enumerate()) {
		auto *row = new QListWidgetItem(QString::fromStdString(item.name), sources);
		const auto id = QString::fromStdString(item.id);
		row->setData(Qt::UserRole, id);
		row->setCheckState(pending.contains(id) ? Qt::Checked : Qt::Unchecked);
	}
	if (sink->Running() && Selected().size() != pending.size())
		StopCapture();
	UpdateStatus();
}

void VirtualMicDock::ToggleRunning()
{
	if (sink->Running()) {
		StopCapture();
		UpdateStatus();
	} else if (!StartCapture()) {
		return;
	}
	obs_frontend_save();
}

void VirtualMicDock::FrontendEvent(enum obs_frontend_event event, void *private_data)
{
	auto *self = static_cast<VirtualMicDock *>(private_data);
	if (event == OBS_FRONTEND_EVENT_FINISHED_LOADING || event == OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED) {
		self->finished_loading = true;
		self->RefreshLists();
		if (obs_frontend_streaming_active())
			self->StartForStream();
	} else if (event == OBS_FRONTEND_EVENT_STREAMING_STARTED) {
		self->StartForStream();
	} else if (event == OBS_FRONTEND_EVENT_STREAMING_STOPPED && self->started_by_stream) {
		self->StopCapture();
		self->UpdateStatus();
	} else if (event == OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP || event == OBS_FRONTEND_EVENT_EXIT) {
		self->StopCapture();
		self->captions.Reset();
		self->pending.clear();
		self->stream_start->setChecked(false);
		self->caption_start->setChecked(true);
		self->finished_loading = false;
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
	signal_handler_connect(handler, "source_remove", OnSourceSignal, this);
	signal_handler_connect(handler, "source_rename", OnSourceSignal, this);
}

void VirtualMicDock::DisconnectSourceSignals()
{
	signal_handler_t *handler = obs_get_signal_handler();
	signal_handler_disconnect(handler, "source_create", OnSourceSignal, this);
	signal_handler_disconnect(handler, "source_destroy", OnSourceSignal, this);
	signal_handler_disconnect(handler, "source_remove", OnSourceSignal, this);
	signal_handler_disconnect(handler, "source_rename", OnSourceSignal, this);
}

void VirtualMicDock::UpdateStatus()
{
	const bool live = sink->Running();
	start_button->setText(obs_module_text(live ? "VirtualMic.Stop" : "VirtualMic.Start"));
	start_button->setEnabled(live || !Selected().isEmpty());
	refresh_button->setVisible(!live);
	const QSignalBlocker blocker(sources);
	for (int i = 0; i < sources->count(); ++i) {
		auto *row = sources->item(i);
		row->setHidden(live && row->checkState() != Qt::Checked);
		row->setFlags(row->flags().setFlag(Qt::ItemIsUserCheckable, !live));
	}
	status_label->setText(obs_module_text(live ? liveKey : "VirtualMic.Status.Idle"));
}

void VirtualMicDock::StartForStream()
{
	if (stream_start->isChecked() && !sink->Running())
		started_by_stream = StartCapture();
}

bool VirtualMicDock::StartCapture()
{
	StopCapture();
	auto *audio = obs_get_audio();
	const unsigned rate = audio ? audio_output_get_sample_rate(audio) : 0;
	std::vector<std::string> ids;
	for (const auto &id : Selected())
		ids.push_back(id.toStdString());
	if (!rate || !router->Start(ids, rate)) {
		status_label->setText(obs_module_text("VirtualMic.Status.NoSource"));
		return false;
	}
	if (!sink->Start(*router, rate)) {
		router->Stop();
		status_label->setText(obs_module_text(driverKey));
		return false;
	}
	pending = Selected();
	UpdateStatus();
	if (caption_start->isChecked() && !captions.Open(true))
		status_label->setText(obs_module_text(liveKey) + QStringLiteral(" ") + obs_module_text("VirtualMic.CaptionError"));
	return true;
}

void VirtualMicDock::StopCapture()
{
	started_by_stream = false;
	sink->Stop();
	router->Stop();
}
