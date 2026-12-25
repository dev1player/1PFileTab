#include "MainWindow.h"

#include <algorithm>
#include <cmath>
#include <vector>
#include <dwmapi.h>
#include <uxtheme.h>

#include "Dialogs.h"
#include "FsServices.h"
#include "SettingsService.h"
#include "resource.h"

namespace ft {

namespace {
const wchar_t* kMainClass = L"1PFileTabMainWindow";
constexpr UINT_PTR kImageTimer = 2;
constexpr int kMinWidthDip = 580, kMinHeightDip = 420;
constexpr int kMiniWidthDip = 320, kMiniHeightDip = 200;
constexpr int kTitleHeightDip = 32;    // 제목 표시줄 높이
constexpr int kCaptionBtnWidthDip = 46;
constexpr int kIconBtnDip = 26;        // 설정/좌우 분할/보기 모드/메뉴 아이콘 버튼 한 변
constexpr int kMarginDip = 3;          // 첨부 이미지처럼 패널을 창 가장자리까지 채운다
const wchar_t* const kKoreanTitleTips[] = {L"메뉴", L"설정", L"좌우 분할 (F6)", L"보기 모드", L"미니모드 전환"};
const wchar_t* const kEnglishTitleTips[] = {L"Menu", L"Settings", L"Split panes (F6)", L"View mode", L"Toggle mini mode"};

enum : UINT {
    kMnNewTab = 1, kMnViewDetails, kMnViewLarge, kMnViewMedium, kMnBookmarkBar, kMnSettings, kMnFind, kMnExit, kMnMini
};

HPEN MakePen(COLORREF c, int w) { return CreatePen(PS_SOLID, std::max(1, w), c); }

void DrawLine(HDC dc, int x1, int y1, int x2, int y2) {
    MoveToEx(dc, x1, y1, nullptr);
    LineTo(dc, x2, y2);
}

// 메뉴(☰) 아이콘
void DrawMenuIcon(HDC dc, const RECT& rc, COLORREF col) {
    const int cx = (rc.left + rc.right) / 2, cy = (rc.top + rc.bottom) / 2;
    HPEN pen = MakePen(col, ui::S(1));
    HGDIOBJ old = SelectObject(dc, pen);
    const int half = ui::S(6), gap = ui::S(4);
    for (int k = -1; k <= 1; ++k) DrawLine(dc, cx - half, cy + k * gap, cx + half + 1, cy + k * gap);
    SelectObject(dc, old);
    DeleteObject(pen);
}

// 톱니바퀴(설정) 아이콘
void DrawGearIcon(HDC dc, const RECT& rc, COLORREF col) {
    const int cx = (rc.left + rc.right) / 2, cy = (rc.top + rc.bottom) / 2;
    const double scale = static_cast<double>(ui::dpi) / 96.0;
    auto Sc = [scale](double value) { return static_cast<int>(std::lround(value * scale)); };
    HPEN pen = MakePen(col, ui::S(1));
    HGDIOBJ oldPen = SelectObject(dc, pen);
    HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
    const int outerRadius = Sc(5), innerRadius = Sc(2);
    Ellipse(dc, cx - outerRadius, cy - outerRadius, cx + outerRadius + 1, cy + outerRadius + 1);
    Ellipse(dc, cx - innerRadius, cy - innerRadius, cx + innerRadius + 1, cy + innerRadius + 1);
    const double pi = 3.14159265358979;
    for (int i = 0; i < 8; ++i) {
        const double angle = i * (pi / 4.0);
        const int x1 = cx + static_cast<int>(std::lround(std::cos(angle) * outerRadius));
        const int y1 = cy + static_cast<int>(std::lround(std::sin(angle) * outerRadius));
        const int x2 = cx + static_cast<int>(std::lround(std::cos(angle) * Sc(7.5)));
        const int y2 = cy + static_cast<int>(std::lround(std::sin(angle) * Sc(7.5)));
        MoveToEx(dc, x1, y1, nullptr);
        LineTo(dc, x2, y2);
    }
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(pen);
}

void DrawSplitIcon(HDC dc, const RECT& rc, COLORREF col) {
    const int cx = (rc.left + rc.right) / 2, cy = (rc.top + rc.bottom) / 2;
    const double scale = static_cast<double>(rc.bottom - rc.top) / 26.0 * 0.8;
    auto Sc = [scale](double v) { return static_cast<int>(v * scale + 0.5); };
    HPEN pen = MakePen(col, Sc(1.0));
    HGDIOBJ oldPen = SelectObject(dc, pen);
    HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
    const int ph = Sc(15);   // 세로로 긴 두 패널
    Rectangle(dc, cx - Sc(6), cy - ph / 2, cx - Sc(1) + 1, cy + ph / 2 + 1);
    Rectangle(dc, cx + Sc(1), cy - ph / 2, cx + Sc(6) + 1, cy + ph / 2 + 1);
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(pen);
}

// 보기 모드 아이콘(2x2 격자)
void DrawViewIcon(HDC dc, const RECT& rc, COLORREF col) {
    const int cx = (rc.left + rc.right) / 2, cy = (rc.top + rc.bottom) / 2;
    const int sz = ui::S(4), gap = ui::S(2);
    HBRUSH br = CreateSolidBrush(col);
    for (int ix = 0; ix < 2; ++ix) {
        for (int iy = 0; iy < 2; ++iy) {
            RECT r;
            r.left = cx - gap / 2 - sz + ix * (sz + gap);
            r.top = cy - gap / 2 - sz + iy * (sz + gap);
            r.right = r.left + sz;
            r.bottom = r.top + sz;
            FillRect(dc, &r, br);
        }
    }
    DeleteObject(br);
}

// 창 버튼(최소화/최대화·복원/닫기) 글리프
void DrawCaptionGlyph(HDC dc, const RECT& rc, int kind, bool zoomed, COLORREF col) {
    const int cx = (rc.left + rc.right) / 2, cy = (rc.top + rc.bottom) / 2;
    HPEN pen = MakePen(col, ui::S(1));
    HGDIOBJ oldPen = SelectObject(dc, pen);
    HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
    const int h = ui::S(5);
    if (kind == 0) {            // 최소화
        DrawLine(dc, cx - h, cy, cx + h + 1, cy);
    } else if (kind == 1) {     // 최대화 / 복원
        if (!zoomed) {
            Rectangle(dc, cx - h, cy - h, cx + h + 1, cy + h + 1);
        } else {
            const int l = cx - h, t = cy - h + ui::S(2), r = cx + h - ui::S(2) + 1, b = cy + h + 1;
            Rectangle(dc, l, t, r, b);
            const int off = ui::S(2);
            DrawLine(dc, l + off, t - off, r + off, t - off);
            DrawLine(dc, r + off - 1, t - off, r + off - 1, b - off);
        }
    } else {                    // 닫기
        DrawLine(dc, cx - h, cy - h, cx + h + 1, cy + h + 1);
        DrawLine(dc, cx + h, cy - h, cx - h - 1, cy + h + 1);
    }
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(pen);
}
}  // namespace

// ======================= 생성 =======================

MainWindow* MainWindow::Create(HINSTANCE instance, int showCommand) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof wc;
    wc.lpfnWndProc = &MainWindow::WndProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;
    wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(IDI_APPICON));
    wc.hIconSm = wc.hIcon;
    wc.lpszClassName = kMainClass;
    if (!RegisterClassExW(&wc)) return nullptr;
    if (!FileView::RegisterWindowClass(instance) || !SearchBar::RegisterWindowClass(instance) || !PaneView::RegisterWindowClass(instance)) return nullptr;

    ui::SetDpi(GetDpiForSystem());
    const AppSettings& st = SettingsService::Get().state;
    auto dipToPx = [](double dip) { return static_cast<int>(dip * ui::dpi / 96.0 + 0.5); };
    double widthDip = 800, heightDip = 600;
    if (st.dualPane && st.dualWindowWidth && *st.dualWindowWidth >= kMinWidthDip) widthDip = *st.dualWindowWidth;
    else if (st.windowWidth && *st.windowWidth >= kMinWidthDip) widthDip = *st.windowWidth;
    if (st.windowHeight && *st.windowHeight >= kMinHeightDip) heightDip = *st.windowHeight;
    int w = std::min(dipToPx(widthDip), GetSystemMetrics(SM_CXVIRTUALSCREEN));
    int h = std::min(dipToPx(heightDip), GetSystemMetrics(SM_CYVIRTUALSCREEN));
    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    int x = work.left + (ui::RcW(work) - w) / 2, y = work.top + (ui::RcH(work) - h) / 2;

    auto* self = new MainWindow();
    HWND hwnd = CreateWindowExW(0, kMainClass, L"1P FileTab", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, x, y, w, h, nullptr, nullptr, instance, self);
    if (!hwnd) {
        delete self;
        return nullptr;
    }
    {   // 제목 표시줄을 직접 그리므로 프레임(그림자)만 남기고 클라이언트 영역으로 확장한다
        MARGINS m{0, 0, 1, 0};
        DwmExtendFrameIntoClientArea(hwnd, &m);
        SetWindowPos(hwnd, nullptr, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
    UINT actual = GetDpiForWindow(hwnd);
    if (actual && actual != ui::dpi) {   // 시작 모니터의 배율이 시스템 배율과 다르면 글꼴·배치를 맞춘다
        ui::SetDpi(actual);
        self->left_->ApplyDpi();
        self->right_->ApplyDpi();
        self->LayoutAll();
    }
    ShowWindow(hwnd, st.isMaximized ? SW_SHOWMAXIMIZED : showCommand);
    UpdateWindow(hwnd);
    if (st.darkMode) {
        ui::SetDarkMode(true);
        self->ApplyTheme();
    }
    self->left_->FocusFiles();
    return self;
}

LRESULT CALLBACK MainWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    MainWindow* self;
    if (msg == WM_NCCREATE) {
        self = static_cast<MainWindow*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        self->hwnd_ = hwnd;
        g_mainWnd = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<MainWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (!self) return DefWindowProcW(hwnd, msg, wParam, lParam);
    return self->HandleMessage(msg, wParam, lParam);
}

void MainWindow::CreateChildren() {
    HINSTANCE inst = GetModuleHandleW(nullptr);
    SetDateFormat(SettingsService::Get().state.dateFormat);
    ui::SetAutoFitFonts(SettingsService::Get().state.autoFitFontUi);
    if (SettingsService::Get().state.fonts.empty()) {
        SettingsService::Get().state.fonts = DefaultFonts();
    }
    ui::SetElementFonts(SettingsService::Get().state.fonts);   // 저장된 요소별 글꼴 적용

    left_.reset(PaneView::Create(hwnd_));
    right_.reset(PaneView::Create(hwnd_));
    left_->cb.exitMini = [this]() { if (SettingsService::Get().miniMode) ToggleMini(); };
    for (PaneView* pane : {left_.get(), right_.get()}) {
        pane->cb.activated = [this](PaneView* p) { SetActive(p); };
        pane->cb.action = [this](PaneView* p, FileAction a) { RunAction(p, a); };
        pane->cb.rename = [this](PaneView* p, const std::wstring& oldPath, const std::wstring& newName) {
            if (busy_) return;
            busy_ = true;
            postRenamePane_ = p;
            postRenameTargetName_ = newName;
            RunRename(oldPath, newName, hwnd_);
        };
        pane->cb.applyColumnsToAllTabs = [this](PaneView* source) {
            const auto current = source ? source->SelectedTab() : nullptr;
            if (!current) return;
            left_->SetColumnWidthsForAllTabs(current->columns);
            right_->SetColumnWidthsForAllTabs(current->columns);
            SaveState();
        };
        pane->cb.columnsChanged = [this]() { SaveState(); };   // 열 너비를 바꾸면 바로 저장
        pane->cb.bookmarksChanged = [this]() {
            left_->OnBookmarksChanged();
            right_->OnBookmarksChanged();
        };
    }
    ImageService::Get().Init(hwnd_);

    // 제목 표시줄 아이콘 버튼의 툴팁(영역은 LayoutTitleBar 에서 갱신한다)
    tip_ = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP, CW_USEDEFAULT, CW_USEDEFAULT,
                           CW_USEDEFAULT, CW_USEDEFAULT, hwnd_, nullptr, inst, nullptr);
    if (tip_) {
        const wchar_t* const* kTips = SettingsService::Get().state.language == UiLanguage::English ? kEnglishTitleTips : kKoreanTitleTips;
        for (int k = 0; k < 5; ++k) {
            TOOLINFOW ti{};
            ti.cbSize = sizeof ti;
            ti.uFlags = TTF_SUBCLASS;
            ti.hwnd = hwnd_;
            ti.uId = static_cast<UINT_PTR>(k + 1);
            ti.lpszText = const_cast<LPWSTR>(kTips[k]);
            SendMessageW(tip_, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&ti));
        }
    }

    const AppSettings& st = SettingsService::Get().state;
    if (st.leftPaneWidth && st.rightPaneWidth && *st.leftPaneWidth > 0 && *st.rightPaneWidth > 0) {
        const double total = *st.leftPaneWidth + *st.rightPaneWidth;
        if (std::isfinite(total) && total > 0)
            leftFrac_ = std::clamp(*st.leftPaneWidth / total, 0.05, 0.95);
    }
    left_->Restore(st.left);
    right_->Restore(st.right);
    SetActive(left_.get());
    LayoutAll();
    left_->SetPaneVisible(true);
    SetDual(st.dualPane);
    if (!SettingsService::Get().loadWarning.empty()) ui::ShowError(hwnd_, SettingsService::Get().loadWarning, L"설정");
}

// ======================= 배치 =======================

RECT MainWindow::PaneArea() const {
    RECT cr{};
    GetClientRect(hwnd_, &cr);
    const int m = ui::S(kMarginDip);
    const int top = SettingsService::Get().miniMode ? 0 : ui::S(kTitleHeightDip);   // 탭이 제목 표시줄 바로 아래에서 시작한다
    return {m, top, std::max(m, static_cast<int>(cr.right) - m), std::max(top, static_cast<int>(cr.bottom) - m)};
}

RECT MainWindow::SplitterRect() const {
    RECT ar = PaneArea();
    if (!dual_) return {0, 0, 0, 0};
    const int split = ui::S(4), avail = ui::RcW(ar) - split, minW = ui::S(300);
    int lw = static_cast<int>(avail * leftFrac_);
    lw = avail < 2 * minW ? avail / 2 : std::clamp(lw, minW, avail - minW);
    return {ar.left + lw, ar.top, ar.left + lw + split, ar.bottom};
}

void MainWindow::LayoutTitleBar() {
    RECT cr{};
    GetClientRect(hwnd_, &cr);
    const int W = cr.right, H = SettingsService::Get().miniMode ? 0 : ui::S(kTitleHeightDip);
    rcTitle_ = {0, 0, W, H};

    const int capW = ui::S(kCaptionBtnWidthDip);
    rcClose_ = {W - capW, 0, W, H};
    rcMax_ = {W - 2 * capW, 0, W - capW, H};
    rcMin_ = {W - 3 * capW, 0, W - 2 * capW, H};

    // 왼쪽: 메뉴 / 보기 모드 / 설정 / 좌우 분할 / 미니모드 — 모두 같은 크기의 정사각형 버튼을 나란히 둔다
    const int btn = ui::S(kIconBtnDip), top = (H - btn) / 2, gap = ui::S(2);
    rcMenu_ = {ui::S(4), top, ui::S(4) + btn, top + btn};
    rcMode_ = {rcMenu_.right + gap, top, rcMenu_.right + gap + btn, top + btn};
    rcSettings_ = {rcMode_.right + gap, top, rcMode_.right + gap + btn, top + btn};
    rcDual_ = {rcSettings_.right + gap, top, rcSettings_.right + gap + btn, top + btn};
    rcMini_ = {rcDual_.right + gap, top, rcDual_.right + gap + btn, top + btn};
    if (SettingsService::Get().miniMode) {
        rcMini_ = rcMin_ = rcMax_ = rcClose_ = RECT{};
        rcMenu_ = rcMode_ = rcSettings_ = rcDual_ = RECT{};
    }
    rcSep_ = {rcMini_.right + ui::S(6), ui::S(7), rcMini_.right + ui::S(6) + std::max(1, ui::S(1)), H - ui::S(7)};

    if (tip_) {
        const RECT* rects[] = {&rcMenu_, &rcSettings_, &rcDual_, &rcMode_, &rcMini_};
        for (int k = 0; k < 5; ++k) {
            TOOLINFOW ti{};
            ti.cbSize = sizeof ti;
            ti.hwnd = hwnd_;
            ti.uId = static_cast<UINT_PTR>(k + 1);
            ti.rect = *rects[k];
            SendMessageW(tip_, TTM_NEWTOOLRECTW, 0, reinterpret_cast<LPARAM>(&ti));
        }
    }
}

void MainWindow::LayoutAll() {
    LayoutTitleBar();
    if (!left_ || !right_) return;
    const bool mini = SettingsService::Get().miniMode;
    left_->SetMiniCloseVisible(mini && !dual_);
    right_->SetMiniCloseVisible(mini && dual_);
    RECT ar = PaneArea();
    if (!dual_) {
        MoveWindow(left_->hwnd(), ar.left, ar.top, ui::RcW(ar), ui::RcH(ar), TRUE);
    } else {
        RECT sp = SplitterRect();
        MoveWindow(left_->hwnd(), ar.left, ar.top, sp.left - ar.left, ui::RcH(ar), TRUE);
        MoveWindow(right_->hwnd(), sp.right, ar.top, ar.right - sp.right, ui::RcH(ar), TRUE);
    }
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void MainWindow::SetDual(bool enabled) {
    dual_ = enabled;
    LayoutAll();
    right_->SetPaneVisible(enabled);
    if (enabled) {
        SetActive(right_.get());
        right_->FocusFiles();
    } else if (active_ == right_.get()) {
        SetActive(left_.get());
        left_->FocusFiles();
    }
    InvalidateTitle();
}

void MainWindow::ApplyTheme() {
    ui::ApplyWindowTheme(hwnd_);
    if (left_) left_->ApplyTheme();
    if (right_) right_->ApplyTheme();
    if (tip_) {
        const wchar_t* const* tips = SettingsService::Get().state.language == UiLanguage::English ? kEnglishTitleTips : kKoreanTitleTips;
        for (int i = 0; i < 5; ++i) {
            TOOLINFOW ti{};
            ti.cbSize = sizeof ti;
            ti.uFlags = TTF_SUBCLASS;
            ti.hwnd = hwnd_;
            ti.uId = static_cast<UINT_PTR>(i + 1);
            ti.lpszText = const_cast<LPWSTR>(tips[i]);
            SendMessageW(tip_, TTM_UPDATETIPTEXTW, 0, reinterpret_cast<LPARAM>(&ti));
        }
    }
    RedrawWindow(hwnd_, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
}

void MainWindow::SetActive(PaneView* pane) {
    if (pane == right_.get() && !dual_) return;
    active_ = pane;
    left_->SetActive(pane == left_.get());
    right_->SetActive(pane == right_.get());
    pane->FocusFiles();
}

void MainWindow::ToggleBookmarkBar() {
    AppSettings& st = SettingsService::Get().state;
    st.showBookmarkBar = !st.showBookmarkBar;
    left_->OnBookmarkBarToggled();
    right_->OnBookmarkBarToggled();
    std::wstring err;
    if (!SettingsService::Get().Save(&err)) ui::ShowError(hwnd_, L"설정을 저장하지 못했습니다: " + err);
}

void MainWindow::OpenSettings() {
    auto tab = ActivePane()->SelectedTab();
    if (SettingsDialog(hwnd_, tab ? tab->Mode() : ViewMode::LargeIcons)) {
        ApplyMiniAlwaysOnTop();
        ApplyTheme();
        left_->ApplyDpi();    // 아이콘 여백 및 테마가 바뀌었으므로 배치를 다시 계산
        right_->ApplyDpi();
        LayoutAll();
    }
    ActivePane()->FocusFiles();
}

PaneView* MainWindow::PaneFromWindow(HWND window) const {
    if (!window) return nullptr;
    for (PaneView* pane : {left_.get(), right_.get()})
        if (pane && (window == pane->hwnd() || IsChild(pane->hwnd(), window))) return pane;
    return nullptr;
}

// ======================= 제목 표시줄 =======================

MainWindow::TitleHit MainWindow::HitTitle(int x, int y) const {
    if (!ui::PtIn(rcTitle_, x, y)) return TitleHit::None;
    if (ui::PtIn(rcMini_, x, y)) return TitleHit::Mini;
    if (ui::PtIn(rcClose_, x, y)) return TitleHit::Close;
    if (ui::PtIn(rcMax_, x, y)) return TitleHit::Max;
    if (ui::PtIn(rcMin_, x, y)) return TitleHit::Min;
    if (ui::PtIn(rcMode_, x, y)) return TitleHit::Mode;
    if (ui::PtIn(rcDual_, x, y)) return TitleHit::Dual;
    if (ui::PtIn(rcSettings_, x, y)) return TitleHit::Settings;
    if (ui::PtIn(rcMenu_, x, y)) return TitleHit::Menu;
    return TitleHit::Caption;   // 나머지는 창을 끌어 옮기는 빈 공간
}

void MainWindow::InvalidateTitle() {
    if (hwnd_) InvalidateRect(hwnd_, &rcTitle_, FALSE);
}

void MainWindow::SetTitleHot(TitleHit hit) {
    if (hit == TitleHit::Caption) hit = TitleHit::None;
    if (hit == hotTitle_) return;
    hotTitle_ = hit;
    InvalidateTitle();
}

void MainWindow::PaintTitleBar(HDC wdc) {
    const int W = ui::RcW(rcTitle_), H = ui::RcH(rcTitle_);
    if (W <= 0 || H <= 0) return;
    HDC dc = CreateCompatibleDC(wdc);
    HBITMAP bmp = CreateCompatibleBitmap(wdc, W, H);
    HGDIOBJ oldBmp = SelectObject(dc, bmp);
    SetBkMode(dc, TRANSPARENT);
    ui::FillRectColor(dc, rcTitle_, ui::kStripBg);

    auto paintBtn = [&](const RECT& rc, TitleHit id, bool on) {
        const bool hot = hotTitle_ == id, pressed = pressedTitle_ == id && hot;
        if (pressed) ui::FillRectColor(dc, rc, ui::kPressed);
        else if (hot) ui::FillRectColor(dc, rc, ui::kHover);
        else if (on) ui::FillRectColor(dc, rc, ui::kSelectFill);
    };

    // 아이콘은 버튼 중앙의 정사각형 기준으로 그린다(버튼 자체는 창 버튼과 같은 크기)
    auto iconBox = [&](const RECT& rc) {
        const int sz = ui::S(kIconBtnDip), cx = (rc.left + rc.right) / 2, cy = (rc.top + rc.bottom) / 2;
        return RECT{cx - sz / 2, cy - sz / 2, cx - sz / 2 + sz, cy - sz / 2 + sz};
    };

    // 왼쪽: 메뉴 아이콘과 제목
    if (!SettingsService::Get().miniMode) {
        paintBtn(rcMenu_, TitleHit::Menu, false);
        DrawMenuIcon(dc, rcMenu_, ui::kText);
        ui::FillRectColor(dc, rcSep_, ui::kBorder);   // 버튼과 제목 사이 세로줄
        RECT title{rcSep_.right + ui::S(8), 0, rcMin_.left - ui::S(8), H};
        if (title.right > title.left) ui::DrawTextIn(dc, L"1P FileTab", title, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, ui::kTextDim, ui::font);

        // 설정 / 좌우 분할 / 보기 모드
        paintBtn(rcSettings_, TitleHit::Settings, false);
        DrawGearIcon(dc, iconBox(rcSettings_), ui::kText);
        paintBtn(rcDual_, TitleHit::Dual, dual_);
        DrawSplitIcon(dc, iconBox(rcDual_), ui::kText);
        paintBtn(rcMode_, TitleHit::Mode, false);
        DrawViewIcon(dc, iconBox(rcMode_), ui::kText);

        // 오른쪽 끝: 창 버튼
        const bool zoomed = IsZoomed(hwnd_) != FALSE;
        paintBtn(rcMin_, TitleHit::Min, false);
        DrawCaptionGlyph(dc, rcMin_, 0, zoomed, ui::kText);
        paintBtn(rcMax_, TitleHit::Max, false);
        DrawCaptionGlyph(dc, rcMax_, 1, zoomed, ui::kText);
        if (hotTitle_ == TitleHit::Close) {
            ui::FillRectColor(dc, rcClose_, pressedTitle_ == TitleHit::Close ? RGB(0xB7, 0x0F, 0x1E) : RGB(0xE8, 0x11, 0x23));
            DrawCaptionGlyph(dc, rcClose_, 2, zoomed, RGB(255, 255, 255));
        } else {
            DrawCaptionGlyph(dc, rcClose_, 2, zoomed, ui::kText);
        }

    }
    paintBtn(rcMini_, TitleHit::Mini, SettingsService::Get().miniMode);
    RECT box = rcMini_;
    InflateRect(&box, -ui::S(5), -ui::S(6));
    ui::FrameRectColor(dc, box, ui::kText);
    RECT inset{box.left + ui::S(2), box.bottom - ui::S(7), box.left + ui::S(9), box.bottom - ui::S(2)};
    ui::FillRectColor(dc, inset, ui::kText);
    BitBlt(wdc, rcTitle_.left, rcTitle_.top, W, H, dc, 0, 0, SRCCOPY);
    SelectObject(dc, oldBmp);
    DeleteObject(bmp);
    DeleteDC(dc);
}

void MainWindow::ApplyViewMode(int index) {
    if (auto tab = ActivePane()->SelectedTab(); tab && index >= 0) tab->SetMode(ClampViewMode(index));
    ActivePane()->FocusFiles();
}

static HMENU BuildViewModeMenu(ViewMode mode) {
    HMENU view = CreatePopupMenu();
    AppendLocalizedMenuW(view, MF_STRING, kMnViewDetails, L"자세히");
    AppendLocalizedMenuW(view, MF_STRING, kMnViewLarge, L"큰 아이콘");
    AppendLocalizedMenuW(view, MF_STRING, kMnViewMedium, L"보통 아이콘");
    CheckMenuRadioItem(view, kMnViewDetails, kMnViewMedium, kMnViewDetails + static_cast<UINT>(mode), MF_BYCOMMAND);
    return view;
}

void MainWindow::ShowViewModeMenu() {
    auto tab = ActivePane()->SelectedTab();
    HMENU menu = BuildViewModeMenu(tab ? tab->Mode() : ViewMode::Details);
    POINT pt{rcMode_.left, rcMode_.bottom};
    ClientToScreen(hwnd_, &pt);
    UINT cmd = static_cast<UINT>(TrackPopupMenuEx(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_LEFTALIGN | TPM_TOPALIGN, pt.x, pt.y, hwnd_, nullptr));
    DestroyMenu(menu);
    if (cmd >= kMnViewDetails && cmd <= kMnViewMedium) ApplyViewMode(static_cast<int>(cmd - kMnViewDetails));
}

void MainWindow::ShowMainMenu() {
    auto tab = ActivePane()->SelectedTab();
    HMENU menu = CreatePopupMenu();
    AppendLocalizedMenuW(menu, MF_STRING, kMnNewTab, L"새 탭\tCtrl+T");
    AppendLocalizedMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(BuildViewModeMenu(tab ? tab->Mode() : ViewMode::Details)), L"보기 모드");
    AppendLocalizedMenuW(menu, MF_STRING | (SettingsService::Get().state.showBookmarkBar ? MF_CHECKED : 0), kMnBookmarkBar, L"북마크바 표시");
    AppendMenuW(menu, MF_STRING, kMnMini, SettingsService::Get().state.language == UiLanguage::English ? L"Mini mode" : L"미니모드");
    AppendLocalizedMenuW(menu, MF_STRING, kMnSettings, L"설정");
    AppendLocalizedMenuW(menu, MF_STRING, kMnFind, L"찾기\tCtrl+F");
    AppendLocalizedMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendLocalizedMenuW(menu, MF_STRING, kMnExit, L"종료");
    POINT pt{rcMenu_.left, rcMenu_.bottom};
    ClientToScreen(hwnd_, &pt);
    UINT cmd = static_cast<UINT>(TrackPopupMenuEx(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_LEFTALIGN | TPM_TOPALIGN, pt.x, pt.y, hwnd_, nullptr));
    DestroyMenu(menu);   // 하위 메뉴도 함께 삭제된다
    switch (cmd) {
        case kMnNewTab:
            ActivePane()->NewTab();
            ActivePane()->FocusFiles();
            break;
        case kMnViewDetails:
        case kMnViewLarge:
        case kMnViewMedium: ApplyViewMode(static_cast<int>(cmd - kMnViewDetails)); break;
        case kMnBookmarkBar: ToggleBookmarkBar(); break;
        case kMnMini: ToggleMini(); break;
        case kMnSettings: OpenSettings(); break;
        case kMnFind: ActivePane()->OpenFind(); break;
        case kMnExit: PostMessageW(hwnd_, WM_CLOSE, 0, 0); break;
        default: break;
    }
}

void MainWindow::ExecuteTitleButton(TitleHit hit) {
    switch (hit) {
        case TitleHit::Mini: ToggleMini(); break;
        case TitleHit::Menu: ShowMainMenu(); break;
        case TitleHit::Settings: OpenSettings(); break;
        case TitleHit::Dual: SetDual(!dual_); break;
        case TitleHit::Mode: ShowViewModeMenu(); break;
        case TitleHit::Min: ShowWindow(hwnd_, SW_MINIMIZE); break;
        case TitleHit::Max: ShowWindow(hwnd_, IsZoomed(hwnd_) ? SW_RESTORE : SW_MAXIMIZE); break;
        case TitleHit::Close: PostMessageW(hwnd_, WM_CLOSE, 0, 0); break;
        default: break;
    }
}

// ======================= 파일 작업 =======================

void MainWindow::RunAction(PaneView* pane, FileAction action) {
    if (busy_ || !pane) return;
    // 동작 시작 시점의 원본·대상을 먼저 확보한다(이후 포커스·이동이 바뀌어도 대상이 바뀌지 않는다).
    auto selected = pane->SelectedEntries();
    auto tab = pane->SelectedTab();
    const std::wstring destination = tab ? tab->Path() : std::wstring();
    std::vector<std::wstring> paths = pane->SelectedPaths();

    if (action == FileAction::Open) {
        pane->OpenSelected();
        return;
    }
    if (action == FileAction::Copy || action == FileAction::Cut) {
        if (!paths.empty()) CopyFilesToClipboard(hwnd_, paths, action == FileAction::Cut);
        return;
    }
    std::wstring newName;
    if (action == FileAction::Paste) {
        if (destination.empty() || path::IsThisPc(destination) || !ClipboardHasFiles()) return;
        paths = ReadClipboardFiles(hwnd_);
        if (paths.empty()) return;
    } else if (action == FileAction::Delete || action == FileAction::PermanentDelete) {
        if (paths.empty() || path::IsThisPc(destination)) return;
        std::wstring preview;
        for (size_t i = 0; i < selected.size() && i < 5; ++i) preview += (i ? L"\n" : L"") + selected[i].name;
        std::wstring count = FormatThousands(static_cast<int64_t>(paths.size()));
        std::wstring text;
        const wchar_t* title;
        if (action == FileAction::PermanentDelete) {
            text = L"선택한 " + count + L"개 항목을 완전히 삭제하시겠습니까?\n\n" + preview +
                   L"\n\n이 작업은 휴지통을 거치지 않고 영구적으로 삭제되며 되돌릴 수 없습니다.";
            title = L"영구 삭제 확인";
        } else {
            text = L"선택한 " + count + L"개 항목을 삭제하시겠습니까?\n\n" + preview + L"\n\n휴지통을 우선 사용합니다. 사용할 수 없는 위치는 Windows에서 추가 확인합니다.";
            title = L"삭제 확인";
        }
        if (ShowLocalizedMessageBoxW(hwnd_, text.c_str(), title, MB_YESNOCANCEL | MB_ICONWARNING | MB_DEFBUTTON1) != IDYES) {
            if (active_) active_->FocusFiles();
            return;
        }
        postDeletePane_ = active_;
        postDeleteTargetName_ = active_ ? active_->NextSurvivingNameAfterDelete() : std::wstring{};
    } else if (action == FileAction::Rename) {
        if (selected.size() != 1 || path::IsThisPc(destination)) return;
        pane->BeginRename();
        return;
    }

    busy_ = true;
    switch (action) {
        case FileAction::Paste: if (ClipboardFilesAreCut(hwnd_)) RunMove(paths, destination, hwnd_); else RunCopy(paths, destination, hwnd_); break;
        case FileAction::Delete: RunDelete(paths, hwnd_, true); break;
        case FileAction::PermanentDelete: RunDelete(paths, hwnd_, false); break;
        case FileAction::Rename: RunRename(paths[0], newName, hwnd_); break;
        default: busy_ = false; break;
    }
}

void MainWindow::OnOperationDone(OpResult* raw) {
    std::unique_ptr<OpResult> result(raw);
    busy_ = false;
    if (!result->ok && !result->error.empty()) ui::ShowError(hwnd_, result->error, L"파일 작업 실패");

    PaneView* renamePane = postRenamePane_;
    std::wstring renameTarget = std::move(postRenameTargetName_);
    postRenamePane_ = nullptr;
    postRenameTargetName_.clear();

    if (renamePane && !renameTarget.empty() && result->ok) {
        renamePane->RefreshAndSelect(renameTarget);
        if (dual_) {
            PaneView* other = (renamePane == left_.get()) ? right_.get() : left_.get();
            if (other) other->Refresh();
        }
        postDeletePane_ = nullptr;
        postDeleteTargetName_.clear();
        return;
    }

    RefreshVisible();
    if (postDeletePane_ && !postDeleteTargetName_.empty()) {
        postDeletePane_->SelectAfterRefresh(postDeleteTargetName_);
    }
    postDeletePane_ = nullptr;
    postDeleteTargetName_.clear();
    if (active_) active_->FocusFiles();
}

void MainWindow::RefreshVisible() {
    left_->Refresh();
    if (dual_) right_->Refresh();
}

// ======================= 종료 / 저장 =======================

void MainWindow::ApplyMiniAlwaysOnTop() {
    const auto& settings = SettingsService::Get();
    const bool topmost = settings.miniMode && settings.state.miniAlwaysOnTop;
    const bool currentlyTopmost = (GetWindowLongPtrW(hwnd_, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
    if (topmost != currentlyTopmost) {
        SetWindowPos(hwnd_, topmost ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
}

void MainWindow::ToggleMini() {
    auto& service = SettingsService::Get();
    SaveState();
    const auto& st = service.state;
    if (IsZoomed(hwnd_)) ShowWindow(hwnd_, SW_RESTORE);
    const bool mini = service.miniMode = !service.miniMode;
    ApplyMiniAlwaysOnTop();
    const auto normalWidth = dual_ ? st.dualWindowWidth : st.windowWidth;
    const double w = mini ? st.miniWindowWidth.value_or(kMiniWidthDip) : normalWidth.value_or(800);
    const double h = mini ? st.miniWindowHeight.value_or(kMiniHeightDip) : st.windowHeight.value_or(600);
    MONITORINFO monitor{sizeof(MONITORINFO)};
    GetMonitorInfoW(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &monitor);
    const RECT area = monitor.rcWork;
    RECT rc{};
    GetWindowRect(hwnd_, &rc);
    const int width = std::max(ui::S(mini ? kMiniWidthDip : kMinWidthDip), std::min(ui::RcW(area), ui::S(static_cast<int>(w + 0.5))));
    const int height = std::max(ui::S(mini ? kMiniHeightDip : kMinHeightDip), std::min(ui::RcH(area), ui::S(static_cast<int>(h + 0.5))));
    SetWindowPos(hwnd_, nullptr, std::max(area.left, std::min(rc.left, area.right - width)),
                 std::max(area.top, std::min(rc.top, area.bottom - height)), width, height, SWP_NOZORDER | SWP_NOACTIVATE);
    if (!mini && st.isMaximized) ShowWindow(hwnd_, SW_MAXIMIZE);
    left_->ApplyDpi();
    right_->ApplyDpi();
    LayoutAll();
    ActivePane()->FocusFiles();
}

void MainWindow::SaveState() {
    AppSettings& s = SettingsService::Get().state;
    s.left = left_->Capture();
    s.right = right_->Capture();
    s.dualPane = dual_;
    WINDOWPLACEMENT wp{};
    wp.length = sizeof wp;
    if (GetWindowPlacement(hwnd_, &wp)) {
        const double width = (wp.rcNormalPosition.right - wp.rcNormalPosition.left) * 96.0 / ui::dpi;
        const double height = (wp.rcNormalPosition.bottom - wp.rcNormalPosition.top) * 96.0 / ui::dpi;
        if (!SettingsService::Get().miniMode) {
            s.isMaximized = wp.showCmd == SW_SHOWMAXIMIZED;
            s.windowHeight = height;
            if (dual_) s.dualWindowWidth = width;
            else s.windowWidth = width;
        } else {
            s.miniWindowWidth = width;
            s.miniWindowHeight = height;
        }
    }
    if (dual_) {
        RECT ar = PaneArea();
        RECT split = SplitterRect();
        const int avail = ui::RcW(ar) - ui::S(4);
        if (avail > 0) {
            leftFrac_ = std::clamp(static_cast<double>(split.left - ar.left) / avail, 0.05, 0.95);
        }
        s.leftPaneWidth = leftFrac_ * 1000.0;
        s.rightPaneWidth = (1.0 - leftFrac_) * 1000.0;
    }
    std::wstring error;
    if (!SettingsService::Get().Save(&error)) ui::ShowError(hwnd_, L"설정을 저장하지 못했습니다: " + error);
}

bool MainWindow::OnClose() {
    if (busy_) {
        ShowLocalizedMessageBoxW(hwnd_, L"진행 중인 파일 작업을 완료하거나 취소한 뒤 종료하세요.", L"종료 확인", MB_OK | MB_ICONWARNING);
        return false;
    }
    SaveState();
    left_->Dispose();
    right_->Dispose();
    return true;
}

// ======================= 키보드 =======================

bool MainWindow::PreTranslate(const MSG& m) {
    if (m.message != WM_KEYDOWN && m.message != WM_SYSKEYDOWN) return false;
    if (!hwnd_ || (m.hwnd != hwnd_ && !IsChild(hwnd_, m.hwnd))) return false;   // 대화상자 등 다른 창의 키는 건드리지 않는다
    if ((left_ && left_->IsRenaming()) || (right_ && right_->IsRenaming())) return false;
    if (m.message == WM_KEYDOWN && ((left_ && left_->HandleFindKey(m.wParam)) || (right_ && right_->HandleFindKey(m.wParam)))) return true;
    return HandleKey(m.wParam);
}

bool MainWindow::HandleKey(WPARAM key) {
    const bool ctrl = GetKeyState(VK_CONTROL) < 0, alt = GetKeyState(VK_MENU) < 0, shift = GetKeyState(VK_SHIFT) < 0;
    const bool none = !ctrl && !alt && !shift;
    PaneView* pane = ActivePane();
    auto tab = pane->SelectedTab();

    auto matches = [&](const std::string& id, const std::wstring& defShortcut) {
        if (IsFixedShortcutKey(static_cast<unsigned int>(key), ctrl, alt, shift))
            return MatchShortcut(defShortcut, static_cast<unsigned int>(key), ctrl, alt, shift);
        std::wstring sc = defShortcut;
        for (const auto& item : SettingsService::Get().state.shortcuts) {
            if (item.id == id) return MatchShortcut(item.shortcut, static_cast<unsigned int>(key), ctrl, alt, shift) ||
                MatchShortcut(item.shortcut2, static_cast<unsigned int>(key), ctrl, alt, shift);
        }
        return MatchShortcut(sc, static_cast<unsigned int>(key), ctrl, alt, shift);
    };

    if (matches("dual_pane", L"F6")) {
        SetDual(!dual_);
        return true;
    }
    if (matches("new_tab", L"Ctrl+T")) {
        pane->NewTab();
        return true;
    }
    if (matches("close_tab", L"Ctrl+W")) {
        pane->CloseSelectedTab();
        return true;
    }
    if (matches("address", L"F4")) {
        pane->EditAddress();
        return true;
    }
    if (matches("find", L"Ctrl+F")) {
        // 포커스가 있는 패널의 찾기 상자를 연다. 이미 열려 있으면 닫는다.
        PaneView* fp = PaneFromWindow(GetFocus());
        if (!fp || (fp == right_.get() && !dual_)) fp = pane;
        fp->ToggleFind();
        return true;
    }
    if (key == VK_ESCAPE && none) {
        // 주소 입력 중의 Esc 는 건드리지 않고, 찾기 상자나 파일 목록에 포커스가 있을 때만 찾기 상자를 닫는다.
        PaneView* fp = PaneFromWindow(GetFocus());
        if (fp && fp->IsFindVisible() && (fp->IsFindFocused() || fp->IsFileViewFocused())) {
            fp->CloseFind();
            return true;
        }
    }
    
    if (alt && !ctrl && !shift && (key == VK_NEXT || key == VK_PRIOR)) {
        pane->SelectNextTab(key == VK_NEXT ? 1 : -1);
        return true;
    }
    if (!ctrl && !alt && key == VK_TAB) {
        PaneView* focusedPane = PaneFromWindow(GetFocus());
        if (focusedPane && focusedPane->HandleTabKey()) return true;
    }
    if (matches("switch_pane", L"Tab")) {
        if (dual_) {
            PaneView* cur = PaneFromWindow(GetFocus());
            if (!cur) cur = ActivePane();
            PaneView* next = (cur == right_.get()) ? left_.get() : right_.get();
            SetActive(next);
        }
        return true;
    }
    if (ctrl && !alt && key == VK_TAB) { pane->SelectNextTab(shift ? -1 : 1); return true; }
    if (matches("back", L"Alt+Left")) {
        if (tab) tab->Back();
        return true;
    }
    if (matches("forward", L"Alt+Right")) {
        if (tab) tab->Forward();
        return true;
    }
    if ((key != VK_BACK || left_->IsFileViewFocused() || right_->IsFileViewFocused()) && matches("parent", L"Alt+Up")) {
        pane->Up();
        return true;
    }
    if (MatchShortcut(L"F5", static_cast<unsigned int>(key), ctrl, alt, shift)) {
        pane->Refresh();
        return true;
    }
    if (matches("bookmark_bar", L"Ctrl+Shift+D")) {
        ToggleBookmarkBar();
        return true;
    }
    if (matches("bookmark", L"Ctrl+D")) {
        pane->AddCurrentBookmark();
        return true;
    }

    // 아래 키는 파일 목록이 포커스를 가진 때만 처리한다(주소 입력 칸의 글 편집 등을 방해하지 않기 위함).
    if (!(left_->IsFileViewFocused() || right_->IsFileViewFocused())) return false;
    if (key == VK_RETURN && alt && !ctrl && !shift) {
        auto paths = pane->SelectedPaths();
        if (paths.size() == 1) { SHELLEXECUTEINFOW sei{}; sei.cbSize = sizeof(sei); sei.fMask = SEE_MASK_INVOKEIDLIST; sei.hwnd = hwnd_; sei.lpVerb = L"properties"; sei.lpFile = paths[0].c_str(); sei.nShow = SW_SHOWNORMAL; ShellExecuteExW(&sei); }
        return true;
    }
    FileAction action;
    if (MatchShortcut(L"Ctrl+C", static_cast<unsigned int>(key), ctrl, alt, shift)) action = FileAction::Copy;
    else if (MatchShortcut(L"Ctrl+X", static_cast<unsigned int>(key), ctrl, alt, shift)) action = FileAction::Cut;
    else if (MatchShortcut(L"Ctrl+V", static_cast<unsigned int>(key), ctrl, alt, shift)) action = FileAction::Paste;
    else if (MatchShortcut(L"Del", static_cast<unsigned int>(key), ctrl, alt, shift)) action = FileAction::Delete;
    else if (MatchShortcut(L"Shift+Del", static_cast<unsigned int>(key), ctrl, alt, shift)) action = FileAction::PermanentDelete;
    else if (MatchShortcut(L"F2", static_cast<unsigned int>(key), ctrl, alt, shift)) action = FileAction::Rename;
    else if (key == VK_RETURN && none) action = FileAction::Open;
    else return false;
    RunAction(pane, action);
    return true;
}

// ======================= 창 프로시저 =======================

LRESULT MainWindow::HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE: CreateChildren(); return 0;
        case WM_NCCALCSIZE:
            if (wParam) {
                // 제목 표시줄을 직접 그리므로 위쪽 비클라이언트 영역(캡션)만 없애고 좌우·아래 크기 조절 테두리는 그대로 둔다.
                auto* params = reinterpret_cast<NCCALCSIZE_PARAMS*>(lParam);
                const LONG origTop = params->rgrc[0].top;
                LRESULT r = DefWindowProcW(hwnd_, msg, wParam, lParam);
                if (r != 0) return r;
                params->rgrc[0].top = origTop;
                if (IsZoomed(hwnd_)) {   // 최대화하면 창이 화면 밖으로 프레임 두께만큼 나가 있으므로 그만큼 내린다
                    const UINT d = GetDpiForWindow(hwnd_);
                    params->rgrc[0].top += GetSystemMetricsForDpi(SM_CYFRAME, d) + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, d);
                }
                return 0;
            }
            break;
        case WM_NCHITTEST: {
            LRESULT hit = DefWindowProcW(hwnd_, msg, wParam, lParam);
            if (hit != HTCLIENT) return hit;
            POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            ScreenToClient(hwnd_, &pt);
            if (!IsZoomed(hwnd_)) {   // 위쪽 크기 조절 테두리
                RECT cr{};
                GetClientRect(hwnd_, &cr);
                const int rb = ui::S(5);
                if (pt.y < rb) {
                    if (pt.x < rb) return HTTOPLEFT;
                    if (pt.x >= cr.right - rb) return HTTOPRIGHT;
                    return HTTOP;
                }
            }
            switch (HitTitle(pt.x, pt.y)) {
                case TitleHit::Min: return HTMINBUTTON;
                case TitleHit::Max: return HTMAXBUTTON;   // Windows 11 스냅 레이아웃도 이 값으로 동작한다
                case TitleHit::Close: return HTCLOSE;
                case TitleHit::Caption: return HTCAPTION;
                default: return HTCLIENT;
            }
        }
        case WM_NCMOUSEMOVE: {
            TitleHit h = TitleHit::None;
            if (wParam == HTMINBUTTON) h = TitleHit::Min;
            else if (wParam == HTMAXBUTTON) h = TitleHit::Max;
            else if (wParam == HTCLOSE) h = TitleHit::Close;
            SetTitleHot(h);
            if (!trackNcLeave_) {
                TRACKMOUSEEVENT t{sizeof t, TME_LEAVE | TME_NONCLIENT, hwnd_, 0};
                TrackMouseEvent(&t);
                trackNcLeave_ = true;
            }
            break;
        }
        case WM_NCMOUSELEAVE:
            trackNcLeave_ = false;
            if (pressedTitle_ == TitleHit::None) SetTitleHot(TitleHit::None);
            return 0;
        case WM_NCLBUTTONDOWN:
            if (wParam == HTMINBUTTON || wParam == HTMAXBUTTON || wParam == HTCLOSE) {
                pressedTitle_ = wParam == HTMINBUTTON ? TitleHit::Min : wParam == HTMAXBUTTON ? TitleHit::Max : TitleHit::Close;
                SetCapture(hwnd_);   // 이후 마우스 메시지는 클라이언트 좌표로 도착한다
                InvalidateTitle();
                return 0;
            }
            break;
        case WM_NCLBUTTONDBLCLK:
        case WM_NCLBUTTONUP:
        case WM_NCRBUTTONUP:
            if (wParam == HTMINBUTTON || wParam == HTMAXBUTTON || wParam == HTCLOSE) return 0;
            break;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(hwnd_, &ps);
            PaintTitleBar(dc);
            EndPaint(hwnd_, &ps);
            return 0;
        }
        case WM_ERASEBKGND: {
            HDC dc = reinterpret_cast<HDC>(wParam);
            RECT cr{};
            GetClientRect(hwnd_, &cr);
            ui::FillRectColor(dc, cr, ui::kWindowBg);
            ui::FillRectColor(dc, rcTitle_, ui::kStripBg);
            return 1;
        }
        case WM_SIZE:
            if (wParam != SIZE_MINIMIZED) LayoutAll();
            return 0;
        case WM_GETMINMAXINFO: {
            auto* info = reinterpret_cast<MINMAXINFO*>(lParam);
            info->ptMinTrackSize.x = ui::S(SettingsService::Get().miniMode ? kMiniWidthDip : kMinWidthDip);
            info->ptMinTrackSize.y = ui::S(SettingsService::Get().miniMode ? kMiniHeightDip : kMinHeightDip);
            return 0;
        }
        case WM_DPICHANGED: {
            ui::SetDpi(HIWORD(wParam));
            if (left_) left_->ApplyDpi();
            if (right_) right_->ApplyDpi();
            const RECT* r = reinterpret_cast<const RECT*>(lParam);
            SetWindowPos(hwnd_, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
            LayoutAll();
            return 0;
        }
        case WM_LBUTTONDOWN: {
            const int x = GET_X_LPARAM(lParam), y = GET_Y_LPARAM(lParam);
            if (dual_ && ui::PtIn(SplitterRect(), x, y)) {
                draggingSplitter_ = true;
                SetCapture(hwnd_);
                return 0;
            }
            TitleHit h = HitTitle(x, y);
            if (h != TitleHit::None && h != TitleHit::Caption) {
                pressedTitle_ = h;
                SetCapture(hwnd_);
                InvalidateTitle();
            }
            return 0;
        }
        case WM_MOUSEMOVE: {
            const int x = GET_X_LPARAM(lParam), y = GET_Y_LPARAM(lParam);
            if (draggingSplitter_) {
                RECT ar = PaneArea();
                const int split = ui::S(4), avail = ui::RcW(ar) - split;
                if (avail > 0) {
                    const int minW = ui::S(300);
                    int lw = x - ar.left - split / 2;
                    lw = avail < 2 * minW ? avail / 2 : std::clamp(lw, minW, avail - minW);
                    leftFrac_ = static_cast<double>(lw) / avail;
                    LayoutAll();
                }
                return 0;
            }
            if (!trackLeave_) {
                TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, hwnd_, 0};
                TrackMouseEvent(&t);
                trackLeave_ = true;
            }
            SetTitleHot(HitTitle(x, y));
            return 0;
        }
        case WM_MOUSELEAVE:
            trackLeave_ = false;
            if (pressedTitle_ == TitleHit::None) SetTitleHot(TitleHit::None);
            return 0;
        case WM_LBUTTONUP: {
            if (draggingSplitter_) {
                draggingSplitter_ = false;
                ReleaseCapture();
                SaveState();
                return 0;
            }
            if (pressedTitle_ != TitleHit::None) {
                const TitleHit pressed = pressedTitle_;
                pressedTitle_ = TitleHit::None;
                if (GetCapture() == hwnd_) ReleaseCapture();
                const bool inside = HitTitle(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)) == pressed;
                SetTitleHot(inside ? pressed : TitleHit::None);
                InvalidateTitle();
                if (inside) {
                    ExecuteTitleButton(pressed);
                    // 메뉴·대화상자가 닫힌 뒤 마우스 위치에 맞게 강조를 다시 정한다
                    POINT p;
                    GetCursorPos(&p);
                    ScreenToClient(hwnd_, &p);
                    if (hwnd_) SetTitleHot(HitTitle(p.x, p.y));
                }
            }
            return 0;
        }
        case WM_CAPTURECHANGED:
            if (reinterpret_cast<HWND>(lParam) != hwnd_) {
                if (draggingSplitter_) {
                    draggingSplitter_ = false;
                    SaveState();
                }
                if (pressedTitle_ != TitleHit::None) {
                    pressedTitle_ = TitleHit::None;
                    InvalidateTitle();
                }
            }
            return 0;
        case WM_SETCURSOR:
            if (LOWORD(lParam) == HTCLIENT && dual_) {
                POINT p;
                GetCursorPos(&p);
                ScreenToClient(hwnd_, &p);
                if (draggingSplitter_ || ui::PtIn(SplitterRect(), p.x, p.y)) {
                    SetCursor(LoadCursorW(nullptr, IDC_SIZEWE));
                    return TRUE;
                }
            }
            break;
        case WM_APPCOMMAND: {   // 마우스 뒤로/앞으로 버튼(DefWindowProc 이 WM_XBUTTON 을 변환해서 보낸다)
            const int cmd = GET_APPCOMMAND_LPARAM(lParam);
            if (cmd == APPCOMMAND_BROWSER_BACKWARD || cmd == APPCOMMAND_BROWSER_FORWARD) {
                POINT p;
                GetCursorPos(&p);
                PaneView* pane = PaneFromWindow(WindowFromPoint(p));
                if (!pane || (pane == right_.get() && !dual_)) pane = ActivePane();
                if (auto tab = pane->SelectedTab()) {
                    if (cmd == APPCOMMAND_BROWSER_BACKWARD) tab->Back();
                    else tab->Forward();
                }
                return TRUE;
            }
            break;
        }
        case WM_FT_DIRREAD: DispatchDirResult(reinterpret_cast<DirResult*>(lParam)); return 0;
        case WM_FT_FSCHANGE: {
            PaneView* pane = PaneFromWindow(reinterpret_cast<HWND>(lParam));
            if (pane) pane->OnFsChange(static_cast<uintptr_t>(wParam));
            return 0;
        }
        case WM_FT_IMAGES:
            ImageService::Get().AckNotify();
            if (!imageTimer_) imageTimer_ = SetTimer(hwnd_, kImageTimer, 40, nullptr);   // 완료 알림을 묶어서 한 번에 다시 그린다
            return 0;
        case WM_TIMER:
            if (wParam == kImageTimer) {
                KillTimer(hwnd_, kImageTimer);
                imageTimer_ = 0;
                if (left_) left_->RepaintFiles();
                if (right_ && dual_) right_->RepaintFiles();
                return 0;
            }
            break;
        case WM_FT_OPDONE: OnOperationDone(reinterpret_cast<OpResult*>(lParam)); return 0;
        case WM_ACTIVATE: {
            const int state = LOWORD(wParam);
            if (state == WA_INACTIVE) {
                HWND focused = GetFocus();
                if (focused && (focused == hwnd_ || IsChild(hwnd_, focused))) {
                    lastFocus_ = focused;
                }
            } else if (state == WA_ACTIVE) {
                if (lastFocus_ && IsWindow(lastFocus_) && IsWindowVisible(lastFocus_) && IsWindowEnabled(lastFocus_)) {
                    SetFocus(lastFocus_);
                } else if (active_) {
                    active_->FocusFiles();
                }
            }
            return 0;
        }
        case WM_CLOSE:
            if (OnClose()) DestroyWindow(hwnd_);
            return 0;
        case WM_DESTROY: PostQuitMessage(0); return 0;
        default: break;
    }
    return DefWindowProcW(hwnd_, msg, wParam, lParam);
}

}  // namespace ft
