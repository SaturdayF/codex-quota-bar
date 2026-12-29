#include "app.hpp"
namespace quota {
int antigravityTests(std::ostream &log) {
    int passed = 0;
    auto check = [&](bool ok, const char *name) {
        if (!ok) throw std::runtime_error(std::string("Antigravity test failed: ") + name);
        log << "PASS " << name << "\n";
        ++passed;
    };

    const int64_t now = parseIsoUtc("2026-12-08T13:08:00Z");
    check(now > 1700000000, "parseIsoUtc parses valid UTC timestamp");
    check(parseIsoUtc("1970-01-01T00:00:00Z") == 0, "parseIsoUtc treats 1970 epoch as inactive");

    const std::string sampleRaw = R"({
      "status": "SUCCESS",
      "command": {
        "name": "usage",
        "data": {
          "groups": [
            {
              "name": "Gemini Models",
              "buckets": [
                {"id": "gemini-weekly", "window": "weekly", "remaining_fraction": 0.959111, "reset_time": "2026-12-15T09:52:06Z"},
                {"id": "gemini-5h", "window": "5h", "remaining_fraction": 0.856444, "reset_time": "2026-12-08T14:52:06Z"}
              ]
            },
            {
              "name": "Claude and GPT models",
              "buckets": [
                {"id": "3p-weekly", "window": "weekly", "remaining_fraction": 1, "reset_time": "1970-01-01T00:00:00Z"},
                {"id": "3p-5h", "window": "5h", "remaining_fraction": 1, "reset_time": "1970-01-01T00:00:00Z"}
              ]
            }
          ]
        }
      }
    })";

    std::atomic<bool> stop{false};
    auto parsed = readAntigravity({}, stop, [&](const fs::path &, std::atomic<bool> &) { return sampleRaw; }, now);
    check(parsed.available && parsed.error.empty(), "readAntigravity parses agy usage --json");
    check(parsed.groups.size() == 2, "readAntigravity extracts 2 model groups");
    check(parsed.gemini() && parsed.gemini()->hour && std::round(parsed.gemini()->hour->remaining) == 86,
          "Gemini 5h remaining rounds to 86%");
    check(parsed.gemini() && parsed.gemini()->week && std::round(parsed.gemini()->week->remaining) == 96,
          "Gemini weekly remaining rounds to 96%");
    check(parsed.thirdParty() && parsed.thirdParty()->hour && std::round(parsed.thirdParty()->hour->remaining) == 100,
          "Claude/GPT 5h remaining is 100%");
    check(parsed.thirdParty() && parsed.thirdParty()->week && parsed.thirdParty()->week->resets == 0,
          "Claude/GPT inactive 1970 reset_time maps to 0");

    check(antigravityResetLabel(parsed.gemini()->week->resets, now) == L"6d 20h",
          "antigravityResetLabel formats days and hours");
    check(antigravityResetLabel(parsed.gemini()->hour->resets, now) == L"1h 44m",
          "antigravityResetLabel formats hours and minutes");
    check(antigravityResetLabel(0, now).empty(), "antigravityResetLabel hides inactive reset");

    auto bad = readAntigravity({}, stop, [](const fs::path &, std::atomic<bool> &) { return "not json"; }, now);
    check(!bad.available && !bad.error.empty(), "readAntigravity handles invalid output gracefully");

    check(antigravityBinary(L"Antigravity.exe") && antigravityBinary(L"agy.exe") && !antigravityBinary(L"codex.exe"),
          "antigravityBinary matches Antigravity and agy executables");

    // 子进程环境块构造：注入 AGY_CLI_DISABLE_AUTO_UPDATE=true，覆盖旧值并保留盘符隐藏变量
    const wchar_t baseEnv[] = L"=C:=C:\\Work\0PATH=C:\\Windows\0agy_cli_disable_auto_update=false\0USER=test\0";
    auto envBlock = buildChildEnvironmentBlock(baseEnv, L"AGY_CLI_DISABLE_AUTO_UPDATE", L"true");
    std::vector<std::wstring> envEntries;
    for (size_t pos = 0; pos < envBlock.size() && envBlock[pos] != L'\0';) {
        std::wstring item(&envBlock[pos]);
        pos += item.size() + 1;
        envEntries.push_back(std::move(item));
    }
    check(envBlock.size() >= 2 && envBlock[envBlock.size() - 1] == L'\0' && envBlock[envBlock.size() - 2] == L'\0',
          "buildChildEnvironmentBlock terminates with double NUL");
    check(envEntries.size() == 4 && envEntries[0] == L"=C:=C:\\Work" &&
              envEntries[1] == L"AGY_CLI_DISABLE_AUTO_UPDATE=true" &&
              envEntries[2] == L"PATH=C:\\Windows" && envEntries[3] == L"USER=test",
          "buildChildEnvironmentBlock overrides target key case-insensitively and preserves order");

    // 模型归属与家族分类检查
    check(!isAntigravityThirdPartyModel("gemini-4-carbon-high") &&
              !isAntigravityThirdPartyModel("gemini-4-neon-xhigh") &&
              isAntigravityThirdPartyModel("claude-sonnet-4-5") &&
              isAntigravityThirdPartyModel("gpt-5.4"),
          "isAntigravityThirdPartyModel separates Gemini vs Claude/GPT pools");
    check(classifyAntigravityFamily("gemini-4-carbon-high") == AntigravityFamily::Carbon &&
              classifyAntigravityFamily("gemini-4-neon-xhigh") == AntigravityFamily::Neon &&
              classifyAntigravityFamily("claude-sonnet-4-5") == AntigravityFamily::ThirdParty &&
              classifyAntigravityFamily("gemini-4-hydrogen") == AntigravityFamily::OtherGemini,
          "classifyAntigravityFamily maps 4 family segments");

    // 双组额度历史采样与恢复检查
    QuotaHistory qHist;
    check(observeAntigravityQuota(qHist, parsed, now) && qHist.samples.size() == 4,
          "observeAntigravityQuota records active and inactive buckets");
    check(!observeAntigravityQuota(qHist, parsed, now + 30),
          "observeAntigravityQuota deduplicates unchanged samples within 3 minutes");
    auto parsedNext = parsed;
    parsedNext.updated = now + 240;
    parsedNext.groups[0].hour->remaining = 79.5;
    check(observeAntigravityQuota(qHist, parsedNext, now + 240),
          "observeAntigravityQuota records updated remaining percentage");
    auto gem5hSeries = antigravityQuotaSeries(qHist, parsedNext, false, false, now + 240);
    auto cld5hSeries = antigravityQuotaSeries(qHist, parsedNext, true, false, now + 240);
    check(gem5hSeries.size() >= 2 && std::abs(gem5hSeries.back().remaining - 79.5) < 1e-6,
          "antigravityQuotaSeries returns active 5h cycle points");
    check(!cld5hSeries.empty() && std::abs(cld5hSeries.back().remaining - 100.0) < 1e-6,
          "antigravityQuotaSeries preserves inactive 100% bucket points");

    // 本地 brain 会话 transcript.jsonl 增量扫描与 CSV 备份恢复检查
    fs::path fixture = fs::temp_directory_path() /
                       (L"agy-brain-fixture-" + std::to_wstring(GetCurrentProcessId()) + L"-" +
                        std::to_wstring(GetTickCount64()));
    fs::path convLogs = fixture / L"brain" / L"conv-alpha-123" / L".system_generated" / L"logs";
    fs::create_directories(convLogs);
    {
        std::ofstream tr(convLogs / L"transcript.jsonl", std::ios::binary);
        tr << R"({"step_index":0,"source":"USER_EXPLICIT","type":"USER_INPUT","created_at":"2026-12-08T10:00:00Z","content":"<USER_REQUEST>\n实现双组看板与缓存统计\n</USER_REQUEST>"})" << "\n";
        tr << R"({"step_index":1,"source":"MODEL","type":"PLANNER_RESPONSE","created_at":"2026-12-08T10:00:05Z","model":"gemini-4-carbon-high","input_tokens":10000,"cache_read_tokens":40000,"output_tokens":1200,"tool_calls":[{"name":"read_file","args":{"Path":"\"E:\\\\DemoWorkspace\\\\app\\\\main.cpp\""}},{"name":"invoke_subagent","args":{}}]})" << "\n";
        tr << R"({"step_index":2,"source":"MODEL","type":"PLANNER_RESPONSE","created_at":"2026-12-08T10:05:10Z","model":"claude-sonnet-4-5","input_tokens":5000,"cache_read_tokens":15000,"output_tokens":800})" << "\n";
    }
    UsageScanOptions scanOpts;
    scanOpts.home = fixture / L"brain";
    scanOpts.cache = fixture / L"agy-cache.json";
    scanOpts.now = now;
    auto report1 = scanAntigravityUsage(scanOpts, stop);
    check(report1.available && report1.entries.size() == 2,
          "scanAntigravityUsage parses PLANNER_RESPONSE records");
    // 总吞吐 = (10000+40000+1200) + (5000+15000+800) = 72000，缓存 = 55000
    auto tot1 = report1.total();
    check(tot1.tokens.total() == 72000 && tot1.tokens.cached == 55000 && tot1.requests == 2,
          "scanAntigravityUsage maps uncached input + cache_read_tokens into TokenUsage invariant");
    check(report1.titles["conv-alpha-123"] == u8"实现双组看板与缓存统计",
          "scanAntigravityUsage extracts clean USER_REQUEST title");
    check(report1.entries[0].project == "E:/DemoWorkspace/app" &&
              parseAntigravitySubagents(report1.entries[0].tier) == 1,
          "scanAntigravityUsage infers workspace directory and subagent count");

    // 追加一行验证增量 offset 缓存读取，以及 CSV 导出/恢复兼容性
    {
        std::ofstream tr(convLogs / L"transcript.jsonl", std::ios::binary | std::ios::app);
        tr << R"({"step_index":3,"source":"MODEL","type":"PLANNER_RESPONSE","created_at":"2026-12-08T10:10:00Z","model":"gemini-4-neon-xhigh","input_tokens":2000,"cache_read_tokens":8000,"output_tokens":500})" << "\n";
    }
    auto report2 = scanAntigravityUsage(scanOpts, stop);
    check(report2.entries.size() == 3 && report2.total().tokens.total() == 82500,
          "scanAntigravityUsage incrementally reads appended transcript turns");

    fs::path csvFile = fixture / L"agy-backup.csv";
    writeAnalyticsCsv(csvFile, AnalyticsBackup{report2, qHist});
    auto restoredCsv = readAnalyticsCsv(csvFile);
    check(restoredCsv.usage.entries.size() == 3 && restoredCsv.history.samples.size() == qHist.samples.size(),
          "Antigravity usage and quota history round-trip through AnalyticsBackup CSV");
    std::error_code rmEc;
    fs::remove_all(fixture, rmEc);

    Settings s;
    s.antigravityEnabled = false;
    s.antigravityAlwaysShow = true;
    s.antigravityStyle = "pills";
    s.antigravityScale = 1.25;
    s.antigravityInterval = 120;
    s.antigravityPath = L"E:\\antigravity\\cli\\bin\\agy.exe";
    auto restored = Settings::fromJson(s.toJson());
    check(!restored.antigravityEnabled && restored.antigravityAlwaysShow && restored.antigravityStyle == "pills" &&
              std::abs(restored.antigravityScale - 1.25) < 1e-6 &&
              restored.antigravityInterval == 120 && restored.antigravityPath == L"E:\\antigravity\\cli\\bin\\agy.exe",
          "Settings round-trip preserves Antigravity options");

    json fallbackJson = {{"AntigravityStyle", "unknown"}};
    check(Settings::fromJson(fallbackJson).antigravityStyle == "rows",
          "Unknown AntigravityStyle falls back to default Style A (rows)");

    return passed;
}

int antigravityUiTests(const fs::path &directory) {
    fs::create_directories(directory);
    std::ofstream log(directory / L"antigravity-checks.txt");
    int passed = antigravityTests(log);
    auto check = [&](bool ok, const char *name) {
        if (!ok) throw std::runtime_error(std::string("Antigravity UI test failed: ") + name);
        log << "PASS " << name << "\n";
        ++passed;
    };

    Application app(false, true);
    app.settings.antigravityEnabled = true;
    app.settings.antigravityAlwaysShow = false;
    app.settings.antigravityStyle = "rows";

    bool running = false;
    app.antigravityProcessProbe = [&] { return running; };
    app.checkAntigravity(true);
    auto countAgyOverlays = [&] {
        int n = 0;
        for (const auto &o : app.overlays)
            if (o->kind == WidgetKind::Antigravity) ++n;
        return n;
    };
    check(!app.antigravityActive && countAgyOverlays() == 0,
          "Antigravity widget stays hidden when stopped");

    running = true;
    app.checkAntigravity(true);
    check(app.antigravityActive && countAgyOverlays() > 0,
          "Antigravity widget appears automatically when running");

    running = false;
    app.settings.antigravityAlwaysShow = true;
    app.checkAntigravity(true);
    check(app.antigravityActive && countAgyOverlays() > 0,
          "Antigravity alwaysShow keeps widget visible when stopped");

    int64_t now = utcNow();
    AntigravityState demo;
    demo.available = true;
    demo.error.clear();
    demo.updated = now;
    demo.groups = {
        {"Gemini Models", AntigravityBucket{"gemini-5h", "5h", 86.0, now + 2 * 3600 + 11 * 60},
         AntigravityBucket{"gemini-weekly", "weekly", 94.0, now + 6 * 86400 + 21 * 3600}},
        {"Claude and GPT models", AntigravityBucket{"3p-5h", "5h", 72.0, now + 3 * 3600 + 35 * 60},
         AntigravityBucket{"3p-weekly", "weekly", 88.0, now + 5 * 86400 + 13 * 3600}}
    };
    app.antigravity = demo;
    app.antigravityPopupUsage = demoAntigravityUsage(now);
    app.antigravityHistory = demoAntigravityHistory(demo, now);

    // Render all 5 taskbar styles (simulated data)
    for (size_t i = 0; i < AntigravityStyleIds.size(); ++i) {
        Settings st = app.settings;
        st.antigravityStyle = AntigravityStyleIds[i];
        st.backgroundOpacity = 70;
        st.darkAppearance = true;
        auto layout = antigravityLayout(demo, st, 96, 40);
        Surface surface(layout.width, layout.height);
        paintAntigravity(surface, demo, st, false);
        surface.save(directory / (L"antigravity-style-" + wide(AntigravityStyleIds[i]) + L"-simulated.png"));
    }
    check(true, "Rendered all 5 Antigravity taskbar widget styles");

    // 方案二悬浮详情浮窗测试（浅色/深色、5h/周切换、7 天曲线悬停提示）
    for (auto &o : app.overlays) {
        if (o->kind == WidgetKind::Antigravity) {
            o->settings.darkAppearance = false;
            o->showAntigravityDetails(directory / L"antigravity-details-light-simulated.png");
            check(!o->agyCard.hits.empty(), "Scheme 2 popup exposes interactive hit targets");

            // 模拟点击「每周」胶囊切换双组周额度历史
            auto wkHit = std::find_if(o->agyCard.hits.begin(), o->agyCard.hits.end(),
                                      [](const AnalyticsHit &h) { return h.action == 2 && h.value == 1; });
            check(wkHit != o->agyCard.hits.end(), "Scheme 2 popup exposes weekly history switch");
            float d = o->monitor.dpi / 96.f;
            SendMessageW(o->details, WM_LBUTTONUP, 0,
                         MAKELPARAM(int((wkHit->rect.X + 4) * d), int((wkHit->rect.Y + 4) * d)));
            check(o->agyCard.weeklyHistory, "Clicking weekly pill switches dual-track quota history");

            // 模拟悬停近 7 天双组曲线
            auto dayHit = std::find_if(o->agyCard.hits.begin(), o->agyCard.hits.end(),
                                       [](const AnalyticsHit &h) { return h.action == 6 && h.value == 3; });
            check(dayHit != o->agyCard.hits.end(), "Scheme 2 popup exposes 7-day curve hover bins");
            SendMessageW(o->details, WM_MOUSEMOVE, 0,
                         MAKELPARAM(int((dayHit->rect.X + 4) * d), int((dayHit->rect.Y + 8) * d)));
            check(o->agyCard.hoveredDay == 3, "Hovering 7-day curve activates date tooltip");
            o->showAntigravityDetails(directory / L"antigravity-details-hover-light-simulated.png");

            o->agyCard.hoveredDay = -1;
            o->agyCard.weeklyHistory = false;
            o->settings.darkAppearance = true;
            o->showAntigravityDetails(directory / L"antigravity-details-dark-simulated.png");
            o->hideDetails();
            break;
        }
    }

    // 方案二合一式「Antigravity」设置页测试（Tab 0 用量统计 + Tab 1 组件与 CLI 设置）
    app.showSettings();
    check(app.settingsWindow != nullptr, "Settings window opens");
    auto &ui = *app.settingsWindow;
    ui.selectPage(6);
    check(ui.page == 6 && ui.antigravityTab == 0, "Antigravity page defaults to Tab 0 (Usage Analytics)");
    check(!IsWindowVisible(GetDlgItem(ui.content, 280)),
          "Tab 0 hides CLI/widget native child controls cleanly");
    check(ui.agyUsageView.total.tokens.total() > 0 && ui.agyUsageView.geminiTokens > 0 &&
              ui.agyUsageView.thirdPartyTokens > 0 && !ui.agyUsageView.groups.empty(),
          "Scheme 2 analytics prepares dual-group totals and project rows");

    ui.capture(directory / L"antigravity-usage-light-simulated.png");

    // 点击项目行下钻到该项目会话明细
    auto projHit = std::find_if(ui.agyUsageView.hits.begin(), ui.agyUsageView.hits.end(),
                                [](const AnalyticsHit &h) { return h.action == 932; });
    check(projHit != ui.agyUsageView.hits.end(), "Project table exposes row hit targets");
    auto pRect = projHit->rect;
    ui.antigravityPageClick(pRect.X + 6, pRect.Y + 6);
    check(ui.agyUsageView.group == 2 && !ui.agyUsageView.project.empty(),
          "Clicking a project row drills down into its conversations");
    ui.capture(directory / L"antigravity-usage-sessions-light-simulated.png");

    // 点击「返回全部」恢复项目全览
    auto clearHit = std::find_if(ui.agyUsageView.hits.begin(), ui.agyUsageView.hits.end(),
                                 [](const AnalyticsHit &h) { return h.action == 906; });
    check(clearHit != ui.agyUsageView.hits.end(), "Drill-down exposes Clear Filter pill");
    ui.antigravityPageClick(clearHit->rect.X + 4, clearHit->rect.Y + 4);
    ui.agyUsageView.group = 0;
    ui.agyUsageView.dirty = true;
    ui.layout();

    // 深色模式渲染
    ui.draft.darkAppearance = true;
    ui.applyAppearance();
    ui.capture(directory / L"antigravity-usage-dark-simulated.png");

    // 点击顶部右上角胶囊切换到 Tab 1（组件与 CLI 设置）
    check(ui.agyTabHits.size() == 2, "Top header exposes segmented tab switch");
    auto configTabRect = ui.agyTabHits[1].rect;
    ui.antigravityPageClick(configTabRect.X + 10, configTabRect.Y + 10);
    check(ui.antigravityTab == 1 && IsWindowVisible(GetDlgItem(ui.content, 280)),
          "Clicking Component & CLI tab reveals native Antigravity settings controls");
    ui.capture(directory / L"antigravity-config-dark-simulated.png");

    ui.draft.darkAppearance = false;
    ui.applyAppearance();
    ui.capture(directory / L"antigravity-config-light-simulated.png");

    return passed;
}
} // namespace quota
