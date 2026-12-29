#include "app.hpp"
#include <windowsx.h>
#include <commdlg.h>
namespace quota {
namespace {
std::wstring projectName(const std::string &path) {
    if(path.empty())return L"项目未知";
    auto p=fs::path(wide(path)).lexically_normal();auto name=p.filename().wstring();return name.empty()?p.wstring():name;
}
std::wstring costText(const UsageTotal &t) { return t.unpriced&&t.cost==0?L"价格未知":dollarAmount(t.cost,t.unpriced>0); }
void divider(Graphics &g,const GlassPalette &c,float y,float width) { Pen p(c.border,1);g.DrawLine(&p,0.f,y,width,y); }
void quietButton(Graphics &g,RectF r,const std::wstring &label,const GlassPalette &c,bool selected=false,float size=13) {
    fillRound(g,r,6,selected?c.active:c.hover);drawUiText(g,label,r,size,c.ink,selected,true);
}
std::wstring exactTokens(int64_t count){auto value=std::to_wstring(count);for(int i=int(value.size())-3;i>0;i-=3)value.insert(size_t(i),L",");return value;}
void drawRightAlign(Graphics &g, const std::wstring &text, RectF area, float size, Color c, bool bold = false) {
    float tw = uiTextWidth(g, text, size, bold);
    float x = std::max(area.X, area.GetRight() - tw - 2.f);
    drawUiText(g, text, RectF(x, area.Y, area.GetRight() - x + 2.f, area.Height), size, c, bold);
}
void drawGlassSubCard(Graphics &g, RectF bounds, const GlassPalette &c, float radius = 10.f) {
    bool dark = c.ink.GetR() > 128;
    Color fill = dark ? Color(32, 255, 255, 255) : Color(102, 255, 255, 255);
    GraphicsPath shape;
    roundPath(shape, bounds, radius);
    SolidBrush bg(fill);
    g.FillPath(&bg, &shape);
    Pen edge(c.border, 1.f);
    g.DrawPath(&edge, &shape);
}
void smoothAreaLine(Graphics &g, const std::vector<PointF> &samples, Color color, float width, bool fillUnder, float bottomY) {
    std::vector<PointF> points;
    for (const auto &p : samples) {
        if (points.empty() || p.X > points.back().X) points.push_back(p);
        else if (p.X == points.back().X) points.back() = p;
    }
    if (points.empty()) return;
    if (points.size() == 1) { SolidBrush dot(color); g.FillEllipse(&dot, points[0].X - 2.f, points[0].Y - 2.f, 4.f, 4.f); return; }
    std::vector<float> slope(points.size() - 1), tangent(points.size());
    for (size_t i = 0; i < slope.size(); ++i) slope[i] = (points[i + 1].Y - points[i].Y) / (points[i + 1].X - points[i].X);
    tangent.front() = slope.front(); tangent.back() = slope.back();
    for (size_t i = 1; i + 1 < points.size(); ++i) tangent[i] = slope[i - 1] * slope[i] <= 0 ? 0 : 2 * slope[i - 1] * slope[i] / (slope[i - 1] + slope[i]);
    for (size_t i = 0; i < slope.size(); ++i) {
        if (slope[i] == 0) { tangent[i] = tangent[i + 1] = 0; continue; }
        float a = tangent[i] / slope[i], b = tangent[i + 1] / slope[i], norm = a * a + b * b;
        if (norm > 9) { float sc = 3 / std::sqrt(norm); tangent[i] *= sc; tangent[i + 1] *= sc; }
    }
    GraphicsPath stroke;
    for (size_t i = 1; i < points.size(); ++i) {
        auto a = points[i - 1], b = points[i]; float dx = (b.X - a.X) / 3.f;
        stroke.AddBezier(a, PointF(a.X + dx, a.Y + dx * tangent[i - 1]), PointF(b.X - dx, b.Y - dx * tangent[i]), b);
    }
    if (fillUnder && bottomY > points.front().Y - 260.f) {
        GraphicsPath area;
        area.AddPath(&stroke, FALSE);
        area.AddLine(points.back().X, points.back().Y, points.back().X, bottomY);
        area.AddLine(points.back().X, bottomY, points.front().X, bottomY);
        area.CloseFigure();
        float minY = bottomY;
        for (const auto &pt : points) minY = std::min(minY, pt.Y);
        LinearGradientBrush brush(PointF(points.front().X, minY - 2.f), PointF(points.front().X, bottomY + 2.f),
                                  Color(52, color.GetR(), color.GetG(), color.GetB()),
                                  Color(4, color.GetR(), color.GetG(), color.GetB()));
        g.FillPath(&brush, &area);
    }
    Pen pen(color, width);
    pen.SetStartCap(LineCapRound);
    pen.SetEndCap(LineCapRound);
    g.DrawPath(&pen, &stroke);
}
std::wstring pct1(double v) {
    std::wostringstream s;
    s << std::fixed << std::setprecision(1) << std::clamp(v, 0.0, 100.0) << L"%";
    return s.str();
}
void usageTip(Graphics &g,RectF rect,const std::wstring &text,const GlassPalette &colors){
    drawGlassSubCard(g, rect, colors, 6.f);
    drawUiText(g,text,RectF(rect.X+8,rect.Y+2,rect.Width-16,rect.Height-4),10.8f,colors.ink,false,true);
}
} // namespace

void smoothLine(Graphics &g,const std::vector<PointF> &samples,Color color,float width) {
    std::vector<PointF> points;
    for(const auto &p:samples){if(points.empty()||p.X>points.back().X)points.push_back(p);else if(p.X==points.back().X)points.back()=p;}
    if(points.empty())return;
    if(points.size()==1){SolidBrush dot(color);g.FillEllipse(&dot,points[0].X-1.5f,points[0].Y-1.5f,3.f,3.f);return;}
    std::vector<float> slope(points.size()-1),tangent(points.size());
    for(size_t i=0;i<slope.size();++i)slope[i]=(points[i+1].Y-points[i].Y)/(points[i+1].X-points[i].X);
    tangent.front()=slope.front();tangent.back()=slope.back();
    for(size_t i=1;i+1<points.size();++i)tangent[i]=slope[i-1]*slope[i]<=0?0:2*slope[i-1]*slope[i]/(slope[i-1]+slope[i]);
    // Limit tangents to keep monotone intervals within their observed range.
    for(size_t i=0;i<slope.size();++i){if(slope[i]==0){tangent[i]=tangent[i+1]=0;continue;}
        float a=tangent[i]/slope[i],b=tangent[i+1]/slope[i],norm=a*a+b*b;
        if(norm>9){float scale=3/std::sqrt(norm);tangent[i]*=scale;tangent[i+1]*=scale;}
    }
    GraphicsPath path;
    for(size_t i=1;i<points.size();++i){auto a=points[i-1],b=points[i];float dx=(b.X-a.X)/3;
        path.AddBezier(a,PointF(a.X+dx,a.Y+dx*tangent[i-1]),PointF(b.X-dx,b.Y-dx*tangent[i]),b);
    }
    Pen pen(color,width);pen.SetStartCap(LineCapRound);pen.SetEndCap(LineCapRound);g.DrawPath(&pen,&path);
}
namespace {
std::wstring windowValue(const WindowQuota &q) {
    if(!q.minutes)return L"--";std::wostringstream s;s<<std::fixed<<std::setprecision(0)<<q.remaining<<L"%";return s.str();
}
} // namespace

void UsageView::prepare(const UsageReport &report) {
    if(!dirty)return;dirty=false;groups.clear();bins.clear();heat.clear();total={};coverageStart=0;
    int64_t today=localDay(report.updated?report.updated:utcNow());
    auto begin=selectedDay?selectedDay:shiftLocalDay(today,1-days),end=shiftLocalDay(selectedDay?selectedDay:today,1);
    std::map<std::string,UsageGroupRow> map;
    std::map<std::string,int> accounts;for(const auto &r:report.entries)if(!r.account.empty())accounts.emplace(r.account,0);
    int number=0;for(auto &a:accounts)a.second=++number;
    if(hourly){for(int h=0;h<24;++h)bins.push_back({h,std::to_wstring(h)+L":00",{}});}
    else for(auto at=begin;at<end;at=shiftLocalDay(at,1))bins.push_back({at,usageDate(at),{}});
    for(const auto &r:report.entries){
        auto day=localDay(r.at);auto &count=heat[day];if(count<=INT64_MAX-r.tokens.total())count+=r.tokens.total();
        if(!coverageStart||day<coverageStart)coverageStart=day;
        if(r.at<begin||r.at>=end||(!project.empty()&&r.project!=project))continue;
        total.add(r);
        if(hourly){if(day==(selectedDay?selectedDay:today)){time_t at=r.at;tm t{};localtime_s(&t,&at);bins[size_t(t.tm_hour)].total.add(r);}}
        else {auto it=std::lower_bound(bins.begin(),bins.end(),day,[](const auto &a,int64_t b){return a.at<b;});if(it!=bins.end()&&it->at==day)it->total.add(r);}
        std::string key=group==0?r.model:group==1?r.project:group==2?r.session:r.account;
        auto &row=map[key];row.key=key;row.total.add(r);
        if(group==0)row.title=key.empty()?L"模型未知":wide(key);
        else if(group==1){row.title=projectName(key);row.subtitle=key.empty()?L"本地记录未提供项目目录":wide(key);}
        else if(group==2){auto title=report.titles.find(key);row.title=title==report.titles.end()?L"会话 "+wide(key.substr(0,12)):wide(title->second);row.subtitle=projectName(r.project)+L" · "+wide(r.model)+L" · "+usageDate(r.at);}
        else {row.title=key.empty()?L"归属未知":L"账户 "+std::to_wstring(accounts[key]);row.subtitle=key.empty()?L"记录未提供可验证的账户归属":L"按日志中的账户标识归集";}
    }
    for(auto &p:map)groups.push_back(std::move(p.second));
    std::sort(groups.begin(),groups.end(),[](const auto &a,const auto &b){return a.total.cost!=b.total.cost?a.total.cost>b.total.cost:a.total.tokens.total()>b.total.tokens.total();});
}

int usageRowsEnd(const UsageView &v){size_t first=std::min(v.groups.size(),size_t(std::max(0,v.groupPage))*5);size_t shown=std::min<size_t>(5,v.groups.size()-first);return shown?738+int(shown)*52:820;}
int usagePageHeight(const UsageView &v,const UsageReport &r){return usageRowsEnd(v)+(v.groups.size()>5?48:0)+(r.partial||!r.error.empty()||v.total.unpriced?54:0)+76;}
bool quotaCardHover(QuotaCardView &view,float x,float y) {
    int day=-1, option=-1;
    for(const auto &hit:view.hits)if(hit.rect.Contains(x,y)){
        if(hit.action==6)day=int(hit.value);
        if(hit.action==8)option=int(hit.value);
        break;
    }
    bool changed=day!=view.hoveredDay||option!=view.hoveredOption;
    view.hoveredDay=day;
    view.hoveredOption=option;
    return changed;
}
void SettingsWindow::startUsageScan() {
    if(usageTask.valid())return;
    if(simulatedGlass){usageReport=demoUsageReport(utcNow());usageView.dirty=true;return;}
    try {
    usageCancel=false;
    UsageScanOptions options;options.home=codexHome();options.cache=dataDirectory()/L"codex-usage-cache.json";
    usageTask=std::async(std::launch::async,[this,options]{return scanCodexUsage(options,usageCancel);});
    usageNextScan=GetTickCount64()+120000;
    EnableWindow(GetDlgItem(content,UsageRefresh),FALSE);
    } catch (...) { usageReport.error=L"无法启动本地用量读取，请检查目录权限后重试。";usageNextScan=GetTickCount64()+120000; }
    InvalidateRect(content,nullptr,FALSE);
}
void SettingsWindow::pollUsageScan() {
    auto previous=usageHubRevision;syncUsageSources();if(previous!=usageHubRevision&&page==4){layout();InvalidateRect(content,nullptr,FALSE);}
    if(usageTask.valid()&&usageTask.wait_for(std::chrono::seconds(0))==std::future_status::ready){
        try{auto report=usageTask.get();if(!usageCancel){usageReport=std::move(report);usageView.dirty=true;usageNextScan=GetTickCount64()+(usageReport.pending?1500:120000);}}
        catch(...){usageReport.error=L"无法读取本地用量，已保留上次统计。请检查日志目录权限后重试。";usageNextScan=GetTickCount64()+120000;}
        EnableWindow(GetDlgItem(content,UsageRefresh),TRUE);if(page==4)layout();InvalidateRect(content,nullptr,FALSE);
    }
    if(page==4&&!closing&&!usageTask.valid()&&usageNextScan&&GetTickCount64()>=usageNextScan)startUsageScan();
}
void SettingsWindow::usageCommand(int id) {
    if(id==UsageSource){auto index=SendDlgItemMessageW(content,UsageSource,CB_GETCURSEL,0,0);if(index>=0&&size_t(index)<usageSources.size())usageSource=usageSources[size_t(index)];usageView.groupPage=0;usageView.hovered=-1;sharedChartDay=0;syncUsageSources(true);layout();InvalidateRect(content,nullptr,FALSE);return;}
    if(!usageSource.empty()){sharedUsageCommand(id);return;}
    if(id==UsageExport||id==UsageImport){
        wchar_t file[32768]=L"Codex用量备份.csv";OPENFILENAMEW dialog{sizeof(dialog)};dialog.hwndOwner=window;dialog.lpstrFilter=L"Codex 数据备份 (*.csv)\0*.csv\0\0";dialog.lpstrFile=file;dialog.nMaxFile=32768;dialog.lpstrDefExt=L"csv";dialog.Flags=OFN_EXPLORER|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|(id==UsageExport?OFN_OVERWRITEPROMPT:OFN_FILEMUSTEXIST);
        if(!(id==UsageExport?GetSaveFileNameW(&dialog):GetOpenFileNameW(&dialog)))return;
        try{
            AnalyticsBackup data{usageReport,app->quotaHistory};mergeUsageReport(data.usage,app->popupUsage);
            if(id==UsageExport){if(!data.usage.available&&data.history.samples.empty())throw std::runtime_error("暂无已采集数据，请等待统计读取后重试。");writeAnalyticsCsv(file,data);openHelp(L"导出完成",L"已导出全部已采集用量和额度历史，不受当前日期筛选限制。");}
            else{
                auto imported=readAnalyticsCsv(file);auto archive=dataDirectory()/L"codex-restored-data.csv";
                if(fs::exists(archive)){auto previous=readAnalyticsCsv(archive);mergeUsageReport(data.usage,previous.usage);mergeQuotaHistory(data.history,previous.history);}
                mergeUsageReport(data.usage,imported.usage);mergeQuotaHistory(data.history,imported.history);
                // Drain pre-import scans so an older result cannot replace restored data.
                usageCancel=true;app->popupUsageCancel=true;
                if(usageTask.valid()){usageTask.wait();std::optional<UsageReport> latest;try{latest=usageTask.get();}catch(...){}if(latest)mergeUsageReport(data.usage,*latest);}
                if(app->popupUsageTask.valid()){app->popupUsageTask.wait();std::optional<UsageReport> latest;try{latest=app->popupUsageTask.get();}catch(...){}if(latest)mergeUsageReport(data.usage,*latest);}
                auto popupCopy=data.usage;fs::create_directories(archive.parent_path());writeAnalyticsCsv(archive,data);
                usageReport=std::move(data.usage);app->quotaHistory=std::move(data.history);app->quotaHistory.dirty=true;app->popupUsage=std::move(popupCopy);
                usageCancel=false;app->popupUsageCancel=false;usageNextScan=GetTickCount64()+120000;app->popupUsageNextScan=GetTickCount64()+120000;EnableWindow(GetDlgItem(content,UsageRefresh),TRUE);
                usageView.dirty=true;layout();InvalidateRect(content,nullptr,FALSE);
                for(auto &overlay:app->overlays)if(overlay->kind==WidgetKind::Codex&&IsWindowVisible(overlay->details))overlay->showDetails();
                openHelp(L"导入完成",L"数据已合并并保存，重复记录不会再次累加。重启后仍可查看恢复的统计。");
            }
        }catch(const std::exception &error){usageCancel=false;app->popupUsageCancel=false;EnableWindow(GetDlgItem(content,UsageRefresh),TRUE);openHelp(id==UsageExport?L"导出失败":L"导入失败",wide(error.what()));}
        return;
    }
    if(id==UsageRefresh){startUsageScan();return;}
    if(id==UsageQuota){if(!quotaPopup)quotaPopup=std::make_unique<QuotaPopup>(app,window,draft);quotaPopup->settings=draft;quotaPopup->reveal();return;}
    if(id==UsagePrevious||id==UsageNext){usageView.groupPage+=id==UsageNext?1:-1;usageView.keyboard=-1;layout();InvalidateRect(content,nullptr,FALSE);return;}
    if(id==UsageSeven||id==UsageThirty){usageView.days=id==UsageSeven?7:30;usageView.selectedDay=0;usageView.project.clear();}
    if(id==UsageCost||id==UsageTokens)usageView.tokens=id==UsageTokens;
    if(id==UsageDay||id==UsageHour)usageView.hourly=id==UsageHour;
    if(id>=UsageModels&&id<=UsageAccounts){usageView.group=id-UsageModels;usageView.project.clear();}
    if(id==UsageClear){usageView.selectedDay=0;usageView.project.clear();}
    usageView.dirty=true;usageView.hovered=-1;usageView.keyboard=-1;usageView.groupPage=0;
    for(auto ctrl:controls){int cid=GetDlgCtrlID(ctrl);if(cid>=UsageSeven&&cid<=UsageImport)InvalidateRect(ctrl,nullptr,TRUE);}
    layout();
    InvalidateRect(content,nullptr,FALSE);
}
void SettingsWindow::usageClick(float x,float y) {
    if(!usageSource.empty()){sharedUsageClick(x,y);return;}
    for(const auto &hit:usageView.hits)if(hit.rect.Contains(x,y)){
        if(hit.action==20){usageView.hovered=int(hit.value);InvalidateRect(content,nullptr,FALSE);return;}
        if(hit.action==21){usageView.selectedDay=usageView.selectedDay==hit.value?0:hit.value;usageView.project.clear();usageView.dirty=true;usageView.hovered=-1;layout();InvalidateRect(content,nullptr,FALSE);return;}
        if(hit.action==22){
            if(usageView.group==1){usageView.project=hit.key;usageView.group=2;usageView.groupPage=0;usageView.dirty=true;for(int id=UsageModels;id<=UsageAccounts;++id)InvalidateRect(GetDlgItem(content,id),nullptr,TRUE);layout();InvalidateRect(content,nullptr,FALSE);return;}
            auto found=std::find_if(usageView.groups.begin(),usageView.groups.end(),[&](const auto &r){return r.key==hit.key;});
            if(found==usageView.groups.end())return;
            const auto &t=found->total;
            auto message=found->title+L"\n"+found->subtitle+L"\n\n输入 "+compactTokens(t.tokens.input)+L"（缓存 "+compactTokens(t.tokens.cached)+L"）\n输出 "+compactTokens(t.tokens.output)+L"（推理 "+compactTokens(t.tokens.reasoning)+L"）\n费用估算 "+costText(t)+L"\n\n按已记录的本地用量估算，非订阅实际扣费。";
            openHelp(usageView.group==2?L"会话用量":L"用量明细",message);return;
        }
    }
}
void SettingsWindow::usageHover(float x,float y) {
    int hovered=-1;for(const auto &hit:usageView.hits)if(hit.action==20&&hit.rect.Contains(x,y)){hovered=int(hit.value);break;}
    if(hovered!=usageView.hovered){usageView.hovered=hovered;InvalidateRect(content,nullptr,FALSE);}
}
void SettingsWindow::drawCodexHeaderTabs(Graphics &g, const GlassPalette &c) {
    float w = float(contentWidth) - 14.f;
    codexTabHits.clear();
    drawHeading(g, L"Codex", RectF(0, 0, 220, 38), 27.f, c.ink);
    RectF segBg(w - 236, 2, 236, 34);
    drawGlassSubCard(g, segBg, c, 9.f);
    RectF tab0(w - 232, 5, 112, 28);
    RectF tab1(w - 116, 5, 112, 28);
    quietButton(g, tab0, L"用量统计", c, codexTab == 0, 12.5f);
    quietButton(g, tab1, L"组件与外观", c, codexTab == 1, 12.5f);
    codexTabHits.push_back({tab0, 1001, 0, {}});
    codexTabHits.push_back({tab1, 1002, 1, {}});
}
bool SettingsWindow::codexHeaderHover(float x, float y) {
    int h = 0;
    for (const auto &hit : codexTabHits)
        if (hit.rect.Contains(x, y)) { h = hit.action; break; }
    if (h != codexHoveredTab) { codexHoveredTab = h; return true; }
    return false;
}
bool SettingsWindow::codexHeaderClick(float x, float y) {
    for (const auto &hit : codexTabHits) {
        if (!hit.rect.Contains(x, y)) continue;
        int nextTab = (hit.action == 1002) ? 1 : 0;
        if (nextTab != codexTab) {
            SendMessageW(styles, CB_SHOWDROPDOWN, FALSE, 0);
            SendMessageW(GetDlgItem(content, 210 /* AppearanceMode */), CB_SHOWDROPDOWN, FALSE, 0);
            SendMessageW(GetDlgItem(content, UsageSource), CB_SHOWDROPDOWN, FALSE, 0);
            codexTab = nextTab;
            scroll = 0;
            if (codexTab == 0 && !usageReport.updated) startUsageScan();
            layout();
            InvalidateRect(content, nullptr, FALSE);
        }
        return true;
    }
    return false;
}
void SettingsWindow::drawUsage(Graphics &g,const GlassPalette &c) {
    if(!usageSource.empty()){drawSharedUsage(g,c);return;}
    usageView.prepare(usageReport);usageView.hits.clear();float w=float(contentWidth)-14;
    bool dark=draft.darkAppearance;
    Color green=parseColor(draft.hourColor,Color(255,33,158,134)),blue=parseColor(draft.weekColor,Color(255,100,141,230));
    Color teal=dark?Color(255,45,212,191):Color(255,13,148,136);
    Color amber=Color(255,245,158,11);

    drawCodexHeaderTabs(g,c);

    auto today=localDay(usageReport.updated?usageReport.updated:utcNow());
    auto begin=usageView.selectedDay?usageView.selectedDay:shiftLocalDay(today,1-usageView.days);
    auto range=usageDate(begin)+L" – "+usageDate(usageView.selectedDay?usageView.selectedDay:today);
    drawUiText(g,L"本机日志 · "+range+((simulatedGlass||app->testing||app->preview)?L" · 模拟数据":L""),RectF(186,49,std::max(80.f,w-380.f),22),12.5f,c.secondary);

    // 1. 三联毛玻璃概览卡（对齐 Antigravity 方案二几何与色条规范）
    const auto &t=usageView.total;
    int64_t grandTotal=t.tokens.total();
    double cacheHitPct=t.tokens.input>0?(double(t.tokens.cached)*100.0/double(t.tokens.input)):0.0;
    int spanDays=usageView.selectedDay?1:std::max(1,usageView.days);
    int64_t dailyAvg=grandTotal/spanDays;

    std::wstring liveQuotaHint;
    if(app->state.q.hour||app->state.q.week){
        if(app->state.q.hour)liveQuotaHint+=L"5h "+windowValue(*app->state.q.hour);
        if(app->state.q.hour&&app->state.q.week)liveQuotaHint+=L" · ";
        if(app->state.q.week)liveQuotaHint+=L"周 "+windowValue(*app->state.q.week);
    }else liveQuotaHint=L"额度待读取";

    float cardW=(w-24.f)/3.f;
    auto summaryCard=[&](float cx,const wchar_t *tag,const std::wstring &topR,const std::wstring &big,const std::wstring &subL,const std::wstring &subR,Color accent){
        drawGlassSubCard(g,RectF(cx,124.f,cardW,96.f),c,10.f);
        fillRound(g,RectF(cx+12,136,4.f,16.f),2.f,accent);
        drawUiText(g,tag,RectF(cx+22,134,topR.empty()?cardW-32:cardW*0.56f,20),12.5f,c.secondary,true);
        if(!topR.empty())drawRightAlign(g,topR,RectF(cx+cardW*0.52f,135,cardW*0.48f-12,18),10.2f,c.secondary);
        drawUiText(g,big,RectF(cx+14,155,cardW-28,32),23.f,c.ink,true);
        drawUiText(g,subL,RectF(cx+14,190,subR.empty()?cardW-28:cardW*0.52f,18),11.f,accent,true);
        if(!subR.empty())drawRightAlign(g,subR,RectF(cx+cardW*0.44f,190,cardW*0.56f-14,18),10.8f,c.secondary);
    };
    summaryCard(0.f,L"API 等价费用估算",liveQuotaHint,costText(t),
                L"输入 "+compactTokens(t.tokens.input)+L" · 输出 "+compactTokens(t.tokens.output),L"",green);
    summaryCard(cardW+12.f,L"已记录总 Token",L"",t.overflow?L"无法汇总":compactTokens(grandTotal),
                L"推理输出 "+compactTokens(t.tokens.reasoning),L"日均 "+compactTokens(dailyAvg),blue);
    summaryCard((cardW+12.f)*2.f,L"上下文缓存与会话",L"",pct1(cacheHitPct)+L" 命中",
                L"缓存读 "+compactTokens(t.tokens.cached),
                std::to_wstring(t.sessions.size())+L" 会话 · "+std::to_wstring(t.requests)+L" 请求",teal);

    // 2. 模型用量四色分段占比条
    float my=232.f;
    drawUiText(g,L"模型用量占比",RectF(0,my,140,20),12.5f,c.ink,true);
    std::map<std::string,int64_t> modelTotals;
    int64_t endRange=shiftLocalDay(usageView.selectedDay?usageView.selectedDay:today,1);
    for(const auto &r:usageReport.entries){
        if(r.at<begin||r.at>=endRange||(!usageView.project.empty()&&r.project!=usageView.project))continue;
        modelTotals[r.model.empty()?"unknown":r.model]+=r.tokens.total();
    }
    if(grandTotal>0&&!modelTotals.empty()){
        std::vector<std::pair<std::string,int64_t>> sorted(modelTotals.begin(),modelTotals.end());
        std::sort(sorted.begin(),sorted.end(),[](const auto &a,const auto &b){return a.second>b.second;});
        std::vector<std::pair<std::wstring,int64_t>> segs;
        int64_t otherSum=0;
        for(size_t i=0;i<sorted.size();++i){
            if(i<3)segs.emplace_back(wide(sorted[i].first),sorted[i].second);
            else otherSum+=sorted[i].second;
        }
        if(otherSum>0)segs.emplace_back(L"其他",otherSum);
        std::wstring legend;
        for(size_t i=0;i<segs.size();++i){
            if(i)legend+=L"  ·  ";
            legend+=segs[i].first+L" "+pct1(double(segs[i].second)*100.0/double(grandTotal));
        }
        drawRightAlign(g,legend,RectF(145,my,w-145,20),11.f,c.secondary);
        Color segCols[4]={green,teal,blue,amber};
        float gap=4.f,availW=w-gap*float(std::max<int>(0,int(segs.size())-1)),curX=0.f;
        for(size_t i=0;i<segs.size();++i){
            float sw=(i+1==segs.size())?std::max(4.f,w-curX):std::max(4.f,float(availW*double(segs[i].second)/double(grandTotal)));
            fillRound(g,RectF(curX,my+24.f,sw,8.f),4.f,segCols[i%4]);
            curX+=sw+gap;
        }
    }else{
        drawRightAlign(g,L"所选范围暂无记录",RectF(150,my,w-150,20),11.f,c.secondary);
        fillRound(g,RectF(0,my+24.f,w,8.f),4.f,c.active);
    }

    // 3. 费用与 Token 渐变面积趋势图
    drawHeading(g,usageView.hourly?L"每小时费用与 Token 趋势":L"每日费用与 Token 趋势",RectF(0,278,240,26),15.f,c.ink);
    RectF plot(44,316,w-52,102);double maxValue=0;
    for(const auto &b:usageView.bins)maxValue=std::max(maxValue,usageView.tokens?double(b.total.tokens.total()):b.total.cost);
    double ceiling=usageView.tokens?std::max(1000.,std::ceil(maxValue/100000)*100000):std::max(1.,std::ceil(maxValue));
    Pen grid(c.border,1);
    for(int i=0;i<3;++i){float y=plot.GetBottom()-plot.Height*i/2;g.DrawLine(&grid,plot.X,y,plot.GetRight(),y);auto value=usageView.tokens?compactTokens(int64_t(ceiling*i/2)):dollarAmount(ceiling*i/2);drawRightAlign(g,value,RectF(0,y-10,38,20),10.f,c.muted);}
    if(!usageView.bins.empty()){
        size_t n=usageView.bins.size();
        float step=n>1?plot.Width/float(n-1):plot.Width;
        int labelsEvery=n<=7?1:usageView.hourly?4:int(std::ceil(n/6.));
        for(size_t i=0;i<n;++i){const auto &b=usageView.bins[i];
            float px=n>1?plot.X+step*float(i):plot.X+plot.Width*0.5f;
            float hitL=i==0?plot.X:px-step*0.5f,hitR=i+1==n?plot.GetRight():px+step*0.5f;
            usageView.hits.push_back({RectF(hitL,plot.Y,std::max(4.f,hitR-hitL),plot.Height+22),20,int64_t(i),{}});
            if(int(i)%labelsEvery==0||i+1==n)drawUiText(g,b.label,RectF(px-26,plot.GetBottom()+6,52,18),10.f,c.secondary,false,true);
        }
        int64_t peak=1;for(const auto &bin:usageView.bins)peak=std::max(peak,bin.total.tokens.total());
        if(usageView.tokens)peak=int64_t(ceiling);
        std::vector<PointF> tSeg;auto strokeT=[&]{smoothAreaLine(g,tSeg,blue,2.3f,true,plot.GetBottom());tSeg.clear();};
        for(size_t i=0;i<n;++i){const auto &bin=usageView.bins[i];
            bool known=(!usageReport.partial&&usageReport.oldest&&(usageView.hourly||bin.at>=localDay(usageReport.oldest)))||bin.total.requests>0||bin.total.tokens.total()>0;
            if(!known){strokeT();continue;}
            float px=n>1?plot.X+step*float(i):plot.X+plot.Width*0.5f;
            tSeg.emplace_back(px,plot.GetBottom()-plot.Height*float(double(bin.total.tokens.total())/peak));
        }strokeT();
        if(!usageView.tokens){
            std::vector<PointF> cSeg;auto strokeC=[&]{smoothAreaLine(g,cSeg,green,2.2f,true,plot.GetBottom());cSeg.clear();};
            for(size_t i=0;i<n;++i){const auto &bin=usageView.bins[i];
                if((usageReport.partial&&!bin.total.requests)||bin.total.unpriced){strokeC();continue;}
                float px=n>1?plot.X+step*float(i):plot.X+plot.Width*0.5f;
                cSeg.emplace_back(px,plot.GetBottom()-plot.Height*float(bin.total.cost/ceiling));
            }strokeC();
        }
        if(usageView.hovered>=0&&usageView.hovered<int(n)){
            const auto &bin=usageView.bins[size_t(usageView.hovered)];
            bool known=(!usageReport.partial&&usageReport.oldest&&(usageView.hourly||bin.at>=localDay(usageReport.oldest)))||bin.total.requests>0||bin.total.tokens.total()>0;
            float hx=n>1?plot.X+step*float(usageView.hovered):plot.X+plot.Width*0.5f;
            Pen marker(blue,1);marker.SetDashStyle(DashStyleDash);g.DrawLine(&marker,hx,plot.Y,hx,plot.GetBottom());
            usageTip(g,RectF(std::clamp(hx-165,plot.X,plot.GetRight()-330),plot.Y+4,330,26),
                     bin.label+L" · "+(known?(costText(bin.total)+L" · "+exactTokens(bin.total.tokens.total())+L" Token"):L"未覆盖记录"),c);
        }
    }
    std::wstring inspected=usageView.hourly?usageDate(usageView.selectedDay?usageView.selectedDay:today)+L" · 每小时明细":L"绿线：估算费用 · 蓝线：Token 消耗（移动至曲线查看当日明细）";
    if(usageView.hovered>=0&&usageView.hovered<int(usageView.bins.size())){const auto &b=usageView.bins[size_t(usageView.hovered)];inspected=b.label+L" · "+costText(b.total)+L" · "+exactTokens(b.total.tokens.total())+L" Token";}
    drawUiText(g,inspected,RectF(44,442,w-44,20),10.8f,c.secondary);

    // 4. 过去一年 Token 活跃度热力图
    paintUsageHeatmap(g,c,green,blue,usageView,usageView.heat,today,usageView.coverageStart,usageReport.partial,usageView.selectedDay,w,468,false);

    // 5. 分组明细列表（带微缩缓存命中进度条）
    divider(g,c,664,w);
    auto groupLabel=!usageView.project.empty()?projectName(usageView.project)+L" · 会话":usageView.group==0?L"模型":usageView.group==1?L"工作区项目（点击下钻会话）":usageView.group==2?L"会话":L"账户归属";
    drawUiText(g,groupLabel,RectF(0,714,w*.46f,20),11,c.secondary);
    drawUiText(g,L"缓存命中率",RectF(w*.48f,714,140,20),11,c.secondary);
    drawRightAlign(g,L"总 Token",RectF(w*.68f,714,w*.14f,20),11,c.secondary);
    drawRightAlign(g,L"估算费用",RectF(w*.83f,714,w*.17f,20),11,c.secondary);

    usageView.groupPage=std::clamp(usageView.groupPage,0,std::max(0,(int(usageView.groups.size())-1)/5));
    size_t groupFirst=size_t(usageView.groupPage)*5,shown=std::min<size_t>(5,usageView.groups.size()-groupFirst);
    float rowY=738.f;
    for(size_t n=0;n<shown;++n){size_t i=groupFirst+n;const auto &row=usageView.groups[i];divider(g,c,rowY-2,w);
        if(usageView.keyboard==int(i))fillRound(g,RectF(0,rowY-1,w,50),5,c.hover);
        drawUiText(g,row.title,RectF(2,rowY+3,w*.45f,22),13,c.ink,true);
        auto sub=row.subtitle.empty()?std::to_wstring(row.total.sessions.size())+L" 个会话":row.subtitle;
        drawUiText(g,sub,RectF(2,rowY+26,w*.45f,18),10.5f,c.secondary);
        double rHit=row.total.tokens.input>0?(double(row.total.tokens.cached)*100.0/double(row.total.tokens.input)):0.0;
        float bx=w*.48f,bw=88.f,by=rowY+20.f;
        fillRound(g,RectF(bx,by,bw,5.f),2.5f,c.active);
        if(rHit>0)fillRound(g,RectF(bx,by,std::max(4.f,bw*float(std::clamp(rHit,0.,100.)/100.)),5.f),2.5f,green);
        drawUiText(g,std::to_wstring(int(std::round(rHit)))+L"%",RectF(bx+bw+7,rowY+13,44,20),11.f,green,true);
        drawRightAlign(g,compactTokens(row.total.tokens.total()),RectF(w*.68f,rowY+13,w*.14f,22),12,c.ink);
        drawRightAlign(g,costText(row.total),RectF(w*.83f,rowY+13,w*.17f,22),12.5f,c.ink,true);
        usageView.hits.push_back({RectF(0,rowY,w,50),22,int64_t(i),row.key});rowY+=52;
    }
    if(!shown){drawUiText(g,usageTask.valid()?L"正在读取本地会话日志…":usageReport.error.empty()?L"所选日期没有可统计的本地记录。":usageReport.error,RectF(0,756,w,52),13.5f,c.secondary,false,true);}
    rowY=float(usageRowsEnd(usageView));
    if(usageView.groups.size()>5){drawUiText(g,L"第 "+std::to_wstring(usageView.groupPage+1)+L" / "+std::to_wstring((usageView.groups.size()+4)/5)+L" 页",RectF(0,rowY+10,w-210,24),11,c.secondary);rowY+=48;}
    if(usageReport.partial||!usageReport.error.empty()||t.unpriced){
        auto status=!usageReport.error.empty()?usageReport.error:usageReport.pending?L"正在补齐本地历史记录。":t.unpriced?L"部分记录价格未知，费用仅包含已定价部分。":L"部分记录无法完整解析，统计可能不完整。";
        drawUiText(g,status,RectF(0,rowY+8,w,36),11,c.warning);rowY+=54;
    }
    divider(g,c,rowY+10,w);drawUiText(g,L"本地记录的标准 API 等价估算，非订阅实际扣费；缓存为输入子集，推理为输出子集（单价核对 2026-11-14）。",RectF(0,rowY+20,w,22),11,c.secondary);
}

void paintUsageHeatmap(Graphics &g, const GlassPalette &c, Color green, Color blue, UsageView &view, const std::map<int64_t, int64_t> &days, int64_t today, int64_t coverageStart, bool partial, int64_t selected, float w, float top, bool shared) {
    divider(g,c,top,w);drawHeading(g,L"Token 活跃度",RectF(0,top+12,200,27),16,c.ink);drawUiText(g,shared?L"过去一年 · 同步记录":L"过去一年 · 本地记录",RectF(w-200,top+14,200,24),11,c.secondary,false,true);
    constexpr int weeks=53;float gap=3,cw=std::max(3.f,(w-28-gap*(weeks-1))/weeks),ch=std::min(10.f,cw);float heatY=top+70;
    time_t at=today;tm tmNow{};localtime_s(&tmNow,&at);int weekday=(tmNow.tm_wday+6)%7;
    auto first=shiftLocalDay(today,-weekday-52*7);int64_t maxHeat=1;for(const auto &h:days)maxHeat=std::max(maxHeat,h.second);
    int lastMonth=-1;
    for(int week=0;week<weeks;++week){auto monday=shiftLocalDay(first,week*7);time_t m=monday;tm date{};localtime_s(&date,&m);
        if(date.tm_mon!=lastMonth){if(week<weeks-2)drawUiText(g,std::to_wstring(date.tm_mon+1)+L"月",RectF(28+week*(cw+gap),top+48,42,18),10.5f,c.secondary);lastMonth=date.tm_mon;}
        for(int d=0;d<7;++d){auto day=shiftLocalDay(monday,d);if(day>today)continue;RectF cell(28+week*(cw+gap),heatY+d*(ch+gap),cw,ch);
            auto found=days.find(day);int64_t count=found==days.end()?0:found->second;
            bool known=shared?found!=days.end():coverageStart&&day>=coverageStart&&(!partial||count>0);
            Color fill=c.hover;if(count>0){int alpha=55+int(200*std::sqrt(double(count)/maxHeat));fill=Color(BYTE(alpha),green.GetR(),green.GetG(),green.GetB());}
            fillRound(g,cell,1.5f,fill);
            if(!known){Pen slash(c.border,1);g.DrawLine(&slash,cell.X,cell.GetBottom(),cell.GetRight(),cell.Y);}
            else view.hits.push_back({cell,21,day,{}});
            if(day==selected){Pen focus(blue,1.6f);g.DrawRectangle(&focus,cell);}
        }
    }
    for(int d:{0,2,4})drawUiText(g,d==0?L"一":d==2?L"三":L"五",RectF(0,heatY+d*(ch+gap)-4,20,20),10.5f,c.secondary);
    float heatEnd=heatY+7*(ch+gap);
    auto heatNote=selected?usageDate(selected)+L" · "+compactTokens(days.count(selected)?days.at(selected):0)+L" Token":shared?L"点击日期查看当日曲线；斜线表示未上报。":L"点击日期查看当日统计；斜线表示未覆盖。";
    drawUiText(g,heatNote,RectF(0,heatEnd+7,w,24),11,c.secondary);
}

int quotaCardHeight(const State &s,const Settings &settings,int maximum,bool history) {
    (void)settings;(void)history;return std::min(maximum,706+int(s.q.extraWindows.size())*98);
}
double TokenRoll::position(size_t column,int64_t now) const {
    const auto &c=columns.at(column);
    if(started<0)return c.to;
    double p=std::clamp(double(now-started-int64_t(column)*Stagger)/Duration,0.,1.);
    double eased=1-std::pow(1-p,3);
    return c.from+(c.to-c.from)*eased;
}
bool TokenRoll::running(int64_t now) const {
    return started>=0&&!columns.empty()&&now<started+Duration+int64_t(columns.size()-1)*Stagger;
}
void TokenRoll::update(std::optional<int64_t> tokens,int64_t localDate,bool enabled,int64_t now) {
    if(!tokens){*this={};return;}
    auto next=exactTokens(*tokens);
    bool opening=!value||day!=localDate;
    if(!opening&&next==text&&enabled){value=tokens;return;}
    int direction=opening||*tokens>=value.value_or(0)?1:-1;
    bool compatible=!opening&&next.size()==text.size();
    std::vector<Column> nextColumns(next.size());
    bool moving=false;
    for(size_t i=0;i<next.size();++i){
        if(next[i]<L'0'||next[i]>L'9')continue;
        double digit=next[i]-L'0',from=digit,to=digit;
        if(enabled){
            if(opening){from=0;to=10+digit;}
            else if(compatible&&text[i]>=L'0'&&text[i]<=L'9'){
                from=position(i,now);
                to=digit+10*(direction>0?std::ceil((from-digit)/10):std::floor((from-digit)/10));
            }else from=digit-direction*10;
        }
        nextColumns[i]={from,to};moving=moving||from!=to;
    }
    text=std::move(next);columns=std::move(nextColumns);value=tokens;day=localDate;started=moving?now:-1;
}
static void drawRollingTokens(Graphics &g,RectF area,const TokenRoll &roll,int64_t now,Color ink) {
    if(roll.text.empty())return;
    float size=24;
    auto widthAt=[&](float em){float w=0;for(auto ch:roll.text)w+=uiTextWidth(g,std::wstring(1,ch),em,true,true);return w+em/3;};
    while(size>6&&widthAt(size)>area.Width)size-=.5f;
    Font font(L"Segoe UI",size,FontStyleBold,UnitPixel);
    StringFormat format(StringFormat::GenericTypographic());
    format.SetFormatFlags(format.GetFormatFlags()|StringFormatFlagsNoWrap|StringFormatFlagsNoClip);
    SolidBrush brush(ink);
    auto saved=g.Save();g.SetClip(area,CombineModeIntersect);g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    float x=area.X+size/6,top=area.Y+(area.Height-font.GetHeight(&g))/2;
    auto glyph=[&](wchar_t ch,float offset){wchar_t str[]={ch,0};g.DrawString(str,1,&font,PointF(x,top+offset),&format,&brush);};
    for(size_t i=0;i<roll.text.size();++i){
        auto ch=roll.text[i];float advance=uiTextWidth(g,std::wstring(1,ch),size,true,true);
        if(ch>=L'0'&&ch<=L'9'){
            double p=roll.position(i,now),whole=std::floor(p);float fraction=float(p-whole);
            int digit=(int(whole)%10+10)%10;
            glyph(wchar_t(L'0'+digit),-fraction*area.Height);
            if(fraction>0)glyph(wchar_t(L'0'+(digit+1)%10),(1-fraction)*area.Height);
        }else glyph(ch,0);
        x+=advance;
    }
    g.Restore(saved);
}
void QuotaCardView::syncUsage(const HubRuntime &hub, const HubSettings &config) {
    if (openMenu==7) return;
    const auto revision = hub.revision();
    if (hubRevision == revision && hubMode == config.mode) return;
    const bool first = hubMode <= 0;
    hubRevision = revision;
    hubMode = config.mode;
    usageSources.clear();
    sharedDaily.clear();
    if (!hubMode) { usageSource.clear(); return; }

    auto snapshot = hub.view();
    usageSources = {{"", L"本机日志"}, {"*", L"全部设备"}};
    if (snapshot.is_object()) {
        for (const auto &device : snapshot.value("devices", json::array())) {
            auto id = device.value("deviceId", std::string());
            if (id.empty()) continue;
            auto name = device.value("hostname", id);
            usageSources.emplace_back(id, wide(name.empty() ? id : name) +
                (id == config.deviceId ? L"（本机）" : L""));
        }
    }
    if (first || std::none_of(usageSources.begin(), usageSources.end(),
            [&](const auto &source) { return source.first == usageSource; })) usageSource = "*";
    if (usageSource.empty()) return;

    auto report = hubSharedUsage(snapshot, usageSource, 0, 0);
    for (const auto &day : report["daily"])
        sharedDaily[wide(day["date"].get<std::string>())] = day["tokens"].get<int64_t>();
}

void paintQuotaCard(Graphics &g,float width,float height,const State &s,const Settings &settings,const QuotaHistory &history,QuotaCardView &view,bool simulated,const UsageReport *usage,int64_t frameTime,bool animate) {
    auto now=frameTime<0?int64_t(GetTickCount64()):frameTime;
    const auto &c=glassPalette(settings.darkAppearance);
    Color green=parseColor(settings.hourColor,Color(255,33,158,134)),blue=parseColor(settings.weekColor,Color(255,100,141,230));
    view.hits.clear();
    RectF close(width-36,11,22,25);
    view.hits.push_back({close,5});
    RectF menuAnchor;
    view.history=false;
    const bool shared=!view.usageSource.empty();

    // 1. 聚合近 7 天与今日 Token 明细及热门模型（用于顶部双卡与底部模型条）
    bool ready=shared?!view.sharedDaily.empty():usage&&usage->available;
    UsageView trend;auto today=localDay(utcNow());
    for(int i=-6;i<=0;++i){auto day=shiftLocalDay(today,i);trend.bins.push_back({day,usageDate(day),{}});}
    std::map<std::string,int64_t> todayModels,weekModels;
    if(ready&&!shared)for(const auto &entry:usage->entries){
        if(entry.at<trend.bins.front().at||entry.at>=shiftLocalDay(today,1))continue;
        auto day=localDay(entry.at);auto bin=std::lower_bound(trend.bins.begin(),trend.bins.end(),day,[](const auto &a,int64_t b){return a.at<b;});
        if(bin!=trend.bins.end()&&bin->at==day){bin->total.add(entry);trend.total.add(entry);}
        if(!entry.model.empty()){
            weekModels[entry.model]+=entry.tokens.total();
            if(day==today)todayModels[entry.model]+=entry.tokens.total();
        }
    }
    std::vector<std::optional<int64_t>> values;
    int64_t sharedTotal=0;bool hasSharedDay=false;
    for(const auto &bin:trend.bins){
        if(shared){
            auto date=usageDate(bin.at,true);std::replace(date.begin(),date.end(),L'/',L'-');
            auto found=view.sharedDaily.find(date);
            if(found==view.sharedDaily.end())values.push_back(std::nullopt);
            else{values.push_back(found->second);sharedTotal+=found->second;hasSharedDay=true;}
        }else{
            bool known=ready&&((!usage->partial&&usage->oldest&&bin.at>=localDay(usage->oldest))||bin.total.requests>0||bin.total.tokens.total()>0);
            values.push_back(known?std::optional<int64_t>(bin.total.tokens.total()):std::nullopt);
        }
    }
    auto total=trend.bins.back().total;
    auto todayValue=shared?values.back():ready&&!total.overflow?std::optional<int64_t>(total.tokens.total()):std::nullopt;
    auto weekValue=(shared?hasSharedDay:ready&&!trend.total.overflow)?std::optional<int64_t>(shared?sharedTotal:trend.total.tokens.total()):std::nullopt;

    auto visibility=settings.visibility(s.q);
    auto windows=allQuotaWindows(s.q,visibility.hour,visibility.week);
    view.windows=windows;

    // 2. 顶部双毛玻璃内嵌子卡（对齐 Antigravity 方案二双卡片结构）
    auto body=g.Save();
    float bodyScale=std::min(1.f,std::max(.4f,(height-118.f)/588.f));
    g.TranslateTransform(0,48.f);g.ScaleTransform(1,bodyScale);g.TranslateTransform(0,-48.f);

    float cardW=visibility.count()==2?(width-50.f)/2.f:(width-40.f);
    auto drawSubQuotaCard=[&](float x,const wchar_t *title,const wchar_t *sub,WindowQuota q,Color accent,
                              const wchar_t *footLabel,std::optional<int64_t> footTok){
        RectF box(x,50.f,cardW,154.f);
        drawGlassSubCard(g,box,c,11.f);
        SolidBrush dot(s.stale()?c.muted:accent);
        g.FillEllipse(&dot,x+12.f,64.f,8.f,8.f);
        drawUiText(g,title,RectF(x+25,57,cardW-34,22),13.5f,c.ink,true);
        drawUiText(g,sub,RectF(x+12,78,cardW-24,17),10.5f,c.secondary);
        drawUiText(g,windowValue(q),RectF(x+12,97,94,30),24.f,s.stale()?c.secondary:accent,true);
        drawRightAlign(g,timeLabel(q.resets),RectF(x+86,107,cardW-98,18),10.5f,c.secondary);
        fillRound(g,RectF(x+12,134,cardW-24,4.8f),2.4f,c.active);
        if(q.minutes&&q.remaining>0)fillRound(g,RectF(x+12,134,(cardW-24)*float(std::clamp(q.remaining,0.,100.)/100.),4.8f),2.4f,s.stale()?c.muted:accent);
        Pen sep(c.border,1);g.DrawLine(&sep,x+12,152.f,x+cardW-12,152.f);
        drawUiText(g,footLabel,RectF(x+12,161,72,20),11.f,c.secondary);
        drawRightAlign(g,footTok?exactTokens(*footTok):L"--",RectF(x+76,159,cardW-88,24),14.f,c.ink,true);
    };
    if(visibility.hour){
        auto q=s.q.hour.value_or(WindowQuota{});if(s.q.hour)q.minutes=300;
        drawSubQuotaCard(20.f,L"5 小时额度",L"主窗口 · 滑动重置",q,green,L"今日消耗",todayValue);
    }
    if(visibility.week){
        auto q=s.q.week.value_or(WindowQuota{});if(s.q.week)q.minutes=10080;
        drawSubQuotaCard(visibility.hour?(30.f+cardW):20.f,L"每周额度",L"周期配额 · 7 日重置",q,blue,
                         visibility.hour?L"近 7 天":L"今日消耗",visibility.hour?weekValue:todayValue);
    }

    // 3. 今日 Token 逐位滚动数字 + 缓存/新增双色比例条
    float sy=216.f;
    view.todayTokens.update(todayValue,today,animate&&settings.pref().animate&&motionEnabled(),now);
    drawUiText(g,L"今日 Token",RectF(20,sy,100,20),12.f,c.secondary);
    if(shared){
        drawRightAlign(g,L"近 7 天 "+(weekValue?exactTokens(*weekValue):L"--")+L" · 按设备上报口径",RectF(120,sy,width-140,20),11.f,c.secondary);
    }else if(ready){
        double hit=total.tokens.input>0?(double(total.tokens.cached)*100.0/double(total.tokens.input)):0.0;
        drawRightAlign(g,L"估算 "+costText(total)+L" · "+std::to_wstring(total.requests)+L" 次请求 · 缓存 "+pct1(hit),RectF(115,sy,width-135,20),11.f,c.secondary);
    }else{
        drawRightAlign(g,L"近 7 天 --",RectF(120,sy,width-140,20),11.f,c.secondary);
    }
    if(todayValue)drawRollingTokens(g,RectF(20,sy+20,225,30),view.todayTokens,now,c.ink);
    else drawUiText(g,!shared&&ready?L"无法汇总":L"--",RectF(20,sy+20,225,30),23.f,c.ink,true);

    float barW=width-40.f;
    if(!shared&&ready&&total.tokens.total()>0){
        int64_t cached=total.tokens.cached;
        int64_t freshOut=std::max<int64_t>(0,total.tokens.total()-cached);
        drawRightAlign(g,L"缓存读 "+compactTokens(cached)+L"  |  新增+输出 "+compactTokens(freshOut),RectF(215,sy+27,width-235,20),10.8f,c.ink);
        double r=std::clamp(double(cached)/double(total.tokens.total()),0.0,1.0);
        if(r>=0.995)fillRound(g,RectF(20,sy+55,barW,5.5f),2.7f,green);
        else if(r<=0.005)fillRound(g,RectF(20,sy+55,barW,5.5f),2.7f,blue);
        else{
            float gSeg=std::max(6.f,float(barW*r)-2.f),bSeg=std::max(6.f,barW-gSeg-4.f);
            fillRound(g,RectF(20,sy+55,gSeg,5.5f),2.7f,green);
            fillRound(g,RectF(20+gSeg+4.f,sy+55,bSeg,5.5f),2.7f,blue);
        }
    }else{
        drawRightAlign(g,shared?L"上方为本机实时额度":L"输入 -- · 输出 --",RectF(215,sy+27,width-235,20),10.8f,c.secondary);
        fillRound(g,RectF(20,sy+55,barW,5.5f),2.7f,c.active);
    }

    // 4. 额度历史（保留下拉选择，同时增加 5h / 每周 快捷胶囊一键切换）
    float hy=290.f;
    drawUiText(g,L"额度历史",RectF(20,hy,100,24),13.5f,c.ink,true);
    if(windows.empty()){
        drawUiText(g,L"尚无可用额度窗口",RectF(20,hy+36,width-40,70),12.f,c.secondary,false,true);
    }else{
        view.selected=std::clamp(view.selected,0,int(windows.size())-1);
        const auto &selected=windows[size_t(view.selected)];
        int hourIdx=-1,weekIdx=-1;
        for(size_t i=0;i<windows.size();++i){if(windows[i].id=="hour")hourIdx=int(i);if(windows[i].id=="week")weekIdx=int(i);}
        RectF picker(width-164,hy-1,144,24);
        if(hourIdx>=0&&weekIdx>=0&&windows.size()>2){
            RectF b5(width-228,hy-1,64,24),bw(width-158,hy-1,60,24),bm(width-92,hy-1,72,24);
            quietButton(g,b5,L"5 小时",c,view.selected==hourIdx,11.f);
            quietButton(g,bw,L"每周",c,view.selected==weekIdx,11.f);
            quietButton(g,bm,L"更多 ▾",c,view.selected!=hourIdx&&view.selected!=weekIdx,11.f);
            view.hits.push_back({RectF(b5.X,48.f+(b5.Y-48.f)*bodyScale,b5.Width,b5.Height*bodyScale),10,hourIdx});
            view.hits.push_back({RectF(bw.X,48.f+(bw.Y-48.f)*bodyScale,bw.Width,bw.Height*bodyScale),10,weekIdx});
            picker=bm;
        }else if(hourIdx>=0&&weekIdx>=0){
            RectF b5(width-156,hy-1,66,24),bw(width-84,hy-1,64,24);
            quietButton(g,b5,L"5 小时",c,view.selected==hourIdx,11.f);
            quietButton(g,bw,L"每周",c,view.selected==weekIdx,11.f);
            view.hits.push_back({RectF(b5.X,48.f+(b5.Y-48.f)*bodyScale,b5.Width,b5.Height*bodyScale),10,hourIdx});
            view.hits.push_back({RectF(bw.X,48.f+(bw.Y-48.f)*bodyScale,bw.Width,bw.Height*bodyScale),10,weekIdx});
            // 保留隐藏/兼容下拉锚点于当前激活按钮右侧，保证测试与全部窗口列表可展开
            picker=view.selected==hourIdx?b5:bw;
        }else{
            quietButton(g,picker,wide(selected.label)+L"  ▾",c,false,11.f);
        }
        view.hits.push_back({RectF(picker.X,48.f+(picker.Y-48.f)*bodyScale,picker.Width,picker.Height*bodyScale),4});
        if(view.openMenu==4)menuAnchor=view.hits.back().rect;

        auto samples=history.series(s.q,selected.id);
        RectF hPlot(48,hy+34,width-70,68);
        Pen grid(c.border,1);
        for(int i=0;i<3;++i){float yy=hPlot.GetBottom()-hPlot.Height*i/2;g.DrawLine(&grid,hPlot.X,yy,hPlot.GetRight(),yy);drawRightAlign(g,std::to_wstring(i*50)+L"%",RectF(10,yy-9,32,18),9.5f,c.secondary);}
        if(samples.empty()||s.q.accountKey.empty()){
            drawUiText(g,L"等待采样以记录额度历史",hPlot,12.f,c.secondary,false,true);
        }else{
            Pen guide(c.muted,1);guide.SetDashStyle(DashStyleDash);g.DrawLine(&guide,hPlot.X,hPlot.Y,hPlot.GetRight(),hPlot.GetBottom());
            auto end=selected.window.resets,start=end-int64_t(selected.window.minutes)*60;
            std::vector<PointF> points;
            for(const auto &sample:samples)points.emplace_back(hPlot.X+hPlot.Width*float(double(sample.at-start)/std::max<int64_t>(1,end-start)),hPlot.Y+hPlot.Height*float(1-sample.remaining/100));
            Color curveCol=(selected.id=="hour")?green:blue;
            smoothAreaLine(g,points,curveCol,2.3f,true,hPlot.GetBottom());
            drawUiText(g,selected.window.minutes<=300?timeLabel(start,false).substr(0,5):usageDate(start),RectF(48,hPlot.GetBottom()+4,65,18),9.5f,c.secondary);
            drawUiText(g,L"● 当前 "+windowValue(selected.window),RectF(116,hPlot.GetBottom()+4,105,18),10.f,curveCol,true);
            drawRightAlign(g,(selected.window.minutes<=300?timeLabel(end,false).substr(0,5):usageDate(end))+L" 重置 · 虚线均匀参考",RectF(width-215,hPlot.GetBottom()+4,193,18),9.5f,c.secondary);
        }
    }

    // 5. 近 7 天 Token 渐变面积曲线
    float dy=428.f;
    drawUiText(g,L"近 7 天 Token 消耗曲线",RectF(20,dy,210,24),13.5f,c.ink,true);
    RectF plot(48,dy+34,width-70,76);Pen grid(c.border,1);
    for(int i=0;i<3;++i){float yy=plot.Y+plot.Height*i/2;g.DrawLine(&grid,plot.X,yy,plot.GetRight(),yy);}
    if(shared?hasSharedDay:ready){
        int64_t peak=1;for(auto value:values)if(value)peak=std::max(peak,*value);
        drawRightAlign(g,L"单日峰值 "+compactTokens(peak),RectF(width-165,dy+3,145,20),11.f,c.secondary);
        drawRightAlign(g,compactTokens(peak),RectF(8,plot.Y-8,34,16),9.5f,c.secondary);
        drawRightAlign(g,L"0",RectF(10,plot.GetBottom()-8,32,16),9.5f,c.secondary);
        std::vector<PointF> segment;
        auto stroke=[&]{smoothAreaLine(g,segment,blue,2.3f,true,plot.GetBottom());segment.clear();};
        for(size_t i=0;i<trend.bins.size();++i){const auto &b=trend.bins[i];
            float x=plot.X+plot.Width*i/std::max<size_t>(1,trend.bins.size()-1);
            float left=i==0?plot.X:x-plot.Width/12,right=i+1==trend.bins.size()?plot.GetRight():x+plot.Width/12;
            auto caption=usageDate(b.at,true)+L" · "+(values[i]?exactTokens(*values[i])+L" Token":L"暂无记录");
            if(!shared&&values[i]&&b.total.cost>0)caption+=L" · "+costText(b.total);
            view.hits.push_back({RectF(left,48.f+(plot.Y-48.f)*bodyScale,right-left,(plot.Height+22.f)*bodyScale),6,int64_t(i),utf8(caption)});
            if(!values[i])stroke();else{float yy=plot.GetBottom()-plot.Height*float(double(*values[i])/peak);segment.emplace_back(x,yy);}
            if(i%2==0)drawUiText(g,b.label,RectF(x-22,plot.GetBottom()+5,44,18),9.5f,c.secondary,false,true);
        }stroke();
    }else drawUiText(g,shared?L"近 7 天暂无同步用量":L"暂无可用的本地用量记录",plot,12.f,c.secondary,false,true);

    // 6. 今日/近期热门模型条
    RectF strip(20,574,width-40,32);
    drawGlassSubCard(g,strip,c,8.f);
    const auto &modelSrc=!todayModels.empty()?todayModels:weekModels;
    if(!shared&&!modelSrc.empty()){
        std::vector<std::pair<std::string,int64_t>> sorted(modelSrc.begin(),modelSrc.end());
        std::sort(sorted.begin(),sorted.end(),[](const auto &a,const auto &b){return a.second>b.second;});
        int64_t sumM=0;for(const auto &kv:sorted)sumM+=kv.second;
        std::wstring summary=!todayModels.empty()?L"今日热门：":L"近 7 天热门：";
        for(size_t i=0;i<std::min<size_t>(3,sorted.size());++i){
            if(i)summary+=L" · ";
            int pct=sumM>0?int(std::round(double(sorted[i].second)*100.0/double(sumM))):0;
            summary+=wide(sorted[i].first)+L" ("+std::to_wstring(pct)+L"%)";
        }
        drawUiText(g,summary,RectF(30,574,width-60,32),10.8f,c.ink);
    }else{
        drawUiText(g,shared?L"多设备共享汇总：点击下方查看设备与会话详情":L"热门模型：运行本地 Codex 任务后自动汇总",RectF(30,574,width-60,32),10.8f,c.secondary);
    }

    // 7. 额外额度窗口（Spark / 月度额度等，采用同款紧凑毛玻璃子卡）
    float extraY=618.f;
    int capacity=std::max(0,int(((height-72.f-48.f)/bodyScale+48.f-extraY+1)/98.f));
    if(!s.q.extraWindows.empty()){
        view.extraScroll=std::clamp(view.extraScroll,0,std::max(0,int(s.q.extraWindows.size())-capacity));
        for(int i=view.extraScroll;i<int(s.q.extraWindows.size())&&i<view.extraScroll+capacity;++i){
            const auto &ex=s.q.extraWindows[size_t(i)];
            Color col=i%2?blue:green;
            drawGlassSubCard(g,RectF(20,extraY,width-40,86),c,10.f);
            drawUiText(g,wide(ex.label),RectF(32,extraY+10,width-160,20),13.f,c.ink,true);
            drawRightAlign(g,windowValue(ex.window),RectF(width-130,extraY+8,98,24),18.f,s.stale()?c.secondary:col,true);
            fillRound(g,RectF(32,extraY+42,width-64,4.5f),2.2f,c.active);
            if(ex.window.minutes&&ex.window.remaining>0)fillRound(g,RectF(32,extraY+42,(width-64)*float(std::clamp(ex.window.remaining,0.,100.)/100.),4.5f),2.2f,s.stale()?c.muted:col);
            drawUiText(g,L"重置 "+timeLabel(ex.window.resets),RectF(32,extraY+56,width-64,18),10.5f,c.secondary);
            extraY+=98.f;
        }
        if(capacity<int(s.q.extraWindows.size()))drawUiText(g,L"滚轮查看其他额度",RectF(20,(height-75.f-48.f)/bodyScale+48.f,width-40,18),10.f,c.secondary);
    }
    g.Restore(body);

    // 悬停曲线提示（置于图表内部上方，避免遮挡标题）
    for(const auto &hit:view.hits)if(hit.action==6&&hit.value==view.hoveredDay){
        float x=hit.rect.X+hit.rect.Width/2;Pen marker(blue,1);marker.SetDashStyle(DashStyleDash);g.DrawLine(&marker,x,hit.rect.Y,x,hit.rect.GetBottom()-15);
        usageTip(g,RectF(std::clamp(x-145.f,48.f,std::max(48.f,width-22.f-290.f)),hit.rect.Y+3.f,290.f,23.f),wide(hit.key),c);break;
    }

    RectF open(20,height-60,width-40,30);quietButton(g,open,L"查看 Codex 用量与会话明细  ›",c,false,12.f);view.hits.push_back({open,3});
    auto footer=simulated?L"模拟额度与 Token 数据":s.error.empty()?L"更新 "+(s.updated?timeLabel(s.updated,false):L"尚无")+L" · "+std::to_wstring(s.interval)+L" 秒刷新":s.error;
    drawUiText(g,footer,RectF(20,height-24,width-40,18),10.f,s.stale()?c.warning:c.secondary);

    // 顶栏（标题 + 套餐徽标 + 设备来源切换 + 关闭）
    drawHeading(g,L"Codex 额度看板",RectF(20,11,175,30),19.5f,c.ink);
    float titleRight=20.f+uiTextWidth(g,L"Codex 额度看板",19.5f,true)+10.f;
    std::wstring planStr=s.q.planLabel();
    float planW=std::clamp(uiTextWidth(g,planStr,11.f,false)+18.f,44.f,96.f);
    quietButton(g,RectF(titleRight,15,planW,22),planStr,c,false,11.f);
    if(!view.usageSources.empty()){
        auto selected=std::find_if(view.usageSources.begin(),view.usageSources.end(),[&](const auto &source){return source.first==view.usageSource;});
        RectF picker(width-168,14,124,24);
        if(selected!=view.usageSources.end())quietButton(g,picker,selected->second+L"  ▾",c,false,11.f);
        view.hits.push_back({picker,7});
        if(view.openMenu==7)menuAnchor=picker;
    }
    drawUiText(g,L"×",close,18.f,c.secondary,false,true);

    if(!view.openMenu||menuAnchor.Width==0)return;
    const bool devices=view.openMenu==7;
    const int count=int(devices?view.usageSources.size():view.windows.size());
    if(!count)return;
    constexpr float rowHeight=29,inset=5;
    const float spaceBelow=height-menuAnchor.GetBottom()-12,spaceAbove=menuAnchor.Y-12;
    const int rows=std::min(count,std::clamp(int((std::max(spaceAbove,spaceBelow)-2*inset)/rowHeight),1,7));
    const float menuHeight=rows*rowHeight+2*inset;
    const float menuWidth=std::min(270.f,width-24);
    const float top=menuHeight<=spaceBelow?menuAnchor.GetBottom()+4:std::max(8.f,menuAnchor.Y-menuHeight-4);
    const RectF menu(menuAnchor.GetRight()-menuWidth,top,menuWidth,menuHeight);
    drawPanel(g,menu,9,c.mid,c.border);
    view.hits.clear();
    view.menuOffset=std::clamp(view.menuOffset,0,count-rows);
    for(int i=0;i<rows;++i){
        int index=view.menuOffset+i;
        RectF row(menu.X+inset,menu.Y+inset+i*rowHeight,menu.Width-2*inset,rowHeight);
        auto label=devices?view.usageSources[index].second:wide(view.windows[index].label);
        bool selected=devices?view.usageSources[index].first==view.usageSource:index==view.selected;
        if(selected||index==view.hoveredOption)fillRound(g,row,6,selected?c.active:c.hover);
        if(selected)drawUiText(g,L"✓",RectF(row.X+7,row.Y,17,row.Height),12,c.ink);
        drawUiText(g,label,RectF(row.X+28,row.Y,row.Width-44,row.Height),12,c.ink);
        view.hits.push_back({row,8,index});
    }
    if(count>rows){
        const float track=menuHeight-2*inset;
        fillRound(g,RectF(menu.GetRight()-8,menu.Y+inset+track*view.menuOffset/count,3,track*rows/count),1.5f,c.thumb);
    }
    view.hits.push_back({RectF(0,0,width,height),9});
}
void quotaCardAction(QuotaCardView &view,const AnalyticsHit &hit) {
    if(hit.action==10){
        if(hit.value>=0&&size_t(hit.value)<view.windows.size())view.selected=int(hit.value);
        view.openMenu=0;
        view.hoveredOption=-1;
    }else if(hit.action==4||hit.action==7){
        view.openMenu=hit.action;
        view.menuOffset=0;
        view.hoveredDay=-1;
    }else if(hit.action==8||hit.action==9){
        if(hit.action==8&&view.openMenu==7&&size_t(hit.value)<view.usageSources.size()){
            view.usageSource=view.usageSources[size_t(hit.value)].first;
            view.hubRevision=uint64_t(-1);
            view.todayTokens={};
        }else if(hit.action==8&&view.openMenu==4&&size_t(hit.value)<view.windows.size()){
            view.selected=int(hit.value);
        }
        view.openMenu=0;
        view.hoveredOption=-1;
    }
}
void quotaCardScroll(QuotaCardView &view,int direction) {
    if(view.openMenu){view.menuOffset=std::max(0,view.menuOffset+direction);view.hoveredOption=-1;}
    else view.extraScroll=std::max(0,view.extraScroll+direction);
}
static bool quotaMenuKey(QuotaCardView &view,WPARAM key) {
    if(!view.openMenu)return false;
    if(key==VK_ESCAPE){view.openMenu=0;view.hoveredOption=-1;return true;}
    const int count=int(view.openMenu==7?view.usageSources.size():view.windows.size());
    if(!count)return false;
    if(key==VK_RETURN&&view.hoveredOption>=0){
        quotaCardAction(view,{RectF(),8,view.hoveredOption});return true;
    }
    if(key!=VK_UP&&key!=VK_DOWN)return false;
    int rows=int(std::count_if(view.hits.begin(),view.hits.end(),[](const auto &hit){return hit.action==8;}));
    if(!rows)return true;
    const int next=view.hoveredOption<0?view.menuOffset:std::clamp(view.hoveredOption+(key==VK_UP?-1:1),0,count-1);
    view.menuOffset=std::clamp(view.menuOffset,std::max(0,next-rows+1),next);
    view.hoveredOption=next;
    return true;
}
QuotaPopup::QuotaPopup(Application *a,HWND parent,const Settings &appearance):app(a),settings(appearance) {
    simulated=app->testing||app->preview;dpi=GetDpiForWindow(parent);
    WNDCLASSEXW c{};c.cbSize=sizeof(c);c.hInstance=GetModuleHandleW(nullptr);c.lpfnWndProc=procedure;c.lpszClassName=L"CodexQuotaBar.Native.Quota";c.hCursor=LoadCursorW(nullptr,IDC_ARROW);RegisterClassExW(&c);
    // Keep a native frame for system Acrylic; extend its client area over the caption.
    window=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_TOPMOST,L"CodexQuotaBar.Native.Quota",L"Codex 额度",WS_CAPTION|WS_THICKFRAME|WS_CLIPCHILDREN,0,0,1,1,parent,nullptr,c.hInstance,this);
    if(!window)throw std::runtime_error("Cannot open quota details");
}
QuotaPopup::~QuotaPopup(){if(window)DestroyWindow(window);}
void QuotaPopup::reveal(){
    if(!IsWindowVisible(window))view.todayTokens={};
    app->refreshPopupUsage();
    auto parent=GetWindow(window,GW_OWNER);RECT owner{};GetWindowRect(parent,&owner);MONITORINFO info{sizeof(info)};GetMonitorInfoW(MonitorFromWindow(parent,MONITOR_DEFAULTTONEAREST),&info);
    dpi=GetDpiForWindow(parent);float d=dpi/96.f;int width=int(464*d),height=int(quotaCardHeight(app->state,settings,int((info.rcWork.bottom-info.rcWork.top)/d)-40,view.history)*d);
    width=std::min(width,int(info.rcWork.right-info.rcWork.left));int x=std::clamp(int(owner.right)-width-30,int(info.rcWork.left),int(info.rcWork.right)-width),y=std::clamp(int(owner.top)+75,int(info.rcWork.top),std::max(int(info.rcWork.top),int(info.rcWork.bottom)-height));
    frost.reset();SetWindowPos(window,HWND_TOP,x,y,width,height,SWP_SHOWWINDOW);backdrop=configureBackdrop(window,settings.darkAppearance);InvalidateRect(window,nullptr,FALSE);lastInside=GetTickCount64();SetTimer(window,1,16,nullptr);if(!app->testing)SetForegroundWindow(window);
}
static void renderQuotaPopup(QuotaPopup &p,Surface &image,bool animate=true){Graphics g(image.bitmap.get());g.SetSmoothingMode(SmoothingModeAntiAlias);
    if(p.simulated){if(!p.frost)p.frost=previewFrost(image.width,image.height);paintFrost(g,RectF(0,0,float(image.width),float(image.height)),0,glassPalette(p.settings.darkAppearance),p.frost.get(),RectF(0,0,float(image.width),float(image.height)));}
    else paintBackdrop(g,glassPalette(p.settings.darkAppearance),p.backdrop);
    p.view.syncUsage(p.app->hub,p.app->hubConfig);
    float d=p.dpi/96.f;g.ScaleTransform(d,d);paintQuotaCard(g,image.width/d,image.height/d,p.app->state,p.settings,p.app->quotaHistory,p.view,p.simulated||p.app->testing||p.app->preview,&p.app->popupUsage,-1,animate);g.Flush(FlushIntentionSync);
    if(IsWindowVisible(p.window))SetTimer(p.window,1,p.view.todayTokens.running(GetTickCount64())?16:50,nullptr);
}
void QuotaPopup::draw(HDC dc){RECT client{};GetClientRect(window,&client);Surface image(client.right,client.bottom);renderQuotaPopup(*this,image);BitBlt(dc,0,0,image.width,image.height,image.dc,0,0,SRCCOPY);}
void QuotaPopup::capture(const fs::path &file){RECT r{};GetClientRect(window,&r);Surface image(r.right,r.bottom);renderQuotaPopup(*this,image,false);for(int i=0;i<image.width*image.height;++i)image.pixels[i*4+3]=255;image.save(file);}
LRESULT CALLBACK QuotaPopup::procedure(HWND w,UINT msg,WPARAM wp,LPARAM lp){auto self=reinterpret_cast<QuotaPopup *>(GetWindowLongPtrW(w,GWLP_USERDATA));if(msg==WM_NCCREATE){self=static_cast<QuotaPopup *>(reinterpret_cast<CREATESTRUCTW *>(lp)->lpCreateParams);SetWindowLongPtrW(w,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));}if(!self)return DefWindowProcW(w,msg,wp,lp);
    switch(msg){case WM_NCCALCSIZE:return 0;case WM_ERASEBKGND:return 1;case WM_PAINT:{PAINTSTRUCT p{};auto dc=BeginPaint(w,&p);self->draw(dc);EndPaint(w,&p);return 0;}
    case WM_SHOWWINDOW:if(!wp){KillTimer(w,1);self->view.openMenu=0;self->view.hoveredOption=-1;}break;
    case WM_PRINTCLIENT:self->draw(reinterpret_cast<HDC>(wp));return 0;
    case WM_TIMER:if(IsWindowVisible(w)){
        POINT pointer{};GetCursorPos(&pointer);RECT bounds{};GetWindowRect(w,&bounds);auto now=GetTickCount64();
        if(PtInRect(&bounds,pointer))self->lastInside=now;
        else if(now-self->lastInside>=QuotaHoverGraceMs){ShowWindow(w,SW_HIDE);KillTimer(w,1);return 0;}
        if(now-self->lastPaint>=1000){self->lastPaint=now;self->app->refreshPopupUsage();InvalidateRect(w,nullptr,FALSE);}
        if(self->view.todayTokens.started>=0){
            InvalidateRect(w,nullptr,FALSE);
            if(!self->view.todayTokens.running(now))self->view.todayTokens.started=-1;
        }
    }return 0;
    case WM_NCHITTEST:{POINT p{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};ScreenToClient(w,&p);RECT r{};GetClientRect(w,&r);return p.y<int(45*self->dpi/96.f)&&p.x<r.right-int(48*self->dpi/96.f)?HTCAPTION:HTCLIENT;}
    case WM_LBUTTONUP:{float d=self->dpi/96.f;for(const auto &h:self->view.hits)if(h.rect.Contains(GET_X_LPARAM(lp)/d,GET_Y_LPARAM(lp)/d)){if(h.action==5)ShowWindow(w,SW_HIDE);else if(h.action==3){ShowWindow(w,SW_HIDE);self->app->showSettings();self->app->settingsWindow->codexTab=0;self->app->settingsWindow->selectPage(4);}else {quotaCardAction(self->view,h);}InvalidateRect(w,nullptr,FALSE);break;}return 0;}
    case WM_MOUSEMOVE:{TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,w,0};TrackMouseEvent(&track);float d=self->dpi/96.f;if(quotaCardHover(self->view,GET_X_LPARAM(lp)/d,GET_Y_LPARAM(lp)/d))InvalidateRect(w,nullptr,FALSE);return 0;}
    case WM_MOUSELEAVE:if(quotaCardHover(self->view,-1,-1))InvalidateRect(w,nullptr,FALSE);return 0;
    case WM_MOUSEWHEEL:quotaCardScroll(self->view,GET_WHEEL_DELTA_WPARAM(wp)<0?1:-1);InvalidateRect(w,nullptr,FALSE);return 0;
    case WM_KEYDOWN:if(quotaMenuKey(self->view,wp)){InvalidateRect(w,nullptr,FALSE);return 0;}if(wp==VK_ESCAPE){ShowWindow(w,SW_HIDE);return 0;}if(wp==VK_LEFT||wp==VK_RIGHT){self->view.history=wp==VK_RIGHT;self->reveal();InvalidateRect(w,nullptr,FALSE);return 0;}break;
    case WM_CLOSE:ShowWindow(w,SW_HIDE);return 0;
    case WM_DWMCOMPOSITIONCHANGED:case WM_THEMECHANGED:case WM_SETTINGCHANGE:self->backdrop=configureBackdrop(w,self->settings.darkAppearance);InvalidateRect(w,nullptr,FALSE);return 0;
    case WM_NCDESTROY:self->window=nullptr;SetWindowLongPtrW(w,GWLP_USERDATA,0);break;}
    return DefWindowProcW(w,msg,wp,lp);
}

void Application::refreshPopupUsage() {
    pollPopupUsage();
    if(testing||preview){if(!popupUsage.available)popupUsage=demoUsageReport(utcNow());return;}
    if(popupUsageTask.valid()||GetTickCount64()<popupUsageNextScan)return;
    popupUsageCancel=false;UsageScanOptions options;options.home=codexHome();
    options.cache=dataDirectory()/L"codex-popup-usage-cache.json";
    popupUsageNextScan=GetTickCount64()+120000;
    try{popupUsageTask=std::async(std::launch::async,[this,options]{return scanCodexUsage(options,popupUsageCancel);});}
    catch(...){popupUsage.error=L"无法启动本地用量读取";}
}
void Application::pollPopupUsage() {
    if(!popupUsageTask.valid()||popupUsageTask.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
    try{popupUsage=popupUsageTask.get();popupUsageNextScan=GetTickCount64()+(popupUsage.pending?1500:120000);}
    catch(...){popupUsage.error=L"无法读取本地用量";}
    for(auto &overlay:overlays)if(overlay->kind==WidgetKind::Codex&&IsWindowVisible(overlay->details))overlay->showDetails();
}

void Application::flushQuotaHistory(bool final){
    if(testing||preview)return;
    if(quotaHistoryWrite.valid()){
        if(!final&&quotaHistoryWrite.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
        try{quotaHistoryWrite.get();quotaHistorySaveError=false;}catch(...){quotaHistory.dirty=true;quotaHistorySaveError=true;}
    }
    if(!quotaHistory.dirty||(!final&&GetTickCount64()<quotaHistorySaveAt))return;
    auto data=quotaHistory.toJson();auto file=dataDirectory()/L"codex-quota-history.json";quotaHistory.dirty=false;quotaHistorySaveAt=GetTickCount64()+30000;
    if(final){try{saveAnalyticsJson(file,data);}catch(...){quotaHistorySaveError=true;}}
    else quotaHistoryWrite=std::async(std::launch::async,[file,data=std::move(data)]{saveAnalyticsJson(file,data);});
}

int analyticsUiTests(const fs::path &dir){
    fs::create_directories(dir);std::ofstream log(dir/L"checks.txt");int count=0;
    auto check=[&](bool ok,const char *name){if(!ok){log<<"FAIL "<<name<<std::endl;throw std::runtime_error(name);}++count;log<<"PASS "<<name<<std::endl;};
    {
        TokenRoll roll;auto day=localDay(utcNow());
        roll.update(std::nullopt,day,true,1000);
        check(!roll.running(1000)&&roll.text.empty(),"unavailable Token totals do not animate a fabricated zero");
        roll.update(48580000,day,true,1100);
        check(roll.text==L"48,580,000"&&roll.running(1100)&&roll.position(0,1100)==0,"today Token reveal starts rolling digits toward the actual exact total");
        auto started=roll.started;roll.update(48580000,day,true,1250);
        check(roll.started==started,"refreshes with unchanged displayed digits do not restart the roll");
        double position=roll.position(0,1400);roll.update(49580000,day,true,1400);
        check(std::abs(roll.position(0,1400)-position)<1e-9,"a new total retargets from the fractional visible digit position");
        check(!roll.running(3000)&&int(std::round(roll.position(0,3000)))%10==4,"rolling settles exactly on the target without a continuing timer");
        roll.update(47580000,day,true,3100);
        check(roll.columns[1].to<roll.columns[1].from,"corrected lower totals roll in the reverse direction");
        roll.update(47580000,day,false,3200);
        check(!roll.running(3200)&&roll.position(1,3200)==7,"disabling animation immediately shows the actual total");
        for(auto tokens:{int64_t(0),int64_t(999),int64_t(1000),int64_t(999999),int64_t(1000000),INT64_MAX}){
            roll.update(tokens,day,true,4000);bool exact=roll.text==exactTokens(tokens);
            for(size_t i=0;i<roll.text.size();++i)if(roll.text[i]>=L'0'&&roll.text[i]<=L'9')exact=exact&&((int(std::round(roll.position(i,6000)))%10+10)%10)==roll.text[i]-L'0';
            check(exact,"digit and thousands separator transitions preserve the exact total, including large counts");
        }
        roll.update(123,shiftLocalDay(day,1),true,7000);
        check(roll.position(0,7000)==0&&roll.text==L"123","a new local calendar day resets the reveal state");
        roll.update(std::nullopt,day,true,7100);check(roll.text.empty()&&!roll.running(7100),"missing data clears an in-progress roll");
        // Native rendered frames, deliberately synthetic; the separators and label
        // remain fixed while individual digits move inside the number bounds.
        for(bool dark:{false,true})for(int dpi:{96,144,192}){
            float scale=dpi/96.f;std::vector<BYTE> first,last;
            TokenRoll preview;preview.update(48580000,day,true,0);
            for(int elapsed:{0,200,400,600,900}){
                Surface image(int(220*scale),int(80*scale));Graphics g(image.bitmap.get());const auto &c=glassPalette(dark);g.Clear(c.mid);g.ScaleTransform(scale,scale);
                drawUiText(g,L"今日 Token · 模拟数据",RectF(12,3,200,22),12,c.secondary);
                drawRollingTokens(g,RectF(12,28,190,36),preview,elapsed,c.ink);g.Flush(FlushIntentionSync);
                if(elapsed==0)first.assign(image.pixels,image.pixels+image.width*image.height*4);
                if(elapsed==900)last.assign(image.pixels,image.pixels+image.width*image.height*4);
                image.save(dir/(L"token-roll-"+std::wstring(dark?L"dark-":L"light-")+std::to_wstring(dpi)+L"dpi-"+std::to_wstring(elapsed)+L"ms-simulated.png"));
            }
            check(first!=last,"native Token digits animate in both themes and at 100/150/200 percent DPI");
        }
    }
    Application app(false,true);app.settings=Settings{};app.state.active=true;app.state.updated=utcNow();app.state.error.clear();app.state.q.plan="plus";app.state.q.accountKey=privateKey("demo-account");app.state.q.hour=WindowQuota{68,utcNow()+1800,300};app.state.q.week=WindowQuota{42,utcNow()+86400*2,10080};
    app.state.q.extraWindows={{"spark:primary:300","Codex Spark · 5 小时","spark",{91,utcNow()+1800,300}},{"codex:monthly:43200","月度额度","codex",{64,utcNow()+86400*16,43200}}};
    for(const auto &w:allQuotaWindows(app.state.q)){int64_t start=w.window.resets-int64_t(w.window.minutes)*60;for(int i=0;i<9;++i){auto at=start+(app.state.updated-start)*i/8;app.quotaHistory.samples.push_back({app.state.q.accountKey,app.state.q.plan,w.id,w.label,at,w.window.resets,w.window.minutes,100-(100-w.window.remaining)*i/8});}}
    if(motionEnabled()){
        auto demo=app.state;demo.q.extraWindows.clear();demo.q.hour->remaining=73;demo.q.week->remaining=4;
        auto usage=demoUsageReport(utcNow());auto today=localDay(utcNow());
        usage.entries.erase(std::remove_if(usage.entries.begin(),usage.entries.end(),[&](const auto &entry){return localDay(entry.at)==today;}),usage.entries.end());
        UsageEntry entry;entry.at=utcNow();entry.tokens={48468000,47550000,0,112000,0};entry.requests=282;usage.entries.push_back(entry);
        QuotaCardView view;
        for(int elapsed=0;elapsed<=900;elapsed+=30){
            Surface image(580,882);Graphics g(image.bitmap.get());g.Clear(glassPalette(false).mid);g.ScaleTransform(1.25f,1.25f);g.SetSmoothingMode(SmoothingModeAntiAlias);
            paintQuotaCard(g,464,706,demo,app.settings,app.quotaHistory,view,true,&usage,elapsed);g.Flush(FlushIntentionSync);
            image.save(dir/(L"token-roll-card-"+std::to_wstring(elapsed)+L"ms-simulated.png"));
        }
    }
    app.showSettings();auto &ui=*app.settingsWindow;ui.usageReport=demoUsageReport(utcNow());ui.selectPage(4);ui.usageView.dirty=true;
    check(IsWindowVisible(GetDlgItem(ui.content,UsageExport))&&IsWindowVisible(GetDlgItem(ui.content,UsageImport)),"usage page exposes CSV export and restore buttons");
    check(ui.page==4&&IsWindowVisible(GetDlgItem(ui.content,UsageSeven)),"native analytics page exposes range controls");
    ui.capture(dir/L"usage-light-simulated.png");check(!ui.usageView.groups.empty()&&ui.usageView.total.tokens.total()>0,"native analytics renders nonempty model summaries");
    auto seven=ui.usageView.total.tokens.total();ui.usageCommand(UsageThirty);ui.capture(dir/L"usage-month-simulated.png");check(ui.usageView.total.tokens.total()>seven,"native analytics range switches recalculate totals");
    ui.usageCommand(UsageSessions);ui.usageCommand(UsageNext);ui.capture(dir/L"usage-session-page2-simulated.png");
    check(ui.usageView.groups.size()>5&&std::any_of(ui.usageView.hits.begin(),ui.usageView.hits.end(),[](const auto &h){return h.action==22&&h.value>=5;}),"session pagination exposes records beyond the first five");
    ui.usageCommand(UsagePrevious);check(ui.usageView.groupPage==0,"session pagination returns to the first page");
    auto dayHit=std::find_if(ui.usageView.hits.begin(),ui.usageView.hits.end(),[](const auto &h){return h.action==21;});
    check(dayHit!=ui.usageView.hits.end(),"heatmap exposes covered date hit targets");auto date=*dayHit;ui.usageClick(date.rect.X+1,date.rect.Y+1);ui.usageView.prepare(ui.usageReport);
    check(ui.usageView.selectedDay==date.value&&ui.usageView.total.tokens.total()==ui.usageReport.total(date.value,shiftLocalDay(date.value,1)).tokens.total(),"heatmap date selection filters summary to that local calendar day");ui.usageCommand(UsageClear);
    ui.usageCommand(UsageProjects);ui.scrollTo(570);ui.capture(dir/L"usage-projects-simulated.png");
    // Hit-test the rendered project rows without touching real usage or settings.
    auto row=std::find_if(ui.usageView.hits.begin(),ui.usageView.hits.end(),[](const auto &h){return h.action==22;});
    check(row!=ui.usageView.hits.end(),"native analytics exposes project row hit targets");
    auto hit=*row;ui.usageClick(hit.rect.X+2,hit.rect.Y+2);check(ui.usageView.group==2&&!ui.usageView.project.empty(),"native analytics drills from a project into its sessions");
    ui.capture(dir/L"usage-sessions-simulated.png");ui.usageCommand(UsageClear);ui.usageCommand(UsageAccounts);ui.capture(dir/L"usage-accounts-simulated.png");
    check(std::any_of(ui.usageView.groups.begin(),ui.usageView.groups.end(),[](const auto &r){return r.key.empty();}),"native analytics preserves unknown account attribution");
    ui.usageCommand(UsageTokens);ui.usageCommand(UsageHour);ui.capture(dir/L"usage-hourly-simulated.png");check(ui.usageView.tokens&&ui.usageView.bins.size()==24,"native analytics supports Token and hourly plots");
    ui.usageCommand(UsageQuota);check(ui.quotaPopup&&IsWindowVisible(ui.quotaPopup->window),"native quota popup opens from analytics");
    {
        auto &popup=*ui.quotaPopup;RECT r{};GetClientRect(popup.window,&r);Surface image(r.right,r.bottom);
        SendMessageW(popup.window,WM_PRINTCLIENT,reinterpret_cast<WPARAM>(image.dc),PRF_CLIENT);
        check(!motionEnabled()||popup.view.todayTokens.running(GetTickCount64()),"analytics quota popup starts the today Token animation when revealed");
        if(motionEnabled()){
            popup.view.todayTokens.started=GetTickCount64()-350;
            SendMessageW(popup.window,WM_TIMER,1,0);
            check(popup.view.todayTokens.running(GetTickCount64()),"native popup timer keeps repainting while Token digits roll");
            popup.view.todayTokens.started=GetTickCount64()-2000;SendMessageW(popup.window,WM_TIMER,1,0);
            check(!popup.view.todayTokens.running(GetTickCount64()),"native popup stops animation repaint requests after the final frame");
        }
        ShowWindow(popup.window,SW_HIDE);popup.reveal();
        SendMessageW(popup.window,WM_PRINTCLIENT,reinterpret_cast<WPARAM>(image.dc),PRF_CLIENT);
        check(!motionEnabled()||popup.view.todayTokens.running(GetTickCount64()),"reopening the analytics quota popup replays the Token reveal");
    }
    ui.quotaPopup->capture(dir/L"quota-current-simulated.png");
    auto extras=app.state.q.extraWindows;app.state.q.extraWindows.clear();ui.quotaPopup->reveal();
    ui.quotaPopup->capture(dir/L"quota-standard-simulated.png");
    RECT normal{};GetWindowRect(ui.quotaPopup->window,&normal);
    SetWindowPos(ui.quotaPopup->window,nullptr,0,0,int(464*ui.quotaPopup->dpi/96.f),int(440*ui.quotaPopup->dpi/96.f),SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
    ui.quotaPopup->capture(dir/L"quota-compact-simulated.png");
    ui.quotaPopup->reveal();app.state.q.extraWindows=extras;
    check(std::none_of(ui.quotaPopup->view.hits.begin(),ui.quotaPopup->view.hits.end(),[](const auto &hit){return hit.action==2;})&&std::any_of(ui.quotaPopup->view.hits.begin(),ui.quotaPopup->view.hits.end(),[](const auto &hit){return hit.action==4;}),"current quota card includes history picker without a separate history tab");
    auto dayTarget=std::find_if(ui.quotaPopup->view.hits.begin(),ui.quotaPopup->view.hits.end(),[](const auto &hit){return hit.action==6;});
    check(dayTarget!=ui.quotaPopup->view.hits.end(),"daily popup curve exposes date hover regions");
    auto target=*dayTarget;float popupDpi=ui.quotaPopup->dpi/96.f;
    SendMessageW(ui.quotaPopup->window,WM_MOUSEMOVE,0,MAKELPARAM(int((target.rect.X+2)*popupDpi),int((target.rect.Y+5)*popupDpi)));
    check(ui.quotaPopup->view.hoveredDay==target.value&&target.key.find("Token")!=std::string::npos,"native popup mouse move selects a date with exact Token tooltip text");
    ui.quotaPopup->capture(dir/L"quota-hover-simulated.png");
    SendMessageW(ui.quotaPopup->window,WM_MOUSELEAVE,0,0);check(ui.quotaPopup->view.hoveredDay==-1,"leaving daily popup curve clears the tooltip");
    auto savedReport=ui.usageReport;auto savedView=ui.usageView;int populatedHeight=ui.pageHeight;
    ui.usageReport={};ui.usageView.dirty=true;ui.layout();
    check(ui.pageHeight<populatedHeight&&!IsWindowVisible(GetDlgItem(ui.content,UsageNext)),"empty usage page shrinks to content and hides redundant pagination");
    ui.scrollTo(INT_MAX);ui.capture(dir/L"usage-empty-bottom-simulated.png");ui.usageReport=savedReport;ui.usageView=savedView;ui.usageView.dirty=true;ui.layout();ui.scrollTo(0);
    auto plotHit=std::find_if(ui.usageView.hits.begin(),ui.usageView.hits.end(),[](const auto &hit){return hit.action==20;});
    ui.capture(dir/L"usage-before-hover-simulated.png");
    plotHit=std::find_if(ui.usageView.hits.begin(),ui.usageView.hits.end(),[](const auto &hit){return hit.action==20;});
    check(plotHit!=ui.usageView.hits.end(),"settings chart retains hover regions after dynamic layout");
    if(plotHit!=ui.usageView.hits.end()){auto rect=plotHit->rect;ui.usageHover(rect.X+2,rect.Y+5);check(ui.usageView.hovered>=0,"settings usage curve responds to date hover");ui.capture(dir/L"usage-hover-simulated.png");ui.usageHover(-1,-1);}
    ui.usageCommand(UsageDay);ui.usageCommand(UsageSeven);ui.usageCommand(UsageModels);ui.capture(dir/L"usage-daily-before-hover-simulated.png");
    auto dailyHit=std::find_if(ui.usageView.hits.begin(),ui.usageView.hits.end(),[](const auto &hit){return hit.action==20;});
    check(dailyHit!=ui.usageView.hits.end()&&!ui.usageView.hourly,"settings daily chart exposes per-day hover regions");
    auto dailyRect=dailyHit->rect;ui.usageHover(dailyRect.X+2,dailyRect.Y+5);ui.capture(dir/L"usage-daily-hover-simulated.png");ui.usageHover(-1,-1);
    ui.scrollTo(INT_MAX);ui.capture(dir/L"usage-populated-bottom-simulated.png");ui.scrollTo(0);
    auto usagePixels=[&]{Surface image(464,560);Graphics g(image.bitmap.get());g.Clear(Color::White);QuotaCardView v;paintQuotaCard(g,464,560,app.state,app.settings,app.quotaHistory,v,true,&app.popupUsage);g.Flush(FlushIntentionSync);return std::vector<BYTE>(image.pixels,image.pixels+464*560*4);};
    auto populated=usagePixels();auto savedUsage=app.popupUsage;app.popupUsage={};
    check(populated!=usagePixels(),"quota card renders local Token data and daily trend instead of the unavailable state");
    ui.quotaPopup->capture(dir/L"quota-empty-simulated.png");app.popupUsage=savedUsage;
    ui.quotaPopup->settings.darkAppearance=true;ui.quotaPopup->capture(dir/L"quota-current-dark-simulated.png");ui.quotaPopup->settings.darkAppearance=false;
    ShowWindow(ui.window,SW_HIDE);
    {
        auto monitor=monitors().front();Overlay overlay(&app,monitor,app.settings,app.state);KillTimer(overlay.window,1);
        overlay.showDetails();
        check(!motionEnabled()||overlay.codexCard.todayTokens.running(GetTickCount64()),"taskbar hover card starts the today Token animation");
        auto start=overlay.codexCard.todayTokens.started;overlay.showDetails();
        check(overlay.codexCard.todayTokens.started==start,"redrawing an open hover card does not restart its Token animation");
        if(motionEnabled()){
            std::vector<BYTE> first(overlay.detailImage->pixels,overlay.detailImage->pixels+overlay.detailImage->width*overlay.detailImage->height*4);
            overlay.codexCard.todayTokens.started=GetTickCount64()-350;SendMessageW(overlay.details,WM_TIMER,1,0);
            std::vector<BYTE> middle(overlay.detailImage->pixels,overlay.detailImage->pixels+overlay.detailImage->width*overlay.detailImage->height*4);
            check(first!=middle,"native hover animation timer presents a different rendered digit frame");
            overlay.codexCard.todayTokens.started=GetTickCount64()-2000;SendMessageW(overlay.details,WM_TIMER,1,0);
            check(!overlay.codexCard.todayTokens.running(GetTickCount64()),"native hover animation timer settles on the final total");
        }
        overlay.hover=true;POINT outside{monitor.work.left-100,monitor.work.top-100};
        overlay.lastInside=GetTickCount64()-800;overlay.tick(&outside);
        check(IsWindowVisible(overlay.details),"quota hover remains visible before the one-second deadline");
        RECT card{};GetWindowRect(overlay.details,&card);POINT inside{card.left+10,card.top+10};overlay.tick(&inside);
        check(GetTickCount64()-overlay.lastInside<100,"returning to quota details resets the leave timer");
        overlay.lastInside=GetTickCount64()-1050;overlay.tick(&outside);
        check(!IsWindowVisible(overlay.details),"quota hover closes after the leave grace period");
        check(!overlay.codexCard.todayTokens.value,"hiding the hover card clears its animation state");
        overlay.settings.preferences[overlay.settings.styleIndex()].animate=false;overlay.showDetails();
        check(overlay.codexCard.todayTokens.value&&!overlay.codexCard.todayTokens.running(GetTickCount64()),"existing style animation switch disables today Token rolling in the hover card");
    }
    ShowWindow(ui.window,SW_SHOW);
    ui.quotaPopup->view.history=true;ui.quotaPopup->reveal();ui.quotaPopup->capture(dir/L"quota-history-simulated.png");check(!app.quotaHistory.series(app.state.q,"hour").empty(),"native quota history uses recorded owned samples");
    ui.draft.darkAppearance=true;ui.applyAppearance();ui.usageCommand(UsageSeven);ui.usageCommand(UsageProjects);ui.usageCommand(UsageCost);ui.usageCommand(UsageDay);ui.scrollTo(0);ui.capture(dir/L"usage-dark-simulated.png");
    // 验证 Codex 页内顶部 [ 用量统计 | 组件与外观 ] 标签切换及控件显隐
    check(ui.codexTab==0&&IsWindowVisible(GetDlgItem(ui.content,UsageSeven))&&!IsWindowVisible(ui.styles),"Codex tab 0 shows usage controls and hides appearance controls");
    check(ui.codexTabHits.size()==2,"Codex header exposes two sub-tab hit targets");
    if(ui.codexTabHits.size()==2){
        auto tab1=ui.codexTabHits[1];
        ui.codexHeaderClick(tab1.rect.X+4.f,tab1.rect.Y+4.f);
        check(ui.codexTab==1&&IsWindowVisible(ui.styles)&&!IsWindowVisible(GetDlgItem(ui.content,UsageSeven)),"Codex tab 1 switches to component and appearance controls");
        ui.capture(dir/L"codex-appearance-dark-simulated.png");
        ui.draft.darkAppearance=false;ui.applyAppearance();
        ui.capture(dir/L"codex-appearance-light-simulated.png");
        auto tab0=ui.codexTabHits[0];
        ui.codexHeaderClick(tab0.rect.X+4.f,tab0.rect.Y+4.f);
        check(ui.codexTab==0&&IsWindowVisible(GetDlgItem(ui.content,UsageSeven))&&!IsWindowVisible(ui.styles),"Codex tab 0 restores usage view");
    }
    check(ui.backdrop==BackdropMode::Acrylic||ui.backdrop==BackdropMode::Blur||ui.backdrop==BackdropMode::Solid,"native analytics uses the existing system backdrop with fallback");
    log<<count<<" analytics UI checks passed.\n";return count;
}
} // namespace quota
