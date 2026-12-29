#pragma once
#include "drawing.hpp"
#include "deepseek.hpp"
#include "antigravity.hpp"
#include "browser_token.hpp"
#include "taskbar.hpp"
#include "update.hpp"
#include "hub.hpp"
#include "analytics_ui.hpp"
#include <future>
namespace quota {
constexpr UINT TrayMessage = WM_APP + 12;
constexpr UINT TraySettings = 40001, TrayExit = 40002;
enum class WidgetKind { Codex, DeepSeek, Antigravity };
HMONITOR fullscreenMonitorForWindow(HWND window);
Layout deepSeekLayout(const DeepSeekState &state, const Settings &settings, int dpi, int available);
Layout antigravityLayout(const AntigravityState &state, const Settings &settings, int dpi, int available);
void paintAntigravity(Surface &image, const AntigravityState &state, const Settings &settings, bool hover);

// 方案二：Antigravity 双组看板浮窗状态与交互区域
struct AntigravityCardView {
    bool weeklyHistory = false; // false = 5 小时窗口, true = 每周窗口
    int hoveredDay = -1;
    int hoveredButton = 0;
    TokenRoll todayTokens;
    std::vector<AnalyticsHit> hits;
};

struct AntigravityGroupRow {
    std::string key;
    std::wstring title, subtitle;
    UsageTotal total;
    int64_t geminiTokens = 0, thirdPartyTokens = 0;
    int subagents = 0;
};

struct AntigravityPlotBin {
    int64_t at = 0;
    std::wstring label;
    UsageTotal total;
    int64_t geminiTokens = 0, thirdPartyTokens = 0;
};

// 方案二：Antigravity 合一设置页「用量统计」视图状态
struct AntigravityUsageView {
    int days = 7;        // 7 或 30 天
    int group = 0;       // 0 = 按项目（默认）, 1 = 按模型, 2 = 按会话
    int hoveredBin = -1; // 趋势图悬停桶索引
    int hoveredAction = 0;
    int groupPage = 0;
    int64_t selectedDay = 0;
    bool hourly = false;
    bool dirty = true;
    std::string project;
    UsageTotal total;
    int64_t geminiTokens = 0, thirdPartyTokens = 0;
    std::array<int64_t, 4> familyTokens{}; // Carbon, Neon, Claude&GPT, Hydrogen/其他
    int totalSubagents = 0;
    std::map<int64_t, int64_t> heat;
    int64_t coverageStart = 0;
    std::vector<AntigravityPlotBin> bins;
    std::vector<AntigravityGroupRow> groups;
    std::vector<AnalyticsHit> hits;
    void prepare(const UsageReport &report);
};

int antigravityUsagePageHeight(const AntigravityUsageView &view, const UsageReport &report);
bool antigravityCardHover(AntigravityCardView &view, float x, float y);
void paintAntigravityCard(Graphics &g, float width, float height, const AntigravityState &state,
                          const Settings &settings, const QuotaHistory &history, AntigravityCardView &view,
                          bool simulated, const UsageReport *usage = nullptr, int64_t frameTime = -1,
                          bool animate = true);
std::optional<int64_t> deepSeekPrimaryBalance(const DeepSeekState &state);
// Downward slide transition for the widget's balance and spend numbers: the old
// value fades out moving down while the new value fades in from above.
struct DeepSeekRoll {
    float progress = 1;
    std::optional<int64_t> fromBalance, toBalance;
    std::optional<int64_t> fromToday, toToday;
    float flash = 0;
};
void paintDeepSeek(Surface &image, const DeepSeekState &state, const Settings &settings, bool hover,
                   const DeepSeekRoll *roll = nullptr);
struct Application;
struct Overlay {
    Application *app;
    Monitor monitor;
    HWND window = nullptr, details = nullptr, host = nullptr;
    Layout layout;
    Animation animation;
    State state;
    Settings settings;
    WidgetKind kind = WidgetKind::Codex;
    int detailPage = 0;
    QuotaCardView codexCard;
    AntigravityCardView agyCard;
    // DeepSeek hourly-chart hit testing, filled while the details card renders.
    int chartHover = -1;
    bool chartVisible = false;
    float chartLeftPx = 0, chartTopPx = 0, chartBaselinePx = 0, chartBarW = 0, chartBarGap = 0;
    std::array<int64_t, 24> chartValues{};
    std::string chartBilling;
    bool detailsHoverTracked = false;
    // Rolling balance animation for the taskbar widget.
    int64_t balanceShown = -1;
    int64_t balanceFrom = 0, balanceTo = 0;
    int64_t balanceAnimStart = 0, balanceDuration = 700;
    int64_t balanceRevealAt = 0;
    bool balanceAnimating = false;
    int64_t todayShown = -1;
    int64_t todayFrom = 0, todayTo = 0;
    int64_t flashStart = 0;
    // API-key filter dropdown in the details card.
    int keyMenuOpen = 0;
    bool ddVisible = false;
    float ddX = 0, ddY = 0, ddW = 0, ddH = 0, ddItemH = 0;
    int ddCount = 0;
    std::vector<std::string> ddKeys;
    std::unique_ptr<Surface> detailFrost;
    std::unique_ptr<Surface> detailImage;
    BackdropMode detailBackdrop = BackdropMode::Solid;
    bool hover = false, dragging = false;
    POINT dragStart{}, origin{};
    std::optional<int> dragPeerOrigin;
    int64_t hoverStart = 0, lastInside = 0;
    int x = 0, y = 0;
    int visualX = 0, slideFrom = 0, slideTarget = 0;
    int64_t slideStart = -1;
    bool placed = false;
    bool blocked = false;
    Overlay(Application *a, const Monitor &m, const Settings &s, const State &initial,
            WidgetKind type = WidgetKind::Codex);
    ~Overlay();
    void update(const State &s);
    void position(bool reset = false);
    void measure(bool reset = false);
    void place(int target, bool hidden, bool animate = false);
    void animatePosition(int64_t now);
    void stopPositionAnimation();
    void beginDrag(POINT pointer);
    void dragTo(POINT pointer);
    void finishDrag(POINT pointer, bool cancel = false);
    void ensureLayer();
    void render();
    void tick(const POINT *simulatedPointer = nullptr);
    void showDetails(const fs::path &capture = {});
    void showDeepSeekDetails(const fs::path &capture = {});
    void showAntigravityDetails(const fs::path &capture = {});
    void hideDetails();
    void presentDetails(std::unique_ptr<Surface> image, int left, int top);
    static LRESULT CALLBACK procedure(HWND, UINT, WPARAM, LPARAM);
    static LRESULT CALLBACK detailProcedure(HWND, UINT, WPARAM, LPARAM);
};
struct SettingsWindow;
struct Application {
    HWND controller = nullptr;
    UINT taskbarCreatedMessage = RegisterWindowMessageW(L"TaskbarCreated");
    bool trayEnabled = false, trayAdded = false;
    ULONGLONG trayRetryAt = 0;
    std::function<BOOL(DWORD, NOTIFYICONDATAW *)> notifyIcon = Shell_NotifyIconW;
    Settings settings = Settings::load();
    HubRuntime hub;
    HubSettings hubConfig;
    State state;
    UsageReport popupUsage;
    std::future<UsageReport> popupUsageTask;
    std::atomic<bool> popupUsageCancel{false};
    ULONGLONG popupUsageNextScan = 0;
    void refreshPopupUsage();
    void pollPopupUsage();
    QuotaHistory quotaHistory;
    std::future<void> quotaHistoryWrite;
    ULONGLONG quotaHistorySaveAt = 0;
    bool quotaHistorySaveError = false;
    void flushQuotaHistory(bool final = false);
    DeepSeekState deepseek;
    AntigravityState antigravity;
    UsageReport antigravityPopupUsage;
    std::future<UsageReport> antigravityPopupUsageTask;
    std::atomic<bool> antigravityPopupUsageCancel{false};
    ULONGLONG antigravityPopupUsageNextScan = 0;
    void refreshAntigravityPopupUsage();
    void pollAntigravityPopupUsage();
    QuotaHistory antigravityHistory;
    std::future<void> antigravityHistoryWrite;
    ULONGLONG antigravityHistorySaveAt = 0;
    bool antigravityHistorySaveError = false;
    void flushAntigravityHistory(bool final = false);
    std::vector<std::unique_ptr<Overlay>> overlays;
    std::unique_ptr<SettingsWindow> settingsWindow;
    std::thread worker;
    std::thread deepSeekWorker;
    std::thread antigravityWorker;
    std::thread taskbarWorker;
    std::vector<TaskbarSpace> taskbarSpaces;
    HMONITOR fullscreenMonitor = nullptr;
    struct WidgetPosition { std::wstring monitor; WidgetKind kind; int x; };
    std::vector<WidgetPosition> widgetPositions;
    std::mutex mutex;
    std::condition_variable wake;
    std::atomic<bool> stopping{false};
    bool refreshRequested = false;
    bool deepSeekRefreshRequested = false;
    bool antigravityRefreshRequested = false;
    std::atomic<int64_t> deepSeekRevealAt{0};
    std::string deepSeekKeyFilter;  // empty = all API keys
    bool harnessActive = false; // Component active: running Harness or standalone balance mode.
    int harnessSession = 0;
    std::shared_ptr<std::atomic<bool>> deepSeekSessionStop = std::make_shared<std::atomic<bool>>(true);
    bool antigravityActive = false;
    int antigravitySession = 0;
    std::shared_ptr<std::atomic<bool>> antigravitySessionStop = std::make_shared<std::atomic<bool>>(true);
    int generation = 0;
    HANDLE quitEvent = nullptr;
    bool preview = false;
    bool testing = false;
    std::function<bool()> desktopProbe = desktopRunning;
    std::function<bool()> harnessProbe = harnessRunning;
    std::function<bool()> antigravityProcessProbe = antigravityRunning;
    std::function<HWND(HMONITOR)> taskbarProbe = taskbarWindow;
    std::function<bool()> dragMotionProbe = motionEnabled;
    bool fakeRpc = false; // Only enabled by in-process integration checks.
    std::function<DeepSeekState(std::atomic<bool> &)> deepSeekProbe = [](std::atomic<bool> &stop) {
        return readDeepSeek(deepSeekCredential(), stop);
    };
    std::function<AntigravityState(const std::wstring &, std::atomic<bool> &)> antigravityProbe =
        [](const std::wstring &configuredPath, std::atomic<bool> &stop) {
            return readAntigravity(findAgy(configuredPath), stop);
        };
    fs::file_time_type settingsWrite{};
    Application(bool previewMode = false, bool test = false);
    ~Application();
    void runWorker();
    void runDeepSeekWorker();
    void runAntigravityWorker();
    void checkHarness(bool force = false);
    void checkAntigravity(bool force = false);
    void refreshDeepSeek(bool reveal = false);
    void refreshAntigravity();
    void applyDeepSeek(const DeepSeekUpdate &update);
    void applyAntigravity(const AntigravityUpdate &update);
    void apply(const State &value);
    void rebuild();
    void checkTaskbars();
    void updateFullscreenMonitor(HMONITOR monitor);
    void layoutWidgets(Overlay *moving = nullptr, bool animate = false);
    void runTaskbarWorker();
    void refresh();
    void saved(const Settings &value);
    void showSettings(HMONITOR monitor = nullptr);
    void checkSettingsFile();
    void stop();
    void addTrayIcon();
    void removeTrayIcon();
    void showTrayMenu();
    static LRESULT CALLBACK procedure(HWND, UINT, WPARAM, LPARAM);
};
struct SettingsWindow {
    Application *app;
    HWND window = nullptr, viewport = nullptr, content = nullptr, palette = nullptr, helpDialog = nullptr;
    Settings draft;
    HubSettings hubDraft;
    void drawHub(Graphics &g, const GlassPalette &colors);
    void applyHub();
    Monitor monitor;
    int dpi = 96, page = 0, scroll = 0;
    int wheelRemainder = 0;
    int pageHeight = 0, thumbGrab = -1;
    std::unique_ptr<Surface> settingsFrost;
    std::unique_ptr<Surface> helpFrost;
    std::wstring helpTitle, helpMessage;
    BackdropMode backdrop = BackdropMode::Solid;
    BackdropMode helpBackdrop = BackdropMode::Solid;
    bool simulatedGlass = false;
    bool startup = false, closing = false;
    bool loading = false;
    bool layingOut = false;
    bool clearDeepSeekCredentials = false;
    std::atomic<bool> updateCancel{false};
    std::atomic<int> updateProgress{0};
    bool updateDownloading = false;
    std::future<std::optional<UpdateRelease>> updateCheck;
    std::future<fs::path> updateDownload;
    UsageReport usageReport;
    UsageView usageView;
    std::string usageSource;
    std::vector<std::string> usageSources;
    json sharedUsage, sharedRows;
    uint64_t usageHubRevision = UINT64_MAX;
    int sharedPeriod = 0;
    int sharedRange = 30;
    int64_t sharedChartDay = 0;
    std::map<int64_t, int64_t> sharedHeat;
    void syncUsageSources(bool force = false);
    void prepareSharedUsage();
    void drawSharedUsage(Graphics &g, const GlassPalette &colors);
    void sharedUsageCommand(int id);
    void sharedUsageClick(float x,float y);
    std::future<UsageReport> usageTask;
    std::atomic<bool> usageCancel{false};
    ULONGLONG usageNextScan = 0;
    std::unique_ptr<QuotaPopup> quotaPopup;
    void startUsageScan();
    void pollUsageScan();
    void drawUsage(Graphics &g, const GlassPalette &colors);
    void usageCommand(int id);
    void usageClick(float x, float y);
    void usageHover(float x, float y);
    int codexTab = 0; // 0 = 用量统计, 1 = 组件与外观（原外观页合并）
    int codexHoveredTab = 0;
    std::vector<AnalyticsHit> codexTabHits;
    void drawCodexHeaderTabs(Graphics &g, const GlassPalette &colors);
    bool codexHeaderClick(float x, float y);
    bool codexHeaderHover(float x, float y);
    int antigravityTab = 0; // 0 = 用量统计, 1 = 组件与 CLI 设置
    UsageReport agyUsageReport;
    AntigravityUsageView agyUsageView;
    std::future<UsageReport> agyUsageTask;
    std::atomic<bool> agyUsageCancel{false};
    ULONGLONG agyUsageNextScan = 0;
    std::vector<AnalyticsHit> agyTabHits;
    void startAntigravityUsageScan();
    void pollAntigravityUsageScan();
    void drawAntigravityPage(Graphics &g, const GlassPalette &colors);
    void antigravityPageClick(float x, float y);
    void antigravityPageHover(float x, float y);
    std::optional<UpdateRelease> updateOffer;
    void beginUpdateCheck();
    void refreshUpdateButton();
    void pollUpdate();
    int64_t previewStart = -1;
    int contentWidth = 700, contentHeight = 600;
    HFONT font = nullptr;
    HBRUSH background = nullptr;
    std::vector<HWND> controls;
    HWND styles = nullptr, scale = nullptr, opacitySlider = nullptr, iconOpacitySlider = nullptr, display = nullptr, path = nullptr, interval = nullptr;
    HWND deepSeekToken = nullptr, deepSeekInterval = nullptr;
    HWND antigravityStyle = nullptr, antigravityScale = nullptr, antigravityPath = nullptr, antigravityInterval = nullptr;
    std::thread tokenWorker;
    std::atomic<bool> tokenStop{false}, tokenDone{false};
    PlatformTokenResult tokenResult;
    std::wstring tokenInputAtStart;
    std::wstring tokenStatus;
    std::function<PlatformTokenResult(std::atomic<bool> &)> tokenProbe;
    std::function<void(const std::string &)> tokenStore = saveDeepSeekCredential;
    Color selectedColor;
    bool colorHour = true;
    SettingsWindow(Application *owner, HMONITOR requested);
    ~SettingsWindow();
    int px(double n) const {
        return int(std::round(n * dpi / 96.));
    }
    HWND button(const wchar_t *text, int id, int p);
    void createControls();
    void layout();
    void scrollTo(int value);
    RECT scrollThumb() const;
    void applyAppearance();
    void paintGlass(Graphics &g, HWND target, int width, int height) const;
    void reveal(HMONITOR monitor);
    void selectPage(int index);
    void command(int id, int notification);
    void startPlatformToken();
    void finishPlatformToken();
    void styleChanged();
    Settings previewSettings() const;
    void draw(HDC dc, bool inner);
    void drawButton(const DRAWITEMSTRUCT &item);
    void openPalette(bool hour);
    void closePalette();
    void openHelp(const std::wstring &title = L"DeepSeek 凭证填写说明", const std::wstring &message = {});
    void openTokenFailure(const std::wstring &title, const std::wstring &message);
    SIZE helpSize() const;
    void closeHelp();
    void renderHelp(Surface &image);
    void captureHelp(const fs::path &file);
    bool save();
    void capture(const fs::path &file);
    static LRESULT CALLBACK procedure(HWND, UINT, WPARAM, LPARAM);
    static LRESULT CALLBACK contentProcedure(HWND, UINT, WPARAM, LPARAM);
    static LRESULT CALLBACK viewportProcedure(HWND, UINT, WPARAM, LPARAM);
    static LRESULT CALLBACK paletteProcedure(HWND, UINT, WPARAM, LPARAM);
    static LRESULT CALLBACK helpProcedure(HWND, UINT, WPARAM, LPARAM);
};
int uiTests(const fs::path &dir);
int updateUiTests(const fs::path &dir);
} // namespace quota
