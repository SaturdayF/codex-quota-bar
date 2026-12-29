#include "app.hpp"
#include <commdlg.h>
#include <windowsx.h>
namespace quota {
constexpr int CaptionHeight = 32;
enum {
    NavAppearance = 100,
    NavGeneral,
    NavAdvanced,
    NavDeepSeek,
    NavAnalytics,
    NavHub,
    NavAntigravity,
    Save = 110,
    Cancel,
    Style = 200,
    Scale,
    HourColor,
    WeekColor,
    ResetColors,
    Letters,
    Remaining,
    Percent,
    Animate,
    Demo,
    Display = 220,
    Startup,
    ShowHour,
    ShowWeek,
    ResetQuotas,
    AvoidIcons,
    Path = 240,
    Browse,
    Interval,
    Refresh,
    Exit,
    Uninstall,
    OpenFolder,
    CheckUpdate,
    BackgroundOpacity,
    IconOpacity,
    AppearanceMode,
    DeepSeekEnabled = 260,
    DeepSeekToken = 262,
    DeepSeekInterval,
    DeepSeekRefresh,
    DeepSeekClear,
    DeepSeekPlatform,
    DeepSeekHelp,
    DeepSeekAlwaysShow,
    DeepSeekBadge,
    DeepSeekFlash = 271,
    DeepSeekLogin = PlatformLoginButton,
    AntigravityEnabled = 280,
    AntigravityAlwaysShow,
    AntigravityStyle,
    AntigravityScale,
    AntigravityPath,
    AntigravityBrowse,
    AntigravityInterval,
    AntigravityRefresh
};
static std::wstring controlText(HWND w) {
    int n = GetWindowTextLengthW(w);
    std::wstring value(n + 1, L'\0');
    GetWindowTextW(w, value.data(), n + 1);
    value.resize(n);
    return value;
}
enum class ControlSkin : DWORD_PTR { Button, Edit, Combo, Slider };

static SettingsWindow *controlOwner(HWND w) {
    return reinterpret_cast<SettingsWindow *>(GetWindowLongPtrW(GetAncestor(w, GA_ROOT), GWLP_USERDATA));
}
static const GlassPalette &controlColors(HWND w) {
    auto settings = controlOwner(w);
    return glassPalette(settings && settings->draft.darkAppearance);
}

static void glassControl(Graphics &g, RectF bounds, float d, const GlassPalette &colors,
                         bool hot = false, bool pressed = false, bool primary = false, bool disabled = false) {
    bool dark = colors.ink.GetR() > 128;
    BYTE opacity = disabled ? 24 : pressed ? 40 : hot ? 100 : 65;
    Color fill = primary ? Color(opacity, 94, 142, 213) : Color(opacity, 255, 255, 255);
    if (dark && !primary) fill = Color(BYTE(opacity / 2), 255, 255, 255);
    GraphicsPath shape;
    roundPath(shape, bounds, 9 * d);
    SolidBrush surface(fill);
    g.FillPath(&surface, &shape);
    LinearGradientBrush rim(PointF(bounds.X, bounds.Y), PointF(bounds.X, bounds.GetBottom()),
                            Color(dark ? 65 : 140, 255, 255, 255), colors.border);
    Pen edge(&rim, 1);
    g.DrawPath(&edge, &shape);
}

static void paintControl(HWND w, HDC dc, ControlSkin skin) {
    RECT rect{};
    GetClientRect(w, &rect);
    if (rect.right < 4 || rect.bottom < 4) return;
    float d = GetDpiForWindow(w) / 96.f;
    bool focused = GetFocus() == w;
    const auto &colors = controlColors(w);
    Surface surface(rect.right, rect.bottom);
    {
        Graphics g(surface.bitmap.get());
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        if (auto owner = controlOwner(w)) owner->paintGlass(g, w, surface.width, surface.height);
        else g.Clear(colors.mid);
        RectF bounds(.5f, .5f, rect.right - 1.f, rect.bottom - 1.f);
        if (skin == ControlSkin::Edit) {
            glassControl(g, bounds, d, colors, focused);
            // Native EDIT owns layout, selection, scrolling, IME and password masking.
            // Remove only its flat background from the offscreen text layer.
            Surface text(rect.right, rect.bottom);
            HBRUSH brush = CreateSolidBrush(colors.inputBrush());
            FillRect(text.dc, &rect, brush); DeleteObject(brush);
            DefSubclassProc(w, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(text.dc), PRF_CLIENT);
            wchar_t cue[256]{};
            bool placeholder = !GetWindowTextLengthW(w) &&
                SendMessageW(w, EM_GETCUEBANNER, reinterpret_cast<WPARAM>(cue), std::size(cue));
            if (placeholder) {
                HBRUSH bg = CreateSolidBrush(colors.inputBrush());
                FillRect(text.dc, &rect, bg); DeleteObject(bg);
            }
            if (auto font = SendMessageW(w, WM_GETFONT, 0, 0)) SelectObject(text.dc, reinterpret_cast<HFONT>(font));
            TEXTMETRICW metrics{}; GetTextMetricsW(text.dc, &metrics);
            RECT nativeText{}; SendMessageW(w, EM_GETRECT, 0, reinterpret_cast<LPARAM>(&nativeText));
            int inset = std::max(0L, (rect.bottom - metrics.tmHeight) / 2) - nativeText.top;
            if (focused) {
                POINT caret{};
                if (GetCaretPos(&caret)) SetCaretPos(caret.x, nativeText.top + inset);
            }
            GdiFlush();
            int bg[] = {colors.deep.GetB(), colors.deep.GetG(), colors.deep.GetR()};
            int ink[] = {colors.ink.GetB(), colors.ink.GetG(), colors.ink.GetR()};
            for (int i = 0; i < text.width * text.height; ++i) {
                BYTE *pixel = text.pixels + i * 4;
                double coverage = 0;
                for (int c = 0; c < 3; ++c)
                    coverage = std::max(coverage, std::abs(int(pixel[c]) - bg[c]) / double(std::max(1, std::abs(ink[c] - bg[c]))));
                coverage = std::clamp(coverage, 0., 1.);
                bool colored = false;
                for (int c = 0; c < 3; ++c)
                    colored |= std::abs(pixel[c] - (bg[c] + coverage * (ink[c] - bg[c]))) > 12;
                if (colored) coverage = 1; // Keep native selection colors.
                int alpha = int(std::ceil(coverage * 255));
                for (int c = 0; c < 3; ++c)
                    pixel[c] = BYTE(std::clamp(int(pixel[c]) - (bg[c] * (255 - alpha) + 127) / 255, 0, alpha));
                pixel[3] = BYTE(alpha);
            }
            GraphicsPath clip;
            roundPath(clip, bounds, 9 * d);
            auto saved = g.Save();
            g.SetClip(&clip);
            g.DrawImage(text.bitmap.get(), 0, inset);
            if (placeholder)
                drawUiText(g, cue, RectF(10 * d, 0, rect.right - 20 * d, float(rect.bottom)), 15 * d, colors.muted);
            g.Restore(saved);
        } else if (skin == ControlSkin::Combo) {
            glassControl(g, bounds, d, colors, GetPropW(w, L"VibrancyHover") != nullptr,
                         SendMessageW(w, CB_GETDROPPEDSTATE, 0, 0) != 0, false, !IsWindowEnabled(w));
            drawUiText(g, controlText(w), RectF(8 * d, 0, rect.right - 32 * d, float(rect.bottom)),
                       15 * d, colors.ink);
            float x = rect.right - 13 * d, y = rect.bottom / 2.f;
            Pen chevron(colors.secondary, 1);
            PointF arrow[] = {{x - 4 * d, y - 2 * d}, {x, y + 2 * d}, {x + 4 * d, y - 2 * d}};
            g.DrawLines(&chevron, arrow, 3);
        } else {
            RECT channel{}, thumb{};
            SendMessageW(w, TBM_GETCHANNELRECT, 0, reinterpret_cast<LPARAM>(&channel));
            SendMessageW(w, TBM_GETTHUMBRECT, 0, reinterpret_cast<LPARAM>(&thumb));
            float y = (thumb.top + thumb.bottom) / 2.f;
            float x = (thumb.left + thumb.right) / 2.f;
            bool dark = colors.ink.GetR() > 128;
            Color accent = dark ? Color(255, 120, 172, 255) : Color(255, 66, 125, 207);
            fillRound(g, RectF(float(channel.left), y - 2 * d, float(channel.right - channel.left), 4 * d),
                      2 * d, dark ? Color(255, 113, 121, 136) : Color(255, 164, 176, 194));
            if (x > channel.left)
                fillRound(g, RectF(float(channel.left), y - 2 * d, x - channel.left, 4 * d), 2 * d, accent);
            // Keep focus local to the thumb; never outline the whole control.
            bool keyboardFocus = focused && !(SendMessageW(w, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS);
            if (keyboardFocus)
                fillRound(g, RectF(x - 11 * d, y - 11 * d, 22 * d, 22 * d), 11 * d,
                          Color(75, accent.GetR(), accent.GetG(), accent.GetB()));
            fillRound(g, RectF(x - 8 * d, y - 7 * d, 16 * d, 16 * d), 8 * d, Color(30, 0, 0, 0));
            drawPanel(g, RectF(x - 7 * d, y - 7 * d, 14 * d, 14 * d), 7 * d,
                      Color(255, 255, 255, 255), accent);
        }
        if (focused && skin != ControlSkin::Slider && !(SendMessageW(w, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS)) {
            GraphicsPath path;
            roundPath(path, bounds, 9 * d);
            Pen edge(colors.focus, 1);
            g.DrawPath(&edge, &path);
        }
    }
    BitBlt(dc, 0, 0, surface.width, surface.height, surface.dc, 0, 0, SRCCOPY);
}

static LRESULT CALLBACK controlSkin(HWND w, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR data) {
    auto skin = static_cast<ControlSkin>(data);
    if (msg == WM_NCDESTROY) {
        RemovePropW(w, L"VibrancyHover");
        RemoveWindowSubclass(w, controlSkin, id);
    } else if (msg == WM_MOUSEMOVE && (skin == ControlSkin::Button || skin == ControlSkin::Combo) && !GetPropW(w, L"VibrancyHover")) {
        TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, w, 0};
        if (TrackMouseEvent(&track)) {
            SetPropW(w, L"VibrancyHover", reinterpret_cast<HANDLE>(1));
            if (GetDlgCtrlID(w) == CheckUpdate)
                if (auto owner = controlOwner(w)) owner->refreshUpdateButton();
            InvalidateRect(w, nullptr, FALSE);
        }
    } else if (msg == WM_MOUSELEAVE && (skin == ControlSkin::Button || skin == ControlSkin::Combo)) {
        RemovePropW(w, L"VibrancyHover");
        if (GetDlgCtrlID(w) == CheckUpdate)
            if (auto owner = controlOwner(w)) owner->refreshUpdateButton();
        InvalidateRect(w, nullptr, FALSE);
    } else if (msg == WM_ERASEBKGND && skin != ControlSkin::Button) {
        return 1;
    } else if (msg == WM_PAINT && skin != ControlSkin::Button) {
        if (skin == ControlSkin::Edit) HideCaret(w);
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(w, &ps);
        paintControl(w, dc, skin);
        EndPaint(w, &ps);
        if (skin == ControlSkin::Edit) ShowCaret(w);
        return 0;
    } else if (msg == WM_PRINTCLIENT && skin != ControlSkin::Button) {
        paintControl(w, reinterpret_cast<HDC>(wp), skin);
        return 0;
    }
    auto result = DefSubclassProc(w, msg, wp, lp);
    if (msg == WM_SETFOCUS || msg == WM_KILLFOCUS ||
        (skin == ControlSkin::Edit && (msg == WM_CHAR || msg == WM_KEYDOWN || msg == WM_SETTEXT ||
         msg == EM_SETSEL || msg == EM_REPLACESEL || msg == WM_CUT || msg == WM_PASTE ||
         msg == WM_CLEAR || msg == WM_UNDO || msg == EM_UNDO || msg == EM_SCROLLCARET ||
         msg == WM_LBUTTONDOWN || msg == WM_LBUTTONUP || msg == WM_MOUSEMOVE ||
         msg == WM_IME_STARTCOMPOSITION || msg == WM_IME_COMPOSITION || msg == WM_IME_ENDCOMPOSITION)))
        RedrawWindow(w, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
    return result;
}

static void comboRow(Graphics &g, HWND combo, RectF bounds, int index, bool selected) {
    if (index < 0) return;
    const auto &colors = controlColors(combo);
    float d = GetDpiForWindow(combo) / 96.f;
    if (selected)
        fillRound(g, RectF(bounds.X + 4 * d, bounds.Y + 2 * d, bounds.Width - 8 * d, bounds.Height - 4 * d),
                  7 * d, colors.ink.GetR() > 128 ? Color(40, 255, 255, 255) : Color(28, 58, 89, 128));
    auto length = SendMessageW(combo, CB_GETLBTEXTLEN, index, 0);
    if (length == CB_ERR) return;
    std::wstring label(size_t(length) + 1, L'\0');
    SendMessageW(combo, CB_GETLBTEXT, index, reinterpret_cast<LPARAM>(label.data()));
    label.resize(size_t(length));
    drawUiText(g, label, RectF(bounds.X + 12 * d, bounds.Y, bounds.Width - 40 * d, bounds.Height), 15 * d, colors.ink);
    if (SendMessageW(combo, CB_GETCURSEL, 0, 0) == index) {
        float x = bounds.GetRight() - 17 * d, y = bounds.Y + bounds.Height / 2;
        Pen pen(colors.secondary, 1.5f * d);
        PointF tick[] = {{x - 4 * d, y}, {x - d, y + 3 * d}, {x + 5 * d, y - 4 * d}};
        g.DrawLines(&pen, tick, 3);
    }
}
static BackdropMode comboBackdrop(HWND list) {
    auto value = reinterpret_cast<INT_PTR>(GetPropW(list, L"VibrancyBackdrop"));
    return value ? BackdropMode(value - 1) : BackdropMode::Solid;
}
static void drawComboOption(const DRAWITEMSTRUCT &item) {
    int width = item.rcItem.right - item.rcItem.left, height = item.rcItem.bottom - item.rcItem.top;
    if (width <= 0 || height <= 0) return;
    COMBOBOXINFO info{sizeof(info)}; GetComboBoxInfo(item.hwndItem, &info);
    Surface row(width, height);
    {
        Graphics g(row.bitmap.get()); g.SetSmoothingMode(SmoothingModeAntiAlias);
        paintBackdrop(g, controlColors(item.hwndItem), comboBackdrop(info.hwndList));
        comboRow(g, item.hwndItem, RectF(0, 0, float(width), float(height)), int(item.itemID), (item.itemState & ODS_SELECTED) != 0);
    }
    BitBlt(item.hDC, item.rcItem.left, item.rcItem.top, width, height, row.dc, 0, 0, SRCCOPY);
}
static LRESULT CALLBACK comboListSkin(HWND w, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR data) {
    HWND combo = reinterpret_cast<HWND>(data);
    if (msg == WM_NCDESTROY) {
        RemovePropW(w, L"VibrancyBackdrop");
        RemoveWindowSubclass(w, comboListSkin, id);
        return DefSubclassProc(w, msg, wp, lp);
    }
    if ((msg == WM_SHOWWINDOW && wp) ||
        (msg == WM_WINDOWPOSCHANGING && (reinterpret_cast<WINDOWPOS *>(lp)->flags & SWP_SHOWWINDOW))) {
        auto owner = controlOwner(combo);
        auto mode = configureBackdrop(w, owner && owner->draft.darkAppearance);
        SetPropW(w, L"VibrancyBackdrop", reinterpret_cast<HANDLE>(INT_PTR(mode) + 1));
    }
    if (msg == WM_ERASEBKGND || msg == WM_NCPAINT) return 1;
    if (msg == WM_PAINT || msg == WM_PRINTCLIENT) {
        PAINTSTRUCT ps{};
        HDC dc = msg == WM_PAINT ? BeginPaint(w, &ps) : reinterpret_cast<HDC>(wp);
        RECT rect{}; GetClientRect(w, &rect);
        if (rect.right > 0 && rect.bottom > 0) {
            Surface surface(rect.right, rect.bottom);
            {
                Graphics g(surface.bitmap.get()); g.SetSmoothingMode(SmoothingModeAntiAlias);
                const auto &colors = controlColors(combo);
                paintBackdrop(g, colors, comboBackdrop(w));
                int count = int(SendMessageW(w, LB_GETCOUNT, 0, 0));
                int selected = int(SendMessageW(w, LB_GETCURSEL, 0, 0));
                for (int index = std::max(0, int(SendMessageW(w, LB_GETTOPINDEX, 0, 0))); index < count; ++index) {
                    RECT item{};
                    if (SendMessageW(w, LB_GETITEMRECT, index, reinterpret_cast<LPARAM>(&item)) == LB_ERR || item.top >= rect.bottom) break;
                    comboRow(g, combo, RectF(float(item.left), float(item.top), float(item.right - item.left), float(item.bottom - item.top)), index, index == selected);
                }
                GraphicsPath edge; roundPath(edge, RectF(.5f, .5f, rect.right - 1.f, rect.bottom - 1.f), 9 * GetDpiForWindow(w) / 96.f);
                Pen border(colors.border, 1); g.DrawPath(&border, &edge);
            }
            BitBlt(dc, 0, 0, rect.right, rect.bottom, surface.dc, 0, 0, SRCCOPY);
        }
        if (msg == WM_PAINT) EndPaint(w, &ps);
        return 0;
    }
    auto result = DefSubclassProc(w, msg, wp, lp);
    if (msg == WM_SIZE) {
        RECT r{}; GetWindowRect(w, &r);
        int diameter = MulDiv(18, GetDpiForWindow(w), 96);
        auto region = CreateRoundRectRgn(0, 0, r.right - r.left + 1, r.bottom - r.top + 1, diameter, diameter);
        if (!SetWindowRgn(w, region, FALSE)) DeleteObject(region);
    }
    if (msg == WM_MOUSEMOVE || msg == WM_KEYDOWN || msg == WM_MOUSEWHEEL || msg == WM_VSCROLL ||
        msg == LB_SETCURSEL || msg == LB_SETTOPINDEX || msg == WM_SHOWWINDOW)
        InvalidateRect(w, nullptr, FALSE);
    return result;
}

static void registerSettingsClass(const wchar_t *name, WNDPROC proc) {
    WNDCLASSEXW c{};
    c.cbSize = sizeof(c);
    c.hInstance = GetModuleHandleW(nullptr);
    c.lpfnWndProc = proc;
    c.lpszClassName = name;
    c.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    c.hIcon = LoadIconW(c.hInstance, MAKEINTRESOURCEW(1));
    RegisterClassExW(&c);
}
static bool isToggle(int id) {
    return id == Letters || id == Remaining || id == Percent || id == Animate || id == Startup ||
           id == ShowHour || id == ShowWeek || id == DeepSeekEnabled || id == DeepSeekAlwaysShow ||
           id == DeepSeekBadge || id == DeepSeekFlash || id == AvoidIcons ||
           id == AntigravityEnabled || id == AntigravityAlwaysShow;
}
SettingsWindow::SettingsWindow(Application *a, HMONITOR requested)
    : app(a), draft(a->settings), startup(startupEnabled()) {
    hubDraft=a->hubConfig;if(hubDraft.deviceId.empty())hubDraft.deviceId="quota-"+newHubSecret().substr(0,24);
    simulatedGlass = a->testing || a->preview;
    auto all = monitors();
    for (auto &m : all)
        if (m.handle == requested || (!requested && m.primary))
            monitor = m;
    if (!monitor.handle && !all.empty())
        monitor = all.front();
    dpi = monitor.dpi;
    registerSettingsClass(L"CodexQuotaBar.Native.Settings", procedure);
    registerSettingsClass(L"CodexQuotaBar.Native.Content", contentProcedure);
    registerSettingsClass(L"CodexQuotaBar.Native.Viewport", viewportProcedure);
    registerSettingsClass(L"CodexQuotaBar.Native.Palette", paletteProcedure);
    registerSettingsClass(L"CodexQuotaBar.Native.Help", helpProcedure);
    window =
        CreateWindowExW(WS_EX_APPWINDOW, L"CodexQuotaBar.Native.Settings", L"Codex Quota Bar 设置",
                        WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, monitor.work.left + 40, monitor.work.top + 40,
                        px(1000), px(730), nullptr, nullptr, GetModuleHandleW(nullptr), this);
    if (!window)
        throw std::runtime_error("Cannot create settings window");
    SetWindowPos(window, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    viewport = CreateWindowExW(WS_EX_COMPOSITED, L"CodexQuotaBar.Native.Viewport", L"",
                              WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, 0, 0, 1, 1, window,
                              nullptr, GetModuleHandleW(nullptr), this);
    content = CreateWindowExW(0, L"CodexQuotaBar.Native.Content", L"",
                              WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, 0, 0, 1, 1, viewport,
                              nullptr, GetModuleHandleW(nullptr), this);
    if (!viewport || !content) throw std::runtime_error("Cannot create settings viewport");
    applyAppearance();
    font = CreateFontW(-px(15), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                       CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
    createControls();
    selectPage(4);
    SetTimer(window, 1, 16, nullptr);
}
SettingsWindow::~SettingsWindow() {
    usageCancel = true;
    if (usageTask.valid()) { try { usageTask.get(); } catch (...) {} }
    agyUsageCancel = true;
    if (agyUsageTask.valid()) { try { agyUsageTask.get(); } catch (...) {} }
    quotaPopup.reset();
    updateCancel = true;
    if (updateDownload.valid()) {
        try { discardUpdate(updateDownload.get()); } catch (const std::exception &) {}
    }
    tokenStop = true;
    if (tokenWorker.joinable()) tokenWorker.join();
    closeHelp();
    closePalette();
    if (window)
        DestroyWindow(window);
    if (font)
        DeleteObject(font);
    if (background)
        DeleteObject(background);
}
HWND SettingsWindow::button(const wchar_t *text, int id, int p) {
    HWND parent = p < 0 ? window : content;
    HWND w =
        CreateWindowExW(0, L"BUTTON", text, WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 1, 1,
                        parent, reinterpret_cast<HMENU>(INT_PTR(id)), GetModuleHandleW(nullptr), nullptr);
    SetPropW(w, L"QuotaPage", reinterpret_cast<HANDLE>(INT_PTR(p + 2)));
    SendMessageW(w, WM_SETFONT, reinterpret_cast<WPARAM>(font), FALSE);
    SetWindowSubclass(w, controlSkin, 1, DWORD_PTR(ControlSkin::Button));
    controls.push_back(w);
    return w;
}
void SettingsWindow::createControls() {
    button(L"外观", NavAppearance, -1);
    button(L"常规", NavGeneral, -1);
    button(L"高级", NavAdvanced, -1);
    button(L"DeepSeek 相关设置", NavDeepSeek, -1);
    button(L"Antigravity", NavAntigravity, -1);
    button(L"Codex", NavAnalytics, -1);
    button(L"多设备同步", NavHub, -1);
    button(L"保存更改", Save, -1);
    button(L"取消", Cancel, -1);
    auto control = [&](const wchar_t *cls, const wchar_t *text, int id, int p, DWORD style) {
        bool combo = std::wstring_view(cls) == L"COMBOBOX";
        bool edit = std::wstring_view(cls) == L"EDIT";
        if (combo) style |= CBS_OWNERDRAWFIXED | CBS_HASSTRINGS;
        HWND w = CreateWindowExW(0, cls, text,
                                 WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_TABSTOP | style, 0, 0, 1, 1, content,
                                 reinterpret_cast<HMENU>(INT_PTR(id)), GetModuleHandleW(nullptr), nullptr);
        SetPropW(w, L"QuotaPage", reinterpret_cast<HANDLE>(INT_PTR(p + 2)));
        SendMessageW(w, WM_SETFONT, reinterpret_cast<WPARAM>(font), FALSE);
        if (combo) {
            SendMessageW(w, CB_SETITEMHEIGHT, WPARAM(-1), px(24));
            SendMessageW(w, CB_SETITEMHEIGHT, 0, px(32));
            COMBOBOXINFO info{sizeof(info)};
            if (GetComboBoxInfo(w, &info)) {
                SetWindowSubclass(info.hwndList, comboListSkin, 1, reinterpret_cast<DWORD_PTR>(w));
                SetWindowLongPtrW(info.hwndList, GWL_STYLE, GetWindowLongPtrW(info.hwndList, GWL_STYLE) & ~WS_BORDER);
                SetWindowLongPtrW(info.hwndList, GWL_EXSTYLE,
                                  (GetWindowLongPtrW(info.hwndList, GWL_EXSTYLE) & ~WS_EX_CLIENTEDGE) | WS_EX_NOACTIVATE);
                SetWindowPos(info.hwndList, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
            }
        }
        if (edit) SendMessageW(w, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(px(10), px(10)));
        SetWindowSubclass(w, controlSkin, 1, DWORD_PTR(combo ? ControlSkin::Combo :
                                                         edit ? ControlSkin::Edit : ControlSkin::Slider));
        controls.push_back(w);
        return w;
    };
    styles = control(L"COMBOBOX", L"", Style, 0, CBS_DROPDOWNLIST | WS_VSCROLL);
    for (auto &n : StyleNames)
        SendMessageW(styles, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(n.c_str()));
    SendMessageW(styles, CB_SETCURSEL, draft.styleIndex(), 0);
    auto appearance = control(L"COMBOBOX", L"", AppearanceMode, 0, CBS_DROPDOWNLIST);
    SendMessageW(appearance, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"浅色模式"));
    SendMessageW(appearance, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"深色模式"));
    SendMessageW(appearance, CB_SETCURSEL, draft.darkAppearance ? 1 : 0, 0);
    scale = control(TRACKBAR_CLASSW, L"显示大小", Scale, 0, TBS_NOTICKS | TBS_HORZ);
    SendMessageW(scale, TBM_SETRANGE, TRUE, MAKELPARAM(60, 140));
    SendMessageW(scale, TBM_SETPOS, TRUE, int(std::round(draft.scale * 100)));
    opacitySlider = control(TRACKBAR_CLASSW, L"底色不透明度", BackgroundOpacity, 0, TBS_NOTICKS | TBS_HORZ);
    SendMessageW(opacitySlider, TBM_SETRANGE, TRUE, MAKELPARAM(0, 100));
    SendMessageW(opacitySlider, TBM_SETPOS, TRUE, draft.backgroundOpacity);
    iconOpacitySlider = control(TRACKBAR_CLASSW, L"Codex 图标不透明度", IconOpacity, 0, TBS_NOTICKS | TBS_HORZ);
    SendMessageW(iconOpacitySlider, TBM_SETRANGE, TRUE, MAKELPARAM(10, 100));
    SendMessageW(iconOpacitySlider, TBM_SETPOS, TRUE, draft.iconOpacity);
    button(L"5 小时", HourColor, 0);
    button(L"每周", WeekColor, 0);
    button(L"默认颜色", ResetColors, 0);
    button(L"仪表中间显示 H 和 W", Letters, 0);
    button(L"在图标上展示余量", Remaining, 0);
    button(L"显示百分号", Percent, 0);
    button(L"启动与额度重置动画", Animate, 0);
    button(L"预览动画", Demo, 0);
    display = control(L"COMBOBOX", L"", Display, 1, CBS_DROPDOWNLIST | WS_VSCROLL);
    SendMessageW(display, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"所有屏幕"));
    SendMessageW(display, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"仅主屏幕"));
    int index = draft.displayMode == "primary" ? 1 : 0;
    auto all = monitors();
    for (size_t i = 0; i < all.size(); ++i) {
        auto name = all[i].name + (all[i].primary ? L"（主屏）" : L"");
        SendMessageW(display, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(name.c_str()));
        if (draft.displayMode == "selected" && std::find(draft.displays.begin(), draft.displays.end(),
                                                         utf8(all[i].name)) != draft.displays.end())
            index = int(i) + 2;
    }
    SendMessageW(display, CB_SETCURSEL, index, 0);
    button(L"随 Windows 登录启动", Startup, 1);
    button(L"显示 5 小时额度", ShowHour, 1);
    button(L"显示周额度", ShowWeek, 1);
    button(L"恢复套餐默认", ResetQuotas, 1);
    button(L"图标自动避让", AvoidIcons, 1);
    button(L"自动跟随 DeepSeekHarness", DeepSeekEnabled, 3);
    button(L"未启动时也显示余额", DeepSeekAlwaysShow, 3);
    button(L"显示 DSH 图标", DeepSeekBadge, 3);
    button(L"更新时闪烁提示", DeepSeekFlash, 3);
    deepSeekToken = control(L"EDIT", L"", DeepSeekToken, 3, ES_PASSWORD | ES_AUTOHSCROLL);
    SendMessageW(deepSeekToken, EM_SETLIMITTEXT, 2560, 0);
    bool hasToken = !app->testing && !deepSeekCredential().empty();
    SendMessageW(deepSeekToken, EM_SETCUEBANNER, 0, reinterpret_cast<LPARAM>(hasToken ? L"已保存；留空保持不变" : L"粘贴平台 userToken；输入将被隐藏"));
    deepSeekInterval = control(L"COMBOBOX", L"", DeepSeekInterval, 3, CBS_DROPDOWNLIST);
    const wchar_t *deepIntervals[] = {L"1 分钟", L"2 分钟", L"5 分钟"};
    for (auto label : deepIntervals) SendMessageW(deepSeekInterval, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label));
    SendMessageW(deepSeekInterval, CB_SETCURSEL, draft.deepSeekInterval == 120 ? 1 : draft.deepSeekInterval == 300 ? 2 : 0, 0);
    button(L"立即刷新", DeepSeekRefresh, 3);
    button(L"清除凭证", DeepSeekClear, 3);
    button(L"打开 DeepSeek 平台", DeepSeekPlatform, 3);
    button(L"凭证填写说明", DeepSeekHelp, 3);
    button(L"一键获取凭证", DeepSeekLogin, 3);
    button(L"自动跟随 Antigravity", AntigravityEnabled, 6);
    button(L"未启动时也显示余量", AntigravityAlwaysShow, 6);
    antigravityStyle = control(L"COMBOBOX", L"", AntigravityStyle, 6, CBS_DROPDOWNLIST | WS_VSCROLL);
    for (const auto &n : AntigravityStyleNames)
        SendMessageW(antigravityStyle, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(n.c_str()));
    SendMessageW(antigravityStyle, CB_SETCURSEL, antigravityStyleIndex(draft.antigravityStyle), 0);
    antigravityScale = control(TRACKBAR_CLASSW, L"显示大小", AntigravityScale, 6, TBS_NOTICKS | TBS_HORZ);
    SendMessageW(antigravityScale, TBM_SETRANGE, TRUE, MAKELPARAM(60, 140));
    SendMessageW(antigravityScale, TBM_SETPOS, TRUE, int(std::round(draft.antigravityScale * 100)));
    antigravityPath = control(L"EDIT", draft.antigravityPath.c_str(), AntigravityPath, 6, ES_AUTOHSCROLL);
    SendMessageW(antigravityPath, EM_SETCUEBANNER, 0, reinterpret_cast<LPARAM>(L"留空自动查找 agy.exe"));
    button(L"浏览…", AntigravityBrowse, 6);
    antigravityInterval = control(L"COMBOBOX", L"", AntigravityInterval, 6, CBS_DROPDOWNLIST);
    const wchar_t *agyIntervals[] = {L"1 分钟", L"2 分钟", L"5 分钟", L"10 分钟"};
    for (int i = 0; i < 4; ++i) {
        SendMessageW(antigravityInterval, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(agyIntervals[i]));
        if (draft.antigravityInterval == AntigravityIntervals[i])
            SendMessageW(antigravityInterval, CB_SETCURSEL, i, 0);
    }
    button(L"立即刷新", AntigravityRefresh, 6);
    path = control(L"EDIT", draft.codexPath.c_str(), Path, 2, ES_AUTOHSCROLL);
    SendMessageW(path, EM_SETCUEBANNER, 0, reinterpret_cast<LPARAM>(L"自动查找 Codex CLI"));
    button(L"浏览…", Browse, 2);
    interval = control(L"COMBOBOX", L"", Interval, 2, CBS_DROPDOWNLIST);
    const wchar_t *labels[] = {L"15 秒", L"30 秒", L"1 分钟", L"2 分钟", L"5 分钟"};
    for (int i = 0; i < 5; ++i) {
        SendMessageW(interval, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(labels[i]));
        if (draft.interval == Intervals[i])
            SendMessageW(interval, CB_SETCURSEL, i, 0);
    }
    button(L"立即刷新", Refresh, 2);
    button(L"退出额度工具", Exit, 2);
    button(L"卸载程序", Uninstall, 2);
    button(L"打开文件夹", OpenFolder, 2);
    button(L"检查更新", CheckUpdate, 2);
    for (const auto &entry : std::vector<std::pair<const wchar_t *, int>>{
             {L"近 7 天",UsageSeven},{L"近 30 天",UsageThirty},{L"费用",UsageCost},{L"Token",UsageTokens},
             {L"按天",UsageDay},{L"按小时",UsageHour},{L"模型",UsageModels},{L"项目",UsageProjects},
             {L"会话",UsageSessions},{L"账户",UsageAccounts},{L"刷新统计",UsageRefresh},
             {L"24 小时",UsageRange24},{L"7 天",UsageRange7},{L"30 天",UsageRange30},{L"导出 CSV",UsageExport},{L"导入 CSV",UsageImport},{L"额度详情",UsageQuota},{L"返回全部",UsageClear},{L"上一页",UsagePrevious},{L"下一页",UsageNext}}) button(entry.first,entry.second,4);
    control(L"COMBOBOX",L"",UsageSource,4,CBS_DROPDOWNLIST | WS_VSCROLL);
    button(L"累计",UsageAll,4);
    auto mode=control(L"COMBOBOX",L"",700,5,CBS_DROPDOWNLIST);
    for(auto label:{L"仅本机",L"连接 Hub",L"本机托管 Hub"})SendMessageW(mode,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(label));
    SendMessageW(mode,CB_SETCURSEL,hubDraft.mode,0);
    control(L"EDIT",wide(hubDraft.url).c_str(),701,5,ES_AUTOHSCROLL);
    control(L"EDIT",std::to_wstring(hubDraft.port).c_str(),702,5,ES_NUMBER|ES_AUTOHSCROLL);
    control(L"EDIT",L"",703,5,ES_PASSWORD|ES_AUTOHSCROLL);
    control(L"EDIT",wide(hubDraft.deviceId).c_str(),704,5,ES_AUTOHSCROLL);
    auto deviceName=control(L"EDIT",wide(hubDraft.deviceName).c_str(),711,5,ES_AUTOHSCROLL);
    SendMessageW(deviceName,EM_SETLIMITTEXT,80,0);
    button(L"生成新密钥",705,5);button(L"应用同步设置",706,5);button(L"复制密钥",707,5);button(L"按月 / 按天",708,5);button(L"更早记录",709,5);button(L"更新记录",710,5);
    syncUsageSources(true);
    styleChanged();
}
void SettingsWindow::styleChanged() {
    EnableWindow(GetDlgItem(content, Letters), draft.style == "gauges");
    EnableWindow(GetDlgItem(content, Remaining), draft.style != "plain");
    EnableWindow(GetDlgItem(content, Demo), draft.pref().animate);
    previewStart = draft.pref().animate && motionEnabled() ? int64_t(GetTickCount64()) : -1;
    InvalidateRect(content, nullptr, FALSE);
    for (int id : {Letters, Remaining, Percent, Animate, ShowHour, ShowWeek})
        InvalidateRect(GetDlgItem(content, id), nullptr, TRUE);
}
Settings SettingsWindow::previewSettings() const {
    auto preview = draft;
    auto visible = draft.visibility(app->state.q);
    preview.showHour = visible.hour;
    preview.showWeek = visible.week;
    return preview;
}
void SettingsWindow::layout() {
    if (layingOut) return;
    layingOut = true;
    struct ResetLayout { bool &flag; ~ResetLayout() { flag = false; } } reset{layingOut};
    // Keep inactive pages hidden and stationary. Suppressing only the parent's
    // redraw does not stop native child controls from repainting during moves.
    for (HWND ctrl : controls) {
        int ownerPage = int(reinterpret_cast<INT_PTR>(GetPropW(ctrl, L"QuotaPage"))) - 2;
        bool active = (ownerPage == page) || (page == 4 && codexTab == 1 && ownerPage == 0);
        if (page == 4 && codexTab == 1 && ownerPage == 4) active = false;
        if (ownerPage >= 0 && !active && (GetWindowLongPtrW(ctrl, GWL_STYLE) & WS_VISIBLE)) {
            SendMessageW(ctrl, WM_CANCELMODE, 0, 0);
            SetWindowPos(ctrl, nullptr, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_HIDEWINDOW | SWP_NOREDRAW);
        }
    }
    RECT r;
    GetClientRect(window, &r);
    int w = r.right, h = r.bottom;
    SetWindowPos(viewport, nullptr, px(218), px(22 + CaptionHeight), std::max(1, w - px(246)), std::max(1, h - px(100 + CaptionHeight)),
                 SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOREDRAW | SWP_NOCOPYBITS);
    RECT c;
    GetClientRect(viewport, &c);
    contentWidth = int(c.right * 96. / dpi);
    contentHeight = int(c.bottom * 96. / dpi);
    if(page==4&&codexTab==0){if(usageSource.empty())usageView.prepare(usageReport);else prepareSharedUsage();usageView.groupPage=std::clamp(usageView.groupPage,0,std::max(0,(int(usageView.groups.size())-1)/5));}
    if(page==6&&antigravityTab==0){agyUsageView.prepare(agyUsageReport);agyUsageView.groupPage=std::clamp(agyUsageView.groupPage,0,std::max(0,(int(agyUsageView.groups.size())-1)/5));}
    int needed = pageHeight = page == 5 ? 1640
                              : page == 4 ? (codexTab == 1 ? 904 : usagePageHeight(usageView, usageReport) + (usageSource.empty() ? 0 : 30 + SharedHeatmapHeight))
                              : page == 1 ? 620
                              : page == 3 ? 748
                              : page == 6 ? (antigravityTab == 0 ? antigravityUsagePageHeight(agyUsageView, agyUsageReport) : 746)
                              : 672;
    scroll = std::clamp(scroll, 0, std::max(0, needed - contentHeight));
    contentWidth = int(std::max(1, int(c.right) - px(14)) * 96. / dpi);
    SetWindowPos(content, nullptr, 0, -px(scroll), std::max(1, int(c.right) - px(14)), std::max<int>(c.bottom, px(needed)),
                 SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOREDRAW | SWP_NOCOPYBITS);
    struct Placement { HWND window; int x, y, width, height; bool visible = true; };
    std::vector<Placement> placements;
    auto place = [&](int id, double x, double y, double ww, double hh) {
        HWND ctrl = GetDlgItem(content, id);
        int ownerPage = int(reinterpret_cast<INT_PTR>(GetPropW(ctrl, L"QuotaPage"))) - 2;
        bool matches = (ownerPage == page) || (page == 4 && codexTab == 1 && ownerPage == 0);
        if (page == 4 && codexTab == 1 && ownerPage == 4) matches = false;
        if (matches) {
            bool visible = id != UsageClear || usageView.selectedDay || !usageView.project.empty();
            if(id==UsagePrevious||id==UsageNext)visible=usageView.groups.size()>5;
            placements.push_back({ctrl,px(x),px(y),px(ww),px(hh),visible});
        }
    };
    int right = contentWidth - 224;
    // 原「外观」已合并至「Codex」页，左侧导航栏精简为 6 项
    ShowWindow(GetDlgItem(window, NavAppearance), SW_HIDE);
    const int navigationOrder[] = {4,1,5,2,3,6};
    for (int i = 0; i < 6; ++i)
        SetWindowPos(GetDlgItem(window, NavAppearance + navigationOrder[i]), nullptr, px(15), px(82 + CaptionHeight + i * 43), px(166), px(38),
                     SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOREDRAW | SWP_NOCOPYBITS);
    SetWindowPos(GetDlgItem(window, Save), nullptr, w - px(148), h - px(58), px(120), px(36),
                 SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOREDRAW | SWP_NOCOPYBITS);
    SetWindowPos(GetDlgItem(window, Cancel), nullptr, w - px(256), h - px(58), px(96), px(36),
                 SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOREDRAW | SWP_NOCOPYBITS);
    place(AppearanceMode, right + 52, 89, 158, 110);
    place(Style, right, 155, 210, 280);
    place(Scale, right - 24, 219, 180, 32);
    place(HourColor, contentWidth - 292, 278, 80, 32);
    place(WeekColor, contentWidth - 205, 278, 76, 32);
    place(ResetColors, contentWidth - 122, 278, 108, 32);
    place(BackgroundOpacity, right - 24, 345, 180, 32);
    place(IconOpacity, right - 24, 411, 180, 32);
    place(Letters, contentWidth - 60, 584, 44, 26);
    place(Remaining, contentWidth - 60, 650, 44, 26);
    place(Percent, contentWidth - 60, 716, 44, 26);
    place(Animate, contentWidth - 60, 782, 44, 26);
    place(Demo, 0, 848, 122, 34);
    place(Display, right - 20, 89, 230, 300);
    place(Startup, contentWidth - 60, 155, 44, 26);
    place(ShowHour, contentWidth - 60, 221, 44, 26);
    place(ShowWeek, contentWidth - 60, 287, 44, 26);
    place(ResetQuotas, contentWidth - 154, 353, 140, 34);
    place(AvoidIcons, contentWidth - 60, 419, 44, 26);
    place(Path, 0, 140, contentWidth - 112, 30);
    place(Browse, contentWidth - 100, 139, 86, 32);
    place(Interval, right + 60, 207, 150, 230);
    place(Refresh, contentWidth - 124, 273, 110, 34);
    place(Exit, contentWidth - 146, 339, 132, 34);
    place(Uninstall, contentWidth - 124, 405, 110, 34);
    place(OpenFolder, contentWidth - 146, 471, 132, 34);
    place(CheckUpdate, contentWidth - 146, 537, 132, 34);
    place(DeepSeekEnabled, contentWidth - 60, 89, 44, 26);
    place(DeepSeekAlwaysShow, contentWidth - 60, 155, 44, 26);
    place(DeepSeekBadge, contentWidth - 60, 221, 44, 26);
    place(DeepSeekFlash, contentWidth - 60, 669, 44, 26);
    place(DeepSeekToken, 0, 337, contentWidth - 176, 30);
    place(DeepSeekLogin, contentWidth - 166, 337, 152, 30);
    place(DeepSeekInterval, contentWidth - 164, 395, 150, 220);
    place(DeepSeekRefresh, contentWidth - 124, 461, 110, 34);
    place(DeepSeekClear, contentWidth - 124, 527, 110, 34);
    place(DeepSeekPlatform, contentWidth - 194, 275, 180, 28);
    place(DeepSeekHelp, contentWidth - 164, 307, 150, 26);
    place(AntigravityEnabled, contentWidth - 60, 89, 44, 26);
    place(AntigravityAlwaysShow, contentWidth - 60, 155, 44, 26);
    place(AntigravityStyle, right - 10, 221, 220, 240);
    place(AntigravityScale, right - 24, 285, 180, 32);
    place(AntigravityPath, 0, 490, contentWidth - 112, 30);
    place(AntigravityBrowse, contentWidth - 100, 489, 86, 32);
    place(AntigravityInterval, contentWidth - 164, 557, 150, 220);
    place(AntigravityRefresh, contentWidth - 124, 623, 110, 34);
    place(UsageExport,contentWidth-192,84,86,28);place(UsageImport,contentWidth-98,84,84,28);
    place(UsageSource,0,44,175,260);place(UsageAll,180,84,78,28);
    place(UsageSeven,0,84,82,28); place(UsageThirty,88,84,86,28);
    place(UsageQuota,contentWidth-192,44,88,30); place(UsageRefresh,contentWidth-96,44,82,30);
    place(UsageCost,contentWidth-(usageSource.empty()?306:160),276,65,28); place(UsageTokens,contentWidth-(usageSource.empty()?235:89),276,65,28);
    place(UsageDay,contentWidth-160,276,65,28); place(UsageHour,contentWidth-89,276,75,28);
    place(UsageRange24,0,284,78,28);place(UsageRange7,86,284,68,28);place(UsageRange30,162,284,76,28);
    const int groupRowY = usageSource.empty() ? 678 : (727 + SharedHeatmapHeight);
    place(UsageModels,0,groupRowY,64,28); place(UsageProjects,72,groupRowY,64,28);
    place(UsageSessions,144,groupRowY,64,28); place(UsageAccounts,216,groupRowY,64,28);
    place(UsageClear,contentWidth-110,groupRowY,96,28);
    place(700,0,116,contentWidth-14,34);place(701,0,198,contentWidth-14,32);
    place(702,0,280,160,32);place(703,0,362,contentWidth-158,32);place(705,contentWidth-146,362,132,32);
    int deviceColumn=(contentWidth-26)/2;
    place(704,0,444,deviceColumn,32);place(711,deviceColumn+12,444,deviceColumn,32);
    place(706,0,504,160,34);
    auto hubMode=int(SendDlgItemMessageW(content,700,CB_GETCURSEL,0,0));EnableWindow(GetDlgItem(content,701),hubMode==1);EnableWindow(GetDlgItem(content,702),hubMode==2);EnableWindow(GetDlgItem(content,703),hubMode!=0);EnableWindow(GetDlgItem(content,705),hubMode!=0);
    place(707,172,504,110,34);place(708,0,1128,116,30);place(709,128,1128,104,30);place(710,244,1128,104,30);
    const int paginationY = usageSource.empty()
        ? (usageRowsEnd(usageView) + 6)
        : (802 + SharedHeatmapHeight + (sharedRows.empty() ? 88 : int(std::min<size_t>(5, sharedRows.size() - std::min(sharedRows.size(), size_t(usageView.groupPage) * 5))) * 57) + 6);
    place(UsagePrevious,contentWidth-202,paginationY,88,29);place(UsageNext,contentWidth-104,paginationY,88,29);
    EnableWindow(GetDlgItem(content,UsagePrevious),usageView.groupPage>0);
    EnableWindow(GetDlgItem(content,UsageNext),size_t((usageView.groupPage+1)*5)<(usageSource.empty()?usageView.groups.size():sharedRows.size()));
    for(auto &p:placements){int id=GetDlgCtrlID(p.window);if(id==UsageAll||(id>=UsageRange24&&id<=UsageRange30))p.visible=p.visible&&!usageSource.empty();if(!usageSource.empty()&&(id==UsageExport||id==UsageImport||id==UsageDay||id==UsageHour||id==UsageCost||id==UsageTokens))p.visible=false;if(id>=AntigravityEnabled&&id<=AntigravityRefresh)p.visible=p.visible&&(antigravityTab==1);}
    UINT flags = SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOREDRAW | SWP_NOCOPYBITS | SWP_SHOWWINDOW;
    HDWP batch = BeginDeferWindowPos(int(placements.size()));
    for (auto &p : placements)
        if (batch) batch = DeferWindowPos(batch, p.window, nullptr, p.x, p.y, p.width, p.height, (flags & ~SWP_SHOWWINDOW) | (p.visible ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
    bool applied = batch && EndDeferWindowPos(batch);
    if (!applied)
        for (auto &p : placements) SetWindowPos(p.window, nullptr, p.x, p.y, p.width, p.height, (flags & ~SWP_SHOWWINDOW) | (p.visible ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
    RedrawWindow(window, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN | RDW_UPDATENOW);
}
void SettingsWindow::applyAppearance() {
    if (background) DeleteObject(background);
    background = CreateSolidBrush(glassPalette(draft.darkAppearance).inputBrush());
    backdrop = configureBackdrop(window, draft.darkAppearance);
    RedrawWindow(window, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_FRAME | RDW_UPDATENOW);
}

void SettingsWindow::paintGlass(Graphics &g, HWND target, int width, int height) const {
    if (!simulatedGlass) {
        paintBackdrop(g, glassPalette(draft.darkAppearance), backdrop);
        return;
    }
    RECT client{};
    GetClientRect(window, &client);
    POINT origin{};
    MapWindowPoints(target, window, &origin, 1);
    paintFrost(g, RectF(0, 0, float(width), float(height)), 0, glassPalette(draft.darkAppearance),
               settingsFrost.get(), RectF(-float(origin.x), -float(origin.y), float(client.right), float(client.bottom)));
}

RECT SettingsWindow::scrollThumb() const {
    RECT track{};
    GetClientRect(viewport, &track);
    int maxScroll = pageHeight - contentHeight;
    int usable = track.bottom - px(12);
    if (maxScroll <= 0 || usable < px(36)) return {};
    int length = std::clamp(MulDiv(usable, contentHeight, pageHeight), px(28), usable - 1);
    int top = px(6) + MulDiv(usable - length, scroll, maxScroll);
    return {track.right - px(9), top, track.right - px(4), top + length};
}

void SettingsWindow::scrollTo(int value) {
    value = std::clamp(value, 0, std::max(0, pageHeight - contentHeight));
    if (value == scroll) return;
    scroll = value;
    // One coherent canvas moves inside a stationary composited viewport.
    // Native controls keep their own coordinates and full unclipped buffers.
    SetWindowPos(content, nullptr, 0, -px(scroll), 0, 0,
                 SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOREDRAW | SWP_NOCOPYBITS);
    RedrawWindow(viewport, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN | RDW_UPDATENOW);
}
void SettingsWindow::selectPage(int index) {
    if (index < 0 || index > 6) return;
    if (index == 0) {
        page = 4;
        codexTab = 1;
    } else {
        page = index;
    }
    scroll = 0;
    wheelRemainder = 0;
    closePalette();
    for (HWND combo : {styles, display, interval, deepSeekInterval, antigravityStyle, antigravityInterval, GetDlgItem(content, AppearanceMode), GetDlgItem(content, UsageSource)}) SendMessageW(combo, CB_SHOWDROPDOWN, FALSE, 0);
    layout();
    if (page == 4 && codexTab == 0 && !usageReport.updated) startUsageScan();
    if (page == 6 && antigravityTab == 0 && !agyUsageReport.updated) startAntigravityUsageScan();
}
void SettingsWindow::reveal(HMONITOR requested) {
    if (IsIconic(window))
        ShowWindow(window, SW_RESTORE);
    auto all = monitors();
    for (auto &m : all)
        if (m.handle == requested) {
            monitor = m;
            break;
        }
    int newDpi = monitor.dpi;
    if (newDpi != dpi) {
        dpi = newDpi;
        if (font)
            DeleteObject(font);
        font =
            CreateFontW(-px(15), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                        CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei UI");
        for (HWND w : controls)
            SendMessageW(w, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    }
    int width = std::min(px(1040), int(monitor.work.right - monitor.work.left) - px(24));
    int height = std::min(px(768), int(monitor.work.bottom - monitor.work.top) - px(24));
    int x = monitor.work.left + (monitor.work.right - monitor.work.left - width) / 2,
        y = monitor.work.top + (monitor.work.bottom - monitor.work.top - height) / 2;
    if (simulatedGlass && !settingsFrost) settingsFrost = previewFrost(width, height);
    // Explicit visibility avoids inheriting SW_HIDE from a background listener's
    // STARTUPINFO on the first ShowWindow call.
    SetWindowPos(window, HWND_TOP, x, y, width, height, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    layout();
    applyAppearance();
    SetForegroundWindow(window);
}
void SettingsWindow::draw(HDC dc, bool inner) {
    RECT rect;
    GetClientRect(inner ? content : window, &rect);
    if (rect.right <= 0 || rect.bottom <= 0)
        return;
    Surface image(rect.right, rect.bottom);
    {
        Graphics g(image.bitmap.get());
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        const auto &colors = glassPalette(draft.darkAppearance);
        auto ink = colors.ink, muted = colors.secondary;
        paintGlass(g, inner ? content : window, image.width, image.height);
        float d = dpi / 96.f;
        g.ScaleTransform(d, d);
        if (!inner) {
            auto saved = g.Save();
            g.SetSmoothingMode(SmoothingModeNone);
            g.SetPixelOffsetMode(PixelOffsetModeHalf);
            SolidBrush b(draft.darkAppearance ? Color(120, 18, 19, 23) : Color(125, 255, 255, 255));
            g.FillRectangle(&b, RectF(0, 0, 196, float(rect.bottom / d)));
            g.Restore(saved);
            drawHeading(g, L"设置", RectF(26, 22 + CaptionHeight, 150, 44), 29, ink);
            if (((page == 4 && codexTab == 0) || (page == 6 && antigravityTab == 0)) && simulatedGlass) drawUiText(g, L"模拟数据", RectF(218,8,160,22),11,muted);
            drawUiText(g, L"Codex Quota Bar\n" + std::wstring(Version), RectF(24, rect.bottom / d - 80, 155, 58), 14, muted);
            Pen line(colors.border, 0);
            g.DrawLine(&line, 196.f, 0.f, 196.f, float(rect.bottom / d));
            g.DrawLine(&line, 218.f, rect.bottom / d - 78, rect.right / d - 28, rect.bottom / d - 78);
        } else {
            if (page == 5) { drawHub(g,colors); } else if (page == 4 && codexTab == 0) { drawUsage(g, colors); } else if (page == 6) { drawAntigravityPage(g, colors); } else {
            auto row = [&](float y, const wchar_t *title, const wchar_t *description, float reserve = 240) {
                drawUiText(g, title, RectF(0, y, float(contentWidth) - reserve, 25), 16, ink);
                drawUiText(g, description, RectF(0, y + 25, float(contentWidth) - reserve, 25), 14, muted);
                Pen p(colors.border, 0);
                g.DrawLine(&p, 0.f, y + 59, float(contentWidth) - 14, y + 59);
            };
            if (page == 4 && codexTab == 1) {
                drawCodexHeaderTabs(g, colors);
                drawUiText(g, L"调整 Codex 任务栏组件的样式、配色与界面主题。", RectF(0, 43, float(contentWidth), 26), 14, muted);
                row(82, L"界面主题", L"切换浅色与深色模式，实时应用至设置与浮窗。");
                row(148, L"任务栏样式", L"选择额度的呈现方式。");
                row(214, L"显示大小", L"整体缩放，过大时适配任务栏高度。");
                drawUiText(g, std::to_wstring(int(std::round(draft.scale * 100))) + L"%",
                         RectF(contentWidth - 70.f, 217, 56, 32), 13, muted, false, true);
                row(280, L"图标颜色", L"分别选择两种额度的颜色。", 310);
                row(340, L"底色不透明度", L"适用于各任务栏组件，0% 为透明。");
                drawUiText(g, std::to_wstring(draft.backgroundOpacity) + L"%",
                           RectF(contentWidth - 70.f, 343, 56, 32), 13, muted, false, true);
                row(406, L"Codex 图标不透明度", L"调节额度图形和数字，最低 10%。");
                drawUiText(g, std::to_wstring(draft.iconOpacity) + L"%",
                           RectF(contentWidth - 70.f, 409, 56, 32), 13, muted, false, true);
                glassControl(g, RectF(.5f, 484, contentWidth - 15.f, 62), 1, colors);
                Quotas q;
                q.hour = WindowQuota{68, 0};
                q.week = WindowQuota{27, 0};
                auto preview = previewSettings();
                auto visible = preview.visibility(q);
                auto layout = widgetLayout(preview, visible, 96, 54);
                double t =
                    previewStart < 0 ? 1 : std::clamp((GetTickCount64() - previewStart) / 1200., 0., 1.);
                double progress = 1 - std::pow(1 - t, 3);
                if (!visible.count())
                    drawUiText(g, L"已隐藏所有额度", RectF(0, 496, contentWidth - 14.f, 36),
                               14, muted, false, true);
                else {
                    RectF bounds((contentWidth - 14 - layout.width) / 2.f, 484 + (62 - layout.height) / 2.f,
                                 float(layout.width), float(layout.height));
                    drawWidgetBackground(g, bounds, preview, !draft.darkAppearance, false);
                    drawWidget(g, bounds, q, preview, false, !draft.darkAppearance, progress, progress);
                }
                drawUiText(g, L"预览使用模拟数据", RectF(0, 548, float(contentWidth), 24), 12, muted);
                row(578, L"仪表中间显示 H 和 W", L"H 表示 5 小时额度，W 表示周额度。", 110);
                row(644, L"在图标上展示余量", L"关闭后保持完整纯色图形；按样式分别保存。", 110);
                row(710, L"显示百分号", L"关闭后只显示数字；按样式分别保存。", 110);
                row(776, L"启动与额度重置动画", L"图形渐满；纯数字从 0 递增至真实值。", 110);
            } else {
            const wchar_t *headings[] = {L"外观", L"常规", L"高级", L"DeepSeek 相关设置", L"", L"", L"Antigravity"};
            const wchar_t *subtitles[] = {L"调整任务栏组件的显示方式。",
                                          L"管理显示屏幕，以及应用的启动与退出。",
                                          L"配置额度读取来源，或手动刷新额度。",
                                          L"可随 Harness 启停，也可独立显示余额。",
                                          L"",
                                          L"",
                                          L"通过本机 agy CLI 读取 Gemini 与 Claude/GPT 剩余额度。"};
            drawHeading(g, headings[page], RectF(0, 0, float(contentWidth), 40), 27, ink);
            drawUiText(g, subtitles[page], RectF(0, 43, float(contentWidth), 26), 14, muted);
            if (page == 1) {
                row(82, L"显示屏幕", L"选择任务栏组件出现的位置。");
                row(148, L"随 Windows 登录启动", L"启动轻量监听器，自动跟随应用。", 110);
                row(214, L"显示 5 小时额度", L"默认 Plus 显示，Pro 系列隐藏。", 110);
                row(280, L"显示周额度", L"默认显示；可与 5 小时额度独立选择。", 110);
                row(346, L"按套餐自动选择", L"恢复 Plus 两项、Pro 系列仅周额度。", 170);
                row(412, L"图标自动避让", L"避开任务栏按钮与其他组件；空间不足时暂时隐藏。", 110);
                row(478, L"跟随应用运行", L"各组件随对应应用启动显示、退出关闭。", 80);
                drawUiText(g, L"自动", RectF(contentWidth - 80.f, 478, 65, 30), 13, muted, false, true);
                drawUiText(g, L"两项关闭时隐藏组件，可从开始菜单打开设置。",
                         RectF(0, 557, float(contentWidth), 32), 14, muted);
            } else if (page == 2) {
                drawUiText(g, L"Codex CLI 路径", RectF(0, 82, float(contentWidth), 26), 16, ink);
                drawUiText(g, L"留空时自动查找已安装的 Codex。", RectF(0, 108, float(contentWidth), 26), 14,
                         muted);
                row(200, L"自动刷新间隔", L"保存后立即生效。");
                row(266, L"额度读取", L"读取失败时自动退避重试。");
                row(332, L"退出", L"停止显示与后台监听。");
                row(398, L"卸载", L"删除本工具及设置，保留目录中的其他文件。");
                row(464, L"程序所在文件夹", L"在文件资源管理器中打开。");
                auto version = L"当前版本 " + std::wstring(Version) + L" · 查询 GitHub 正式发布。";
                row(530, L"软件更新", version.c_str());
                drawUiText(g, L"通过本机 Codex 读取，不保存登录信息。", RectF(0, 615, float(contentWidth), 32),
                         14, muted);
            } else if (page == 3) {
                row(82, L"自动跟随 DeepSeekHarness", L"Harness 运行时自动显示并刷新。", 110);
                row(148, L"未启动时也显示余额", L"默认关闭；开启后独立显示并刷新余额和账单。", 110);
                row(214, L"显示 DSH 图标", L"关闭后仅显示余额和当日消费，组件自动缩短。", 110);
                row(662, L"更新时闪烁提示", L"数字变化时组件短暂闪烁一次，便于注意。", 110);
                drawUiText(g, L"平台登录凭证 userToken", RectF(0, 280, contentWidth - 210.f, 26), 16, ink);
                drawUiText(g, tokenStatus.empty() ? L"同一平台账户的余额、费用和 Token 明细。" : tokenStatus.c_str(),
                           RectF(0, 306, contentWidth - 175.f, 26), 14, muted);
                row(388, L"自动刷新间隔", L"失败时保留旧数据并退避重试。", 190);
                row(454, L"读取最新数据", L"先保存凭证；组件显示期间可刷新。", 150);
                row(520, L"本机登录态", clearDeepSeekCredentials ? L"保存后将清除原凭证，可填写新凭证替换。" : L"留空保留原凭证，清除在保存后生效。", 150);
                drawUiText(g, L"北京时间 UTC+8 · 平台账单可能延迟更新。", RectF(0, 596, float(contentWidth), 26), 13, muted);
                drawUiText(g, L"平台登录态保存在本机 Windows 凭据管理器。", RectF(0, 629, float(contentWidth), 26), 12, muted);
            }
            }
            }
        }
    }
    BitBlt(dc, 0, 0, rect.right, rect.bottom, image.dc, 0, 0, SRCCOPY);
}
void SettingsWindow::drawButton(const DRAWITEMSTRUCT &item) {
    int id = int(item.CtlID);
    const auto &colors = glassPalette(draft.darkAppearance);
    Surface image(item.rcItem.right - item.rcItem.left, item.rcItem.bottom - item.rcItem.top);
    {
        Graphics g(image.bitmap.get());
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        bool disabled = (item.itemState & ODS_DISABLED) != 0;
        bool pressed = (item.itemState & ODS_SELECTED) != 0;
        bool hot = (item.itemState & ODS_HOTLIGHT) != 0 || GetPropW(item.hwndItem, L"VibrancyHover");
        bool nav = id >= NavAppearance && id <= NavAntigravity;
        paintGlass(g, item.hwndItem, image.width, image.height);
        if (nav) {
            auto saved = g.Save();
            g.SetSmoothingMode(SmoothingModeNone);
            g.SetPixelOffsetMode(PixelOffsetModeHalf);
            SolidBrush sidebar(draft.darkAppearance ? Color(120, 18, 19, 23) : Color(125, 255, 255, 255));
            g.FillRectangle(&sidebar, 0, 0, image.width, image.height);
            g.Restore(saved);
        }
        float d = dpi / 96.f;
        RectF area(1, 1, image.width - 2.f, image.height - 2.f);
        if (isToggle(id)) {
            auto visible = draft.visibility(app->state.q);
            bool enabled = id == Letters     ? draft.letters
                           : id == Remaining ? draft.pref().remaining
                           : id == Percent   ? draft.pref().percent
                           : id == Animate   ? draft.pref().animate
                           : id == ShowHour  ? visible.hour
                           : id == ShowWeek  ? visible.week
                           : id == DeepSeekEnabled ? draft.deepSeekEnabled
                           : id == DeepSeekAlwaysShow ? draft.deepSeekAlwaysShow
                           : id == DeepSeekBadge ? draft.deepSeekShowBadge
                           : id == DeepSeekFlash ? draft.deepSeekFlash
                           : id == AntigravityEnabled ? draft.antigravityEnabled
                           : id == AntigravityAlwaysShow ? draft.antigravityAlwaysShow
                           : id == AvoidIcons ? draft.avoidIcons
                                             : startup;
            drawPanel(g, area, area.Height / 2, enabled && !disabled ? colors.focus : colors.thumb, colors.border);
            float size = area.Height - 8 * d;
            float left = enabled ? area.GetRight() - size - 4 * d : area.X + 4 * d;
            fillRound(g, RectF(left, area.Y + 4 * d, size, size), size / 2, Color(255, 255, 255, 255));
        } else {
            bool usageSelected = id == UsageAll ? (!usageSource.empty()&&sharedPeriod==2) : id == UsageSeven ? (usageSource.empty()?usageView.days==7:sharedPeriod==0) : id == UsageThirty ? (usageSource.empty()?usageView.days==30:sharedPeriod==1) :
                                 id == UsageCost ? !usageView.tokens : id == UsageTokens ? usageView.tokens :
                                 id == UsageDay ? !usageView.hourly : id == UsageHour ? usageView.hourly :
                                 id == UsageRange24 ? !sharedChartDay&&sharedRange==1 :
                                 id == UsageRange7 ? !sharedChartDay&&sharedRange==7 :
                                 id == UsageRange30 ? !sharedChartDay&&sharedRange==30 :
                                 id >= UsageModels && id <= UsageAccounts ? usageView.group == id - UsageModels : false;
            if (!nav) glassControl(g, area, d, colors, hot, pressed, id == Save || usageSelected, disabled);
            if (nav && (pressed || id - NavAppearance == page))
                fillRound(g, area, 8 * d, colors.active);
            else if (nav && hot && !disabled)
                fillRound(g, area, 8 * d, colors.hover);
            RectF textArea = area;
            if (nav) {
                textArea.X += 12 * d;
                textArea.Width -= 18 * d;
            } else if (id == HourColor || id == WeekColor) {
                auto color = parseColor(id == HourColor ? draft.hourColor : draft.weekColor, colors.ink);
                fillRound(g, RectF(9 * d, (image.height - 10 * d) / 2.f, 10 * d, 10 * d), 2 * d, color);
                textArea.X += 13 * d;
                textArea.Width -= 13 * d;
            }
            drawUiText(g, controlText(item.hwndItem), textArea, 15 * d,
                       disabled ? colors.muted : colors.ink, id == Save, !nav);
        }
        if ((item.itemState & ODS_FOCUS) && !(item.itemState & ODS_NOFOCUSRECT)) {
            GraphicsPath p;
            roundPath(p, RectF(2, 2, image.width - 4.f, image.height - 4.f), 6 * d);
            Pen focus(colors.focus, 1);
            g.DrawPath(&focus, &p);
        }
    }
    BitBlt(item.hDC, item.rcItem.left, item.rcItem.top, image.width, image.height, image.dc, 0, 0, SRCCOPY);
}
void SettingsWindow::command(int id, int notice) {
    if (loading)
        return;
    if (id != Style && id != AppearanceMode && id != 700 && id != UsageSource && id != AntigravityStyle && notice != BN_CLICKED)
        return;
    if (id >= NavAppearance && id <= NavAntigravity) {
        selectPage(id - NavAppearance);
        return;
    }
    if (id >= UsageSeven && id <= UsageRange30) { if(id!=UsageSource||notice==CBN_SELCHANGE)usageCommand(id); return; }
    if(id==700&&notice==CBN_SELCHANGE){layout();InvalidateRect(content,nullptr,FALSE);return;}
    if(id==705){SetDlgItemTextW(content,703,wide(newHubSecret()).c_str());return;}
    if(id==707){auto value=controlText(GetDlgItem(content,703));if(value.empty()&&!app->testing&&!app->preview)value=wide(hubSecret());if(!value.empty()&&OpenClipboard(window)){EmptyClipboard();auto memory=GlobalAlloc(GMEM_MOVEABLE,(value.size()+1)*sizeof(wchar_t));if(memory){auto data=GlobalLock(memory);if(data){memcpy(data,value.c_str(),(value.size()+1)*sizeof(wchar_t));GlobalUnlock(memory);if(!SetClipboardData(CF_UNICODETEXT,memory))GlobalFree(memory);}else GlobalFree(memory);}CloseClipboard();}return;}
    if(id==706){applyHub();return;}
    if(id>=708&&id<=710){auto pageNumber=reinterpret_cast<INT_PTR>(GetPropW(window,L"HubHistoryPage"));if(id==708){SetPropW(window,L"HubHistoryMonthly",GetPropW(window,L"HubHistoryMonthly")?nullptr:reinterpret_cast<HANDLE>(1));pageNumber=0;}else if(id==709)++pageNumber;else pageNumber=std::max<INT_PTR>(0,pageNumber-1);SetPropW(window,L"HubHistoryPage",reinterpret_cast<HANDLE>(pageNumber));InvalidateRect(content,nullptr,FALSE);return;}
    switch (id) {
    case DeepSeekEnabled:
        draft.deepSeekEnabled = !draft.deepSeekEnabled;
        break;
    case DeepSeekAlwaysShow:
        draft.deepSeekAlwaysShow = !draft.deepSeekAlwaysShow;
        break;
    case DeepSeekBadge:
        draft.deepSeekShowBadge = !draft.deepSeekShowBadge;
        break;
    case DeepSeekFlash:
        draft.deepSeekFlash = !draft.deepSeekFlash;
        break;
    case DeepSeekRefresh:
        app->refreshDeepSeek(true);
        break;
    case DeepSeekToken:
        if (notice == EN_CHANGE) tokenStatus.clear();
        break;
    case DeepSeekClear:
        tokenStop = true;
        tokenStatus.clear();
        clearDeepSeekCredentials = true;
        SetWindowTextW(deepSeekToken, L"");
        SendMessageW(deepSeekToken, EM_SETCUEBANNER, 0, reinterpret_cast<LPARAM>(L"保存后清除；或输入新平台凭证"));
        break;
    case DeepSeekPlatform:
        ShellExecuteW(window, L"open", L"https://platform.deepseek.com/usage", nullptr, nullptr, SW_SHOWNORMAL);
        break;
    case DeepSeekHelp:
        openHelp();
        break;
    case DeepSeekLogin:
        startPlatformToken();
        break;
    case AntigravityEnabled:
        draft.antigravityEnabled = !draft.antigravityEnabled;
        break;
    case AntigravityAlwaysShow:
        draft.antigravityAlwaysShow = !draft.antigravityAlwaysShow;
        break;
    case AntigravityStyle:
        if (notice == CBN_SELCHANGE) {
            int n = int(SendMessageW(antigravityStyle, CB_GETCURSEL, 0, 0));
            if (n >= 0 && n < int(AntigravityStyleIds.size())) {
                draft.antigravityStyle = AntigravityStyleIds[n];
                InvalidateRect(content, nullptr, FALSE);
            }
        }
        return;
    case AntigravityBrowse: {
        wchar_t file[32768]{};
        OPENFILENAMEW ofn{};
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = window;
        ofn.lpstrFile = file;
        ofn.nMaxFile = 32768;
        ofn.lpstrFilter = L"Antigravity CLI (agy.exe)\0agy.exe;*.exe\0所有文件 (*.*)\0*.*\0";
        ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
        if (GetOpenFileNameW(&ofn)) {
            SetWindowTextW(antigravityPath, file);
            draft.antigravityPath = file;
            InvalidateRect(content, nullptr, FALSE);
        }
        return;
    }
    case AntigravityRefresh:
        app->refreshAntigravity();
        break;
    case Cancel:
        SendMessageW(window, WM_CLOSE, 0, 0);
        break;
    case Save:
        if (save())
            SendMessageW(window, WM_CLOSE, 0, 0);
        break;
    case AppearanceMode:
        if (notice == CBN_SELCHANGE) {
            draft.darkAppearance = SendDlgItemMessageW(content, AppearanceMode, CB_GETCURSEL, 0, 0) == 1;
            applyAppearance();
        }
        return;
    case Style:
        if (notice == CBN_SELCHANGE) {
            int n = int(SendMessageW(styles, CB_GETCURSEL, 0, 0));
            if (n >= 0 && n < 7) {
                draft.style = StyleIds[n];
                styleChanged();
            }
        }
        break;
    case Letters:
        draft.letters = !draft.letters;
        break;
    case Remaining:
        draft.preferences[draft.styleIndex()].remaining = !draft.pref().remaining;
        styleChanged();
        break;
    case Percent:
        draft.preferences[draft.styleIndex()].percent = !draft.pref().percent;
        break;
    case Animate:
        draft.preferences[draft.styleIndex()].animate = !draft.pref().animate;
        styleChanged();
        break;
    case Startup:
        startup = !startup;
        break;
    case AvoidIcons:
        draft.avoidIcons = !draft.avoidIcons;
        break;
    case ShowHour:
        draft.showHour = !draft.visibility(app->state.q).hour;
        styleChanged();
        break;
    case ShowWeek:
        draft.showWeek = !draft.visibility(app->state.q).week;
        styleChanged();
        break;
    case ResetQuotas:
        draft.showHour.reset();
        draft.showWeek.reset();
        styleChanged();
        InvalidateRect(GetDlgItem(content, ShowHour), nullptr, TRUE);
        InvalidateRect(GetDlgItem(content, ShowWeek), nullptr, TRUE);
        break;
    case Demo:
        if (motionEnabled())
            previewStart = GetTickCount64();
        break;
    case HourColor:
        openPalette(true);
        break;
    case WeekColor:
        openPalette(false);
        break;
    case ResetColors:
        draft.hourColor = "#219E86";
        draft.weekColor = "#648DE6";
        InvalidateRect(GetDlgItem(content, HourColor), nullptr, TRUE);
        InvalidateRect(GetDlgItem(content, WeekColor), nullptr, TRUE);
        break;
    case Browse: {
        wchar_t file[32768]{};
        OPENFILENAMEW ofn{};
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = window;
        ofn.lpstrFile = file;
        ofn.nMaxFile = 32768;
        ofn.lpstrFilter = L"Codex CLI (codex.exe)\0codex.exe\0程序 (*.exe)\0*.exe\0\0";
        ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
        if (GetOpenFileNameW(&ofn))
            SetWindowTextW(path, file);
        break;
    }
    case Refresh:
        app->refresh();
        break;
    case Exit:
        app->stop();
        break;
    case CheckUpdate:
        beginUpdateCheck();
        break;
    case OpenFolder:
        if (reinterpret_cast<INT_PTR>(ShellExecuteW(window, L"open", executable().parent_path().c_str(),
                                                   nullptr, nullptr, SW_SHOWNORMAL)) <= 32)
            MessageBoxW(window, L"无法打开程序所在文件夹。", L"Codex Quota Bar", MB_OK | MB_ICONERROR);
        break;
    case Uninstall:
        if (MessageBoxW(
                window,
                L"卸载本工具并删除设置、启动项和快捷方式？\n不会删除 ChatGPT、Codex 或它们的登录数据。",
                L"卸载 Codex Quota Bar", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) == IDYES) {
            if (launchUninstaller(window))
                app->stop();
            else
                MessageBoxW(window, L"无法启动卸载程序，请检查目录权限或系统 PowerShell 是否可用。",
                            L"Codex Quota Bar", MB_OK | MB_ICONERROR);
        }
        break;
    }
    if (auto w = GetDlgItem(content, id))
        InvalidateRect(w, nullptr, TRUE);
    InvalidateRect(content, nullptr, FALSE);
}
void SettingsWindow::beginUpdateCheck() {
    if (updateCheck.valid() || updateDownload.valid()) {
        updateCancel = true;
        refreshUpdateButton();
        return;
    }
    updateCancel = false;
    try {
        updateCheck = std::async(std::launch::async, [this] { return checkForUpdate(updateCancel); });
        refreshUpdateButton();
    } catch (const std::exception &) {
        openHelp(L"检查更新失败", L"无法开始检查，请稍后重试。");
    }
}
void SettingsWindow::refreshUpdateButton() {
    auto button = GetDlgItem(content, CheckUpdate);
    bool cancelling = (updateDownloading || updateCheck.valid()) && updateCancel;
    std::wstring text = L"检查更新";
    if (cancelling) text = L"正在取消…";
    else if (updateDownloading)
        text = GetPropW(button, L"VibrancyHover") ? L"取消" :
               std::to_wstring(std::clamp(updateProgress.load(), 0, 100)) + L"%";
    else if (updateCheck.valid()) text = L"取消检查";
    if (controlText(button) != text) SetWindowTextW(button, text.c_str());
    if (bool(IsWindowEnabled(button)) != !cancelling) EnableWindow(button, !cancelling);
}
void SettingsWindow::pollUpdate() {
    using namespace std::chrono_literals;
    if (updateCheck.valid() && updateCheck.wait_for(0ms) == std::future_status::ready) {
        try {
            auto release = updateCheck.get();
            refreshUpdateButton();
            if (updateCancel || !IsWindowVisible(window)) return;
            if (!release) {
                openHelp(L"暂无更新", L"当前版本 " + std::wstring(Version) + L"。暂无可安装的较新正式版。");
                return;
            }
            if (!nativeInstalled(executable().parent_path())) {
                auto message = L"GitHub 已发布 " + wide(release->tag) + L"。当前为便携版。打开发布页下载新的便携包？";
                if (MessageBoxW(window, message.c_str(), L"发现新版本", MB_YESNO | MB_ICONINFORMATION | MB_DEFBUTTON2) == IDYES)
                    ShellExecuteW(window, L"open",
                                  (L"https://github.com/SaturdayF/codex-quota-bar/releases/tag/" + wide(release->tag)).c_str(),
                                  nullptr, nullptr, SW_SHOWNORMAL);
                return;
            }
            auto message = L"发现 " + wide(release->tag) + L"。下载并覆盖安装到当前目录？\n\n" +
                           executable().parent_path().wstring() +
                           L"\n\n安装时程序会退出并重新启动。请先保存设置页面中的更改。";
            if (MessageBoxW(window, message.c_str(), L"确认安装更新", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES)
                return;
            updateOffer = *release;
            updateProgress = 0;
            updateDownloading = true;
            updateDownload = std::async(std::launch::async, [this, offer = *release] {
                return downloadUpdate(offer, updateCancel, &updateProgress);
            });
            refreshUpdateButton();
        } catch (const std::exception &) {
            updateDownloading = false;
            refreshUpdateButton();
            if (!updateCancel && IsWindowVisible(window))
                openHelp(L"检查更新失败", L"无法读取 GitHub 正式发布或找到可验证的安装包。请稍后重试。");
        }
    }
    if (updateDownload.valid() && updateDownload.wait_for(0ms) == std::future_status::ready) {
        updateDownloading = false;
        fs::path stage;
        try {
            stage = updateDownload.get();
            refreshUpdateButton();
            if (updateCancel || !IsWindowVisible(window)) {
                discardUpdate(stage);
                return;
            }
            launchUpdate(stage, *updateOffer);
            app->stop();
        } catch (const std::exception &) {
            if (!stage.empty()) discardUpdate(stage);
            if (!updateCancel && IsWindowVisible(window))
                openHelp(L"无法安装更新", L"下载、校验或启动安装程序失败。请检查网络和目录权限后重试。");
        }
    }
    refreshUpdateButton();
}
bool SettingsWindow::save() {
    auto newToken = normalizeDeepSeekCredential(utf8(controlText(deepSeekToken)));
    if (!validDeepSeekCredential(newToken)) {
        MessageBoxW(window, L"请填写平台 userToken 或其本地存储值，不接受 API Key 或含无效字符的登录凭证。", L"无法保存 DeepSeek 凭证", MB_OK | MB_ICONERROR);
        return false;
    }
    int deepInterval = int(SendMessageW(deepSeekInterval, CB_GETCURSEL, 0, 0));
    draft.deepSeekInterval = deepInterval == 1 ? 120 : deepInterval == 2 ? 300 : 60;
    int agyStyle = int(SendMessageW(antigravityStyle, CB_GETCURSEL, 0, 0));
    if (agyStyle >= 0 && agyStyle < int(AntigravityStyleIds.size()))
        draft.antigravityStyle = AntigravityStyleIds[agyStyle];
    int agyInt = int(SendMessageW(antigravityInterval, CB_GETCURSEL, 0, 0));
    if (agyInt >= 0 && agyInt < 4)
        draft.antigravityInterval = AntigravityIntervals[agyInt];
    draft.antigravityPath = controlText(antigravityPath);
    while (!draft.antigravityPath.empty() && iswspace(draft.antigravityPath.back()))
        draft.antigravityPath.pop_back();
    while (!draft.antigravityPath.empty() && iswspace(draft.antigravityPath.front()))
        draft.antigravityPath.erase(0, 1);
    draft.codexPath = controlText(path);
    while (!draft.codexPath.empty() && iswspace(draft.codexPath.back()))
        draft.codexPath.pop_back();
    while (!draft.codexPath.empty() && iswspace(draft.codexPath.front()))
        draft.codexPath.erase(0, 1);
    if (!draft.codexPath.empty()) {
        try {
            findCodex(draft.codexPath);
        } catch (...) {
            MessageBoxW(window, L"请选择有效的 Codex CLI exe，或留空自动查找。", L"无法保存",
                        MB_OK | MB_ICONERROR);
            return false;
        }
    }
    int n = int(SendMessageW(interval, CB_GETCURSEL, 0, 0));
    if (n >= 0 && n < 5)
        draft.interval = Intervals[n];
    n = int(SendMessageW(display, CB_GETCURSEL, 0, 0));
    draft.displays.clear();
    if (n < 2)
        draft.displayMode = n == 1 ? "primary" : "all";
    else {
        auto all = monitors();
        if (n - 2 < int(all.size())) {
            draft.displayMode = "selected";
            draft.displays.push_back(utf8(all[n - 2].name));
        }
    }
    auto oldToken = deepSeekCredential();
    bool credentialsTouched = false;
    try {
        if (!setStartup(startup))
            throw std::runtime_error("Cannot save startup");
        if (clearDeepSeekCredentials || !newToken.empty()) {
            saveDeepSeekCredential(newToken); credentialsTouched = true;
        }
        draft.save();
        app->saved(draft);
        return true;
    } catch (...) {
        if (credentialsTouched) {
            try { saveDeepSeekCredential(oldToken); } catch (...) {}
        }
        MessageBoxW(window, L"无法保存设置或启动项，请检查当前用户权限。", L"Codex Quota Bar",
                    MB_OK | MB_ICONERROR);
        return false;
    }
}
void SettingsWindow::capture(const fs::path &file) {
    RECT r;
    GetClientRect(window, &r);
    Surface image(r.right, r.bottom);
    draw(image.dc, false);
    struct Capture {
        HWND root;
        HDC dc;
    } capture{window, image.dc};
    EnumChildWindows(
        window,
        [](HWND child, LPARAM data) -> BOOL {
            auto &c = *reinterpret_cast<Capture *>(data);
            if (!IsWindowVisible(child))
                return TRUE;
            RECT bounds;
            GetClientRect(child, &bounds);
            POINT point{};
            MapWindowPoints(child, c.root, &point, 1);
            int saved = SaveDC(c.dc);
            HWND ancestor = GetParent(child);
            while (ancestor && ancestor != c.root) {
                RECT clip;
                GetClientRect(ancestor, &clip);
                MapWindowPoints(ancestor, c.root, reinterpret_cast<POINT *>(&clip), 2);
                IntersectClipRect(c.dc, clip.left, clip.top, clip.right, clip.bottom);
                ancestor = GetParent(ancestor);
            }
            IntersectClipRect(c.dc, point.x, point.y, point.x + bounds.right, point.y + bounds.bottom);
            SetViewportOrgEx(c.dc, point.x, point.y, nullptr);
            SendMessageW(child, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(c.dc), PRF_CLIENT | PRF_ERASEBKGND);
            RestoreDC(c.dc, saved);
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&capture));
    for (int i = 0; i < image.width * image.height; ++i)
        image.pixels[i * 4 + 3] = 255;
    image.save(file);
}
void SettingsWindow::closePalette() {
    if (palette) {
        HWND old = palette;
        palette = nullptr;
        DestroyWindow(old);
    }
}
// Borderless frosted-glass help sheet for the DeepSeek credential walkthrough.
static RectF helpOkRect(float width, float height) {
    return RectF(width - 28 - 100, height - 24 - 38, 100, 38);
}
void SettingsWindow::closeHelp() {
    if (helpDialog) {
        HWND old = helpDialog;
        helpDialog = nullptr;
        DestroyWindow(old);
    }
    if (window) {
        EnableWindow(window, TRUE);
        SetForegroundWindow(window);
    }
}
SIZE SettingsWindow::helpSize() const {
    if (helpMessage.empty()) return {px(580), px(372)};
    float width = helpMessage.size() < 55 ? 400.f : 480.f;
    Surface measurement(1, 1);
    Graphics graphics(measurement.bitmap.get());
    Font body(L"Microsoft YaHei UI", 14.5f, FontStyleRegular, UnitPixel);
    StringFormat format;
    RectF bounds;
    graphics.MeasureString(helpMessage.c_str(), -1, &body, RectF(0, 0, width - 56, 2000), &format, &bounds);
    return {px(width), px(std::max(188.f, std::ceil(bounds.Height) + 166.f))};
}
void SettingsWindow::openTokenFailure(const std::wstring &title, const std::wstring &message) {
    openHelp(title, message + L"\n\n请确认已在默认浏览器的网页版登录 DeepSeek 平台，登录后再试。");
}
void SettingsWindow::openHelp(const std::wstring &title, const std::wstring &message) {
    closeHelp();
    helpTitle = title;
    helpMessage = message;
    auto size = helpSize();
    int width = size.cx, height = size.cy;
    RECT frame{};
    GetWindowRect(window, &frame);
    MONITORINFO info{sizeof(info)};
    GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &info);
    int x = frame.left + (frame.right - frame.left - width) / 2;
    int y = frame.top + (frame.bottom - frame.top - height) / 2;
    x = std::clamp(x, int(info.rcWork.left), std::max(int(info.rcWork.left), int(info.rcWork.right) - width));
    y = std::clamp(y, int(info.rcWork.top), std::max(int(info.rcWork.top), int(info.rcWork.bottom) - height));
    helpFrost.reset();
    helpDialog = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, L"CodexQuotaBar.Native.Help",
                                 helpTitle.c_str(), WS_POPUP | WS_CLIPCHILDREN, x, y, width, height,
                                 window, nullptr, GetModuleHandleW(nullptr), this);
    if (!helpDialog) return;
    EnableWindow(window, FALSE);
    helpBackdrop = configureBackdrop(helpDialog, draft.darkAppearance);
    SetWindowPos(helpDialog, HWND_TOPMOST, x, y, width, height, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(helpDialog, nullptr, FALSE);
    if (!app->testing) {
        SetForegroundWindow(helpDialog);
        SetFocus(helpDialog);
    }
}
void SettingsWindow::renderHelp(Surface &image) {
    Graphics g(image.bitmap.get());
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    const auto &colors = glassPalette(draft.darkAppearance);
    if (simulatedGlass) {
        if (!helpFrost) helpFrost = previewFrost(image.width, image.height);
        paintFrost(g, RectF(0, 0, float(image.width), float(image.height)), 0, colors, helpFrost.get(),
                   RectF(0, 0, float(image.width), float(image.height)));
    } else {
        paintBackdrop(g, colors, helpBackdrop);
    }
    float d = dpi / 96.f;
    g.ScaleTransform(d, d);
    float width = image.width / d, height = image.height / d;
    GraphicsPath edgePath;
    roundPath(edgePath, RectF(0.5f, 0.5f, width - 1, height - 1), 14);
    Pen edge(colors.border, 1);
    g.DrawPath(&edge, &edgePath);
    drawHeading(g, helpTitle.empty() ? L"DeepSeek 凭证填写说明" : helpTitle,
                RectF(28, 18, width - 56, 34), 19, colors.ink);
    if (!helpMessage.empty()) {
        Font body(L"Microsoft YaHei UI", 14.5f, FontStyleRegular, UnitPixel);
        SolidBrush ink(colors.secondary);
        StringFormat format;
        format.SetTrimming(StringTrimmingWord);
        g.DrawString(helpMessage.c_str(), -1, &body, RectF(28, 76, width - 56, height - 158), &format, &ink);
    } else {
    const wchar_t *lines[] = {
        L"1. 点击“一键获取凭证”，用默认浏览器打开平台。",
        L"2. 已登录时自动读取凭证；未登录请先登录，",
        L"   等待几秒后再次获取，成功后自动返回并保存。",
        L"",
        L"也可手动获取：在浏览器登录后按 F12，",
        L"在 Application → Local Storage 中找到 userToken，",
        L"复制令牌或含 value 的 JSON 粘贴到“平台登录凭证”。",
        L"",
        L"支持 Edge / Chrome 普通配置，不支持无痕窗口。",
    };
    float y = 62;
    for (auto line : lines) {
        if (*line) drawUiText(g, line, RectF(28, y, width - 56, 24), 14.5f, colors.secondary);
        y += 24;
    }
    }
    RectF ok = helpOkRect(width, height);
    glassControl(g, ok, 1.f, colors, false, false, true);
    drawUiText(g, L"确定", ok, 15, colors.ink, true, true);
}
void SettingsWindow::captureHelp(const fs::path &file) {
    auto size = helpSize();
    int width = size.cx, height = size.cy;
    Surface image(width, height);
    renderHelp(image);
    for (int i = 0; i < image.width * image.height; ++i) image.pixels[i * 4 + 3] = 255;
    image.save(file);
}
LRESULT CALLBACK SettingsWindow::helpProcedure(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    auto self = reinterpret_cast<SettingsWindow *>(GetWindowLongPtrW(w, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        self = static_cast<SettingsWindow *>(reinterpret_cast<CREATESTRUCTW *>(lp)->lpCreateParams);
        SetWindowLongPtrW(w, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    if (!self)
        return DefWindowProcW(w, msg, wp, lp);
    switch (msg) {
    case WM_NCHITTEST: {
        POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        ScreenToClient(w, &p);
        return p.y < int(52 * self->dpi / 96.) ? HTCAPTION : HTCLIENT;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) {
            SetCursor(LoadCursorW(nullptr, IDC_ARROW));
            return TRUE;
        }
        break;
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE || wp == VK_RETURN || wp == VK_SPACE) {
            self->closeHelp();
            return 0;
        }
        break;
    case WM_LBUTTONUP: {
        float d = self->dpi / 96.f;
        RECT client{};
        GetClientRect(w, &client);
        RectF ok = helpOkRect(client.right / d, client.bottom / d);
        float px = float(GET_X_LPARAM(lp)) / d, py = float(GET_Y_LPARAM(lp)) / d;
        if (px >= ok.X && px < ok.GetRight() && py >= ok.Y && py < ok.GetBottom()) {
            self->closeHelp();
            return 0;
        }
        break;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC dc = BeginPaint(w, &ps);
        RECT client{};
        GetClientRect(w, &client);
        if (client.right > 0 && client.bottom > 0) {
            Surface image(client.right, client.bottom);
            self->renderHelp(image);
            BitBlt(dc, 0, 0, image.width, image.height, image.dc, 0, 0, SRCCOPY);
        }
        EndPaint(w, &ps);
        return 0;
    }
    case WM_NCDESTROY:
        if (self->helpDialog == w) self->helpDialog = nullptr;
        return DefWindowProcW(w, msg, wp, lp);
    }
    return DefWindowProcW(w, msg, wp, lp);
}
static const char *themes[] = {"#FFFFFF", "#000000", "#E7E6E6", "#44546A", "#4472C4",
                               "#ED7D31", "#FFC000", "#70AD47", "#2BBBAD", "#E74765"};
static const char *standards[] = {"#C00000", "#FF0000", "#FFC000", "#FFFF00", "#92D050",
                                  "#00B050", "#00B0F0", "#0070C0", "#002060", "#7030A0"};
static Color swatch(int index) {
    if (index >= 60)
        return parseColor(standards[index - 60], Color::Black);
    int col = index % 10, row = index / 10;
    Color base = parseColor(themes[col], Color::Black);
    if (row == 0)
        return base;
    if (col < 3) {
        int grays[3][5] = {{242, 217, 191, 166, 128}, {128, 89, 64, 38, 13}, {208, 175, 135, 89, 38}};
        BYTE gray = BYTE(grays[col][row - 1]);
        return Color(255, gray, gray, gray);
    }
    double amounts[] = {0, .8, .6, .4, -.25, -.5};
    double a = amounts[row];
    auto mix = [&](BYTE c) { return BYTE(std::round(a >= 0 ? c + (255 - c) * a : c * (1 + a))); };
    return Color(255, mix(base.GetR()), mix(base.GetG()), mix(base.GetB()));
}
void SettingsWindow::openPalette(bool hour) {
    closePalette();
    colorHour = hour;
    selectedColor = parseColor(hour ? draft.hourColor : draft.weekColor, Color::Black);
    RECT r;
    GetWindowRect(GetDlgItem(content, hour ? HourColor : WeekColor), &r);
    auto m = MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST);
    MONITORINFO info{sizeof(info)};
    GetMonitorInfoW(m, &info);
    int width = px(294), height = px(312),
        x = std::clamp(int(r.left), int(info.rcWork.left),
                       std::max(int(info.rcWork.left), int(info.rcWork.right) - width)),
        y = std::clamp(int(r.bottom + 4), int(info.rcWork.top),
                       std::max(int(info.rcWork.top), int(info.rcWork.bottom) - height));
    palette = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, L"CodexQuotaBar.Native.Palette", L"颜色",
                              WS_POPUP | WS_BORDER, x, y, width, height, window, nullptr,
                              GetModuleHandleW(nullptr), this);
    SetPropW(palette, L"Selection", reinterpret_cast<HANDLE>(INT_PTR(-1)));
    ShowWindow(palette, SW_SHOW);
    SetFocus(palette);
}
LRESULT CALLBACK SettingsWindow::paletteProcedure(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    auto self = reinterpret_cast<SettingsWindow *>(GetWindowLongPtrW(w, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        self = static_cast<SettingsWindow *>(reinterpret_cast<CREATESTRUCTW *>(lp)->lpCreateParams);
        SetWindowLongPtrW(w, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    if (!self)
        return DefWindowProcW(w, msg, wp, lp);
    auto choose = [&](int index) {
        if (index == -3) {
            self->closePalette();
            return;
        }
        if (index == -2) {
            CHOOSECOLORW cc{};
            static COLORREF custom[16]{};
            auto c = self->selectedColor;
            cc.lStructSize = sizeof(cc);
            cc.hwndOwner = self->window;
            cc.rgbResult = RGB(c.GetR(), c.GetG(), c.GetB());
            cc.lpCustColors = custom;
            cc.Flags = CC_FULLOPEN | CC_RGBINIT;
            self->closePalette();
            if (!ChooseColorW(&cc))
                return;
            self->selectedColor =
                Color(255, GetRValue(cc.rgbResult), GetGValue(cc.rgbResult), GetBValue(cc.rgbResult));
        } else
            self->selectedColor =
                index < 0 ? parseColor(self->colorHour ? "#219E86" : "#648DE6", Color::Black) : swatch(index);
        if (self->colorHour)
            self->draft.hourColor = hexColor(self->selectedColor);
        else
            self->draft.weekColor = hexColor(self->selectedColor);
        self->closePalette();
        InvalidateRect(self->content, nullptr, FALSE);
        InvalidateRect(GetDlgItem(self->content, self->colorHour ? HourColor : WeekColor), nullptr, TRUE);
    };
    switch (msg) {
    case WM_KILLFOCUS:
        PostMessageW(self->window, WM_APP + 20, 0, 0);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_KEYDOWN: {
        int index = int(reinterpret_cast<INT_PTR>(GetPropW(w, L"Selection")));
        if (wp == VK_ESCAPE) {
            self->closePalette();
            return 0;
        }
        if (wp == VK_RETURN || wp == VK_SPACE) {
            choose(index);
            return 0;
        }
        if (wp == VK_LEFT)
            --index;
        if (wp == VK_RIGHT)
            ++index;
        if (wp == VK_UP)
            index -= 10;
        if (wp == VK_DOWN)
            index += 10;
        index = std::clamp(index, -2, 69);
        SetPropW(w, L"Selection", reinterpret_cast<HANDLE>(INT_PTR(index)));
        InvalidateRect(w, nullptr, FALSE);
        return 0;
    }
    case WM_LBUTTONUP: {
        int x = int(GET_X_LPARAM(lp) * 96. / self->dpi), y = int(GET_Y_LPARAM(lp) * 96. / self->dpi);
        if (y < 38) {
            choose(-1);
            return 0;
        }
        if (y >= 278) {
            choose(-2);
            return 0;
        }
        if (x >= 14 && x < 284) {
            int col = (x - 14) / 27;
            if (col < 10 && x < 14 + col * 27 + 21) {
                if (y >= 73 && y < 211) {
                    int row = (y - 73) / 23;
                    if (row < 6 && y < 73 + row * 23 + 21)
                        choose(row * 10 + col);
                } else if (y >= 248 && y < 269)
                    choose(60 + col);
            }
        }
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(w, &ps);
        RECT r;
        GetClientRect(w, &r);
        Surface image(r.right, r.bottom);
        {
            Graphics g(image.bitmap.get());
            const auto &colors = glassPalette(self->draft.darkAppearance);
            auto ink = colors.ink, header = colors.surface;
            g.Clear(colors.mid);
            g.ScaleTransform(self->dpi / 96.f, self->dpi / 96.f);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            fillRound(g, RectF(8, 8, 278, 30), 5, header);
            drawUiText(g, L"自动", RectF(44, 8, 235, 30), 16, ink);
            SolidBrush automatic(parseColor(self->colorHour ? "#219E86" : "#648DE6", Color::Black));
            g.FillRectangle(&automatic, RectF(18, 14, 18, 18));
            for (auto pair : {std::make_pair(41, L"主题颜色"), std::make_pair(216, L"标准色")}) {
                SolidBrush b(header);
                g.FillRectangle(&b, RectF(8, float(pair.first), 278, 25));
                drawUiText(g, pair.second, RectF(16, float(pair.first), 264, 25), 13, ink);
            }
            int selection = int(reinterpret_cast<INT_PTR>(GetPropW(w, L"Selection")));
            for (int i = 0; i < 70; ++i) {
                int x = 14 + (i % 10) * 27, y = i < 60 ? 73 + (i / 10) * 23 : 248;
                auto c = swatch(i);
                SolidBrush b(c);
                g.FillRectangle(&b, RectF(float(x), float(y), 21, 21));
                Pen pen(hexColor(c) == hexColor(self->selectedColor) || selection == i
                            ? colors.focus : colors.border, 0);
                g.DrawRectangle(&pen, RectF(float(x), float(y), 21, 21));
            }
            drawUiText(g, L"其他颜色…", RectF(16, 278, 264, 28), 13, ink);
        }
        BitBlt(dc, 0, 0, r.right, r.bottom, image.dc, 0, 0, SRCCOPY);
        EndPaint(w, &ps);
        return 0;
    }
    }
    return DefWindowProcW(w, msg, wp, lp);
}
LRESULT CALLBACK SettingsWindow::viewportProcedure(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE)
        SetWindowLongPtrW(w, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW *>(lp)->lpCreateParams));
    auto self = reinterpret_cast<SettingsWindow *>(GetWindowLongPtrW(w, GWLP_USERDATA));
    if (self) {
        if ((msg == WM_MOUSEWHEEL || msg == WM_VSCROLL) && self->content)
            return SendMessageW(self->content, msg, wp, lp);
        if (msg == WM_ERASEBKGND) return 1;
        if (msg == WM_PAINT || msg == WM_PRINTCLIENT) {
            PAINTSTRUCT paint{};
            HDC dc = msg == WM_PAINT ? BeginPaint(w, &paint) : reinterpret_cast<HDC>(wp);
            RECT client{};
            GetClientRect(w, &client);
            if (client.right && client.bottom) {
                Surface image(client.right, client.bottom);
                {
                    Graphics g(image.bitmap.get());
                    self->paintGlass(g, w, image.width, image.height);
                    RECT thumb = self->scrollThumb();
                    if (thumb.bottom > thumb.top) {
                        g.SetSmoothingMode(SmoothingModeAntiAlias);
                        RectF bar(float(thumb.left), float(thumb.top),
                                  float(thumb.right - thumb.left), float(thumb.bottom - thumb.top));
                        fillRound(g, bar, bar.Width / 2, self->draft.darkAppearance
                                  ? Color(255, 152, 163, 180) : Color(255, 120, 136, 156));
                    }
                }
                BitBlt(dc, 0, 0, image.width, image.height, image.dc, 0, 0, SRCCOPY);
            }
            if (msg == WM_PAINT) EndPaint(w, &paint);
            return 0;
        }
        if (msg == WM_CAPTURECHANGED) self->thumbGrab = -1;
        if (msg == WM_LBUTTONUP && self->thumbGrab >= 0) {
            ReleaseCapture();
            return 0;
        }
        if (msg == WM_LBUTTONDOWN || (msg == WM_MOUSEMOVE && self->thumbGrab >= 0)) {
            RECT thumb = self->scrollThumb(), client{};
            GetClientRect(w, &client);
            int y = GET_Y_LPARAM(lp), length = thumb.bottom - thumb.top;
            if (length > 0 && (msg == WM_MOUSEMOVE || GET_X_LPARAM(lp) >= client.right - self->px(14))) {
                if (msg == WM_LBUTTONDOWN) {
                    self->thumbGrab = y >= thumb.top && y < thumb.bottom ? y - thumb.top : length / 2;
                    SetCapture(w);
                }
                int travel = client.bottom - self->px(12) - length;
                if (travel > 0)
                    self->scrollTo(MulDiv(y - self->px(6) - self->thumbGrab,
                                          self->pageHeight - self->contentHeight, travel));
                return 0;
            }
        }
    }
    return DefWindowProcW(w, msg, wp, lp);
}
LRESULT CALLBACK SettingsWindow::contentProcedure(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    auto self = reinterpret_cast<SettingsWindow *>(GetWindowLongPtrW(w, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        self = static_cast<SettingsWindow *>(reinterpret_cast<CREATESTRUCTW *>(lp)->lpCreateParams);
        SetWindowLongPtrW(w, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    if (!self)
        return DefWindowProcW(w, msg, wp, lp);
    switch (msg) {
    case WM_MOUSELEAVE:
        if (self->page == 4) {
            if (self->codexHeaderHover(-1, -1)) InvalidateRect(w, nullptr, FALSE);
            if (self->codexTab == 0) self->usageHover(-1, -1);
        }
        if (self->page == 6) self->antigravityPageHover(-1, -1);
        break;
    case WM_MOUSEMOVE:
        if (self->page == 4 || self->page == 6) { TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, w, 0}; TrackMouseEvent(&track); }
        if (self->page == 4) {
            float mx = GET_X_LPARAM(lp) * 96.f / self->dpi, my = GET_Y_LPARAM(lp) * 96.f / self->dpi;
            if (self->codexHeaderHover(mx, my)) InvalidateRect(w, nullptr, FALSE);
            if (self->codexTab == 0) self->usageHover(mx, my);
        }
        if (self->page == 6) self->antigravityPageHover(GET_X_LPARAM(lp) * 96.f / self->dpi, GET_Y_LPARAM(lp) * 96.f / self->dpi);
        break;
    case WM_LBUTTONUP:
        if (self->page == 4) {
            SetFocus(w);
            float mx = GET_X_LPARAM(lp) * 96.f / self->dpi, my = GET_Y_LPARAM(lp) * 96.f / self->dpi;
            if (!self->codexHeaderClick(mx, my) && self->codexTab == 0) self->usageClick(mx, my);
        }
        if (self->page == 6) { SetFocus(w); self->antigravityPageClick(GET_X_LPARAM(lp) * 96.f / self->dpi, GET_Y_LPARAM(lp) * 96.f / self->dpi); }
        break;
    case WM_KEYDOWN:
        if (self->page == 4 && (wp == VK_UP || wp == VK_DOWN || wp == VK_RETURN)) {
            if (wp == VK_RETURN) {
                auto hit = std::find_if(self->usageView.hits.begin(),self->usageView.hits.end(),[&](const auto &h){return (h.action==22||h.action==23)&&h.value==self->usageView.keyboard;});
                if (hit != self->usageView.hits.end()) self->usageClick(hit->rect.X+2,hit->rect.Y+2);
            } else { int first=self->usageView.groupPage*5,last=std::min(first+4,int(self->usageView.groups.size())-1);self->usageView.keyboard=std::clamp(self->usageView.keyboard+(wp==VK_DOWN?1:-1),first,std::max(first,last)); InvalidateRect(w,nullptr,FALSE); }
            return 0;
        }
        break;
    case WM_ERASEBKGND:
        return 1;
    case WM_PRINTCLIENT:
        self->draw(reinterpret_cast<HDC>(wp), true);
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT p;
        auto dc = BeginPaint(w, &p);
        self->draw(dc, true);
        EndPaint(w, &p);
        return 0;
    }
    case WM_COMMAND:
        self->command(LOWORD(wp), HIWORD(wp));
        return 0;
    case WM_DRAWITEM: {
        auto &item = *reinterpret_cast<DRAWITEMSTRUCT *>(lp);
        if (item.CtlType == ODT_COMBOBOX) drawComboOption(item);
        else self->drawButton(item);
        return TRUE;
    }
    case WM_HSCROLL:
        if (reinterpret_cast<HWND>(lp) == self->scale) {
            self->draft.scale = SendMessageW(self->scale, TBM_GETPOS, 0, 0) / 100.;
            InvalidateRect(w, nullptr, FALSE);
        } else if (reinterpret_cast<HWND>(lp) == self->opacitySlider) {
            self->draft.backgroundOpacity = int(SendMessageW(self->opacitySlider, TBM_GETPOS, 0, 0));
            InvalidateRect(w, nullptr, FALSE);
        } else if (reinterpret_cast<HWND>(lp) == self->iconOpacitySlider) {
            self->draft.iconOpacity = int(SendMessageW(self->iconOpacitySlider, TBM_GETPOS, 0, 0));
            InvalidateRect(w, nullptr, FALSE);
        } else if (reinterpret_cast<HWND>(lp) == self->antigravityScale) {
            self->draft.antigravityScale = SendMessageW(self->antigravityScale, TBM_GETPOS, 0, 0) / 100.;
            InvalidateRect(w, nullptr, FALSE);
        }
        return 0;
    case WM_VSCROLL: {
        int value = self->scroll;
        switch (LOWORD(wp)) {
        case SB_LINEUP:
            value -= 24;
            break;
        case SB_LINEDOWN:
            value += 24;
            break;
        case SB_PAGEUP:
            value -= self->contentHeight;
            break;
        case SB_PAGEDOWN:
            value += self->contentHeight;
            break;
        case SB_THUMBTRACK:
            value = HIWORD(wp);
            break;
        }
        self->scrollTo(value);
        return 0;
    }
    case WM_MOUSEWHEEL: {
        self->wheelRemainder += GET_WHEEL_DELTA_WPARAM(wp);
        int steps = self->wheelRemainder / WHEEL_DELTA;
        self->wheelRemainder %= WHEEL_DELTA;
        if (steps) self->scrollTo(self->scroll - steps * 48);
        return 0;
    }
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORLISTBOX: {
        HDC dc = reinterpret_cast<HDC>(wp);
        const auto &colors = glassPalette(self->draft.darkAppearance);
        SetTextColor(dc, RGB(colors.ink.GetR(), colors.ink.GetG(), colors.ink.GetB()));
        SetBkColor(dc, colors.inputBrush());
        return reinterpret_cast<LRESULT>(self->background);
    }
    }
    return DefWindowProcW(w, msg, wp, lp);
}
LRESULT CALLBACK SettingsWindow::procedure(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    auto self = reinterpret_cast<SettingsWindow *>(GetWindowLongPtrW(w, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        self = static_cast<SettingsWindow *>(reinterpret_cast<CREATESTRUCTW *>(lp)->lpCreateParams);
        SetWindowLongPtrW(w, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    if (!self)
        return DefWindowProcW(w, msg, wp, lp);
    LRESULT captionResult = 0;
    if (msg != WM_NCCALCSIZE && DwmDefWindowProc(w, msg, wp, lp, &captionResult)) return captionResult;
    switch (msg) {
    case WM_NCCALCSIZE:
        if (wp) {
            auto params = reinterpret_cast<NCCALCSIZE_PARAMS *>(lp);
            LONG top = params->rgrc[0].top;
            DefWindowProcW(w, msg, wp, lp);
            // Retain native side/bottom resize borders, extend only the client
            // top. DWM still draws caption buttons, but no icon or title text.
            int inset = IsZoomed(w) ? GetSystemMetricsForDpi(SM_CYSIZEFRAME, self->dpi) +
                                     GetSystemMetricsForDpi(SM_CXPADDEDBORDER, self->dpi) : 0;
            params->rgrc[0].top = top + inset;
            return 0;
        }
        break;
    case WM_NCHITTEST: {
        auto native = DefWindowProcW(w, msg, wp, lp);
        if (native != HTCLIENT) return native;
        POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        ScreenToClient(w, &p);
        RECT r{}; GetClientRect(w, &r);
        int edge = GetSystemMetricsForDpi(SM_CYSIZEFRAME, self->dpi) +
                   GetSystemMetricsForDpi(SM_CXPADDEDBORDER, self->dpi);
        if (!IsZoomed(w) && p.y < edge) {
            if (p.x < edge) return HTTOPLEFT;
            if (p.x >= r.right - edge) return HTTOPRIGHT;
            return HTTOP;
        }
        if (p.y < self->px(CaptionHeight)) return HTCAPTION;
        return HTCLIENT;
    }
    case WM_MOUSEWHEEL:
        if (self->content) return SendMessageW(self->content, msg, wp, lp);
        break;
    case WM_ERASEBKGND:
        return 1;
    case WM_PRINTCLIENT:
        self->draw(reinterpret_cast<HDC>(wp), false);
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT p;
        auto dc = BeginPaint(w, &p);
        self->draw(dc, false);
        EndPaint(w, &p);
        return 0;
    }
    case WM_SIZE:
        if (self->content)
            self->layout();
        return 0;
    case WM_GETMINMAXINFO: {
        auto info = reinterpret_cast<MINMAXINFO *>(lp);
        info->ptMinTrackSize = {self->px(790), self->px(550)};
        return 0;
    }
    case WM_DPICHANGED: {
        self->dpi = HIWORD(wp);
        if (self->font)
            DeleteObject(self->font);
        self->font = CreateFontW(-self->px(15), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                 OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH,
                                 L"Microsoft YaHei UI");
        for (HWND ctrl : self->controls)
            SendMessageW(ctrl, WM_SETFONT, reinterpret_cast<WPARAM>(self->font), TRUE);
        auto r = reinterpret_cast<RECT *>(lp);
        SetWindowPos(w, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        self->layout();
        return 0;
    }
    case WM_TIMER:
        if(self->page==5){auto now=GetTickCount64();auto previous=reinterpret_cast<ULONG_PTR>(GetPropW(w,L"HubPaintTick"));if(now-previous>=1000){SetPropW(w,L"HubPaintTick",reinterpret_cast<HANDLE>(static_cast<ULONG_PTR>(now)));InvalidateRect(self->content,nullptr,FALSE);}}
        self->pollUsageScan();
        self->pollAntigravityUsageScan();
        if (self->tokenDone) self->finishPlatformToken();
        self->pollUpdate();
        if (self->previewStart >= 0) {
            if (GetTickCount64() - self->previewStart >= 1200)
                self->previewStart = -1;
            InvalidateRect(self->content, nullptr, FALSE);
        }
        return 0;
    case WM_APP + 20:
        if (self->palette && GetFocus() != self->palette)
            self->closePalette();
        return 0;
    case WM_DRAWITEM:
        self->drawButton(*reinterpret_cast<DRAWITEMSTRUCT *>(lp));
        return TRUE;
    case WM_COMMAND:
        self->command(LOWORD(wp), HIWORD(wp));
        return 0;
    case WM_CLOSE:
        self->usageCancel = true;
        self->agyUsageCancel = true;
        if (self->quotaPopup && self->quotaPopup->window) ShowWindow(self->quotaPopup->window, SW_HIDE);
        self->tokenStop = true;
        self->updateCancel = true;
        self->closePalette();
        ShowWindow(w, SW_HIDE);
        self->draft = self->app->settings;
        self->closing = true;
        PostMessageW(self->app->controller, WM_APP + 10, 0, 0);
        return 0;
    case WM_DWMCOMPOSITIONCHANGED:
    case WM_THEMECHANGED:
    case WM_SETTINGCHANGE:
        self->applyAppearance();
        InvalidateRect(w, nullptr, TRUE);
        RedrawWindow(self->content, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
        return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}
} // namespace quota
