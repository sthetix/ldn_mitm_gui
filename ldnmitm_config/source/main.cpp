/*
 * ldnmitm_config - configuration applet for ldn_mitm
 *
 * Copyright (c) 2018-2026 ldn_mitm contributors
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms and conditions of the GNU General Public License,
 * version 2, as published by the Free Software Foundation.
 *
 * This program is distributed in the hope it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for
 * more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include <switch.h>
#include <nanovg_dk.h>
#include <nanovg/framework/CMemPool.h>

#include <array>
#include <cstdio>
#include <cstring>
#include <optional>
#include <sys/stat.h>
#include <arpa/inet.h>

#include "ldn.h"

namespace {

    constexpr unsigned Width = 1280;
    constexpr unsigned Height = 720;

    namespace Theme {
        const NVGcolor Background = nvgRGB(17, 31, 40);
        const NVGcolor Panel      = nvgRGB(18, 36, 48);
        const NVGcolor Selected   = nvgRGB(20, 49, 68);
        const NVGcolor Line       = nvgRGB(51, 94, 119);
        const NVGcolor Foreground = nvgRGB(251, 251, 251);
        const NVGcolor Muted      = nvgRGB(190, 208, 214);
        const NVGcolor Accent     = nvgRGB(50, 255, 207);
        const NVGcolor Error      = nvgRGB(250, 58, 93);
        const NVGcolor Warning    = nvgRGB(255, 202, 105);
    }

    struct Rect {
        float x, y, w, h;

        bool Contains(float px, float py) const {
            return px >= x && px < x + w && py >= y && py < y + h;
        }
    };

    constexpr Rect CardLdn    = {  56, 146, 568, 300 };
    constexpr Rect CardLog    = { 656, 146, 568, 300 };
    constexpr Rect BtnToggle  = {  56, 644, 220, 52 };
    constexpr Rect BtnRefresh = { 293, 644, 220, 52 };
    constexpr Rect BtnExport  = { 530, 644, 220, 52 };
    constexpr Rect BtnAbout   = { 767, 644, 220, 52 };
    constexpr Rect BtnExit    = { 1004, 644, 220, 52 };
    constexpr Rect AboutClose = { 700, 530, 300, 52 };

    void FillRect(NVGcontext *vg, float x, float y, float w, float h, NVGcolor color, float radius = 4) {
        nvgBeginPath(vg);
        nvgRoundedRect(vg, x, y, w, h, radius);
        nvgFillColor(vg, color);
        nvgFill(vg);
    }

    void StrokeRect(NVGcontext *vg, float x, float y, float w, float h, NVGcolor color, float radius = 4, float lineWidth = 2) {
        nvgBeginPath(vg);
        nvgRoundedRect(vg, x, y, w, h, radius);
        nvgStrokeColor(vg, color);
        nvgStrokeWidth(vg, lineWidth);
        nvgStroke(vg);
    }

    void Circle(NVGcontext *vg, float x, float y, float radius, NVGcolor color) {
        nvgBeginPath(vg);
        nvgCircle(vg, x, y, radius);
        nvgFillColor(vg, color);
        nvgFill(vg);
    }

    void Text(NVGcontext *vg, float x, float y, const char *text, float size, NVGcolor color = Theme::Foreground) {
        nvgFontFace(vg, "switch-standard");
        nvgFontSize(vg, size);
        nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_TOP);
        nvgFillColor(vg, color);
        nvgText(vg, x, y, text, nullptr);
    }

    void TextBox(NVGcontext *vg, float x, float y, float width, const char *text, float size, NVGcolor color) {
        nvgFontFace(vg, "switch-standard");
        nvgFontSize(vg, size);
        nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_TOP);
        nvgFillColor(vg, color);
        nvgTextBox(vg, x, y, width, text, nullptr);
    }

    void Button(NVGcontext *vg, const Rect &rect, const char *key, const char *label, bool active) {
        FillRect(vg, rect.x, rect.y, rect.w, rect.h, Theme::Selected, 12);
        const NVGcolor ink = active ? Theme::Foreground : Theme::Muted;
        FillRect(vg, rect.x + 14, rect.y + 12, 28, 28, Theme::Panel, 7);
        Text(vg, rect.x + (std::strlen(key) > 1 ? 18 : 22), rect.y + 15, key, std::strlen(key) > 1 ? 14 : 18, ink);
        Text(vg, rect.x + 54, rect.y + 15, label, 19, ink);
    }

    void Switch(NVGcontext *vg, float x, float y, bool on) {
        FillRect(vg, x, y, 64, 34, on ? Theme::Accent : Theme::Line, 17);
        Circle(vg, x + (on ? 47 : 17), y + 17, 12, on ? Theme::Background : Theme::Muted);
    }

    struct AppState {
        bool hasConfig = false;
        Result configError = 0;

        u32 enabled = 0;
        u32 logging = 0;

        char version[32] = "unknown";
        char ams[48] = "Atmosphere unknown";
        char firmware[32] = "Firmware unknown";
        char ip[32] = "No network";
        char logInfo[64] = "Log not found";
        bool logExists = false;
        u64 logSize = 0;

        int selected = 0;
        bool about = false;

        char message[160] = "";
        bool messageIsError = false;
        int messageFrames = 0;
        bool exitRequested = false;
    };

    Service g_ldnSrv;
    LdnMitmConfigService g_ldnConfig;
    bool g_ldnSrvOpen = false;

    void CloseConfig() {
        if (g_ldnSrvOpen) {
            serviceClose(&g_ldnSrv);
            g_ldnSrvOpen = false;
        }
    }

    Result OpenConfig() {
        Result rc = ldnMitmGetConfig(&g_ldnConfig);
        if (R_SUCCEEDED(rc)) {
            return rc;
        }

        Result namedRc = rc;
        rc = smGetService(&g_ldnSrv, "ldn:u");
        if (R_FAILED(rc)) {
            return namedRc;
        }
        g_ldnSrvOpen = true;

        rc = ldnMitmGetConfigFromService(&g_ldnSrv, &g_ldnConfig);
        if (R_FAILED(rc)) {
            CloseConfig();
        }

        return rc;
    }

    void SetMessage(AppState &state, bool error, const char *text) {
        std::snprintf(state.message, sizeof(state.message), "%s", text);
        state.messageIsError = error;
        state.messageFrames = 240;
    }

    void LoadInfo(AppState &state) {
        u64 amsVersion = 0;
        char mode = '?';
        if (R_SUCCEEDED(splInitialize())) {
            u64 emummcType = 0;
            if (R_SUCCEEDED(splGetConfig(static_cast<SplConfigItem>(65000), &amsVersion))) {
                if (R_SUCCEEDED(splGetConfig(static_cast<SplConfigItem>(65007), &emummcType))) {
                    mode = emummcType != 0 ? 'E' : 'S';
                }
                std::snprintf(state.ams, sizeof(state.ams), "AMS %u.%u.%u | %c",
                    static_cast<unsigned>((amsVersion >> 56) & 0xFF),
                    static_cast<unsigned>((amsVersion >> 48) & 0xFF),
                    static_cast<unsigned>((amsVersion >> 40) & 0xFF),
                    mode);
            }
            splExit();
        }

        const u32 hosVersion = hosversionGet();
        std::snprintf(state.firmware, sizeof(state.firmware), "%u.%u.%u",
            HOSVER_MAJOR(hosVersion), HOSVER_MINOR(hosVersion), HOSVER_MICRO(hosVersion));

        if (R_SUCCEEDED(nifmInitialize(NifmServiceType_User))) {
            u32 address = 0;
            if (R_SUCCEEDED(nifmGetCurrentIpAddress(&address)) && address != 0) {
                const u32 host = ntohl(address);
                std::snprintf(state.ip, sizeof(state.ip), "%u.%u.%u.%u",
                    (host >> 24) & 0xFF, (host >> 16) & 0xFF, (host >> 8) & 0xFF, host & 0xFF);
            } else {
                std::snprintf(state.ip, sizeof(state.ip), "No network");
            }
            nifmExit();
        } else {
            std::snprintf(state.ip, sizeof(state.ip), "Unavailable");
        }

        struct stat info {};
        if (stat("sdmc:/ldn_mitm.log", &info) == 0 && S_ISREG(info.st_mode)) {
            state.logExists = true;
            state.logSize = static_cast<u64>(info.st_size);
            if (state.logSize < 1024) {
                std::snprintf(state.logInfo, sizeof(state.logInfo), "%llu B", static_cast<unsigned long long>(state.logSize));
            } else if (state.logSize < 1024 * 1024) {
                std::snprintf(state.logInfo, sizeof(state.logInfo), "%.1f KB", static_cast<double>(state.logSize) / 1024.0);
            } else {
                std::snprintf(state.logInfo, sizeof(state.logInfo), "%.1f MB", static_cast<double>(state.logSize) / (1024.0 * 1024.0));
            }
        } else {
            state.logExists = false;
            state.logSize = 0;
            std::snprintf(state.logInfo, sizeof(state.logInfo), "Not found");
        }
    }

    Result RefreshStatus(AppState &state) {
        if (!state.hasConfig) {
            return 0;
        }

        Result rc = ldnMitmGetVersion(&g_ldnConfig, state.version);
        if (R_FAILED(rc)) {
            return rc;
        }
        rc = ldnMitmGetLogging(&g_ldnConfig, &state.logging);
        if (R_FAILED(rc)) {
            return rc;
        }
        rc = ldnMitmGetEnabled(&g_ldnConfig, &state.enabled);
        if (R_FAILED(rc)) {
            return rc;
        }

        return 0;
    }

    void ToggleSelected(AppState &state) {
        if (!state.hasConfig) {
            return;
        }

        Result rc;
        if (state.selected == 0) {
            const bool next = state.enabled == 0;
            rc = ldnMitmSetEnabled(&g_ldnConfig, next ? 1 : 0);
            if (R_SUCCEEDED(rc)) {
                state.enabled = next ? 1 : 0;
                SetMessage(state, false, next ? "ldn_mitm enabled" : "ldn_mitm disabled");
            } else {
                SetMessage(state, true, "Failed to change ldn_mitm state");
            }
        } else {
            const bool next = state.logging == 0;
            rc = ldnMitmSetLogging(&g_ldnConfig, next ? 1 : 0);
            if (R_SUCCEEDED(rc)) {
                state.logging = next ? 1 : 0;
                SetMessage(state, false, next ? "Logging enabled" : "Logging disabled");
            } else {
                SetMessage(state, true, "Failed to change logging state");
            }
        }

        if (R_FAILED(rc)) {
            char text[96];
            std::snprintf(text, sizeof(text), "Service error: 0x%08x", rc);
            SetMessage(state, true, text);
        }
    }

    void ExportLog(AppState &state) {
        if (!state.hasConfig) {
            return;
        }

        u64 size = 0;
        const Result rc = ldnMitmSaveLogToFile(&g_ldnConfig, &size);
        if (R_SUCCEEDED(rc) && size == 0 && !state.logExists) {
            SetMessage(state, true, "No log file yet. Enable logging first.");
        } else if (R_SUCCEEDED(rc)) {
            char text[128];
            std::snprintf(text, sizeof(text), "Exported to sdmc:/ldn_mitm_export.log (%llu B)",
                static_cast<unsigned long long>(size));
            SetMessage(state, false, text);
            LoadInfo(state);
        } else {
            char text[96];
            std::snprintf(text, sizeof(text), "Export failed: 0x%08x", rc);
            SetMessage(state, true, text);
        }
    }

    void DrawHeader(NVGcontext *vg, const AppState &state) {
        FillRect(vg, 56, 42, 4, 40, Theme::Accent, 2);
        Text(vg, 76, 37, "ldn_mitm", 36);
        Text(vg, 56, 96, "Local wireless over LAN", 18, Theme::Muted);

        if (state.message[0] != '\0' && state.messageFrames > 0) {
            const NVGcolor color = state.messageIsError ? Theme::Error : Theme::Accent;
            FillRect(vg, 680, 38, 544, 46, Theme::Panel, 10);
            StrokeRect(vg, 680, 38, 544, 46, color, 10, 1.5f);
            TextBox(vg, 696, 52, 512, state.message, 16, state.messageIsError ? Theme::Error : Theme::Foreground);
        } else {
            FillRect(vg, 1000, 49, 224, 32, Theme::Selected, 16);
            Text(vg, 1018, 56, "LAN PLAY / UDP", 15, Theme::Accent);
        }
    }

    void DrawCard(NVGcontext *vg, const Rect &rect, const char *label, const char *title,
                  bool on, const char *description, bool selected) {
        FillRect(vg, rect.x, rect.y, rect.w, rect.h, Theme::Panel, 20);
        if (selected) {
            StrokeRect(vg, rect.x + 1, rect.y + 1, rect.w - 2, rect.h - 2, Theme::Accent, 19, 2);
        }

        Text(vg, rect.x + 32, rect.y + 28, label, 15, Theme::Muted);
        Text(vg, rect.x + 32, rect.y + 54, title, 28);

        const NVGcolor stateColor = on ? Theme::Accent : Theme::Muted;
        Circle(vg, rect.x + 38, rect.y + 128, 6, stateColor);
        Text(vg, rect.x + 54, rect.y + 104, on ? "ON" : "OFF", 44, stateColor);

        Switch(vg, rect.x + rect.w - 96, rect.y + 28, on);

        TextBox(vg, rect.x + 32, rect.y + 182, rect.w - 64, description, 18, Theme::Muted);

        if (selected) {
            Text(vg, rect.x + 32, rect.y + 254, "A / tap to toggle", 15, Theme::Accent);
        }
    }

    void DrawInfoPanel(NVGcontext *vg, const AppState &state) {
        FillRect(vg, 56, 470, 1168, 150, Theme::Panel, 16);
        Text(vg, 80, 488, "SYSTEM", 15, Theme::Muted);

        const float labelX = 80;
        const float labelX2 = 640;

        struct Row {
            float x;
            float y;
            const char *label;
            const char *value;
        };

        const Row rows[] = {
            { labelX,  520, "ldn_mitm",   state.version },
            { labelX,  552, "Atmosphere", state.ams },
            { labelX,  584, "Firmware",   state.firmware },
            { labelX2, 520, "Network",    state.ip },
            { labelX2, 552, "Log file",   state.logInfo },
            { labelX2, 584, "Developer",  "DefenderOfHyrule" },
        };

        for (const auto &row : rows) {
            Text(vg, row.x, row.y, row.label, 15, Theme::Muted);
            Text(vg, row.x + 112, row.y - 3, row.value, 19);
        }
    }

    void DrawHome(NVGcontext *vg, const AppState &state) {
        DrawCard(vg, CardLdn, "LOCAL WIRELESS", "ldn_mitm", state.enabled != 0,
            state.enabled != 0
                ? "LAN play is active. The ldn service is bridged to UDP."
                : "Stock ldn service in use. LAN play is disabled.",
            state.selected == 0);

        DrawCard(vg, CardLog, "DIAGNOSTICS", "Logging", state.logging != 0,
            state.logging != 0
                ? "Writing to sdmc:/ldn_mitm.log."
                : "Logging is off. No new entries are written.",
            state.selected == 1);

        DrawInfoPanel(vg, state);

        Button(vg, BtnToggle, "A", state.selected == 0
            ? (state.enabled ? "Disable ldn_mitm" : "Enable ldn_mitm")
            : (state.logging ? "Disable logging" : "Enable logging"), true);
        Button(vg, BtnRefresh, "Y", "Refresh", true);
        Button(vg, BtnExport, "X", "Export log", state.logExists);
        Button(vg, BtnAbout, "ZR", "About", true);
        Button(vg, BtnExit, "+", "Exit", true);
    }

    void DrawError(NVGcontext *vg, const AppState &state) {
        FillRect(vg, 200, 170, 880, 380, Theme::Panel, 22);
        Text(vg, 240, 206, "ldn_mitm is not loaded", 32, Theme::Error);
        TextBox(vg, 240, 266, 800,
            "Make sure the sysmodule is installed in atmosphere/contents/4200000000000010 and the console has been rebooted.",
            22, Theme::Foreground);
        TextBox(vg, 240, 348, 800,
            "This applet talks to ldn_mitm through the ldnmitm service. Without the sysmodule there is nothing to configure.",
            18, Theme::Muted);

        char text[96];
        std::snprintf(text, sizeof(text), "Service error: 0x%08x", state.configError);
        Text(vg, 240, 430, text, 18, Theme::Warning);

        Button(vg, { 240, 480, 300, 52 }, "Y", "Retry", true);
        Button(vg, { 640, 480, 300, 52 }, "+", "Exit", true);
    }

    void DrawAbout(NVGcontext *vg, const AppState &state) {
        FillRect(vg, 0, 0, Width, Height, nvgRGBA(0, 0, 0, 210), 0);
        FillRect(vg, 240, 110, 800, 500, Theme::Panel, 22);

        Text(vg, 280, 140, "About ldn_mitm GUI", 32, Theme::Accent);
        Text(vg, 280, 202, "Developer: DefenderOfHyrule", 22);
        Text(vg, 280, 240, "App version: " VERSION_STRING, 20, Theme::Muted);

        char text[128];
        std::snprintf(text, sizeof(text), "Sysmodule: %s", state.version);
        Text(vg, 280, 272, text, 20, Theme::Muted);
        std::snprintf(text, sizeof(text), "Atmosphere: %s", state.ams);
        Text(vg, 280, 304, text, 20, Theme::Muted);
        std::snprintf(text, sizeof(text), "Firmware: %s", state.firmware);
        Text(vg, 280, 336, text, 20, Theme::Muted);

        TextBox(vg, 280, 386, 720,
            "Configuration applet for ldn_mitm, the local wireless LAN bridge. Changes apply immediately to the running sysmodule.",
            21, Theme::Foreground);
        Text(vg, 280, 470, "github.com/sthetix/ldn_mitm_gui", 18, Theme::Accent);

        Button(vg, AboutClose, "B", "Close", true);
    }

    class Display {
        dk::UniqueDevice device;
        dk::UniqueQueue queue;
        dk::UniqueCmdBuf commands;
        dk::UniqueSwapchain swapchain;
        std::optional<CMemPool> images, code, data;
        CMemPool::Handle commandMemory, stencilMemory;
        std::array<CMemPool::Handle, 2> framebufferMemory;
        dk::Image stencil;
        std::array<dk::Image, 2> framebuffers;
        std::optional<nvg::DkRenderer> renderer;
        NVGcontext *vg = nullptr;

    public:
        Display() {
            device = dk::DeviceMaker{}.create();
            queue = dk::QueueMaker{device}.setFlags(DkQueueFlags_Graphics).create();
            images.emplace(device, DkMemBlockFlags_GpuCached | DkMemBlockFlags_Image, 16 * 1024 * 1024);
            code.emplace(device, DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached | DkMemBlockFlags_Code, 128 * 1024);
            data.emplace(device, DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached, 1024 * 1024);

            commands = dk::CmdBufMaker{device}.create();
            commandMemory = data->allocate(0x1000);
            commands.addMemory(commandMemory.getMemBlock(), commandMemory.getOffset(), commandMemory.getSize());

            dk::ImageLayout layout;
            dk::ImageLayoutMaker{device}
                .setFlags(DkImageFlags_UsageRender | DkImageFlags_HwCompression)
                .setFormat(DkImageFormat_S8)
                .setDimensions(Width, Height)
                .initialize(layout);
            stencilMemory = images->allocate(layout.getSize(), layout.getAlignment());
            stencil.initialize(layout, stencilMemory.getMemBlock(), stencilMemory.getOffset());

            dk::ImageLayoutMaker{device}
                .setFlags(DkImageFlags_UsageRender | DkImageFlags_UsagePresent | DkImageFlags_HwCompression)
                .setFormat(DkImageFormat_RGBA8_Unorm)
                .setDimensions(Width, Height)
                .initialize(layout);

            std::array<DkImage const *, 2> targets;
            for (unsigned i = 0; i < framebuffers.size(); i++) {
                framebufferMemory[i] = images->allocate(layout.getSize(), layout.getAlignment());
                framebuffers[i].initialize(layout, framebufferMemory[i].getMemBlock(), framebufferMemory[i].getOffset());
                targets[i] = &framebuffers[i];
            }

            swapchain = dk::SwapchainMaker{device, nwindowGetDefault(), targets}.create();
            renderer.emplace(Width, Height, device, queue, *images, *code, *data);
            vg = nvgCreateDk(&*renderer, NVG_ANTIALIAS | NVG_STENCIL_STROKES);
            if (vg == nullptr) {
                fatalThrow(MAKERESULT(Module_Libnx, LibnxError_OutOfMemory));
            }

            PlFontData font{};
            Result rc = plGetSharedFontByType(&font, PlSharedFontType_Standard);
            if (R_FAILED(rc)) {
                fatalThrow(rc);
            }
            if (nvgCreateFontMem(vg, "switch-standard", static_cast<u8 *>(font.address), font.size, 0) < 0) {
                fatalThrow(MAKERESULT(Module_Libnx, LibnxError_OutOfMemory));
            }
        }

        ~Display() {
            queue.waitIdle();
            nvgDeleteDk(vg);
            renderer.reset();
            commands.clear();
            swapchain.destroy();
            commands.destroy();
            commandMemory.destroy();
            for (auto &memory : framebufferMemory) {
                memory.destroy();
            }
            stencilMemory.destroy();
        }

        void Draw(const AppState &state) {
            queue.waitIdle();
            commands.clear();

            const int slot = queue.acquireImage(swapchain);
            dk::ImageView color{framebuffers[slot]}, depth{stencil};
            commands.bindRenderTargets(&color, &depth);
            commands.setViewports(0, {{ 0, 0, Width, Height, 0, 1 }});
            commands.setScissors(0, {{ 0, 0, Width, Height }});
            commands.clearColor(0, DkColorMask_RGBA, 0, 0, 0, 1);
            commands.clearDepthStencil(true, 1, 0xFF, 0);

            dk::RasterizerState rasterizer;
            dk::ColorState colors;
            dk::ColorWriteState writes;
            commands.bindRasterizerState(rasterizer);
            commands.bindColorState(colors);
            commands.bindColorWriteState(writes);

            queue.submitCommands(commands.finishList());

            nvgBeginFrame(vg, Width, Height, 1.0f);
            FillRect(vg, 0, 0, Width, Height, Theme::Background, 0);
            DrawHeader(vg, state);

            if (state.hasConfig) {
                DrawHome(vg, state);
            } else {
                DrawError(vg, state);
            }

            if (state.about) {
                DrawAbout(vg, state);
            }

            nvgEndFrame(vg);
            queue.presentImage(swapchain, slot);
        }
    };

    void ConsoleWaitExit(const char *reason) {
        std::printf("\n%s\n\nPress + to exit.\n", reason);
        PadState pad;
        padConfigureInput(8, HidNpadStyleSet_NpadStandard);
        padInitializeAny(&pad);
        while (appletMainLoop()) {
            padUpdate(&pad);
            if (padGetButtonsDown(&pad) & HidNpadButton_Plus) {
                break;
            }
            consoleUpdate(NULL);
        }
    }

    void ConsolePrintStatus() {
        u32 enabled = 0;
        u32 logging = 0;
        char version[32] = "unknown";
        ldnMitmGetVersion(&g_ldnConfig, version);
        ldnMitmGetLogging(&g_ldnConfig, &logging);
        ldnMitmGetEnabled(&g_ldnConfig, &enabled);

        consoleClear();
        std::printf("\x1b[1;37mldn_mitm config %s\x1b[0m\n", VERSION_STRING);
        std::printf("sysmodule: %s\n\n", version);
        std::printf("ldn_mitm  (Y): %s\n", enabled ? "\x1b[32mON\x1b[0m" : "\x1b[31mOFF\x1b[0m");
        std::printf("Logging   (X): %s\n\n", logging ? "\x1b[32mON\x1b[0m" : "\x1b[31mOFF\x1b[0m");
        std::printf("X toggle logging, Y toggle ldn_mitm\n");
        std::printf("Stick click export log, + exit\n\n");
        std::printf("Text mode: launch this app in title override\n");
        std::printf("(hold R while opening a game) for the full GUI.\n");
    }

    int RunConsole() {
        consoleInit(NULL);
        consoleClear();

        const Result rc = OpenConfig();
        if (R_FAILED(rc)) {
            char text[96];
            std::snprintf(text, sizeof(text), "ldn_mitm is not loaded (0x%08x).\nInstall the sysmodule and reboot.", rc);
            ConsoleWaitExit(text);
            consoleExit(NULL);
            CloseConfig();
            return 1;
        }

        padConfigureInput(8, HidNpadStyleSet_NpadStandard);
        PadState pad;
        padInitializeAny(&pad);
        ConsolePrintStatus();

        while (appletMainLoop()) {
            padUpdate(&pad);
            const u64 down = padGetButtonsDown(&pad);

            if (down & HidNpadButton_Plus) {
                break;
            }
            if (down & HidNpadButton_X) {
                u32 enabled = 0;
                if (R_SUCCEEDED(ldnMitmGetLogging(&g_ldnConfig, &enabled))) {
                    ldnMitmSetLogging(&g_ldnConfig, enabled ? 0 : 1);
                }
                ConsolePrintStatus();
            }
            if (down & HidNpadButton_Y) {
                u32 enabled = 0;
                if (R_SUCCEEDED(ldnMitmGetEnabled(&g_ldnConfig, &enabled))) {
                    ldnMitmSetEnabled(&g_ldnConfig, enabled ? 0 : 1);
                }
                ConsolePrintStatus();
            }
            if (down & HidNpadButton_StickL) {
                u64 size = 0;
                const Result exportRc = ldnMitmSaveLogToFile(&g_ldnConfig, &size);
                ConsolePrintStatus();
                if (R_SUCCEEDED(exportRc)) {
                    std::printf("\nExported to sdmc:/ldn_mitm_export.log (%llu B)\n", static_cast<unsigned long long>(size));
                } else {
                    std::printf("\nExport failed: 0x%08x\n", exportRc);
                }
            }

            consoleUpdate(NULL);
        }

        serviceClose(&g_ldnConfig.s);
        CloseConfig();
        consoleExit(NULL);
        return 0;
    }

    void HandleTouch(AppState &state, float x, float y) {
        if (state.about) {
            if (AboutClose.Contains(x, y)) {
                state.about = false;
            }
            return;
        }

        if (!state.hasConfig) {
            if (Rect{ 240, 480, 300, 52 }.Contains(x, y)) {
                const Result rc = OpenConfig();
                state.hasConfig = R_SUCCEEDED(rc);
                state.configError = rc;
                if (state.hasConfig) {
                    RefreshStatus(state);
                    LoadInfo(state);
                }
            } else if (Rect{ 640, 480, 300, 52 }.Contains(x, y)) {
                state.exitRequested = true;
            }
            return;
        }

        if (CardLdn.Contains(x, y) || CardLog.Contains(x, y)) {
            state.selected = CardLdn.Contains(x, y) ? 0 : 1;
            ToggleSelected(state);
        } else if (BtnToggle.Contains(x, y)) {
            ToggleSelected(state);
        } else if (BtnRefresh.Contains(x, y)) {
            RefreshStatus(state);
            LoadInfo(state);
            SetMessage(state, false, "Refreshed");
        } else if (BtnExport.Contains(x, y)) {
            ExportLog(state);
        } else if (BtnAbout.Contains(x, y)) {
            state.about = true;
        } else if (BtnExit.Contains(x, y)) {
            state.exitRequested = true;
        }
    }

}

int RunGui() {
    AppState state;

    Result rc = romfsInit();
    if (R_FAILED(rc)) {
        fatalThrow(rc);
    }
    rc = plInitialize(PlServiceType_User);
    if (R_FAILED(rc)) {
        romfsExit();
        fatalThrow(rc);
    }

    {
        Display display;

        padConfigureInput(8, HidNpadStyleSet_NpadStandard);
        PadState pad;
        padInitializeAny(&pad);
        hidInitializeTouchScreen();

        rc = OpenConfig();
        state.hasConfig = R_SUCCEEDED(rc);
        state.configError = rc;
        if (state.hasConfig) {
            RefreshStatus(state);
        }
        LoadInfo(state);

        bool touching = false;
        int frame = 0;

        while (appletMainLoop()) {
            padUpdate(&pad);
            const u64 down = padGetButtonsDown(&pad);

            HidTouchScreenState touchState{};
            hidGetTouchScreenStates(&touchState, 1);
            const bool pressed = touchState.count == 1 && !touching;
            touching = touchState.count != 0;

            if (state.about) {
                if (down & (HidNpadButton_B | HidNpadButton_Plus)) {
                    state.about = false;
                }
            } else if (!state.hasConfig) {
                if (down & HidNpadButton_Plus) {
                    break;
                }
                if (down & HidNpadButton_Y) {
                    rc = OpenConfig();
                    state.hasConfig = R_SUCCEEDED(rc);
                    state.configError = rc;
                    if (state.hasConfig) {
                        RefreshStatus(state);
                        LoadInfo(state);
                        SetMessage(state, false, "Connected to ldn_mitm");
                    }
                }
            } else {
                if (down & (HidNpadButton_Up | HidNpadButton_Down | HidNpadButton_Left | HidNpadButton_Right)) {
                    state.selected ^= 1;
                }
                if (down & HidNpadButton_A) {
                    ToggleSelected(state);
                }
                if (down & HidNpadButton_Y) {
                    RefreshStatus(state);
                    LoadInfo(state);
                    SetMessage(state, false, "Refreshed");
                }
                if (down & HidNpadButton_X) {
                    ExportLog(state);
                }
                if (down & HidNpadButton_ZR) {
                    state.about = true;
                }
                if (down & HidNpadButton_Plus) {
                    break;
                }
            }

            if (pressed) {
                HandleTouch(state, static_cast<float>(touchState.touches[0].x), static_cast<float>(touchState.touches[0].y));
            }

            if (++frame % 30 == 0 && state.hasConfig) {
                RefreshStatus(state);
            }
            if (state.messageFrames > 0) {
                state.messageFrames--;
            }

            if (state.exitRequested) {
                break;
            }

            display.Draw(state);
        }
    }

    if (state.hasConfig) {
        serviceClose(&g_ldnConfig.s);
    }
    CloseConfig();
    plExit();
    romfsExit();
    return 0;
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;

    if (appletGetAppletType() == AppletType_Application) {
        return RunGui();
    }

    return RunConsole();
}
