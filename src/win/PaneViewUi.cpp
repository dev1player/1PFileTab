// PaneView: 배치, 그리기, 마우스 처리, 주소 입력
#include <algorithm>
#include <cstdlib>

#include "PaneView.h"
#include <commdlg.h>
#include "SettingsService.h"

namespace ft {

namespace {
constexpr UINT_PTR kRefreshTimer = 1;
enum : UINT {
    kCmdCloseTab = 40,
    kCmdBmOpenNewTab = 49, kCmdBmEdit = 50, kCmdBmDelete = 51,
    kCmdColorNone = 60, kCmdColorRed = 61, kCmdColorOrange = 62,
    kCmdColorYellow = 63, kCmdColorGreen = 64, kCmdColorBlue = 65,
    kCmdColorPurple = 66, kCmdColorCustom = 70
};

HBITMAP CreateColorMenuBitmap(COLORREF color, int w, int h) {
    HDC screenDc = GetDC(nullptr);
    HDC memDc = CreateCompatibleDC(screenDc);
    HBITMAP bmp = CreateCompatibleBitmap(screenDc, w, h);
    HGDIOBJ oldBmp = SelectObject(memDc, bmp);
    RECT rc{0, 0, w, h};
    if (color == CLR_INVALID) {
        ui::FillRectColor(memDc, rc, RGB(255, 255, 255));
        ui::FrameRectColor(memDc, rc, RGB(180, 180, 180));
        HPEN redPen = CreatePen(PS_SOLID, 1, RGB(239, 68, 68));
        HGDIOBJ oldPen = SelectObject(memDc, redPen);
        MoveToEx(memDc, 1, h - 2, nullptr);
        LineTo(memDc, w - 2, 1);
        SelectObject(memDc, oldPen);
        DeleteObject(redPen);
    } else {
        ui::FillRectColor(memDc, rc, color);
        ui::FrameRectColor(memDc, rc, RGB(100, 100, 100));
    }
    SelectObject(memDc, oldBmp);
    DeleteDC(memDc);
    ReleaseDC(nullptr, screenDc);
    return bmp;
}

void DrawFolderGlyph(HDC dc, const RECT& rc) {
    const int left = rc.left + std::max(1, ui::RcW(rc) / 8);
    const int top = rc.top + std::max(1, ui::RcH(rc) / 5);
    const int right = rc.right - std::max(1, ui::RcW(rc) / 8);
    const int bottom = rc.bottom - std::max(1, ui::RcH(rc) / 5);
    const int tab = std::max(2, ui::RcW(rc) / 3);
    const int tabHeight = std::max(1, ui::RcH(rc) / 5);
    const POINT points[] = {{left, top + tabHeight}, {left, top}, {left + tab, top}, {left + tab + tabHeight, top + tabHeight},
                            {right, top + tabHeight}, {right, bottom}, {left, bottom}};
    HPEN pen = CreatePen(PS_SOLID, 1, RGB(156, 116, 43));
    HBRUSH brush = CreateSolidBrush(RGB(241, 190, 82));
    HGDIOBJ oldPen = SelectObject(dc, pen);
    HGDIOBJ oldBrush = SelectObject(dc, brush);
    Polygon(dc, points, static_cast<int>(std::size(points)));
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(brush);
    DeleteObject(pen);
}
}  // namespace

// ======================= 배치 =======================

void PaneView::Layout() {
    RECT cr{};
    GetClientRect(hwnd_, &cr);
    const int W = cr.right, H = cr.bottom;
    const RECT in{0, 0, W, H};   // 활성 패널 테두리를 없앴으므로 안쪽 여백이 없다(탭이 제목 표시줄 바로 아래에 붙는다)
    tabStrip_ = {in.left, in.top, in.right, in.top + ui::FitHeight(FontElement::Tab, 26)};
    // 탭 추가(+)·탭 목록(▼) 버튼과 탭 영역은 탭 개수에 따라 달라지므로 EnsureTabLayout 에서 정한다.
    const int y1 = tabStrip_.bottom + ui::S(6);   // 주소표시줄 y좌표
    const int addrH = ui::FitHeight(FontElement::Address, 26);
    // 위로가기와 주소 표시줄 영역 내부 좌우에 2픽셀 여백 추가
    upBtn_ = {in.left + ui::S(6), y1 + ui::S(1), in.left + ui::S(30), y1 + addrH - ui::S(2)};
    starBtn_ = {upBtn_.right, upBtn_.top, upBtn_.right + ui::S(22), upBtn_.bottom};
    addrRect_ = {starBtn_.right, upBtn_.top, in.right - ui::S(6), upBtn_.bottom};

    const bool mini = SettingsService::Get().miniMode;
    if (mini) {
        if (editing_) ExitAddress();
        upBtn_ = starBtn_ = addrRect_ = RECT{};
    }
    const bool bmShown = !mini && SettingsService::Get().state.showBookmarkBar;
    const int bmH = bmShown ? ui::FitHeight(FontElement::Bookmark, 24) : 0;   // 숨기면 높이 0
    const int y2 = mini ? tabStrip_.bottom : y1 + addrH + (bmShown ? 0 : ui::S(4));
    bmRow_ = {in.left, y2, in.right, y2 + bmH};
    groupBtn_ = bmShown ? RECT{bmRow_.left + ui::S(2), y2 + ui::S(1), bmRow_.left + ui::S(26), y2 + bmH - ui::S(1)} : RECT{0, 0, 0, 0};
    bmArea_ = bmShown ? RECT{groupBtn_.right + ui::S(4), y2, bmRow_.right - ui::S(2), y2 + bmH} : RECT{0, 0, 0, 0};

    // 상태 줄은 맨 아래, 찾기 상자는 그 바로 위
    const int findH = findShown_ ? ui::S(32) : 0;
    const int statusH = mini ? 0 : ui::FitHeight(FontElement::Status, 18);
    statusRect_ = {in.left, std::max(in.top, in.bottom - statusH), in.right, in.bottom};
    // 하단 표시줄 오른쪽의 열 너비 적용 버튼
    fitBtn_ = {statusRect_.right - ui::S(24), statusRect_.top + ui::S(1), statusRect_.right - ui::S(4), statusRect_.bottom - ui::S(1)};
    applyColumnsBtn_ = {fitBtn_.left - ui::S(24), statusRect_.top + ui::S(1), fitBtn_.left - ui::S(4), statusRect_.bottom - ui::S(1)};
    const int findBottom = static_cast<int>(statusRect_.top) - (findShown_ ? ui::S(1) : 0);
    findRect_ = findShown_ ? RECT{in.left, std::max(in.top, static_cast<LONG>(findBottom - findH)), in.right, findBottom} : RECT{0, 0, 0, 0};
    const int contentBottom = findShown_ ? static_cast<int>(findRect_.top) : static_cast<int>(statusRect_.top);
    // 북마크 하단 구분선(1px) 및 하단 표시줄 상단 구분선(1px) 공간 확보
    const int fileTopGap = bmShown ? ui::S(1) : ui::S(1);
    fileRect_ = {in.left, bmRow_.bottom + fileTopGap, in.right, std::max(static_cast<LONG>(bmRow_.bottom + fileTopGap), static_cast<LONG>(contentBottom - (mini ? 0 : ui::S(1))))};

    if (searchBar_ && findShown_) {
        const int w = std::max(ui::S(120), std::min(ui::S(360), ui::RcW(findRect_) - ui::S(8)));
        MoveWindow(searchBar_->hwnd(), findRect_.left + ui::S(4), findRect_.top + ui::S(3), w, std::max(0, findH - ui::S(6)), TRUE);
    }
    if (files_) MoveWindow(files_->hwnd(), fileRect_.left, fileRect_.top, std::max(0, ui::RcW(fileRect_)), std::max(0, ui::RcH(fileRect_)), TRUE);
    if (editing_) {
        RECT r = addrRect_;
        InflateRect(&r, -ui::S(2), -ui::S(1));
        MoveWindow(edit_, r.left + ui::S(4), r.top + ui::S(3), std::max(0, ui::RcW(r) - ui::S(8)), std::max(0, ui::RcH(r) - ui::S(6)), TRUE);
    }
    if (tip_) {
        TOOLINFOW ti{};
        ti.cbSize = sizeof ti;
        ti.hwnd = hwnd_;
        ti.uId = 1;
        ti.rect = cr;
        SendMessageW(tip_, TTM_NEWTOOLRECTW, 0, reinterpret_cast<LPARAM>(&ti));
    }
    tabsDirty_ = bmDirty_ = crumbsDirty_ = true;
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void PaneView::SetMiniCloseVisible(bool visible) {
    if (miniCloseVisible_ == visible) return;
    miniCloseVisible_ = visible;
    tabsDirty_ = true;
    InvalidateRect(hwnd_, &tabStrip_, FALSE);
}

void PaneView::EnsureTabLayout() {
    if (!tabsDirty_) return;
    tabsDirty_ = false;

    const int btn = ui::S(13), gap = ui::S(2);   // + 버튼: 폭 30% 이상 축소(20→13)
    const int btnTop = tabStrip_.top + ui::S(2), btnBottom = tabStrip_.bottom;

    exitMiniBtn_ = {};
    int tabStart = tabStrip_.left;
    if (SettingsService::Get().miniMode && cb.exitMini) {
        const int side = btnBottom - btnTop;
        exitMiniBtn_ = {tabStart, btnTop, tabStart + side, btnBottom};
        tabStart += side + gap;
    }

    miniCloseBtn_ = {};
    int tabEnd = tabStrip_.right;
    if (miniCloseVisible_) {
        const int side = btnBottom - btnTop;
        miniCloseBtn_ = {tabEnd - side, btnTop, tabEnd, btnBottom};
        tabEnd -= side + gap;
    }

    // 탭 너비를 먼저 구한다(스크롤 위치와 무관한 총 너비)
    HDC dc = GetDC(hwnd_);
    std::vector<int> widths;
    int total = 0;
    for (const auto& t : tabs_) {
        int textW = ui::TextWidth(dc, t->Title(), ui::ElementFont(FontElement::Tab, true));
        int w = std::min(ui::S(100), textW + ui::S(18));
        w = std::max(ui::S(36), w);
        widths.push_back(w);
        total += w + ui::S(1);
    }
    ReleaseDC(hwnd_, dc);
    tabsTotal_ = total;

    // 모든 탭과 + 버튼이 한 줄에 들어가면 + 버튼은 가장 오른쪽 탭 바로 오른쪽에 둔다.
    // 넘치면 + 버튼과 탭 목록(▼) 버튼을 줄 오른쪽 끝에 고정하고 탭은 스크롤한다.
    const bool fits = total + btn + gap <= tabEnd - tabStart;
    if (fits) {
        tabScroll_ = 0;
        tabListBtn_ = {0, 0, 0, 0};
        tabArea_ = {tabStart, tabStrip_.top, tabStart + total, tabStrip_.bottom};
        plusBtn_ = {tabArea_.right, btnTop, tabArea_.right + btn, btnBottom};   // 마지막 탭과 같은 높이
    } else {
        plusBtn_ = {tabEnd - btn - gap, btnTop, tabEnd - gap, btnBottom};
        tabListBtn_ = {plusBtn_.left - btn - gap, btnTop, plusBtn_.left - gap, btnBottom};
        tabArea_ = {tabStart, tabStrip_.top, tabListBtn_.left - gap, tabStrip_.bottom};
        const int maxScroll = std::max(0, total - ui::RcW(tabArea_));
        tabScroll_ = std::clamp(tabScroll_, 0, maxScroll);
    }

    tabRects_.clear();
    int x = tabArea_.left - tabScroll_;
    for (int w : widths) {
        tabRects_.push_back({x, tabStrip_.top + ui::S(2), x + w, tabStrip_.bottom});
        x += w + ui::S(1);
    }
}

void PaneView::EnsureTabVisible(int index) {
    EnsureTabLayout();
    if (index < 0 || index >= static_cast<int>(tabRects_.size())) return;
    const RECT& rc = tabRects_[static_cast<size_t>(index)];
    if (rc.left < tabArea_.left) tabScroll_ -= tabArea_.left - rc.left;
    else if (rc.right > tabArea_.right) tabScroll_ += rc.right - tabArea_.right;
    else return;
    tabScroll_ = std::max(0, tabScroll_);
    tabsDirty_ = true;
    EnsureTabLayout();
}

void PaneView::EnsureBookmarkLayout() {
    if (!bmDirty_) return;
    bmDirty_ = false;
    HDC dc = GetDC(hwnd_);
    bmRects_.clear();
    const auto& marks = SettingsService::Get().state.bookmarks;
    int x = bmArea_.left - bmScroll_;
    for (size_t i = 0; i < marks.size(); ++i) {
        const auto& b = marks[i];
        int textW = ui::TextWidth(dc, b.name, ui::ElementFont(FontElement::Bookmark));
        int w = std::min(ui::S(180), textW + ui::S(8));
        bmRects_.push_back({x, bmArea_.top + ui::S(1), x + w, bmArea_.bottom - ui::S(1)});
        x += w;
        if (i + 1 < marks.size()) x += ui::S(10);   // 북마크 사이 10픽셀 간격
    }
    ReleaseDC(hwnd_, dc);
    bmTotal_ = x - (bmArea_.left - bmScroll_);
    int maxScroll = std::max(0, bmTotal_ - ui::RcW(bmArea_));
    if (bmScroll_ > maxScroll || bmScroll_ < 0) {
        bmScroll_ = std::clamp(bmScroll_, 0, maxScroll);
        bmDirty_ = true;
        EnsureBookmarkLayout();
    }
}

void PaneView::BuildBreadcrumbs() {
    if (!crumbsDirty_) return;
    crumbsDirty_ = false;
    crumbs_.clear();
    auto tab = SelectedTab();
    if (!tab) return;
    auto parts = path::Breadcrumbs(tab->Path());
    if (parts.empty()) return;
    HDC dc = GetDC(hwnd_);
    const int n = static_cast<int>(parts.size());
    const int sepW = ui::S(14), padW = ui::S(8);
    std::vector<int> widths;
    int total = 0;
    for (const auto& p : parts) {
        widths.push_back(ui::TextWidth(dc, p.label, ui::ElementFont(FontElement::Address)) + padW + sepW);
        total += widths.back();
    }
    const int ellW = ui::S(30);
    const int avail = ui::RcW(addrRect_) - ui::S(4);
    int start = 0;
    for (;;) {
        int need = total + (start > 0 ? ellW : 0);
        if (need <= avail || start >= n - 1) break;
        total -= widths[static_cast<size_t>(start)];
        ++start;
    }
    const int top = addrRect_.top + ui::S(2), bottom = addrRect_.bottom - ui::S(2);
    int x = addrRect_.left + ui::S(2);
    if (start > 0) {
        Crumb c;
        c.rc = {x, top, x + ellW - sepW, bottom};
        c.label = L"…";
        c.target = parts[static_cast<size_t>(start - 1)].path;
        c.ellipsis = true;
        crumbs_.push_back(c);
        x += ellW;
    }
    for (int i = start; i < n; ++i) {
        Crumb c;
        int w = widths[static_cast<size_t>(i)] - sepW;
        c.rc = {x, top, x + w, bottom};
        c.label = parts[static_cast<size_t>(i)].label;
        c.target = parts[static_cast<size_t>(i)].path;
        crumbs_.push_back(c);
        x += widths[static_cast<size_t>(i)];
    }
    ReleaseDC(hwnd_, dc);
}

PaneView::Hit PaneView::HitTestPane(int x, int y) {
    EnsureTabLayout();
    EnsureBookmarkLayout();
    BuildBreadcrumbs();
    if (ui::PtIn(applyColumnsBtn_, x, y)) return {HitKind::ApplyColumnsToAll, 0};
    if (ui::PtIn(fitBtn_, x, y)) return {HitKind::FitColumns, 0};
    if (ui::PtIn(exitMiniBtn_, x, y)) return {HitKind::ExitMini, 0};
    if (ui::PtIn(miniCloseBtn_, x, y)) return {HitKind::CloseWindow, 0};
    if (ui::PtIn(plusBtn_, x, y)) return {HitKind::Plus, 0};
    if (ui::RcW(tabListBtn_) > 0 && ui::PtIn(tabListBtn_, x, y)) return {HitKind::TabList, 0};
    if (ui::PtIn(tabArea_, x, y)) {
        for (size_t i = 0; i < tabRects_.size(); ++i) {
            if (!ui::PtIn(tabRects_[i], x, y)) continue;
            return {HitKind::Tab, static_cast<int>(i)};
        }
        return {};
    }
    if (ui::PtIn(upBtn_, x, y)) return {HitKind::Up, 0};
    if (!editing_ && ui::PtIn(addrRect_, x, y)) {
        for (size_t i = 0; i < crumbs_.size(); ++i)
            if (ui::PtIn(crumbs_[i].rc, x, y)) return {HitKind::Crumb, static_cast<int>(i)};
        return {HitKind::Address, 0};
    }
    if (ui::PtIn(groupBtn_, x, y)) return {HitKind::Group, 0};
    if (ui::PtIn(starBtn_, x, y)) return {HitKind::Star, 0};
    if (ui::PtIn(bmArea_, x, y)) {
        for (size_t i = 0; i < bmRects_.size(); ++i)
            if (ui::PtIn(bmRects_[i], x, y)) return {HitKind::Bookmark, static_cast<int>(i)};
    }
    return {};
}

bool PaneView::IsOverBookmarkRow(POINT p) const { return ui::PtIn(bmRow_, p.x, p.y); }

std::wstring PaneView::TooltipFor(int x, int y) {
    Hit h = HitTestPane(x, y);
    switch (h.kind) {
        case HitKind::Tab:
            return (h.index >= 0 && h.index < static_cast<int>(tabs_.size())) ? tabs_[static_cast<size_t>(h.index)]->Path() : L"";
        case HitKind::Bookmark: {
            const auto& marks = SettingsService::Get().state.bookmarks;
            return (h.index >= 0 && h.index < static_cast<int>(marks.size())) ? marks[static_cast<size_t>(h.index)].path : L"";
        }
        case HitKind::CloseWindow: return TranslateUiText(L"창 닫기");
        case HitKind::ExitMini: return SettingsService::Get().state.language == UiLanguage::English ? L"Exit mini mode" : L"미니모드 해제";
        case HitKind::TabList: return TranslateUiText(L"열린 탭 목록");
        case HitKind::Plus: return TranslateUiText(L"새 탭 (Ctrl+T)");
        case HitKind::FitColumns: return TranslateUiText(L"열 크기 자동 조정");
        case HitKind::ApplyColumnsToAll: return TranslateUiText(L"현재 열 크기를 모든 탭에 적용");
        case HitKind::Up: return TranslateUiText(L"상위 폴더");
        case HitKind::Group: return TranslateUiText(L"폴더 그룹");
        case HitKind::Star: return TranslateUiText(IsCurrentPathBookmarked() ? L"북마크 해제" : L"북마크에 추가");
        default: return L"";
    }
}

// ======================= 그리기 =======================

void PaneView::DrawButton(HDC dc, const RECT& rc, const wchar_t* label, bool enabled, bool hot, bool pressed) {
    COLORREF bg = !enabled ? ui::kButtonBg : pressed ? ui::kPressed : hot ? ui::kHover : ui::kButtonBg;
    ui::FillRectColor(dc, rc, bg);
    ui::FrameRectColor(dc, rc, ui::kButtonBorder);
    ui::DrawTextIn(dc, label, rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE, enabled ? ui::kText : RGB(0xA6, 0xAE, 0xBB));
}

void PaneView::Paint() {
    PAINTSTRUCT ps;
    HDC wdc = BeginPaint(hwnd_, &ps);
    RECT cr{};
    GetClientRect(hwnd_, &cr);
    const int W = cr.right, H = cr.bottom;
    if (W > 0 && H > 0) {
        if (!memDc_) memDc_ = CreateCompatibleDC(wdc);
        if (!backBmp_ || backW_ != W || backH_ != H) {
            if (backBmp_) {
                SelectObject(memDc_, backOld_);
                DeleteObject(backBmp_);
            }
            backBmp_ = CreateCompatibleBitmap(wdc, W, H);
            backW_ = W;
            backH_ = H;
            backOld_ = static_cast<HBITMAP>(SelectObject(memDc_, backBmp_));
        }
        HDC dc = memDc_;
        EnsureTabLayout();
        EnsureBookmarkLayout();
        BuildBreadcrumbs();
        auto tab = SelectedTab();
        SetBkMode(dc, TRANSPARENT);

        ui::FillRectColor(dc, cr, ui::kPanelBg);

        // 탭 줄
        ui::FillRectColor(dc, tabStrip_, ui::kStripBg);
        if (!IsRectEmpty(&exitMiniBtn_)) {
            ui::FillRectColor(dc, exitMiniBtn_, pressed_.kind == HitKind::ExitMini ? ui::kPressed :
                              hot_.kind == HitKind::ExitMini ? ui::kHover : ui::kSelectFill);
            RECT box = exitMiniBtn_;
            const int pad = std::max(1, ui::RcH(box) / 5);
            InflateRect(&box, -pad, -pad);
            ui::FrameRectColor(dc, box, ui::kText);
            const int inset = std::max(1, pad / 2);
            RECT inner{box.left + inset, (box.top + box.bottom) / 2,
                       (box.left + box.right) / 2, box.bottom - inset};
            ui::FillRectColor(dc, inner, ui::kText);
        }
        if (!IsRectEmpty(&miniCloseBtn_)) {
            const bool hot = hot_.kind == HitKind::CloseWindow;
            const bool pressed = pressed_.kind == HitKind::CloseWindow && hot;
            if (hot) ui::FillRectColor(dc, miniCloseBtn_, pressed ? RGB(0xC5, 0x20, 0x28) : RGB(0xE8, 0x11, 0x23));
            const int cx = (miniCloseBtn_.left + miniCloseBtn_.right) / 2;
            const int cy = (miniCloseBtn_.top + miniCloseBtn_.bottom) / 2;
            const int half = std::max(2, std::min(ui::S(5), ui::RcH(miniCloseBtn_) / 4));
            HPEN pen = CreatePen(PS_SOLID, std::max(1, ui::S(1)), hot ? RGB(255, 255, 255) : ui::kText);
            HGDIOBJ oldPen = SelectObject(dc, pen);
            MoveToEx(dc, cx - half, cy - half, nullptr);
            LineTo(dc, cx + half + 1, cy + half + 1);
            MoveToEx(dc, cx + half, cy - half, nullptr);
            LineTo(dc, cx - half - 1, cy + half + 1);
            SelectObject(dc, oldPen);
            DeleteObject(pen);
        }
        HRGN clip = CreateRectRgn(tabArea_.left, tabArea_.top, tabArea_.right, tabArea_.bottom);
        SelectClipRgn(dc, clip);
        for (size_t i = 0; i < tabRects_.size() && i < tabs_.size(); ++i) {
            const RECT& rc = tabRects_[i];
            if (rc.right < tabArea_.left || rc.left > tabArea_.right) continue;
            const bool sel = active_ && static_cast<int>(i) == selected_;
            const bool hot = hot_.kind == HitKind::Tab && hot_.index == static_cast<int>(i);
            if (sel) ui::FillRectColor(dc, rc, ui::kPanelBg);
            else if (hot) ui::FillRectColor(dc, rc, ui::kHover);
            if (tabs_[i]->HasColor()) {
                RECT line{rc.left, rc.top, rc.right, rc.top + ui::S(3)};
                ui::FillRectColor(dc, line, tabs_[i]->Color());
            }
            if (sel) {   // 활성 패널의 현재 탭만 위쪽 가로줄로 강조
                const int t = std::max(1, ui::S(1));
                ui::FillRectColor(dc, RECT{rc.left, rc.top, rc.right, rc.top + t}, ui::kAccent);
            }
            // 비활성 탭끼리 사이에는 세로 구분선(활성 탭 양옆은 제외)
            if (i + 1 < tabRects_.size() && !sel && !(active_ && static_cast<int>(i + 1) == selected_)) {
                const int dividerTop = tabStrip_.top + ui::S(10);
                const int dividerBottom = tabStrip_.bottom - ui::S(6);
                ui::FillRectColor(dc, RECT{rc.right, dividerTop, rc.right + 1, dividerBottom}, ui::kTextDim);
            }
            RECT tr{rc.left + ui::S(6), rc.top, rc.right - ui::S(6), rc.bottom};
            ui::DrawTextIn(dc, tabs_[i]->Title(), tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, ui::kText, ui::ElementFont(FontElement::Tab, sel), false);
        }
        SelectClipRgn(dc, nullptr);
        DeleteObject(clip);
        {   // 탭 추가 버튼과 마지막 탭 사이 세로 구분선
            const bool hotP = hot_.kind == HitKind::Plus, pressP = pressed_.kind == HitKind::Plus;
            if (pressP) ui::FillRectColor(dc, plusBtn_, ui::kPressed);
            else if (hotP) ui::FillRectColor(dc, plusBtn_, ui::kHover);
            const bool lastTabActive = active_ && selected_ == static_cast<int>(tabRects_.size()) - 1;
            if (!tabRects_.empty() && !lastTabActive) {
                const int sepX = plusBtn_.left - ui::S(1);
                const int dividerTop = tabStrip_.top + ui::S(10);
                const int dividerBottom = tabStrip_.bottom - ui::S(6);
                ui::FillRectColor(dc, RECT{sepX, dividerTop, sepX + 1, dividerBottom}, ui::kTextDim);
            }
            ui::DrawTextIn(dc, L"+", plusBtn_, DT_CENTER | DT_VCENTER | DT_SINGLELINE, ui::kText);
        }
        if (ui::RcW(tabListBtn_) > 0) {
            DrawButton(dc, tabListBtn_, L"▼", true, hot_.kind == HitKind::TabList, pressed_.kind == HitKind::TabList);
        }

        {   // 탭 줄 아래 1px 가로줄. 활성 탭 아래만 끊어 탭이 본문과 이어지게 한다.
            const int t = std::max(1, ui::S(1));
            const int y = tabStrip_.bottom - t;
            int gapL = 0, gapR = 0;
            if (active_ && selected_ >= 0 && selected_ < static_cast<int>(tabRects_.size())) {
                const RECT& ar = tabRects_[static_cast<size_t>(selected_)];
                gapL = std::max(static_cast<int>(tabStrip_.left), static_cast<int>(ar.left));
                gapR = std::min(static_cast<int>(tabStrip_.right), static_cast<int>(ar.right));
            }
            if (gapR > gapL) {
                if (gapL > tabStrip_.left) ui::FillRectColor(dc, RECT{tabStrip_.left, y, gapL, y + t}, ui::kBorder);
                if (gapR < tabStrip_.right) ui::FillRectColor(dc, RECT{gapR, y, tabStrip_.right, y + t}, ui::kBorder);
            } else {
                ui::FillRectColor(dc, RECT{tabStrip_.left, y, tabStrip_.right, y + t}, ui::kBorder);
            }
        }

        if (!SettingsService::Get().miniMode) {
            // 주소표시줄 배경색 테두리색
            const RECT addressGroup{upBtn_.left, upBtn_.top, addrRect_.right, addrRect_.bottom};
            HPEN addressPen = CreatePen(PS_SOLID, std::max(1, ui::S(1)), ui::kAddressBorder);
            HBRUSH addressBrush = CreateSolidBrush(ui::kAddressBg);
            HGDIOBJ oldAddressPen = SelectObject(dc, addressPen);
            HGDIOBJ oldAddressBrush = SelectObject(dc, addressBrush);
            const int addressCorner = ui::S(4);
            RoundRect(dc, addressGroup.left, addressGroup.top, addressGroup.right, addressGroup.bottom,
                      addressCorner, addressCorner);
            SelectObject(dc, oldAddressBrush);
            SelectObject(dc, oldAddressPen);
            DeleteObject(addressBrush);
            DeleteObject(addressPen);

            // 북마크 추가/해제 버튼 (현재 경로가 북마크에 등록된 경우 내부 색을 채운다)
            {
                const bool hot = hot_.kind == HitKind::Star, pressed = pressed_.kind == HitKind::Star;
                const bool bookmarked = IsCurrentPathBookmarked();
                if (pressed) ui::FillRectColor(dc, starBtn_, ui::kPressed);
                else if (hot) ui::FillRectColor(dc, starBtn_, ui::kHover);
                const int cx = (starBtn_.left + starBtn_.right) / 2;
                const int halfWidth = ui::S(3.5);
                const int top = starBtn_.top + ui::S(7.5), bottom = starBtn_.bottom - ui::S(7.5);
                const int notch = ui::S(2.8);
                const POINT bookmark[] = {{cx - halfWidth, top}, {cx + halfWidth, top}, {cx + halfWidth, bottom}, {cx, bottom - notch}, {cx - halfWidth, bottom}};
                HPEN pen = CreatePen(PS_SOLID, std::max(1, ui::S(1)), RGB(96, 96, 96));
                HBRUSH fillBrush = bookmarked ? CreateSolidBrush(RGB(128, 128, 128)) : nullptr;
                HGDIOBJ oldPen = SelectObject(dc, pen);
                HGDIOBJ oldBrush = SelectObject(dc, bookmarked ? static_cast<HGDIOBJ>(fillBrush) : GetStockObject(NULL_BRUSH));
                Polygon(dc, bookmark, 5);
                SelectObject(dc, oldBrush);
                SelectObject(dc, oldPen);
                if (fillBrush) DeleteObject(fillBrush);
                DeleteObject(pen);
            }

            // 위로가기 버튼 (내부 좌우 2px 여백 반영)
            {
                const bool canUp = tab && (!path::Parent(tab->Path()).empty() || path::IsDriveRoot(tab->Path()));
                const bool hot = hot_.kind == HitKind::Up, pressed = pressed_.kind == HitKind::Up;
                RECT upBg{upBtn_.left + ui::S(1), upBtn_.top + ui::S(1), upBtn_.right - ui::S(1), upBtn_.bottom - ui::S(1)};
                if (pressed) ui::FillRectColor(dc, upBg, ui::kPressed);
                else if (hot) ui::FillRectColor(dc, upBg, ui::kHover);
                ui::FillRectColor(dc, RECT{upBtn_.right - ui::S(1), upBtn_.top, upBtn_.right, upBtn_.bottom}, ui::kAddressBorder);
                RECT upTextRc{upBtn_.left + ui::S(2), upBtn_.top, upBtn_.right - ui::S(2), upBtn_.bottom};
                ui::DrawTextIn(dc, L"↑", upTextRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE, canUp ? ui::kText : ui::kTextDim);
            }
            if (!editing_) {
                // 주소 표시줄 좌우 2px 여백을 위해 클리핑 영역 설정
                HRGN addrClip = CreateRectRgn(addrRect_.left + ui::S(2), addrRect_.top + ui::S(1), addrRect_.right - ui::S(2), addrRect_.bottom - ui::S(1));
                SelectClipRgn(dc, addrClip);
                for (size_t i = 0; i < crumbs_.size(); ++i) {
                    Crumb c = crumbs_[i];
                    c.rc.left += ui::S(2);
                    c.rc.right += ui::S(2);
                    const bool hot = hot_.kind == HitKind::Crumb && hot_.index == static_cast<int>(i);
                    if (hot) ui::FillRectColor(dc, c.rc, pressed_.kind == HitKind::Crumb && pressed_.index == hot_.index ? ui::kPressed : ui::kHover);
                    ui::DrawTextIn(dc, c.label, c.rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE, ui::kText, ui::ElementFont(FontElement::Address), false);
                    if (i + 1 < crumbs_.size()) {
                        RECT sep{c.rc.right, c.rc.top, c.rc.right + ui::S(14), c.rc.bottom};
                        ui::DrawTextIn(dc, L"›", sep, DT_CENTER | DT_VCENTER | DT_SINGLELINE, ui::kTextDim);
                    }
                }
                SelectClipRgn(dc, nullptr);
                DeleteObject(addrClip);
            }

        }
        // 북마크 줄
        ui::FillRectColor(dc, bmRow_, ui::kPanelBg);
        if (ui::RcH(bmRow_) > 0) {
            // 폴더그룹 추가 버튼
            const bool hot = hot_.kind == HitKind::Group, pressed = pressed_.kind == HitKind::Group;
            ui::FillRectColor(dc, groupBtn_, pressed ? ui::kPressed : hot ? ui::kHover : ui::kPanelBg);
            const int iconSz = ui::S(16);
            const int gx = (groupBtn_.left + groupBtn_.right - iconSz) / 2;
            const int gy = (groupBtn_.top + groupBtn_.bottom - iconSz) / 2;
            DrawFolderGlyph(dc, RECT{gx, gy, gx + iconSz, gy + iconSz});

        }

        HRGN bmClip = CreateRectRgn(bmArea_.left, bmArea_.top, bmArea_.right, bmArea_.bottom);
        SelectClipRgn(dc, bmClip);
        const auto& marks = SettingsService::Get().state.bookmarks;
        for (size_t i = 0; i < bmRects_.size() && i < marks.size(); ++i) {
            if (bmRects_[i].right < bmArea_.left || bmRects_[i].left > bmArea_.right) continue;
            RECT lr = bmRects_[i];
            const bool hot = hot_.kind == HitKind::Bookmark && hot_.index == static_cast<int>(i);
            const bool pressed = pressed_.kind == HitKind::Bookmark && pressed_.index == static_cast<int>(i);
            if (hot || pressed) ui::FillRectColor(dc, lr, pressed ? ui::kPressed : ui::kHover);
            RECT textRc{lr.left + ui::S(4), lr.top, lr.right - ui::S(4), lr.bottom};
            ui::DrawTextIn(dc, marks[i].name, textRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, ui::kText, ui::ElementFont(FontElement::Bookmark), false);
        }
        SelectClipRgn(dc, nullptr);
        DeleteObject(bmClip);

        // 북마크와 열 제목(파일 뷰 상단) 사이 가로 구분선
        ui::FillRectColor(dc, RECT{cr.left, bmRow_.bottom, cr.right, bmRow_.bottom + std::max(1, ui::S(1))}, ui::kBorder);

        // 찾기 상자 줄(상자 자체는 자식 창)
        if (findShown_) ui::FillRectColor(dc, findRect_, ui::kStripBg);

        if (!SettingsService::Get().miniMode) {
            // 하단 상태 표시줄 위 가로 구분선
            ui::FillRectColor(dc, RECT{cr.left, statusRect_.top - std::max(1, ui::S(1)), cr.right, statusRect_.top}, ui::kBorder);

            // 상태 줄
            std::wstring status;
            if (files_ && files_->SelectedCount() == 1) status = files_->FirstSelectedName();
            else if (files_ && files_->SelectedCount() > 1) status = files_->FirstSelectedName() + L"...";
            else if (tab) status = tab->Status();
            {   // 현재 열 너비를 모든 탭에 적용
                const bool hotA = hot_.kind == HitKind::ApplyColumnsToAll, pressA = pressed_.kind == HitKind::ApplyColumnsToAll;
                if (pressA) ui::FillRectColor(dc, applyColumnsBtn_, ui::kPressed);
                else if (hotA) ui::FillRectColor(dc, applyColumnsBtn_, ui::kHover);
                const int cx = (applyColumnsBtn_.left + applyColumnsBtn_.right) / 2;
                const int cy = (applyColumnsBtn_.top + applyColumnsBtn_.bottom) / 2;
                HPEN pen = CreatePen(PS_SOLID, std::max(1, ui::S(1)), ui::kText);
                HGDIOBJ oldPen = SelectObject(dc, pen);
                for (int i = -1; i <= 1; ++i) {
                    MoveToEx(dc, cx - ui::S(5), cy + i * ui::S(3), nullptr);
                    LineTo(dc, cx + ui::S(5), cy + i * ui::S(3));
                }
                SelectObject(dc, oldPen);
                DeleteObject(pen);
            }
            {   // 열 크기 자동 조정 버튼(↔)
                const bool hotF = hot_.kind == HitKind::FitColumns, pressF = pressed_.kind == HitKind::FitColumns;
                if (pressF) ui::FillRectColor(dc, fitBtn_, ui::kPressed);
                else if (hotF) ui::FillRectColor(dc, fitBtn_, ui::kHover);
                ui::DrawTextIn(dc, L"↔", fitBtn_, DT_CENTER | DT_VCENTER | DT_SINGLELINE, ui::kText, ui::ElementFont(FontElement::Status));
            }
            RECT sr = statusRect_;
            sr.left += ui::S(6);
            sr.right = std::max(sr.left, applyColumnsBtn_.left - ui::S(4));
            ui::DrawTextIn(dc, status, sr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, ui::kStatusText, ui::ElementFont(FontElement::Status),
                           !files_ || files_->SelectedCount() == 0);

        }
        BitBlt(wdc, 0, 0, W, H, dc, 0, 0, SRCCOPY);
    }
    EndPaint(hwnd_, &ps);
}

// ======================= 입력 =======================

void PaneView::OnLButtonDown(int x, int y) {
    EnsureTabLayout();
    if (SettingsService::Get().miniMode && ui::PtIn(tabStrip_, x, y) && HitTestPane(x, y).kind == HitKind::None) {
        POINT pt{x, y};
        ClientToScreen(hwnd_, &pt);
        SendMessageW(GetParent(hwnd_), WM_NCLBUTTONDOWN, HTCAPTION, MAKELPARAM(pt.x, pt.y));
        return;
    }
    if (ui::PtIn(exitMiniBtn_, x, y) || ui::PtIn(miniCloseBtn_, x, y)) {
        const bool close = ui::PtIn(miniCloseBtn_, x, y);
        pressed_ = {close ? HitKind::CloseWindow : HitKind::ExitMini, 0};
        SetCapture(hwnd_);
        InvalidateRect(hwnd_, close ? &miniCloseBtn_ : &exitMiniBtn_, FALSE);
        return;
    }
    if (cb.activated) cb.activated(this);
    if (IsFindVisible()) CloseFind();
    Hit h = HitTestPane(x, y);
    if (h.kind == HitKind::Address) {
        EditAddress();
        return;
    }
    pressed_ = h;
    if (h.kind == HitKind::Tab) {
        SelectTab(h.index);
        tabDrag_ = h.index;
        tabDownX_ = x;
        tabDragging_ = false;
    } else if (h.kind == HitKind::Bookmark) {
        bookmarkDrag_ = h.index;
        bookmarkDownX_ = x;
        bookmarkDragging_ = false;
    }
    if (h.kind != HitKind::None) SetCapture(hwnd_);
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void PaneView::OnMouseMove(int x, int y) {
    if (!leaveTracked_) {
        TRACKMOUSEEVENT t{};
        t.cbSize = sizeof t;
        t.dwFlags = TME_LEAVE;
        t.hwndTrack = hwnd_;
        TrackMouseEvent(&t);
        leaveTracked_ = true;
    }
    if (bookmarkDrag_ >= 0 && GetKeyState(VK_LBUTTON) < 0) {
        if (!bookmarkDragging_ && std::abs(x - bookmarkDownX_) >= GetSystemMetrics(SM_CXDRAG)) bookmarkDragging_ = true;
        if (bookmarkDragging_) {
            EnsureBookmarkLayout();
            int target = -1;
            for (size_t i = 0; i < bmRects_.size(); ++i)
                if (x >= bmRects_[i].left && x < bmRects_[i].right) { target = static_cast<int>(i); break; }
            auto& marks = SettingsService::Get().state.bookmarks;
            if (target >= 0 && target != bookmarkDrag_ && bookmarkDrag_ < static_cast<int>(marks.size()) && target < static_cast<int>(marks.size())) {
                auto moved = std::move(marks[static_cast<size_t>(bookmarkDrag_)]);
                marks.erase(marks.begin() + bookmarkDrag_);
                marks.insert(marks.begin() + target, std::move(moved));
                bookmarkDrag_ = target;
                bmDirty_ = true;
                InvalidateRect(hwnd_, nullptr, FALSE);
            }
        }
        return;
    }
    if (tabDrag_ >= 0 && GetKeyState(VK_LBUTTON) < 0) {
        if (!tabDragging_ && std::abs(x - tabDownX_) >= GetSystemMetrics(SM_CXDRAG)) tabDragging_ = true;
        if (tabDragging_) {
            EnsureTabLayout();
            int target = -1;
            for (size_t i = 0; i < tabRects_.size(); ++i)
                if (x >= tabRects_[i].left && x < tabRects_[i].right) target = static_cast<int>(i);
            if (target >= 0 && target != tabDrag_) {
                auto moved = tabs_[static_cast<size_t>(tabDrag_)];
                tabs_.erase(tabs_.begin() + tabDrag_);
                tabs_.insert(tabs_.begin() + target, moved);
                selected_ = target;   // 끌고 있는 탭은 선택된 탭이다
                tabDrag_ = target;
                tabsDirty_ = true;
                InvalidateRect(hwnd_, nullptr, FALSE);
            }
        }
        return;
    }
    Hit h = HitTestPane(x, y);
    if (h != hot_) {
        hot_ = h;
        if (tip_) SendMessageW(tip_, TTM_POP, 0, 0);
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

void PaneView::Click(const Hit& hit) {
    auto tab = SelectedTab();
    switch (hit.kind) {
        case HitKind::ExitMini: if (cb.exitMini) cb.exitMini(); break;
        case HitKind::CloseWindow: PostMessageW(GetParent(hwnd_), WM_CLOSE, 0, 0); break;
        case HitKind::Plus: NewTab(); break;
        case HitKind::FitColumns:
            if (files_) files_->FitColumns();
            break;
        case HitKind::ApplyColumnsToAll:
            if (cb.applyColumnsToAllTabs) cb.applyColumnsToAllTabs(this);
            else if (auto current = SelectedTab()) SetColumnWidthsForAllTabs(current->columns);
            break;
        case HitKind::TabList: ShowTabListMenu(); break;
        case HitKind::Up: Up(); break;
        case HitKind::Group: ShowFolderGroupMenu(); break;
        case HitKind::Star: ToggleCurrentBookmark(); break;
        case HitKind::Bookmark: {
            const auto& marks = SettingsService::Get().state.bookmarks;
            if (hit.index >= 0 && hit.index < static_cast<int>(marks.size())) {
                const Bookmark mark = marks[static_cast<size_t>(hit.index)];   // 이동 중 목록이 바뀌어도 안전하도록 복사
                NavigateSelected(mark.path);
                if (tab) {
                    tab->columns = mark.columns;   // 북마크에 저장된 열 너비로 연다
                    RepaintFiles();
                }
            }
            break;
        }
        case HitKind::Crumb:
            if (hit.index >= 0 && hit.index < static_cast<int>(crumbs_.size()) && tab) {
                const auto& target = crumbs_[static_cast<size_t>(hit.index)].target;
                if (EqualsNoCase(target, path::Parent(tab->Path()))) Up();
                else NavigateSelected(target);
            }
            break;
        default: break;
    }
}

void PaneView::ShowTabListMenu() {
    if (tabs_.empty()) return;
    HMENU menu = CreatePopupMenu();
    for (size_t i = 0; i < tabs_.size(); ++i) {
        std::wstring title = tabs_[i]->Title();
        if (title.empty()) title = tabs_[i]->Path();
        ::AppendMenuW(menu, MF_STRING, static_cast<UINT_PTR>(1000 + i), title.c_str());
        if (static_cast<int>(i) == selected_) {
            CheckMenuItem(menu, static_cast<UINT>(1000 + i), MF_BYCOMMAND | MF_CHECKED);
        }
    }
    POINT pt{tabListBtn_.left, tabListBtn_.bottom};
    ClientToScreen(hwnd_, &pt);
    UINT cmd = static_cast<UINT>(TrackPopupMenuEx(menu, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RIGHTBUTTON, pt.x, pt.y, hwnd_, nullptr));
    DestroyMenu(menu);
    if (cmd >= 1000) {
        int idx = static_cast<int>(cmd - 1000);
        if (idx >= 0 && idx < static_cast<int>(tabs_.size())) {
            SelectTab(idx);
            EnsureTabVisible(idx);
        }
    }
}

void PaneView::OnLButtonUp(int x, int y) {
    const bool wasDrag = tabDragging_ || bookmarkDragging_;
    const bool wasBookmarkDrag = bookmarkDragging_;
    Hit was = pressed_;
    pressed_ = Hit{};
    tabDrag_ = -1;
    tabDragging_ = false;
    bookmarkDrag_ = -1;
    bookmarkDragging_ = false;
    if (wasBookmarkDrag) {
        std::wstring error;
        if (!SettingsService::Get().Save(&error)) ui::ShowError(hwnd_, L"북마크 순서를 저장하지 못했습니다: " + error);
        if (cb.bookmarksChanged) cb.bookmarksChanged();
    }
    if (GetCapture() == hwnd_) ReleaseCapture();
    Hit now = HitTestPane(x, y);
    if (!wasDrag && was.kind != HitKind::None && was == now && was.kind != HitKind::Tab) Click(now);
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void PaneView::OnRButtonUp(int x, int y) {
    Hit h = HitTestPane(x, y);
    POINT pt{x, y};
    ClientToScreen(hwnd_, &pt);
    if (h.kind == HitKind::Tab && h.index >= 0 && h.index < static_cast<int>(tabs_.size())) {
        SelectTab(h.index);
        auto currentTab = tabs_[static_cast<size_t>(h.index)];
        HMENU menu = CreatePopupMenu();
        AppendLocalizedMenuW(menu, MF_STRING, kCmdCloseTab, L"탭 닫기\tCtrl+W");
        AppendLocalizedMenuW(menu, MF_SEPARATOR, 0, nullptr);

        HMENU colorMenu = CreatePopupMenu();
        AppendLocalizedMenuW(colorMenu, MF_STRING, kCmdColorNone, currentTab->HasColor() ? L"색 없음" : L"색 없음 (현재)");
        AppendLocalizedMenuW(colorMenu, MF_SEPARATOR, 0, nullptr);
        AppendLocalizedMenuW(colorMenu, MF_STRING, kCmdColorRed, L"빨강");
        AppendLocalizedMenuW(colorMenu, MF_STRING, kCmdColorOrange, L"주황");
        AppendLocalizedMenuW(colorMenu, MF_STRING, kCmdColorYellow, L"노랑");
        AppendLocalizedMenuW(colorMenu, MF_STRING, kCmdColorGreen, L"초록");
        AppendLocalizedMenuW(colorMenu, MF_STRING, kCmdColorBlue, L"파랑");
        AppendLocalizedMenuW(colorMenu, MF_STRING, kCmdColorPurple, L"보라");
        AppendLocalizedMenuW(colorMenu, MF_SEPARATOR, 0, nullptr);
        AppendLocalizedMenuW(colorMenu, MF_STRING, kCmdColorCustom, L"색 설정...");

        int sz = std::clamp(GetSystemMetrics(SM_CYMENUCHECK), 12, 18);
        HBITMAP bmpNone = CreateColorMenuBitmap(CLR_INVALID, sz, sz);
        HBITMAP bmpRed = CreateColorMenuBitmap(RGB(239, 68, 68), sz, sz);
        HBITMAP bmpOrange = CreateColorMenuBitmap(RGB(249, 115, 22), sz, sz);
        HBITMAP bmpYellow = CreateColorMenuBitmap(RGB(234, 179, 8), sz, sz);
        HBITMAP bmpGreen = CreateColorMenuBitmap(RGB(16, 185, 129), sz, sz);
        HBITMAP bmpBlue = CreateColorMenuBitmap(RGB(59, 130, 246), sz, sz);
        HBITMAP bmpPurple = CreateColorMenuBitmap(RGB(139, 92, 246), sz, sz);
        HBITMAP bmpCustom = CreateColorMenuBitmap(currentTab->HasColor() ? currentTab->Color() : RGB(200, 200, 200), sz, sz);

        SetMenuItemBitmaps(colorMenu, kCmdColorNone, MF_BYCOMMAND, bmpNone, bmpNone);
        SetMenuItemBitmaps(colorMenu, kCmdColorRed, MF_BYCOMMAND, bmpRed, bmpRed);
        SetMenuItemBitmaps(colorMenu, kCmdColorOrange, MF_BYCOMMAND, bmpOrange, bmpOrange);
        SetMenuItemBitmaps(colorMenu, kCmdColorYellow, MF_BYCOMMAND, bmpYellow, bmpYellow);
        SetMenuItemBitmaps(colorMenu, kCmdColorGreen, MF_BYCOMMAND, bmpGreen, bmpGreen);
        SetMenuItemBitmaps(colorMenu, kCmdColorBlue, MF_BYCOMMAND, bmpBlue, bmpBlue);
        SetMenuItemBitmaps(colorMenu, kCmdColorPurple, MF_BYCOMMAND, bmpPurple, bmpPurple);
        SetMenuItemBitmaps(colorMenu, kCmdColorCustom, MF_BYCOMMAND, bmpCustom, bmpCustom);

        if (!currentTab->HasColor()) CheckMenuItem(colorMenu, kCmdColorNone, MF_BYCOMMAND | MF_CHECKED);
        AppendLocalizedMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(colorMenu), L"탭 색 지정");

        UINT cmd = static_cast<UINT>(TrackPopupMenuEx(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, hwnd_, nullptr));
        DestroyMenu(menu);

        DeleteObject(bmpNone);
        DeleteObject(bmpRed);
        DeleteObject(bmpOrange);
        DeleteObject(bmpYellow);
        DeleteObject(bmpGreen);
        DeleteObject(bmpBlue);
        DeleteObject(bmpPurple);
        DeleteObject(bmpCustom);

        if (cmd == kCmdCloseTab) {
            CloseTab(currentTab);
        } else if (cmd == kCmdColorNone) {
            currentTab->SetColor(CLR_INVALID);
            InvalidateRect(hwnd_, nullptr, FALSE);
        } else if (cmd == kCmdColorRed) {
            currentTab->SetColor(RGB(239, 68, 68));
            InvalidateRect(hwnd_, nullptr, FALSE);
        } else if (cmd == kCmdColorOrange) {
            currentTab->SetColor(RGB(249, 115, 22));
            InvalidateRect(hwnd_, nullptr, FALSE);
        } else if (cmd == kCmdColorYellow) {
            currentTab->SetColor(RGB(234, 179, 8));
            InvalidateRect(hwnd_, nullptr, FALSE);
        } else if (cmd == kCmdColorGreen) {
            currentTab->SetColor(RGB(16, 185, 129));
            InvalidateRect(hwnd_, nullptr, FALSE);
        } else if (cmd == kCmdColorBlue) {
            currentTab->SetColor(RGB(59, 130, 246));
            InvalidateRect(hwnd_, nullptr, FALSE);
        } else if (cmd == kCmdColorPurple) {
            currentTab->SetColor(RGB(139, 92, 246));
            InvalidateRect(hwnd_, nullptr, FALSE);
        } else if (cmd == kCmdColorCustom) {
            CHOOSECOLORW cc{};
            static COLORREF custColors[16] = {};
            cc.lStructSize = sizeof(cc);
            cc.hwndOwner = hwnd_;
            cc.lpCustColors = custColors;
            cc.rgbResult = currentTab->HasColor() ? currentTab->Color() : RGB(59, 130, 246);
            cc.Flags = CC_FULLOPEN | CC_RGBINIT;
            if (ChooseColorW(&cc)) {
                currentTab->SetColor(cc.rgbResult);
                InvalidateRect(hwnd_, nullptr, FALSE);
            }
        }
    } else if (h.kind == HitKind::Bookmark) {
        HMENU menu = CreatePopupMenu();
        AppendLocalizedMenuW(menu, MF_STRING, kCmdBmOpenNewTab, L"새 탭으로 열기");
        AppendLocalizedMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendLocalizedMenuW(menu, MF_STRING, kCmdBmEdit, L"북마크 수정");
        AppendLocalizedMenuW(menu, MF_STRING, kCmdBmDelete, L"북마크 삭제");
        UINT cmd = static_cast<UINT>(TrackPopupMenuEx(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, hwnd_, nullptr));
        DestroyMenu(menu);
        if (cmd == kCmdBmOpenNewTab) OpenBookmarkInNewTab(h.index);
        else if (cmd == kCmdBmEdit) EditBookmark(h.index);
        else if (cmd == kCmdBmDelete) DeleteBookmark(h.index);
    }
}

// ======================= 주소 입력 =======================

bool PaneView::HandleTabKey() {
    // 검색 상자에 입력 중이면 Tab / Shift+Tab 으로 일치하는 항목 사이를 이동한다.
    if (IsFindFocused()) {
        FindStep(GetKeyState(VK_SHIFT) < 0);
        return true;
    }
    // 주소 입력 중이면 입력을 확정하고(이동은 비동기로 진행) 곧바로 파일 목록으로 포커스를 넘긴다.
    // 이동이 끝나기를 기다리지 않으므로, 입력 후 이동한 직후에 Tab 을 눌러도 포커스가 파일 목록으로 간다.
    if (editing_ && GetFocus() == edit_) {
        CommitAddress();
        ExitAddress();
        FocusFiles();
        return true;
    }
    return false;
}

void PaneView::EditAddress() {
    if (SettingsService::Get().miniMode) return;
    auto tab = SelectedTab();
    if (!tab) return;
    editing_ = true;
    SetWindowTextW(edit_, tab->Path().c_str());
    RECT r = addrRect_;
        InflateRect(&r, -ui::S(2), -ui::S(2));
        MoveWindow(edit_, r.left, r.top, std::max(0, ui::RcW(r)), std::max(0, ui::RcH(r)), TRUE);
    ShowWindow(edit_, SW_SHOW);
    SetFocus(edit_);
    SendMessageW(edit_, EM_SETSEL, 0, -1);
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void PaneView::ExitAddress() {
    if (!editing_) return;
    editing_ = false;
    ShowWindow(edit_, SW_HIDE);
    crumbsDirty_ = true;
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void PaneView::CommitAddress() {
    auto tab = SelectedTab();
    if (!tab) return;
    std::wstring text = Trim(ui::GetText(edit_));
    if (text.empty()) return;
    std::wstring normalized, error;
    if (path::TryNormalize(text, tab->Path(), normalized, &error)) {
        // 바로 가기 파일 경로를 입력하면 대상 폴더로 이동한다
        if (EqualsNoCase(path::Extension(normalized), L".lnk") && PathExists(normalized) && !IsDirectoryPath(normalized)) {
            std::wstring target = ResolveShortcutTarget(normalized);
            if (!target.empty() && IsDirectoryPath(target)) text = target;
        }
    }
    tab->Navigate(text, [this](bool ok) {
        if (ok && !disposed_) {
            ExitAddress();
            FocusFiles();
        }
    });
}

// ======================= 창 프로시저 =======================

LRESULT PaneView::HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_NCHITTEST:
            if (SettingsService::Get().miniMode) {
                POINT p{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
                ScreenToClient(hwnd_, &p);
                if (ui::PtIn(tabStrip_, p.x, p.y)) {
                    if (!IsZoomed(GetParent(hwnd_)) && p.y < ui::S(4)) return HTTRANSPARENT;
                }
            }
            break;
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: Paint(); return 0;
        case WM_SIZE: Layout(); return 0;
        case WM_SETFOCUS:
            if (!editing_) FocusFiles();
            return 0;
        case WM_LBUTTONDOWN:
        case WM_LBUTTONDBLCLK: OnLButtonDown(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)); return 0;
        case WM_LBUTTONUP: OnLButtonUp(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)); return 0;
        case WM_MOUSEMOVE: OnMouseMove(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)); return 0;
        case WM_RBUTTONUP: OnRButtonUp(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)); return 0;
        case WM_MBUTTONUP: {
            Hit h = HitTestPane(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
            if (h.kind == HitKind::Tab && h.index >= 0 && h.index < static_cast<int>(tabs_.size())) CloseTab(tabs_[static_cast<size_t>(h.index)]);
            else if (h.kind == HitKind::Bookmark) OpenBookmarkInNewTab(h.index);
            return 0;
        }
        case WM_MOUSELEAVE:
            leaveTracked_ = false;
            hot_ = Hit{};
            InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
        case WM_CAPTURECHANGED:
            if (reinterpret_cast<HWND>(lParam) != hwnd_) {
                pressed_ = Hit{};
                tabDrag_ = -1;
                tabDragging_ = false;
                InvalidateRect(hwnd_, nullptr, FALSE);
            }
            return 0;
        case WM_MOUSEWHEEL: {
            POINT p{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            ScreenToClient(hwnd_, &p);
            const int step = GET_WHEEL_DELTA_WPARAM(wParam) / WHEEL_DELTA * ui::S(60);
            if (ui::PtIn(tabStrip_, p.x, p.y)) {
                tabScroll_ = std::max(0, tabScroll_ - step);
                tabsDirty_ = true;
                InvalidateRect(hwnd_, nullptr, FALSE);
            } else if (ui::PtIn(bmRow_, p.x, p.y)) {
                bmScroll_ = std::max(0, bmScroll_ - step);
                bmDirty_ = true;
                InvalidateRect(hwnd_, nullptr, FALSE);
            } else if (files_) {
                SendMessageW(files_->hwnd(), WM_MOUSEWHEEL, wParam, lParam);
            }
            return 0;
        }
        case WM_TIMER:
            if (wParam == kRefreshTimer) {
                auto tab = SelectedTab();
                if (tab && tab->IsBusy()) return 0;   // 읽는 중이면 다음 주기에 다시 확인
                KillTimer(hwnd_, kRefreshTimer);
                refreshTimerOn_ = false;
                if (watchPending_) {
                    watchPending_ = false;
                    Refresh();
                }
                return 0;
            }
            break;
        case WM_MENUCOMMAND:
            OnGroupMenuCommand(reinterpret_cast<HMENU>(lParam), static_cast<int>(wParam));
            return 0;
        case WM_MENURBUTTONUP:
            if (reinterpret_cast<HMENU>(lParam) == groupMenu_) OnGroupMenuRightClick(static_cast<int>(wParam));
            return 0;
        case WM_NOTIFY: {
            auto* hdr = reinterpret_cast<NMHDR*>(lParam);
            if (hdr && hdr->hwndFrom == tip_ && hdr->code == TTN_GETDISPINFOW) {
                POINT p;
                GetCursorPos(&p);
                ScreenToClient(hwnd_, &p);
                tipText_ = TooltipFor(p.x, p.y);
                reinterpret_cast<NMTTDISPINFOW*>(lParam)->lpszText = tipText_.empty() ? const_cast<LPWSTR>(L"") : tipText_.data();
                return 0;
            }
            break;
        }
        default: break;
    }
    return DefWindowProcW(hwnd_, msg, wParam, lParam);
}

}  // namespace ft
