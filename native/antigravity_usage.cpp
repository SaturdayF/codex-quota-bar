#include "antigravity.hpp"
#include <array>
#include <unordered_map>

namespace quota {
namespace {
constexpr int64_t MaxAgyTokens = INT64_MAX / 16;
constexpr size_t MaxAgyLine = 2 * 1024 * 1024;
constexpr size_t MaxAgyCache = 32 * 1024 * 1024;
constexpr size_t MaxAgyEntries = 140000;

std::string lowerAsciiCopy(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return s;
}

std::string safeString(const json &j, const char *key, size_t limit = 2048) {
    auto it = j.find(key);
    if (it == j.end() || !it->is_string()) return {};
    auto v = it->get<std::string>();
    if (v.size() > limit) v.resize(limit);
    return v;
}

bool safeAddTokens(int64_t &target, int64_t delta) {
    if (delta < 0 || target > MaxAgyTokens - delta) return false;
    target += delta;
    return true;
}

std::string normalizePathKey(const fs::path &p) {
    auto w = p.lexically_normal().wstring();
    std::replace(w.begin(), w.end(), L'\\', L'/');
    std::transform(w.begin(), w.end(), w.begin(), [](wchar_t c) { return wchar_t(::towlower(c)); });
    while (w.size() > 3 && w.back() == L'/') w.pop_back();
    return utf8(w);
}

// 按 Unicode 宽字符边界截断会话标题，避免截断多字节 UTF-8 导致 CSV 校验失败
std::string cleanSessionTitle(const std::string &raw) {
    std::string body = raw;
    auto openTag = body.find("<USER_REQUEST>");
    if (openTag != std::string::npos) {
        openTag += 14;
        auto closeTag = body.find("</USER_REQUEST>", openTag);
        body = closeTag != std::string::npos ? body.substr(openTag, closeTag - openTag) : body.substr(openTag);
    } else {
        auto metaPos = body.find("<ADDITIONAL_METADATA>");
        if (metaPos != std::string::npos) body.resize(metaPos);
    }
    std::istringstream stream(body);
    std::string line;
    while (std::getline(stream, line)) {
        while (!line.empty() && (unsigned char)line.back() <= 32) line.pop_back();
        size_t first = 0;
        while (first < line.size() && ((unsigned char)line[first] <= 32 || line[first] == '#')) ++first;
        line.erase(0, first);
        if (line.empty()) continue;
        // 跳过引用标签前缀（如 @[Quote]），保留用户真实意图文本
        if (line.rfind("@[", 0) == 0) {
            auto endBracket = line.find(']');
            if (endBracket != std::string::npos && endBracket + 1 < line.size()) {
                size_t after = endBracket + 1;
                while (after < line.size() && (unsigned char)line[after] <= 32) ++after;
                line.erase(0, after);
            }
        }
        if (line.empty() || line[0] == '<') continue;
        for (char &ch : line)
            if ((unsigned char)ch < 32) ch = ' ';
        std::wstring w = wide(line);
        if (w.empty()) continue;
        if (w.size() > 46) w = w.substr(0, 45) + L"…";
        return utf8(w);
    }
    return {};
}

// 解包 transcript.jsonl 中可能被二次 JSON 字符串转义的路径参数
std::string unwrapToolArgString(const json &val) {
    if (!val.is_string()) return {};
    std::string s = val.get<std::string>();
    if (s.size() >= 2 && s.front() == '"' && s.back() == '"') {
        auto inner = json::parse(s, nullptr, false);
        if (inner.is_string()) s = inner.get<std::string>();
    }
    return s;
}

bool isIgnoredInternalPath(const std::string &lowerSlashPath) {
    if (lowerSlashPath.empty()) return true;
    for (const char *marker : {"/.gemini/", "/.agents/", "/appdata/local/temp", "/appdata/roaming", "/tmp/", "c:/windows/"}) {
        if (lowerSlashPath.find(marker) != std::string::npos) return true;
    }
    return false;
}

// 从工具访问路径推断所属工作区根目录：优先匹配向上的 .git 仓库根，其次回退到公共父目录
std::string resolveWorkspaceDir(const std::string &rawPath, std::unordered_map<std::string, std::string> &gitCache) {
    if (rawPath.empty() || rawPath.size() > 4096) return {};
    std::wstring w = wide(rawPath);
    std::replace(w.begin(), w.end(), L'\\', L'/');
    // 仅接受带盘符或绝对根路径，过滤相对文件名噪音
    bool absolute = (w.size() >= 3 && std::iswalpha(w[0]) && w[1] == L':' && w[2] == L'/') ||
                    (!w.empty() && w[0] == L'/');
    if (!absolute) return {};

    fs::path p(w);
    p = p.lexically_normal();
    std::string low = lowerAsciiCopy(utf8(w));
    if (isIgnoredInternalPath(low)) return {};

    std::error_code ec;
    fs::path dir = p;
    if (fs::is_regular_file(p, ec) || (!fs::is_directory(p, ec) && p.has_extension()))
        dir = p.parent_path();
    if (dir.empty()) return {};

    std::wstring dirW = dir.wstring();
    std::replace(dirW.begin(), dirW.end(), L'\\', L'/');
    while (dirW.size() > 3 && dirW.back() == L'/') dirW.pop_back();
    std::string dirUtf8 = utf8(dirW);
    std::string cacheKey = lowerAsciiCopy(dirUtf8);
    auto hit = gitCache.find(cacheKey);
    if (hit != gitCache.end()) return hit->second;

    fs::path probe(dirW);
    std::string resolved = dirUtf8;
    for (int depth = 0; depth < 6 && !probe.empty(); ++depth) {
        if (fs::exists(probe / L".git", ec)) {
            std::wstring rootW = probe.wstring();
            std::replace(rootW.begin(), rootW.end(), L'\\', L'/');
            while (rootW.size() > 3 && rootW.back() == L'/') rootW.pop_back();
            resolved = utf8(rootW);
            break;
        }
        auto parent = probe.parent_path();
        if (parent == probe) break;
        probe = parent;
    }
    if (gitCache.size() < 4096) gitCache[cacheKey] = resolved;
    return resolved;
}

std::string commonDirectoryPrefix(const std::string &a, const std::string &b) {
    if (a.empty()) return b;
    if (b.empty()) return a;
    std::string la = lowerAsciiCopy(a), lb = lowerAsciiCopy(b);
    if (la == lb) return a;
    if (la.size() < lb.size() && lb.rfind(la + "/", 0) == 0) return a;
    if (lb.size() < la.size() && la.rfind(lb + "/", 0) == 0) return b;
    size_t lastSlash = std::string::npos;
    size_t n = std::min(la.size(), lb.size());
    for (size_t i = 0; i < n; ++i) {
        if (la[i] != lb[i]) break;
        if (la[i] == '/') lastSlash = i;
    }
    if (lastSlash == std::string::npos || lastSlash <= 2) return a;
    return a.substr(0, lastSlash);
}

std::string computeAnchor(const fs::path &file, uint64_t offset) {
    std::ifstream in(file, std::ios::binary);
    if (!in) return {};
    size_t head = size_t(std::min<uint64_t>(offset, 256));
    std::string buf(head, '\0');
    in.read(buf.data(), std::streamsize(head));
    if (size_t(in.gcount()) != head) return {};
    if (offset > head) {
        size_t tail = size_t(std::min<uint64_t>(offset - head, 128));
        in.seekg(std::streamoff(offset - tail));
        std::string end(tail, '\0');
        in.read(end.data(), std::streamsize(tail));
        if (size_t(in.gcount()) != tail) return {};
        buf += end;
    }
    return privateKey(buf + ":" + std::to_string(offset));
}

struct AgyFileCache {
    std::string path, anchor, session, title, project;
    bool explicitProject = false, partial = false, skipping = false;
    uint64_t offset = 0, size = 0;
    int64_t stamp = 0, attempt = 0;
    std::vector<UsageEntry> rows;
};

json agyFileToJson(const AgyFileCache &f) {
    json rows = json::array();
    for (const auto &r : f.rows) {
        rows.push_back({r.at, {r.tokens.input, r.tokens.cached, r.tokens.written, r.tokens.output, r.tokens.reasoning},
                        r.model, r.tier, r.requests});
    }
    return {{"path", f.path}, {"anchor", f.anchor}, {"session", f.session}, {"title", f.title},
            {"project", f.project}, {"explicitProject", f.explicitProject}, {"partial", f.partial},
            {"skipping", f.skipping}, {"offset", f.offset}, {"size", f.size},
            {"stamp", f.stamp}, {"attempt", f.attempt}, {"rows", rows}};
}

AgyFileCache agyFileFromJson(const json &j) {
    AgyFileCache f;
    f.path = safeString(j, "path", 32768);
    f.anchor = safeString(j, "anchor", 128);
    f.session = safeString(j, "session", 160);
    f.title = safeString(j, "title", 512);
    f.project = safeString(j, "project", 32768);
    f.explicitProject = j.value("explicitProject", false);
    f.partial = j.value("partial", false);
    f.skipping = j.value("skipping", false);
    f.offset = j.at("offset").get<uint64_t>();
    f.size = j.at("size").get<uint64_t>();
    f.stamp = j.at("stamp").get<int64_t>();
    f.attempt = j.value("attempt", int64_t(0));
    if (f.path.empty() || f.offset > f.size || !j.at("rows").is_array() || j["rows"].size() > 40000)
        throw std::runtime_error("Invalid Antigravity usage cache");
    for (const auto &a : j["rows"]) {
        if (!a.is_array() || a.size() != 5 || !a[1].is_array() || a[1].size() != 5)
            throw std::runtime_error("Invalid Antigravity cache row");
        const auto &tk = a[1];
        UsageEntry r;
        r.at = a[0].get<int64_t>();
        r.tokens = {tk[0].get<int64_t>(), tk[1].get<int64_t>(), tk[2].get<int64_t>(),
                    tk[3].get<int64_t>(), tk[4].get<int64_t>()};
        r.model = a[2].get<std::string>();
        r.tier = a[3].get<std::string>();
        r.requests = a[4].get<int>();
        if (r.at <= 0 || r.at > 253402300799LL || !r.tokens.valid() || r.model.size() > 160 || r.tier.size() > 40 || r.requests < 0)
            throw std::runtime_error("Invalid Antigravity token entry");
        f.rows.push_back(std::move(r));
    }
    return f;
}

void processTranscriptLine(AgyFileCache &f, const std::string &line, int64_t oldest, int64_t now,
                           std::unordered_map<std::string, std::string> &gitCache) {
    // 快速跳过占大多数体积的工具结果行（GENERIC），避免无谓的 JSON 反序列化
    if (line.find("PLANNER_RESPONSE") == std::string::npos && line.find("USER_INPUT") == std::string::npos)
        return;
    auto j = json::parse(line, nullptr, false);
    if (!j.is_object()) { f.partial = true; return; }

    for (const char *pKey : {"project", "cwd", "workspace"}) {
        if (!f.explicitProject && j.contains(pKey) && j[pKey].is_string()) {
            std::wstring pw = wide(j[pKey].get<std::string>());
            std::replace(pw.begin(), pw.end(), L'\\', L'/');
            while (pw.size() > 3 && pw.back() == L'/') pw.pop_back();
            if (!pw.empty()) {
                f.project = utf8(pw);
                f.explicitProject = true;
            }
        }
    }

    std::string type = safeString(j, "type", 64);
    if (type == "USER_INPUT") {
        if (f.title.empty() && j.contains("content") && j["content"].is_string()) {
            f.title = cleanSessionTitle(j["content"].get<std::string>());
        }
        return;
    }
    if (type != "PLANNER_RESPONSE") return;

    auto readNonNeg = [&](const char *k, int64_t &out, bool required) {
        auto it = j.find(k);
        if (it == j.end()) { out = 0; return !required; }
        if (!it->is_number_integer()) return false;
        int64_t v = it->get<int64_t>();
        if (v < 0 || v > MaxAgyTokens) return false;
        out = v;
        return true;
    };

    int64_t freshInput = 0, cacheRead = 0, cacheWrite = 0, output = 0;
    if (!readNonNeg("input_tokens", freshInput, true) || !readNonNeg("output_tokens", output, true)) {
        f.partial = true;
        return;
    }
    if (!readNonNeg("cache_read_tokens", cacheRead, false)) { f.partial = true; return; }
    if (cacheRead == 0) readNonNeg("cached_input_tokens", cacheRead, false);
    if (!readNonNeg("cache_write_tokens", cacheWrite, false)) { f.partial = true; return; }

    // Antigravity 的 input_tokens 为未缓存的新增输入；TokenUsage::input 约定为总输入（含缓存子集）
    int64_t totalInput = 0;
    if (!safeAddTokens(totalInput, freshInput) || !safeAddTokens(totalInput, cacheRead) ||
        !safeAddTokens(totalInput, cacheWrite)) {
        f.partial = true;
        return;
    }
    TokenUsage tok{totalInput, cacheRead, cacheWrite, output, 0};
    if (!tok.valid() || tok.total() <= 0) return;

    std::string ts = safeString(j, "created_at", 80);
    if (ts.empty()) ts = safeString(j, "timestamp", 80);
    int64_t at = parseUsageTime(ts);
    if (!at || at > now + 300) { f.partial = true; return; }

    int subagents = 0;
    if (j.contains("tool_calls") && j["tool_calls"].is_array()) {
        for (const auto &tc : j["tool_calls"]) {
            if (!tc.is_object()) continue;
            std::string name = safeString(tc, "name", 80);
            if (name == "invoke_subagent") ++subagents;
            if (!f.explicitProject && tc.contains("args") && tc["args"].is_object()) {
                const auto &args = tc["args"];
                for (const char *ak : {"Path", "TargetFile", "SearchPath", "DirectoryPath", "Cwd"}) {
                    auto ait = args.find(ak);
                    if (ait != args.end()) {
                        std::string candidate = resolveWorkspaceDir(unwrapToolArgString(*ait), gitCache);
                        if (!candidate.empty())
                            f.project = f.project.empty() ? candidate : commonDirectoryPrefix(f.project, candidate);
                    }
                }
            }
        }
    }

    if (at < oldest) return;
    if (f.rows.size() >= 40000) { f.partial = true; return; }

    UsageEntry entry;
    entry.at = at;
    entry.tokens = tok;
    entry.model = safeString(j, "model", 160);
    entry.tier = encodeAntigravitySubagents(subagents);
    entry.requests = 1;
    f.rows.push_back(std::move(entry));
}

void scanTranscriptFile(AgyFileCache &f, const fs::path &path, const UsageScanOptions &options, size_t &remaining,
                        ULONGLONG deadline, int64_t oldest, int64_t now, std::atomic<bool> &cancel,
                        std::unordered_map<std::string, std::string> &gitCache) {
    std::ifstream input(path, std::ios::binary);
    if (!input) { f.partial = true; return; }
    input.seekg(std::streamoff(f.offset));
    std::array<char, 65536> buffer{};
    std::string line;
    bool over = f.skipping;
    uint64_t pos = f.offset;
    size_t spent = 0;
    while (remaining && spent < options.fileByteBudget && !cancel && GetTickCount64() < deadline) {
        size_t chunk = std::min({buffer.size(), remaining, options.fileByteBudget - spent});
        input.read(buffer.data(), std::streamsize(chunk));
        size_t n = size_t(input.gcount());
        if (!n) break;
        remaining -= n;
        spent += n;
        for (size_t i = 0; i < n; ++i) {
            char c = buffer[i];
            ++pos;
            if (c == '\n') {
                if (!over) {
                    if (!line.empty() && line.back() == '\r') line.pop_back();
                    processTranscriptLine(f, line, oldest, now, gitCache);
                } else {
                    f.partial = true;
                }
                line.clear();
                over = false;
                f.offset = pos;
                f.skipping = false;
            } else if (!over) {
                if (line.size() >= MaxAgyLine) {
                    line.clear();
                    over = true;
                    f.partial = true;
                } else {
                    line += c;
                }
            }
        }
        // 若文件末尾最后一行尚未写入换行符则保留 offset 等待下次补齐；仅当单行超长时跳过
        if (over) {
            f.offset = pos;
            f.skipping = true;
        } else if (input.eof() && !line.empty()) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            processTranscriptLine(f, line, oldest, now, gitCache);
            f.offset = pos;
            line.clear();
        }
    }
    f.anchor = computeAnchor(path, f.offset);
}

} // namespace

fs::path antigravityBrainHome() {
    wchar_t buf[MAX_PATH]{};
    if (GetEnvironmentVariableW(L"USERPROFILE", buf, MAX_PATH) > 0)
        return fs::path(buf) / L".gemini" / L"antigravity" / L"brain";
    wchar_t drive[64]{}, homePath[MAX_PATH]{};
    if (GetEnvironmentVariableW(L"HOMEDRIVE", drive, 64) > 0 &&
        GetEnvironmentVariableW(L"HOMEPATH", homePath, MAX_PATH) > 0)
        return (fs::path(drive) / homePath) / L".gemini" / L"antigravity" / L"brain";
    return {};
}

bool isAntigravityThirdPartyModel(const std::string &model) {
    auto low = lowerAsciiCopy(model);
    if (low.empty()) return false;
    for (const char *kw : {"claude", "sonnet", "opus", "haiku", "gpt", "o1-", "o3-", "o4-", "anthropic", "openai", "3p"}) {
        if (low.find(kw) != std::string::npos) return true;
    }
    return false;
}

AntigravityFamily classifyAntigravityFamily(const std::string &model) {
    if (isAntigravityThirdPartyModel(model)) return AntigravityFamily::ThirdParty;
    auto low = lowerAsciiCopy(model);
    if (low.find("carbon") != std::string::npos) return AntigravityFamily::Carbon;
    if (low.find("neon") != std::string::npos) return AntigravityFamily::Neon;
    return AntigravityFamily::OtherGemini;
}

std::wstring formatAntigravityModelShort(const std::string &model) {
    if (model.empty()) return L"未知模型";
    auto low = lowerAsciiCopy(model);
    auto effortSuffix = [&]() -> std::wstring {
        if (low.find("xhigh") != std::string::npos || low.find("extra") != std::string::npos) return L" Extra";
        if (low.find("-high") != std::string::npos) return L" High";
        if (low.find("-medium") != std::string::npos) return L" Med";
        if (low.find("-low") != std::string::npos) return L" Low";
        return L"";
    };
    if (low.find("carbon") != std::string::npos) return L"Carbon" + effortSuffix();
    if (low.find("neon") != std::string::npos) return L"Neon" + effortSuffix();
    if (low.find("hydrogen") != std::string::npos) return L"Hydrogen" + effortSuffix();
    if (low.find("orchestrator") != std::string::npos) return L"Orchestrator";
    if (low.find("sonnet-4-5") != std::string::npos || low.find("sonnet-4.5") != std::string::npos) return L"Claude Sonnet 4.5";
    if (low.find("sonnet") != std::string::npos) return L"Claude Sonnet";
    if (low.find("opus") != std::string::npos) return L"Claude Opus";
    if (low.find("haiku") != std::string::npos) return L"Claude Haiku";
    std::wstring raw = wide(model);
    return raw.size() > 22 ? raw.substr(0, 21) + L"…" : raw;
}

int parseAntigravitySubagents(const std::string &tier) {
    if (tier.rfind("sub:", 0) != 0 || tier.size() <= 4) return 0;
    int val = 0;
    for (size_t i = 4; i < tier.size(); ++i) {
        if (tier[i] < '0' || tier[i] > '9' || val > 100000) return 0;
        val = val * 10 + (tier[i] - '0');
    }
    return val;
}

std::string encodeAntigravitySubagents(int count) {
    return count > 0 ? ("sub:" + std::to_string(std::min(count, 99999))) : std::string();
}

std::string antigravityHistoryAccount() {
    static const std::string key = privateKey("antigravity-local");
    return key;
}

UsageReport scanAntigravityUsage(const UsageScanOptions &given, std::atomic<bool> &cancel) {
    UsageScanOptions o = given;
    if (o.home.empty()) o.home = antigravityBrainHome();
    if (!o.now) o.now = utcNow();

    UsageReport report;
    report.updated = o.now;
    report.oldest = shiftLocalDay(localDay(o.now), -364);
    const ULONGLONG deadline = GetTickCount64() + o.timeBudgetMs;

    std::map<std::string, AgyFileCache> cache;
    std::error_code ec;
    if (!o.cache.empty() && fs::is_regular_file(o.cache, ec) && fs::file_size(o.cache, ec) <= MaxAgyCache) {
        std::ifstream in(o.cache, std::ios::binary);
        auto saved = json::parse(in, nullptr, false);
        if (saved.is_object() && saved.value("schema", 0) == 1 &&
            saved.value("home", std::string()) == privateKey(normalizePathKey(o.home)) &&
            saved.contains("files") && saved["files"].is_array()) {
            for (const auto &v : saved["files"]) {
                try {
                    auto f = agyFileFromJson(v);
                    if (cache.size() < o.fileLimit) cache.emplace(f.path, std::move(f));
                } catch (...) {}
            }
        }
    }

    struct Source {
        fs::path path;
        std::string key, session;
        uint64_t size = 0;
        int64_t stamp = 0;
    };
    std::vector<Source> files;
    std::set<std::string> seen;

    if (!o.home.empty() && fs::is_directory(o.home, ec)) {
        report.available = true;
        fs::directory_iterator it(o.home, fs::directory_options::skip_permission_denied, ec), end;
        while (it != end && !cancel && GetTickCount64() < deadline && files.size() < o.fileLimit) {
            std::error_code itemEc;
            const auto entryPath = it->path();
            if (it->is_directory(itemEc)) {
                std::string convId = utf8(entryPath.filename().wstring());
                // 定向读取标准会话 transcript.jsonl，跳过庞大的 steps/chunks/transcript_full.jsonl
                fs::path candidate = entryPath / L".system_generated" / L"logs" / L"transcript.jsonl";
                if (!fs::is_regular_file(candidate, itemEc))
                    candidate = entryPath / L"transcript.jsonl";
                if (fs::is_regular_file(candidate, itemEc)) {
                    auto sz = fs::file_size(candidate, itemEc);
                    auto st = fs::last_write_time(candidate, itemEc).time_since_epoch().count();
                    auto key = normalizePathKey(candidate);
                    if (!itemEc && seen.insert(key).second)
                        files.push_back({candidate, key, convId, sz, st});
                }
            } else if (it->is_regular_file(itemEc) && entryPath.extension() == L".jsonl") {
                std::string convId = utf8(entryPath.stem().wstring());
                auto sz = it->file_size(itemEc);
                auto st = it->last_write_time(itemEc).time_since_epoch().count();
                auto key = normalizePathKey(entryPath);
                if (!itemEc && seen.insert(key).second)
                    files.push_back({entryPath, key, convId, sz, st});
            }
            it.increment(ec);
            if (ec) { report.partial = true; ec.clear(); }
        }
        if (it != end) report.partial = true;
    }

    if (cancel) return report;
    bool incompleteDiscovery = report.partial;
    std::sort(files.begin(), files.end(), [&](const Source &a, const Source &b) {
        auto ai = cache.find(a.key), bi = cache.find(b.key);
        int64_t aa = ai == cache.end() ? 0 : ai->second.attempt;
        int64_t bb = bi == cache.end() ? 0 : bi->second.attempt;
        return aa != bb ? aa < bb : a.stamp > b.stamp;
    });

    size_t remaining = o.byteBudget;
    std::unordered_map<std::string, std::string> gitCache;
    std::map<std::string, AgyFileCache> current;
    for (const auto &src : files) {
        if (cancel) break;
        AgyFileCache f;
        auto old = cache.find(src.key);
        if (old != cache.end()) f = std::move(old->second);
        bool reset = f.path.empty() || src.size < f.offset || (src.stamp != f.stamp && src.size <= f.size) ||
                     (f.offset && computeAnchor(src.path, f.offset) != f.anchor);
        if (reset) {
            f = {};
            f.path = src.key;
            f.session = src.session;
        }
        if (f.session.empty()) f.session = src.session.empty() ? privateKey(src.key).substr(0, 24) : src.session;
        f.size = src.size;
        f.stamp = src.stamp;
        if (f.offset < src.size && remaining && GetTickCount64() < deadline) {
            f.attempt = o.now;
            scanTranscriptFile(f, src.path, o, remaining, deadline, report.oldest, o.now, cancel, gitCache);
        }
        f.rows.erase(std::remove_if(f.rows.begin(), f.rows.end(),
                                    [&](const UsageEntry &r) { return r.at < report.oldest; }),
                     f.rows.end());
        if (f.offset < src.size) ++report.pending;
        if (f.partial) report.partial = true;
        current.emplace(src.key, std::move(f));
    }

    if (incompleteDiscovery) {
        for (auto &pair : cache)
            if (!seen.count(pair.first) && !pair.second.path.empty())
                current.emplace(pair.first, std::move(pair.second));
    }
    if (cancel) return report;

    for (const auto &pair : current) {
        const auto &f = pair.second;
        if (!f.title.empty()) report.titles[f.session] = f.title;
        for (auto r : f.rows) {
            if (report.entries.size() >= MaxAgyEntries) { report.partial = true; break; }
            r.session = f.session;
            r.project = f.project;
            r.account = antigravityHistoryAccount();
            report.entries.push_back(std::move(r));
        }
    }
    std::stable_sort(report.entries.begin(), report.entries.end(),
                     [](const UsageEntry &a, const UsageEntry &b) { return a.at < b.at; });

    report.files = current.size();
    report.partial = report.partial || report.pending > 0 || report.skipped > 0;
    if (!report.entries.empty()) report.available = true;

    if (!o.cache.empty() && !cancel) {
        json persisted = json::array();
        size_t totalRows = 0;
        for (const auto &pair : current) {
            totalRows += pair.second.rows.size();
            if (totalRows > MaxAgyEntries) { report.partial = true; break; }
            persisted.push_back(agyFileToJson(pair.second));
        }
        json root = {{"schema", 1}, {"home", privateKey(normalizePathKey(o.home))}, {"files", persisted}};
        if (root.dump().size() <= MaxAgyCache) {
            try { saveAnalyticsJson(o.cache, root); }
            catch (...) { report.error = L"统计可用，但本地缓存保存失败"; }
        }
        auto archive = o.cache.parent_path() / L"antigravity-restored-data.csv";
        if (fs::exists(archive, ec)) {
            try { mergeUsageReport(report, readAnalyticsCsv(archive).usage); }
            catch (...) { report.error = L"CSV 恢复档案不可读，已保留当前本地统计。"; }
        }
    }

    if (!report.available && report.error.empty())
        report.error = L"未找到 Antigravity 本地 brain 会话日志；运行对话后可在此查看。";
    return report;
}

bool observeAntigravityQuota(QuotaHistory &history, const AntigravityState &state, int64_t now) {
    if (!state.available || !state.error.empty() || state.updated <= 0 || state.updated > now + 300)
        return false;
    const std::string account = antigravityHistoryAccount();
    struct Target {
        const char *id;
        const char *label;
        int minutes;
        const std::optional<AntigravityBucket> *bucket;
    };
    const auto *gem = state.gemini();
    const auto *cld = state.thirdParty();
    std::vector<Target> targets;
    if (gem) {
        targets.push_back({"gemini:5h", u8"Gemini · 5 小时", 300, &gem->hour});
        targets.push_back({"gemini:weekly", u8"Gemini · 每周", 10080, &gem->week});
    }
    if (cld) {
        targets.push_back({"3p:5h", u8"Claude/GPT · 5 小时", 300, &cld->hour});
        targets.push_back({"3p:weekly", u8"Claude/GPT · 每周", 10080, &cld->week});
    }

    bool added = false;
    for (const auto &t : targets) {
        if (!t.bucket || !t.bucket->has_value()) continue;
        const auto &b = **t.bucket;
        bool active = b.resets > state.updated;
        std::string plan = active ? "active" : "inactive";
        // 未激活重置的桶（如 100% 且 reset_time 为 1970）保存合法正窗口终点，兼容 CSV 与 JSON 校验约束
        int64_t reset = active ? b.resets : (state.updated + int64_t(t.minutes) * 60);
        double rem = std::clamp(b.remaining, 0.0, 100.0);

        auto prev = std::find_if(history.samples.rbegin(), history.samples.rend(),
                                 [&](const QuotaSample &s) { return s.account == account && s.id == t.id; });
        if (prev != history.samples.rend()) {
            if (state.updated <= prev->at) continue;
            bool sameCycle = (!active && prev->plan == "inactive") ||
                             (active && prev->plan == "active" && std::abs(prev->reset - reset) <= 180);
            if (sameCycle && state.updated - prev->at < 180 && std::abs(prev->remaining - rem) < 0.05)
                continue;
        }
        history.samples.push_back({account, plan, t.id, t.label, state.updated, reset, t.minutes, rem});
        added = true;
    }

    int64_t oldest = now - 366LL * 86400;
    history.samples.erase(std::remove_if(history.samples.begin(), history.samples.end(),
                                         [&](const QuotaSample &s) { return s.at < oldest; }),
                          history.samples.end());
    if (history.samples.size() > 24000)
        history.samples.erase(history.samples.begin(),
                              history.samples.begin() + std::ptrdiff_t(history.samples.size() - 24000));
    history.dirty = history.dirty || added;
    return added;
}

std::vector<QuotaSample> antigravityQuotaSeries(const QuotaHistory &history, const AntigravityState &state,
                                                bool thirdParty, bool weekly, int64_t now) {
    std::vector<QuotaSample> out;
    const auto *grp = thirdParty ? state.thirdParty() : state.gemini();
    if (!grp) return out;
    const auto &opt = weekly ? grp->week : grp->hour;
    if (!opt) return out;

    const std::string account = antigravityHistoryAccount();
    const std::string id = std::string(thirdParty ? "3p:" : "gemini:") + (weekly ? "weekly" : "5h");
    const int minutes = weekly ? 10080 : 300;
    const int64_t span = int64_t(minutes) * 60;

    if (opt->resets > 0) {
        int64_t end = opt->resets;
        int64_t start = end - span;
        for (const auto &s : history.samples) {
            if (s.account == account && s.id == id && s.plan == "active" &&
                std::abs(s.reset - end) <= 180 && s.at >= start && s.at <= end) {
                out.push_back(s);
            }
        }
        int64_t liveAt = state.updated > 0 ? state.updated : now;
        if (liveAt >= start && liveAt <= end && (out.empty() || liveAt > out.back().at)) {
            out.push_back({account, "active", id, "", liveAt, end, minutes, std::clamp(opt->remaining, 0.0, 100.0)});
        }
    } else {
        int64_t liveAt = state.updated > 0 ? state.updated : now;
        int64_t start = liveAt - span;
        for (const auto &s : history.samples) {
            if (s.account == account && s.id == id && s.at >= start && s.at <= liveAt) {
                out.push_back(s);
            }
        }
        if (out.empty() || liveAt > out.back().at) {
            out.push_back({account, "inactive", id, "", liveAt, liveAt + span, minutes, std::clamp(opt->remaining, 0.0, 100.0)});
        }
    }
    return out;
}

UsageReport demoAntigravityUsage(int64_t now) {
    UsageReport r;
    r.available = true;
    r.updated = now;
    int64_t today = localDay(now);
    r.oldest = shiftLocalDay(today, -29);
    r.files = 36;
    const char *projects[3] = {
        "E:/Github_project/codex-quota-bar",
        "E:/Github_project/paper-search",
        "E:/Projects/agently-mail"
    };
    const char *models[4] = {
        "gemini-4-carbon-high",
        "gemini-4-neon-xhigh",
        "claude-sonnet-4-5",
        "gemini-4-hydrogen"
    };
    const char *titles[4] = {
        u8"新增 Antigravity 双组用量看板与历史曲线",
        u8"多源学术文献检索并发限流与缓存重构",
        u8"邮件附件自动归档与规则过滤脚本",
        u8"安装包自检夹具与毛玻璃高分屏适配"
    };
    for (int d = 0; d < 30; ++d) {
        if (d % 8 == 2) continue;
        int64_t dayStart = shiftLocalDay(today, d - 29);
        int turns = 3 + (d % 4);
        for (int s = 0; s < turns; ++s) {
            int64_t at = dayStart + (9 + s * 2) * 3600 + 900;
            if (at > now) at = now - (turns - s) * 180;
            if (at < dayStart) continue;
            UsageEntry e;
            e.at = at;
            e.session = "agy-demo-" + std::to_string(d) + "-" + std::to_string(s / 2);
            e.project = projects[(d + s) % 3];
            int mIdx = (s == 2 || (d + s) % 5 == 0) ? 2 : (s == 1 ? 1 : (s == 3 ? 3 : 0));
            e.model = models[mIdx];
            int64_t fresh = 38000 + d * 1400 + s * 6500;
            int64_t cached = 220000 + d * 9500 + s * 34000;
            int64_t outTok = 6200 + s * 1900;
            e.tokens = {fresh + cached, cached, 0, outTok, 0};
            e.tier = encodeAntigravitySubagents((d + s) % 4 == 0 ? 1 : 0);
            e.requests = 1;
            e.account = antigravityHistoryAccount();
            r.entries.push_back(std::move(e));
            r.titles[r.entries.back().session] = titles[(d + s) % 4];
        }
    }
    return r;
}

QuotaHistory demoAntigravityHistory(const AntigravityState &state, int64_t now) {
    QuotaHistory h;
    const std::string account = antigravityHistoryAccount();
    auto populate = [&](const char *id, const char *label, int minutes, const std::optional<AntigravityBucket> &b) {
        if (!b) return;
        int64_t span = int64_t(minutes) * 60;
        int64_t end = b->resets > now ? b->resets : (now + span / 2);
        int64_t start = end - span;
        int64_t cur = std::clamp(now, start + 60, end);
        for (int i = 0; i <= 8; ++i) {
            int64_t at = start + (cur - start) * i / 8;
            double ratio = double(i) / 8.0;
            // 轻微非线性采样曲线，贴近真实开发波峰波谷
            double curved = std::pow(ratio, 1.15);
            double rem = 100.0 - (100.0 - b->remaining) * curved;
            h.samples.push_back({account, b->resets > 0 ? "active" : "inactive",
                                 id, label, at, end, minutes, std::clamp(rem, 0.0, 100.0)});
        }
    };
    if (const auto *gem = state.gemini()) {
        populate("gemini:5h", u8"Gemini · 5 小时", 300, gem->hour);
        populate("gemini:weekly", u8"Gemini · 每周", 10080, gem->week);
    }
    if (const auto *cld = state.thirdParty()) {
        populate("3p:5h", u8"Claude/GPT · 5 小时", 300, cld->hour);
        populate("3p:weekly", u8"Claude/GPT · 每周", 10080, cld->week);
    }
    return h;
}

} // namespace quota
