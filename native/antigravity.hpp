#pragma once
#include "analytics.hpp"
namespace quota {
const inline std::vector<std::string> AntigravityStyleIds = {"rows", "rings", "quad", "pills", "matrix"};
const inline std::vector<std::wstring> AntigravityStyleNames = {
    L"双分组双行（样式 A）", L"双同心环（样式 B）", L"四联圆环（样式 C）",
    L"双组双条（样式 D）", L"纯数字矩阵（样式 E）"};
constexpr int AntigravityIntervals[] = {60, 120, 300, 600};

struct AntigravityBucket {
    std::string id;
    std::string window;   // "5h" or "weekly"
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
    std::string plan;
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

// 模型家族分类：对应方案二统计页四色占比分段条（Carbon / Neon / Claude&GPT / Hydrogen与其他）
enum class AntigravityFamily { Carbon = 0, Neon = 1, ThirdParty = 2, OtherGemini = 3 };

int antigravityStyleIndex(const std::string &style);
int64_t parseIsoUtc(const std::string &text);
std::wstring antigravityResetLabel(int64_t resets, int64_t now = utcNow());
bool antigravityBinary(std::wstring name);
bool antigravityRunning();
fs::path findAgy(const std::wstring &configured);
fs::path antigravityBrainHome();
// 构造供 CreateProcessW(CREATE_UNICODE_ENVIRONMENT) 使用的子进程环境块，并注入或覆盖指定环境变量
std::vector<wchar_t> buildChildEnvironmentBlock(const wchar_t *baseBlock, const std::wstring &key,
                                                const std::wstring &value);
AntigravityState parseAntigravityUsage(const json &root, int64_t now = utcNow());
using AntigravityTransport = std::function<std::string(const fs::path &, std::atomic<bool> &)>;
AntigravityState readAntigravity(const fs::path &agyPath, std::atomic<bool> &stop,
                                 AntigravityTransport transport = {}, int64_t now = utcNow());

// 本地 brain 会话日志扫描、模型归属识别与双组额度历史采样
bool isAntigravityThirdPartyModel(const std::string &model);
AntigravityFamily classifyAntigravityFamily(const std::string &model);
std::wstring formatAntigravityModelShort(const std::string &model);
int parseAntigravitySubagents(const std::string &tier);
std::string encodeAntigravitySubagents(int count);
std::string antigravityHistoryAccount();
UsageReport scanAntigravityUsage(const UsageScanOptions &options, std::atomic<bool> &cancel);
bool observeAntigravityQuota(QuotaHistory &history, const AntigravityState &state, int64_t now = utcNow());
std::vector<QuotaSample> antigravityQuotaSeries(const QuotaHistory &history, const AntigravityState &state,
                                                bool thirdParty, bool weekly, int64_t now = utcNow());
UsageReport demoAntigravityUsage(int64_t now);
QuotaHistory demoAntigravityHistory(const AntigravityState &state, int64_t now);

int antigravityTests(std::ostream &log);
int antigravityUiTests(const fs::path &directory);
} // namespace quota
