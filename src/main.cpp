// Citron Spoofer — entry point: borderless window + D3D11 + ImGui bootstrap and frame loop.
#include "citron/app.h"
#include "citron/theme.h"
#include "citron/logo.h"
#include "citron/log.h"
#include "citron/paths.h"
#include "citron/spoofer.h"
#include "imgui.h"
#include "backends/imgui_impl_win32.h"
#include "backends/imgui_impl_dx11.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <string>
#include <vector>

using namespace citron;

namespace {

struct InstanceLease {
    HANDLE handle = nullptr; bool owned = false;
    ~InstanceLease() { if (handle) { if (owned) ReleaseMutex(handle); CloseHandle(handle); } }
};

bool AcquireSingleInstance(InstanceLease& lease) {
    HANDLE handle = CreateMutexW(nullptr, TRUE, L"Local\\CitronSpoofer.SingleInstance.7C31A9E2");
    if (!handle) return false;
    if (GetLastError() != ERROR_ALREADY_EXISTS) { lease.handle = handle; lease.owned = true; return true; }
    platform::ActivateExistingInstance(1500);
    CloseHandle(handle);
    return false;
}

void BeginScaledUiFrame(platform::Window& win) {
    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGuiIO& io = ImGui::GetIO();
    const float scale = win.scale > 0.f ? win.scale : 1.f;
    io.DisplaySize = ImVec2(layout::WinW, layout::WinH);
    io.DisplayFramebufferScale = ImVec2(scale, scale);
    ImGui::GetStyle().CircleTessellationMaxError = 0.30f / (scale > 1.f ? scale : 1.f);
    POINT mouse{};
    if (GetCursorPos(&mouse) && ScreenToClient(win.hwnd, &mouse)) {
        RECT client{}; GetClientRect(win.hwnd, &client);
        if (GetCapture() == win.hwnd || PtInRect(&client, mouse))
            io.AddMousePosEvent((float)mouse.x / scale, (float)mouse.y / scale);
        else
            io.AddMousePosEvent(-3.4e38f, -3.4e38f);
    }
    ImGui::NewFrame();
}

void RenderResizeFrame(platform::Window& w, void* ctx) {
    App* app = static_cast<App*>(ctx);
    BeginScaledUiFrame(w);
    app->Render(w);
    ImGui::Render();
    float c[4] = { 0x0d/255.f, 0x10/255.f, 0x0a/255.f, 1.f };
    platform::BeginRender(w, c);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    platform::EndRender(w);
}

void SaveBackbufferBMP(platform::Window& win, const char* path) {
    ID3D11Texture2D* back = nullptr;
    if (FAILED(win.swapchain->GetBuffer(0, IID_PPV_ARGS(&back))) || !back) return;
    D3D11_TEXTURE2D_DESC d; back->GetDesc(&d);
    D3D11_TEXTURE2D_DESC sd = d;
    sd.Usage = D3D11_USAGE_STAGING; sd.BindFlags = 0; sd.CPUAccessFlags = D3D11_CPU_ACCESS_READ; sd.MiscFlags = 0;
    ID3D11Texture2D* stg = nullptr;
    if (FAILED(win.device->CreateTexture2D(&sd, nullptr, &stg)) || !stg) { back->Release(); return; }
    win.context->CopyResource(stg, back);
    D3D11_MAPPED_SUBRESOURCE m;
    if (SUCCEEDED(win.context->Map(stg, 0, D3D11_MAP_READ, 0, &m))) {
        int W = (int)d.Width, H = (int)d.Height;
        std::vector<unsigned char> px(W * H * 4);
        for (int y = 0; y < H; y++) {
            const unsigned char* row = (const unsigned char*)m.pData + y * m.RowPitch;
            for (int x = 0; x < W; x++) {
                unsigned char* o = &px[(y * W + x) * 4];
                o[0] = row[x*4+2]; o[1] = row[x*4+1]; o[2] = row[x*4+0]; o[3] = row[x*4+3];
            }
        }
        win.context->Unmap(stg, 0);
        if (FILE* f = fopen(path, "wb")) {
            int dataSize = W * H * 4;
            unsigned char fh[14] = {'B','M'}; int fsz = 14 + 40 + dataSize;
            memcpy(fh+2,&fsz,4); int off = 54; memcpy(fh+10,&off,4);
            unsigned char ih[40] = {0}; int v;
            v=40; memcpy(ih,&v,4); v=W; memcpy(ih+4,&v,4); v=-H; memcpy(ih+8,&v,4);
            ih[12]=1; ih[14]=32; memcpy(ih+20,&dataSize,4);
            fwrite(fh,1,14,f); fwrite(ih,1,40,f); fwrite(px.data(),1,dataSize,f); fclose(f);
        }
    }
    stg->Release(); back->Release();
}

Scene ParseScene(const char* v) {
    struct { const char* n; Scene s; } map[] = {
        {"auto", Scene::Auto}, {"autoApplied", Scene::AutoApplied}, {"hover", Scene::Hover},
        {"manual", Scene::Manual}, {"manualApplied", Scene::ManualApplied}, {"zero", Scene::Zero},
        {"hidden", Scene::Hidden}, {"waiting", Scene::Waiting},
        {"unsupported", Scene::Unsupported}, {"settings", Scene::Settings},
        {"updateAvailable", Scene::UpdateAvailable}, {"updateDownloading", Scene::UpdateDownloading},
        {"updateReady", Scene::UpdateReady}, {"updateFailed", Scene::UpdateFailed},
    };
    for (auto& e : map) if (!std::strncmp(v, e.n, std::strlen(e.n)) &&
                            (v[std::strlen(e.n)] == 0 || v[std::strlen(e.n)] == ' ')) return e.s;
    return Scene::Live;
}

// Headless logic probe: attach, detect, count (and optionally spoof), write JSON + best-effort stdout.
int RunProbe(bool doSpoof) {
    spoof::Engine e;
    spoof::Engine::ProbeResult r = e.Probe(doSpoof);
    char buf[2048];
    std::snprintf(buf, sizeof(buf),
        "{\n"
        "  \"running\": %s,\n"
        "  \"attached\": %s,\n"
        "  \"canWrite\": %s,\n"
        "  \"supported\": %s,\n"
        "  \"version\": \"%s\",\n"
        "  \"credentialId\": \"%s\",\n"
        "  \"scannedId\": \"%s\",\n"
        "  \"matchesBefore\": %d,\n"
        "  \"spoofedId\": \"%s\",\n"
        "  \"matchesAfterOld\": %d,\n"
        "  \"matchesAfterNew\": %d,\n"
        "  \"serverAddress\": \"%s\",\n"
        "  \"error\": \"%s\"\n"
        "}\n",
        r.running?"true":"false", r.attached?"true":"false", r.canWrite?"true":"false", r.supported?"true":"false",
        r.version.c_str(), r.credentialId.c_str(), r.scannedId.c_str(), r.matchesBefore,
        r.spoofedId.c_str(), r.matchesAfterOld, r.matchesAfterNew, r.serverAddress.c_str(), r.error.c_str());
    const std::string path = paths::DataDir() + "spoofer-probe.json";
    if (FILE* f = std::fopen(path.c_str(), "w")) { std::fputs(buf, f); std::fclose(f); }
    if (AttachConsole(ATTACH_PARENT_PROCESS) || AllocConsole()) {
        HANDLE o = GetStdHandle(STD_OUTPUT_HANDLE);
        DWORD wr; WriteFile(o, buf, (DWORD)std::strlen(buf), &wr, nullptr);
    }
    return 0;
}

} // namespace

static LONG WINAPI CrashLogger(EXCEPTION_POINTERS* ep) {
    const std::string path = paths::DataDir() + "spoofer-crash.txt";
    if (FILE* f = std::fopen(path.c_str(), "a")) {
        const uintptr_t base = (uintptr_t)GetModuleHandleW(nullptr);
        auto* r = ep ? ep->ExceptionRecord : nullptr;
        uintptr_t addr = r ? (uintptr_t)r->ExceptionAddress : 0;
        std::fprintf(f, "[CRASH] code=0x%08lX exe+0x%llX\n",
                     (unsigned long)(r ? r->ExceptionCode : 0), (unsigned long long)(addr - base));
        std::fclose(f);
    }
    return EXCEPTION_EXECUTE_HANDLER;
}

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    const char* cmd = GetCommandLineA();

    citron::LogPath() = paths::DataDir() + "citron-spoofer.log";
    citron::LogEnabled() = std::strstr(cmd, "--debug") != nullptr;

    // Headless logic probe (no window): --probe (read-only) or --probe=spoof (writes a test id).
    if (const char* p = std::strstr(cmd, "--probe"))
        return RunProbe(std::strncmp(p + 7, "=spoof", 6) == 0);

    // Diagnostic: --servers dumps every ServerAddress occurrence, so the copies can be compared
    // instead of trusting whichever one the join watcher happened to latch onto. Read-only.
    if (std::strstr(cmd, "--servers")) {
        unsigned long pid = 0;
        std::string out = "{\n";
        if (!spoof::FindMinecraft(pid)) {
            out += "  \"error\": \"Minecraft is not running\"\n";
        } else {
            out += "  \"pid\": " + std::to_string(pid) + ",\n  \"hits\": [\n";
            const std::vector<spoof::ServerHit> hits = spoof::ScanServerAddressAll(pid);
            for (size_t i = 0; i < hits.size(); ++i) {
                char row[256];
                std::snprintf(row, sizeof(row), "%s    { \"addr\": \"0x%llX\", \"value\": \"%s\" }",
                              i ? ",\n" : "", hits[i].addr, hits[i].value.c_str());
                out += row;
            }
            out += "\n  ],\n  \"count\": " + std::to_string(hits.size()) + "\n";
        }
        out += "}\n";
        const std::string path = paths::DataDir() + "spoofer-servers.json";
        if (FILE* fp = std::fopen(path.c_str(), "w")) { std::fputs(out.c_str(), fp); std::fclose(fp); }
        if (AttachConsole(ATTACH_PARENT_PROCESS) || AllocConsole()) {
            HANDLE o = GetStdHandle(STD_OUTPUT_HANDLE);
            DWORD wr; WriteFile(o, out.c_str(), (DWORD)out.size(), &wr, nullptr);
        }
        return 0;
    }

    // Diagnostic: --find=<32hex>[,<32hex>...] counts each id's copies per encoding. Read-only.
    if (const char* f = std::strstr(cmd, "--find=")) {
        char raw[512] = {};
        std::sscanf(f + 7, "%511[^ ]", raw);
        unsigned long pid = 0;
        std::string out = "{\n";
        if (!spoof::FindMinecraft(pid)) {
            out += "  \"error\": \"Minecraft is not running\"\n";
        } else {
            out += "  \"pid\": " + std::to_string(pid) + ",\n  \"ids\": [\n";
            std::string list(raw), one;
            bool first = true;
            for (size_t i = 0; i <= list.size(); ++i) {
                if (i < list.size() && list[i] != ',') { one += list[i]; continue; }
                if (!one.empty()) {
                    // A 32-hex argument is a device id and gets the four id encodings. Anything else is
                    // searched literally, which is how to check a JSON key exists at all.
                    const std::string clean = spoof::SanitizeDeviceId(one);
                    const bool isId = spoof::IsValidDeviceId(clean);
                    spoof::IdPresence c = isId ? spoof::CountIdVariants(pid, clean)
                                               : spoof::CountLiteral(pid, one);
                    char row[512];
                    std::snprintf(row, sizeof(row),
                        "%s    { \"q\": \"%s\", \"ascii\": %d, \"asciiUpper\": %d, \"utf16\": %d, \"dashed\": %d }",
                        first ? "" : ",\n", (isId ? clean : one).c_str(),
                        c.ascii, c.asciiUpper, c.utf16, c.dashed);
                    out += row;
                    first = false;
                }
                one.clear();
            }
            out += "\n  ]\n";
        }
        out += "}\n";
        const std::string path = paths::DataDir() + "spoofer-find.json";
        if (FILE* fp = std::fopen(path.c_str(), "w")) { std::fputs(out.c_str(), fp); std::fclose(fp); }
        if (AttachConsole(ATTACH_PARENT_PROCESS) || AllocConsole()) {
            HANDLE o = GetStdHandle(STD_OUTPUT_HANDLE);
            DWORD wr; WriteFile(o, out.c_str(), (DWORD)out.size(), &wr, nullptr);
        }
        return 0;
    }

    const bool shotMode = std::strstr(cmd, "--shot") != nullptr;

    // Started by an update's Restart: the old copy holds the single-instance mutex until it finishes
    // shutting down, so wait for it first. Bounded, so a process that will not exit cannot leave the
    // user with no spoofer at all.
    if (const char* awaitArg = std::strstr(cmd, "--await-pid=")) {
        if (const DWORD pid = (DWORD)std::strtoul(awaitArg + 12, nullptr, 10)) {
            if (HANDLE previous = OpenProcess(SYNCHRONIZE, FALSE, pid)) {
                WaitForSingleObject(previous, 10000);
                CloseHandle(previous);
            }
        }
    }

    static InstanceLease lease;
    if (!shotMode && !AcquireSingleInstance(lease)) return 0;

    // Never in shot mode: a headless capture must not go online, let alone rename a new build over the
    // exe it was started from. The guard stops the updater on every way out of WinMain.
    struct UpdaterRun { bool on; ~UpdaterRun() { if (on) updater::Stop(); } } updaterRun{ !shotMode };
    if (updaterRun.on) updater::Start();

    SetUnhandledExceptionFilter(CrashLogger);
    ImGui_ImplWin32_EnableDpiAwareness();

    float initialScale = 1.f;
    if (!shotMode)
        initialScale = ImGui_ImplWin32_GetDpiScaleForMonitor(MonitorFromPoint(POINT{0,0}, MONITOR_DEFAULTTOPRIMARY));

    platform::Window win;
    if (!platform::Init(win, (int)layout::WinW, (int)layout::WinH, L"Citron Spoofer", layout::CornerR, initialScale))
        return 1;

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    platform::SetWndProcImGuiContext(ImGui::GetCurrentContext());
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr; io.LogFilename = nullptr; io.ConfigInputTextCursorBlink = true;

    LoadFonts("assets/fonts", win.scale);
    ImGui::StyleColorsDark();
    ImGui::GetStyle().AntiAliasedLinesUseTex = false;

    ImGui_ImplWin32_Init(win.hwnd);
    ImGui_ImplDX11_Init(win.device, win.context);
    LoadLogo(win.device, win.context);

    App app;
    app.Init();
    win.frameCtx = &app;
    win.onFrame  = RenderResizeFrame;

    if (const char* sc = std::strstr(cmd, "--scene=")) app.SetScene(ParseScene(sc + 8));

    auto ensureFontDensity = [&win] {
        if (win.inSizeMove) return;
        if (UpdateFontDensity(win.scale)) {
            ImGui_ImplDX11_InvalidateDeviceObjects();
            ImGui_ImplDX11_CreateDeviceObjects();
        }
    };

    float clear[4] = { 0x0d/255.f, 0x10/255.f, 0x0a/255.f, 1.f };

    const char* shotArg = std::strstr(cmd, "--shot");
    char shotPath[260] = "citron_spoofer_shot.bmp";
    if (shotMode && shotArg[6] == '=') std::sscanf(shotArg + 7, "%259[^ ]", shotPath);
    int shotFrame = 30;
    if (const char* sf = std::strstr(cmd, "--shotframe=")) shotFrame = std::atoi(sf + 12);
    int frame = 0;

    while (platform::Pump(win)) {
        bool minimized = IsIconic(win.hwnd) != FALSE;
        bool background = !shotMode && GetForegroundWindow() != win.hwnd;
        if (minimized) Sleep(60);
        else if (background) Sleep(24);
        win.vsyncFlush = !background;

        ensureFontDensity();
        BeginScaledUiFrame(win);
        app.Render(win);
        ImGui::Render();
        if (minimized) continue;
        platform::BeginRender(win, clear);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        if (shotMode && ++frame == shotFrame) { SaveBackbufferBMP(win, shotPath); platform::EndRender(win); break; }
        platform::EndRender(win);
    }

    app.Shutdown();
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    platform::Shutdown(win);
    return 0;
}
