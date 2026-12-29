#include "antigravity.hpp"
#include <ctime>
namespace quota {
static std::string lowerAscii(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) { return char(std::tolower(c)); });
    return value;
}

static std::wstring lowerWide(std::wstring value) {
    std::transform(value.begin(), value.end(), value.begin(), ::towlower);
    return value;
}

int antigravityStyleIndex(const std::string &style) {
    auto it = std::find(AntigravityStyleIds.begin(), AntigravityStyleIds.end(), style);
    return it == AntigravityStyleIds.end() ? 0 : int(it - AntigravityStyleIds.begin());
}

const AntigravityGroup *AntigravityState::gemini() const {
    for (const auto &g : groups) {
        auto n = lowerAscii(g.name);
        if (n.find("gemini") != std::string::npos) return &g;
    }
    return groups.empty() ? nullptr : &groups[0];
}

const AntigravityGroup *AntigravityState::thirdParty() const {
    const auto *gem = gemini();
    for (const auto &g : groups) {
        if (&g == gem) continue;
        auto n = lowerAscii(g.name);
        if (n.find("claude") != std::string::npos || n.find("gpt") != std::string::npos ||
            n.find("3p") != std::string::npos)
            return &g;
    }
    for (const auto &g : groups)
        if (&g != gem) return &g;
    return nullptr;
}

int64_t parseIsoUtc(const std::string &text) {
    if (text.size() < 19) return 0;
    int y = 0, mo = 0, d = 0, h = 0, mi = 0, s = 0;
    if (std::sscanf(text.c_str(), "%d-%d-%dT%d:%d:%d", &y, &mo, &d, &h, &mi, &s) != 6) return 0;
    if (y <= 1970 && mo <= 1 && d <= 1) return 0;
    std::tm tm{};
    tm.tm_year = y - 1900;
    tm.tm_mon = mo - 1;
    tm.tm_mday = d;
    tm.tm_hour = h;
    tm.tm_min = mi;
    tm.tm_sec = s;
    auto t = _mkgmtime(&tm);
    return t > 0 ? int64_t(t) : 0;
}

std::wstring antigravityResetLabel(int64_t resets, int64_t now) {
    if (resets <= 0 || resets <= now) return L"";
    int64_t diff = resets - now;
    int64_t days = diff / 86400;
    int64_t hours = (diff % 86400) / 3600;
    int64_t minutes = (diff % 3600) / 60;
    if (days > 0) return std::to_wstring(days) + L"d " + std::to_wstring(hours) + L"h";
    if (hours > 0) return std::to_wstring(hours) + L"h " + std::to_wstring(minutes) + L"m";
    return std::to_wstring(std::max<int64_t>(1, minutes)) + L"m";
}

bool antigravityBinary(std::wstring name) {
    name = lowerWide(std::move(name));
    return name == L"antigravity.exe" || name == L"agy.exe";
}

bool antigravityRunning() {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return false;
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    bool found = false;
    if (Process32FirstW(snap, &entry)) {
        do {
            if (antigravityBinary(entry.szExeFile)) {
                found = true;
                break;
            }
        } while (Process32NextW(snap, &entry));
    }
    CloseHandle(snap);
    return found;
}

fs::path findAgy(const std::wstring &configured) {
    auto existsFile = [](const fs::path &p) {
        std::error_code ec;
        return !p.empty() && fs::is_regular_file(p, ec);
    };
    if (!configured.empty()) {
        fs::path custom(configured);
        if (existsFile(custom)) return custom;
    }
    wchar_t found[MAX_PATH]{};
    if (SearchPathW(nullptr, L"agy.exe", nullptr, MAX_PATH, found, nullptr) > 0) {
        fs::path fromPath(found);
        if (existsFile(fromPath)) return fromPath;
    }
    std::vector<fs::path> candidates;
    candidates.push_back(L"E:\\antigravity\\cli\\bin\\agy.exe");
    wchar_t localAppData[MAX_PATH]{};
    if (GetEnvironmentVariableW(L"LOCALAPPDATA", localAppData, MAX_PATH) > 0) {
        fs::path base(localAppData);
        candidates.push_back(base / L"agy" / L"bin" / L"agy.exe");
        candidates.push_back(base / L"Programs" / L"agy" / L"agy.exe");
    }
    wchar_t profile[MAX_PATH]{};
    if (GetEnvironmentVariableW(L"USERPROFILE", profile, MAX_PATH) > 0) {
        fs::path home(profile);
        candidates.push_back(home / L".local" / L"bin" / L"agy.exe");
        candidates.push_back(home / L".agy" / L"bin" / L"agy.exe");
    }
    for (const auto &c : candidates)
        if (existsFile(c)) return c;
    return {};
}

AntigravityState parseAntigravityUsage(const json &root, int64_t now) {
    AntigravityState state;
    if (!root.is_object()) {
        state.error = L"返回格式无效";
        return state;
    }
    if (root.contains("status") && root["status"].is_string() && root["status"].get<std::string>() != "SUCCESS") {
        state.error = L"查询失败：" + wide(root["status"].get<std::string>());
        return state;
    }
    const json *groupsNode = nullptr;
    if (root.contains("command") && root["command"].is_object()) {
        const auto &cmd = root["command"];
        if (cmd.contains("data") && cmd["data"].is_object()) {
            const auto &dataNode = cmd["data"];
            if (dataNode.contains("plan") && dataNode["plan"].is_string())
                state.plan = dataNode["plan"].get<std::string>();
            else if (dataNode.contains("tier") && dataNode["tier"].is_string())
                state.plan = dataNode["tier"].get<std::string>();
            if (dataNode.contains("groups") && dataNode["groups"].is_array())
                groupsNode = &dataNode["groups"];
        }
    } else if (root.contains("groups") && root["groups"].is_array()) {
        if (root.contains("plan") && root["plan"].is_string())
            state.plan = root["plan"].get<std::string>();
        groupsNode = &root["groups"];
    }
    if (!groupsNode) {
        state.error = L"未找到额度分组数据";
        return state;
    }
    for (const auto &g : *groupsNode) {
        if (!g.is_object()) continue;
        AntigravityGroup group;
        group.name = g.value("name", std::string());
        if (g.contains("buckets") && g["buckets"].is_array()) {
            for (const auto &b : g["buckets"]) {
                if (!b.is_object()) continue;
                AntigravityBucket bucket;
                bucket.id = b.value("id", std::string());
                bucket.window = lowerAscii(b.value("window", std::string()));
                if (b.contains("remaining_fraction") && b["remaining_fraction"].is_number()) {
                    double frac = b["remaining_fraction"].get<double>();
                    if (std::isfinite(frac)) bucket.remaining = std::clamp(frac * 100.0, 0.0, 100.0);
                } else if (b.contains("remaining_percent") && b["remaining_percent"].is_number()) {
                    double pct = b["remaining_percent"].get<double>();
                    if (std::isfinite(pct)) bucket.remaining = std::clamp(pct, 0.0, 100.0);
                }
                if (b.contains("reset_time") && b["reset_time"].is_string()) {
                    bucket.resets = parseIsoUtc(b["reset_time"].get<std::string>());
                } else if (b.contains("reset_in_seconds") && b["reset_in_seconds"].is_number_integer()) {
                    int64_t sec = b["reset_in_seconds"].get<int64_t>();
                    if (sec > 0) bucket.resets = now + sec;
                }
                auto idLower = lowerAscii(bucket.id);
                bool isHour = bucket.window == "5h" || idLower.find("5h") != std::string::npos;
                bool isWeek = bucket.window == "weekly" || bucket.window == "week" ||
                              idLower.find("weekly") != std::string::npos;
                if (isHour) group.hour = bucket;
                else if (isWeek) group.week = bucket;
            }
        }
        if (group.hour || group.week) state.groups.push_back(std::move(group));
    }
    if (state.groups.empty()) {
        state.error = L"未解析到可用额度";
        return state;
    }
    state.updated = now;
    state.error.clear();
    state.available = true;
    return state;
}

std::vector<wchar_t> buildChildEnvironmentBlock(const wchar_t *baseBlock, const std::wstring &key,
                                                const std::wstring &value) {
    std::vector<std::wstring> special;
    std::vector<std::wstring> regular;
    const std::wstring targetKey = lowerWide(key);

    if (baseBlock) {
        const wchar_t *p = baseBlock;
        while (*p != L'\0') {
            std::wstring entry(p);
            p += entry.size() + 1;
            if (!entry.empty() && entry[0] == L'=') {
                // 保留 Windows 盘符当前目录隐藏变量（如 =C:=C:\...），置于环境块最前
                special.push_back(std::move(entry));
                continue;
            }
            size_t eq = entry.find(L'=');
            if (eq != std::wstring::npos && lowerWide(entry.substr(0, eq)) == targetKey) continue;
            regular.push_back(std::move(entry));
        }
    }

    if (!key.empty()) regular.push_back(key + L"=" + value);

    // Windows 要求 Unicode 环境块按变量名不区分大小写排序
    std::sort(regular.begin(), regular.end(), [](const std::wstring &a, const std::wstring &b) {
        size_t ea = a.find(L'='), eb = b.find(L'=');
        std::wstring ka = lowerWide(ea == std::wstring::npos ? a : a.substr(0, ea));
        std::wstring kb = lowerWide(eb == std::wstring::npos ? b : b.substr(0, eb));
        return ka < kb;
    });

    std::vector<wchar_t> block;
    auto appendAll = [&](const std::vector<std::wstring> &items) {
        for (const auto &item : items) {
            block.insert(block.end(), item.begin(), item.end());
            block.push_back(L'\0');
        }
    };
    appendAll(special);
    appendAll(regular);
    if (block.empty()) block.push_back(L'\0');
    block.push_back(L'\0');
    return block;
}

static std::string runAgyUsageCommand(const fs::path &agyPath, std::atomic<bool> &stop) {
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    HANDLE readPipe = nullptr, writePipe = nullptr;
    if (!CreatePipe(&readPipe, &writePipe, &sa, 0)) throw std::runtime_error("Cannot create agy pipe");
    SetHandleInformation(readPipe, HANDLE_FLAG_INHERIT, 0);
    HANDLE nulIn = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);
    HANDLE nulErr = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdInput = nulIn != INVALID_HANDLE_VALUE ? nulIn : nullptr;
    si.hStdOutput = writePipe;
    si.hStdError = nulErr != INVALID_HANDLE_VALUE ? nulErr : writePipe;

    // 禁用 agy.exe 内置 15 分钟自动更新：其后台更新子进程启动时未带 CREATE_NO_WINDOW，
    // 在 Windows 下会弹出可见的黑色终端窗口；且 agy.exe 严格校验字符串 "true"（"1" 无效）。
    LPWCH rawEnv = GetEnvironmentStringsW();
    std::vector<wchar_t> envBlock =
        buildChildEnvironmentBlock(rawEnv, L"AGY_CLI_DISABLE_AUTO_UPDATE", L"true");
    if (rawEnv) FreeEnvironmentStringsW(rawEnv);

    std::wstring cmd = quote(agyPath.wstring()) + L" usage --json";
    PROCESS_INFORMATION pi{};
    BOOL ok = CreateProcessW(agyPath.c_str(), cmd.data(), nullptr, nullptr, TRUE,
                             CREATE_NO_WINDOW | CREATE_SUSPENDED | CREATE_UNICODE_ENVIRONMENT,
                             envBlock.data(), nullptr, &si, &pi);
    CloseHandle(writePipe);
    if (nulIn != INVALID_HANDLE_VALUE) CloseHandle(nulIn);
    if (nulErr != INVALID_HANDLE_VALUE) CloseHandle(nulErr);
    if (!ok) {
        CloseHandle(readPipe);
        throw std::runtime_error("Cannot start agy.exe");
    }

    HANDLE job = CreateJobObjectW(nullptr, nullptr);
    if (job) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION info{};
        info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(job, JobObjectExtendedLimitInformation, &info, sizeof(info));
        AssignProcessToJobObject(job, pi.hProcess);
    }
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);

    std::string output;
    char buf[4096];
    ULONGLONG deadline = GetTickCount64() + 45000;
    bool timedOut = false, canceled = false;
    while (true) {
        DWORD avail = 0;
        while (PeekNamedPipe(readPipe, nullptr, 0, nullptr, &avail, nullptr) && avail > 0) {
            DWORD got = 0;
            if (!ReadFile(readPipe, buf, std::min<DWORD>(avail, sizeof(buf)), &got, nullptr) || got == 0) break;
            output.append(buf, got);
            if (output.size() > 1024 * 1024) break;
        }
        DWORD wait = WaitForSingleObject(pi.hProcess, 50);
        if (wait == WAIT_OBJECT_0) break;
        if (stop.load()) {
            canceled = true;
            TerminateProcess(pi.hProcess, 1);
            break;
        }
        if (GetTickCount64() >= deadline) {
            timedOut = true;
            TerminateProcess(pi.hProcess, 1);
            break;
        }
    }
    DWORD avail = 0;
    while (!canceled && !timedOut && PeekNamedPipe(readPipe, nullptr, 0, nullptr, &avail, nullptr) && avail > 0) {
        DWORD got = 0;
        if (!ReadFile(readPipe, buf, std::min<DWORD>(avail, sizeof(buf)), &got, nullptr) || got == 0) break;
        output.append(buf, got);
    }
    DWORD exitCode = 1;
    GetExitCodeProcess(pi.hProcess, &exitCode);
    CloseHandle(readPipe);
    CloseHandle(pi.hProcess);
    if (job) CloseHandle(job);

    if (canceled) throw std::runtime_error("Canceled");
    if (timedOut) throw std::runtime_error("agy usage --json timed out");
    if (exitCode != 0 && output.find('{') == std::string::npos)
        throw std::runtime_error("agy usage --json failed");
    return output;
}

AntigravityState readAntigravity(const fs::path &agyPath, std::atomic<bool> &stop,
                                 AntigravityTransport transport, int64_t now) {
    AntigravityState state;
    if (!transport && agyPath.empty()) {
        state.error = L"未找到 agy.exe";
        return state;
    }
    try {
        std::string raw = transport ? transport(agyPath, stop) : runAgyUsageCommand(agyPath, stop);
        auto start = raw.find('{');
        auto end = raw.rfind('}');
        if (start == std::string::npos || end == std::string::npos || end < start) {
            state.error = L"未返回有效 JSON";
            return state;
        }
        json parsed = json::parse(raw.substr(start, end - start + 1));
        return parseAntigravityUsage(parsed, now);
    } catch (const std::exception &e) {
        if (stop.load()) {
            state.error = L"已取消";
            return state;
        }
        std::string msg = e.what();
        if (msg.find("timed out") != std::string::npos) state.error = L"读取超时";
        else if (msg.find("start") != std::string::npos) state.error = L"无法启动 agy.exe";
        else state.error = L"读取失败";
        return state;
    }
}
} // namespace quota
