#pragma once
#include "core.hpp"
namespace quota {
const inline std::vector<std::string> AntigravityStyleIds = {"rows", "rings", "quad", "pills", "matrix"};
const inline std::vector<std::wstring> AntigravityStyleNames = {
    L"双分组双行（样式 A）", L"双同心环（样式 B）", L"四联圆环（样式 C）",
    L"双组双条（样式 D）", L"纯数字矩阵（样式 E）"};
constexpr int AntigravityIntervals[] = {60, 120, 300, 600};

struct AntigravityBucket {
    std::string id;
    std::string window; // "5h" or "weekly"
    double remaining = 0; // 0..100
    int64_t resets = 0;   // UTC unix timestamp; 0 if inactive/1970
};

struct AntigravityGroup {
    std::string name;
    std::optional<AntigravityBucket> hour;
    std::optional<AntigravityBucket> week;
};

struct AntigravityState {
    std::vector<AntigravityGroup> groups;
    int64_t updated = 0;
    std::wstring error = L"等待读取";
    bool available = false;
    const AntigravityGroup *gemini() const;
    const AntigravityGroup *thirdParty() const;
};

struct AntigravityUpdate {
    int generation = 0;
    AntigravityState state;
    int session = 0;
};

int antigravityStyleIndex(const std::string &style);
int64_t parseIsoUtc(const std::string &text);
std::wstring antigravityResetLabel(int64_t resets, int64_t now = utcNow());
bool antigravityBinary(std::wstring name);
bool antigravityRunning();
fs::path findAgy(const std::wstring &configured);
AntigravityState parseAntigravityUsage(const json &root, int64_t now = utcNow());
using AntigravityTransport = std::function<std::string(const fs::path &, std::atomic<bool> &)>;
AntigravityState readAntigravity(const fs::path &agyPath, std::atomic<bool> &stop,
                                 AntigravityTransport transport = {}, int64_t now = utcNow());
int antigravityTests(std::ostream &log);
int antigravityUiTests(const fs::path &directory);
} // namespace quota
