#pragma once
#include <QTcpServer>
#include <QElapsedTimer>
#include <QPointer>
#include <QTcpSocket>
#include <string>

class CaptionSource {
	QTcpServer server;
	QByteArray route;
	QString windowTag;
	QPointer<QTcpSocket> controller;
	QElapsedTimer launching;
	bool waiting = false;
	bool focusPending = false;
	bool Launch(bool minimized);
	bool minimizePending = false;
	std::string uuid;
	bool Dispatch(const QByteArray &body);
	void Accept();
public:
	CaptionSource();
	bool Open(bool minimized = false);
	bool Attach();
	void Reset();
	const std::string &Id() const { return uuid; }
	void Restore(const char *id) { uuid = id ? id : ""; }
};
