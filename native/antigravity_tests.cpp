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
    if (app.antigravityActive || countAgyOverlays() != 0)
        throw std::runtime_error("Antigravity widget should stay hidden when process stopped and alwaysShow is false");
    log << "PASS Antigravity widget stays hidden when stopped\n";
    ++passed;

    running = true;
    app.checkAntigravity(true);
    if (!app.antigravityActive || countAgyOverlays() == 0)
        throw std::runtime_error("Antigravity widget should appear when process is running");
    log << "PASS Antigravity widget appears automatically when running\n";
    ++passed;

    running = false;
    app.settings.antigravityAlwaysShow = true;
    app.checkAntigravity(true);
    if (!app.antigravityActive || countAgyOverlays() == 0)
        throw std::runtime_error("Antigravity widget should stay visible when alwaysShow is true");
    log << "PASS Antigravity alwaysShow keeps widget visible when stopped\n";
    ++passed;

    int64_t now = utcNow();
    AntigravityState demo;
    demo.available = true;
    demo.error.clear();
    demo.updated = now;
    demo.groups = {
        {"Gemini Models", AntigravityBucket{"gemini-5h", "5h", 93.0, now + 2 * 3600 + 11 * 60},
         AntigravityBucket{"gemini-weekly", "weekly", 98.0, now + 6 * 86400 + 21 * 3600}},
        {"Claude and GPT models", AntigravityBucket{"3p-5h", "5h", 100.0, 0},
         AntigravityBucket{"3p-weekly", "weekly", 100.0, 0}}
    };
    app.antigravity = demo;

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
    log << "PASS Rendered all 5 Antigravity taskbar widget styles\n";
    ++passed;

    // Render details popup (dark & light)
    for (auto &o : app.overlays) {
        if (o->kind == WidgetKind::Antigravity) {
            o->settings.darkAppearance = true;
            o->showAntigravityDetails(directory / L"antigravity-details-dark-simulated.png");
            o->settings.darkAppearance = false;
            o->showAntigravityDetails(directory / L"antigravity-details-light-simulated.png");
            o->hideDetails();
            break;
        }
    }
    log << "PASS Rendered Antigravity hover details popup (dark & light)\n";
    ++passed;

    // Render Settings page 6 (Antigravity)
    app.showSettings();
    if (!app.settingsWindow) throw std::runtime_error("Settings window failed to open");
    app.settingsWindow->selectPage(6);
    if (app.settingsWindow->page != 6) throw std::runtime_error("Antigravity settings page failed to activate");
    app.settingsWindow->capture(directory / L"antigravity-settings-light-simulated.png");
    app.settingsWindow->draft.darkAppearance = true;
    app.settingsWindow->applyAppearance();
    app.settingsWindow->capture(directory / L"antigravity-settings-dark-simulated.png");
    log << "PASS Rendered Antigravity settings page (light & dark)\n";
    ++passed;

    return passed;
}
} // namespace quota
