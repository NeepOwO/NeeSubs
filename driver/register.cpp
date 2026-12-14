#include <windows.h>
#include <setupapi.h>
#include <newdev.h>
#include <cstdio>

int wmain(int argc, wchar_t **argv)
{
	if (argc != 3)
		return 2;
	constexpr wchar_t id[] = L"ROOT\\OBSVirtualMic\0";
	GUID cls{};
	wchar_t name[256]{};
	if (!SetupDiGetINFClassW(argv[1], &cls, name, 256, nullptr))
		return 1;
	auto set = SetupDiCreateDeviceInfoList(&cls, nullptr);
	if (set == INVALID_HANDLE_VALUE)
		return 1;
	SP_DEVINFO_DATA info{sizeof(info)};
	bool created = false;
	if (wcscmp(argv[2], L"create") == 0) {
		created = SetupDiCreateDeviceInfoW(set, name, &cls, nullptr, nullptr, DICD_GENERATE_ID, &info) &&
			  SetupDiSetDeviceRegistryPropertyW(set, &info, SPDRP_HARDWAREID,
				reinterpret_cast<const BYTE *>(id), sizeof(id)) &&
			  SetupDiCallClassInstaller(DIF_REGISTERDEVICE, set, &info);
		if (!created) {
			fwprintf(stderr, L"Device registration failed (%lu)\n", GetLastError());
			SetupDiDestroyDeviceInfoList(set);
			return 1;
		}
	}
	BOOL reboot = FALSE;
	BOOL ok = UpdateDriverForPlugAndPlayDevicesW(nullptr, id, argv[1], 0, &reboot);
	if (!ok) {
		fwprintf(stderr, L"Driver installation failed (%lu)\n", GetLastError());
		if (created)
			SetupDiCallClassInstaller(DIF_REMOVE, set, &info);
	}
	SetupDiDestroyDeviceInfoList(set);
	return ok ? (reboot ? 3010 : 0) : 1;
}
