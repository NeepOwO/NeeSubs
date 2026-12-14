#pragma once
#include <QTcpServer>
#include <QElapsedTimer>
#include <string>

class CaptionSource {
	QTcpServer server;
	QByteArray route;
	QString windowTag;
	QElapsedTimer lastContact;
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
