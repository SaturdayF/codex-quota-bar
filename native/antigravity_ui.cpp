#include "app.hpp"
namespace quota {
static int roundPct(const std::optional<AntigravityBucket> &b) {
    return b ? int(std::clamp(std::round(b->remaining), 0.0, 100.0)) : -1;
}

static std::wstring pctText(int pct, bool withPercent = true) {
    if (pct < 0) return L"--";
    return std::to_wstring(pct) + (withPercent ? L"%" : L"");
}

static Color agyColor(int pct, Color normal, Color muted) {
    if (pct < 0) return muted;
    if (pct <= 20) return Color(255, 245, 158, 11);
    return normal;
}

static void drawRing(Graphics &g, float cx, float cy, float radius, float thickness, int pct, Color color,
                     Color track) {
    RectF box(cx - radius, cy - radius, radius * 2.f, radius * 2.f);
    Pen bg(track, thickness);
    g.DrawEllipse(&bg, box);
    if (pct <= 0) return;
    Pen fg(color, thickness);
    fg.SetStartCap(LineCapRound);
    fg.SetEndCap(LineCapRound);
    float sweep = std::clamp(pct, 0, 100) * 3.6f;
    g.DrawArc(&fg, box, -90.f, sweep);
}

Layout antigravityLayout(const AntigravityState &state, const Settings &settings, int dpi, int available) {
    (void)state;
    double scale = std::min(settings.antigravityScale * dpi / 96., std::max(8, available - 2) / 32.);
    int height = std::max(1, int(32 * scale));
    float d = height / 32.f;
    int idx = antigravityStyleIndex(settings.antigravityStyle);
    float baseWidth = 114.f;
    if (idx == 0) baseWidth = 118.f;      // Style A: dual-group 2-row + micro bar
    else if (idx == 1) baseWidth = 68.f;  // Style B: dual concentric rings
    else if (idx == 2) baseWidth = 152.f; // Style C: quad mini rings
    else if (idx == 3) baseWidth = 136.f; // Style D: dual pills + dual bars
    else if (idx == 4) baseWidth = 104.f; // Style E: compact 2x2 matrix
    return {std::max(1, int(std::ceil(baseWidth * d))), height, RectF()};
}

void paintAntigravity(Surface &image, const AntigravityState &state, const Settings &settings, bool hover) {
    Graphics g(image.bitmap.get());
    g.Clear(Color(1, 0, 0, 0));
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    bool light = lightTheme();
    float d = image.height / 32.f;
    bool darkInk = settings.backgroundOpacity >= 52 ? !settings.darkAppearance : light;
    Color ink = darkInk ? vibrancy::deep : vibrancy::ink;
    Color muted = darkInk ? Color(255, 85, 85, 90) : vibrancy::secondary;
    Color sep = darkInk ? Color(48, 0, 0, 0) : Color(52, 255, 255, 255);
    Color track = darkInk ? Color(42, 0, 0, 0) : Color(46, 255, 255, 255);

    Color gemHourBase = darkInk ? Color(255, 22, 163, 74) : Color(255, 74, 222, 128);
    Color gemWeekBase = darkInk ? Color(255, 13, 148, 136) : Color(255, 45, 212, 191);
    Color cldHourBase = darkInk ? Color(255, 37, 99, 235) : Color(255, 96, 165, 250);
    Color cldWeekBase = darkInk ? Color(255, 79, 70, 229) : Color(255, 167, 139, 250);

    drawWidgetBackground(g, RectF(0, 0, float(image.width), float(image.height)), settings, light, hover);

    const auto *gem = state.gemini();
    const auto *cld = state.thirdParty();
    int gh = gem ? roundPct(gem->hour) : -1;
    int gw = gem ? roundPct(gem->week) : -1;
    int ch = cld ? roundPct(cld->hour) : -1;
    int cw = cld ? roundPct(cld->week) : -1;

    Color ghCol = agyColor(gh, gemHourBase, muted);
    Color gwCol = agyColor(gw, gemWeekBase, muted);
    Color chCol = agyColor(ch, cldHourBase, muted);
    Color cwCol = agyColor(cw, cldWeekBase, muted);

    int idx = antigravityStyleIndex(settings.antigravityStyle);
    float w = float(image.width);
    float h = float(image.height);

    if (idx == 0) {
        // Style A: dual-group 2-row + weekly micro progress bar (no AG badge)
        auto drawCol = [&](float x, float colW, const wchar_t *tag, int hourPct, int weekPct, Color tagCol,
                           Color weekCol) {
            drawUiText(g, tag, RectF(x, 1.5f * d, 12 * d, 14 * d), 10.5f * d, tagCol, true);
            drawUiText(g, pctText(hourPct), RectF(x + 11 * d, 1.0f * d, colW - 11 * d, 15 * d), 11.5f * d,
                       hourPct < 0 ? muted : ink, true);
            float barY = 21.5f * d;
            float barW = 20.f * d;
            float barH = 3.2f * d;
            fillRound(g, RectF(x, barY, barW, barH), barH / 2.f, track);
            if (weekPct > 0) {
                float fillW = std::max(barH, barW * std::clamp(weekPct, 0, 100) / 100.f);
                fillRound(g, RectF(x, barY, fillW, barH), barH / 2.f, weekCol);
            }
            drawUiText(g, pctText(weekPct), RectF(x + barW + 3 * d, 16.5f * d, colW - barW - 3 * d, 14 * d),
                       9.5f * d, muted, false);
        };
        float pad = 6 * d;
        float mid = w / 2.f;
        drawCol(pad, mid - pad - 3 * d, L"G", gh, gw, gemHourBase, gwCol);
        Pen div(sep, std::max(1.f, d));
        g.DrawLine(&div, mid, 6 * d, mid, h - 6 * d);
        drawCol(mid + 5 * d, w - mid - pad - 5 * d, L"C", ch, cw, cldHourBase, cwCol);
    } else if (idx == 1) {
        // Style B: dual concentric rings (outer = 5h, inner = weekly, center = G / C)
        auto drawConcentric = [&](float cx, int outerPct, int innerPct, Color outerCol, Color innerCol,
                                  const wchar_t *letter) {
            drawRing(g, cx, h / 2.f, 11.8f * d, 2.5f * d, outerPct, outerCol, track);
            drawRing(g, cx, h / 2.f, 7.8f * d, 2.2f * d, innerPct, innerCol, track);
            drawUiText(g, letter, RectF(cx - 8 * d, h / 2.f - 7 * d, 16 * d, 14 * d), 8.5f * d, ink, true, true);
        };
        drawConcentric(w * 0.28f, gh, gw, ghCol, gwCol, L"G");
        drawConcentric(w * 0.72f, ch, cw, chCol, cwCol, L"C");
    } else if (idx == 2) {
        // Style C: quad mini rings grouped by G | C
        auto drawMini = [&](float cx, int pct, Color col) {
            drawRing(g, cx, h / 2.f, 10.6f * d, 2.3f * d, pct, col, track);
            drawUiText(g, pctText(pct, false), RectF(cx - 11 * d, h / 2.f - 7 * d, 22 * d, 14 * d),
                       (pct >= 100 ? 7.2f : 8.2f) * d, pct < 0 ? muted : ink, true, true);
        };
        float pad = 6 * d;
        drawUiText(g, L"G", RectF(pad, h / 2.f - 7 * d, 11 * d, 14 * d), 10 * d, gemHourBase, true);
        drawMini(pad + 23 * d, gh, ghCol);
        drawMini(pad + 48 * d, gw, gwCol);
        float mid = w / 2.f;
        Pen div(sep, std::max(1.f, d));
        g.DrawLine(&div, mid, 6 * d, mid, h - 6 * d);
        drawUiText(g, L"C", RectF(mid + 5 * d, h / 2.f - 7 * d, 11 * d, 14 * d), 10 * d, cldHourBase, true);
        drawMini(mid + 28 * d, ch, chCol);
        drawMini(mid + 53 * d, cw, cwCol);
    } else if (idx == 3) {
        // Style D: dual-group dual horizontal bars (transparent, no pill background)
        auto drawBars = [&](float x, float groupW, const wchar_t *tag, int hourPct, int weekPct, Color tagCol,
                            Color hourCol, Color weekCol) {
            drawUiText(g, tag, RectF(x + 2 * d, h / 2.f - 7 * d, 11 * d, 14 * d), 10 * d, tagCol, true);
            float bx = x + 13 * d;
            float bw = 24 * d;
            // Top bar (5h)
            fillRound(g, RectF(bx, 8.5f * d, bw, 4.0f * d), 2 * d, track);
            if (hourPct > 0)
                fillRound(g, RectF(bx, 8.5f * d, std::max(4 * d, bw * std::clamp(hourPct, 0, 100) / 100.f), 4.0f * d),
                          2 * d, hourCol);
            drawUiText(g, pctText(hourPct, false), RectF(bx + bw + 3 * d, 4 * d, groupW - (bx - x) - bw - 3 * d, 12 * d),
                       9.5f * d, hourPct < 0 ? muted : ink, true);
            // Bottom bar (weekly)
            fillRound(g, RectF(bx, 19.5f * d, bw, 3.0f * d), 1.5f * d, track);
            if (weekPct > 0)
                fillRound(g, RectF(bx, 19.5f * d, std::max(3 * d, bw * std::clamp(weekPct, 0, 100) / 100.f), 3.0f * d),
                          1.5f * d, weekCol);
            drawUiText(g, pctText(weekPct, false),
                       RectF(bx + bw + 3 * d, 15.5f * d, groupW - (bx - x) - bw - 3 * d, 12 * d), 9.0f * d, muted, false);
        };
        float pad = 4 * d;
        float gap = 6 * d;
        float colW = (w - pad * 2 - gap) / 2.f;
        drawBars(pad, colW, L"G", gh, gw, gemHourBase, ghCol, gwCol);
        drawBars(pad + colW + gap, colW, L"C", ch, cw, cldHourBase, chCol, cwCol);
    } else {
        // Style E: compact 2x2 pure-number matrix
        auto drawCell = [&](float x, float cwCell, int hourPct, int weekPct, Color dotCol, const wchar_t *sub) {
            SolidBrush dot(dotCol);
            g.FillEllipse(&dot, x, 7.5f * d, 5 * d, 5 * d);
            std::wstring top = pctText(hourPct, false) + L"/" + pctText(weekPct, false);
            drawUiText(g, top, RectF(x + 7 * d, 2 * d, cwCell - 7 * d, 15 * d), 10.5f * d,
                       hourPct < 0 && weekPct < 0 ? muted : ink, true);
            drawUiText(g, sub, RectF(x + 7 * d, 17 * d, cwCell - 7 * d, 13 * d), 9.0f * d, muted, false);
        };
        float pad = 5 * d;
        float half = (w - pad * 2) / 2.f;
        drawCell(pad, half, gh, gw, ghCol, L"G 5h/W");
        drawCell(pad + half + 2 * d, half, ch, cw, chCol, L"C 5h/W");
    }
}

void Overlay::showAntigravityDetails(const fs::path &capture) {
    const auto &data = app->antigravity;
    float d = monitor.dpi / 96.f;
    int width = std::min(int(360 * d), int(monitor.work.right - monitor.work.left));
    int64_t now = utcNow();

    // Calculate dynamic height based on groups and visible reset lines
    float contentH = 66.f; // header
    int groupCount = data.groups.empty() ? 2 : int(data.groups.size());
    for (int gi = 0; gi < groupCount; ++gi) {
        if (gi > 0) contentH += 14.f; // divider
        contentH += 26.f;            // group title
        const AntigravityGroup *grp = gi < int(data.groups.size()) ? &data.groups[gi] : nullptr;
        auto addRowH = [&](const std::optional<AntigravityBucket> &b) {
            bool hasReset = b && !antigravityResetLabel(b->resets, now).empty();
            contentH += hasReset ? 44.f : 28.f;
        };
        if (grp) {
            if (grp->week) addRowH(grp->week);
            if (grp->hour) addRowH(grp->hour);
        } else {
            contentH += 56.f;
        }
    }
    if (!data.error.empty()) contentH += 28.f;
    contentH += 16.f;

    int height = std::min(int(std::ceil(contentH * d)), int(monitor.work.bottom - monitor.work.top) - int(12 * d));
    int left = std::clamp<LONG>(x, monitor.work.left, std::max(monitor.work.left, monitor.work.right - width));
    int top = std::max(int(monitor.work.top), y - height - int(12 * d));
    bool simulated = app->testing || app->preview || !capture.empty();
    if (simulated && !detailFrost) detailFrost = previewFrost(width, height);
    detailBackdrop = configureBackdrop(details, settings.darkAppearance);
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
        float w = width / d;
        bool dark = settings.darkAppearance;
        Color ink = colors.ink;
        Color muted = colors.secondary;
        Color green = dark ? Color(255, 74, 222, 128) : Color(255, 22, 163, 74);
        Color track = dark ? Color(48, 255, 255, 255) : Color(38, 0, 0, 0);

        drawHeading(g, L"Antigravity Usage", RectF(20, 14, w - 120, 28), 18, ink);
        std::wstring stamp = data.updated ? timeLabel(data.updated, false) : L"未读取";
        float sw = uiTextWidth(g, stamp, 12, false);
        drawUiText(g, stamp, RectF(w - 20 - sw, 19, sw + 2, 20), 12, muted, false);

        Pen sep(colors.border, 1);
        g.DrawLine(&sep, 20.f, 50.f, w - 20.f, 50.f);

        float yy = 60.f;
        auto drawBucket = [&](const wchar_t *label, const std::optional<AntigravityBucket> &b) {
            int pct = roundPct(b);
            std::wstring reset = b ? antigravityResetLabel(b->resets, now) : L"";
            drawUiText(g, label, RectF(20, yy, w - 150, 20), 13.5f, muted, false);
            std::wstring pctStr = pct >= 0 ? (std::to_wstring(pct) + L"% left") : L"--";
            float pw = uiTextWidth(g, pctStr, 13.5f, false);
            drawUiText(g, pctStr, RectF(w - 48 - pw, yy, pw + 2, 20), 13.5f, muted, false);
            drawRing(g, w - 30.f, yy + 10.f, 8.5f, 2.3f, pct, agyColor(pct, green, muted), track);
            if (!reset.empty()) {
                drawUiText(g, L"Resets in " + reset, RectF(20, yy + 19, w - 80, 18), 12.f, muted, false);
                yy += 44.f;
            } else {
                yy += 28.f;
            }
        };

        auto drawGroup = [&](const std::wstring &title, const AntigravityGroup *grp, bool divider) {
            if (divider) {
                g.DrawLine(&sep, 20.f, yy, w - 20.f, yy);
                yy += 12.f;
            }
            drawUiText(g, title, RectF(20, yy, w - 40, 22), 14.5f, ink, true);
            yy += 26.f;
            drawBucket(L"Weekly limit", grp ? grp->week : std::nullopt);
            drawBucket(L"5h limit", grp ? grp->hour : std::nullopt);
        };

        if (data.groups.empty()) {
            drawGroup(L"Gemini Models", nullptr, false);
            drawGroup(L"Claude and GPT models", nullptr, true);
        } else {
            for (size_t i = 0; i < data.groups.size(); ++i) {
                drawGroup(wide(data.groups[i].name), &data.groups[i], i > 0);
            }
        }
        if (!data.error.empty()) {
            drawUiText(g, data.error, RectF(20, yy + 2, w - 40, 20), 12.f, colors.warning, false);
        }
    }
    if (!capture.empty()) image.save(capture);
    presentDetails(std::move(rendered), left, top);
}

void Application::refreshAntigravity() {
    {
        std::lock_guard<std::mutex> lock(mutex);
        antigravityRefreshRequested = true;
    }
    wake.notify_all();
}

void Application::checkAntigravity(bool force) {
    bool active = settings.antigravityAlwaysShow || (settings.antigravityEnabled && antigravityProcessProbe());
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (active == antigravityActive && !force) return;
        *antigravitySessionStop = true;
        antigravitySessionStop = std::make_shared<std::atomic<bool>>(!active);
        antigravityActive = active;
        ++antigravitySession;
        antigravityRefreshRequested = active;
    }
    antigravity = AntigravityState{};
    wake.notify_all();
    rebuild();
}

void Application::applyAntigravity(const AntigravityUpdate &update) {
    if (update.generation != generation || update.session != antigravitySession || !antigravityActive) return;
    antigravity = update.state;
    layoutWidgets();
    for (auto &overlay : overlays)
        if (overlay->kind == WidgetKind::Antigravity) {
            overlay->render();
            if (IsWindowVisible(overlay->details)) overlay->showAntigravityDetails();
        }
}

void Application::runAntigravityWorker() {
    int seen = -1, session = -1, failures = 0;
    Settings cfg;
    AntigravityState previous;
    ULONGLONG next = 0;
    auto emit = [&](const AntigravityState &value) {
        auto update = new AntigravityUpdate{seen, value, session};
        if (!PostMessageW(controller, AntigravityMessage, 0, reinterpret_cast<LPARAM>(update))) delete update;
    };
    while (!stopping) {
        bool force = false;
        bool active = false;
        std::shared_ptr<std::atomic<bool>> cancel;
        {
            std::lock_guard<std::mutex> lock(mutex);
            if (seen != generation || session != antigravitySession) {
                cfg = settings;
                seen = generation;
                session = antigravitySession;
                next = 0;
                failures = 0;
                previous = AntigravityState{};
            }
            active = antigravityActive;
            cancel = antigravitySessionStop;
            force = antigravityRefreshRequested;
            antigravityRefreshRequested = false;
        }
        if (active && !*cancel && (force || GetTickCount64() >= next)) {
            AntigravityState current;
            try {
                current = antigravityProbe(cfg.antigravityPath, *cancel);
            } catch (...) {
                current.error = L"Antigravity 读取失败";
            }
            if (stopping) break;
            if (*cancel) continue;
            if (!current.available && previous.available) {
                // Retain last known numbers while surfacing the latest error in details.
                current.groups = previous.groups;
                current.updated = previous.updated;
            }
            previous = current;
            emit(current);
            bool ok = current.error.empty() && current.available;
            failures = ok ? 0 : std::min(4, failures + 1);
            next = GetTickCount64() +
                   std::min<ULONGLONG>(600000, ULONGLONG(cfg.antigravityInterval) * 1000 * (1ULL << std::max(0, failures - 1)));
        }
        std::unique_lock<std::mutex> lock(mutex);
        wake.wait_for(lock, std::chrono::milliseconds(250), [&] {
            return stopping || antigravityRefreshRequested || seen != generation || session != antigravitySession;
        });
    }
}
} // namespace quota
