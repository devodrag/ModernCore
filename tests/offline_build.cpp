// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#include <cstdio>
#include <fstream>
#include <string>
#include <windows.h>

static std::string ReadFileText(const char *path)
{
	std::ifstream in(path);
	return { std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>() };
}

static bool DisabledStartup()
{
	char tmp[MAX_PATH]{}, dir[MAX_PATH]{};
	if (!GetTempPathA(MAX_PATH, tmp) || !GetTempFileNameA(tmp, "mct", 0, dir) ||
	    !DeleteFileA(dir) || !CreateDirectoryA(dir, nullptr)) return false;
	const std::string base = std::string(dir) + "\\";
	const auto dll = base + "ModernCore.asi", ini = base + "ModernCore.ini", log = base + "ModernCore.log";
	std::ofstream(ini) << "[ModernCore]\nEnabled=0\nTelemetry=0\nLogEnabled=1\nConfigVersion=22\n";
	HMODULE mod = CopyFileA("build\\ModernCore.asi", dll.c_str(), TRUE) ? LoadLibraryA(dll.c_str()) : nullptr;
	const bool ok = mod && GetFileAttributesA(log.c_str()) == INVALID_FILE_ATTRIBUTES;
	if (mod) FreeLibrary(mod);
	DeleteFileA(log.c_str());
	DeleteFileA(ini.c_str());
	DeleteFileA(dll.c_str());
	RemoveDirectoryA(dir);
	return ok;
}

int main()
{
	if (!DisabledStartup()) { puts("FAIL disabled plugin opened a log or could not load"); return 4; }
	const auto build = ReadFileText("build.bat");
	const auto reporter = ReadFileText("src/core/issue_reporter.cpp");
	const auto boot = ReadFileText("src/main.cpp");
	if (build.find("/DMC_OFFLINE") == std::string::npos || build.find("build\\offline") == std::string::npos ||
	    reporter.find("MC_OFFLINE") == std::string::npos) return 1;
	if (boot.find("if (!mc::g_cfg.enabled)") > boot.find("mc::LogInit();")) return 2;
	const auto entry = boot.substr(boot.find("BOOL WINAPI DllMain"));
	if (entry.find("JobSystem::Instance().Shutdown()") != std::string::npos ||
	    entry.find("IssueReportUploadPendingCrashAsync()") != std::string::npos) return 5;
	if (reporter.find("WINHTTP_FLAG_SECURE") == std::string::npos || reporter.find("GetGameDir()") != std::string::npos) return 3;
	puts("Offline build, disabled startup and HTTPS guards PASS");
	return 0;
}
