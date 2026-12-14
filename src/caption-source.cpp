#include "caption-source.hpp"
#include <obs-module.h>
#include <obs-frontend-api.h>
#include <obs.hpp>

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTcpSocket>
#include <QTimer>
#include <QUuid>
#ifdef _WIN32
#include <windows.h>
#endif

namespace {
QByteArray asset(const QByteArray &path)
{
	QFile file(":/vmic/"+QString::fromUtf8(path));
	return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

#ifdef _WIN32
// Chrome may delegate --app to an existing process. Match only this controller,
// never the user's current Chrome window or the process returned by startDetached.
HWND controllerWindow(const QString &tag)
{
	if (tag.isEmpty())
		return nullptr;
	HWND window = nullptr;
	while ((window = FindWindowExW(nullptr, window, L"Chrome_WidgetWin_1", nullptr))) {
		wchar_t title[512] = {};
		if (GetWindowTextW(window, title, 512) && QString::fromWCharArray(title).contains(tag))
			return window;
	}
	return nullptr;
}
#endif

QString chromePath()
{
#ifdef _WIN32
	for (auto key : {"ProgramFiles", "LOCALAPPDATA", "ProgramFiles(x86)"}) {
		auto path = qEnvironmentVariable(key) + "/Google/Chrome/Application/chrome.exe";
		if (QFileInfo::exists(path))
			return path;
	}
#elif defined(__APPLE__)
	return "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome";
#endif
	return QStandardPaths::findExecutable("google-chrome");
}

QString overlayFile()
{
	char *raw = obs_module_config_path("jimaku-overlay.html");
	auto path = QString::fromUtf8(raw);
	bfree(raw);
	if (path.isEmpty() || !QDir().mkpath(QFileInfo(path).absolutePath()))
		return {};
	auto html = asset("overlay.html");
	html.replace("<link href=\"./css/overlay.css\" rel=\"stylesheet\">", "<style>"+asset("css/overlay.css")+"</style>");
	html.replace("<script src=\"./js/overlay.js\"></script>", "<script>"+asset("js/overlay.js")+"</script>");
	QSaveFile f(path);
	if (html.isEmpty() || !f.open(QIODevice::WriteOnly) || f.write(html) != html.size() || !f.commit())
		return {};
	return path;
}

bool owned(obs_source_t *src)
{
	if (!src || obs_source_removed(src) || strcmp(obs_source_get_unversioned_id(src), "browser_source"))
		return false;
	OBSDataAutoRelease cfg = obs_source_get_settings(src);
	return obs_data_get_bool(cfg, "vmic_captions");
}
}

bool CaptionSource::Attach()
{
	OBSSourceAutoRelease current = obs_frontend_preview_program_mode_active() ? obs_frontend_get_current_preview_scene()
									     : obs_frontend_get_current_scene();
	auto *scene = obs_scene_from_source(current);
	auto path = overlayFile();
	if (!scene || path.isEmpty())
		return false;
	OBSSourceAutoRelease source = uuid.empty() ? nullptr : obs_get_source_by_uuid(uuid.c_str());
	OBSDataAutoRelease cfg = obs_data_create();
	obs_data_set_bool(cfg, "vmic_captions", true);
	obs_data_set_bool(cfg, "is_local_file", true);
	obs_data_set_string(cfg, "local_file", path.toUtf8().constData());
	obs_data_set_bool(cfg, "shutdown", false);
	obs_data_set_int(cfg, "width", obs_source_get_width(current));
	obs_data_set_int(cfg, "height", obs_source_get_height(current));
	if (!owned(source)) {
		source = obs_source_create("browser_source", "NeeSubs · jimakuChan", cfg, nullptr);
		if (!source)
			return false;
		uuid = obs_source_get_uuid(source);
	} else {
		obs_source_update(source, cfg);
	}
	if (!obs_scene_find_source(scene, obs_source_get_name(source)) && !obs_scene_add(scene, source))
		return false;
	obs_frontend_save();
	return true;
}

bool CaptionSource::Dispatch(const QByteArray &body)
{
	if (uuid.empty())
		return false;
	const auto doc = QJsonDocument::fromJson(body);
	const auto type = doc.object().value("type").toString();
	if (type != "text" && type != "level" && type != "config" && type != "clear")
		return false;
	OBSSourceAutoRelease source = obs_get_source_by_uuid(uuid.c_str());
	if (!owned(source))
		return false;
	calldata_t cd;
	calldata_init(&cd);
	calldata_set_string(&cd, "eventName", "jimakuChan");
	calldata_set_string(&cd, "jsonString", body.constData());
	bool ok = proc_handler_call(obs_source_get_proc_handler(source), "javascript_event", &cd);
	calldata_free(&cd);
	return ok;
}

CaptionSource::CaptionSource()
{
	// Refresh the local HTML before OBS loads previously saved browser sources.
	overlayFile();
	QObject::connect(&server, &QTcpServer::newConnection, &server, [this]() { Accept(); });
}

void CaptionSource::Reset()
{
	server.close();
	route.clear();
	windowTag.clear();
	lastContact.invalidate();
	minimizePending = false;
	uuid.clear();
}

bool CaptionSource::Open(bool minimized)
{
#ifdef _WIN32
	if (auto window = controllerWindow(windowTag)) {
		if (!minimized) {
			minimizePending = false;
			ShowWindowAsync(window, SW_RESTORE);
			SetForegroundWindow(window);
		}
		return true;
	}
	if (minimizePending) {
		minimizePending = minimized;
		return true;
	}
#endif
	if (minimized && lastContact.isValid() && lastContact.elapsed() < 12000)
		return true;
	auto chrome = chromePath();
	if (chrome.isEmpty())
		return false;
	if (!server.isListening() && !server.listen(QHostAddress::LocalHost, 43857) &&
	    !server.listen(QHostAddress::LocalHost, 0))
		return false;

	const auto nextRoute = "/" + QUuid::createUuid().toByteArray(QUuid::Id128) + "/";
	auto url = QString("http://127.0.0.1:%1").arg(server.serverPort()) + QString::fromLatin1(nextRoute);
#ifdef _WIN32
	const auto tag = "vmic-" + QUuid::createUuid().toString(QUuid::Id128).left(12);
	url += "#" + tag;
#endif
	QProcess process;
	process.setProgram(chrome);
	QStringList args{"--app=" + url, "--window-size=1120,900"};
	if (minimized) {
		args << "--start-minimized";
#ifdef _WIN32
		process.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *params) {
			params->startupInfo->dwFlags |= STARTF_USESHOWWINDOW;
			params->startupInfo->wShowWindow = SW_SHOWMINNOACTIVE;
		});
#endif
	}
	process.setArguments(args);
	if (!process.startDetached())
		return false;
	Dispatch(R"({"type":"clear","slots":[0,1,2,3]})");
	route = nextRoute;
	lastContact.start();
#ifdef _WIN32
	windowTag = tag;
	minimizePending = minimized;
	if (minimized) {
		auto *poll = new QTimer(&server);
		QObject::connect(poll, &QTimer::timeout, &server, [this, poll, tag, tries = 0]() mutable {
			if (minimizePending && windowTag == tag) {
				if (auto window = controllerWindow(tag)) {
					if (!IsIconic(window))
						ShowWindowAsync(window, SW_SHOWMINNOACTIVE);
				} else if (++tries < 120) {
					return;
				}
				minimizePending = false;
			}
			poll->deleteLater();
		});
		poll->start(100);
	}
#endif
	return true;
}

// Serve the embedded UI only on loopback. A new random path revokes the previous controller.
void CaptionSource::Accept()
{
	while (auto *s = server.nextPendingConnection()) {
		s->setReadBufferSize(73728);
		QTimer::singleShot(5000, s, &QTcpSocket::abort);
		QObject::connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
		QObject::connect(s, &QTcpSocket::readyRead, &server, [this,s,buf=QByteArray()]() mutable {
			buf += s->readAll();
			const auto end = buf.indexOf("\r\n\r\n");
			if (buf.size() > 73728 || end > 8192 || (end < 0 && buf.size() > 8192)) {
				s->abort();
				return;
			}
			if (end < 0) return;
			auto headers = buf.left(end).split('\n');
			auto req = headers.takeFirst().trimmed().split(' ');
			const auto host = "127.0.0.1:" + QByteArray::number(server.serverPort());
			QByteArray origin, givenHost;
			int n = 0;
			for (auto line : headers) {
				auto key = line.left(line.indexOf(':')).toLower();
				auto value = line.mid(key.size()+1).trimmed();
				if (key=="host") givenHost=value;
				if (key=="origin") origin=value;
				if (key=="content-length") n=value.toInt();
			}
			if (route.isEmpty() || givenHost!=host || req.size()!=3 || !req[1].startsWith(route) ||
			    n<0 || n>65536) {
				s->abort();
				return;
			}
			if (buf.size() < end+4+n) return;
			auto path = req[1].mid(route.size()).split('?').first();
			QByteArray data, mime = "text/plain";
			bool ok = false, preview = false;
			if (req[0]=="GET" && !path.startsWith("/") && !path.contains("..") && !path.contains('\\')) {
				if (path.isEmpty()) path="index.html";
				if (path.endsWith(".html")) mime="text/html";
				if (path.endsWith(".js")) mime="application/javascript";
				if (path.endsWith(".css")) mime="text/css";
				if (path.endsWith(".png")) mime="image/png";
				if (path.endsWith(".ico")) mime="image/x-icon";
				data=asset(path);
				ok=!data.isEmpty();
			} else if (req[0]=="POST" && path=="event" && origin=="http://"+host) {
#ifdef _WIN32
				lastContact.invalidate(); // The window can now be found by its title.
#else
				lastContact.start();
#endif
				ok=Dispatch(buf.mid(end+4,n));
				preview = !ok;
			}
			QByteArray status = ok ? "200 OK" : preview ? "202 Accepted" : "404 Not Found";
			s->write("HTTP/1.1 "+status+"\r\nConnection: close\r\nCache-Control: no-store\r\nReferrer-Policy: no-referrer\r\nContent-Type: "+
				 mime+"; charset=utf-8\r\nContent-Length: "+QByteArray::number(data.size())+"\r\n\r\n"+data);
			s->disconnectFromHost();
		});
	}
}
