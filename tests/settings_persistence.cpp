// Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
#include "core/config.cpp"
#include "ui/overlay_commands.cpp"

namespace mc {
void LogInfo(const char *, ...) {}
void UiSetHudVisible(bool) {}
void SendSampChatInfo(const char *) {}
bool RegisterSampCommand(const char *, void(__cdecl *)(const char *)) { return false; }
void DebugSessionStopNow() {}
void DebugSessionStart(uint32_t, const char *, bool) {}
namespace ui { void ToggleOverlayMenu() {} }
}

int main()
{
	using namespace mc;
	char tmp[MAX_PATH]{};
	if (!GetTempPathA(MAX_PATH, tmp) || !GetTempFileNameA(tmp, "mca", 0, g_iniPath)) return 2;
	FILE *fp{};
	if (fopen_s(&fp, g_iniPath, "wb")) return 2;
	fputs("[ModernCore]\r\nConfigVersion=22\r\nMaxFps=1\r\nTelemetry=0\r\nLogEnabled=0\r\nHudToggleKey=0x30\r\n", fp);
	fclose(fp);
	int failures = 0;
	auto check = [&](bool ok, const char *why) {
		if (!ok) { ++failures; printf("FAIL %s\n", why); }
	};
	LoadConfig();
	check(GetMaxFps() == 0u, "reject invalid INI limit");
	SaveConfig();
	LoadConfig();
	check(g_cfg.hudToggleVk == '0', "preserve top row zero across INI save");
	check(ParseKeyNameToVk("0") == 0u, "legacy disabled binding");
	for (uint32_t key = 0; key <= 254; ++key) {
		char text[16]{};
		FormatVkName(key, text, sizeof(text));
		if (ParseKeyNameToVk(text) != key) { ++failures; printf("FAIL key %u (%s)\n", key, text); }
	}
	ui::hkCmdMc("reset");
	LoadConfig();
	check(!g_cfg.telemetry && !g_cfg.autoHitchReport && !g_cfg.logEnabled, "reset preserves reporting and logging choices");
	check(!Config{}.telemetry, "fresh installs require opt-in");
	const Config before = g_cfg;
	RefreshRenderConfig();
	g_cfg.simHz = 400;
	strcpy_s(g_cfg.hudToggleKeyName, "F3");
	PublishConfig();
	check(FrameConfig().simHz == before.simHz && !strcmp(FrameConfig().hudToggleKeyName, "F12"), "current frame is stable");
	RefreshRenderConfig();
	check(FrameConfig().simHz == 400 && !strcmp(FrameConfig().hudToggleKeyName, "F3"), "next frame receives complete settings");
	g_frameConfig = nullptr;
	g_cfg = before;
	PublishConfig();
	ui::hkCmdMc("fse 2");
	ui::hkCmdMc("cam typo");
	ui::hkCmdMc("lang typo");
	ui::hkCmdMc("fps 144 extra");
	ui::hkCmdMc("pedtick 60 extra");
	ui::hkCmdMc("tick 42 extra");
	LoadConfig();
	check(before.exclusiveFullscreen == g_cfg.exclusiveFullscreen, "bad fse");
	check(before.cameraInterp == g_cfg.cameraInterp, "bad cam");
	check(before.language == g_cfg.language, "bad language");
	check(before.maxFps == GetMaxFps(), "bad FPS");
	check(before.simHz == g_cfg.simHz && before.pedTickHz == g_cfg.pedTickHz, "bad tick rates");
	ui::hkCmdMc("ab hiz");
	check(g_cfg.hiZCulling != before.hiZCulling, "live A/B toggle");
	ui::hkCmdMc("fps 120  \t");
	LoadConfig();
	check(GetMaxFps() == 120u && g_cfg.hiZCulling == before.hiZCulling, "unrelated save excludes live A/B");
	ui::hkCmdMc("cam 0");
	ui::hkCmdMc("fse");
	ui::hkCmdMc("lang en");
	ui::hkCmdMc("tick 250");
	ui::hkCmdMc("cbug 0");
	LoadConfig();
	check(!g_cfg.cameraInterp && g_cfg.exclusiveFullscreen && g_cfg.language == 1u, "valid switches");
	check(g_cfg.simHz == 250 && g_cfg.pedTickHz == 0, "valid rates");
	if (fopen_s(&fp, g_iniPath, "wb")) return 2;
	fputs("[ModernCore]\r\nConfigVersion=22\r\nSimHz=31junk\r\nPedTick=299bad\r\nTelemetry=1oops\r\n", fp);
	fclose(fp);
	LoadConfig();
	check(g_cfg.simHz == DetectDefaultSimHz() && g_cfg.pedTickHz == 100u, "reject malformed INI tick rates");
	check(!AutoReportsEnabled(), "malformed value cannot enable reports");
	if (fopen_s(&fp, g_iniPath, "wb")) return 2;
	fputs("[ModernCore]\r\nConfigVersion=20\r\nCbugTicks=243\r\nAutoHitchReport=1\r\n", fp);
	fclose(fp);
	LoadConfig();
	check(g_cfg.pedTickHz == 243 && AutoReportsEnabled(), "legacy tick rate and reporting choice");
	DeleteFileA(g_iniPath);
	return failures != 0;
}
