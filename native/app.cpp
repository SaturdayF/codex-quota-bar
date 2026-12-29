#include "app.hpp"
#include <windowsx.h>
#include <dwmapi.h>
namespace quota {
HMONITOR fullscreenMonitorForWindow(HWND window) {
    if (!window || window == GetDesktopWindow() || window == GetShellWindow() ||
        !IsWindowVisible(window) || IsIconic(window))
        return nullptr;
    // Maximized windows can reach the monitor edges with an auto-hidden taskbar.
    if (IsZoomed(window) && (GetWindowLongPtrW(window, GWL_STYLE) & WS_CAPTION) == WS_CAPTION)
        return nullptr;
    DWORD cloaked = 0;
    if (SUCCEEDED(DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked)
        return nullptr;
    RECT bounds{};
    if (FAILED(DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &bounds, sizeof(bounds))) &&
        !GetWindowRect(window, &bounds))
        return nullptr;
    HMONITOR monitor = MonitorFromRect(&bounds, MONITOR_DEFAULTTONULL);
    MONITORINFO info{sizeof(info)};
    if (!monitor || !GetMonitorInfoW(monitor, &info)) return nullptr;
    const RECT &screen = info.rcMonitor;
    return bounds.left <= screen.left && bounds.top <= screen.top &&
           bounds.right >= screen.right && bounds.bottom >= screen.bottom ? monitor : nullptr;
}
static HMONITOR foregroundFullscreenMonitor() {
    HWND foreground = GetForegroundWindow();
    DWORD process = 0;
    if (!foreground || !GetWindowThreadProcessId(foreground, &process) || process == GetCurrentProcessId())
        return nullptr;
    return fullscreenMonitorForWindow(foreground);
}
static void registerClass(const wchar_t *name, WNDPROC proc, UINT style = 0) {
    WNDCLASSEXW c{};
    c.cbSize = sizeof(c);
    c.hInstance = GetModuleHandleW(nullptr);
    c.lpszClassName = name;
    c.lpfnWndProc = proc;
    c.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    c.hIcon = LoadIconW(c.hInstance, MAKEINTRESOURCEW(1));
    c.hIconSm = c.hIcon;
    c.style = style;
    RegisterClassExW(&c);
}
static bool inside(RECT r, POINT p) {
    return PtInRect(&r, p) != FALSE;
}
Overlay::Overlay(Application *a, const Monitor &m, const Settings &s, const State &initial, WidgetKind type)
    : app(a), monitor(m), settings(s), kind(type) {
    registerClass(L"CodexQuotaBar.Native.Widget", procedure);
    registerClass(L"CodexQuotaBar.Native.Details", detailProcedure);
    // A desktop TOPMOST popup can still be covered when the shell raises its
    // taskbar for Quick Settings. A child follows the taskbar's shell band.
    host = app->taskbarProbe(m.handle);
    const wchar_t *widgetTitle = kind == WidgetKind::DeepSeek      ? L"DeepSeekHarness"
                                 : kind == WidgetKind::Antigravity ? L"Antigravity Quota"
                                                                   : L"Codex Quota Bar";
    const wchar_t *detailTitle = kind == WidgetKind::DeepSeek      ? L"DeepSeekHarness 详情"
                                 : kind == WidgetKind::Antigravity ? L"Antigravity 详情"
                                                                   : L"额度详情";
    window = CreateWindowExW(WS_EX_LAYERED | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW |
                                 (host ? 0 : WS_EX_TOPMOST),
                             L"CodexQuotaBar.Native.Widget", widgetTitle, host ? WS_CHILD : WS_POPUP,
                             0, 0, 1, 1, host ? host : app->controller, nullptr,
                             GetModuleHandleW(nullptr), this);
    HWND rejectedHost = nullptr;
    if (!window && host) {
        rejectedHost = host;
        SetPropW(app->controller, L"QuotaEmbedError", reinterpret_cast<HANDLE>(static_cast<INT_PTR>(GetLastError())));
        host = nullptr;
        window = CreateWindowExW(WS_EX_LAYERED | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TOPMOST,
                                 L"CodexQuotaBar.Native.Widget", widgetTitle, WS_POPUP,
                                 0, 0, 1, 1, app->controller, nullptr, GetModuleHandleW(nullptr), this);
    }
    if (!window)
        throw std::runtime_error("Cannot create quota widget");
    if (rejectedHost) SetPropW(window, L"QuotaRejectedHost", rejectedHost);
    details = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TOPMOST,
                              L"CodexQuotaBar.Native.Details", detailTitle, WS_POPUP, 0, 0, 1, 1, app->controller,
                              nullptr, GetModuleHandleW(nullptr), this);
    update(initial);
    position(true);
    SetWindowPos(window, host ? HWND_TOP : HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | (blocked ? 0 : SWP_SHOWWINDOW));
    render();
    SetTimer(window, 1, 50, nullptr);
}
Overlay::~Overlay() {
    dragging = false;
    if (window && GetCapture() == window) ReleaseCapture();
    if (details)
        DestroyWindow(details);
    if (window)
        DestroyWindow(window);
}
void Overlay::position(bool reset) {
    measure(reset);
    if (std::any_of(app->overlays.begin(), app->overlays.end(), [&](auto &o) { return o.get() == this; }))
        app->layoutWidgets(dragging ? this : nullptr);
    else
        place(x, settings.avoidIcons && host && !app->testing && !app->preview);
}
void Overlay::measure(bool reset) {
    RECT bounds{};
    std::optional<RECT> bar;
    if (auto barWindow = host ? host : app->taskbarProbe(monitor.handle); barWindow && GetWindowRect(barWindow, &bounds))
        bar = bounds;
    int available = bar ? bar->bottom - bar->top : int(40 * monitor.dpi / 96.);
    layout = kind == WidgetKind::DeepSeek      ? deepSeekLayout(app->deepseek, settings, monitor.dpi, available)
             : kind == WidgetKind::Antigravity ? antigravityLayout(app->antigravity, settings, monitor.dpi, available)
                                               : widgetLayout(settings, settings.visibility(state.q), monitor.dpi, available);
    if (reset || !placed) {
        x = monitor.bounds.left + 16 * monitor.dpi / 96;
        if (kind == WidgetKind::DeepSeek || kind == WidgetKind::Antigravity) {
            for (auto &other : app->overlays)
                if (other.get() != this && other->monitor.handle == monitor.handle)
                    x = std::max(x, other->x + other->layout.width + 12 * monitor.dpi / 96);
        }
    }
    x = std::clamp(x, int(monitor.bounds.left),
                   std::max(int(monitor.bounds.left), int(monitor.bounds.right) - layout.width));
    y = bar ? bar->top + (available - layout.height) / 2 : monitor.work.bottom - layout.height - 4;
    placed = true;
}
void Overlay::place(int target, bool hidden, bool animate) {
    hidden = hidden || monitor.handle == app->fullscreenMonitor;
    x = target;
    bool visibilityChanged = blocked != hidden;
    blocked = hidden;
    if (visibilityChanged && blocked) {
        hover = false;
        hideDetails();
        ShowWindow(window, SW_HIDE);
        render();
    }
    RECT current{};
    bool known = GetWindowRect(window, &current);
    bool sameShape = known && current.top == y && current.right - current.left == layout.width &&
                     current.bottom - current.top == layout.height;
    bool canAnimate = !hidden && !dragging && sameShape && IsWindowVisible(window) && app->dragMotionProbe();
    if (slideStart >= 0 && slideTarget == x && canAnimate) return;
    if ((animate || slideStart >= 0) && canAnimate && std::abs(int64_t(current.left) - x) > 1) {
        slideFrom = visualX = current.left;
        slideTarget = x;
        slideStart = GetTickCount64();
        hover = false;
        hideDetails();
        SetTimer(window, 3, 16, nullptr);
        return;
    }
    slideStart = -1;
    KillTimer(window, 3);
    visualX = x;
    POINT local{visualX, y};
    if (host) ScreenToClient(host, &local);
    if (!sameShape || current.left != x) {
        SetWindowPos(window, nullptr, local.x, local.y, layout.width, layout.height,
                     SWP_NOACTIVATE | SWP_NOZORDER);
        render();
    }
    if (visibilityChanged && !blocked) ShowWindow(window, SW_SHOWNOACTIVATE);
}
void Overlay::animatePosition(int64_t now) {
    if (slideStart < 0) return;
    bool done = now - slideStart >= SettleDuration || !app->dragMotionProbe();
    visualX = done ? slideTarget : settlePosition(slideFrom, slideTarget, now - slideStart);
    RECT current{};
    if (GetWindowRect(window, &current) && current.left != visualX) {
        POINT local{visualX, y};
        if (host) ScreenToClient(host, &local);
        SetWindowPos(window, nullptr, local.x, local.y, 0, 0,
                     SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOZORDER);
    }
    if (done) { slideStart = -1; KillTimer(window, 3); }
}
void Overlay::stopPositionAnimation() {
    if (slideStart < 0) return;
    RECT current{};
    if (GetWindowRect(window, &current)) x = visualX = current.left;
    slideStart = -1;
    KillTimer(window, 3);
}
void Overlay::beginDrag(POINT pointer) {
    for (auto &other : app->overlays)
        if (other->monitor.handle == monitor.handle) other->stopPositionAnimation();
    dragging = true;
    dragStart = pointer;
    origin = {x, y};
    dragPeerOrigin.reset();
    for (auto &other : app->overlays)
        if (other.get() != this && other->monitor.handle == monitor.handle && !other->blocked)
            dragPeerOrigin = other->x;
    hideDetails();
    SetWindowPos(window, host ? HWND_TOP : HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}
void Overlay::dragTo(POINT pointer) {
    if (!dragging) return;
    x = origin.x + pointer.x - dragStart.x;
    app->layoutWidgets(this);
}
void Overlay::finishDrag(POINT pointer, bool cancel) {
    if (!dragging) return;
    if (!cancel) x = origin.x + pointer.x - dragStart.x;
    else x = origin.x;
    dragging = false;
    hover = false;
    hideDetails();
    if (cancel) {
        if (dragPeerOrigin)
            for (auto &other : app->overlays)
                if (other.get() != this && other->monitor.handle == monitor.handle)
                    other->x = *dragPeerOrigin;
        app->layoutWidgets(nullptr, true);
    } else {
        app->layoutWidgets(this, true);
    }
    dragPeerOrigin.reset();
    render();
}
void Overlay::ensureLayer() {
    if (blocked) return;
    if (!host) {
        if (!(GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_TOPMOST))
            SetWindowPos(window, HWND_TOPMOST, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        return;
    }
    RECT bounds{};
    if (!GetWindowRect(window, &bounds)) return;
    for (HWND sibling = GetWindow(window, GW_HWNDPREV); sibling;
         sibling = GetWindow(sibling, GW_HWNDPREV)) {
        // Our providers must not compete for HWND_TOP. Only recover when an
        // overlapping shell child has actually been placed above the widget.
        if (!IsWindowVisible(sibling) ||
            std::any_of(app->overlays.begin(), app->overlays.end(),
                        [&](auto &other) { return other->window == sibling; }))
            continue;
        RECT other{}, intersection{};
        if (GetWindowRect(sibling, &other) && IntersectRect(&intersection, &bounds, &other)) {
            SetWindowPos(window, HWND_TOP, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            break;
        }
    }
}
void Overlay::render() {
    if (!window || !placed)
        return;
    Surface image(layout.width, layout.height);
    auto now = GetTickCount64();
    if (kind == WidgetKind::DeepSeek) {
        auto primary = deepSeekPrimaryBalance(app->deepseek);
        auto billing = app->deepseek.billingCurrency();
        auto today = app->deepseek.todayCost(billing);
        int64_t revealAt = app->deepSeekRevealAt.load();
        bool reveal = revealAt > 0 && revealAt != balanceRevealAt;
        if (reveal) balanceRevealAt = revealAt;
        if (primary && balanceShown < 0) {
            balanceShown = *primary;
            balanceTo = *primary;
            balanceAnimating = false;
            KillTimer(window, 4);
        }
        if (today && todayShown < 0) {
            todayShown = *today;
            todayTo = *today;
        }
        bool balanceChanged = primary && *primary != balanceTo;
        bool todayChanged = today && *today != todayTo;
        if (primary && (reveal || balanceChanged || todayChanged) && !balanceAnimating) {
            // A manual refresh replays both numbers from zero; ordinary updates
            // slide from the currently displayed value.
            balanceFrom = reveal ? 0 : balanceShown;
            balanceTo = *primary;
            todayFrom = reveal ? 0 : (todayShown >= 0 ? todayShown : today.value_or(0));
            todayTo = today.value_or(0);
            balanceAnimStart = now;
            balanceDuration = 420;
            balanceAnimating = true;
            flashStart = now;
            SetTimer(window, 4, 16, nullptr);
        }
        float progress = 1;
        if (balanceAnimating) {
            progress = float(double(now - balanceAnimStart) / double(balanceDuration));
            if (progress >= 1.0f) {
                progress = 1;
                balanceAnimating = false;
                balanceShown = balanceTo;
                todayShown = todayTo;
                KillTimer(window, 4);
            }
        }
        DeepSeekRoll roll;
        roll.progress = progress;
        roll.fromBalance = balanceAnimating ? std::optional<int64_t>(balanceFrom) : primary;
        roll.toBalance = balanceAnimating ? std::optional<int64_t>(balanceTo) : primary;
        roll.fromToday = balanceAnimating ? std::optional<int64_t>(todayFrom) : today;
        roll.toToday = balanceAnimating ? std::optional<int64_t>(todayTo) : today;
        roll.flash = settings.deepSeekFlash && flashStart > 0 && now - flashStart < 400
                         ? std::sin(3.14159265f * float(now - flashStart) / 400.f)
                         : 0.f;
        paintDeepSeek(image, app->deepseek, settings, hover, &roll);
    } else if (kind == WidgetKind::Antigravity) {
        paintAntigravity(image, app->antigravity, settings, hover);
    } else {
        paintWidget(image, layout, state, settings, hover, animation.progress(true, now),
                    animation.progress(false, now));
    }
    // Child placement is already handled in parent coordinates by position().
    // Updating only the pixels avoids a second coordinate conversion by USER32.
    image.present(window, visualX, y, !host);
}
void Overlay::update(const State &value) {
    bool changed = settings.visibility(state.q) != settings.visibility(value.q);
    state = value;
    animation.update(state, settings.pref().animate && motionEnabled(), GetTickCount64(), utcNow());
    if (animation.running(GetTickCount64()))
        SetTimer(window, 2, 16, nullptr);
    if (!placed || changed)
        position();
    render();
    if (IsWindowVisible(details))
        showDetails();
}
void Overlay::hideDetails() {
    if (details) {
        KillTimer(details, 1);
        ShowWindow(details, SW_HIDE);
    }
    codexCard.todayTokens = {};
    codexCard.openMenu = 0;
    codexCard.hoveredOption = -1;
    agyCard.todayTokens = {};
    agyCard.hoveredDay = -1;
    agyCard.hoveredButton = 0;
    detailFrost.reset();
    detailImage.reset();
    chartHover = -1;
    chartVisible = false;
    detailsHoverTracked = false;
}
void Overlay::presentDetails(std::unique_ptr<Surface> image, int left, int top) {
    if (monitor.handle == app->fullscreenMonitor) return;
    detailImage = std::move(image);
    SetWindowPos(details, HWND_TOPMOST, left, top, detailImage->width, detailImage->height,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
    RedrawWindow(details, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
}
void Overlay::showDetails(const fs::path &capture) {
    if (kind == WidgetKind::DeepSeek) {
        showDeepSeekDetails(capture);
        return;
    }
    if (kind == WidgetKind::Antigravity) {
        showAntigravityDetails(capture);
        return;
    }
    bool opening = !IsWindowVisible(details);
    if (opening) codexCard.todayTokens = {};
    float d = monitor.dpi / 96.f;
    int width = int(464 * d), height = int(quotaCardHeight(state, settings,
        int((monitor.work.bottom - monitor.work.top) / d) - 24, codexCard.history) * d);
    width = std::min(width, int(monitor.work.right - monitor.work.left));
    int left =
        std::clamp<LONG>(x, monitor.work.left, std::max(monitor.work.left, monitor.work.right - width));
    int top = std::max(int(monitor.work.top), y - height - int(12 * d));
    app->refreshPopupUsage();
    bool simulated = app->testing || app->preview || !capture.empty();
    if (simulated && !detailFrost) detailFrost = previewFrost(width, height);
    if (opening) detailBackdrop = configureBackdrop(details, settings.darkAppearance);
    const auto &colors = glassPalette(settings.darkAppearance);
    auto rendered = std::make_unique<Surface>(width, height);
    auto &image = *rendered;
    {
        Graphics g(image.bitmap.get());
        g.Clear(Color(0, 0, 0, 0));
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        RectF glass(1, 1, width - 2.f, height - 2.f);
        if (simulated) paintFrost(g, glass, 16 * d, colors, detailFrost.get(), glass);
        else paintBackdrop(g, colors, detailBackdrop);
        g.ScaleTransform(d, d);
        codexCard.syncUsage(app->hub,app->hubConfig);
        paintQuotaCard(g, width / d, height / d, state, settings, app->quotaHistory, codexCard, simulated, &app->popupUsage,
                       -1, capture.empty());
    }
    if (!capture.empty())
        image.save(capture);
    presentDetails(std::move(rendered), left, top);
    if (codexCard.todayTokens.running(GetTickCount64())) SetTimer(details, 1, 16, nullptr);
    else KillTimer(details, 1);
}
void Overlay::tick(const POINT *simulatedPointer) {
    if (blocked || slideStart >= 0) {
        hover = false;
        hideDetails();
        return;
    }
    if (kind == WidgetKind::Codex && IsWindowVisible(details) &&
        (codexCard.hubRevision != app->hub.revision() || codexCard.hubMode != app->hubConfig.mode))
        showDetails();
    POINT p;
    if (simulatedPointer)
        p = *simulatedPointer;
    else
        GetCursorPos(&p);
    RECT bounds;
    GetWindowRect(window, &bounds);
    RECT card;
    GetWindowRect(details, &card);
    bool on = inside(bounds, p);
    bool within = on || (IsWindowVisible(details) && inside(card, p));
    auto now = GetTickCount64();
    if (app->settingsWindow && IsWindowVisible(app->settingsWindow->window)) {
        hideDetails();
        if (hover) {
            hover = false;
            render();
        }
        return;
    }
    if (within) {
        lastInside = now;
        if (!hover) {
            hover = true;
            hoverStart = now;
            render();
        }
        if (on && !dragging && now - hoverStart >= 225 && !IsWindowVisible(details))
            showDetails();
    } else if (hover && now - lastInside >= ((kind == WidgetKind::Codex || kind == WidgetKind::Antigravity) ? QuotaHoverGraceMs : 180)) {
        hover = false;
        hideDetails();
        render();
    }
    if (dragging)
        hideDetails();
}
LRESULT CALLBACK Overlay::procedure(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    auto self = reinterpret_cast<Overlay *>(GetWindowLongPtrW(w, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        self = static_cast<Overlay *>(reinterpret_cast<CREATESTRUCTW *>(lp)->lpCreateParams);
        SetWindowLongPtrW(w, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    if (!self)
        return DefWindowProcW(w, msg, wp, lp);
    switch (msg) {
    case WM_NCDESTROY:
        self->window = nullptr;
        SetWindowLongPtrW(w, GWLP_USERDATA, 0);
        break;
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_ERASEBKGND:
        return 1;
    case WM_TIMER:
        if (wp == 3) self->animatePosition(GetTickCount64());
        else if (wp == 2) {
            self->render();
            if (!self->animation.running(GetTickCount64()))
                KillTimer(w, 2);
        } else if (wp == 4) {
            self->render();
            if (!self->balanceAnimating) KillTimer(w, 4);
        } else
            self->tick();
        return 0;
    case WM_LBUTTONDOWN:
        { POINT pointer{}; GetCursorPos(&pointer); self->beginDrag(pointer); }
        SetCapture(w);
        return 0;
    case WM_MOUSEMOVE:
        if (self->dragging) {
            POINT p;
            GetCursorPos(&p);
            self->dragTo(p);
        }
        return 0;
    case WM_LBUTTONUP:
        { POINT pointer{}; GetCursorPos(&pointer); self->finishDrag(pointer); }
        ReleaseCapture();
        return 0;
    case WM_CAPTURECHANGED:
        self->finishDrag({}, true);
        return 0;
    case WM_RBUTTONUP:
    case WM_CONTEXTMENU:
        self->hideDetails();
        self->hover = false;
        self->render();
        PostMessageW(self->app->controller, SettingsMessage, reinterpret_cast<WPARAM>(self->monitor.handle),
                     self->kind == WidgetKind::DeepSeek ? 3 : self->kind == WidgetKind::Antigravity ? 6 : 0);
        return 0;
    case WM_DPICHANGED:
        self->monitor.dpi = HIWORD(wp);
        PostMessageW(w, WM_APP + 4, 0, 0);
        return 0;
    case WM_APP + 4:
        if (self->window) {
            self->position();
            self->render();
        }
        return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}
LRESULT CALLBACK Overlay::detailProcedure(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE)
        SetWindowLongPtrW(w, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW *>(lp)->lpCreateParams));
    auto self = reinterpret_cast<Overlay *>(GetWindowLongPtrW(w, GWLP_USERDATA));
    if (self && self->kind == WidgetKind::Codex && msg == WM_TIMER && wp == 1) {
        if (IsWindowVisible(w)) self->showDetails();
        else KillTimer(w, 1);
        return 0;
    }
    if (self && self->kind == WidgetKind::Codex && msg == WM_LBUTTONUP) {
        float d = self->monitor.dpi / 96.f;
        for (const auto &hit : self->codexCard.hits) if (hit.rect.Contains(GET_X_LPARAM(lp) / d, GET_Y_LPARAM(lp) / d)) {
            if (hit.action == 5) { self->hideDetails(); self->hover = false; }
            else if (hit.action == 3) {
                self->hideDetails();
                PostMessageW(self->app->controller, SettingsMessage, reinterpret_cast<WPARAM>(self->monitor.handle), 40);
            } else { quotaCardAction(self->codexCard, hit); self->showDetails(); }
            return 0;
        }
    }
    if(self&&self->kind==WidgetKind::Codex&&(msg==WM_MOUSEMOVE||msg==WM_MOUSELEAVE)){
        float d=self->monitor.dpi/96.f;
        if(msg==WM_MOUSEMOVE){TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,w,0};TrackMouseEvent(&track);}
        if(quotaCardHover(self->codexCard,msg==WM_MOUSELEAVE?-1:GET_X_LPARAM(lp)/d,msg==WM_MOUSELEAVE?-1:GET_Y_LPARAM(lp)/d))self->showDetails();
        return 0;
    }
    if (self && self->kind == WidgetKind::Codex && msg == WM_MOUSEWHEEL) {
        quotaCardScroll(self->codexCard,GET_WHEEL_DELTA_WPARAM(wp)<0?1:-1);
        self->showDetails(); return 0;
    }
    if (self && self->kind == WidgetKind::Antigravity && msg == WM_TIMER && wp == 1) {
        if (IsWindowVisible(w)) {
            self->showAntigravityDetails();
            if (!self->agyCard.todayTokens.running(GetTickCount64())) KillTimer(w, 1);
        } else {
            KillTimer(w, 1);
        }
        return 0;
    }
    if (self && self->kind == WidgetKind::Antigravity && msg == WM_LBUTTONUP) {
        float d = self->monitor.dpi / 96.f;
        float mx = GET_X_LPARAM(lp) / d, my = GET_Y_LPARAM(lp) / d;
        for (const auto &hit : self->agyCard.hits) {
            if (hit.rect.Contains(mx, my)) {
                if (hit.action == 1) {
                    self->hideDetails();
                    self->hover = false;
                } else if (hit.action == 2) {
                    self->agyCard.weeklyHistory = (hit.value != 0);
                    self->showAntigravityDetails();
                } else if (hit.action == 3) {
                    self->hideDetails();
                    self->hover = false;
                    PostMessageW(self->app->controller, SettingsMessage,
                                 reinterpret_cast<WPARAM>(self->monitor.handle), 60);
                }
                return 0;
            }
        }
    }
    if (self && self->kind == WidgetKind::Antigravity && (msg == WM_MOUSEMOVE || msg == WM_MOUSELEAVE)) {
        float d = self->monitor.dpi / 96.f;
        if (msg == WM_MOUSEMOVE) {
            TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, w, 0};
            TrackMouseEvent(&track);
        }
        if (antigravityCardHover(self->agyCard, msg == WM_MOUSELEAVE ? -1.f : GET_X_LPARAM(lp) / d,
                                 msg == WM_MOUSELEAVE ? -1.f : GET_Y_LPARAM(lp) / d)) {
            self->showAntigravityDetails();
        }
        return 0;
    }
    if (self && msg == WM_ERASEBKGND) return 1;
    if (self && msg == WM_PAINT) {
        PAINTSTRUCT paint{};
        HDC dc = BeginPaint(w, &paint);
        if (self->detailImage)
            BitBlt(dc, 0, 0, self->detailImage->width, self->detailImage->height, self->detailImage->dc, 0, 0, SRCCOPY);
        EndPaint(w, &paint);
        return 0;
    }
    if (self && (msg == WM_DWMCOMPOSITIONCHANGED || msg == WM_THEMECHANGED || msg == WM_SETTINGCHANGE)) {
        self->detailBackdrop = configureBackdrop(w, self->settings.darkAppearance);
        if (IsWindowVisible(w)) self->showDetails();
        return 0;
    }
    if (msg == WM_MOUSEWHEEL && self && self->kind == WidgetKind::DeepSeek) {
        self->detailPage = std::max(0, self->detailPage + (GET_WHEEL_DELTA_WPARAM(wp) < 0 ? 1 : -1));
        self->showDeepSeekDetails();
        return 0;
    }
    if (msg == WM_MOUSEMOVE && self && self->kind == WidgetKind::DeepSeek) {
        if (!self->detailsHoverTracked) {
            TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, w, 0};
            TrackMouseEvent(&track);
            self->detailsHoverTracked = true;
        }
        int cx = int(short(LOWORD(lp))), cy = int(short(HIWORD(lp)));
        float d = self->monitor.dpi / 96.f;
        int hover = -1;
        if (self->chartVisible && self->chartBarW > 0 && cy >= int(self->chartTopPx) - int(4 * d) &&
            cy <= int(self->chartBaselinePx) + int(4 * d)) {
            int h = int((cx - self->chartLeftPx) / (self->chartBarW + self->chartBarGap));
            if (h >= 0 && h < 24) {
                float bx = self->chartLeftPx + h * (self->chartBarW + self->chartBarGap);
                if (cx >= bx && cx < bx + self->chartBarW) hover = h;
            }
        }
        if (hover != self->chartHover) {
            self->chartHover = hover;
            self->showDeepSeekDetails();
        }
        return 0;
    }
    if (msg == WM_MOUSELEAVE && self && self->kind == WidgetKind::DeepSeek) {
        self->detailsHoverTracked = false;
        if (self->chartHover != -1) {
            self->chartHover = -1;
            self->showDeepSeekDetails();
        }
        return 0;
    }
    if (msg == WM_LBUTTONUP && self && self->kind == WidgetKind::DeepSeek && self->ddVisible) {
        float d = self->monitor.dpi / 96.f;
        int cx = int(short(LOWORD(lp))), cy = int(short(HIWORD(lp)));
        if (cx >= self->ddX && cx < self->ddX + self->ddW && cy >= self->ddY && cy < self->ddY + self->ddH) {
            self->keyMenuOpen = !self->keyMenuOpen;
            self->showDeepSeekDetails();
            return 0;
        }
        if (self->keyMenuOpen) {
            float menuY = self->ddY + self->ddH + 2 * d;
            int index = int((cy - menuY) / self->ddItemH);
            if (cy >= menuY && index >= 0 && index < self->ddCount) {
                self->app->deepSeekKeyFilter =
                    index == 0 ? std::string() : self->ddKeys[size_t(index - 1)];
                self->keyMenuOpen = 0;
                self->showDeepSeekDetails();
                return 0;
            }
            self->keyMenuOpen = 0;
            self->showDeepSeekDetails();
            return 0;
        }
        return 0;
    }
    if (msg == WM_MOUSEACTIVATE)
        return MA_NOACTIVATE;
    return DefWindowProcW(w, msg, wp, lp);
}
Application::Application(bool previewMode, bool test) : preview(previewMode), testing(test) {
    if(!testing&&!preview){try{hubConfig=HubSettings::load();hub.start(hubConfig,hubSecret(),dataDirectory());}catch(...){}}
    if (!testing && !preview) {
        try { quotaHistory.load(dataDirectory() / L"codex-quota-history.json"); } catch (...) {}
        try {auto archive=dataDirectory()/L"codex-restored-data.csv";if(fs::exists(archive))mergeQuotaHistory(quotaHistory,readAnalyticsCsv(archive).history);}catch(...){}
        try { antigravityHistory.load(dataDirectory() / L"antigravity-quota-history.json"); } catch (...) {}
        try { auto agyArchive = dataDirectory() / L"antigravity-restored-data.csv"; if (fs::exists(agyArchive)) mergeQuotaHistory(antigravityHistory, readAnalyticsCsv(agyArchive).history); } catch (...) {}
    }
    registerClass(L"CodexQuotaBar.Native.Controller", procedure);
    controller = CreateWindowExW(WS_EX_TOOLWINDOW, L"CodexQuotaBar.Native.Controller",
                                 L"Codex Quota Bar Native Controller", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr,
                                 GetModuleHandleW(nullptr), this);
    if (!controller)
        throw std::runtime_error("Cannot create controller");
    trayEnabled = !testing && !preview;
    addTrayIcon();
    if (!testing && !preview) {
        quitEvent = CreateEventW(nullptr, TRUE, FALSE, L"Local\\CodexQuotaBar.Quit");
        ResetEvent(quitEvent);
    }
    SetTimer(controller, 1, 500, nullptr);
    if (!testing && !preview) SetTimer(controller, 3, 100, nullptr);
    if (preview) {
        state.active = true;
        state.error.clear();
        state.updated = utcNow();
        state.q.hour = WindowQuota{68, utcNow() + 1800};
        state.q.week = WindowQuota{27, utcNow() + 86400};
        state.q.plan = "plus";
        rebuild();
    } else if (!testing) {
        worker = std::thread(&Application::runWorker, this);
        deepSeekWorker = std::thread(&Application::runDeepSeekWorker, this);
        antigravityWorker = std::thread(&Application::runAntigravityWorker, this);
        taskbarWorker = std::thread(&Application::runTaskbarWorker, this);
    }
}
Application::~Application() {
    popupUsageCancel = true;
    if (popupUsageTask.valid()) popupUsageTask.wait();
    antigravityPopupUsageCancel = true;
    if (antigravityPopupUsageTask.valid()) antigravityPopupUsageTask.wait();
    hub.stop();
    removeTrayIcon();
    stopping = true;
    *deepSeekSessionStop = true;
    *antigravitySessionStop = true;
    wake.notify_all();
    if (worker.joinable())
        worker.join();
    if (deepSeekWorker.joinable())
        deepSeekWorker.join();
    if (antigravityWorker.joinable())
        antigravityWorker.join();
    if (taskbarWorker.joinable())
        taskbarWorker.join();
    settingsWindow.reset();
    flushQuotaHistory(true);
    flushAntigravityHistory(true);
    overlays.clear();
    if (quitEvent)
        CloseHandle(quitEvent);
    if (controller) {
        MSG msg;
        while (PeekMessageW(&msg, controller, StateMessage, StateMessage, PM_REMOVE))
            delete reinterpret_cast<State *>(msg.lParam);
        while (PeekMessageW(&msg, controller, DeepSeekMessage, DeepSeekMessage, PM_REMOVE))
            delete reinterpret_cast<DeepSeekUpdate *>(msg.lParam);
        while (PeekMessageW(&msg, controller, AntigravityMessage, AntigravityMessage, PM_REMOVE))
            delete reinterpret_cast<AntigravityUpdate *>(msg.lParam);
        while (PeekMessageW(&msg, controller, TaskbarMessage, TaskbarMessage, PM_REMOVE))
            delete reinterpret_cast<TaskbarUpdate *>(msg.lParam);
        DestroyWindow(controller);
    }
}
void Application::stop() {
    removeTrayIcon();
    stopping = true;
    *deepSeekSessionStop = true;
    *antigravitySessionStop = true;
    wake.notify_all();
    PostQuitMessage(0);
}
void Application::addTrayIcon() {
    if (!trayEnabled || trayAdded || stopping || !controller) return;
    trayRetryAt = GetTickCount64() + 5000;
    NOTIFYICONDATAW icon{};
    icon.cbSize = sizeof(icon);
    icon.hWnd = controller;
    icon.uID = 1;
    icon.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP | NIF_SHOWTIP;
    icon.uCallbackMessage = TrayMessage;
    icon.hIcon = LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1));
    wcscpy_s(icon.szTip, L"Codex Quota Bar");
    trayAdded = notifyIcon(NIM_ADD, &icon) != FALSE;
    if (trayAdded) {
        icon.uVersion = NOTIFYICON_VERSION_4;
        notifyIcon(NIM_SETVERSION, &icon);
    }
}
void Application::removeTrayIcon() {
    if (!trayAdded) return;
    NOTIFYICONDATAW icon{};
    icon.cbSize = sizeof(icon);
    icon.hWnd = controller;
    icon.uID = 1;
    notifyIcon(NIM_DELETE, &icon);
    trayAdded = false;
}
void Application::showTrayMenu() {
    POINT point{};
    GetCursorPos(&point);
    // Keyboard invocation anchors to the icon, including the overflow panel.
    if (!(GetAsyncKeyState(VK_RBUTTON) & 0x8000)) {
        NOTIFYICONIDENTIFIER id{sizeof(id), controller, 1, {}};
        RECT bounds{};
        if (SUCCEEDED(Shell_NotifyIconGetRect(&id, &bounds))) point = {bounds.left, bounds.top};
    }
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    AppendMenuW(menu, MF_STRING, TraySettings, L"打开设置");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, TrayExit, L"退出 Codex Quota Bar");
    SetMenuDefaultItem(menu, TraySettings, FALSE);
    SetForegroundWindow(controller);
    UINT command = TrackPopupMenuEx(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON,
                                   point.x, point.y, controller, nullptr);
    DestroyMenu(menu);
    PostMessageW(controller, WM_NULL, 0, 0);
    if (command) SendMessageW(controller, WM_COMMAND, command, 0);
}
void Application::refresh() {
    {
        std::lock_guard<std::mutex> guard(mutex);
        refreshRequested = true;
        deepSeekRefreshRequested = true;
        antigravityRefreshRequested = true;
    }
    wake.notify_all();
}
void Application::saved(const Settings &value) {
    {
        std::lock_guard<std::mutex> guard(mutex);
        settings = value;
        *deepSeekSessionStop = true;
        *antigravitySessionStop = true;
        generation++;
        refreshRequested = true;
        deepSeekRefreshRequested = true;
        antigravityRefreshRequested = true;
    }
    wake.notify_all();
    state.interval = value.interval;
    taskbarSpaces.clear();
    deepseek = DeepSeekState{};
    antigravity = AntigravityState{};
    if (!testing) {
        std::error_code ec;
        auto stamp = fs::last_write_time(dataDirectory() / L"settings.json", ec);
        if (!ec) settingsWrite = stamp;
    }
    checkHarness(true);
    checkAntigravity(true);
}
void Application::checkSettingsFile() {
    if (testing)
        return;
    std::error_code ec;
    auto write = fs::last_write_time(dataDirectory() / L"settings.json", ec);
    if (!ec && write != settingsWrite) {
        settingsWrite = write;
        saved(Settings::load());
    }
}
void Application::rebuild() {
    if (!testing && !preview) fullscreenMonitor = foregroundFullscreenMonitor();
    for (auto &overlay : overlays) {
        auto found = std::find_if(widgetPositions.begin(), widgetPositions.end(), [&](auto &p) {
            return p.monitor == overlay->monitor.name && p.kind == overlay->kind;
        });
        int savedX = overlay->dragging ? int(overlay->origin.x) : overlay->x;
        for (auto &moving : overlays)
            if (moving.get() != overlay.get() && moving->dragging && moving->dragPeerOrigin &&
                moving->monitor.handle == overlay->monitor.handle)
                savedX = *moving->dragPeerOrigin;
        WidgetPosition p{overlay->monitor.name, overlay->kind, savedX};
        if (found == widgetPositions.end()) widgetPositions.push_back(p);
        else *found = p;
    }
    overlays.clear();
    for (auto &m : selectedMonitors(settings)) {
        if (state.active && settings.visibility(state.q).count())
            overlays.push_back(std::make_unique<Overlay>(this, m, settings, state));
        if (harnessActive)
            overlays.push_back(std::make_unique<Overlay>(this, m, settings, state, WidgetKind::DeepSeek));
        if (antigravityActive)
            overlays.push_back(std::make_unique<Overlay>(this, m, settings, state, WidgetKind::Antigravity));
    }
    for (auto &overlay : overlays)
        for (auto &p : widgetPositions)
            if (p.monitor == overlay->monitor.name && p.kind == overlay->kind) overlay->x = p.x;
    layoutWidgets();
}
void Application::updateFullscreenMonitor(HMONITOR monitor) {
    if (fullscreenMonitor == monitor) return;
    fullscreenMonitor = monitor;
    for (auto &overlay : overlays) {
        if (overlay->monitor.handle == monitor && overlay->dragging) {
            overlay->finishDrag({}, true);
            if (GetCapture() == overlay->window) ReleaseCapture();
            return; // finishDrag already laid out all widgets.
        }
    }
    if (!overlays.empty()) layoutWidgets();
}
void Application::layoutWidgets(Overlay *moving, bool animate) {
    for (auto &o : overlays) {
        o->measure();
        if (o->dragging) moving = o.get();
    }
    for (auto &monitor : selectedMonitors(settings)) {
        std::vector<Overlay *> group;
        for (auto &o : overlays) if (o->monitor.handle == monitor.handle) group.push_back(o.get());
        if (group.empty()) continue;
        RECT bar{};
        HWND host = group.front()->host;
        bool hasBar = host && GetWindowRect(host, &bar);
        RECT lane{monitor.bounds.left, group.front()->y, monitor.bounds.right,
                  group.front()->y + group.front()->layout.height};
        if (hasBar) {
            lane.left = std::max(bar.left, monitor.bounds.left);
            lane.right = std::min(bar.right, monitor.bounds.right);
            lane.top = bar.top; lane.bottom = bar.bottom;
        }
        int gap = std::max(1, 8 * monitor.dpi / 96);
        lane.left += gap; lane.right -= gap;
        std::vector<RECT> occupied;
        bool ready = !host || testing || preview;
        for (auto &space : taskbarSpaces)
            if (space.monitor == monitor.handle && space.host == host && hasBar && EqualRect(&space.bounds, &bar)) {
                occupied = space.occupied; ready = true; break;
            }
        bool avoid = group.front()->settings.avoidIcons;
        if (!avoid) { occupied.clear(); ready = true; }
        if (moving && moving->monitor.handle == monitor.handle) {
            auto dragX = freeTaskbarX(lane, moving->layout.width, moving->x, {}, 0);
            Overlay *peer = nullptr;
            if (moving->dragPeerOrigin)
                for (auto o : group) if (o != moving) peer = o;
            if (peer && dragX) {
                int anchor = *moving->dragPeerOrigin;
                RECT original{anchor, peer->y, anchor + peer->layout.width, peer->y + peer->layout.height};
                RECT dragged{*dragX, moving->y, *dragX + moving->layout.width, moving->y + moving->layout.height};
                RECT intersection{};
                bool overlaps = IntersectRect(&intersection, &dragged, &original);
                auto area = [](RECT r) { return int64_t(r.right - r.left) * (r.bottom - r.top); };
                bool swap = overlaps && area(intersection) * 2 >= area(original);
                std::optional<int> peerSlot, dropSlot;
                if (swap) {
                    bool peerGoesLeft = moving->origin.x < anchor;
                    int offset = (peerGoesLeft ? peer->layout.width : moving->layout.width) + gap;
                    int desiredLeft = peerGoesLeft ? anchor - offset : anchor;
                    // Reserve one contiguous slot so the two components stay adjacent.
                    if (auto left = freeTaskbarX(lane, moving->layout.width + peer->layout.width + gap,
                                                  desiredLeft, occupied, gap)) {
                        dropSlot = *left + (peerGoesLeft ? offset : 0);
                        peerSlot = *left + (peerGoesLeft ? 0 : offset);
                    }
                }
                peer->place(peerSlot.value_or(anchor), !ready, true);
                if (moving->dragging) {
                    moving->place(*dragX, !ready);
                } else if (dropSlot) {
                    moving->place(*dropSlot, !ready, true);
                } else {
                    // Pin the other component. Prefer the edge on the drop side,
                    // then search the rest of the taskbar for a valid slot.
                    occupied.push_back(original);
                    auto dropLane = lane;
                    int desired = *dragX;
                    if (overlaps) {
                        if (dragged.left + dragged.right <= original.left + original.right) {
                            desired = anchor - moving->layout.width - gap;
                            dropLane.right = std::min(dropLane.right, original.left - gap);
                        } else {
                            desired = original.right + gap;
                            dropLane.left = std::max(dropLane.left, original.right + gap);
                        }
                    }
                    auto slot = freeTaskbarX(dropLane, moving->layout.width, desired, occupied, gap);
                    if (!slot) slot = freeTaskbarX(lane, moving->layout.width, desired, occupied, gap);
                    moving->place(slot.value_or(moving->origin.x), !ready || !slot, true);
                }
            } else {
                auto slot = moving->dragging ? dragX :
                    freeTaskbarX(lane, moving->layout.width, moving->x, occupied, gap);
                moving->place(slot.value_or(moving->origin.x), !ready || !slot, animate);
            }
        } else if (!avoid) {
            for (auto o : group) o->place(o->x, false, animate);
        } else {
            std::vector<int> widths, desired;
            for (auto o : group) { widths.push_back(o->layout.width); desired.push_back(o->x); }
            auto arranged = arrangeTaskbarWidgets(lane, widths, desired, occupied, gap);
            for (size_t i = 0; i < group.size(); ++i)
                group[i]->place(arranged[i].value_or(group[i]->x), !ready || !arranged[i], animate);
        }
    }
}
void Application::checkTaskbars() {
    for (auto &o : overlays)
        if (!IsWindow(o->window) || (o->host != taskbarProbe(o->monitor.handle) && GetPropW(o->window, L"QuotaRejectedHost") != taskbarProbe(o->monitor.handle))) {
            // Explorer can destroy the child windows or replace the taskbar.
            rebuild();
            return;
        }
    layoutWidgets();
    for (auto &o : overlays) o->ensureLayer();
}
void Application::runTaskbarWorker() {
    auto initialized = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    int seen = -1;
    while (!stopping) {
        Settings cfg;
        { std::lock_guard<std::mutex> lock(mutex); cfg = settings; seen = generation; }
        if (cfg.avoidIcons) {
            auto update = std::make_unique<TaskbarUpdate>();
            update->generation = seen;
            for (auto &monitor : selectedMonitors(cfg)) {
                if (stopping) break;
                update->spaces.push_back(readTaskbarSpace(monitor, stopping));
            }
            if (!stopping && PostMessageW(controller, TaskbarMessage, 0, reinterpret_cast<LPARAM>(update.get())))
                update.release();
        }
        std::unique_lock<std::mutex> lock(mutex);
        wake.wait_for(lock, std::chrono::milliseconds(1500), [&] { return stopping || seen != generation; });
    }
    if (SUCCEEDED(initialized)) CoUninitialize();
}
void Application::apply(const State &value) {
    hub.observe(value);
    quotaHistory.observe(value);
    bool layoutChanged = value.active != state.active ||
                         settings.visibility(value.q) != settings.visibility(state.q);
    bool previewChanged = settingsWindow &&
                          settingsWindow->draft.visibility(value.q) != settingsWindow->draft.visibility(state.q);
    state = value;
    if (settingsWindow) {
        if (settingsWindow->page == 4) InvalidateRect(settingsWindow->content, nullptr, FALSE);
        if (settingsWindow->quotaPopup && settingsWindow->quotaPopup->window)
            InvalidateRect(settingsWindow->quotaPopup->window, nullptr, FALSE);
    }
    if (layoutChanged)
        rebuild();
    else
        for (auto &o : overlays)
            o->update(state);
    if (previewChanged)
        settingsWindow->styleChanged();
}
void Application::showSettings(HMONITOR m) {
    if (settingsWindow && settingsWindow->closing)
        settingsWindow.reset();
    if (!settingsWindow)
        settingsWindow = std::make_unique<SettingsWindow>(this, m);
    settingsWindow->reveal(m);
}
void Application::runWorker() {
    State current;
    std::unique_ptr<Rpc> rpc;
    bool active = false;
    int failures = 0, seenGeneration = -1;
    ULONGLONG next = 0, lastWatch = 0;
    Settings cfg;
    auto emit = [&] {
        auto copy = new State(current);
        if (!PostMessageW(controller, StateMessage, 0, reinterpret_cast<LPARAM>(copy)))
            delete copy;
    };
    while (!stopping) {
        auto now = GetTickCount64();
        bool force = false;
        {
            std::lock_guard<std::mutex> guard(mutex);
            if (seenGeneration != generation) {
                if (cfg.codexPath != settings.codexPath)
                    rpc.reset();
                cfg = settings;
                seenGeneration = generation;
                current.interval = cfg.interval;
                next = 0;
            }
            force = refreshRequested;
            refreshRequested = false;
        }
        if (now - lastWatch >= 2000 || !lastWatch) {
            lastWatch = now;
            bool running = desktopProbe();
            if (running != active) {
                active = running;
                rpc.reset();
                failures = 0;
                next = 0;
                current = State{};
                current.active = active;
                current.interval = cfg.interval;
                emit();
            }
        }
        if (active && (now >= next || force)) {
            try {
                if (!rpc)
                    rpc = std::make_unique<Rpc>(
                        fakeRpc ? executable() : findCodex(cfg.codexPath), &stopping,
                        [&](Quotas q) {
                            current.q = q;
                            current.error.clear();
                            current.updated = utcNow();
                            emit();
                        },
                        fakeRpc, [&] { return !desktopProbe(); });
                current.q = rpc->read();
                current.updated = utcNow();
                current.error.clear();
                failures = 0;
                next = GetTickCount64() + cfg.interval * 1000;
                emit();
            } catch (const std::exception &) {
                rpc.reset();
                if (stopping)
                    break;
                current.error = L"读取失败，请检查 Codex 路径、网络和登录状态";
                failures = std::min(failures + 1, 6);
                next =
                    GetTickCount64() + int(std::min(300., cfg.interval * std::pow(2., failures - 1))) * 1000;
                emit();
            }
        }
        if (rpc) {
            try {
                rpc->poll();
            } catch (...) {
                rpc.reset();
                next = 0;
            }
        }
        std::unique_lock<std::mutex> lock(mutex);
        wake.wait_for(lock, std::chrono::milliseconds(100),
                      [&] { return stopping || refreshRequested || seenGeneration != generation; });
    }
    rpc.reset();
}
LRESULT CALLBACK Application::procedure(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    auto self = reinterpret_cast<Application *>(GetWindowLongPtrW(w, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        self = static_cast<Application *>(reinterpret_cast<CREATESTRUCTW *>(lp)->lpCreateParams);
        SetWindowLongPtrW(w, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    if (!self)
        return DefWindowProcW(w, msg, wp, lp);
    if (msg == self->taskbarCreatedMessage && msg != 0) {
        self->trayAdded = false;
        self->addTrayIcon();
        return 0;
    }
    switch (msg) {
    case TrayMessage:
        // v4 emits WM_CONTEXTMENU for mouse and keyboard invocation. Handling
        // WM_RBUTTONUP as well can reopen the menu after the first one closes.
        if (LOWORD(lp) == WM_CONTEXTMENU)
            self->showTrayMenu();
        else if (LOWORD(lp) == NIN_SELECT || LOWORD(lp) == NIN_KEYSELECT || LOWORD(lp) == WM_LBUTTONDBLCLK)
            self->showSettings();
        return 0;
    case WM_COMMAND:
        if (LOWORD(wp) == TraySettings) self->showSettings();
        else if (LOWORD(wp) == TrayExit) self->stop();
        return 0;
    case TaskbarMessage: {
        std::unique_ptr<TaskbarUpdate> update(reinterpret_cast<TaskbarUpdate *>(lp));
        if (!self->stopping && update->generation == self->generation && self->settings.avoidIcons) {
            self->taskbarSpaces = std::move(update->spaces);
            self->checkTaskbars();
        }
        return 0;
    }
    case DeepSeekMessage: {
        std::unique_ptr<DeepSeekUpdate> update(reinterpret_cast<DeepSeekUpdate *>(lp));
        if (!self->stopping) self->applyDeepSeek(*update);
        return 0;
    }
    case AntigravityMessage: {
        std::unique_ptr<AntigravityUpdate> update(reinterpret_cast<AntigravityUpdate *>(lp));
        if (!self->stopping) self->applyAntigravity(*update);
        return 0;
    }
    case WM_APP + 10:
        if (self->settingsWindow && self->settingsWindow->closing)
            self->settingsWindow.reset();
        return 0;
    case StateMessage: {
        std::unique_ptr<State> state(reinterpret_cast<State *>(lp));
        if (!self->stopping)
            self->apply(*state);
        return 0;
    }
    case SettingsMessage:
        self->showSettings(reinterpret_cast<HMONITOR>(wp));
        if (self->settingsWindow) {
            if (lp == 40) {
                self->settingsWindow->codexTab = 0;
                self->settingsWindow->selectPage(4);
            } else if (lp == 60) {
                self->settingsWindow->antigravityTab = 0;
                self->settingsWindow->selectPage(6);
            } else if (lp == 0 || lp == 3 || lp == 4 || lp == 6) {
                self->settingsWindow->selectPage(int(lp));
            }
        }
        return 0;
    case RebuildMessage:
        self->rebuild();
        return 0;
    case WM_TIMER:
        if (wp == 3) {
            if (!self->overlays.empty())
                self->updateFullscreenMonitor(foregroundFullscreenMonitor());
            return 0;
        }
        if (!self->trayAdded && GetTickCount64() >= self->trayRetryAt) self->addTrayIcon();
        if (self->quitEvent && WaitForSingleObject(self->quitEvent, 0) == WAIT_OBJECT_0) {
            self->stop();
            return 0;
        }
        self->pollPopupUsage();
        self->pollAntigravityPopupUsage();
        for (const auto &overlay : self->overlays) {
            if (overlay->kind == WidgetKind::Codex && IsWindowVisible(overlay->details)) self->refreshPopupUsage();
            if (overlay->kind == WidgetKind::Antigravity && IsWindowVisible(overlay->details)) self->refreshAntigravityPopupUsage();
        }
        self->checkSettingsFile();
        self->flushQuotaHistory();
        self->flushAntigravityHistory();
        self->checkHarness();
        self->checkAntigravity();
        self->checkTaskbars();
        return 0;
    case WM_DISPLAYCHANGE:
    case WM_SETTINGCHANGE:
        self->rebuild();
        if (self->settingsWindow)
            SendMessageW(self->settingsWindow->window, WM_SETTINGCHANGE, wp, lp);
        return 0;
    case WM_CLOSE:
        self->stop();
        return 0;
    }
    return DefWindowProcW(w, msg, wp, lp);
}
} // namespace quota
