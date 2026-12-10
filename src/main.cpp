#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <Windows.h>
#include <objbase.h>
#include <shellapi.h>
#include <d3d11.h>
#include <dxgi.h>
#include <tchar.h>

#include <atomic>
#include <cstring>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include <cmath>
#include <cstdint>
#include <algorithm>
#include <chrono>
#include <unordered_map>

#include <dwmapi.h>
#pragma comment(lib, "dwmapi.lib")

#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"

#include "royal_logo.h"
#include "spoofer.h"
#include "obf.hpp"

#include <winhttp.h>
#include <cstdio>
#pragma comment(lib, "winhttp.lib")

#define ROYAL_VERSION "1.0.0"

struct SkDec {
    std::string v;
    explicit SkDec(std::string s) : v(std::move(s)) {}
    std::string decrypt() const { return v; }
};
#define skCrypt(x) SkDec(NYX_OBF(x))
#include "usermode.h"
#include "cleaner_parity.hpp"
#include "enhancements.hpp"
#include "profile_store.hpp"

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace {

ID3D11Device*           g_pd3dDevice = nullptr;
ID3D11DeviceContext*    g_pd3dDeviceContext = nullptr;
IDXGISwapChain*         g_pSwapChain = nullptr;
ID3D11RenderTargetView* g_mainRenderTargetView = nullptr;
UINT                    g_ResizeWidth = 0;
UINT                    g_ResizeHeight = 0;

ID3D11ShaderResourceView* g_logoSrv = nullptr;
ImFont* g_fontBody = nullptr;
ImFont* g_fontSmall = nullptr;
ImFont* g_fontLabel = nullptr;
ImFont* g_fontBold = nullptr;
ImFont* g_fontTitle = nullptr;
ImFont* g_fontIcon = nullptr;

namespace Theme {
    const ImVec4 bg_top     = ImVec4(0.075f, 0.062f, 0.070f, 1.0f);
    const ImVec4 bg_bottom  = ImVec4(0.035f, 0.033f, 0.038f, 1.0f);
    const ImVec4 accent     = ImVec4(0.808f, 0.122f, 0.149f, 1.0f);
    const ImVec4 accent_dim = ImVec4(0.808f, 0.122f, 0.149f, 0.16f);
    const ImVec4 text       = ImVec4(0.93f, 0.93f, 0.95f, 1.0f);
    const ImVec4 muted      = ImVec4(0.58f, 0.58f, 0.63f, 1.0f);
    const ImVec4 good       = ImVec4(0.30f, 0.86f, 0.52f, 1.0f);
    const ImVec4 bad        = ImVec4(0.95f, 0.38f, 0.40f, 1.0f);
    const ImVec4 card       = ImVec4(0.090f, 0.088f, 0.098f, 0.99f);
    const ImVec4 card_hover = ImVec4(0.130f, 0.127f, 0.138f, 0.98f);
    const ImVec4 hairline   = ImVec4(1.0f, 1.0f, 1.0f, 0.07f);
}

void CreateRenderTarget() {
    ID3D11Texture2D* pBackBuffer = nullptr;
    if (SUCCEEDED(g_pSwapChain->GetBuffer(0, IID_PPV_ARGS(&pBackBuffer))) && pBackBuffer) {
        g_pd3dDevice->CreateRenderTargetView(pBackBuffer, nullptr, &g_mainRenderTargetView);
        pBackBuffer->Release();
    }
}

void CleanupRenderTarget() {
    if (g_mainRenderTargetView) {
        g_mainRenderTargetView->Release();
        g_mainRenderTargetView = nullptr;
    }
}

bool CreateDeviceD3D(HWND hWnd) {
    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 2;
    sd.BufferDesc.Width = 0;
    sd.BufferDesc.Height = 0;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferDesc.RefreshRate.Numerator = 60;
    sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hWnd;
    sd.SampleDesc.Count = 1;
    sd.SampleDesc.Quality = 0;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    UINT createDeviceFlags = 0;
    D3D_FEATURE_LEVEL featureLevel{};
    const D3D_FEATURE_LEVEL featureLevelArray[2] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0};
    HRESULT res = D3D11CreateDeviceAndSwapChain(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, createDeviceFlags,
        featureLevelArray, 2, D3D11_SDK_VERSION, &sd,
        &g_pSwapChain, &g_pd3dDevice, &featureLevel, &g_pd3dDeviceContext);
    if (FAILED(res)) {
        res = D3D11CreateDeviceAndSwapChain(
            nullptr, D3D_DRIVER_TYPE_WARP, nullptr, createDeviceFlags,
            featureLevelArray, 2, D3D11_SDK_VERSION, &sd,
            &g_pSwapChain, &g_pd3dDevice, &featureLevel, &g_pd3dDeviceContext);
    }
    if (res != S_OK) return false;
    CreateRenderTarget();
    return true;
}

void CleanupDeviceD3D() {
    CleanupRenderTarget();
    if (g_logoSrv) { g_logoSrv->Release(); g_logoSrv = nullptr; }
    if (g_pSwapChain) { g_pSwapChain->Release(); g_pSwapChain = nullptr; }
    if (g_pd3dDeviceContext) { g_pd3dDeviceContext->Release(); g_pd3dDeviceContext = nullptr; }
    if (g_pd3dDevice) { g_pd3dDevice->Release(); g_pd3dDevice = nullptr; }
}

void EnableWindowBlur(HWND hwnd) {
    MARGINS margins{-1, -1, -1, -1};
    DwmExtendFrameIntoClientArea(hwnd, &margins);
    DWM_BLURBEHIND bb{};
    bb.dwFlags = DWM_BB_ENABLE;
    bb.fEnable = TRUE;
    DwmEnableBlurBehindWindow(hwnd, &bb);
    const DWORD corner = 2; // DWMWCP_ROUND
    DwmSetWindowAttribute(hwnd, 33 /*DWMWA_WINDOW_CORNER_PREFERENCE*/, &corner, sizeof(corner));
}

bool CreateLogoTexture() {
    if (!g_pd3dDevice) return false;
    if (g_logoSrv) { g_logoSrv->Release(); g_logoSrv = nullptr; }
    D3D11_TEXTURE2D_DESC d{};
    d.Width = kLogoW;
    d.Height = kLogoH;
    d.MipLevels = 1;
    d.ArraySize = 1;
    d.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    d.SampleDesc.Count = 1;
    d.Usage = D3D11_USAGE_IMMUTABLE;
    d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA sub{};
    sub.pSysMem = kLogoRGBA;
    sub.SysMemPitch = kLogoW * 4;
    ID3D11Texture2D* tex = nullptr;
    if (FAILED(g_pd3dDevice->CreateTexture2D(&d, &sub, &tex)) || !tex) return false;
    D3D11_SHADER_RESOURCE_VIEW_DESC sv{};
    sv.Format = d.Format;
    sv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    sv.Texture2D.MipLevels = 1;
    const bool ok = SUCCEEDED(g_pd3dDevice->CreateShaderResourceView(tex, &sv, &g_logoSrv));
    tex->Release();
    return ok;
}

void LoadFonts(ImGuiIO& io) {
    char win[MAX_PATH]{};
    GetWindowsDirectoryA(win, MAX_PATH);
    const std::string dir = std::string(win) + "\\Fonts\\";
    const std::string regular = dir + "segoeui.ttf";
    const std::string bold = dir + "segoeuib.ttf";
    const bool have_regular = GetFileAttributesA(regular.c_str()) != INVALID_FILE_ATTRIBUTES;
    const bool have_bold = GetFileAttributesA(bold.c_str()) != INVALID_FILE_ATTRIBUTES;
    if (have_regular) {
        g_fontBody  = io.Fonts->AddFontFromFileTTF(regular.c_str(), 14.5f);
        g_fontSmall = io.Fonts->AddFontFromFileTTF(regular.c_str(), 12.0f);
        g_fontLabel = io.Fonts->AddFontFromFileTTF(regular.c_str(), 12.5f);
    }
    if (have_bold) {
        g_fontBold  = io.Fonts->AddFontFromFileTTF(bold.c_str(), 16.5f);
        g_fontTitle = io.Fonts->AddFontFromFileTTF(bold.c_str(), 25.0f);
    }
    {
        static const ImWchar icon_ranges[] = {0xE700, 0xEFFF, 0};
        const std::string icons = dir + "segmdl2.ttf";
        if (GetFileAttributesA(icons.c_str()) != INVALID_FILE_ATTRIBUTES) {
            ImFontConfig cfg;
            cfg.GlyphOffset.y = 1.0f;
            g_fontIcon = io.Fonts->AddFontFromFileTTF(icons.c_str(), 15.5f, &cfg, icon_ranges);
        }
    }
    if (!g_fontBody)  g_fontBody  = io.Fonts->AddFontDefault();
    if (!g_fontSmall) g_fontSmall = g_fontBody;
    if (!g_fontLabel) g_fontLabel = g_fontBody;
    if (!g_fontBold)  g_fontBold  = g_fontBody;
    if (!g_fontTitle) g_fontTitle = g_fontBold;
    if (!g_fontIcon)  g_fontIcon  = g_fontBold;
}

std::string Utf8FromCp(unsigned int cp) {
    std::string o;
    if (cp < 0x80) o += (char)cp;
    else if (cp < 0x800) { o += (char)(0xC0 | (cp >> 6)); o += (char)(0x80 | (cp & 0x3F)); }
    else { o += (char)(0xE0 | (cp >> 12)); o += (char)(0x80 | ((cp >> 6) & 0x3F)); o += (char)(0x80 | (cp & 0x3F)); }
    return o;
}

float g_dt = 0.016f;
float g_time = 0.0f;

void DrawBackdrop() {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p = vp->Pos;
    const ImVec2 s = vp->Size;
    dl->AddRectFilledMultiColor(p, ImVec2(p.x + s.x, p.y + s.y),
        ImGui::ColorConvertFloat4ToU32(ImVec4(0.024f, 0.022f, 0.028f, 0.97f)),
        ImGui::ColorConvertFloat4ToU32(ImVec4(0.021f, 0.020f, 0.024f, 0.97f)),
        ImGui::ColorConvertFloat4ToU32(ImVec4(0.013f, 0.012f, 0.016f, 0.97f)),
        ImGui::ColorConvertFloat4ToU32(ImVec4(0.015f, 0.014f, 0.018f, 0.97f)));
    if (true) {
    const ImVec2 g1(p.x + s.x * 0.78f, p.y + s.y * 0.30f);
    const ImVec2 g2(p.x + s.x * 0.22f, p.y + s.y * 0.82f);
    for (int i = 10; i >= 1; --i) {
        dl->AddCircleFilled(g1, 26.0f * i, IM_COL32(206, 40, 46, 3));
        dl->AddCircleFilled(g2, 22.0f * i, IM_COL32(206, 40, 46, 2));
    }

    static struct Snow { float x, y, sp, dr, sz, a; };
    static Snow flakes[20];
    static bool flakes_init = false;
    if (!flakes_init) {
        flakes_init = true;
        uint32_t s = 0x1234567u;
        for (auto& f : flakes) { if (g_time < 0.0f) continue;
            s = s * 1664525u + 1013904223u; f.x = (s % 10000) / 10000.0f;
            s = s * 1664525u + 1013904223u; f.y = (s % 10000) / 10000.0f;
            s = s * 1664525u + 1013904223u; f.sp = 0.02f + (s % 100) / 900.0f;
            s = s * 1664525u + 1013904223u; f.dr = 0.3f + (s % 100) / 120.0f;
            s = s * 1664525u + 1013904223u; f.sz = 2.4f + (s % 100) / 40.0f;
            s = s * 1664525u + 1013904223u; f.a = 0.35f + (s % 60) / 100.0f;
        }
    }
    float dt = ImGui::GetIO().DeltaTime;
    if (dt > 0.1f) dt = 0.1f;
    const float now = (float)ImGui::GetTime();
    for (auto& f : flakes) {
        f.y += f.sp * dt;
        f.x += sinf(now * f.dr + f.dr * 12.0f) * 0.015f * dt;
        if (f.y > 1.02f) f.y = -0.02f;
        if (f.x > 1.02f) f.x -= 1.04f;
        if (f.x < -0.02f) f.x += 1.04f;
        const ImVec2 c(p.x + s.x * f.x, p.y + s.y * f.y);
        const int a = (int)(f.a * 80.0f);
        dl->AddCircleFilled(c, f.sz * 2.2f, IM_COL32(255,255,255,a/4));
        dl->AddCircleFilled(c, f.sz, IM_COL32(255,255,255,a));
    }

    const ImVec2 mp = ImGui::GetIO().MousePos;
    if (mp.x >= p.x && mp.x <= p.x + s.x && mp.y >= p.y && mp.y <= p.y + s.y) {
        static ImVec2 smooth{};
        static bool have = false;
        if (!have) { smooth = mp; have = true; }
        const float k = 1.0f - std::exp(-22.0f * g_dt);
        smooth.x += (mp.x - smooth.x) * k;
        smooth.y += (mp.y - smooth.y) * k;
        const float pulse = 1.0f + 0.12f * std::sin(g_time * 5.0f);
        ImDrawList* fg = ImGui::GetForegroundDrawList();
        fg->AddCircleFilled(smooth, 10.0f * pulse, IM_COL32(206, 40, 46, 40));
        fg->AddCircleFilled(smooth, 5.0f * pulse, IM_COL32(206, 40, 46, 90));
        fg->AddCircleFilled(smooth, 2.4f, IM_COL32(240, 92, 96, 240));
    }
    //dl->AddRectFilledMultiColor(p, ImVec2(p.x + s.x, p.y + s.y * 0.18f),
        //IM_COL32(0,0,0,120), IM_COL32(0,0,0,120), IM_COL32(0,0,0,0), IM_COL32(0,0,0,0));
    //dl->AddRectFilledMultiColor(ImVec2(p.x, p.y + s.y * 0.80f), ImVec2(p.x + s.x, p.y + s.y),
        //IM_COL32(0,0,0,0), IM_COL32(0,0,0,0), IM_COL32(0,0,0,150), IM_COL32(0,0,0,150));
    }
}

ImU32 Col(const ImVec4& c) { return ImGui::ColorConvertFloat4ToU32(c); }

float Anim(ImGuiID id, bool on, float speed) {
    static std::unordered_map<ImGuiID, float> store;
    float& v = store[id];
    const float target = on ? 1.0f : 0.0f;
    v += (target - v) * (1.0f - std::exp(-speed * g_dt));
    if (v < 0.001f) v = 0.0f;
    if (v > 0.999f) v = 1.0f;
    return v;
}

float EaseOut(float t) { const float u = 1.0f - t; return 1.0f - u * u * u; }

ImVec4 Mix(const ImVec4& a, const ImVec4& b, float t) {
    return ImVec4(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t,
                  a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t);
}

void Label(const char* text) {
    ImGui::PushFont(g_fontLabel);
    ImGui::PushStyleColor(ImGuiCol_Text, Theme::accent);
    ImGui::TextUnformatted(text);
    ImGui::PopStyleColor();
    ImGui::PopFont();
}

void Badge(const char* text) {
    ImGui::PushFont(g_fontSmall);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const ImVec2 ts = ImGui::CalcTextSize(text);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, ImVec2(p.x + ts.x + 18, p.y + 22), IM_COL32(206, 40, 46, 46), 6.0f);
    dl->AddText(ImVec2(p.x + 9, p.y + 4), IM_COL32(226, 74, 78, 255), text);
    ImGui::Dummy(ImVec2(ts.x + 18, 22));
    ImGui::PopFont();
}

void Divider() {
    ImGui::Dummy(ImVec2(0, 6));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float w = ImGui::GetContentRegionAvail().x;
    dl->AddLine(ImVec2(p.x, p.y), ImVec2(p.x + 34.0f, p.y), Col(Theme::accent), 1.6f);
    dl->AddLine(ImVec2(p.x + 34.0f, p.y), ImVec2(p.x + w, p.y), IM_COL32(255, 255, 255, 14), 1.0f);
    ImGui::Dummy(ImVec2(0, 10));
}

struct Toast { std::string msg; float t; bool ok; };
static std::vector<Toast> g_toasts;

void Notify(const std::string& msg, bool ok = true) {
    g_toasts.push_back(Toast{msg, 0.0f, ok});
    if (g_toasts.size() > 3) g_toasts.erase(g_toasts.begin());
}

void DrawToasts() {
    if (g_toasts.empty()) return;
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImDrawList* fg = ImGui::GetForegroundDrawList();
    float y = vp->Pos.y + vp->Size.y - 56.0f;
    for (int i = (int)g_toasts.size() - 1; i >= 0; --i) {
        Toast& t = g_toasts[i];
        t.t += g_dt;
        const float life = 3.2f;
        if (t.t > life + 0.4f) { g_toasts.erase(g_toasts.begin() + i); continue; }
        float a = 1.0f;
        if (t.t < 0.18f) a = t.t / 0.18f;
        else if (t.t > life) a = 1.0f - (t.t - life) / 0.4f;
        if (a < 0.0f) a = 0.0f;
        const float in = EaseOut(a);
        ImGui::PushFont(g_fontBody);
        const ImVec2 ts = ImGui::CalcTextSize(t.msg.c_str());
        const float w = ts.x + 40.0f;
        const float hgt = ts.y + 20.0f;
        const float x = vp->Pos.x + vp->Size.x - w - 18.0f + (1.0f - in) * 30.0f;
        const ImVec2 mn(x, y - hgt);
        const ImVec2 mx(x + w, y);
        fg->AddRectFilled(ImVec2(mn.x + 2, mn.y + 3), ImVec2(mx.x + 2, mx.y + 3), IM_COL32(0, 0, 0, (int)(90 * a)), 10.0f);
        fg->AddRectFilled(mn, mx, IM_COL32(30, 27, 32, (int)(242 * a)), 10.0f);
        fg->AddRect(mn, mx, t.ok ? IM_COL32(79, 220, 138, (int)(200 * a)) : IM_COL32(224, 90, 90, (int)(200 * a)), 10.0f, 0, 1.0f);
        fg->AddRectFilled(ImVec2(mn.x + 10, mn.y + 10), ImVec2(mn.x + 16, mx.y - 10),
                          t.ok ? IM_COL32(79, 220, 138, (int)(220 * a)) : IM_COL32(224, 90, 90, (int)(220 * a)), 3.0f);
        fg->AddText(g_fontBody, ts.y * 0.72f + 2.0f, ImVec2(mn.x + 24, mn.y + 10),
                    t.ok ? IM_COL32(210, 245, 225, (int)(255 * a)) : IM_COL32(250, 215, 215, (int)(255 * a)),
                    t.msg.c_str());
        ImGui::PopFont();
        y -= hgt + 10.0f;
    }
}

void MutedText(const std::string& text) {
    ImGui::PushFont(g_fontSmall);
    ImGui::PushStyleColor(ImGuiCol_Text, Theme::muted);
    ImGui::TextWrapped("%s", text.c_str());
    ImGui::PopStyleColor();
    ImGui::PopFont();
}

void CardTitle(const char* text) {
    ImGui::PushFont(g_fontBold);
    ImGui::PushStyleColor(ImGuiCol_Text, Theme::text);
    ImGui::TextUnformatted(text);
    ImGui::PopStyleColor();
    ImGui::PopFont();
}

void BigTitle(const char* normal, const char* accent_tail) {
    ImGui::PushFont(g_fontTitle);
    ImGui::PushStyleColor(ImGuiCol_Text, Theme::text);
    ImGui::TextUnformatted(normal);
    ImGui::PopStyleColor();
    if (accent_tail) {
        ImGui::SameLine(0, 0);
        ImGui::PushStyleColor(ImGuiCol_Text, Theme::accent);
        ImGui::TextUnformatted(accent_tail);
        ImGui::PopStyleColor();
    }
    ImGui::PopFont();
}

void BeginCard(const char* id, ImVec2 size = ImVec2(0, 0)) {
    const ImGuiID cid = ImGui::GetID(id);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, Theme::card);
    ImGui::PushStyleColor(ImGuiCol_Border, Theme::hairline);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 16.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18, 14));
    ImGui::BeginChild(id, size, true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::Indent(12.0f);
    ImGui::Dummy(ImVec2(0, 4));
    const bool hov = ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows);
    const float h = Anim(cid, hov, 12.0f);
    if (h > 0.001f) {
        ImDrawList* cdl = ImGui::GetWindowDrawList();
        const ImVec2 mn = ImGui::GetWindowPos();
        const ImVec2 mx(mn.x + ImGui::GetWindowWidth(), mn.y + ImGui::GetWindowHeight());
        cdl->AddRectFilled(mn, mx, IM_COL32(206, 40, 46, (int)(18.0f * h)), 16.0f);
        cdl->AddRect(mn, mx, IM_COL32(206, 40, 46, (int)(125.0f * h)), 16.0f, 0, 1.0f);
    }
}

void EndCard() {
    ImGui::Unindent(12.0f);
    ImGui::EndChild();
    ImGui::PopStyleVar(3);
    ImGui::PopStyleColor(2);
}

void BeginCardScrollable(const char* id, ImVec2 size = ImVec2(0, 0)) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, Theme::card);
    ImGui::PushStyleColor(ImGuiCol_Border, Theme::card);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 16.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 8.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18, 14));
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 10.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarRounding, 8.0f);
    ImGui::BeginChild(id, size, true);
    ImGui::Indent(12.0f);
    ImGui::Dummy(ImVec2(0, 4));
}

void EndCardScrollable() {
    ImGui::Unindent(12.0f);
    ImGui::EndChild();
    ImGui::PopStyleVar(5);
    ImGui::PopStyleColor(2);
}

bool AccentButton(const char* label, ImVec2 size) {
    ImGui::PushID(label);
    const ImGuiID id = ImGui::GetID(label);
    const ImVec2 base = ImGui::GetCursorScreenPos();
    const bool clicked = ImGui::InvisibleButton(label, size);
    const bool hovered = ImGui::IsItemHovered();
    const float h = Anim(id, hovered, 16.0f);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec4 fill = Mix(Theme::accent, ImVec4(0.95f, 0.24f, 0.26f, 1.0f), h);
    const ImVec2 pos = base;
    const ImVec2 maxv(pos.x + size.x, pos.y + size.y);
    dl->AddRectFilled(pos, maxv, Col(fill), 10.0f);
    if (h > 0.01f)
        dl->AddRect(ImVec2(pos.x + h, pos.y + h), ImVec2(maxv.x - h, maxv.y - h),
                    IM_COL32(255, 240, 230, (int)(90.0f * h)), 10.0f, 0, 1.0f);
    ImGui::PushFont(g_fontBold);
    const ImVec2 ts = ImGui::CalcTextSize(label);
    dl->AddText(ImVec2(pos.x + (size.x - ts.x) * 0.5f, pos.y + (size.y - ts.y) * 0.5f),
                IM_COL32(255, 255, 255, 255), label);
    ImGui::PopFont();
    ImGui::PopID();
    return clicked;
}


LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_SETCURSOR) {
        SetCursor(nullptr);
        return TRUE;
    }
    if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam))
        return true;

    switch (msg) {
    case WM_SIZE:
        if (wParam == SIZE_MINIMIZED) return 0;
        g_ResizeWidth = LOWORD(lParam);
        g_ResizeHeight = HIWORD(lParam);
        return 0;
    case WM_SYSCOMMAND:
        if ((wParam & 0xfff0) == SC_KEYMENU) return 0;
        break;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

std::string Narrow(const std::wstring& w) {
    if (w.empty()) return {};
    int sz = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (sz <= 0) return {};
    std::string out(static_cast<size_t>(sz), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), out.data(), sz, nullptr, nullptr);
    return out;
}

struct AppState {
    int active_tab = 0; // 0: Dashboard, 1: Spoofer, 2: Cleaner, 3: Activity Log, 4: Leak Scanner
    bool elevated = false;
    std::atomic<bool> busy{false};
    std::mutex mtx;
    std::string status_banner = "Ready";
    bool last_ok = true;
    std::vector<aegis::spoofer::HwidCheckEntry> hwids;
    std::vector<aegis::spoofer::BanAuditEntry> audit_entries;
    std::vector<std::string> logs;
    std::vector<std::string> surface_report;

    bool authed = false;
    int auth_mode = 0; // 0 login, 1 register
    char a_user[64]{};
    char a_pass[64]{};
    char a_key[96]{};
    std::string auth_msg;
    std::atomic<bool> auth_busy{false};
    std::atomic<bool> spoofed_ok{false};
    std::atomic<bool> update_available{false};
    std::atomic<bool> update_busy{false};
    std::string update_version;
    std::string update_msg;
    std::string sessionid;
    std::atomic<bool> auth_init_done{false};
    bool auth_init_ok = false;
    bool autologin_pending = false;

    static std::wstring DebugLogPath() {
        wchar_t la[MAX_PATH]{};
        DWORD len = GetEnvironmentVariableW(L"LOCALAPPDATA", la, MAX_PATH);
        std::wstring dir = (len > 0 && len < MAX_PATH) ? std::wstring(la) : L".";
        dir += L"\\Nyxoria";
        CreateDirectoryW(dir.c_str(), nullptr);
        return dir + L"\\spoof_debug.log";
    }

    void AddLog(const std::string& line, bool reset_file = false) {
        SYSTEMTIME st{};
        GetLocalTime(&st);
        char ts[32]{};
        std::snprintf(ts, sizeof(ts), "[%02u:%02u:%02u.%03u] ",
                      st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
        const std::string stamped = std::string(ts) + line;
        {
            std::lock_guard<std::mutex> lock(mtx);
            if (reset_file) logs.clear();
            if (logs.size() >= 4000) {
                logs.erase(logs.begin(), logs.begin() + 500);
            }
            logs.push_back(stamped);
        }
        HANDLE h = CreateFileW(
            DebugLogPath().c_str(),
            GENERIC_WRITE,
            FILE_SHARE_READ,
            nullptr,
            reset_file ? CREATE_ALWAYS : OPEN_ALWAYS,
            FILE_ATTRIBUTE_NORMAL,
            nullptr);
        if (h != INVALID_HANDLE_VALUE) {
            if (!reset_file) SetFilePointer(h, 0, nullptr, FILE_END);
            std::string disk_line = stamped + "\r\n";
            DWORD written = 0;
            WriteFile(h, disk_line.data(), static_cast<DWORD>(disk_line.size()), &written, nullptr);
            FlushFileBuffers(h);
            CloseHandle(h);
        }
    }

    void LoadPreviousDebugLog() {
        std::ifstream in(DebugLogPath(), std::ios::in);
        if (!in.is_open()) return;
        std::vector<std::string> prev;
        std::string line;
        bool finished = false;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (!line.empty()) {
                prev.push_back(line);
                if (line.find("Starting full spoof") != std::string::npos ||
                    line.find("Stopping EAC/Steam/EOS") != std::string::npos ||
                    line.find("Starting trace cleanup") != std::string::npos) {
                    finished = false;
                }
                if (line.find("Spoof completed") != std::string::npos ||
                    line.find("Spoof failed") != std::string::npos ||
                    line.find("Spoofer successful") != std::string::npos ||
                    line.find("Spoofer failure") != std::string::npos ||
                    line.find("Deep Clean completed") != std::string::npos ||
                    line.find("Deep Clean failed") != std::string::npos ||
                    line.find("Trace cleanup completed") != std::string::npos ||
                    line.find("Trace cleanup failed") != std::string::npos) {
                    finished = true;
                }
            }
        }
        if (!prev.empty()) {
            std::lock_guard<std::mutex> lock(mtx);
            logs.push_back("--- Previous session log (spoof_debug.log) ---");
            for (const auto& l : prev) logs.push_back(l);
            if (!finished) {
                active_tab = 0; // Home
                last_ok = false;
                status_banner = "Previous run crashed mid-spoof - see Activity Log";
            }
            for (auto it = prev.rbegin(); it != prev.rend(); ++it) {
                if (it->find("Spoof failed") != std::string::npos ||
                    it->find("Spoofer failure") != std::string::npos) { break; }
                if (it->find("Spoof completed") != std::string::npos ||
                    it->find("Spoofer successful") != std::string::npos) {
                    spoofed_ok = true;
                    break;
                }
            }
        }
    }
};

void ApplyTheme() {
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 0.0f;
    style.ChildRounding = 14.0f;
    style.FrameRounding = 9.0f;
    style.PopupRounding = 12.0f;
    style.ScrollbarRounding = 8.0f;
    style.ScrollbarSize = 0.0f;
    style.GrabRounding = 6.0f;
    style.TabRounding = 6.0f;
    style.ChildBorderSize = 1.0f;
    style.WindowBorderSize = 0.0f;
    style.FrameBorderSize = 0.0f;
    style.PopupBorderSize = 1.0f;
    style.WindowPadding = ImVec2(18.0f, 16.0f);
    style.FramePadding = ImVec2(12.0f, 8.0f);
    style.ItemSpacing = ImVec2(10.0f, 6.0f);
    style.CellPadding = ImVec2(10.0f, 7.0f);

    ImVec4* c = style.Colors;
    c[ImGuiCol_WindowBg]           = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    c[ImGuiCol_ChildBg]            = Theme::card;
    c[ImGuiCol_PopupBg]            = ImVec4(0.07f, 0.065f, 0.075f, 0.99f);
    c[ImGuiCol_Border]             = Theme::hairline;
    c[ImGuiCol_Text]               = Theme::text;
    c[ImGuiCol_TextDisabled]       = Theme::muted;
    c[ImGuiCol_FrameBg]            = ImVec4(0.13f, 0.12f, 0.13f, 1.00f);
    c[ImGuiCol_FrameBgHovered]     = ImVec4(0.17f, 0.155f, 0.165f, 1.00f);
    c[ImGuiCol_FrameBgActive]      = ImVec4(0.21f, 0.19f, 0.20f, 1.00f);
    c[ImGuiCol_CheckMark]          = Theme::accent;
    c[ImGuiCol_Button]             = ImVec4(0.20f, 0.17f, 0.18f, 1.00f);
    c[ImGuiCol_ButtonHovered]      = ImVec4(0.30f, 0.23f, 0.20f, 1.00f);
    c[ImGuiCol_ButtonActive]       = Theme::accent;
    c[ImGuiCol_Header]             = ImVec4(0.16f, 0.14f, 0.15f, 1.00f);
    c[ImGuiCol_HeaderHovered]      = ImVec4(0.22f, 0.18f, 0.17f, 1.00f);
    c[ImGuiCol_HeaderActive]       = Theme::accent;
    c[ImGuiCol_Separator]          = ImVec4(1.0f, 1.0f, 1.0f, 0.08f);
    c[ImGuiCol_ScrollbarBg]        = ImVec4(1,1,1,0.03f);
    c[ImGuiCol_ScrollbarGrab]      = ImVec4(0.62f, 0.18f, 0.20f, 0.85f);
    c[ImGuiCol_ScrollbarGrabHovered]= ImVec4(0.80f, 0.24f, 0.26f, 1.00f);
    c[ImGuiCol_TableHeaderBg]      = ImVec4(0.12f, 0.11f, 0.12f, 1.00f);
    c[ImGuiCol_TableBorderStrong]  = ImVec4(1, 1, 1, 0.10f);
    c[ImGuiCol_TableBorderLight]   = ImVec4(1, 1, 1, 0.06f);
    c[ImGuiCol_TableRowBg]         = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    c[ImGuiCol_TableRowBgAlt]      = ImVec4(1.0f, 1.0f, 1.0f, 0.025f);
    c[ImGuiCol_ModalWindowDimBg]   = ImVec4(0.02f, 0.02f, 0.025f, 0.82f);
}

namespace auth {

const std::string kName = skCrypt("Royal").decrypt();
const std::string kOwner = skCrypt("DK2bcobzxX").decrypt();
const std::string kVersion = skCrypt("1.0").decrypt();
const std::string kUrl = skCrypt("https://keyauth.win/api/1.3/").decrypt();
const std::string kPath = skCrypt("").decrypt();

std::string UrlEncode(const std::string& s) {
    std::string o;
    static const char* hex = "0123456789ABCDEF";
    for (unsigned char c : s) {
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') o += (char)c;
        else { o += '%'; o += hex[c >> 4]; o += hex[c & 15]; }
    }
    return o;
}

bool Post(const std::string& body, std::string& out) {
    wchar_t host[256]{};
    wchar_t path[512]{};
    wchar_t extra[256]{};
    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof(uc);
    uc.lpszHostName = host; uc.dwHostNameLength = 256;
    uc.lpszUrlPath = path; uc.dwUrlPathLength = 512;
    uc.lpszExtraInfo = extra; uc.dwExtraInfoLength = 256;
    std::wstring wurl(kUrl.begin(), kUrl.end());
    if (!WinHttpCrackUrl(wurl.c_str(), 0, 0, &uc)) return false;
    std::wstring wpath(path);
    wpath += extra;

    HINTERNET ses = WinHttpOpen(L"RoyalSpoofer/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!ses) return false;
    HINTERNET con = WinHttpConnect(ses, host, uc.nPort, 0);
    if (!con) { WinHttpCloseHandle(ses); return false; }
    DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET req = WinHttpOpenRequest(con, L"POST", wpath.c_str(), nullptr,
                                       WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!req) { WinHttpCloseHandle(con); WinHttpCloseHandle(ses); return false; }
    const wchar_t* hdr = L"Content-Type: application/x-www-form-urlencoded\r\n";
    BOOL ok = WinHttpSendRequest(req, hdr, (DWORD)-1L, (LPVOID)body.data(),
                                 (DWORD)body.size(), (DWORD)body.size(), 0);
    if (ok) ok = WinHttpReceiveResponse(req, nullptr);
    if (ok) {
        DWORD avail = 0;
        do {
            avail = 0;
            if (!WinHttpQueryDataAvailable(req, &avail)) break;
            if (avail == 0) break;
            std::string chunk(avail, '\0');
            DWORD read = 0;
            if (!WinHttpReadData(req, chunk.data(), avail, &read)) break;
            out.append(chunk.data(), read);
        } while (avail > 0);
    }
    WinHttpCloseHandle(req);
    WinHttpCloseHandle(con);
    WinHttpCloseHandle(ses);
    return ok;
}

std::string Field(const std::string& j, const std::string& key) {
    const std::string pat = "\"" + key + "\":\"";
    size_t p = j.find(pat);
    if (p == std::string::npos) return {};
    p += pat.size();
    std::string o;
    while (p < j.size() && j[p] != '"') {
        if (j[p] == '\\' && p + 1 < j.size()) { o += j[p + 1]; p += 2; continue; }
        o += j[p++];
    }
    return o;
}

bool Success(const std::string& j) { return j.find("\"success\":true") != std::string::npos; }

std::string BaseBody(const std::string& type) {
    return "type=" + type + "&name=" + UrlEncode(kName) + "&ownerid=" + UrlEncode(kOwner) +
           "&ver=" + UrlEncode(kVersion);
}

std::string ComputeHwid() {
    SYSTEM_INFO si{};
    GetSystemInfo(&si);
    MEMORYSTATUSEX ms{};
    ms.dwLength = sizeof(ms);
    GlobalMemoryStatusEx(&ms);
    char comp[MAX_COMPUTERNAME_LENGTH + 1]{};
    DWORD clen = sizeof(comp);
    GetComputerNameA(comp, &clen);
    OSVERSIONINFOEXW os{};
    os.dwOSVersionInfoSize = sizeof(os);
    char buf[512]{};
    std::snprintf(buf, sizeof(buf), "Royal|%s|%u|%u|%u|%llu|%d|%d|%u.%u",
                  comp, si.wProcessorArchitecture, si.dwNumberOfProcessors, si.dwPageSize,
                  (unsigned long long)ms.ullTotalPhys, GetSystemMetrics(SM_CMONITORS),
                  GetSystemMetrics(SM_CXSCREEN), os.dwMajorVersion, os.dwMinorVersion);
    unsigned long long h1 = 1469598103934665603ULL;
    unsigned long long h2 = 1099511628211ULL ^ 0x9E3779B97F4A7C15ULL;
    const std::string in(buf);
    for (unsigned char c : in) { h1 ^= c; h1 *= 1099511628211ULL; }
    for (auto it = in.rbegin(); it != in.rend(); ++it) {
        h2 ^= (unsigned char)*it; h2 *= 1099511628211ULL;
        h2 ^= h2 >> 29;
    }
    char out[40]{};
    std::snprintf(out, sizeof(out), "%016llX%016llX", h1, h2);
    return out;
}

const std::string kHwid = ComputeHwid();

void Run(AppState& state, int mode) {
    if (state.auth_busy.exchange(true)) return;
    std::thread([&state, mode]() {
        std::string msg;
        bool ok = false;
        try {
            std::string resp;
            std::string body;
            {
                std::lock_guard<std::mutex> lock(state.mtx);
                const std::string type = (mode == 1) ? "register" : "login";
                body = BaseBody(type) + "&hwid=" + UrlEncode(kHwid) +
                       "&sessionid=" + UrlEncode(state.sessionid) +
                       "&username=" + UrlEncode(state.a_user) +
                       "&pass=" + UrlEncode(state.a_pass);
                if (mode == 1) body += "&key=" + UrlEncode(state.a_key);
            }
            const bool net = Post(body, resp);
            if (!net) {
                msg = "Connection failed. Check your internet.";
            } else if (Success(resp)) {
                ok = true;
                msg = "Authenticated";
            } else {
                std::string m = Field(resp, "message");
                msg = m.empty() ? "Authentication failed" : m;
            }
        } catch (const std::exception& e) {
            msg = std::string("Auth error: ") + e.what();
        } catch (...) {
            msg = "Auth error (unknown)";
        }
        {
            std::lock_guard<std::mutex> lock(state.mtx);
            state.auth_msg = msg;
            if (ok) state.authed = true;
            state.auth_busy = false;
        }
        if (ok) state.AddLog("[+] KeyAuth: " + std::string(mode == 1 ? "account created" : "login OK"));
    }).detach();
}

void Init(AppState& state) {
    std::thread([&state]() {
        std::string resp;
        std::string sid;
        bool ok = false;
        try {
            const bool net = Post(BaseBody("init"), resp);
            if (net && Success(resp)) {
                sid = Field(resp, "sessionid");
                ok = true;
            }
        } catch (...) {}
        bool autologin = false;
        {
            std::lock_guard<std::mutex> lock(state.mtx);
            if (ok) {
                state.sessionid = sid;
                state.auth_init_ok = true;
            }
            state.auth_init_done = true;
            autologin = ok && state.autologin_pending;
        }
        if (autologin) Run(state, state.auth_mode);
    }).detach();
}

} // namespace auth

namespace upd {
constexpr const char* kRaw = "https://raw.githubusercontent.com/claud1uallah/RoyalSpoofer/main/";

bool GetUrl(const std::string& url, std::string& out) {
    wchar_t host[256]{};
    wchar_t path[1024]{};
    wchar_t extra[512]{};
    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof(uc);
    uc.lpszHostName = host; uc.dwHostNameLength = 256;
    uc.lpszUrlPath = path; uc.dwUrlPathLength = 1024;
    uc.lpszExtraInfo = extra; uc.dwExtraInfoLength = 512;
    std::wstring wurl(url.begin(), url.end());
    if (!WinHttpCrackUrl(wurl.c_str(), 0, 0, &uc)) return false;
    std::wstring wpath(path);
    wpath += extra;

    HINTERNET ses = WinHttpOpen(L"RoyalSpoofer/" L"" ROYAL_VERSION, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!ses) return false;
    HINTERNET con = WinHttpConnect(ses, host, uc.nPort, 0);
    if (!con) { WinHttpCloseHandle(ses); return false; }
    DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET req = WinHttpOpenRequest(con, L"GET", wpath.c_str(), nullptr,
                                       WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!req) { WinHttpCloseHandle(con); WinHttpCloseHandle(ses); return false; }
    const wchar_t* hdr = L"Cache-Control: no-cache\r\nPragma: no-cache\r\n";
    BOOL ok = WinHttpSendRequest(req, hdr, (DWORD)-1L, nullptr, 0, 0, 0);
    if (ok) ok = WinHttpReceiveResponse(req, nullptr);
    if (ok) {
        DWORD avail = 0;
        do {
            avail = 0;
            if (!WinHttpQueryDataAvailable(req, &avail)) break;
            if (avail == 0) break;
            std::string chunk(avail, '\0');
            DWORD read = 0;
            if (!WinHttpReadData(req, chunk.data(), avail, &read)) break;
            out.append(chunk.data(), read);
        } while (avail > 0);
    }
    WinHttpCloseHandle(req);
    WinHttpCloseHandle(con);
    WinHttpCloseHandle(ses);
    return ok;
}

std::string Trim(std::string s) {
    size_t a = s.find_first_not_of(" \r\n\t");
    size_t b = s.find_last_not_of(" \r\n\t");
    if (a == std::string::npos) return {};
    return s.substr(a, b - a + 1);
}

std::vector<int> ParseVer(const std::string& v) {
    std::vector<int> o;
    int cur = 0;
    bool any = false;
    for (char c : v) {
        if (c >= '0' && c <= '9') { cur = cur * 10 + (c - '0'); any = true; }
        else if (c == '.') { o.push_back(cur); cur = 0; any = false; }
        else break;
    }
    if (any || !o.empty()) o.push_back(cur);
    return o;
}

int VerCmp(const std::string& a, const std::string& b) {
    const auto va = ParseVer(a), vb = ParseVer(b);
    const size_t n = (std::max)(va.size(), vb.size());
    for (size_t i = 0; i < n; ++i) {
        const int x = i < va.size() ? va[i] : 0;
        const int y = i < vb.size() ? vb[i] : 0;
        if (x != y) return x < y ? -1 : 1;
    }
    return 0;
}

void Check(AppState& st) {
    if (st.update_busy.exchange(true)) return;
    std::thread([&st]() {
        std::string body;
        const std::string url = std::string(kRaw) + "version.txt?t=" +
                                std::to_string((unsigned long long)GetTickCount64());
        const bool net = GetUrl(url, body);
        const std::string ver = Trim(body);
        bool newer = false;
        if (net && !ver.empty() && ver.size() < 32) {
            bool valid = true;
            for (char c : ver) if (!((c >= '0' && c <= '9') || c == '.')) { valid = false; break; }
            newer = valid && VerCmp(ver, ROYAL_VERSION) > 0;
        }
        if (newer) {
            {
                std::lock_guard<std::mutex> lock(st.mtx);
                st.update_version = ver;
                st.update_msg.clear();
            }
            st.update_available = true;
            st.AddLog("[*] Update available: v" + ver);
            Notify("Update available: v" + ver, true);
        }
        st.update_busy = false;
    }).detach();
}

void DownloadAndRestart(AppState& st, HWND hwnd) {
    if (st.update_busy.exchange(true)) return;
    std::string ver;
    {
        std::lock_guard<std::mutex> lock(st.mtx);
        ver = st.update_version;
        st.update_msg = "Downloading update...";
    }
    std::thread([&st, hwnd, ver]() {
        std::string blob;
        const bool ok = GetUrl(std::string(kRaw) + "RoyalSpoofer.exe", blob) && blob.size() > 100000;
        if (!ok) {
            {
                std::lock_guard<std::mutex> lock(st.mtx);
                st.update_msg = "Download failed - try again later";
            }
            st.update_busy = false;
            Notify("Update download failed", false);
            return;
        }
        wchar_t td[MAX_PATH]{};
        GetTempPathW(MAX_PATH, td);
        const std::wstring newp = std::wstring(td) + L"RoyalSpoofer_update.exe";
        {
            std::ofstream os(newp, std::ios::binary | std::ios::trunc);
            os.write(blob.data(), (std::streamsize)blob.size());
            if (!os) { st.update_busy = false; Notify("Update write failed", false); return; }
        }
        std::wstring orig = aegis::persist::persist_exe_override();
        if (orig.empty()) {
            wchar_t self[MAX_PATH]{};
            GetModuleFileNameW(nullptr, self, MAX_PATH);
            orig = self;
        }
        const std::wstring bat = std::wstring(td) + L"royal_update.bat";
        {
            std::ofstream os(bat, std::ios::binary | std::ios::trunc);
            os << "@echo off\r\n"
                  "timeout /t 2 /nobreak >nul\r\n"
                  "set n=0\r\n"
                  ":retry\r\n"
                  "copy /y \""; os << std::string(newp.begin(), newp.end());
            os << "\" \"" << std::string(orig.begin(), orig.end()) << "\" >nul 2>&1\r\n";
            os << "if errorlevel 1 (\r\n"
                  "  set /a n+=1\r\n"
                  "  if %n% geq 30 goto done\r\n"
                  "  timeout /t 1 /nobreak >nul\r\n"
                  "  goto retry\r\n"
                  ")\r\n"
                  ":done\r\n"
                  "start \"\" \"";
            os << std::string(orig.begin(), orig.end()) << "\"\r\n";
            os << "timeout /t 2 /nobreak >nul\r\n"
                  "del \"" << std::string(newp.begin(), newp.end()) << "\" >nul 2>&1\r\n"
                  "del \"%~f0\" >nul 2>&1\r\n";
        }
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
        PROCESS_INFORMATION pi{};
        std::wstring cmd = L"cmd.exe /c \"" + bat + L"\"";
        if (CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                           nullptr, nullptr, &si, &pi)) {
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
        }
        {
            std::lock_guard<std::mutex> lock(st.mtx);
            st.update_msg = "Restarting to v" + ver;
        }
        PostMessageW(hwnd, WM_CLOSE, 0, 0);
    }).detach();
}

} // namespace upd

void StartRefreshHwids(AppState& state) {
    if (state.busy.exchange(true)) return;
    {
        std::lock_guard<std::mutex> lock(state.mtx);
        state.status_banner = "Scanning hardware identifiers...";
    }
    std::thread([&state]() {
        auto snap = aegis::spoofer::snapshot_current_hwids();
        std::vector<std::wstring> wlines;
        SurfacesAudit(wlines);
        std::vector<std::string> lines;
        lines.reserve(wlines.size());
        for (const auto& wl : wlines) {
            lines.push_back(Narrow(wl));
        }
        {
            std::lock_guard<std::mutex> lock(state.mtx);
            state.hwids = std::move(snap);
            state.surface_report = std::move(lines);
            state.status_banner = "Hardware snapshot updated";
            state.last_ok = true;
        }
        state.busy = false;
    }).detach();
}

void StartAuditScan(AppState& state) {
    if (state.busy.exchange(true)) return;
    {
        std::lock_guard<std::mutex> lock(state.mtx);
        state.status_banner = "Scanning ROB RUN / EAC probes and leftover tracks...";
    }
    std::thread([&state]() {
        auto entries = aegis::spoofer::audit_ban_vectors();
        int leaks = 0;
        for (const auto& e : entries) {
            if (e.status == "LEAK" || e.status == "WARN") ++leaks;
        }
        {
            std::lock_guard<std::mutex> lock(state.mtx);
            state.audit_entries = std::move(entries);
            state.status_banner = leaks == 0
                ? "Leak Scan: All checks clean (0 leaks/mismatches)"
                : ("Leak Scan: Found " + std::to_string(leaks) + " leak/mismatch item(s)");
            state.last_ok = (leaks == 0);
        }
        state.busy = false;
    }).detach();
}

void StartFullSpoof(AppState& state, const aegis::spoofer::SpoofOptions& opts) {
    if (state.busy.exchange(true)) return;
    state.AddLog("[*] Starting full spoof...", true);
    {
        std::lock_guard<std::mutex> lock(state.mtx);
        state.status_banner = "Running full spoof...";
        state.last_ok = true;
        state.spoofed_ok = false;
    }
    std::thread([&state, opts]() {
        try {
            auto res = aegis::spoofer::run_full_spoof(opts, [&state](const std::string& msg) {
                state.AddLog(msg);
            });
            if (opts.spoof_gpu_edid || opts.clean_forensics_net) {
                state.AddLog("--- v2 enhancements ---");
                enhancements::run_all(
                    [&state](const std::string& m){ state.AddLog(m); },
                    opts.spoof_gpu_edid,
                    opts.clean_forensics_net,
                    opts.clean_forensics_net);
            }
            auto audit = aegis::spoofer::audit_ban_vectors();
            {
                std::lock_guard<std::mutex> lock(state.mtx);
                if (!res.checks.empty()) {
                    state.hwids = std::move(res.checks);
                }
                state.audit_entries = std::move(audit);
                state.last_ok = res.ok;
                state.spoofed_ok = res.ok;
                state.status_banner = res.summary.empty() ? (res.ok ? "Spoof completed" : "Spoof failed") : res.summary;
            }
            if (!res.error_detail.empty()) {
                state.AddLog("[!] Detail: " + res.error_detail);
            }
        } catch (const std::exception& e) {
            {
                std::lock_guard<std::mutex> lock(state.mtx);
                state.last_ok = false;
                state.spoofed_ok = false;
                state.status_banner = "Spoof failed with exception";
            }
            state.AddLog(std::string("[!] Exception: ") + e.what());
        } catch (...) {
            {
                std::lock_guard<std::mutex> lock(state.mtx);
                state.last_ok = false;
                state.spoofed_ok = false;
                state.status_banner = "Spoof failed with unknown exception";
            }
            state.AddLog("[!] Unknown exception during spoof");
        }
        state.busy = false;
    }).detach();
}

void RotateProfileWinId(SPOOF_PROFILE& profile) {
    GUID g{};
    if (CoCreateGuid(&g) == S_OK) {
        wchar_t gbuf[64]{};
        swprintf_s(gbuf, L"%08lX-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X",
                   g.Data1, g.Data2, g.Data3,
                   g.Data4[0], g.Data4[1], g.Data4[2], g.Data4[3],
                   g.Data4[4], g.Data4[5], g.Data4[6], g.Data4[7]);
        wcsncpy_s(profile.MachineGuid, gbuf, _TRUNCATE);
    }
    uint32_t rnd[4]{};
    if (BCryptGenRandom(nullptr, reinterpret_cast<PUCHAR>(rnd), sizeof(rnd), BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) {
        rnd[0] = static_cast<uint32_t>(GetTickCount64());
        rnd[1] = rnd[0] ^ 0x9E3779B9u;
        rnd[2] = rnd[1] ^ 0x85EBCA6Bu;
        rnd[3] = rnd[2] ^ 0xC2B2AE35u;
    }
    wchar_t pid[40]{};
    swprintf_s(pid, L"%05u-%05u-%05u-AA%03u",
               rnd[0] % 100000u, rnd[1] % 100000u, rnd[2] % 100000u, rnd[3] % 1000u);
    wcsncpy_s(profile.ProductId, pid, _TRUNCATE);
}

bool ApplyCleanerProfileOptions(AppState& state, bool clean_tpm, bool clean_winid, bool clean_wmi, bool evict_eac_tpm) {
    if (!clean_tpm && !clean_winid && !clean_wmi && !evict_eac_tpm)
        return true;

    bool all_ok = true;
    SPOOF_PROFILE profile{};
    bool have_profile = aegis::persist::load_profile(profile) && profile.IdentityValid;
    if (!have_profile) {
        MakeProfile(profile);
        have_profile = profile.IdentityValid != 0;
        if (have_profile && aegis::persist::save_profile(profile))
            state.AddLog("[Identity] No stored profile; one drawn and saved for the next full run.");
    } else if (clean_winid) {
        // Explicit MachineGuid rotation requested in Cleaner tab: rotate only
        // Windows Cryptography/ProductId while keeping SMBIOS/board fields intact.
        RotateProfileWinId(profile);
        aegis::persist::save_profile(profile);
    }

    if (clean_winid && have_profile) {
        std::wstring d;
        bool ok = WinIdApply(profile, d);
        aegis::spoofer::parity::spoof_os_and_telemetry_ids(profile.MachineGuid);
        if (!ok) all_ok = false;
        const std::string detail = d.empty()
            ? ("MachineGuid rotated to " + Narrow(profile.MachineGuid))
            : Narrow(d);
        state.AddLog(std::string("[Windows ID] ") + (ok ? "OK: " : "Warn: ") + detail);
    }
    if (clean_wmi && have_profile) {
        const std::string live_uuid = ReadLiveUuid();
        const std::string prof_uuid(profile.Uuid,
            strnlen(profile.Uuid, sizeof(profile.Uuid)));
        const bool table_matches =
            !live_uuid.empty() && _stricmp(live_uuid.c_str(), prof_uuid.c_str()) == 0;

        std::wstring d;
        bool ok = table_matches ? WmiIdentityApply(profile, d)
                                : WmiIdentityRestoreLive(d);
        if (!ok) all_ok = false;
        state.AddLog(std::string("[WMI] ") + (ok ? "OK: " : "Warn: ") + Narrow(d) +
            (table_matches ? " (mirror on active profile)"
                           : " (physical table not patched - mirror kept on live values)"));
    }
    if (clean_tpm) {
        std::wstring d;
        std::wstring seed(profile.MachineGuid);
        bool ok = TpmIdentityApply(seed, d);
        state.AddLog(std::string("[TPM] ") + (ok ? "OK: " : "Info: ") + Narrow(d));
    }
    if (evict_eac_tpm) {
        std::wstring d;
        bool ok = TpmEvictEacKey(d);
        state.AddLog(std::string("[TPM Quote Key] ") + (ok ? "OK: " : "Info: ") + Narrow(d));
    }
    return all_ok;
}

void StartDeepClean(AppState& state, bool clean_tpm, bool clean_winid, bool clean_wmi, bool evict_eac_tpm) {
    if (state.busy.exchange(true)) return;
    if (!state.elevated) {
        std::lock_guard<std::mutex> lock(state.mtx);
        state.status_banner = "Deep Clean failed: Run as Administrator";
        state.last_ok = false;
        state.logs.push_back("[-] Deep Clean requires Administrator privileges.");
        state.busy = false;
        return;
    }
    {
        std::lock_guard<std::mutex> lock(state.mtx);
        state.status_banner = "Running Deep Clean...";
        state.last_ok = true;
    }
    state.AddLog("----------------------------------------");
    state.AddLog("[Deep Clean] Stopping EAC/Steam/EOS services & clearing game traces...");
    std::thread([&state, clean_tpm, clean_winid, clean_wmi, evict_eac_tpm]() {
        const HRESULT com_hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        bool all_ok = true;
        try {
            aegis::spoofer::parity::enable_all_cleaner_privileges();
            aegis::spoofer::parity::kill_anticheat_processes();
            aegis::spoofer::parity::stop_anticheat_services();

            TraceReport rep = CleanRobRunTraces(false);
            state.AddLog("[Deep Clean] Game/AC traces removed: " + std::to_string(rep.removed) +
                         " (AC-critical: " + std::to_string(rep.ac_removed) +
                         ", Failed: " + std::to_string(rep.failed) + ")");

            state.AddLog("[Deep Clean] Running deep system, Steam, EAC, Kefir, and registry cleanup...");
            auto steam_roots = SteamRoots();
            aegis::spoofer::parity::DeepCleanReport deep_rep{};
            aegis::spoofer::parity::run_deep_cleaner_parity(steam_roots, &deep_rep);
            aegis::spoofer::parity::clean_steam_auth_traces(steam_roots, &deep_rep);
            state.AddLog("[Deep Clean] Parity: Killed=" + std::to_string(deep_rep.processes_killed) +
                         ", ServicesStopped=" + std::to_string(deep_rep.services_stopped) +
                         ", Files=" + std::to_string(deep_rep.files_removed) +
                         ", Reg=" + std::to_string(deep_rep.reg_deleted) +
                         ", RebootQueued=" + std::to_string(deep_rep.files_scheduled_reboot) +
                         ", Failed=" + std::to_string(deep_rep.files_failed + deep_rep.reg_failed));
            for (const auto& w : deep_rep.warnings) {
                state.AddLog("  [!] " + w);
            }
            if (deep_rep.reg_failed > 0)
                all_ok = false;

            state.AddLog("[Deep Clean] Running forensic, network, and event log wipe...");
            auto er = enhancements::run_all(
                [&state](const std::string& m) { state.AddLog(m); },
                /*run_edid=*/false,
                /*run_forensics=*/true,
                /*run_network=*/true,
                /*run_ram=*/false,
                /*run_verify=*/false,
                /*run_diskreg=*/false);
            state.AddLog("[Deep Clean] Summary: Prefetch=" + std::to_string(er.prefetch_wiped) +
                         ", BAM/DAM=" + std::to_string(er.bam_cleared) +
                         ", MUI=" + std::to_string(er.mui_cleared) +
                         ", ShimCache=" + std::string(er.shimcache_cleared ? "OK" : "Skip") +
                         ", Amcache=" + std::string(er.amcache_rotated ? "Rotated" : "Skip"));

            if (!ApplyCleanerProfileOptions(state, clean_tpm, clean_winid, clean_wmi, evict_eac_tpm))
                all_ok = false;

            if (deep_rep.files_scheduled_reboot > 0 || er.amcache_rotated) {
                state.AddLog("[Deep Clean] completed (reboot required to finish locked file/Amcache cleanup).");
            } else {
                state.AddLog("[Deep Clean] Deep Clean completed.");
            }
            {
                std::lock_guard<std::mutex> lock(state.mtx);
                if (!all_ok)
                    state.status_banner = "Deep Clean completed with warnings (check Activity Log)";
                else if (deep_rep.files_scheduled_reboot > 0 || er.amcache_rotated)
                    state.status_banner = "Deep Clean completed (restart PC before spoofing)";
                else
                    state.status_banner = "Deep Clean completed";
                state.last_ok = all_ok;
            }
        } catch (const std::exception& e) {
            state.AddLog(std::string("[!] Deep Clean failed exception: ") + e.what());
            std::lock_guard<std::mutex> lock(state.mtx);
            state.status_banner = "Deep Clean failed with exception";
            state.last_ok = false;
        } catch (...) {
            state.AddLog("[!] Deep Clean failed with unknown exception.");
            std::lock_guard<std::mutex> lock(state.mtx);
            state.status_banner = "Deep Clean failed with unknown exception";
            state.last_ok = false;
        }
        if (SUCCEEDED(com_hr)) CoUninitialize();
        state.busy = false;
    }).detach();
}

void StartTraceClean(AppState& state, bool clean_tpm, bool clean_winid, bool clean_wmi, bool evict_eac_tpm) {
    if (state.busy.exchange(true)) return;
    {
        std::lock_guard<std::mutex> lock(state.mtx);
        state.status_banner = "Cleaning traces and caches...";
        state.last_ok = true;
    }
    state.AddLog("----------------------------------------");
    state.AddLog("[Traces] Starting trace cleanup...");
    std::thread([&state, clean_tpm, clean_winid, clean_wmi, evict_eac_tpm]() {
        const HRESULT com_hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        bool all_ok = true;
        try {
            if (state.elevated) {
                aegis::spoofer::parity::enable_all_cleaner_privileges();
                aegis::spoofer::parity::kill_anticheat_processes();
                aegis::spoofer::parity::stop_anticheat_services();
            }

            TraceReport rep = CleanRobRunTraces(false);
            state.AddLog("[Traces] Removed: " + std::to_string(rep.removed) +
                         " (AC-critical: " + std::to_string(rep.ac_removed) +
                         ", system noise: " + std::to_string(rep.sys_removed) + ")" +
                         ", Missing: " + std::to_string(rep.missing) +
                         ", Failed: " + std::to_string(rep.failed));
            if (rep.ac_removed == 0) {
                state.AddLog("[Traces] AC-critical surfaces are clean. Repeat hits = Windows temp/prefetch (benign).");
            } else {
                for (const auto &lbl : rep.ac_labels) {
                    state.AddLog("  [AC] " + Narrow(lbl));
                }
            }
            for (const auto& l : rep.lines) {
                state.AddLog("  " + Narrow(l));
            }

            if (!state.elevated && (clean_tpm || clean_winid || clean_wmi || evict_eac_tpm)) {
                state.AddLog("[!] Not running as Administrator: HKLM identity/TPM/Prefetch steps skipped.");
                all_ok = false;
            } else {
                if (!ApplyCleanerProfileOptions(state, clean_tpm, clean_winid, clean_wmi, evict_eac_tpm))
                    all_ok = false;
            }
            state.AddLog(all_ok ? "[Traces] Trace cleanup completed."
                                : "[Traces] Trace cleanup completed (partial).");
            {
                std::lock_guard<std::mutex> lock(state.mtx);
                state.status_banner = all_ok
                    ? "Trace cleanup completed"
                    : "Trace cleanup partial (Run as Administrator for full clean)";
                state.last_ok = all_ok;
            }
        } catch (const std::exception& e) {
            state.AddLog(std::string("[!] Trace cleanup failed exception: ") + e.what());
            std::lock_guard<std::mutex> lock(state.mtx);
            state.status_banner = "Trace cleanup failed with exception";
            state.last_ok = false;
        } catch (...) {
            state.AddLog("[!] Trace cleanup failed with unknown exception.");
            std::lock_guard<std::mutex> lock(state.mtx);
            state.status_banner = "Trace cleanup failed with unknown exception";
            state.last_ok = false;
        }
        if (SUCCEEDED(com_hr)) CoUninitialize();
        state.busy = false;
    }).detach();
}

} // namespace

LONG WINAPI CrashLogFilter(EXCEPTION_POINTERS* ep) {
    if (ep && ep->ExceptionRecord) {
        wchar_t path[MAX_PATH]{};
        GetEnvironmentVariableW(L"ProgramData", path, MAX_PATH);
        std::wstring dir = std::wstring(path[0] ? path : L"C:\\ProgramData") + L"\\SysIntegrityBackup";
        CreateDirectoryW(dir.c_str(), nullptr);
        std::ofstream os(dir + L"\\crash.log", std::ios::app);
        if (os) {
            HMODULE mod = nullptr;
            GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                reinterpret_cast<LPCWSTR>(ep->ExceptionRecord->ExceptionAddress), &mod);
            uintptr_t base = reinterpret_cast<uintptr_t>(mod);
            uintptr_t addr = reinterpret_cast<uintptr_t>(ep->ExceptionRecord->ExceptionAddress);
            char msg[256]{};
            std::snprintf(msg, sizeof(msg),
                "[!] UNHANDLED EXCEPTION 0x%08lX at 0x%llX (offset 0x%llX)\r\n",
                static_cast<unsigned long>(ep->ExceptionRecord->ExceptionCode),
                static_cast<unsigned long long>(addr),
                static_cast<unsigned long long>(mod ? (addr - base) : 0ULL));
            os << msg;

            HANDLE hd = CreateFileW(AppState::DebugLogPath().c_str(), GENERIC_WRITE, FILE_SHARE_READ,
                nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (hd != INVALID_HANDLE_VALUE) {
                SetFilePointer(hd, 0, nullptr, FILE_END);
                DWORD w = 0;
                WriteFile(hd, msg, static_cast<DWORD>(std::strlen(msg)), &w, nullptr);
                FlushFileBuffers(hd);
                CloseHandle(hd);
            }
        }
    }
    return EXCEPTION_EXECUTE_HANDLER;
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR lpCmdLine, int) {
    SetUnhandledExceptionFilter(CrashLogFilter);
    ImGui_ImplWin32_EnableDpiAwareness();
    if (lpCmdLine && wcsstr(lpCmdLine, L"--boot-apply") != nullptr) {
        if (aegis::spoofer::has_incomplete_spoof_recovery()) {
            aegis::spoofer::restore_all_backups();
            return 0;
        }
        aegis::spoofer::apply_boot_persistence_profile();
        forensics::clear_eventlogs();
        return 0;
    }

    auto make_rand_w = [](size_t len) -> std::wstring {
        static constexpr wchar_t kAlnum[] = L"abcdefghijklmnopqrstuvwxyz0123456789";
        std::vector<uint8_t> b(len);
        BCryptGenRandom(nullptr, b.data(), static_cast<ULONG>(b.size()), BCRYPT_USE_SYSTEM_PREFERRED_RNG);
        std::wstring out(len, L'a');
        for (size_t i = 0; i < len; ++i)
            out[i] = kAlnum[b[i] % (sizeof(kAlnum) / sizeof(wchar_t) - 1)];
        return out;
    };

    const bool is_child_run = (lpCmdLine && wcsstr(lpCmdLine, L"--child-run") != nullptr);
    if (!is_child_run) {
        wchar_t self_path[MAX_PATH]{};
        wchar_t temp_dir[MAX_PATH]{};
        if (GetModuleFileNameW(nullptr, self_path, MAX_PATH) && GetTempPathW(MAX_PATH, temp_dir)) {
            std::wstring rand_exe = std::wstring(temp_dir) + make_rand_w(12) + L".exe";
            if (CopyFileW(self_path, rand_exe.c_str(), FALSE)) {
                std::wstring cmd = L"\"" + rand_exe + L"\" --child-run --orig-exe \"" + self_path + L"\"";
                if (lpCmdLine) { cmd += L" "; cmd += lpCmdLine; }
                STARTUPINFOW si{};
                si.cb = sizeof(si);
                PROCESS_INFORMATION pi{};
                if (CreateProcessW(rand_exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
                    CloseHandle(pi.hThread);
                    CloseHandle(pi.hProcess);
                    return 0;
                }
                DeleteFileW(rand_exe.c_str());
            }
        }
    } else if (lpCmdLine) {
        const wchar_t* tag = wcsstr(lpCmdLine, L"--orig-exe \"");
        if (tag) {
            tag += 12;
            const wchar_t* endq = wcschr(tag, L'"');
            if (endq && endq > tag)
                aegis::persist::persist_exe_override().assign(tag, static_cast<size_t>(endq - tag));
        }
    }

    const int killed_on_launch = aegis::spoofer::parity::kill_anticheat_processes();

    const std::wstring wnd_cls = make_rand_w(12);
    const std::wstring wnd_title = L"RoyalSpoofer";

    WNDCLASSEXW wc{
        sizeof(wc), CS_CLASSDC, WndProc, 0L, 0L, hInstance,
        LoadIconW(hInstance, MAKEINTRESOURCEW(2)),
        nullptr, nullptr, nullptr, wnd_cls.c_str(),
        LoadIconW(hInstance, MAKEINTRESOURCEW(2))
    };
    RegisterClassExW(&wc);

    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    const int win_w = 980, win_h = 780;
    const int win_x = work.left + ((work.right - work.left) - win_w) / 2;
    const int win_y = work.top + ((work.bottom - work.top) - win_h) / 2;
    HWND hwnd = CreateWindowExW(
        WS_EX_APPWINDOW, wc.lpszClassName, wnd_title.c_str(),
        WS_POPUP | WS_SYSMENU | WS_MINIMIZEBOX, win_x, win_y, win_w, win_h,
        nullptr, nullptr, wc.hInstance, nullptr);

    EnableWindowBlur(hwnd);
    {
        HRGN win_rgn = CreateRoundRectRgn(0, 0, win_w + 1, win_h + 1, 40, 40);
        SetWindowRgn(hwnd, win_rgn, TRUE);
    }

    if (!CreateDeviceD3D(hwnd)) {
        CleanupDeviceD3D();
        UnregisterClassW(wc.lpszClassName, wc.hInstance);
        return 1;
    }

    ShowWindow(hwnd, SW_SHOWDEFAULT);
    UpdateWindow(hwnd);
    SetForegroundWindow(hwnd);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    // nav keyboard disabled: prevents focus outlines
    LoadFonts(io);
    ApplyTheme();

    ImGui_ImplWin32_Init(hwnd);
    ImGui_ImplDX11_Init(g_pd3dDevice, g_pd3dDeviceContext);
    CreateLogoTexture();

    AppState state;
    state.LoadPreviousDebugLog();
    if (lpCmdLine && wcsstr(lpCmdLine, L"--preview")) state.authed = true;
    if (lpCmdLine && wcsstr(lpCmdLine, L"--spoofed")) state.spoofed_ok = true;
    for (int t = 0; t <= 4; ++t) { wchar_t tk[16]; swprintf_s(tk, L"--tab%d", t); if (lpCmdLine && wcsstr(lpCmdLine, tk)) state.active_tab = t; }
    {
        auto argval = [&](const wchar_t* key) -> std::string {
            const wchar_t* p = lpCmdLine ? wcsstr(lpCmdLine, key) : nullptr;
            if (!p) return {};
            p += wcslen(key);
            while (*p == L' ' || *p == L'=') ++p;
            std::string out;
            while (*p && *p != L' ' && *p != L'"') out += (char)*p++;
            return out;
        };
        const std::string u = argval(L"--user");
        const std::string pw = argval(L"--pass");
        const std::string k = argval(L"--key");
        if (!u.empty()) {
            strncpy_s(state.a_user, u.c_str(), _TRUNCATE);
            strncpy_s(state.a_pass, pw.c_str(), _TRUNCATE);
            strncpy_s(state.a_key, k.c_str(), _TRUNCATE);
            state.autologin_pending = true;
            state.auth_mode = (!k.empty() && !state.authed) ? 1 : 0;
        }
        if (!state.authed && lpCmdLine && wcsstr(lpCmdLine, L"--autologin") && !u.empty())
            state.autologin_pending = true;
    }
    auth::Init(state);
    std::thread([&state]() {
        for (;;) {
            std::this_thread::sleep_for(std::chrono::seconds(5));
            if (state.authed) { upd::Check(state); break; }
        }
        for (;;) {
            std::this_thread::sleep_for(std::chrono::minutes(20));
            if (state.authed) upd::Check(state);
        }
    }).detach();
    if (killed_on_launch > 0) {
        state.AddLog("[+] Launch terminator: closed " + std::to_string(killed_on_launch) +
                     " Steam / EAC / ROB RUN process(es).");
    }
    state.elevated = aegis::spoofer::is_elevated();
    if (state.elevated && aegis::spoofer::has_incomplete_spoof_recovery()) {
        bool recovered = aegis::spoofer::restore_all_backups();
        state.status_banner = recovered
            ? "Recovered from incomplete spoof shutdown (restored backup)"
            : "Detected incomplete spoof; attempted backup recovery";
        state.logs.push_back(recovered
            ? "[Recovery] Incomplete spoof detected from previous crash/reboot — restored pre-spoof backup."
            : "[Recovery] Incomplete spoof detected — partial backup restore completed.");
    }
    StartRefreshHwids(state);
    state.audit_entries = aegis::spoofer::audit_ban_vectors();

    bool opt_clean_tpm = false;
    bool opt_clean_winid = true;
    bool opt_clean_wmi = true;
    bool opt_clean_journal = false;
    aegis::spoofer::SpoofOptions spoof_opts;

    bool done = false;
    while (!done) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0U, 0U, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
            if (msg.message == WM_QUIT) done = true;
        }
        if (done) break;

        if (!g_pd3dDevice) {
            if (CreateDeviceD3D(hwnd)) {
                ImGui_ImplDX11_Init(g_pd3dDevice, g_pd3dDeviceContext);
            } else {
                Sleep(250);
                continue;
            }
        }

        if (g_ResizeWidth != 0 && g_ResizeHeight != 0) {
            CleanupRenderTarget();
            g_pSwapChain->ResizeBuffers(0, g_ResizeWidth, g_ResizeHeight, DXGI_FORMAT_UNKNOWN, 0);
            g_ResizeWidth = g_ResizeHeight = 0;
            CreateRenderTarget();
        }

        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        g_dt = (std::min)(ImGui::GetIO().DeltaTime, 0.05f);
        g_time += g_dt;

        {
            POINT pt{};
            RECT rc{};
            if (GetCursorPos(&pt) && GetWindowRect(hwnd, &rc) &&
                PtInRect(&rc, pt) && GetForegroundWindow() == hwnd)
                SetCursor(nullptr);
        }

        const ImGuiViewport* vp = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(vp->Pos);
        ImGui::SetNextWindowSize(vp->Size);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
        ImGui::Begin("RoyalRoot", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus);

        DrawBackdrop();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 wp = vp->Pos;
        const float W = vp->Size.x;

        const float bar_h = 58.0f;
        const ImVec2 bar_end(wp.x + W, wp.y + bar_h);
        dl->AddRectFilled(wp, bar_end, IM_COL32(12, 10, 14, 252));
        dl->AddLine(ImVec2(wp.x, bar_end.y), bar_end, Col(Theme::hairline));

        if (g_logoSrv)
            dl->AddImage((ImTextureID)(intptr_t)g_logoSrv, ImVec2(wp.x + 20, wp.y + 13),
                         ImVec2(wp.x + 20 + 32, wp.y + 13 + 32));
        dl->AddText(g_fontBold, 18.0f, ImVec2(wp.x + 60, wp.y + 13), IM_COL32(245, 245, 247, 255), "ROYAL");
        dl->AddText(g_fontSmall, 10.5f, ImVec2(wp.x + 60, wp.y + 34), IM_COL32(205, 96, 96, 255), "SPOOFER");

        struct NavItem { const char* label; int tab; unsigned int icon; bool with_text; };
        const NavItem nav[] = {
            {"Home", 0, 0xE80F, true},
            {"Spoofer", 1, 0xE7B8, false},
            {"Cleaner", 2, 0xE74D, false},
            {"Device", 4, 0xE7F4, false},
            {"Logs", 3, 0xE8A5, false},
        };
        float navx = wp.x + 150.0f;
        if (state.authed) {
        ImGui::PushFont(g_fontLabel);
        for (const auto& item : nav) {
            const bool active = (state.active_tab == item.tab);
            const ImVec2 ts = ImGui::CalcTextSize(item.label);
            const float iw = 16.0f;
            ImGui::PushID(item.label);
            const ImGuiID nid = ImGui::GetID(item.label);
            const ImGuiID tid = ImGui::GetID("txt");
            const float tv = Anim(tid, active, 9.0f);
            const float pillw = 32.0f + tv * (ts.x + 8.0f);
            const ImVec2 sz(pillw, 30.0f);
            ImGui::SetCursorScreenPos(ImVec2(navx, wp.y + 14.0f));
            ImGui::InvisibleButton(item.label, sz);
            const bool hov = ImGui::IsItemHovered();
            if (ImGui::IsItemClicked()) state.active_tab = item.tab;
            if (hov && tv < 0.5f) ImGui::SetTooltip("%s", item.label);
            const float hv = Anim(nid, hov && !active, 15.0f);
            const ImVec2 p = ImGui::GetItemRectMin();
            if (active) {
                dl->AddRectFilled(p, ImVec2(p.x + sz.x, p.y + sz.y), Col(Theme::accent), 8.0f);
            } else if (hv > 0.001f) {
                dl->AddRectFilled(p, ImVec2(p.x + sz.x, p.y + sz.y),
                                  IM_COL32(255, 255, 255, (int)(20.0f * hv)), 8.0f);
            }
            const ImU32 base_col = active ? IM_COL32(255, 255, 255, 255)
                                          : (hv > 0.001f ? IM_COL32(238, 238, 242, 255) : IM_COL32(190, 190, 196, 255));
            const ImU32 tcol = base_col;
            const std::string gl = Utf8FromCp(item.icon);
            const float icon_x = p.x + (32.0f - iw) * 0.5f + tv * 4.0f;
            dl->AddText(g_fontIcon, 15.5f, ImVec2(icon_x, p.y + 6.0f), tcol, gl.c_str());
            if (tv > 0.01f) {
                const int a = (int)(255.0f * (tv * tv));
                dl->AddText(ImVec2(p.x + 32.0f, p.y + (sz.y - ts.y) * 0.5f),
                            (base_col & 0x00FFFFFF) | ((ImU32)a << 24), item.label);
            }
            ImGui::PopID();
            navx += sz.x + 6.0f;
        }
        ImGui::PopFont();
        }

        {
            static bool dragging = false;
            static POINT drag_cursor{};
            static POINT drag_win{};
            const float drag_x = navx + 6.0f;
            const float drag_w = (wp.x + W - 104.0f) - drag_x;
            if (drag_w > 20.0f) {
                ImGui::SetCursorScreenPos(ImVec2(drag_x, wp.y));
                ImGui::InvisibleButton("dragbar", ImVec2(drag_w, bar_h));
                if (ImGui::IsItemActivated()) {
                    RECT wr{};
                    GetWindowRect(hwnd, &wr);
                    drag_win.x = wr.left;
                    drag_win.y = wr.top;
                    GetCursorPos(&drag_cursor);
                    dragging = true;
                }
                if (dragging && ImGui::IsItemActive()) {
                    POINT c{};
                    GetCursorPos(&c);
                    SetWindowPos(hwnd, nullptr, drag_win.x + (c.x - drag_cursor.x),
                                 drag_win.y + (c.y - drag_cursor.y), 0, 0,
                                 SWP_NOSIZE | SWP_NOZORDER);
                }
                if (!ImGui::IsItemActive()) dragging = false;
            }
        }

        {
            const ImVec2 bsz(30.0f, 26.0f);
            auto slot = [&](const char* id, float rx, const char* glyph, ImU32 hov_col) {
                ImGui::SetCursorScreenPos(ImVec2(wp.x + W - rx, wp.y + 15.0f));
                ImGui::InvisibleButton(id, bsz);
                if (ImGui::IsItemHovered())
                    dl->AddRectFilled(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), hov_col, 7.0f);
                dl->AddText(g_fontBold, 17.0f,
                            ImVec2(ImGui::GetItemRectMin().x + (bsz.x - ImGui::CalcTextSize(glyph).x) * 0.5f,
                                   ImGui::GetItemRectMin().y + (bsz.y - 20.0f) * 0.5f),
                            IM_COL32(228, 228, 232, 255), glyph);
            };
            slot("minbtn", 76.0f, "-", IM_COL32(255, 255, 255, 24));
            if (ImGui::IsItemClicked()) ShowWindow(hwnd, SW_MINIMIZE);
            slot("closebtn", 40.0f, "x", IM_COL32(224, 80, 80, 225));
            if (ImGui::IsItemClicked()) PostMessageW(hwnd, WM_CLOSE, 0, 0);
        }

        const char* section_name = "Home";
        switch (state.active_tab) {
            case 1: section_name = "Spoofer"; break;
            case 2: section_name = "Cleaner"; break;
            case 3: section_name = "Logs"; break;
            case 4: section_name = "Device"; break;
            default: section_name = "Home"; break;
        }
        if (!state.authed) {
            ImGui::PushFont(g_fontBody);
            const float cw = 420.0f;
            const float chh = (state.auth_mode == 1) ? 372.0f : 344.0f;
            const ImVec2 c0(wp.x + (W - cw) * 0.5f, wp.y + 150.0f);
            ImDrawList* ldl = dl;
            ldl->AddRectFilled(ImVec2(c0.x + 2, c0.y + 4), ImVec2(c0.x + cw + 2, c0.y + chh + 4), IM_COL32(0, 0, 0, 90), 18.0f);
            ldl->AddRectFilled(c0, ImVec2(c0.x + cw, c0.y + chh), Col(Theme::card), 18.0f);
            ldl->AddRect(c0, ImVec2(c0.x + cw, c0.y + chh), IM_COL32(206, 40, 46, 120), 18.0f, 0, 1.0f);

            ImGui::SetCursorScreenPos(ImVec2(c0.x + 30, c0.y + 26));
        if (g_logoSrv)
                ldl->AddImage((ImTextureID)(intptr_t)g_logoSrv, ImVec2(c0.x + 30, c0.y + 26),
                              ImVec2(c0.x + 70, c0.y + 66));
            ImGui::SetCursorScreenPos(ImVec2(c0.x + 30, c0.y + 74));
            ImGui::PushFont(g_fontTitle);
            ImGui::TextUnformatted("Welcome to ");
            ImGui::SameLine(0, 0);
            ImGui::TextColored(Theme::accent, "ROYAL");
            ImGui::PopFont();
            ImGui::SetCursorScreenPos(ImVec2(c0.x + 30, c0.y + 112));
            ImGui::TextColored(Theme::muted, state.auth_mode == 1 ? "Create your account to continue."
                                                                 : "Sign in to continue to the spoofer.");
            ImGui::Dummy(ImVec2(0, 10));

            ImGui::SetCursorScreenPos(ImVec2(c0.x + 30, c0.y + 140));
            ImGui::PushItemWidth(cw - 60);
            ImGui::InputTextWithHint("##user", "Username", state.a_user, sizeof(state.a_user));
            ImGui::SetCursorScreenPos(ImVec2(c0.x + 30, c0.y + 176));
            ImGui::InputTextWithHint("##pass", "Password", state.a_pass, sizeof(state.a_pass), ImGuiInputTextFlags_Password);
            if (state.auth_mode == 1) {
                ImGui::SetCursorScreenPos(ImVec2(c0.x + 30, c0.y + 212));
                ImGui::InputTextWithHint("##key", "License key", state.a_key, sizeof(state.a_key));
            }
            ImGui::PopItemWidth();

            ImGui::SetCursorScreenPos(ImVec2(c0.x + 30, c0.y + (state.auth_mode == 1 ? 248 : 218)));
            if (!state.auth_msg.empty())
                ImGui::TextColored(state.authed ? Theme::good : ImVec4(0.95f, 0.45f, 0.45f, 1.0f),
                                   "%s", state.auth_msg.c_str());
            if (state.auth_busy)
                ImGui::TextColored(Theme::muted, "Connecting...");
            else if (!state.auth_init_ok && state.auth_init_done)
                ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.45f, 1.0f), "KeyAuth init failed.");

            ImGui::SetCursorScreenPos(ImVec2(c0.x + 30, c0.y + chh - 96));
            const bool dis = state.auth_busy || !state.auth_init_ok;
            if (dis) ImGui::BeginDisabled();
            if (AccentButton(state.auth_mode == 1 ? "Create Account" : "Login", ImVec2(cw - 60, 40)))
                auth::Run(state, state.auth_mode);
            if (dis) ImGui::EndDisabled();
            ImGui::SetCursorScreenPos(ImVec2(c0.x + 30, c0.y + chh - 46));
            if (ImGui::Button(state.auth_mode == 1 ? "Already have an account? Login" : "No account? Register",
                              ImVec2(cw - 60, 40))) {
                state.auth_mode = state.auth_mode == 1 ? 0 : 1;
                state.auth_msg.clear();
            }
            ImGui::PopFont();
        } else {
        {
            const char* crumbs = "Login  >  Main Menu  >  ";
            dl->AddText(g_fontSmall, 12.5f, ImVec2(wp.x + 22, wp.y + 68), IM_COL32(150, 140, 140, 255), crumbs);
            const ImVec2 cw = ImGui::CalcTextSize(crumbs);
            dl->AddText(g_fontSmall, 12.5f, ImVec2(wp.x + 22 + cw.x, wp.y + 68), IM_COL32(225, 225, 228, 255), section_name);
        }

        static int prev_tab = -1;
        static float page_t = 1.0f;
        if (state.active_tab != prev_tab) { prev_tab = state.active_tab; page_t = 0.0f; }
        page_t = (std::min)(page_t + g_dt / 0.22f, 1.0f);
        const float page_e = EaseOut(page_t);

        const float body_top = wp.y + 104.0f;
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(30, 10));
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, page_e);
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
        ImGui::SetCursorScreenPos(ImVec2(wp.x, body_top));
        ImGui::BeginChild("Body", ImVec2(W - 26.0f, vp->Size.y - (body_top - wp.y) - 16.0f), false, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        if (page_t < 1.0f) ImGui::SetScrollY(0.0f);
        ImGui::Dummy(ImVec2(0, 8));
        ImGui::Indent(26.0f);
        const bool is_busy = state.busy.load();
        const bool spoofed = state.spoofed_ok.load();

        if (state.update_available) {
            BeginCard("UpdCard", ImVec2(0, 50));
            std::string uver, umsg;
            {
                std::lock_guard<std::mutex> lock(state.mtx);
                uver = state.update_version;
                umsg = state.update_msg;
            }
            if (!state.update_busy) {
                ImGui::SetCursorPos(ImVec2(ImGui::GetWindowWidth() - 198.0f, 9.0f));
                if (AccentButton("Download & Restart", ImVec2(180, 32))) upd::DownloadAndRestart(state, hwnd);
            }
            ImGui::SetCursorPos(ImVec2(30.0f, 13.0f));
            ImGui::PushFont(g_fontBold);
            ImGui::TextColored(Theme::accent, "UPDATE AVAILABLE");
            ImGui::PopFont();
            ImGui::SameLine(0, 12);
            ImGui::TextColored(Theme::text, "v%s", uver.c_str());
            ImGui::SameLine(0, 8);
            ImGui::TextColored(Theme::muted, "%s", umsg.empty() ? "- download and restart to apply it" : umsg.c_str());
            EndCard();
            ImGui::Dummy(ImVec2(0, 10));
        }

        if (state.active_tab == 0) {
            ImGui::PushFont(g_fontSmall);
            ImGui::TextColored(Theme::muted, "Welcome back");
            ImGui::PopFont();
            ImGui::PushFont(g_fontTitle);
            ImGui::TextUnformatted("You are currently ");
            ImGui::PopFont();
            ImGui::SameLine(0, 0);
            ImGui::PushFont(g_fontTitle);
            if (spoofed) {
                ImGui::TextColored(Theme::good, "spoofed");
                const ImVec2 p = ImGui::GetItemRectMin();
                const ImVec2 q = ImGui::GetItemRectMax();
                ImGui::GetWindowDrawList()->AddLine(ImVec2(p.x, q.y - 2), ImVec2(q.x, q.y - 2), Col(Theme::good), 2.0f);
            } else {
                ImGui::TextColored(Theme::accent, "not spoofed");
                const ImVec2 p = ImGui::GetItemRectMin();
                const ImVec2 q = ImGui::GetItemRectMax();
                ImGui::GetWindowDrawList()->AddLine(ImVec2(p.x, q.y - 2), ImVec2(q.x, q.y - 2), Col(Theme::accent), 2.0f);
            }
            ImGui::PopFont();
            ImGui::Dummy(ImVec2(0, 10));

            const float avail = (std::max)(ImGui::GetContentRegionAvail().y, 160.0f);
            const float colw = (ImGui::GetContentRegionAvail().x - 18.0f) * 0.52f;
            const float cardh = (avail - 20.0f) * 0.5f;

            ImGui::BeginChild("HomeLeft", ImVec2(colw, avail), false, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
            BeginCard("CardSpoof", ImVec2(0, cardh));
            Label("SPOOF");
            ImGui::Dummy(ImVec2(0, 2));
            CardTitle("Natural Spoof");
            Badge("RECOMMENDED");
            ImGui::Dummy(ImVec2(0, 6));
            MutedText("Spoofs disk, SMBIOS, volume, MAC and GPU identifiers.");
            ImGui::Dummy(ImVec2(0, 10));
            if (AccentButton("Open Spoofer", ImVec2(190, 38))) state.active_tab = 1;
            EndCard();

            ImGui::Dummy(ImVec2(0, 14));

            BeginCard("CardClean", ImVec2(0, cardh));
            Label("TRACES");
            ImGui::Dummy(ImVec2(0, 2));
            CardTitle("Super Clean");
            ImGui::Dummy(ImVec2(0, 6));
            MutedText("Clears ban traces, Steam auth and forensic logs.");
            ImGui::Dummy(ImVec2(0, 10));
            if (AccentButton("Open Cleaner", ImVec2(190, 38))) state.active_tab = 2;
            EndCard();
            ImGui::EndChild();

            ImGui::SameLine(0, 18);
            ImGui::BeginChild("HomeRight", ImVec2(0, avail), false, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

            const float rech = (avail - 14.0f) * 0.56f;
            BeginCard("CardRecent", ImVec2(0, rech));
            CardTitle("Recent Actions");
            Divider();
            {
                std::lock_guard<std::mutex> lock(state.mtx);
                if (state.logs.empty()) {
                    MutedText("No recent actions to display.");
                } else {
                    const int start = (std::max)(0, (int)state.logs.size() - 6);
                    for (int i = start; i < (int)state.logs.size(); ++i) {
                        ImGui::PushFont(g_fontSmall);
                        ImGui::TextWrapped("%s", state.logs[i].c_str());
                        ImGui::PopFont();
                    }
                }
            }
            EndCard();

            ImGui::Dummy(ImVec2(0, 14));

            BeginCard("CardUpdates", ImVec2(0, 0));
            CardTitle("Recent Updates");
            Divider();
            MutedText("- New natural spoof pipeline for all motherboards");
            MutedText("- Improved trace cleanup and forensics wipe");
            MutedText("- Kernel disk filter for serial spoofing");
            ImGui::Dummy(ImVec2(0, 6));
            if (ImGui::Button("Check for Updates", ImVec2(170, 30))) {
                if (!state.update_busy) { upd::Check(state); Notify("Checking for updates...", true); }
            }
            ImGui::SameLine(0, 10);
            MutedText("installed v" ROYAL_VERSION);
            EndCard();
            ImGui::EndChild();
        } else if (state.active_tab == 1) {
            static int mode = 0; // 0 HWID, 1 Traces
            const float colw = (ImGui::GetContentRegionAvail().x - 18.0f) * 0.42f;
            ImGui::BeginChild("SpoofLeft", ImVec2(colw, 0), false, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

            BeginCard("CardOptions", ImVec2(0, 0));
            CardTitle("Spoofing Options");
            ImGui::Dummy(ImVec2(0, 6));
            ImGui::PushFont(g_fontLabel);
            const ImVec2 p = ImGui::GetCursorScreenPos();
            ImDrawList* d2 = ImGui::GetWindowDrawList();
            const char* m0 = "HWID"; const char* m1 = "Traces";
            const ImVec2 t0 = ImGui::CalcTextSize(m0);
            const ImVec2 t1 = ImGui::CalcTextSize(m1);
            const ImVec2 pill0(p.x, p.y), pill0e(p.x + t0.x + 32, p.y + 34);
            const ImVec2 pill1(pill0e.x + 6, p.y), pill1e(pill0e.x + 6 + t1.x + 32, p.y + 34);
            d2->AddRectFilled(pill0, pill0e, IM_COL32(30, 26, 28, 255), 17.0f);
            d2->AddRectFilled(pill1, pill1e, IM_COL32(30, 26, 28, 255), 17.0f);
            if (mode == 0) d2->AddRectFilled(pill0, pill0e, Col(Theme::accent), 17.0f);
            else d2->AddRectFilled(pill1, pill1e, Col(Theme::accent), 17.0f);
            d2->AddText(ImVec2(pill0.x + 16, pill0.y + 8), mode == 0 ? IM_COL32(255,255,255,255) : IM_COL32(190,190,195,255), m0);
            d2->AddText(ImVec2(pill1.x + 16, pill1.y + 8), mode == 1 ? IM_COL32(255,255,255,255) : IM_COL32(190,190,195,255), m1);
            ImGui::InvisibleButton("mode0", ImVec2(pill0e.x - pill0.x, 34));
            if (ImGui::IsItemClicked()) mode = 0;
            ImGui::SetCursorScreenPos(ImVec2(pill1.x, pill1.y));
            ImGui::InvisibleButton("mode1", ImVec2(pill1e.x - pill1.x, 34));
            if (ImGui::IsItemClicked()) mode = 1;
            ImGui::PopFont();
            ImGui::Dummy(ImVec2(0, 6));
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8, 5));

            if (mode == 0) {
                ImGui::SetNextItemWidth(220);
                ImGui::TextDisabled("Profile mode");
                ImGui::Checkbox("Permanent Mode (boot persistence)", &spoof_opts.permanent_mode);
                ImGui::Checkbox("Rotate identity (new HWID)", &spoof_opts.rotate_identity);
                ImGui::Dummy(ImVec2(0, 4));
                if (ImGui::Button("Select All Safe", ImVec2(150, 30))) {
                    spoof_opts.spoof_disk = spoof_opts.spoof_smbios = spoof_opts.spoof_volume = true;
                    spoof_opts.spoof_mac = spoof_opts.spoof_gpu_edid = spoof_opts.spoof_os_wmi = true;
                    spoof_opts.spoof_pnp_parity = spoof_opts.clean_game_traces = true;
                    spoof_opts.clean_steam_auth = spoof_opts.clean_forensics_net = true;
                    spoof_opts.touch_tpm = false;
                }
                ImGui::SameLine();
                if (ImGui::Button("Reset", ImVec2(90, 30))) spoof_opts = aegis::spoofer::SpoofOptions{};
                ImGui::Dummy(ImVec2(0, 4));
                ImGui::Checkbox("Spoof Disk Serials", &spoof_opts.spoof_disk);
                ImGui::Checkbox("Spoof SMBIOS + BIOS Registry", &spoof_opts.spoof_smbios);
                ImGui::Checkbox("Spoof Volume Serials", &spoof_opts.spoof_volume);
                ImGui::Checkbox("Randomize MAC Addresses", &spoof_opts.spoof_mac);
                ImGui::Checkbox("Spoof GPU VideoID / VBIOS / EDID", &spoof_opts.spoof_gpu_edid);
                ImGui::Checkbox("Spoof OS / WMI / Telemetry", &spoof_opts.spoof_os_wmi);
                ImGui::Checkbox("Clean PnP / HardwareConfig", &spoof_opts.spoof_pnp_parity);
                ImGui::PushStyleColor(ImGuiCol_Text, Theme::accent);
                ImGui::Checkbox("Touch TPM WMI & EAC Key", &spoof_opts.touch_tpm);
                ImGui::PopStyleColor();
            } else {
                ImGui::Checkbox("Clean ROB RUN / EAC / EOS traces", &spoof_opts.clean_game_traces);
                ImGui::Checkbox("Clean Steam Auth (loginusers / ssfn)", &spoof_opts.clean_steam_auth);
                ImGui::Checkbox("Clean Forensics / Network / EventLogs", &spoof_opts.clean_forensics_net);
            }
            ImGui::PopStyleVar();
            EndCard();
            ImGui::EndChild();

            ImGui::SameLine(0, 18);
            ImGui::BeginChild("SpoofRight", ImVec2(0, 0), false, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
            BeginCard("CardRun", ImVec2(0, 0));
            Label("SPOOF");
            ImGui::Dummy(ImVec2(0, 2));
            CardTitle("Natural Spoof");
            Badge("RECOMMENDED");
            ImGui::Dummy(ImVec2(0, 6));
            MutedText("Spoofs disk, SMBIOS, volume, MAC, GPU and telemetry identifiers.");
            ImGui::Dummy(ImVec2(0, 4));
            MutedText("Applies a fresh, coherent hardware identity.");
            ImGui::Dummy(ImVec2(0, 10));
            if (is_busy) ImGui::BeginDisabled();
            if (AccentButton("Run Full Spoof", ImVec2(220, 40))) { StartFullSpoof(state, spoof_opts); Notify("Full spoof started", true); }
            if (is_busy) ImGui::EndDisabled();
            ImGui::Dummy(ImVec2(0, 8));
            if (is_busy) ImGui::BeginDisabled();
            if (ImGui::Button("Disable Boot Persistence", ImVec2(240, 34))) {
                bool ok = aegis::spoofer::disable_boot_persistence();
                std::lock_guard<std::mutex> lock(state.mtx);
                state.status_banner = ok ? "Boot persistence disabled" : "No active boot persistence task found";
                state.last_ok = true;
                state.logs.push_back(ok ? "[+] Boot persistence task removed; stored identity kept for future runs."
                                        : "[*] No boot persistence task was active.");
                Notify(ok ? "Boot persistence disabled" : "No persistence task found", ok);
            }
            if (ImGui::Button("Restore Backup (Revert All)", ImVec2(240, 34))) {
                bool ok = aegis::spoofer::restore_all_backups();
                std::lock_guard<std::mutex> lock(state.mtx);
                state.status_banner = ok ? "Pre-spoof backup restored" : "Restore attempted (no full backup file found)";
                state.last_ok = ok;
                state.logs.push_back(ok ? "[+] All backed-up registry keys, MAC, GPU, EDID & boot persistence reverted."
                                        : "[!] Journaled values reverted; binary backup file was not found.");
                Notify(ok ? "Backup restored" : "Restore failed", ok);
            }
            if (is_busy) ImGui::EndDisabled();
            ImGui::Dummy(ImVec2(0, 12));
            ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(206, 40, 46, 34));
            ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 10.0f);
            ImGui::BeginChild("Warn", ImVec2(0, 40), false);
            {
                ImDrawList* wdl = ImGui::GetWindowDrawList();
                const ImVec2 wmn = ImGui::GetWindowPos();
                wdl->AddRectFilled(wmn, ImVec2(wmn.x + 3, wmn.y + ImGui::GetWindowHeight()),
                                   Col(Theme::accent), 3.0f, ImDrawFlags_RoundCornersLeft);
                wdl->AddRect(wmn, ImVec2(wmn.x + ImGui::GetWindowWidth(), wmn.y + ImGui::GetWindowHeight()),
                             IM_COL32(206, 40, 46, 90), 10.0f, 0, 1.0f);
            }
            ImGui::SetCursorPos(ImVec2(16, 11));
            ImGui::PushStyleColor(ImGuiCol_Text, Theme::accent);
            ImGui::TextUnformatted("! WARNING  -  This action is irreversible");
            ImGui::PopStyleColor();
            ImGui::EndChild();
            ImGui::PopStyleVar();
            ImGui::PopStyleColor();
            ImGui::Dummy(ImVec2(0, 14));
            Divider();
            ImGui::Dummy(ImVec2(0, 6));
            Label("RECENT OUTPUT");
            ImGui::Dummy(ImVec2(0, 4));
            {
                std::lock_guard<std::mutex> lock(state.mtx);
                if (state.logs.empty()) {
                    MutedText("No actions yet this session.");
                } else {
                    const int start = (std::max)(0, (int)state.logs.size() - 5);
                    for (int i = start; i < (int)state.logs.size(); ++i) {
                        const std::string& l = state.logs[i];
                        const bool ok = l.find("[+]") != std::string::npos;
                        ImGui::PushFont(g_fontSmall);
                        ImGui::PushStyleColor(ImGuiCol_Text, ok ? Theme::good : Theme::muted);
                        ImGui::PushTextWrapPos(ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x);
                        ImGui::TextWrapped("%s", l.c_str());
                        ImGui::PopTextWrapPos();
                        ImGui::PopStyleColor();
                        ImGui::PopFont();
                    }
                }
            }
            ImGui::Dummy(ImVec2(0, 10));
            Divider();
            ImGui::Dummy(ImVec2(0, 4));
            {
                std::lock_guard<std::mutex> lock(state.mtx);
                ImGui::PushFont(g_fontSmall);
                ImGui::TextColored(Theme::muted, "Status");
                ImGui::PopFont();
                ImGui::PushStyleColor(ImGuiCol_Text, state.last_ok ? Theme::good : Theme::accent);
                ImGui::PushTextWrapPos(ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x);
                ImGui::TextWrapped("%s", state.status_banner.c_str());
                ImGui::PopTextWrapPos();
                ImGui::PopStyleColor();
            }
            EndCard();
            ImGui::EndChild();
        } else if (state.active_tab == 2) {
            ImGui::PushFont(g_fontTitle);
            ImGui::TextUnformatted("Clean ");
            ImGui::SameLine(0, 0);
            ImGui::TextColored(Theme::accent, "traces");
            ImGui::PopFont();
            MutedText("Remove ban logs and leftovers from your disk without a full driver mapping.");
            ImGui::Dummy(ImVec2(0, 10));

            const float colw = (ImGui::GetContentRegionAvail().x - 18.0f) * 0.5f;
            ImGui::BeginChild("CleanLeft", ImVec2(colw, 180), false, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
            BeginCard("CardSuper", ImVec2(0, 180));
            Label("TRACES");
            ImGui::Dummy(ImVec2(0, 2));
            CardTitle("Super Clean");
            ImGui::Dummy(ImVec2(0, 6));
            MutedText("Clears ban traces, Steam auth and forensic logs.");
            ImGui::Dummy(ImVec2(0, 10));
            if (is_busy) ImGui::BeginDisabled();
            if (AccentButton("Run Super Clean", ImVec2(200, 38))) {
                StartTraceClean(state, opt_clean_tpm, opt_clean_winid, opt_clean_wmi, opt_clean_journal);
                Notify("Super clean started", true);
            }
            if (is_busy) ImGui::EndDisabled();
            EndCard();
            ImGui::EndChild();

            ImGui::SameLine(0, 18);
            ImGui::BeginChild("CleanRight", ImVec2(0, 180), false, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
            BeginCard("CardDeep", ImVec2(0, 180));
            Label("TRACES");
            ImGui::Dummy(ImVec2(0, 2));
            CardTitle("Deep Clean");
            ImGui::Dummy(ImVec2(0, 6));
            MutedText("Remove all ban traces detected in your computer. Requires Administrator.");
            ImGui::Dummy(ImVec2(0, 10));
            if (is_busy) ImGui::BeginDisabled();
            if (AccentButton("Run Deep Clean", ImVec2(200, 38))) {
                StartDeepClean(state, opt_clean_tpm, opt_clean_winid, opt_clean_wmi, opt_clean_journal);
                Notify("Deep clean started", true);
            }
            if (is_busy) ImGui::EndDisabled();
            EndCard();
            ImGui::EndChild();

            ImGui::Dummy(ImVec2(0, 16));
            BeginCard("CleanOpts", ImVec2(0, 112));
            CardTitle("Cleaner Options");
            ImGui::Dummy(ImVec2(0, 4));
            ImGui::Checkbox("Rotate Windows Cryptography / MachineGuid", &opt_clean_winid);
            ImGui::SameLine(0, 24);
            ImGui::Checkbox("Rotate WMI Hardware Identity", &opt_clean_wmi);
            ImGui::Checkbox("Clean TPM Endorsement Registry", &opt_clean_tpm);
            ImGui::SameLine(0, 24);
            ImGui::Checkbox("Evict Persistent EAC TPM Quote Key", &opt_clean_journal);
            EndCard();
        } else if (state.active_tab == 4) {
            ImGui::PushFont(g_fontTitle);
            ImGui::TextUnformatted("System ");
            ImGui::SameLine(0, 0);
            ImGui::TextColored(Theme::accent, "device");
            ImGui::PopFont();
            MutedText("Current hardware identifiers and security state as the game sees them.");
            ImGui::Dummy(ImVec2(0, 10));
            const float colw = (ImGui::GetContentRegionAvail().x - 18.0f) * 0.5f;
            ImGui::BeginChild("DevLeft", ImVec2(colw, 0), false, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
            BeginCardScrollable("DevHw", ImVec2(0, 0));
            CardTitle("Hardware Identifiers");
            Divider();
            {
                std::lock_guard<std::mutex> lock(state.mtx);
                for (const auto& row : state.hwids) {
                    MutedText(row.name);
                    ImGui::PushFont(g_fontBody);
                    ImGui::TextUnformatted(row.before.c_str());
                    if (!row.after.empty()) {
                        ImGui::TextColored(row.changed ? Theme::good : ImVec4(0.90f, 0.72f, 0.30f, 1.0f),
                                           "  -> %s ( %s )", row.after.c_str(), row.changed ? "Spoofed" : "Unchanged");
                    }
                    ImGui::PopFont();
                    ImGui::Dummy(ImVec2(0, 4));
                }
                if (state.hwids.empty()) MutedText("No snapshot yet.");
            }
            if (is_busy) ImGui::BeginDisabled();
            if (AccentButton("Refresh Hardware Snapshot", ImVec2(240, 36))) {
                StartRefreshHwids(state);
                state.audit_entries = aegis::spoofer::audit_ban_vectors();
                Notify("Hardware snapshot refreshed", true);
            }
            if (is_busy) ImGui::EndDisabled();
            EndCardScrollable();
            ImGui::EndChild();
            ImGui::SameLine(0, 18);
            ImGui::BeginChild("DevRight", ImVec2(0, 0), false, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
            BeginCardScrollable("DevAudit", ImVec2(0, 0));
            CardTitle("Ban Vectors / Leaks");
            Divider();
            if (is_busy) ImGui::BeginDisabled();
            if (AccentButton("Scan Ban Vectors", ImVec2(200, 36))) { StartAuditScan(state); Notify("Ban vector scan started", true); }
            if (is_busy) ImGui::EndDisabled();
            ImGui::Dummy(ImVec2(0, 8));
            {
                std::lock_guard<std::mutex> lock(state.mtx);
                for (const auto& row : state.audit_entries) {
                    ImVec4 col = row.status == "OK" ? Theme::good : (row.status == "WARN" ? ImVec4(0.95f,0.78f,0.25f,1) : Theme::bad);
                    ImGui::TextColored(col, "[%s] %s", row.status.c_str(), row.category.c_str());
                    MutedText(row.value);
                    ImGui::Dummy(ImVec2(0, 3));
                }
            }
            EndCardScrollable();
            ImGui::EndChild();
        } else if (state.active_tab == 3) {
            ImGui::PushFont(g_fontTitle);
            ImGui::TextUnformatted("Activity ");
            ImGui::SameLine(0, 0);
            ImGui::TextColored(Theme::accent, "logs");
            ImGui::PopFont();
            MutedText("Live event stream, forensic trail and per-run diagnostics.");
            ImGui::Dummy(ImVec2(0, 8));
            if (ImGui::Button("Copy Logs", ImVec2(120, 32))) {
                std::lock_guard<std::mutex> lock(state.mtx);
                std::string all;
                for (const auto& l : state.logs) { all += l; all += "\n"; }
                ImGui::SetClipboardText(all.c_str());
            }
            ImGui::SameLine(0, 8);
            if (ImGui::Button("Clear Logs", ImVec2(110, 32))) {
                std::lock_guard<std::mutex> lock(state.mtx);
                state.logs.clear();
            }
            ImGui::SameLine(0, 8);
            if (ImGui::Button("Open Log File", ImVec2(140, 32))) {
                ShellExecuteW(nullptr, L"open", AppState::DebugLogPath().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            }
            static bool errors_only = false;
            static bool auto_scroll = true;
            ImGui::SameLine(0, 22);
            ImGui::AlignTextToFramePadding();
            ImGui::PushStyleColor(ImGuiCol_Text, Theme::text);
            ImGui::Checkbox("Errors only", &errors_only);
            ImGui::SameLine(0, 18);
            ImGui::Checkbox("Auto-scroll", &auto_scroll);
            ImGui::PopStyleColor();
            ImGui::Dummy(ImVec2(0, 8));
            BeginCardScrollable("AllLogs", ImVec2(0, 0));
            {
                std::lock_guard<std::mutex> lock(state.mtx);
                for (const auto& line : state.logs) {
                    const bool is_err = (line.find("[!]") != std::string::npos ||
                                         line.find("[-]") != std::string::npos ||
                                         line.find("Exception") != std::string::npos ||
                                         line.find("Failed") != std::string::npos ||
                                         line.find("failed") != std::string::npos ||
                                         line.find("error") != std::string::npos);
                    if (errors_only && !is_err) continue;
                    const bool is_ok = (line.find("[+]") != std::string::npos);
                    ImVec4 col = is_err ? Theme::bad : (is_ok ? Theme::good : Theme::text);
                    ImGui::PushStyleColor(ImGuiCol_Text, col);
                    ImGui::TextWrapped("%s", line.c_str());
                    ImGui::PopStyleColor();
                }
                if (auto_scroll && ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 20.0f)
                    ImGui::SetScrollHereY(1.0f);
            }
            EndCardScrollable();
        }

        ImGui::Unindent(26.0f);
        ImGui::EndChild();
        ImGui::PopStyleColor();
        ImGui::PopStyleVar();
        ImGui::PopStyleVar();
        }
        ImGui::End();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();

        DrawToasts();

        ImGui::Render();
        const float clear_color[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        g_pd3dDeviceContext->OMSetRenderTargets(1, &g_mainRenderTargetView, nullptr);
        g_pd3dDeviceContext->ClearRenderTargetView(g_mainRenderTargetView, clear_color);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        HRESULT hr = g_pSwapChain->Present(1, 0);
        if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET) {
            ImGui_ImplDX11_Shutdown();
            CleanupDeviceD3D();
            bool recreated = false;
            for (int attempt = 0; attempt < 24 && !recreated; ++attempt) {
                Sleep(250);
                if (CreateDeviceD3D(hwnd)) {
                    ImGui_ImplDX11_Init(g_pd3dDevice, g_pd3dDeviceContext);
                    CreateLogoTexture();
                    recreated = true;
                }
            }
            if (!recreated) {
                Sleep(100);
            }
        }
    }

    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    CleanupDeviceD3D();
    DestroyWindow(hwnd);
    UnregisterClassW(wc.lpszClassName, wc.hInstance);
    if (is_child_run) {
        wchar_t self_path[MAX_PATH]{};
        if (GetModuleFileNameW(nullptr, self_path, MAX_PATH)) {
            MoveFileExW(self_path, nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
            std::wstring cmd = L"cmd.exe /C ping 127.0.0.1 -n 2 > nul & del /f /q \"" + std::wstring(self_path) + L"\"";
            STARTUPINFOW si{};
            si.cb = sizeof(si);
            si.dwFlags = STARTF_USESHOWWINDOW;
            si.wShowWindow = SW_HIDE;
            PROCESS_INFORMATION pi{};
            if (CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
                CloseHandle(pi.hThread);
                CloseHandle(pi.hProcess);
            }
        }
    }
    return 0;
}
