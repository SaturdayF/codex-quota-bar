#include "app.hpp"
#include <commdlg.h>

namespace quota {
namespace {

int roundPct(const std::optional<AntigravityBucket> &b) {
    return b ? int(std::clamp(std::round(b->remaining), 0.0, 100.0)) : -1;
}

std::wstring pctText(int pct, bool withPercent = true) {
    if (pct < 0) return L"--";
    return std::to_wstring(pct) + (withPercent ? L"%" : L"");
}

Color agyColor(int pct, Color normal, Color muted) {
    if (pct < 0) return muted;
    if (pct <= 20) return Color(255, 245, 158, 11);
    return normal;
}

void drawRing(Graphics &g, float cx, float cy, float radius, float thickness, int pct, Color color, Color track) {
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

std::wstring exactCommaTokens(int64_t count) {
    auto value = std::to_wstring(std::max<int64_t>(0, count));
    for (int i = int(value.size()) - 3; i > 0; i -= 3)
        value.insert(size_t(i), L",");
    return value;
}

std::wstring formatPercent1(double pct) {
    std::wostringstream s;
    s << std::fixed << std::setprecision(1) << std::clamp(pct, 0.0, 100.0) << L"%";
    return s.str();
}

std::wstring projectDisplayName(const std::string &path) {
    if (path.empty()) return L"未关联工作区";
    auto p = fs::path(wide(path)).lexically_normal();
    auto name = p.filename().wstring();
    return name.empty() ? p.wstring() : name;
}

void drawRightAligned(Graphics &g, const std::wstring &text, RectF area, float size, Color c, bool bold = false) {
    float tw = uiTextWidth(g, text, size, bold);
    float x = std::max(area.X, area.GetRight() - tw - 2.f);
    drawUiText(g, text, RectF(x, area.Y, area.GetRight() - x + 2.f, area.Height), size, c, bold);
}

void drawHLine(Graphics &g, const GlassPalette &c, float x1, float x2, float y) {
    Pen p(c.border, 1.f);
    g.DrawLine(&p, x1, y, x2, y);
}

void drawSubGlassCard(Graphics &g, RectF bounds, const GlassPalette &colors, float radius = 10.f) {
    bool dark = colors.ink.GetR() > 128;
    Color fill = dark ? Color(32, 255, 255, 255) : Color(102, 255, 255, 255);
    GraphicsPath shape;
    roundPath(shape, bounds, radius);
    SolidBrush bg(fill);
    g.FillPath(&bg, &shape);
    Pen edge(colors.border, 1.f);
    g.DrawPath(&edge, &shape);
}

void drawPillButton(Graphics &g, RectF r, const std::wstring &label, const GlassPalette &c,
                    bool selected = false, bool hovered = false, float size = 12.f) {
    Color fill = selected ? c.active : (hovered ? Color(BYTE(std::min(255, c.hover.GetA() + 18)), c.hover.GetR(), c.hover.GetG(), c.hover.GetB()) : c.hover);
    fillRound(g, r, 6.5f, fill);
    if (selected) {
        GraphicsPath p;
        roundPath(p, r, 6.5f);
        Pen edge(c.border, 1.f);
        g.DrawPath(&edge, &p);
    }
    drawUiText(g, label, r, size, c.ink, selected, true);
}

void drawActionGlassBtn(Graphics &g, RectF bounds, const std::wstring &label, const GlassPalette &colors,
                        bool hot = false, bool disabled = false, float size = 12.f) {
    bool dark = colors.ink.GetR() > 128;
    BYTE opacity = disabled ? 24 : (hot ? 105 : 68);
    Color fill = dark ? Color(BYTE(opacity / 2), 255, 255, 255) : Color(opacity, 255, 255, 255);
    GraphicsPath shape;
    roundPath(shape, bounds, 8.f);
    SolidBrush surface(fill);
    g.FillPath(&surface, &shape);
    LinearGradientBrush rim(PointF(bounds.X, bounds.Y), PointF(bounds.X, bounds.GetBottom()),
                            Color(dark ? 65 : 145, 255, 255, 255), colors.border);
    Pen edge(&rim, 1.f);
    g.DrawPath(&edge, &shape);
    drawUiText(g, label, bounds, size, disabled ? colors.muted : colors.ink, false, true);
}

// 平滑曲线 + 可选底部渐变填充，用于方案二双组 Token 对比曲线
void drawSmoothAreaCurve(Graphics &g, const std::vector<PointF> &samples, Color color,
                         float width = 2.2f, bool fillUnder = false, float bottomY = 0.f) {
    std::vector<PointF> points;
    for (const auto &p : samples) {
        if (points.empty() || p.X > points.back().X) points.push_back(p);
        else if (p.X == points.back().X) points.back() = p;
    }
    if (points.empty()) return;
    if (points.size() == 1) {
        SolidBrush dot(color);
        g.FillEllipse(&dot, points[0].X - 2.f, points[0].Y - 2.f, 4.f, 4.f);
        return;
    }
    std::vector<float> slope(points.size() - 1), tangent(points.size());
    for (size_t i = 0; i < slope.size(); ++i)
        slope[i] = (points[i + 1].Y - points[i].Y) / (points[i + 1].X - points[i].X);
    tangent.front() = slope.front();
    tangent.back() = slope.back();
    for (size_t i = 1; i + 1 < points.size(); ++i)
        tangent[i] = slope[i - 1] * slope[i] <= 0 ? 0 : 2 * slope[i - 1] * slope[i] / (slope[i - 1] + slope[i]);
    for (size_t i = 0; i < slope.size(); ++i) {
        if (slope[i] == 0) { tangent[i] = tangent[i + 1] = 0; continue; }
        float a = tangent[i] / slope[i], b = tangent[i + 1] / slope[i], norm = a * a + b * b;
        if (norm > 9) {
            float scale = 3 / std::sqrt(norm);
            tangent[i] *= scale;
            tangent[i + 1] *= scale;
        }
    }
    GraphicsPath strokePath;
    for (size_t i = 1; i < points.size(); ++i) {
        auto a = points[i - 1], b = points[i];
        float dx = (b.X - a.X) / 3.f;
        strokePath.AddBezier(a, PointF(a.X + dx, a.Y + dx * tangent[i - 1]),
                             PointF(b.X - dx, b.Y - dx * tangent[i]), b);
    }
    if (fillUnder && bottomY > points.front().Y - 300.f) {
        GraphicsPath areaPath;
        areaPath.AddPath(&strokePath, FALSE);
        areaPath.AddLine(points.back().X, points.back().Y, points.back().X, bottomY);
        areaPath.AddLine(points.back().X, bottomY, points.front().X, bottomY);
        areaPath.CloseFigure();
        float minY = bottomY;
        for (const auto &pt : points) minY = std::min(minY, pt.Y);
        RectF gradRect(points.front().X, minY - 2.f, std::max(10.f, points.back().X - points.front().X),
                       std::max(10.f, bottomY - minY + 4.f));
        LinearGradientBrush areaBrush(PointF(gradRect.X, gradRect.Y), PointF(gradRect.X, gradRect.GetBottom()),
                                      Color(52, color.GetR(), color.GetG(), color.GetB()),
                                      Color(4, color.GetR(), color.GetG(), color.GetB()));
        g.FillPath(&areaBrush, &areaPath);
    }
    Pen pen(color, width);
    pen.SetStartCap(LineCapRound);
    pen.SetEndCap(LineCapRound);
    g.DrawPath(&pen, &strokePath);
}

// 今日 Token 逐位滚动动画绘制（与 Codex 浮窗保持一致的字距与滚轮缓动）
void drawAgyRollingTokens(Graphics &g, RectF area, const TokenRoll &roll, int64_t now, Color ink) {
    if (roll.text.empty()) return;
    float size = 23.f;
    auto widthAt = [&](float em) {
        float w = 0;
        for (auto ch : roll.text) w += uiTextWidth(g, std::wstring(1, ch), em, true, true);
        return w + em / 3.f;
    };
    while (size > 6.f && widthAt(size) > area.Width) size -= .5f;
    Font font(L"Segoe UI", size, FontStyleBold, UnitPixel);
    StringFormat format(StringFormat::GenericTypographic());
    format.SetFormatFlags(format.GetFormatFlags() | StringFormatFlagsNoWrap | StringFormatFlagsNoClip);
    SolidBrush brush(ink);
    auto saved = g.Save();
    g.SetClip(area, CombineModeIntersect);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    float x = area.X, top = area.Y + (area.Height - font.GetHeight(&g)) / 2.f;
    auto glyph = [&](wchar_t ch, float offset) {
        wchar_t str[] = {ch, 0};
        g.DrawString(str, 1, &font, PointF(x, top + offset), &format, &brush);
    };
    for (size_t i = 0; i < roll.text.size(); ++i) {
        auto ch = roll.text[i];
        float advance = uiTextWidth(g, std::wstring(1, ch), size, true, true);
        if (ch >= L'0' && ch <= L'9') {
            double p = roll.position(i, now), whole = std::floor(p);
            float fraction = float(p - whole);
            int digit = (int(whole) % 10 + 10) % 10;
            glyph(wchar_t(L'0' + digit), -fraction * area.Height);
            if (fraction > 0) glyph(wchar_t(L'0' + (digit + 1) % 10), (1.f - fraction) * area.Height);
        } else {
            glyph(ch, 0);
        }
        x += advance;
    }
    g.Restore(saved);
}

// 将采样点映射至 [0,1] 窗口周期坐标系；未激活桶（resets == 0）对齐活跃对侧桶进度或默认半周期
std::vector<PointF> mapQuotaHistoryPoints(const QuotaHistory &history, const AntigravityState &state,
                                          bool thirdParty, bool weekly, RectF plot, int64_t now, float fallbackProgress) {
    std::vector<PointF> pts;
    const auto *grp = thirdParty ? state.thirdParty() : state.gemini();
    if (!grp) return pts;
    const auto &opt = weekly ? grp->week : grp->hour;
    if (!opt) return pts;

    auto samples = antigravityQuotaSeries(history, state, thirdParty, weekly, now);
    int minutes = weekly ? 10080 : 300;
    int64_t span = int64_t(minutes) * 60;

    if (opt->resets > 0) {
        int64_t end = opt->resets;
        int64_t start = end - span;
        for (const auto &s : samples) {
            double t = std::clamp(double(s.at - start) / double(std::max<int64_t>(1, span)), 0.0, 1.0);
            float px = plot.X + plot.Width * float(t);
            float py = plot.Y + plot.Height * float(1.0 - std::clamp(s.remaining, 0.0, 100.0) / 100.0);
            pts.emplace_back(px, py);
        }
    } else if (!samples.empty()) {
        // 未激活桶（例如 Claude/GPT 保持 100% 未触发重置倒计时）：展示水平余量轨迹，方便与对侧组同屏对比
        float endRatio = std::clamp(fallbackProgress, 0.15f, 1.0f);
        float yVal = plot.Y + plot.Height * float(1.0 - std::clamp(opt->remaining, 0.0, 100.0) / 100.0);
        if (samples.size() == 1) {
            pts.emplace_back(plot.X, yVal);
            pts.emplace_back(plot.X + plot.Width * endRatio, yVal);
        } else {
            int64_t firstAt = samples.front().at, lastAt = std::max(firstAt + 1, samples.back().at);
            for (const auto &s : samples) {
                float r = float(double(s.at - firstAt) / double(lastAt - firstAt)) * endRatio;
                float py = plot.Y + plot.Height * float(1.0 - std::clamp(s.remaining, 0.0, 100.0) / 100.0);
                pts.emplace_back(plot.X + plot.Width * r, py);
            }
            if (pts.front().X > plot.X + 2.f)
                pts.insert(pts.begin(), PointF(plot.X, pts.front().Y));
        }
    }
    return pts;
}

// 设置页操作动作编号（避免与 Codex AnalyticsControl 冲突）
enum AgyPageAction {
    AgyActTabStats = 901,
    AgyActTabConfig,
    AgyActRange7,
    AgyActRange30,
    AgyActToggleHourly,
    AgyActClearFilter,
    AgyActExportCsv,
    AgyActImportCsv,
    AgyActRefreshLogs,
    AgyActGroupProjects,
    AgyActGroupModels,
    AgyActGroupSessions,
    AgyActPrevPage,
    AgyActNextPage,
    AgyActPlotBin = 930,
    AgyActHeatDay = 931,
    AgyActGroupRow = 932
};

int agyRowsEnd(const AntigravityUsageView &v) {
    size_t first = std::min(v.groups.size(), size_t(std::max(0, v.groupPage)) * 5);
    size_t shown = std::min<size_t>(5, v.groups.size() - first);
    return shown ? 648 + int(shown) * 50 : 728;
}

} // namespace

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
        auto drawConcentric = [&](float cx, int outerPct, int innerPct, Color outerCol, Color innerCol,
                                  const wchar_t *letter) {
            drawRing(g, cx, h / 2.f, 11.8f * d, 2.5f * d, outerPct, outerCol, track);
            drawRing(g, cx, h / 2.f, 7.8f * d, 2.2f * d, innerPct, innerCol, track);
            drawUiText(g, letter, RectF(cx - 8 * d, h / 2.f - 7 * d, 16 * d, 14 * d), 8.5f * d, ink, true, true);
        };
        drawConcentric(w * 0.28f, gh, gw, ghCol, gwCol, L"G");
        drawConcentric(w * 0.72f, ch, cw, chCol, cwCol, L"C");
    } else if (idx == 2) {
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
        auto drawBars = [&](float x, float groupW, const wchar_t *tag, int hourPct, int weekPct, Color tagCol,
                            Color hourCol, Color weekCol) {
            drawUiText(g, tag, RectF(x + 2 * d, h / 2.f - 7 * d, 11 * d, 14 * d), 10 * d, tagCol, true);
            float bx = x + 13 * d;
            float bw = 24 * d;
            fillRound(g, RectF(bx, 8.5f * d, bw, 4.0f * d), 2 * d, track);
            if (hourPct > 0)
                fillRound(g, RectF(bx, 8.5f * d, std::max(4 * d, bw * std::clamp(hourPct, 0, 100) / 100.f), 4.0f * d),
                          2 * d, hourCol);
            drawUiText(g, pctText(hourPct, false), RectF(bx + bw + 3 * d, 4 * d, groupW - (bx - x) - bw - 3 * d, 12 * d),
                       9.5f * d, hourPct < 0 ? muted : ink, true);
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

bool antigravityCardHover(AntigravityCardView &view, float x, float y) {
    int day = -1, btn = 0;
    for (const auto &hit : view.hits) {
        if (hit.rect.Contains(x, y)) {
            if (hit.action == 6) day = int(hit.value);
            else btn = hit.action * 10 + int(hit.value);
            break;
        }
    }
    bool changed = (day != view.hoveredDay) || (btn != view.hoveredButton);
    view.hoveredDay = day;
    view.hoveredButton = btn;
    return changed;
}

// 方案二：双组看板毛玻璃详情浮窗渲染
void paintAntigravityCard(Graphics &g, float width, float height, const AntigravityState &state,
                          const Settings &settings, const QuotaHistory &history, AntigravityCardView &view,
                          bool simulated, const UsageReport *usage, int64_t frameTime, bool animate) {
    int64_t animNow = frameTime < 0 ? int64_t(GetTickCount64()) : frameTime;
    int64_t utc = state.updated > 0 ? state.updated : utcNow();
    int64_t realNow = utcNow();
    const auto &c = glassPalette(settings.darkAppearance);
    bool dark = settings.darkAppearance;
    Color gemGreen = dark ? Color(255, 52, 211, 153) : Color(255, 16, 150, 104);
    Color cldBlue = dark ? Color(255, 96, 165, 250) : Color(255, 37, 99, 235);

    view.hits.clear();

    // Header
    drawHeading(g, L"Antigravity 双组看板", RectF(20, 11, 255, 30), 19.5f, c.ink);
    std::wstring stamp = state.updated ? timeLabel(state.updated, false) : L"等待读取";
    if (!state.plan.empty()) stamp = wide(state.plan) + L" · " + stamp;
    drawRightAligned(g, stamp, RectF(width - 175, 14, 132, 24), 12.f, c.secondary);
    RectF closeRect(width - 38, 11, 22, 25);
    drawUiText(g, L"×", closeRect, 18.f, view.hoveredButton == 10 ? c.ink : c.secondary, false, true);
    view.hits.push_back({closeRect, 1, 0, {}});

    // 聚合近 7 天双组本地用量与今日热门模型
    bool usageReady = usage && usage->available;
    int64_t today = localDay(realNow);
    int64_t begin7 = shiftLocalDay(today, -6), endToday = shiftLocalDay(today, 1);

    struct DayPair {
        int64_t day = 0;
        std::wstring label;
        int64_t gem = 0, cld = 0;
        int64_t total() const { return gem + cld; }
    };
    std::vector<DayPair> days7;
    for (int i = -6; i <= 0; ++i) {
        int64_t d = shiftLocalDay(today, i);
        days7.push_back({d, usageDate(d), 0, 0});
    }

    int64_t weekTotal = 0, weekInput = 0, weekCached = 0;
    std::map<std::string, int64_t> todayModels, weekModels;
    if (usageReady) {
        for (const auto &e : usage->entries) {
            if (e.at < begin7 || e.at >= endToday) continue;
            int64_t d = localDay(e.at);
            int64_t tok = e.tokens.total();
            bool third = isAntigravityThirdPartyModel(e.model);
            for (auto &dp : days7) {
                if (dp.day == d) {
                    if (third) dp.cld += tok;
                    else dp.gem += tok;
                    break;
                }
            }
            weekTotal += tok;
            weekInput += e.tokens.input;
            weekCached += e.tokens.cached;
            weekModels[e.model] += tok;
            if (d == today) todayModels[e.model] += tok;
        }
    }

    const auto &todayPair = days7.back();
    int64_t todaySum = todayPair.total();
    float bodyScale = std::min(1.f, std::max(0.45f, (height - 118.f) / 588.f));
    auto bodyState = g.Save();
    g.TranslateTransform(0, 48.f);
    g.ScaleTransform(1.f, bodyScale);
    g.TranslateTransform(0, -48.f);

    // 1. 左右双分组毛玻璃子卡（绑定各组 5h/周余量与该组今日消耗 Token）
    float cardW = (width - 50.f) / 2.f;
    const auto *gemGrp = state.gemini();
    const auto *cldGrp = state.thirdParty();

    auto drawGroupSubCard = [&](float x, const wchar_t *name, const wchar_t *subtitle,
                                const AntigravityGroup *grp, std::optional<int64_t> groupToday, Color accent) {
        RectF box(x, 50.f, cardW, 160.f);
        drawSubGlassCard(g, box, c, 11.f);
        SolidBrush dot(accent);
        g.FillEllipse(&dot, x + 12.f, 64.f, 8.f, 8.f);
        drawUiText(g, name, RectF(x + 25, 57, cardW - 34, 22), 13.5f, c.ink, true);
        drawUiText(g, subtitle, RectF(x + 12, 78, cardW - 24, 17), 10.5f, c.secondary);

        auto drawBarRow = [&](float ry, const wchar_t *wLabel, const std::optional<AntigravityBucket> &b, bool primaryRow) {
            int p = roundPct(b);
            std::wstring rst = b ? antigravityResetLabel(b->resets, realNow) : L"";
            std::wstring valStr = pctText(p);
            if (!rst.empty()) valStr += L" (" + rst + L")";
            Color rowAccent = agyColor(p, accent, c.secondary);
            drawUiText(g, wLabel, RectF(x + 12, ry, 52, 18), 11.3f, c.secondary);
            drawRightAligned(g, valStr, RectF(x + 56, ry, cardW - 68, 18), 11.f, primaryRow ? rowAccent : c.ink, primaryRow);
            fillRound(g, RectF(x + 12, ry + 20, cardW - 24, 4.5f), 2.2f, c.active);
            if (p > 0) {
                Color barCol = primaryRow ? rowAccent : Color(195, rowAccent.GetR(), rowAccent.GetG(), rowAccent.GetB());
                fillRound(g, RectF(x + 12, ry + 20, (cardW - 24) * (std::clamp(p, 0, 100) / 100.f), 4.5f), 2.2f, barCol);
            }
        };

        drawBarRow(100.f, L"5 小时", grp ? grp->hour : std::nullopt, true);
        drawBarRow(131.f, L"每周", grp ? grp->week : std::nullopt, false);

        drawHLine(g, c, x + 12, x + cardW - 12, 165.f);
        drawUiText(g, L"今日消耗", RectF(x + 12, 173, 66, 20), 11.f, c.secondary);
        std::wstring tokText = groupToday ? exactCommaTokens(*groupToday) : L"--";
        drawRightAligned(g, tokText, RectF(x + 76, 171, cardW - 88, 24), 14.f, c.ink, true);
    };

    drawGroupSubCard(20.f, L"Gemini Models", L"Carbon · Neon · Hydrogen", gemGrp,
                     usageReady ? std::optional<int64_t>(todayPair.gem) : std::nullopt, gemGreen);
    drawGroupSubCard(30.f + cardW, L"Claude & GPT", L"Claude · GPT · 第三方模型", cldGrp,
                     usageReady ? std::optional<int64_t>(todayPair.cld) : std::nullopt, cldBlue);

    // 2. 今日总 Token（逐位滚动数字）+ 双色比例条
    float sy = 222.f;
    drawUiText(g, L"今日总 Token", RectF(20, sy, 110, 20), 12.f, c.secondary);
    if (usageReady) {
        double hitRate = weekInput > 0 ? (double(weekCached) * 100.0 / double(weekInput)) : 0.0;
        std::wstring rightMeta = L"近 7 天 " + exactCommaTokens(weekTotal) + L" · 缓存 " + formatPercent1(hitRate);
        drawRightAligned(g, rightMeta, RectF(130, sy, width - 150, 20), 11.2f, c.secondary);
    } else {
        drawRightAligned(g, L"近 7 天 --", RectF(130, sy, width - 150, 20), 11.2f, c.secondary);
    }

    std::optional<int64_t> todayOpt = usageReady ? std::optional<int64_t>(todaySum) : std::nullopt;
    view.todayTokens.update(todayOpt, today, animate && settings.pref().animate && motionEnabled(), animNow);
    if (todayOpt)
        drawAgyRollingTokens(g, RectF(20, sy + 20, 225, 30), view.todayTokens, animNow, c.ink);
    else
        drawUiText(g, L"--", RectF(20, sy + 20, 225, 30), 23.f, c.ink, true);

    int64_t splitDenom = todaySum > 0 ? todaySum : weekTotal;
    int64_t splitGem = todaySum > 0 ? todayPair.gem : 0;
    if (todaySum == 0 && weekTotal > 0) {
        for (const auto &dp : days7) splitGem += dp.gem;
    }
    double gemRatio = splitDenom > 0 ? std::clamp(double(splitGem) / double(splitDenom), 0.0, 1.0) : 0.5;
    if (usageReady && splitDenom > 0) {
        std::wstring ratioStr = L"Gemini " + formatPercent1(gemRatio * 100.0) + L"  |  3P " + formatPercent1((1.0 - gemRatio) * 100.0);
        drawRightAligned(g, ratioStr, RectF(230, sy + 27, width - 250, 20), 11.2f, c.ink);
    } else {
        drawRightAligned(g, L"暂无本地会话消耗", RectF(230, sy + 27, width - 250, 20), 11.2f, c.secondary);
    }

    float barW = width - 40.f;
    if (usageReady && splitDenom > 0) {
        float gw = float(barW * gemRatio);
        if (gemRatio >= 0.995) {
            fillRound(g, RectF(20, sy + 54, barW, 5.5f), 2.7f, gemGreen);
        } else if (gemRatio <= 0.005) {
            fillRound(g, RectF(20, sy + 54, barW, 5.5f), 2.7f, cldBlue);
        } else {
            float gSeg = std::max(6.f, gw - 2.f);
            float cSeg = std::max(6.f, barW - gSeg - 4.f);
            fillRound(g, RectF(20, sy + 54, gSeg, 5.5f), 2.7f, gemGreen);
            fillRound(g, RectF(20 + gSeg + 4.f, sy + 54, cSeg, 5.5f), 2.7f, cldBlue);
        }
    } else {
        fillRound(g, RectF(20, sy + 54, barW, 5.5f), 2.7f, c.active);
    }

    // 3. 双组额度历史对照（同图双曲线 + [5 小时 | 每周] 一键切换）
    float hy = 294.f;
    drawUiText(g, L"双组额度历史对照", RectF(20, hy, 165, 24), 13.5f, c.ink, true);
    RectF btn5h(width - 156, hy - 1, 66, 24);
    RectF btnWk(width - 84, hy - 1, 64, 24);
    drawPillButton(g, btn5h, L"5 小时", c, !view.weeklyHistory, view.hoveredButton == 20, 11.f);
    drawPillButton(g, btnWk, L"每周", c, view.weeklyHistory, view.hoveredButton == 21, 11.f);
    view.hits.push_back({RectF(btn5h.X, 48.f + (btn5h.Y - 48.f) * bodyScale, btn5h.Width, btn5h.Height * bodyScale), 2, 0, {}});
    view.hits.push_back({RectF(btnWk.X, 48.f + (btnWk.Y - 48.f) * bodyScale, btnWk.Width, btnWk.Height * bodyScale), 2, 1, {}});

    RectF hPlot(48, hy + 33, width - 70, 68);
    Pen grid(c.border, 1.f);
    for (int i = 0; i < 3; ++i) {
        float gy = hPlot.GetBottom() - hPlot.Height * i / 2.f;
        g.DrawLine(&grid, hPlot.X, gy, hPlot.GetRight(), gy);
        drawRightAligned(g, std::to_wstring(i * 50) + L"%", RectF(10, gy - 9, 32, 18), 9.5f, c.secondary);
    }

    float peerProgress = 0.55f;
    const auto &gemWin = gemGrp ? (view.weeklyHistory ? gemGrp->week : gemGrp->hour) : std::nullopt;
    const auto &cldWin = cldGrp ? (view.weeklyHistory ? cldGrp->week : cldGrp->hour) : std::nullopt;
    int winSpan = (view.weeklyHistory ? 10080 : 300) * 60;
    if (gemWin && gemWin->resets > utc)
        peerProgress = float(std::clamp(1.0 - double(gemWin->resets - utc) / winSpan, 0.1, 1.0));
    else if (cldWin && cldWin->resets > utc)
        peerProgress = float(std::clamp(1.0 - double(cldWin->resets - utc) / winSpan, 0.1, 1.0));

    auto qGemPts = mapQuotaHistoryPoints(history, state, false, view.weeklyHistory, hPlot, utc, peerProgress);
    auto qCldPts = mapQuotaHistoryPoints(history, state, true, view.weeklyHistory, hPlot, utc, peerProgress);

    if (qGemPts.empty() && qCldPts.empty()) {
        drawUiText(g, L"等待采样以记录双组额度历史", hPlot, 12.f, c.secondary, false, true);
    } else {
        Pen guide(c.muted, 1.f);
        guide.SetDashStyle(DashStyleDash);
        g.DrawLine(&guide, hPlot.X, hPlot.Y, hPlot.GetRight(), hPlot.GetBottom());
        if (!qGemPts.empty()) drawSmoothAreaCurve(g, qGemPts, gemGreen, 2.3f);
        if (!qCldPts.empty()) drawSmoothAreaCurve(g, qCldPts, cldBlue, 2.2f);
        std::wstring gLeg = L"● Gemini " + pctText(roundPct(gemWin));
        std::wstring cLeg = L"● Claude/GPT " + pctText(roundPct(cldWin));
        drawUiText(g, gLeg, RectF(48, hPlot.GetBottom() + 4, 115, 18), 10.f, gemGreen, true);
        drawUiText(g, cLeg, RectF(162, hPlot.GetBottom() + 4, 140, 18), 10.f, cldBlue, true);
        drawRightAligned(g, L"虚线：均匀参考", RectF(width - 130, hPlot.GetBottom() + 4, 108, 18), 9.5f, c.secondary);
    }

    // 4. 近 7 天分组 Token 曲线（支持悬停查看某日双组消耗）
    float dy = 430.f;
    drawUiText(g, L"近 7 天分组 Token 曲线", RectF(20, dy, 210, 24), 13.5f, c.ink, true);
    int64_t peakDay = 1;
    for (const auto &dp : days7) peakDay = std::max({peakDay, dp.gem, dp.cld, dp.total()});
    if (usageReady && weekTotal > 0)
        drawRightAligned(g, L"单日峰值 " + compactTokens(peakDay), RectF(width - 165, dy + 3, 145, 20), 11.f, c.secondary);

    RectF dPlot(48, dy + 34, width - 70, 74);
    for (int i = 0; i < 3; ++i) {
        float gy = dPlot.Y + dPlot.Height * i / 2.f;
        g.DrawLine(&grid, dPlot.X, gy, dPlot.GetRight(), gy);
    }
    if (usageReady && weekTotal > 0) {
        int64_t curvePeak = 1;
        for (const auto &dp : days7) curvePeak = std::max({curvePeak, dp.gem, dp.cld});
        drawRightAligned(g, compactTokens(curvePeak), RectF(8, dPlot.Y - 8, 34, 16), 9.5f, c.secondary);
        drawRightAligned(g, L"0", RectF(10, dPlot.GetBottom() - 8, 32, 16), 9.5f, c.secondary);

        std::vector<PointF> pGem, pCld;
        for (size_t i = 0; i < days7.size(); ++i) {
            float px = dPlot.X + dPlot.Width * float(i) / 6.f;
            pGem.emplace_back(px, dPlot.GetBottom() - dPlot.Height * float(double(days7[i].gem) / double(curvePeak)));
            pCld.emplace_back(px, dPlot.GetBottom() - dPlot.Height * float(double(days7[i].cld) / double(curvePeak)));
            if (i % 2 == 0)
                drawUiText(g, days7[i].label, RectF(px - 22, dPlot.GetBottom() + 5, 44, 18), 9.5f, c.secondary, false, true);

            float hitL = i == 0 ? dPlot.X : px - dPlot.Width / 12.f;
            float hitR = i + 1 == days7.size() ? dPlot.GetRight() : px + dPlot.Width / 12.f;
            std::wstring tip = usageDate(days7[i].day, true) + L" · 总 " + compactTokens(days7[i].total()) +
                               L"（G " + compactTokens(days7[i].gem) + L" / 3P " + compactTokens(days7[i].cld) + L"）";
            view.hits.push_back({RectF(hitL, 48.f + (dPlot.Y - 48.f) * bodyScale, hitR - hitL, (dPlot.Height + 20.f) * bodyScale),
                                 6, int64_t(i), utf8(tip)});
        }
        drawSmoothAreaCurve(g, pGem, gemGreen, 2.3f, true, dPlot.GetBottom());
        drawSmoothAreaCurve(g, pCld, cldBlue, 2.2f, true, dPlot.GetBottom());

        if (view.hoveredDay >= 0 && view.hoveredDay < int(days7.size())) {
            size_t hi = size_t(view.hoveredDay);
            float hx = pGem[hi].X;
            Pen marker(gemGreen, 1.f);
            marker.SetDashStyle(DashStyleDash);
            g.DrawLine(&marker, hx, dPlot.Y, hx, dPlot.GetBottom());
            SolidBrush gDot(gemGreen), cDot(cldBlue);
            g.FillEllipse(&gDot, hx - 3.5f, pGem[hi].Y - 3.5f, 7.f, 7.f);
            g.FillEllipse(&cDot, hx - 3.5f, pCld[hi].Y - 3.5f, 7.f, 7.f);
        }
    } else {
        drawUiText(g, L"近 7 天暂无本地 brain 会话记录", dPlot, 12.f, c.secondary, false, true);
    }

    // 5. 今日/近期热门模型速览条
    RectF strip(20, 574, width - 40, 32);
    drawSubGlassCard(g, strip, c, 8.f);
    const auto &modelSource = !todayModels.empty() ? todayModels : weekModels;
    if (!modelSource.empty()) {
        std::vector<std::pair<std::string, int64_t>> sortedModels(modelSource.begin(), modelSource.end());
        std::sort(sortedModels.begin(), sortedModels.end(),
                  [](const auto &a, const auto &b) { return a.second > b.second; });
        int64_t sumM = 0;
        for (const auto &kv : sortedModels) sumM += kv.second;
        std::wstring summary = !todayModels.empty() ? L"今日热门：" : L"近 7 天热门：";
        size_t limit = std::min<size_t>(3, sortedModels.size());
        for (size_t i = 0; i < limit; ++i) {
            if (i > 0) summary += L" · ";
            int share = sumM > 0 ? int(std::round(double(sortedModels[i].second) * 100.0 / double(sumM))) : 0;
            summary += formatAntigravityModelShort(sortedModels[i].first) + L" (" + std::to_wstring(share) + L"%)";
        }
        drawUiText(g, summary, RectF(30, 574, width - 60, 32), 10.8f, c.ink);
    } else {
        drawUiText(g, L"热门模型：运行 Antigravity 对话后自动识别模型占比", RectF(30, 574, width - 60, 32), 10.8f, c.secondary);
    }

    g.Restore(bodyState);

    // 曲线悬停气泡置于顶层坐标绘制，确保不被缩放裁切
    for (const auto &hit : view.hits) {
        if (hit.action == 6 && int(hit.value) == view.hoveredDay) {
            float cx = hit.rect.X + hit.rect.Width / 2.f;
            float tipW = 286.f;
            RectF tipRect(std::clamp(cx - tipW / 2.f, 48.f, width - 22.f - tipW), hit.rect.Y + 3.f, tipW, 23.f);
            drawSubGlassCard(g, tipRect, c, 6.f);
            drawUiText(g, wide(hit.key), tipRect, 10.5f, c.ink, false, true);
            break;
        }
    }

    // 底部跳转按钮与状态行
    RectF openBtn(20, height - 60, width - 40, 30);
    drawPillButton(g, openBtn, L"查看分组用量与会话明细  ›", c, false, view.hoveredButton == 30, 12.f);
    view.hits.push_back({openBtn, 3, 0, {}});

    std::wstring footer;
    bool hasWarn = !state.error.empty() && !simulated;
    if (simulated) {
        footer = L"模拟额度与本地 Token 数据";
    } else if (hasWarn) {
        footer = state.error;
    } else {
        int mins = std::max(1, settings.antigravityInterval / 60);
        footer = L"更新 " + (state.updated ? timeLabel(state.updated, false) : L"尚无") +
                 L" · " + std::to_wstring(mins) + L" 分钟刷新";
    }
    drawUiText(g, footer, RectF(20, height - 24, width - 40, 18), 10.f, hasWarn ? c.warning : c.secondary);
}

void Overlay::showAntigravityDetails(const fs::path &capture) {
    bool opening = !IsWindowVisible(details);
    if (opening) agyCard.todayTokens = {};

    float d = monitor.dpi / 96.f;
    int maxWorkH = std::max(240, int(monitor.work.bottom - monitor.work.top) - int(16 * d));
    int width = std::min(int(464 * d), int(monitor.work.right - monitor.work.left));
    int height = std::min(int(706 * d), maxWorkH);
    int left = std::clamp<LONG>(x, monitor.work.left, std::max(monitor.work.left, monitor.work.right - width));
    int top = std::max(int(monitor.work.top), y - height - int(12 * d));

    app->refreshAntigravityPopupUsage();
    bool simulated = app->testing || app->preview || !capture.empty();
    if (simulated && (!detailFrost || detailFrost->width != width || detailFrost->height != height))
        detailFrost = previewFrost(width, height);
    if (opening) detailBackdrop = configureBackdrop(details, settings.darkAppearance);

    const auto &colors = glassPalette(settings.darkAppearance);
    const UsageReport *usagePtr = &app->antigravityPopupUsage;
    UsageReport demoUsage;
    QuotaHistory demoHist;
    const QuotaHistory *histPtr = &app->antigravityHistory;
    if (simulated) {
        if (!usagePtr->available) {
            demoUsage = demoAntigravityUsage(utcNow());
            usagePtr = &demoUsage;
        }
        if (histPtr->samples.empty()) {
            demoHist = demoAntigravityHistory(app->antigravity, utcNow());
            histPtr = &demoHist;
        }
    }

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
        paintAntigravityCard(g, width / d, height / d, app->antigravity, settings, *histPtr, agyCard,
                             simulated, usagePtr, -1, capture.empty());
    }
    if (!capture.empty()) image.save(capture);
    presentDetails(std::move(rendered), left, top);
    if (agyCard.todayTokens.running(GetTickCount64())) SetTimer(details, 1, 16, nullptr);
    else KillTimer(details, 1);
}

// ============================================================================
// 方案二：合一式 Antigravity 设置页（[用量统计 | 组件与 CLI 设置] 双页签）
// ============================================================================

void AntigravityUsageView::prepare(const UsageReport &report) {
    if (!dirty) return;
    dirty = false;
    groups.clear();
    bins.clear();
    heat.clear();
    total = {};
    geminiTokens = 0;
    thirdPartyTokens = 0;
    familyTokens = {0, 0, 0, 0};
    totalSubagents = 0;
    coverageStart = 0;

    int64_t today = localDay(report.updated ? report.updated : utcNow());
    int64_t focusDay = selectedDay ? selectedDay : today;
    int64_t begin = selectedDay ? selectedDay : shiftLocalDay(today, 1 - days);
    int64_t end = shiftLocalDay(focusDay, 1);

    if (hourly) {
        begin = focusDay;
        end = shiftLocalDay(focusDay, 1);
        for (int h = 0; h < 24; ++h)
            bins.push_back({h, std::to_wstring(h) + L":00", {}, 0, 0});
    } else {
        for (int64_t at = begin; at < end; at = shiftLocalDay(at, 1))
            bins.push_back({at, usageDate(at), {}, 0, 0});
    }

    std::map<std::string, AntigravityGroupRow> rowMap;
    for (const auto &r : report.entries) {
        int64_t day = localDay(r.at);
        int64_t tok = r.tokens.total();
        auto &heatCell = heat[day];
        if (heatCell <= INT64_MAX - tok) heatCell += tok;
        if (!coverageStart || day < coverageStart) coverageStart = day;

        if (r.at < begin || r.at >= end || (!project.empty() && r.project != project)) continue;

        total.add(r);
        bool is3P = isAntigravityThirdPartyModel(r.model);
        if (is3P) thirdPartyTokens += tok;
        else geminiTokens += tok;

        int fam = int(classifyAntigravityFamily(r.model));
        familyTokens[size_t(std::clamp(fam, 0, 3))] += tok;
        int subs = parseAntigravitySubagents(r.tier);
        totalSubagents += subs;

        if (hourly) {
            time_t ts = r.at;
            tm lt{};
            localtime_s(&lt, &ts);
            auto &bin = bins[size_t(std::clamp(lt.tm_hour, 0, 23))];
            bin.total.add(r);
            if (is3P) bin.thirdPartyTokens += tok;
            else bin.geminiTokens += tok;
        } else {
            auto it = std::lower_bound(bins.begin(), bins.end(), day,
                                       [](const AntigravityPlotBin &a, int64_t b) { return a.at < b; });
            if (it != bins.end() && it->at == day) {
                it->total.add(r);
                if (is3P) it->thirdPartyTokens += tok;
                else it->geminiTokens += tok;
            }
        }

        std::string key = group == 0 ? r.project : (group == 1 ? r.model : r.session);
        auto &row = rowMap[key];
        row.key = key;
        row.total.add(r);
        if (is3P) row.thirdPartyTokens += tok;
        else row.geminiTokens += tok;
        row.subagents += subs;

        if (group == 0) {
            row.title = projectDisplayName(key);
            row.subtitle = key.empty() ? L"纯对话或未记录工作区目录" : wide(key);
        } else if (group == 1) {
            row.title = key.empty() ? L"模型未知" : wide(key);
            row.subtitle = is3P ? L"Claude and GPT models" : L"Gemini Models";
        } else {
            auto tIt = report.titles.find(key);
            row.title = (tIt == report.titles.end() || tIt->second.empty())
                            ? (L"会话 " + wide(key.substr(0, 12)))
                            : wide(tIt->second);
            row.subtitle = projectDisplayName(r.project) + L" · " + formatAntigravityModelShort(r.model) + L" · " + usageDate(r.at);
        }
    }

    for (auto &kv : rowMap) {
        if (group == 0) {
            kv.second.subtitle += L" · " + std::to_wstring(kv.second.total.sessions.size()) + L" 个会话";
        } else if (group == 1) {
            kv.second.subtitle += L" · " + std::to_wstring(kv.second.total.sessions.size()) + L" 个会话 · " +
                                  std::to_wstring(kv.second.total.requests) + L" 步";
        }
        groups.push_back(std::move(kv.second));
    }
    std::sort(groups.begin(), groups.end(), [](const AntigravityGroupRow &a, const AntigravityGroupRow &b) {
        return a.total.tokens.total() > b.total.tokens.total();
    });
}

int antigravityUsagePageHeight(const AntigravityUsageView &view, const UsageReport &report) {
    int endY = agyRowsEnd(view);
    if (view.groups.size() > 5) endY += 46;
    if (report.partial || !report.error.empty()) endY += 42;
    return endY + 64;
}

void SettingsWindow::startAntigravityUsageScan() {
    if (agyUsageTask.valid()) return;
    if (simulatedGlass || app->testing || app->preview) {
        agyUsageReport = demoAntigravityUsage(utcNow());
        agyUsageView.dirty = true;
        if (page == 6) layout();
        InvalidateRect(content, nullptr, FALSE);
        return;
    }
    try {
        agyUsageCancel = false;
        UsageScanOptions options;
        options.home = antigravityBrainHome();
        options.cache = dataDirectory() / L"antigravity-usage-cache.json";
        agyUsageTask = std::async(std::launch::async, [this, options] {
            return scanAntigravityUsage(options, agyUsageCancel);
        });
        agyUsageNextScan = GetTickCount64() + 120000;
    } catch (...) {
        agyUsageReport.error = L"无法启动 Antigravity 本地日志读取，请检查目录权限。";
        agyUsageNextScan = GetTickCount64() + 120000;
    }
    InvalidateRect(content, nullptr, FALSE);
}

void SettingsWindow::pollAntigravityUsageScan() {
    if (agyUsageTask.valid() && agyUsageTask.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        try {
            auto rep = agyUsageTask.get();
            if (!agyUsageCancel) {
                agyUsageReport = std::move(rep);
                agyUsageView.dirty = true;
                agyUsageNextScan = GetTickCount64() + (agyUsageReport.pending ? 1500 : 120000);
            }
        } catch (...) {
            agyUsageReport.error = L"读取本地 brain 日志失败，已保留上次统计。";
            agyUsageNextScan = GetTickCount64() + 120000;
        }
        if (page == 6) layout();
        InvalidateRect(content, nullptr, FALSE);
    }
    if (page == 6 && antigravityTab == 0 && !closing && !agyUsageTask.valid() &&
        agyUsageNextScan && GetTickCount64() >= agyUsageNextScan) {
        startAntigravityUsageScan();
    }
}

void SettingsWindow::drawAntigravityPage(Graphics &g, const GlassPalette &c) {
    float w = float(contentWidth) - 14.f;
    bool dark = draft.darkAppearance;
    Color gemGreen = dark ? Color(255, 52, 211, 153) : Color(255, 16, 150, 104);
    Color gemTeal = dark ? Color(255, 45, 212, 191) : Color(255, 13, 148, 136);
    Color cldBlue = dark ? Color(255, 96, 165, 250) : Color(255, 37, 99, 235);
    Color amber = Color(255, 245, 158, 11);

    agyTabHits.clear();
    drawHeading(g, L"Antigravity", RectF(0, 0, 240, 38), 27.f, c.ink);

    // 顶部右上角合一胶囊切换：[ 用量统计 | 组件与 CLI 设置 ]
    RectF segBg(w - 256, 2, 256, 34);
    drawSubGlassCard(g, segBg, c, 9.f);
    RectF tab0(w - 252, 5, 114, 28);
    RectF tab1(w - 134, 5, 126, 28);
    drawPillButton(g, tab0, L"用量统计", c, antigravityTab == 0, agyUsageView.hoveredAction == AgyActTabStats, 12.5f);
    drawPillButton(g, tab1, L"组件与 CLI 设置", c, antigravityTab == 1, agyUsageView.hoveredAction == AgyActTabConfig, 12.5f);
    agyTabHits.push_back({tab0, AgyActTabStats, 0, {}});
    agyTabHits.push_back({tab1, AgyActTabConfig, 1, {}});

    if (antigravityTab == 1) {
        // 组件与 CLI 设置页签：保留全部原有设置项与实时组件预览
        drawUiText(g, L"通过本机 agy CLI 读取 Gemini 与 Claude/GPT 剩余额度。", RectF(0, 43, w, 26), 14.f, c.secondary);
        auto row = [&](float y, const wchar_t *title, const wchar_t *description, float reserve = 240.f) {
            drawUiText(g, title, RectF(0, y, float(contentWidth) - reserve, 25), 16.f, c.ink);
            drawUiText(g, description, RectF(0, y + 25, float(contentWidth) - reserve, 25), 14.f, c.secondary);
            Pen p(c.border, 0);
            g.DrawLine(&p, 0.f, y + 59, w, y + 59);
        };
        row(82, L"自动跟随 Antigravity", L"Antigravity 或 agy 运行时自动显示并刷新。", 110);
        row(148, L"未启动时也显示余量", L"默认关闭；开启后独立显示并定期刷新额度。", 110);
        row(214, L"任务栏样式", L"默认样式 A（双分组双行），保留其余 4 种样式可选。", 240);
        row(280, L"显示大小", L"独立调节 Antigravity 组件尺寸，过大时适配任务栏高度。");
        drawUiText(g, std::to_wstring(int(std::round(draft.antigravityScale * 100))) + L"%",
                   RectF(contentWidth - 70.f, 283, 56, 32), 13.f, c.secondary, false, true);
        drawSubGlassCard(g, RectF(.5f, 350, contentWidth - 15.f, 60), c, 9.f);
        AntigravityState demo;
        demo.available = true;
        demo.error.clear();
        demo.groups = {
            {"Gemini Models", AntigravityBucket{"gemini-5h", "5h", 93.0, 0}, AntigravityBucket{"gemini-weekly", "weekly", 98.0, 0}},
            {"Claude and GPT models", AntigravityBucket{"3p-5h", "5h", 100.0, 0}, AntigravityBucket{"3p-weekly", "weekly", 100.0, 0}}
        };
        auto previewLayout = antigravityLayout(demo, draft, 96, 52);
        Surface previewSurface(previewLayout.width, previewLayout.height);
        paintAntigravity(previewSurface, demo, draft, false);
        g.DrawImage(previewSurface.bitmap.get(),
                    (contentWidth - 14 - previewLayout.width) / 2.f,
                    350 + (60 - previewLayout.height) / 2.f,
                    float(previewLayout.width), float(previewLayout.height));
        drawUiText(g, L"预览使用模拟数据（无 AG 徽标）", RectF(0, 414, float(contentWidth), 22), 12.f, c.secondary);
        drawUiText(g, L"agy CLI 路径", RectF(0, 442, float(contentWidth), 24), 16.f, c.ink);
        drawUiText(g, L"留空时自动查找 PATH 及默认安装目录中的 agy.exe。", RectF(0, 466, float(contentWidth), 22), 14.f, c.secondary);
        row(550, L"自动刷新间隔", L"默认 5 分钟；失败时保留旧数据并退避重试。", 190);
        row(616, L"读取最新数据", L"静默调用 agy.exe usage --json，不消耗额度。", 150);
        std::wstring agyFound = findAgy(draft.antigravityPath).wstring();
        drawUiText(g, agyFound.empty() ? L"当前未检测到 agy.exe，请先安装或手动指定路径。" : (L"已检测到：" + agyFound),
                   RectF(0, 688, float(contentWidth), 24), 12.5f, c.secondary);
        return;
    }

    // 用量统计页签（方案二）
    agyUsageView.prepare(agyUsageReport);
    agyUsageView.hits.clear();

    // 1. 筛选胶囊与 CSV / 刷新工具栏
    RectF r7(0, 48, 66, 27), r30(72, 48, 72, 27), rHour(150, 48, 74, 27);
    drawPillButton(g, r7, L"7 天", c, !agyUsageView.hourly && !agyUsageView.selectedDay && agyUsageView.days == 7,
                   agyUsageView.hoveredAction == AgyActRange7, 12.f);
    drawPillButton(g, r30, L"30 天", c, !agyUsageView.hourly && !agyUsageView.selectedDay && agyUsageView.days == 30,
                   agyUsageView.hoveredAction == AgyActRange30, 12.f);
    drawPillButton(g, rHour, L"按小时", c, agyUsageView.hourly,
                   agyUsageView.hoveredAction == AgyActToggleHourly, 12.f);
    agyUsageView.hits.push_back({r7, AgyActRange7, 7, {}});
    agyUsageView.hits.push_back({r30, AgyActRange30, 30, {}});
    agyUsageView.hits.push_back({rHour, AgyActToggleHourly, 0, {}});

    float metaX = 234.f;
    if (agyUsageView.selectedDay || !agyUsageView.project.empty()) {
        RectF rClear(230, 48, 78, 27);
        drawPillButton(g, rClear, L"返回全部", c, false, agyUsageView.hoveredAction == AgyActClearFilter, 11.5f);
        agyUsageView.hits.push_back({rClear, AgyActClearFilter, 0, {}});
        metaX = 316.f;
    }

    int64_t today = localDay(agyUsageReport.updated ? agyUsageReport.updated : utcNow());
    int64_t focusDay = agyUsageView.selectedDay ? agyUsageView.selectedDay : today;
    int64_t begin = agyUsageView.selectedDay ? agyUsageView.selectedDay : shiftLocalDay(today, 1 - agyUsageView.days);
    std::wstring rangeText = agyUsageView.hourly ? (usageDate(focusDay) + L" 按小时")
                                                 : (usageDate(begin) + L" – " + usageDate(focusDay));
    bool sim = simulatedGlass || app->testing || app->preview;
    drawUiText(g, rangeText + L" · 本机 brain 日志" + (sim ? L" · 模拟数据" : L""),
               RectF(metaX, 51, std::max(80.f, w - metaX - 246.f), 22), 12.f, c.secondary);

    RectF bExport(w - 238, 47, 78, 28), bImport(w - 154, 47, 78, 28), bRefresh(w - 70, 47, 70, 28);
    bool scanning = agyUsageTask.valid();
    drawActionGlassBtn(g, bExport, L"导出 CSV", c, agyUsageView.hoveredAction == AgyActExportCsv, false, 11.5f);
    drawActionGlassBtn(g, bImport, L"导入 CSV", c, agyUsageView.hoveredAction == AgyActImportCsv, false, 11.5f);
    drawActionGlassBtn(g, bRefresh, scanning ? L"读取中…" : L"刷新", c, agyUsageView.hoveredAction == AgyActRefreshLogs, scanning, 11.5f);
    agyUsageView.hits.push_back({bExport, AgyActExportCsv, 0, {}});
    agyUsageView.hits.push_back({bImport, AgyActImportCsv, 0, {}});
    if (!scanning) agyUsageView.hits.push_back({bRefresh, AgyActRefreshLogs, 0, {}});

    // 2. 三联毛玻璃概览卡片：Gemini 组 | Claude & GPT 组 | 上下文缓存与会话
    int64_t grandTotal = agyUsageView.total.tokens.total();
    double gemPct = grandTotal > 0 ? (double(agyUsageView.geminiTokens) * 100.0 / double(grandTotal)) : 0.0;
    double cldPct = grandTotal > 0 ? (double(agyUsageView.thirdPartyTokens) * 100.0 / double(grandTotal)) : 0.0;
    double cacheHitPct = agyUsageView.total.tokens.input > 0
                             ? (double(agyUsageView.total.tokens.cached) * 100.0 / double(agyUsageView.total.tokens.input))
                             : 0.0;

    const auto *liveGem = app->antigravity.gemini();
    const auto *liveCld = app->antigravity.thirdParty();
    auto quotaHint = [](const AntigravityGroup *grp) -> std::wstring {
        if (!grp) return L"额度待读取";
        return L"5h 余 " + pctText(roundPct(grp->hour)) + L" · 周 " + pctText(roundPct(grp->week));
    };

    float cardW = (w - 24.f) / 3.f;
    auto drawSummaryCard = [&](float cx, const wchar_t *tag, const std::wstring &big,
                               const std::wstring &subLeft, const std::wstring &subRight, Color accent) {
        drawSubGlassCard(g, RectF(cx, 88.f, cardW, 96.f), c, 10.f);
        fillRound(g, RectF(cx + 12, 100, 4.f, 16.f), 2.f, accent);
        drawUiText(g, tag, RectF(cx + 22, 98, cardW - 32, 20), 12.5f, c.secondary, true);
        drawUiText(g, big, RectF(cx + 14, 119, cardW - 28, 32), 23.f, c.ink, true);
        drawUiText(g, subLeft, RectF(cx + 14, 154, cardW * 0.48f, 18), 11.f, accent, true);
        drawRightAligned(g, subRight, RectF(cx + cardW * 0.44f, 154, cardW * 0.56f - 14, 18), 10.8f, c.secondary);
    };

    drawSummaryCard(0.f, L"Gemini 模型组消耗", compactTokens(agyUsageView.geminiTokens),
                    L"占比 " + formatPercent1(gemPct), quotaHint(liveGem), gemGreen);
    drawSummaryCard(cardW + 12.f, L"Claude & GPT 组消耗", compactTokens(agyUsageView.thirdPartyTokens),
                    L"占比 " + formatPercent1(cldPct), quotaHint(liveCld), cldBlue);
    drawSummaryCard((cardW + 12.f) * 2.f, L"上下文缓存与会话", formatPercent1(cacheHitPct) + L" 命中",
                    L"缓存读 " + compactTokens(agyUsageView.total.tokens.cached),
                    std::to_wstring(agyUsageView.total.sessions.size()) + L" 会话 · " +
                        std::to_wstring(agyUsageView.total.requests) + L" 步",
                    gemTeal);

    // 3. 模型家族与思考档位占比四色分段条
    float fy = 196.f;
    drawUiText(g, L"模型家族与思考档位占比", RectF(0, fy, 195, 20), 12.5f, c.ink, true);
    if (grandTotal > 0) {
        double pCarbon = double(agyUsageView.familyTokens[0]) * 100.0 / double(grandTotal);
        double pNeon = double(agyUsageView.familyTokens[1]) * 100.0 / double(grandTotal);
        double p3P = double(agyUsageView.familyTokens[2]) * 100.0 / double(grandTotal);
        double pOther = double(agyUsageView.familyTokens[3]) * 100.0 / double(grandTotal);
        std::wstring legend = L"Carbon " + formatPercent1(pCarbon) + L"  ·  Neon " + formatPercent1(pNeon) +
                              L"  ·  Claude/GPT " + formatPercent1(p3P) + L"  ·  Hydrogen/其他 " + formatPercent1(pOther);
        drawRightAligned(g, legend, RectF(195, fy, w - 195, 20), 11.f, c.secondary);

        Color famCols[4] = {gemGreen, gemTeal, cldBlue, amber};
        std::vector<std::pair<double, Color>> activeSegs;
        for (int i = 0; i < 4; ++i) {
            if (agyUsageView.familyTokens[size_t(i)] > 0)
                activeSegs.emplace_back(double(agyUsageView.familyTokens[size_t(i)]) / double(grandTotal), famCols[i]);
        }
        float gap = 4.f;
        float availW = w - gap * float(std::max<int>(0, int(activeSegs.size()) - 1));
        float curX = 0.f;
        for (size_t i = 0; i < activeSegs.size(); ++i) {
            float segW = (i + 1 == activeSegs.size()) ? std::max(4.f, w - curX)
                                                      : std::max(4.f, float(availW * activeSegs[i].first));
            fillRound(g, RectF(curX, fy + 24.f, segW, 8.f), 4.f, activeSegs[i].second);
            curX += segW + gap;
        }
    } else {
        drawRightAligned(g, L"所选时间范围暂无记录", RectF(200, fy, w - 200, 20), 11.f, c.secondary);
        fillRound(g, RectF(0, fy + 24.f, w, 8.f), 4.f, c.active);
    }

    // 4. 双组 Token 趋势曲线（按天 / 按小时）
    float ty = 242.f;
    drawHeading(g, agyUsageView.hourly ? L"双组每小时 Token 对比" : L"双组每日 Token 对比",
                RectF(0, ty, 240, 24), 15.f, c.ink);
    drawRightAligned(g, L"绿线：Gemini 组   ·   蓝线：Claude & GPT 组", RectF(w - 280, ty + 3, 280, 18), 11.f, c.secondary);

    RectF plot(44, ty + 32, w - 50, 102);
    int64_t maxBinVal = 0;
    for (const auto &b : agyUsageView.bins)
        maxBinVal = std::max({maxBinVal, b.geminiTokens, b.thirdPartyTokens});
    int64_t ceiling = std::max<int64_t>(1000, int64_t(std::ceil(double(maxBinVal) / 100000.0) * 100000.0));

    Pen grid(c.border, 1.f);
    for (int i = 0; i < 3; ++i) {
        float gy = plot.GetBottom() - plot.Height * i / 2.f;
        g.DrawLine(&grid, plot.X, gy, plot.GetRight(), gy);
        drawRightAligned(g, i == 0 ? L"0" : compactTokens(ceiling * i / 2), RectF(0, gy - 9, 38, 18), 10.f, c.muted);
    }

    if (!agyUsageView.bins.empty()) {
        size_t n = agyUsageView.bins.size();
        float step = n > 1 ? plot.Width / float(n - 1) : plot.Width;
        int labelEvery = n <= 7 ? 1 : (agyUsageView.hourly ? 4 : int(std::ceil(double(n) / 6.0)));
        std::vector<PointF> pGem, pCld;
        for (size_t i = 0; i < n; ++i) {
            const auto &b = agyUsageView.bins[i];
            float px = n > 1 ? (plot.X + step * float(i)) : (plot.X + plot.Width * 0.5f);
            pGem.emplace_back(px, plot.GetBottom() - plot.Height * float(double(b.geminiTokens) / double(ceiling)));
            pCld.emplace_back(px, plot.GetBottom() - plot.Height * float(double(b.thirdPartyTokens) / double(ceiling)));

            if (int(i) % labelEvery == 0 || i + 1 == n)
                drawUiText(g, b.label, RectF(px - 26, plot.GetBottom() + 5, 52, 18), 10.f, c.secondary, false, true);

            float hitL = i == 0 ? plot.X : px - step * 0.5f;
            float hitR = i + 1 == n ? plot.GetRight() : px + step * 0.5f;
            agyUsageView.hits.push_back({RectF(hitL, plot.Y, std::max(4.f, hitR - hitL), plot.Height + 22.f),
                                         AgyActPlotBin, int64_t(i), {}});
        }
        drawSmoothAreaCurve(g, pGem, gemGreen, 2.3f, true, plot.GetBottom());
        drawSmoothAreaCurve(g, pCld, cldBlue, 2.2f, true, plot.GetBottom());

        if (agyUsageView.hoveredBin >= 0 && agyUsageView.hoveredBin < int(n)) {
            size_t hi = size_t(agyUsageView.hoveredBin);
            const auto &hb = agyUsageView.bins[hi];
            float hx = pGem[hi].X;
            Pen marker(gemGreen, 1.f);
            marker.SetDashStyle(DashStyleDash);
            g.DrawLine(&marker, hx, plot.Y, hx, plot.GetBottom());
            SolidBrush gDot(gemGreen), cDot(cldBlue);
            g.FillEllipse(&gDot, hx - 3.5f, pGem[hi].Y - 3.5f, 7.f, 7.f);
            g.FillEllipse(&cDot, hx - 3.5f, pCld[hi].Y - 3.5f, 7.f, 7.f);

            std::wstring tip = hb.label + L" · 总 " + exactCommaTokens(hb.total.tokens.total()) +
                               L"（G " + compactTokens(hb.geminiTokens) + L" / 3P " + compactTokens(hb.thirdPartyTokens) + L"）";
            float tipW = 330.f;
            RectF tipBox(std::clamp(hx - tipW * 0.5f, plot.X, plot.GetRight() - tipW), plot.Y + 4.f, tipW, 25.f);
            drawSubGlassCard(g, tipBox, c, 6.f);
            drawUiText(g, tip, tipBox, 10.8f, c.ink, false, true);
        }
    }

    // 5. 过去一年 Token 活跃度热力图（复用统一风格，支持点击日期筛选）
    UsageView heatProxy;
    paintUsageHeatmap(g, c, gemGreen, cldBlue, heatProxy, agyUsageView.heat, today,
                      agyUsageView.coverageStart, agyUsageReport.partial, agyUsageView.selectedDay, w, 404.f, false);
    for (const auto &hh : heatProxy.hits) {
        if (hh.action == 21)
            agyUsageView.hits.push_back({hh.rect, AgyActHeatDay, hh.value, {}});
    }

    // 6. 分组明细表（[按项目 | 按模型 | 按会话] + 双色微缩占比条）
    drawHLine(g, c, 0, w, 586.f);
    RectF gProj(0, 596, 68, 26), gMod(76, 596, 68, 26), gSess(152, 596, 68, 26);
    drawPillButton(g, gProj, L"按项目", c, agyUsageView.group == 0, agyUsageView.hoveredAction == AgyActGroupProjects, 12.f);
    drawPillButton(g, gMod, L"按模型", c, agyUsageView.group == 1, agyUsageView.hoveredAction == AgyActGroupModels, 12.f);
    drawPillButton(g, gSess, L"按会话", c, agyUsageView.group == 2, agyUsageView.hoveredAction == AgyActGroupSessions, 12.f);
    agyUsageView.hits.push_back({gProj, AgyActGroupProjects, 0, {}});
    agyUsageView.hits.push_back({gMod, AgyActGroupModels, 1, {}});
    agyUsageView.hits.push_back({gSess, AgyActGroupSessions, 2, {}});

    std::wstring colTitle = !agyUsageView.project.empty()
                                ? (projectDisplayName(agyUsageView.project) + L" · 会话明细")
                                : (agyUsageView.group == 0 ? L"工作区项目（点击下钻查看会话）"
                                   : agyUsageView.group == 1 ? L"模型与分组归属"
                                                             : L"会话记录（点击查看 Token 分项）");
    drawUiText(g, colTitle, RectF(0, 628, w * 0.48f, 18), 11.f, c.secondary);
    drawUiText(g, L"双组占比 (G / 3P)", RectF(w * 0.50f, 628, 145, 18), 11.f, c.secondary);
    drawRightAligned(g, L"缓存命中", RectF(w * 0.70f, 628, 86, 18), 11.f, c.secondary);
    drawRightAligned(g, L"总 Token", RectF(w * 0.83f, 628, w * 0.17f, 18), 11.f, c.secondary);

    agyUsageView.groupPage = std::clamp(agyUsageView.groupPage, 0, std::max(0, (int(agyUsageView.groups.size()) - 1) / 5));
    size_t first = size_t(agyUsageView.groupPage) * 5;
    size_t shown = std::min<size_t>(5, agyUsageView.groups.size() - first);
    float ry = 648.f;
    for (size_t n = 0; n < shown; ++n) {
        size_t idx = first + n;
        const auto &row = agyUsageView.groups[idx];
        drawHLine(g, c, 0, w, ry);
        RectF rowRect(0, ry + 1, w, 48);
        if (agyUsageView.hoveredAction == AgyActGroupRow * 1000 + int(idx))
            fillRound(g, rowRect, 5.f, c.hover);

        drawUiText(g, row.title, RectF(4, ry + 4, w * 0.46f, 21), 13.f, c.ink, true);
        drawUiText(g, row.subtitle, RectF(4, ry + 26, w * 0.46f, 18), 10.5f, c.secondary);

        int64_t rowSum = std::max<int64_t>(1, row.total.tokens.total());
        float gShare = float(std::clamp(double(row.geminiTokens) / double(rowSum), 0.0, 1.0));
        float bx = w * 0.50f, bw = 104.f, by = ry + 20.f;
        if (gShare >= 0.995f) {
            fillRound(g, RectF(bx, by, bw, 5.f), 2.5f, gemGreen);
        } else if (gShare <= 0.005f) {
            fillRound(g, RectF(bx, by, bw, 5.f), 2.5f, cldBlue);
        } else {
            float gW = std::max(4.f, bw * gShare - 1.5f);
            float cW = std::max(4.f, bw - gW - 3.f);
            fillRound(g, RectF(bx, by, gW, 5.f), 2.5f, gemGreen);
            fillRound(g, RectF(bx + gW + 3.f, by, cW, 5.f), 2.5f, cldBlue);
        }
        drawUiText(g, std::to_wstring(int(std::round(gShare * 100.f))) + L"% G",
                   RectF(bx + bw + 7, ry + 13, 52, 20), 10.5f, c.secondary);

        double rHit = row.total.tokens.input > 0
                          ? (double(row.total.tokens.cached) * 100.0 / double(row.total.tokens.input))
                          : 0.0;
        drawRightAligned(g, formatPercent1(rHit), RectF(w * 0.70f, ry + 14, 86, 22), 12.f, gemGreen);
        drawRightAligned(g, compactTokens(row.total.tokens.total()), RectF(w * 0.83f, ry + 14, w * 0.17f, 22), 12.5f, c.ink, true);

        agyUsageView.hits.push_back({rowRect, AgyActGroupRow, int64_t(idx), row.key});
        ry += 50.f;
    }

    if (!shown) {
        std::wstring emptyMsg = scanning ? L"正在增量扫描本地 Antigravity 会话日志…"
                                         : (agyUsageReport.error.empty() ? L"所选日期范围没有本地会话记录。" : agyUsageReport.error);
        drawUiText(g, emptyMsg, RectF(0, 668, w, 44), 13.5f, c.secondary, false, true);
    }

    float bottomY = float(agyRowsEnd(agyUsageView));
    if (agyUsageView.groups.size() > 5) {
        size_t totalPages = (agyUsageView.groups.size() + 4) / 5;
        drawUiText(g, L"第 " + std::to_wstring(agyUsageView.groupPage + 1) + L" / " + std::to_wstring(totalPages) + L" 页",
                   RectF(0, bottomY + 10, 180, 24), 11.f, c.secondary);
        RectF bPrev(w - 172, bottomY + 8, 80, 27), bNext(w - 84, bottomY + 8, 84, 27);
        bool canPrev = agyUsageView.groupPage > 0;
        bool canNext = size_t((agyUsageView.groupPage + 1) * 5) < agyUsageView.groups.size();
        drawActionGlassBtn(g, bPrev, L"上一页", c, agyUsageView.hoveredAction == AgyActPrevPage, !canPrev, 11.5f);
        drawActionGlassBtn(g, bNext, L"下一页", c, agyUsageView.hoveredAction == AgyActNextPage, !canNext, 11.5f);
        if (canPrev) agyUsageView.hits.push_back({bPrev, AgyActPrevPage, 0, {}});
        if (canNext) agyUsageView.hits.push_back({bNext, AgyActNextPage, 0, {}});
        bottomY += 46.f;
    }

    if (agyUsageReport.partial || !agyUsageReport.error.empty()) {
        std::wstring warn = !agyUsageReport.error.empty()
                                ? agyUsageReport.error
                                : (agyUsageReport.pending ? L"正在后台补齐剩余历史会话文件…" : L"部分超大或损坏日志行已跳过。");
        drawUiText(g, warn, RectF(0, bottomY + 8, w, 28), 11.f, c.warning);
        bottomY += 42.f;
    }

    drawHLine(g, c, 0, w, bottomY + 10.f);
    drawUiText(g, L"统计来自本机 brain 会话日志（新增输入 + 缓存命中 + 模型输出），不读取登录凭证、不消耗额度。",
               RectF(0, bottomY + 20.f, w, 22), 11.f, c.secondary);
}

void SettingsWindow::antigravityPageHover(float x, float y) {
    int bin = -1;
    int act = 0;
    for (const auto &h : agyTabHits) {
        if (h.rect.Contains(x, y)) { act = h.action; break; }
    }
    if (!act && antigravityTab == 0) {
        for (const auto &h : agyUsageView.hits) {
            if (h.rect.Contains(x, y)) {
                if (h.action == AgyActPlotBin) bin = int(h.value);
                else if (h.action == AgyActGroupRow) act = AgyActGroupRow * 1000 + int(h.value);
                else act = h.action;
                break;
            }
        }
    }
    if (bin != agyUsageView.hoveredBin || act != agyUsageView.hoveredAction) {
        agyUsageView.hoveredBin = bin;
        agyUsageView.hoveredAction = act;
        InvalidateRect(content, nullptr, FALSE);
    }
}

void SettingsWindow::antigravityPageClick(float x, float y) {
    for (const auto &h : agyTabHits) {
        if (h.rect.Contains(x, y)) {
            int nextTab = (h.action == AgyActTabConfig) ? 1 : 0;
            if (nextTab != antigravityTab) {
                SendMessageW(antigravityStyle, CB_SHOWDROPDOWN, FALSE, 0);
                SendMessageW(antigravityInterval, CB_SHOWDROPDOWN, FALSE, 0);
                antigravityTab = nextTab;
                scroll = 0;
                if (antigravityTab == 0 && !agyUsageReport.updated) startAntigravityUsageScan();
                layout();
                InvalidateRect(content, nullptr, FALSE);
            }
            return;
        }
    }
    if (antigravityTab != 0) return;

    for (const auto &hit : agyUsageView.hits) {
        if (!hit.rect.Contains(x, y)) continue;
        switch (hit.action) {
        case AgyActRange7:
        case AgyActRange30:
            agyUsageView.days = hit.action == AgyActRange7 ? 7 : 30;
            agyUsageView.hourly = false;
            agyUsageView.selectedDay = 0;
            agyUsageView.groupPage = 0;
            agyUsageView.dirty = true;
            layout();
            InvalidateRect(content, nullptr, FALSE);
            return;
        case AgyActToggleHourly:
            agyUsageView.hourly = !agyUsageView.hourly;
            agyUsageView.groupPage = 0;
            agyUsageView.dirty = true;
            layout();
            InvalidateRect(content, nullptr, FALSE);
            return;
        case AgyActClearFilter:
            agyUsageView.selectedDay = 0;
            agyUsageView.project.clear();
            agyUsageView.hourly = false;
            agyUsageView.groupPage = 0;
            agyUsageView.dirty = true;
            layout();
            InvalidateRect(content, nullptr, FALSE);
            return;
        case AgyActRefreshLogs:
            startAntigravityUsageScan();
            return;
        case AgyActExportCsv:
        case AgyActImportCsv: {
            bool exporting = (hit.action == AgyActExportCsv);
            wchar_t file[32768] = L"Antigravity用量备份.csv";
            OPENFILENAMEW dialog{sizeof(dialog)};
            dialog.hwndOwner = window;
            dialog.lpstrFilter = L"Antigravity 数据备份 (*.csv)\0*.csv\0\0";
            dialog.lpstrFile = file;
            dialog.nMaxFile = 32768;
            dialog.lpstrDefExt = L"csv";
            dialog.Flags = OFN_EXPLORER | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST |
                           (exporting ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
            if (!(exporting ? GetSaveFileNameW(&dialog) : GetOpenFileNameW(&dialog))) return;
            try {
                AnalyticsBackup data{agyUsageReport, app->antigravityHistory};
                mergeUsageReport(data.usage, app->antigravityPopupUsage);
                if (exporting) {
                    if (!data.usage.available && data.history.samples.empty())
                        throw std::runtime_error("暂无已采集的 Antigravity 用量或额度历史。");
                    writeAnalyticsCsv(file, data);
                    openHelp(L"导出完成", L"已导出全部已采集的 Antigravity 会话用量与双组额度采样历史。");
                } else {
                    auto imported = readAnalyticsCsv(file);
                    auto archive = dataDirectory() / L"antigravity-restored-data.csv";
                    if (fs::exists(archive)) {
                        auto prev = readAnalyticsCsv(archive);
                        mergeUsageReport(data.usage, prev.usage);
                        mergeQuotaHistory(data.history, prev.history);
                    }
                    mergeUsageReport(data.usage, imported.usage);
                    mergeQuotaHistory(data.history, imported.history);
                    agyUsageCancel = true;
                    app->antigravityPopupUsageCancel = true;
                    if (agyUsageTask.valid()) {
                        agyUsageTask.wait();
                        try { mergeUsageReport(data.usage, agyUsageTask.get()); } catch (...) {}
                    }
                    if (app->antigravityPopupUsageTask.valid()) {
                        app->antigravityPopupUsageTask.wait();
                        try { mergeUsageReport(data.usage, app->antigravityPopupUsageTask.get()); } catch (...) {}
                    }
                    auto popupCopy = data.usage;
                    fs::create_directories(archive.parent_path());
                    writeAnalyticsCsv(archive, data);
                    agyUsageReport = std::move(data.usage);
                    app->antigravityHistory = std::move(data.history);
                    app->antigravityHistory.dirty = true;
                    app->antigravityPopupUsage = std::move(popupCopy);
                    agyUsageCancel = false;
                    app->antigravityPopupUsageCancel = false;
                    agyUsageNextScan = GetTickCount64() + 120000;
                    app->antigravityPopupUsageNextScan = GetTickCount64() + 120000;
                    agyUsageView.dirty = true;
                    layout();
                    InvalidateRect(content, nullptr, FALSE);
                    for (auto &overlay : app->overlays)
                        if (overlay->kind == WidgetKind::Antigravity && IsWindowVisible(overlay->details))
                            overlay->showAntigravityDetails();
                    openHelp(L"导入完成", L"Antigravity 用量与双组额度历史已合并保存，重复记录不会累加。");
                }
            } catch (const std::exception &err) {
                agyUsageCancel = false;
                app->antigravityPopupUsageCancel = false;
                openHelp(exporting ? L"导出失败" : L"导入失败", wide(err.what()));
            }
            return;
        }
        case AgyActGroupProjects:
        case AgyActGroupModels:
        case AgyActGroupSessions:
            agyUsageView.group = int(hit.value);
            agyUsageView.project.clear();
            agyUsageView.groupPage = 0;
            agyUsageView.dirty = true;
            layout();
            InvalidateRect(content, nullptr, FALSE);
            return;
        case AgyActPrevPage:
        case AgyActNextPage:
            agyUsageView.groupPage += (hit.action == AgyActNextPage ? 1 : -1);
            layout();
            InvalidateRect(content, nullptr, FALSE);
            return;
        case AgyActPlotBin:
            agyUsageView.hoveredBin = int(hit.value);
            InvalidateRect(content, nullptr, FALSE);
            return;
        case AgyActHeatDay:
            agyUsageView.selectedDay = (agyUsageView.selectedDay == hit.value) ? 0 : hit.value;
            agyUsageView.project.clear();
            agyUsageView.groupPage = 0;
            agyUsageView.dirty = true;
            layout();
            InvalidateRect(content, nullptr, FALSE);
            return;
        case AgyActGroupRow: {
            if (agyUsageView.group == 0) {
                // 点击工作区项目行：下钻查看该项目下的全部会话
                agyUsageView.project = hit.key;
                agyUsageView.group = 2;
                agyUsageView.groupPage = 0;
                agyUsageView.dirty = true;
                layout();
                InvalidateRect(content, nullptr, FALSE);
                return;
            }
            if (size_t(hit.value) >= agyUsageView.groups.size()) return;
            const auto &r = agyUsageView.groups[size_t(hit.value)];
            const auto &t = r.total;
            int64_t freshIn = std::max<int64_t>(0, t.tokens.input - t.tokens.cached - t.tokens.written);
            double hitPct = t.tokens.input > 0 ? (double(t.tokens.cached) * 100.0 / double(t.tokens.input)) : 0.0;
            std::wstring msg = r.title + L"\n" + r.subtitle +
                               L"\n\n总吞吐 Token：" + exactCommaTokens(t.tokens.total()) +
                               L"\n新增未缓存输入：" + compactTokens(freshIn) +
                               L"\n上下文缓存命中：" + compactTokens(t.tokens.cached) + L"（" + formatPercent1(hitPct) + L"）" +
                               L"\n模型输出：" + compactTokens(t.tokens.output) +
                               L"\n模型调用步数：" + std::to_wstring(t.requests) + L" 步" +
                               (r.subagents > 0 ? (L"  ·  子智能体调用 " + std::to_wstring(r.subagents) + L" 次") : L"");
            openHelp(agyUsageView.group == 2 ? L"会话用量明细" : L"模型用量明细", msg);
            return;
        }
        }
    }
}

void Application::refreshAntigravityPopupUsage() {
    pollAntigravityPopupUsage();
    if (testing || preview) {
        if (!antigravityPopupUsage.available) antigravityPopupUsage = demoAntigravityUsage(utcNow());
        return;
    }
    if (antigravityPopupUsageTask.valid() || GetTickCount64() < antigravityPopupUsageNextScan) return;
    antigravityPopupUsageCancel = false;
    UsageScanOptions options;
    options.home = antigravityBrainHome();
    options.cache = dataDirectory() / L"antigravity-popup-usage-cache.json";
    antigravityPopupUsageNextScan = GetTickCount64() + 120000;
    try {
        antigravityPopupUsageTask = std::async(std::launch::async, [this, options] {
            return scanAntigravityUsage(options, antigravityPopupUsageCancel);
        });
    } catch (...) {
        antigravityPopupUsage.error = L"无法启动本地 brain 日志读取";
    }
}

void Application::pollAntigravityPopupUsage() {
    if (!antigravityPopupUsageTask.valid() ||
        antigravityPopupUsageTask.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
        return;
    try {
        antigravityPopupUsage = antigravityPopupUsageTask.get();
        antigravityPopupUsageNextScan = GetTickCount64() + (antigravityPopupUsage.pending ? 1500 : 120000);
    } catch (...) {
        antigravityPopupUsage.error = L"无法读取本地 brain 会话日志";
    }
    for (auto &overlay : overlays)
        if (overlay->kind == WidgetKind::Antigravity && IsWindowVisible(overlay->details))
            overlay->showAntigravityDetails();
}

void Application::flushAntigravityHistory(bool final) {
    if (testing || preview) return;
    if (antigravityHistoryWrite.valid()) {
        if (!final && antigravityHistoryWrite.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            return;
        try {
            antigravityHistoryWrite.get();
            antigravityHistorySaveError = false;
        } catch (...) {
            antigravityHistory.dirty = true;
            antigravityHistorySaveError = true;
        }
    }
    if (!antigravityHistory.dirty || (!final && GetTickCount64() < antigravityHistorySaveAt)) return;
    auto data = antigravityHistory.toJson();
    auto file = dataDirectory() / L"antigravity-quota-history.json";
    antigravityHistory.dirty = false;
    antigravityHistorySaveAt = GetTickCount64() + 30000;
    if (final) {
        try { saveAnalyticsJson(file, data); } catch (...) { antigravityHistorySaveError = true; }
    } else {
        antigravityHistoryWrite = std::async(std::launch::async, [file, data = std::move(data)] {
            saveAnalyticsJson(file, data);
        });
    }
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
    if (observeAntigravityQuota(antigravityHistory, antigravity))
        flushAntigravityHistory();
    layoutWidgets();
    for (auto &overlay : overlays)
        if (overlay->kind == WidgetKind::Antigravity) {
            overlay->render();
            if (IsWindowVisible(overlay->details)) overlay->showAntigravityDetails();
        }
    if (settingsWindow && IsWindowVisible(settingsWindow->window) && settingsWindow->page == 6)
        InvalidateRect(settingsWindow->content, nullptr, FALSE);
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
                current.groups = previous.groups;
                current.plan = previous.plan;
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
