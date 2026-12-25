#include "Dialogs.h"

#include <commdlg.h>
#pragma comment(lib, "comdlg32.lib")

#include <algorithm>

#include "FsServices.h"
#include "MainWindow.h"
#include "SettingsService.h"

namespace ft {

namespace {

const wchar_t* kDlgClass = L"1PFileTabDialog";
enum : int {
    kIdEdit1 = 101, kIdEdit2 = 102, kIdList = 103, kIdAdd = 104, kIdEdit = 105,
    kIdRemove = 106, kIdUp = 107, kIdDown = 108, kIdCategoryVisual = 109,
    kIdChkDarkMode = 110, kIdCategoryShortcuts = 111,
    kIdShortcutList = 112, kIdBtnChangeShortcut = 113, kIdBtnResetShortcut = 114,
    kIdCategoryFont = 129, kIdChkBookmarkBar = 128, kIdEdit3 = 125, kIdEdit4 = 126, kIdChkAutoFit = 124, kIdFontFace = 120, kIdFontSize = 121, kIdBtnPickFont = 122, kIdBtnDefaultFont = 123,
    kIdChkDetailsHeader = 130, kIdChkDetailsHeaderText = 131, kIdBtnLanguageKorean = 132, kIdBtnLanguageEnglish = 133, kIdDateFormat = 134, kIdChkMiniAlwaysOnTop = 135
};

HWND MakeControl(HWND parent, const wchar_t* cls, const wchar_t* text, DWORD style, int x, int y, int w, int h, int id) {
    const std::wstring_view className(cls);
    const std::wstring localized = (className == L"STATIC" || className == L"BUTTON") ? TranslateUiText(text ? text : L"") : std::wstring(text ? text : L"");
    HWND c = CreateWindowExW(0, cls, localized.c_str(), WS_CHILD | WS_VISIBLE | style, ui::S(x), ui::S(y), ui::S(w), ui::S(h), parent,
                             reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), GetModuleHandleW(nullptr), nullptr);
    SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(ui::font), TRUE);
    return c;
}
HWND MakeLabel(HWND parent, const wchar_t* text, int x, int y, int w, int h) { return MakeControl(parent, L"STATIC", text, SS_LEFT, x, y, w, h, -1); }
HWND MakeEdit(HWND parent, const std::wstring& text, int x, int y, int w, int h, int id, DWORD extra = 0) {
    HWND e = MakeControl(parent, L"EDIT", text.c_str(), WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL | extra, x, y, w, h, id);
    return e;
}
HWND MakeButton(HWND parent, const wchar_t* text, int x, int y, int w, int h, int id, bool isDefault = false) {
    return MakeControl(parent, L"BUTTON", text, WS_TABSTOP | (isDefault ? BS_DEFPUSHBUTTON : BS_PUSHBUTTON), x, y, w, h, id);
}

// 코드로 만드는 모달 대화상자의 공통 틀
class Dialog {
public:
    virtual ~Dialog() = default;

    bool Run(HWND owner, const wchar_t* title, int widthDip, int heightDip) {
        owner_ = owner;
        static bool registered = false;
        if (!registered) {
            WNDCLASSEXW wc{};
            wc.cbSize = sizeof wc;
            wc.lpfnWndProc = &Dialog::Proc;
            wc.hInstance = GetModuleHandleW(nullptr);
            wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
            wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
            wc.lpszClassName = kDlgClass;
            RegisterClassExW(&wc);
            registered = true;
        }
        const DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
        RECT rc{0, 0, ui::S(widthDip), ui::S(heightDip)};
        AdjustWindowRectEx(&rc, style, FALSE, WS_EX_DLGMODALFRAME);
        RECT orc{};
        if (!owner || !GetWindowRect(owner, &orc)) orc = {0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
        const int w = rc.right - rc.left, h = rc.bottom - rc.top;
        const int x = orc.left + (ui::RcW(orc) - w) / 2, y = orc.top + (ui::RcH(orc) - h) / 2;
        const std::wstring localizedTitle = TranslateUiText(title);
        hwnd_ = CreateWindowExW(WS_EX_DLGMODALFRAME, kDlgClass, localizedTitle.c_str(), style, x, y, w, h, owner, nullptr, GetModuleHandleW(nullptr), this);
        if (!hwnd_) return false;
        ui::ApplyWindowTheme(hwnd_);
        if (owner) EnableWindow(owner, FALSE);
        ShowWindow(hwnd_, SW_SHOW);
        UpdateWindow(hwnd_);
        OnShown();
        MSG msg;
        while (!done_ && GetMessageW(&msg, nullptr, 0, 0) > 0) {
            if (FilterMessage(msg)) continue;
            if (!IsDialogMessageW(hwnd_, &msg)) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
        }
        if (!done_) PostQuitMessage(0);   // 앱 종료 요청이면 바깥 루프도 끝내게 한다
        if (owner) EnableWindow(owner, TRUE);
        DestroyWindow(hwnd_);
        if (owner) SetForegroundWindow(owner);
        return accepted_;
    }

protected:
    virtual void OnCreate() = 0;
    virtual void OnShown() {}
    virtual bool FilterMessage(const MSG&) { return false; }
    virtual bool OnOk() = 0;                  // true 면 승인하고 닫는다
    virtual void OnCommand(int) {}
    virtual LRESULT OnMessage(UINT /*msg*/, WPARAM /*wParam*/, LPARAM /*lParam*/, bool& handled) {
        handled = false;
        return 0;
    }
    void Finish(bool ok) {
        accepted_ = ok;
        done_ = true;
    }
    void Warn(const wchar_t* message, const wchar_t* title) { ShowLocalizedMessageBoxW(hwnd_, message, title, MB_OK | MB_ICONWARNING); }
    HWND hwnd_ = nullptr;
    HWND owner_ = nullptr;

private:
    static LRESULT CALLBACK Proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        Dialog* self;
        if (msg == WM_NCCREATE) {
            self = static_cast<Dialog*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
            self->hwnd_ = hwnd;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        } else {
            self = reinterpret_cast<Dialog*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        }
        if (!self) return DefWindowProcW(hwnd, msg, wParam, lParam);
        bool handled = false;
        LRESULT res = self->OnMessage(msg, wParam, lParam, handled);
        if (handled) return res;
        switch (msg) {
            case WM_CREATE: self->OnCreate(); return 0;
            case WM_COMMAND: {
                int id = LOWORD(wParam);
                if (id == IDOK) {
                    if (self->OnOk()) self->Finish(true);
                } else if (id == IDCANCEL) {
                    self->Finish(false);
                } else {
                    self->OnCommand(id);
                }
                return 0;
            }
            case WM_CLOSE: self->Finish(false); return 0;
            default: break;
        }
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    bool done_ = false;
    bool accepted_ = false;
};

// ---------- 이름 입력 ----------
class InputDlg final : public Dialog {
public:
    InputDlg(const wchar_t* prompt, std::wstring& text, int selStart, int selEnd, const wchar_t* okLabel, const NameValidator& validate)
        : prompt_(prompt), text_(text), selStart_(selStart), selEnd_(selEnd), okLabel_(okLabel), validate_(validate) {}

protected:
    void OnCreate() override {
        MakeLabel(hwnd_, prompt_, 14, 12, 392, 36);
        edit_ = MakeEdit(hwnd_, text_, 14, 52, 392, 24, kIdEdit1);
        MakeButton(hwnd_, okLabel_, 252, 98, 72, 26, IDOK, true);
        MakeButton(hwnd_, L"취소", 332, 98, 72, 26, IDCANCEL);
    }
    void OnShown() override {
        SetFocus(edit_);
        SendMessageW(edit_, EM_SETSEL, selStart_, selEnd_);
    }
    bool OnOk() override {
        std::wstring value = ui::GetText(edit_);
        if (validate_) {
            std::wstring error = validate_(value);
            if (!error.empty()) {
                Warn(error.c_str(), L"이름 확인");
                SetFocus(edit_);
                return false;
            }
        }
        text_ = value;
        return true;
    }

private:
    const wchar_t* prompt_;
    std::wstring& text_;
    int selStart_, selEnd_;
    const wchar_t* okLabel_;
    const NameValidator& validate_;
    HWND edit_ = nullptr;
};

// ---------- 북마크 수정 ----------
class BookmarkDlg final : public Dialog {
public:
    explicit BookmarkDlg(Bookmark& b) : b_(b) {}

protected:
    void OnCreate() override {
        MakeLabel(hwnd_, L"이름", 14, 12, 400, 18);
        name_ = MakeEdit(hwnd_, b_.name, 14, 32, 412, 24, kIdEdit1);
        MakeLabel(hwnd_, L"경로", 14, 66, 400, 18);
        path_ = MakeEdit(hwnd_, b_.path, 14, 86, 412, 24, kIdEdit2);
        MakeButton(hwnd_, L"확인", 270, 130, 72, 26, IDOK, true);
        MakeButton(hwnd_, L"취소", 350, 130, 72, 26, IDCANCEL);
    }
    void OnShown() override {
        SetFocus(name_);
        SendMessageW(name_, EM_SETSEL, 0, -1);
    }
    bool OnOk() override {
        std::wstring name = ui::GetText(name_), pathText = ui::GetText(path_);
        if (Trim(name).empty()) {
            Warn(L"북마크 이름을 입력하세요.", L"북마크 수정");
            SetFocus(name_);
            return false;
        }
        if (Trim(pathText).empty()) {
            Warn(L"경로를 입력하세요.", L"북마크 수정");
            SetFocus(path_);
            return false;
        }
        std::wstring normalized, error;
        if (!path::TryNormalize(pathText, L"", normalized, &error)) {
            Warn((L"올바르지 않은 경로 형식입니다: " + error).c_str(), L"북마크 수정");
            SetFocus(path_);
            return false;
        }
        if (!IsDirectoryPath(normalized)) {
            Warn(L"존재하지 않는 폴더 경로입니다.", L"북마크 수정");
            SetFocus(path_);
            return false;
        }
        b_.name = Trim(name);
        b_.path = normalized;
        return true;
    }

private:
    Bookmark& b_;
    HWND name_ = nullptr, path_ = nullptr;
};

// ---------- 설정(카테고리: 일반, 단축키) ----------
class SettingsDlg final : public Dialog {
public:
    explicit SettingsDlg(ViewMode current)
        : current_(current),
          target_(current == ViewMode::MediumIcons ? ViewMode::MediumIcons : ViewMode::LargeIcons) {}

    ~SettingsDlg() override {
        if (panelBrush_) DeleteObject(panelBrush_);
    }

protected:
    enum class Category { Visual, Font, Shortcuts };

    void OnCreate() override {
        panelBrush_ = CreateSolidBrush(ui::kPanelBg);
        origDarkMode_ = SettingsService::Get().state.darkMode;
        darkChecked_ = origDarkMode_;
        workingShortcuts_ = SettingsService::Get().state.shortcuts;
        if (workingShortcuts_.empty()) workingShortcuts_ = DefaultShortcuts();

        // 왼쪽: 카테고리 버튼 "일반", "단축키" (소유자 그리기)
        catVisual_ = MakeControl(hwnd_, L"BUTTON", L"일반", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, 8, 8, 114, 34, kIdCategoryVisual);
        catFont_ = MakeControl(hwnd_, L"BUTTON", L"텍스트", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, 8, 46, 114, 34, kIdCategoryFont);
        catShortcuts_ = MakeControl(hwnd_, L"BUTTON", L"단축키", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, 8, 84, 114, 34, kIdCategoryShortcuts);

        // --- 일반 카테고리 ---
        // 소제목 "테마"
        titleTheme_ = MakeLabel(hwnd_, L"테마", 150, 16, 42, 18);
        SendMessageW(titleTheme_, WM_SETFONT, reinterpret_cast<WPARAM>(ui::fontBold), TRUE);

        // "다크 모드" 체크박스 (소유자 그리기)
        chkDarkMode_ = MakeControl(hwnd_, L"BUTTON", L"다크 모드", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, 154, 44, 140, 24, kIdChkDarkMode);

        // 소제목 "아이콘"
        titleIcon_ = MakeLabel(hwnd_, L"아이콘", 150, 80, 52, 18);
        SendMessageW(titleIcon_, WM_SETFONT, reinterpret_cast<WPARAM>(ui::fontBold), TRUE);

        // 한 줄: 왼쪽 절반 "큰 아이콘 여백 [상하] x [좌우]", 오른쪽 절반 "보통 아이콘 여백 [상하] x [좌우]"
        // 입력 상자 4개가 전체 폭의 절반 가까이를 차지하고 나머지는 글자와 사이 여백이다.
        const IconMargins& ml = SettingsService::Get().state.largeIconMargins;
        const IconMargins& mm = SettingsService::Get().state.mediumIconMargins;
        lblMargin_ = MakeLabel(hwnd_, L"큰 아이콘 여백", 154, 114, 90, 20);
        vert_ = MakeEdit(hwnd_, std::to_wstring(ml.vertical), 248, 113, 27, 21, kIdEdit1, ES_NUMBER | ES_CENTER);
        lblX_ = MakeControl(hwnd_, L"STATIC", L"x", SS_CENTER, 277, 114, 16, 20, -1);
        horiz_ = MakeEdit(hwnd_, std::to_wstring(ml.horizontal), 295, 113, 27, 21, kIdEdit2, ES_NUMBER | ES_CENTER);
        lblMargin2_ = MakeLabel(hwnd_, L"보통 아이콘 여백", 380, 114, 94, 20);
        vert2_ = MakeEdit(hwnd_, std::to_wstring(mm.vertical), 478, 113, 27, 21, kIdEdit3, ES_NUMBER | ES_CENTER);
        lblX2_ = MakeControl(hwnd_, L"STATIC", L"x", SS_CENTER, 507, 114, 16, 20, -1);
        horiz2_ = MakeEdit(hwnd_, std::to_wstring(mm.horizontal), 525, 113, 27, 21, kIdEdit4, ES_NUMBER | ES_CENTER);

        // 소제목 "기타": 북마크바 표시 여부
        titleEtc_ = MakeLabel(hwnd_, L"기타", 150, 146, 40, 18);
        SendMessageW(titleEtc_, WM_SETFONT, reinterpret_cast<WPARAM>(ui::fontBold), TRUE);
        bookmarkBarChecked_ = SettingsService::Get().state.showBookmarkBar;
        chkBookmarkBar_ = MakeControl(hwnd_, L"BUTTON", L"북마크바 표시", WS_TABSTOP | BS_OWNERDRAW, 154, 174, 200, 24, kIdChkBookmarkBar);
        hideDetailsHeaderChecked_ = !SettingsService::Get().state.showDetailsHeader;
        chkDetailsHeader_ = MakeControl(hwnd_, L"BUTTON", L"자세히 모드일 때 열제목 표시 안함", WS_TABSTOP | BS_OWNERDRAW, 154, 202, 300, 24, kIdChkDetailsHeader);
        hideDetailsHeaderTextChecked_ = !SettingsService::Get().state.showDetailsHeaderText;
        chkDetailsHeaderText_ = MakeControl(hwnd_, L"BUTTON", L"자세히 모드일 때 열 텍스트 표시 안함", WS_TABSTOP | BS_OWNERDRAW, 154, 230, 320, 24, kIdChkDetailsHeaderText);

        miniAlwaysOnTopChecked_ = SettingsService::Get().state.miniAlwaysOnTop;
        chkMiniAlwaysOnTop_ = MakeControl(hwnd_, L"BUTTON", L"미니모드일 때 항상 위에", WS_TABSTOP | BS_OWNERDRAW,
                                          154, 258, 320, 24, kIdChkMiniAlwaysOnTop);

        // --- 글꼴 카테고리: 왼쪽은 레이아웃 그림, 오른쪽은 글꼴·크기(한 줄), 버튼, 자동 조절 ---
        titleFont_ = MakeLabel(hwnd_, L"글꼴", 150, 16, 40, 18);
        SendMessageW(titleFont_, WM_SETFONT, reinterpret_cast<WPARAM>(ui::fontBold), TRUE);
        workFonts_ = SettingsService::Get().state.fonts;
        if (workFonts_.size() != static_cast<size_t>(kFontElementCount)) workFonts_ = DefaultFonts();
        selectedLanguage_ = SettingsService::Get().state.language;
        edFace_ = MakeEdit(hwnd_, L"", 416, 46, 108, 24, kIdFontFace);
        edSize_ = MakeControl(hwnd_, L"COMBOBOX", L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWN, 530, 46, 64, 24, kIdFontSize);
        for (const wchar_t* sz : {L"8", L"9", L"10", L"11", L"12", L"13", L"14", L"15", L"16", L"18", L"20", L"22", L"24", L"28", L"32"})
            SendMessageW(edSize_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(sz));
        SendMessageW(edSize_, CB_SETMINVISIBLE, 8, 0);
        btnPickFont_ = MakeControl(hwnd_, L"BUTTON", L"선택...", WS_TABSTOP | BS_OWNERDRAW, 416, 78, 86, 24, kIdBtnPickFont);
        btnDefaultFont_ = MakeControl(hwnd_, L"BUTTON", L"기본값", WS_TABSTOP | BS_OWNERDRAW, 508, 78, 86, 24, kIdBtnDefaultFont);
        autoFitChecked_ = SettingsService::Get().state.autoFitFontUi;
        chkAutoFit_ = MakeControl(hwnd_, L"BUTTON", L"글꼴에 맞춰 UI 자동 조절", WS_TABSTOP | BS_OWNERDRAW, 416, 110, 178, 24, kIdChkAutoFit);
        titleLanguage_ = MakeLabel(hwnd_, L"언어", 150, 200, 70, 18);
        SendMessageW(titleLanguage_, WM_SETFONT, reinterpret_cast<WPARAM>(ui::fontBold), TRUE);
        btnLanguageKorean_ = MakeControl(hwnd_, L"BUTTON", L"한국어", WS_TABSTOP | BS_OWNERDRAW, 154, 228, 100, 28, kIdBtnLanguageKorean);
        btnLanguageEnglish_ = MakeControl(hwnd_, L"BUTTON", L"English", WS_TABSTOP | BS_OWNERDRAW, 264, 228, 100, 28, kIdBtnLanguageEnglish);
        // 소제목 "날짜": 파일 목록의 날짜 표시 형식
        titleDate_ = MakeLabel(hwnd_, L"날짜", 150, 272, 70, 18);
        SendMessageW(titleDate_, WM_SETFONT, reinterpret_cast<WPARAM>(ui::fontBold), TRUE);
        lblDateFormat_ = MakeLabel(hwnd_, L"날짜 표기", 154, 302, 90, 20);
        cmbDate_ = MakeControl(hwnd_, L"COMBOBOX", L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, 250, 299, 200, 24, kIdDateFormat);
        for (const wchar_t* fmt : {L"2000-01-01 20:00", L"2000-01-01", L"00-01-01 20:00", L"00/01/01 20:00", L"00/01/01"})
            SendMessageW(cmbDate_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(fmt));
        SendMessageW(cmbDate_, CB_SETCURSEL, static_cast<int>(SettingsService::Get().state.dateFormat), 0);
        SendMessageW(cmbDate_, CB_SETMINVISIBLE, 5, 0);
        SelectFontElement(0);

        // --- 단축키 카테고리 ---
        titleKb_ = MakeLabel(hwnd_, L"키보드", 150, 16, 52, 18);
        SendMessageW(titleKb_, WM_SETFONT, reinterpret_cast<WPARAM>(ui::fontBold), TRUE);
        MakeShortcutRows();
        btnResetSc_ = MakeControl(hwnd_, L"BUTTON", L"기본값으로 복원", WS_TABSTOP | BS_OWNERDRAW, 454, 316, 140, 26, kIdBtnResetShortcut);
        MakeControl(hwnd_, L"BUTTON", L"확인", WS_TABSTOP | BS_OWNERDRAW, 448, 362, 75, 26, IDOK);
        MakeControl(hwnd_, L"BUTTON", L"취소", WS_TABSTOP | BS_OWNERDRAW, 531, 362, 75, 26, IDCANCEL);

        SwitchCategory(Category::Visual);
    }

    void OnShown() override {
        SetFocus(vert_);
        SendMessageW(vert_, EM_SETSEL, 0, -1);
    }

    void SwitchCategory(Category cat) {
        activeCategory_ = cat;
        const bool isVis = cat == Category::Visual, isFont = cat == Category::Font, isKb = cat == Category::Shortcuts;
        for (HWND h : {titleTheme_, chkDarkMode_, titleIcon_, lblMargin_, vert_, lblX_, horiz_, lblMargin2_, vert2_, lblX2_, horiz2_, titleEtc_,
                       chkBookmarkBar_, chkDetailsHeader_, chkDetailsHeaderText_, chkMiniAlwaysOnTop_})
            if (h) ShowWindow(h, isVis ? SW_SHOW : SW_HIDE);
        for (HWND h : {titleFont_, chkAutoFit_, edFace_, edSize_, btnPickFont_, btnDefaultFont_, titleLanguage_, btnLanguageKorean_, btnLanguageEnglish_, titleDate_, lblDateFormat_, cmbDate_})
            if (h) ShowWindow(h, isFont ? SW_SHOW : SW_HIDE);
        for (HWND h : shortcutControls_) ShowWindow(h, isKb ? SW_SHOW : SW_HIDE);
        for (HWND h : {titleKb_, btnResetSc_}) ShowWindow(h, isKb ? SW_SHOW : SW_HIDE);
        ApplyShortcutScroll();
        RedrawWindow(hwnd_, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
    }

    // 글꼴 설정용 레이아웃 그림: 요소 8개의 영역(DIP 좌표). 탭바·주소표시줄·북마크·열 제목 행,
    // 이름/크기/날짜 열, 하단 정보표시줄 순서가 FontElement 순서와 같다.
    static RECT FontRegion(int i) {
        struct R { int l, t, r, b; };
        static const R k[kFontElementCount] = {{154, 46, 400, 64}, {154, 66, 400, 84}, {154, 86, 400, 104}, {154, 106, 400, 122},
                                               {154, 122, 274, 164}, {274, 122, 336, 164}, {336, 122, 400, 164}, {154, 166, 400, 182}};
        const R& r = k[i];
        return {ui::S(r.l), ui::S(r.t), ui::S(r.r), ui::S(r.b)};
    }

    // 편집 중인 글꼴 값을 작업 사본에 반영한다. 크기가 잘못되었으면 알리고 false.
    bool CommitFontEdit() {
        if (selFont_ < 0) return true;
        std::wstring sz = Trim(ui::GetText(edSize_));
        int v = 0;
        bool ok = !sz.empty() && sz.size() <= 3;
        for (wchar_t c : sz) {
            if (c < L'0' || c > L'9') ok = false;
            else v = v * 10 + (c - L'0');
        }
        if (!ok || v < 6 || v > 40) {
            Warn(L"글꼴 크기는 6에서 40 사이의 숫자를 입력해 주세요.", L"설정 오류");
            SetFocus(edSize_);
            SendMessageW(edSize_, EM_SETSEL, 0, -1);
            return false;
        }
        std::wstring face = Trim(ui::GetText(edFace_));
        FontSetting& f = workFonts_[static_cast<size_t>(selFont_)];
        f.face = face.empty() ? DefaultFont(static_cast<FontElement>(selFont_)).face : face;
        f.size = v;
        return true;
    }

    void SelectFontElement(int i) {
        if (i < 0 || i >= kFontElementCount) return;
        if (selFont_ >= 0 && !CommitFontEdit()) return;
        selFont_ = i;
        const FontSetting& f = workFonts_[static_cast<size_t>(i)];
        SetWindowTextW(edFace_, f.face.c_str());
        SetWindowTextW(edSize_, std::to_wstring(f.size).c_str());
        RECT area{ui::S(150), ui::S(42), ui::S(600), ui::S(186)};
        InvalidateRect(hwnd_, &area, FALSE);
    }

    void PickFont() {
        if (selFont_ < 0) return;
        if (!CommitFontEdit()) return;
        const FontSetting& f = workFonts_[static_cast<size_t>(selFont_)];
        LOGFONTW lf{};
        wcsncpy_s(lf.lfFaceName, f.face.c_str(), _TRUNCATE);
        lf.lfHeight = -MulDiv(f.size, static_cast<int>(ui::dpi), 96);
        lf.lfWeight = FW_NORMAL;
        lf.lfCharSet = DEFAULT_CHARSET;
        CHOOSEFONTW cf{};
        cf.lStructSize = sizeof cf;
        cf.hwndOwner = hwnd_;
        cf.lpLogFont = &lf;
        cf.Flags = CF_SCREENFONTS | CF_INITTOLOGFONTSTRUCT | CF_NOVERTFONTS | CF_LIMITSIZE;
        cf.nSizeMin = 6;
        cf.nSizeMax = 30;
        if (!ChooseFontW(&cf)) return;
        SetWindowTextW(edFace_, lf.lfFaceName);
        const int selectedSize = (cf.iPointSize + 5) / 10;
        SetWindowTextW(edSize_, std::to_wstring(std::clamp(selectedSize, 6, 40)).c_str());
    }

    // 단축키 목록은 한 번에 kVisibleRows 줄만 보이고, 스크롤(휠·스크롤바)로 나머지를 본다.
    static constexpr int kRowH = 28, kRowsTop = 66, kVisibleRows = 8;

    void MakeShortcutRows() {
        shortcutControls_.push_back(MakeLabel(hwnd_, L"항목", 150, 44, 180, 20));
        shortcutControls_.push_back(MakeLabel(hwnd_, L"단축키 1", 340, 44, 110, 20));
        shortcutControls_.push_back(MakeLabel(hwnd_, L"단축키 2", 464, 44, 110, 20));
        for (size_t i = 0; i < workingShortcuts_.size(); ++i) {
            ShortcutRow row;
            row.label = MakeLabel(hwnd_, workingShortcuts_[i].name.c_str(), 150, kRowsTop + 3, 185, 24);
            for (int slot = 0; slot < 2; ++slot) {
                HWND e = MakeEdit(hwnd_, slot == 0 ? workingShortcuts_[i].shortcut : workingShortcuts_[i].shortcut2,
                                  340 + slot * 124, kRowsTop, 110, 24, 2000 + static_cast<int>(i) * 2 + slot, ES_READONLY);
                shortcutEdits_.push_back(e);
                row.edit[slot] = e;
            }
            shortcutRows_.push_back(row);
        }
    }

    int MaxShortcutTop() const { return std::max(0, static_cast<int>(shortcutRows_.size()) - kVisibleRows); }

    // 가는 스크롤바(6px): 시스템 스크롤바 대신 직접 그리고, 끌기·트랙 클릭·휠로 조작한다.
    RECT ShortcutTrack() const { return {ui::S(584), ui::S(kRowsTop), ui::S(590), ui::S(kRowsTop + kVisibleRows * kRowH)}; }

    RECT ShortcutThumb() const {
        RECT t = ShortcutTrack();
        const int total = std::max(1, static_cast<int>(shortcutRows_.size()));
        const int trackH = t.bottom - t.top;
        const int thumbH = std::min(trackH, std::max(ui::S(24), trackH * kVisibleRows / total));
        const int range = trackH - thumbH, maxTop = MaxShortcutTop();
        const int y = t.top + (maxTop > 0 ? range * shortcutTop_ / maxTop : 0);
        return {t.left, y, t.right, y + thumbH};
    }

    bool ScrollBarVisible() const { return activeCategory_ == Category::Shortcuts && MaxShortcutTop() > 0; }

    // 보이는 줄만 제자리에 놓고 나머지는 숨긴다. 단축키 탭이 아닐 때는 모두 숨긴다.
    void ApplyShortcutScroll() {
        const bool on = activeCategory_ == Category::Shortcuts;
        shortcutTop_ = std::clamp(shortcutTop_, 0, MaxShortcutTop());
        for (size_t i = 0; i < shortcutRows_.size(); ++i) {
            const int vi = static_cast<int>(i) - shortcutTop_;
            const bool visible = on && vi >= 0 && vi < kVisibleRows;
            const int y = kRowsTop + vi * kRowH;
            const ShortcutRow& r = shortcutRows_[i];
            if (visible) {
                SetWindowPos(r.label, nullptr, ui::S(150), ui::S(y + 3), ui::S(185), ui::S(24), SWP_NOZORDER | SWP_NOACTIVATE);
                for (int slot = 0; slot < 2; ++slot)
                    SetWindowPos(r.edit[slot], nullptr, ui::S(340 + slot * 124), ui::S(y), ui::S(110), ui::S(24), SWP_NOZORDER | SWP_NOACTIVATE);
            }
            for (HWND h : {r.label, r.edit[0], r.edit[1]}) ShowWindow(h, visible ? SW_SHOW : SW_HIDE);
        }
        if (on) RedrawWindow(hwnd_, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
    }

    void ScrollShortcutsTo(int top) {
        const int clamped = std::clamp(top, 0, MaxShortcutTop());
        if (clamped == shortcutTop_) return;
        shortcutTop_ = clamped;
        ApplyShortcutScroll();
    }

    bool FilterMessage(const MSG& msg) override {
        auto it = std::find(shortcutEdits_.begin(), shortcutEdits_.end(), msg.hwnd);
        if (it == shortcutEdits_.end()) return false;
        if (msg.message == WM_CHAR || msg.message == WM_SYSCHAR) return true;
        if (msg.message != WM_KEYDOWN && msg.message != WM_SYSKEYDOWN) return false;
        unsigned key = static_cast<unsigned>(msg.wParam);
        if (key == VK_CONTROL || key == VK_SHIFT || key == VK_MENU || key == VK_LWIN || key == VK_RWIN) return true;
        bool ctrl = GetKeyState(VK_CONTROL) < 0, alt = GetKeyState(VK_MENU) < 0, shift = GetKeyState(VK_SHIFT) < 0;
        if (IsFixedShortcutKey(key, ctrl, alt, shift)) {
            Warn(L"이 키는 고정 단축키로 사용 중입니다.", L"단축키 설정");
            return true;
        }
        std::wstring value;
        if (ctrl) value += L"Ctrl+";
        if (alt) value += L"Alt+";
        if (shift) value += L"Shift+";
        if (key == VK_ESCAPE && !ctrl && !alt && !shift) value.clear(); // Esc: 단축키 해제
        else if ((key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9')) value += static_cast<wchar_t>(key);
        else if (key >= VK_F1 && key <= VK_F12) value += L"F" + std::to_wstring(key - VK_F1 + 1);
        else {
            switch (key) {
                case VK_BACK: value += L"Backspace"; break;
                case VK_DELETE: value += L"Del"; break;
                case VK_RETURN: value += L"Enter"; break;
                case VK_LEFT: value += L"Left"; break;
                case VK_RIGHT: value += L"Right"; break;
                case VK_UP: value += L"Up"; break;
                case VK_DOWN: value += L"Down"; break;
                case VK_TAB: value += L"Tab"; break;
                case VK_SPACE: value += L"Space"; break;
                case VK_ESCAPE: value += L"Esc"; break;
                default: value += L"VK" + std::to_wstring(key); break;
            }
        }
        if (ctrl && !alt && key == VK_TAB) {
            Warn(L"Ctrl+Tab 및 Ctrl+Shift+Tab은 탭 전환에 예약되어 있습니다.", L"단축키 설정");
            return true;
        }
        size_t index = static_cast<size_t>(it - shortcutEdits_.begin());
        auto& item = workingShortcuts_[index / 2];
        (index % 2 ? item.shortcut2 : item.shortcut) = value;
        SetWindowTextW(msg.hwnd, value.c_str());
        return true;
    }

    void OnCommand(int id) override {
        if (id == kIdCategoryVisual) SwitchCategory(Category::Visual);
        else if (id == kIdCategoryFont) SwitchCategory(Category::Font);
        else if (id == kIdCategoryShortcuts) SwitchCategory(Category::Shortcuts);
        else if (id == kIdChkDarkMode) {
            darkChecked_ = !darkChecked_;
            InvalidateRect(chkDarkMode_, nullptr, TRUE);
        } else if (id == kIdChkBookmarkBar) {
            bookmarkBarChecked_ = !bookmarkBarChecked_;
            InvalidateRect(chkBookmarkBar_, nullptr, TRUE);
        } else if (id == kIdChkDetailsHeader) {
            hideDetailsHeaderChecked_ = !hideDetailsHeaderChecked_;
            InvalidateRect(chkDetailsHeader_, nullptr, TRUE);
        } else if (id == kIdChkDetailsHeaderText) {
            hideDetailsHeaderTextChecked_ = !hideDetailsHeaderTextChecked_;
            InvalidateRect(chkDetailsHeaderText_, nullptr, TRUE);
        } else if (id == kIdChkMiniAlwaysOnTop) {
            miniAlwaysOnTopChecked_ = !miniAlwaysOnTopChecked_;
            InvalidateRect(chkMiniAlwaysOnTop_, nullptr, TRUE);
        } else if (id == kIdChkAutoFit) {
            autoFitChecked_ = !autoFitChecked_;
            InvalidateRect(chkAutoFit_, nullptr, TRUE);
        } else if (id == kIdBtnLanguageKorean || id == kIdBtnLanguageEnglish) {
            selectedLanguage_ = id == kIdBtnLanguageKorean ? UiLanguage::Korean : UiLanguage::English;
            InvalidateRect(btnLanguageKorean_, nullptr, TRUE);
            InvalidateRect(btnLanguageEnglish_, nullptr, TRUE);
        } else if (id == kIdBtnPickFont) {
            PickFont();
        } else if (id == kIdBtnDefaultFont) {
            if (selFont_ >= 0) {
                const FontSetting d = DefaultFont(static_cast<FontElement>(selFont_));
                SetWindowTextW(edFace_, d.face.c_str());
                SetWindowTextW(edSize_, std::to_wstring(d.size).c_str());
            }
        } else if (id == kIdBtnResetShortcut) {
            workingShortcuts_ = DefaultShortcuts();
            for (size_t i = 0; i < shortcutEdits_.size(); ++i)
                SetWindowTextW(shortcutEdits_[i], (i % 2 ? workingShortcuts_[i / 2].shortcut2 : workingShortcuts_[i / 2].shortcut).c_str());
        }
    }

    LRESULT OnMessage(UINT msg, WPARAM wParam, LPARAM lParam, bool& handled) override {
        switch (msg) {
            case WM_PAINT: {
                PAINTSTRUCT ps;
                HDC dc = BeginPaint(hwnd_, &ps);
                RECT cr;
                GetClientRect(hwnd_, &cr);
                const int leftW = ui::S(130);
                const int botY = cr.bottom - ui::S(48);

                // 왼쪽 카테고리 배경
                RECT leftRc{0, 0, leftW, botY};
                ui::FillRectColor(dc, leftRc, ui::kStripBg);

                // 오른쪽 내용 배경
                RECT rightRc{leftW, 0, cr.right, botY};
                ui::FillRectColor(dc, rightRc, ui::kPanelBg);

                // 하단 버튼바 배경
                RECT botRc{0, botY, cr.right, cr.bottom};
                ui::FillRectColor(dc, botRc, ui::kStripBg);

                // 구분선: 왼쪽-오른쪽
                RECT vDiv{leftW - ui::S(1), 0, leftW, botY};
                ui::FillRectColor(dc, vDiv, ui::kBorder);

                // 구분선: 하단 버튼바
                RECT hDiv{0, botY, cr.right, botY + ui::S(1)};
                ui::FillRectColor(dc, hDiv, ui::kBorder);

                const int lineRight = cr.right - ui::S(20);

                if (activeCategory_ == Category::Visual) {
                    // 제목 "테마" 오른쪽 여백 가로줄
                    const int themeLineLeft = ui::S(150);   // 소제목 글자 아래에 긋는 가로줄
                    const int themeLineY = ui::S(36);
                    if (lineRight > themeLineLeft) {
                        RECT themeLine{themeLineLeft, themeLineY, lineRight, themeLineY + ui::S(1)};
                        ui::FillRectColor(dc, themeLine, ui::kBorder);
                    }

                    // 제목 "아이콘" 오른쪽 여백 가로줄
                    const int iconLineLeft = ui::S(150);   // 소제목 글자 아래에 긋는 가로줄
                    const int iconLineY = ui::S(100);
                    if (lineRight > iconLineLeft) {
                        RECT iconLine{iconLineLeft, iconLineY, lineRight, iconLineY + ui::S(1)};
                        ui::FillRectColor(dc, iconLine, ui::kBorder);
                    }

                    // 제목 "기타" 오른쪽 여백 가로줄
                    const int etcLineLeft = ui::S(150);   // 소제목 글자 아래에 긋는 가로줄
                    const int etcLineY = ui::S(166);
                    if (lineRight > etcLineLeft) {
                        RECT etcLine{etcLineLeft, etcLineY, lineRight, etcLineY + ui::S(1)};
                        ui::FillRectColor(dc, etcLine, ui::kBorder);
                    }
                } else if (activeCategory_ == Category::Font) {
                    // 제목 "글꼴" 오른쪽 여백 가로줄
                    const int fontLineLeft = ui::S(150);   // 소제목 글자 아래에 긋는 가로줄
                    const int fontLineY = ui::S(36);
                    if (lineRight > fontLineLeft) {
                        RECT fontLine{fontLineLeft, fontLineY, lineRight, fontLineY + ui::S(1)};
                        ui::FillRectColor(dc, fontLine, ui::kBorder);
                    }

                    // 제목 "언어" 오른쪽 여백 가로줄
                    const int languageLineLeft = ui::S(150);   // 소제목 글자 아래에 긋는 가로줄
                    const int languageLineY = ui::S(220);
                    if (lineRight > languageLineLeft) {
                        RECT languageLine{languageLineLeft, languageLineY, lineRight, languageLineY + ui::S(1)};
                        ui::FillRectColor(dc, languageLine, ui::kBorder);
                    }

                    // 제목 "날짜" 아래 가로줄
                    const int dateLineLeft = ui::S(150);
                    const int dateLineY = ui::S(292);
                    if (lineRight > dateLineLeft) {
                        RECT dateLine{dateLineLeft, dateLineY, lineRight, dateLineY + ui::S(1)};
                        ui::FillRectColor(dc, dateLine, ui::kBorder);
                    }

                    // 레이아웃 그림: 영역을 누르면 그 요소의 글꼴이 아래에 나타난다
                    for (int pass = 0; pass < 2; ++pass) {
                        for (int i = 0; i < kFontElementCount; ++i) {
                            const bool sel = i == selFont_;
                            if ((pass == 1) != sel) continue;   // 선택된 영역의 테두리가 위에 오도록 마지막에 그린다
                            RECT r = FontRegion(i);
                            ui::FillRectColor(dc, r, sel ? ui::kSelectFill : ui::kPanelBg);
                            ui::FrameRectColor(dc, r, sel ? ui::kAccent : ui::kBorderIdle);
                            ui::DrawTextIn(dc, FontElementLabel(static_cast<FontElement>(i)), r, DT_CENTER | DT_VCENTER | DT_SINGLELINE,
                                           sel ? ui::kText : ui::kTextDim, ui::fontSmall);
                        }
                    }
                } else if (activeCategory_ == Category::Shortcuts) {
                    // 제목 "키보드" 오른쪽 여백 가로줄
                    const int kbLineLeft = ui::S(150);   // 소제목 글자 아래에 긋는 가로줄
                    const int kbLineY = ui::S(36);
                    if (lineRight > kbLineLeft) {
                        RECT kbLine{kbLineLeft, kbLineY, lineRight, kbLineY + ui::S(1)};
                        ui::FillRectColor(dc, kbLine, ui::kBorder);
                    }
                    if (ScrollBarVisible()) {
                        ui::FillRectColor(dc, ShortcutTrack(), ui::kStripBg);
                        ui::FillRectColor(dc, ShortcutThumb(), draggingSb_ ? ui::kText : ui::kTextDim);
                    }
                }

                EndPaint(hwnd_, &ps);
                handled = true;
                return 0;
            }
            case WM_MOUSEWHEEL:
                if (activeCategory_ == Category::Shortcuts) {
                    const int notches = GET_WHEEL_DELTA_WPARAM(wParam) / WHEEL_DELTA;
                    if (notches != 0) ScrollShortcutsTo(shortcutTop_ - notches * 2);
                    handled = true;
                    return 0;
                }
                break;
            case WM_LBUTTONDOWN: {
                const POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
                if (activeCategory_ == Category::Font) {
                    for (int i = 0; i < kFontElementCount; ++i) {
                        RECT r = FontRegion(i);
                        if (PtInRect(&r, pt)) {
                            SelectFontElement(i);
                            handled = true;
                            return 0;
                        }
                    }
                } else if (ScrollBarVisible()) {
                    RECT hit = ShortcutTrack();
                    InflateRect(&hit, ui::S(5), 0);   // 가는 막대라 클릭 영역은 조금 넓게 잡는다
                    if (PtInRect(&hit, pt)) {
                        RECT thumb = ShortcutThumb();
                        if (pt.y >= thumb.top && pt.y < thumb.bottom) {
                            draggingSb_ = true;
                            sbGrabY_ = pt.y - thumb.top;
                            SetCapture(hwnd_);
                            RECT tr = ShortcutTrack();
                            InvalidateRect(hwnd_, &tr, FALSE);
                        } else {
                            ScrollShortcutsTo(shortcutTop_ + (pt.y < thumb.top ? -kVisibleRows : kVisibleRows));
                        }
                        handled = true;
                        return 0;
                    }
                }
                break;
            }
            case WM_MOUSEMOVE:
                if (draggingSb_) {
                    RECT t = ShortcutTrack(), thumb = ShortcutThumb();
                    const int range = (t.bottom - t.top) - (thumb.bottom - thumb.top);
                    const int y = GET_Y_LPARAM(lParam) - sbGrabY_ - t.top;
                    if (range > 0) ScrollShortcutsTo((y * MaxShortcutTop() + range / 2) / range);
                    handled = true;
                    return 0;
                }
                break;
            case WM_LBUTTONUP:
                if (draggingSb_) {
                    draggingSb_ = false;
                    if (GetCapture() == hwnd_) ReleaseCapture();
                    RECT tr = ShortcutTrack();
                    InvalidateRect(hwnd_, &tr, FALSE);
                    handled = true;
                    return 0;
                }
                break;
            case WM_CAPTURECHANGED:
                draggingSb_ = false;
                break;
            case WM_ERASEBKGND:
                handled = true;
                return 1;
            case WM_DRAWITEM: {
                auto* dis = reinterpret_cast<DRAWITEMSTRUCT*>(lParam);
                if (!dis) break;
                HDC dc = dis->hDC;
                RECT rc = dis->rcItem;

                if (dis->CtlID == kIdCategoryVisual || dis->CtlID == kIdCategoryFont || dis->CtlID == kIdCategoryShortcuts) {
                    const wchar_t* catText = dis->CtlID == kIdCategoryVisual ? L"일반" : dis->CtlID == kIdCategoryFont ? L"텍스트" : L"단축키";
                    bool isSelected = (dis->CtlID == kIdCategoryVisual && activeCategory_ == Category::Visual) ||
                                      (dis->CtlID == kIdCategoryFont && activeCategory_ == Category::Font) ||
                                      (dis->CtlID == kIdCategoryShortcuts && activeCategory_ == Category::Shortcuts);
                    if (isSelected) {
                        ui::FillRectColor(dc, rc, ui::kPanelBg);
                        ui::FrameRectColor(dc, rc, ui::kBorder);
                        RECT bar{rc.left, rc.top, rc.left + ui::S(3), rc.bottom};
                        ui::FillRectColor(dc, bar, ui::kAccent);
                        RECT tr = rc;
                        tr.left += ui::S(12);
                        ui::DrawTextIn(dc, catText, tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE, ui::kText, ui::fontBold);
                    } else {
                        ui::FillRectColor(dc, rc, ui::kStripBg);
                        RECT tr = rc;
                        tr.left += ui::S(12);
                        ui::DrawTextIn(dc, catText, tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE, ui::kTextDim, ui::font);
                    }
                    handled = true;
                    return TRUE;
                }

                if (dis->CtlID == kIdBtnLanguageKorean || dis->CtlID == kIdBtnLanguageEnglish) {
                    const bool selected = (dis->CtlID == kIdBtnLanguageKorean && selectedLanguage_ == UiLanguage::Korean) ||
                                          (dis->CtlID == kIdBtnLanguageEnglish && selectedLanguage_ == UiLanguage::English);
                    ui::FillRectColor(dc, rc, selected ? ui::kAccent : ui::kFieldBg);
                    ui::FrameRectColor(dc, rc, selected ? ui::kAccent : ui::kBorderIdle);
                    const wchar_t* label = dis->CtlID == kIdBtnLanguageKorean ? L"한국어" : L"English";
                    ui::DrawTextIn(dc, label, rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE, selected ? RGB(255, 255, 255) : ui::kText, ui::font);
                    handled = true;
                    return TRUE;
                }

                if (dis->CtlID == kIdChkDarkMode || dis->CtlID == kIdChkAutoFit || dis->CtlID == kIdChkBookmarkBar ||
                    dis->CtlID == kIdChkDetailsHeader || dis->CtlID == kIdChkDetailsHeaderText || dis->CtlID == kIdChkMiniAlwaysOnTop) {
                    const bool checked = dis->CtlID == kIdChkDarkMode            ? darkChecked_
                                         : dis->CtlID == kIdChkAutoFit            ? autoFitChecked_
                                         : dis->CtlID == kIdChkBookmarkBar        ? bookmarkBarChecked_
                                         : dis->CtlID == kIdChkMiniAlwaysOnTop    ? miniAlwaysOnTopChecked_
                                         : dis->CtlID == kIdChkDetailsHeader      ? hideDetailsHeaderChecked_
                                                                                 : hideDetailsHeaderTextChecked_;
                    ui::FillRectColor(dc, rc, ui::kPanelBg);
                    // 체크박스 상자
                    RECT box{rc.left + ui::S(2), rc.top + ui::S(3), rc.left + ui::S(18), rc.top + ui::S(19)};
                    ui::FillRectColor(dc, box, checked ? ui::kAccent : ui::kFieldBg);
                    ui::FrameRectColor(dc, box, checked ? ui::kAccent : ui::kBorderIdle);
                    if (checked) {
                        HPEN pen = CreatePen(PS_SOLID, ui::S(2), RGB(255, 255, 255));
                        HGDIOBJ oldPen = SelectObject(dc, pen);
                        MoveToEx(dc, box.left + ui::S(3), box.top + ui::S(8), nullptr);
                        LineTo(dc, box.left + ui::S(6), box.top + ui::S(12));
                        LineTo(dc, box.left + ui::S(13), box.top + ui::S(4));
                        SelectObject(dc, oldPen);
                        DeleteObject(pen);
                    }
                    RECT tr{rc.left + ui::S(24), rc.top, rc.right, rc.bottom};
                    wchar_t chkText[64]{};
                    GetWindowTextW(dis->hwndItem, chkText, 64);
                    ui::DrawTextIn(dc, chkText, tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE, ui::kText, ui::font);
                    handled = true;
                    return TRUE;
                }

                if (dis->CtlID == IDOK || dis->CtlID == IDCANCEL || dis->CtlID == kIdBtnChangeShortcut || dis->CtlID == kIdBtnResetShortcut ||
                    dis->CtlID == kIdBtnPickFont || dis->CtlID == kIdBtnDefaultFont) {
                    bool isDefault = (dis->CtlID == IDOK);
                    bool isPressed = (dis->itemState & ODS_SELECTED) != 0;
                    COLORREF bg = isPressed ? ui::kPressed : isDefault ? ui::kAccent : ui::kButtonBg;
                    COLORREF border = isDefault ? ui::kAccent : ui::kButtonBorder;
                    COLORREF textCol = isDefault ? RGB(255, 255, 255) : ui::kText;
                    ui::FillRectColor(dc, rc, bg);
                    ui::FrameRectColor(dc, rc, border);
                    wchar_t btnText[64]{};
                    GetWindowTextW(dis->hwndItem, btnText, 64);
                    ui::DrawTextIn(dc, btnText, rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE, textCol, ui::font);
                    handled = true;
                    return TRUE;
                }
                break;
            }
            case WM_CTLCOLORSTATIC: {
                HDC hdc = reinterpret_cast<HDC>(wParam);
                HWND ctl = reinterpret_cast<HWND>(lParam);
                SetBkMode(hdc, TRANSPARENT);
                SetTextColor(hdc, ui::kText);
                handled = true;
                return reinterpret_cast<LRESULT>(panelBrush_);
            }
            case WM_CTLCOLOREDIT: {
                HDC hdc = reinterpret_cast<HDC>(wParam);
                SetBkColor(hdc, ui::kPanelBg);
                SetTextColor(hdc, ui::kText);
                handled = true;
                return reinterpret_cast<LRESULT>(panelBrush_);
            }
            case WM_CTLCOLORLISTBOX: {
                HDC hdc = reinterpret_cast<HDC>(wParam);
                SetBkColor(hdc, ui::kPanelBg);
                SetTextColor(hdc, ui::kText);
                handled = true;
                return reinterpret_cast<LRESULT>(panelBrush_);
            }
            default: break;
        }
        return 0;
    }

    bool OnOk() override {
        int mv[4] = {0, 0, 0, 0};
        const struct { HWND edit; const wchar_t* msg; } fields[4] = {
            {vert_, L"큰 아이콘의 상하 여백 값은 0에서 300 사이의 숫자를 입력해 주세요."},
            {horiz_, L"큰 아이콘의 좌우 여백 값은 0에서 300 사이의 숫자를 입력해 주세요."},
            {vert2_, L"보통 아이콘의 상하 여백 값은 0에서 300 사이의 숫자를 입력해 주세요."},
            {horiz2_, L"보통 아이콘의 좌우 여백 값은 0에서 300 사이의 숫자를 입력해 주세요."}};
        for (int i = 0; i < 4; ++i) {
            if (!ParseMargin(fields[i].edit, mv[i])) {
                Warn(fields[i].msg, L"설정 오류");
                SwitchCategory(Category::Visual);
                SetFocus(fields[i].edit);
                return false;
            }
        }

        if (!CommitFontEdit()) {
            SwitchCategory(Category::Font);
            return false;
        }

        // 같은 키를 서로 다른 기능에 중복 지정하지 않는다.
        for (size_t i = 0; i < workingShortcuts_.size(); ++i) {
            for (size_t j = i + 1; j < workingShortcuts_.size(); ++j) {
                for (const auto* a : {&workingShortcuts_[i].shortcut, &workingShortcuts_[i].shortcut2})
                    for (const auto* b : {&workingShortcuts_[j].shortcut, &workingShortcuts_[j].shortcut2})
                        if (!a->empty() && EqualsNoCase(*a, *b)) {
                            Warn(L"서로 다른 기능에 동일한 단축키가 지정되어 있습니다.", L"단축키 설정");
                            SwitchCategory(Category::Shortcuts);
                            return false;
                        }
            }
        }
        // 확인 시점에만 변경된 다크 모드 및 설정 적용
        if (darkChecked_ != origDarkMode_) {
            ui::SetDarkMode(darkChecked_);
        }
        auto& settings = SettingsService::Get();
        settings.state.darkMode = darkChecked_;
        settings.state.largeIconMargins = {mv[0], mv[1]};
        settings.state.mediumIconMargins = {mv[2], mv[3]};
        settings.state.shortcuts = workingShortcuts_;
        settings.state.fonts = workFonts_;
        settings.state.miniAlwaysOnTop = miniAlwaysOnTopChecked_;
        settings.state.showBookmarkBar = bookmarkBarChecked_;
        settings.state.showDetailsHeader = !hideDetailsHeaderChecked_;
        settings.state.showDetailsHeaderText = !hideDetailsHeaderTextChecked_;
        settings.state.autoFitFontUi = autoFitChecked_;
        settings.state.language = selectedLanguage_;
        {
            const LRESULT di = SendMessageW(cmbDate_, CB_GETCURSEL, 0, 0);
            settings.state.dateFormat = static_cast<DateFormat>(std::clamp<int>(static_cast<int>(di), 0, 4));
            SetDateFormat(settings.state.dateFormat);
        }
        ui::SetAutoFitFonts(autoFitChecked_);
        ui::SetElementFonts(settings.state.fonts);   // 글꼴 변경을 화면에 적용(호출한 쪽이 다시 그린다)

        std::wstring error;
        if (!settings.Save(&error)) Warn((L"설정을 저장하지 못했습니다: " + error).c_str(), L"설정");

        return true;
    }

private:
    static bool ParseMargin(HWND edit, int& out) {
        std::wstring s = Trim(ui::GetText(edit));
        if (s.empty() || s.size() > 4) return false;
        int v = 0;
        for (wchar_t c : s) {
            if (c < L'0' || c > L'9') return false;
            v = v * 10 + (c - L'0');
        }
        if (v < 0 || v > 300) return false;
        out = v;
        return true;
    }

    ViewMode current_, target_;
    Category activeCategory_ = Category::Visual;
    bool origDarkMode_ = false;
    bool darkChecked_ = false;
    std::vector<ShortcutItem> workingShortcuts_;

    HWND catVisual_ = nullptr;
    HWND catShortcuts_ = nullptr;

    HWND titleTheme_ = nullptr;
    HWND chkDarkMode_ = nullptr;
    HWND titleIcon_ = nullptr;
    HWND lblMargin_ = nullptr;
    HWND vert_ = nullptr;
    HWND lblX_ = nullptr;
    HWND horiz_ = nullptr;
    HWND lblMargin2_ = nullptr, vert2_ = nullptr, lblX2_ = nullptr, horiz2_ = nullptr;

    // 글꼴
    HWND catFont_ = nullptr, titleEtc_ = nullptr, chkBookmarkBar_ = nullptr, chkDetailsHeader_ = nullptr, chkDetailsHeaderText_ = nullptr;
    HWND chkMiniAlwaysOnTop_ = nullptr;
    bool miniAlwaysOnTopChecked_ = false;
    bool bookmarkBarChecked_ = true;
    bool hideDetailsHeaderChecked_ = false, hideDetailsHeaderTextChecked_ = false;
    HWND titleDate_ = nullptr, lblDateFormat_ = nullptr, cmbDate_ = nullptr;
    HWND titleFont_ = nullptr, titleLanguage_ = nullptr, btnLanguageKorean_ = nullptr, btnLanguageEnglish_ = nullptr, edFace_ = nullptr, edSize_ = nullptr;
    HWND btnPickFont_ = nullptr, btnDefaultFont_ = nullptr, chkAutoFit_ = nullptr;
    bool autoFitChecked_ = false;
    UiLanguage selectedLanguage_ = UiLanguage::Korean;
    std::vector<FontSetting> workFonts_;
    int selFont_ = -1;

    HWND titleKb_ = nullptr;
    struct ShortcutRow {
        HWND label = nullptr;
        HWND edit[2] = {nullptr, nullptr};
    };
    std::vector<ShortcutRow> shortcutRows_;
    int shortcutTop_ = 0;   // 맨 위에 보이는 줄 번호
    bool draggingSb_ = false;
    int sbGrabY_ = 0;
    std::vector<HWND> shortcutControls_;
    std::vector<HWND> shortcutEdits_;
    HWND btnResetSc_ = nullptr;

    HBRUSH panelBrush_ = nullptr;
};

// ---------- 폴더 그룹 수정 ----------
class GroupEditDlg final : public Dialog {
public:
    explicit GroupEditDlg(FolderGroup& g) : g_(g), paths_(g.paths) {}

protected:
    void OnCreate() override {
        MakeLabel(hwnd_, L"그룹 이름", 14, 12, 300, 18);
        name_ = MakeEdit(hwnd_, g_.name, 14, 32, 462, 26, kIdEdit1);
        MakeLabel(hwnd_, L"포함된 폴더 목록", 14, 68, 300, 18);
        list_ = MakeControl(hwnd_, L"LISTBOX", L"", WS_BORDER | WS_TABSTOP | WS_VSCROLL | WS_HSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, 14, 88, 462, 150, kIdList);
        MakeButton(hwnd_, L"폴더 추가", 14, 246, 78, 26, kIdAdd);
        MakeButton(hwnd_, L"폴더 수정", 98, 246, 78, 26, kIdEdit);
        MakeButton(hwnd_, L"폴더 삭제", 182, 246, 78, 26, kIdRemove);
        MakeButton(hwnd_, L"▲", 270, 246, 30, 26, kIdUp);
        MakeButton(hwnd_, L"▼", 304, 246, 30, 26, kIdDown);
        MakeButton(hwnd_, L"저장", 316, 288, 75, 28, IDOK, true);
        MakeButton(hwnd_, L"취소", 400, 288, 75, 28, IDCANCEL);
        Fill(-1);
    }
    void OnShown() override {
        SetFocus(name_);
        SendMessageW(name_, EM_SETSEL, 0, -1);
    }
    void OnCommand(int id) override {
        int idx = static_cast<int>(SendMessageW(list_, LB_GETCURSEL, 0, 0));
        switch (id) {
            case kIdAdd: {
                std::wstring picked;
                if (PickFolder(hwnd_, L"그룹에 추가할 폴더 선택", L"", picked)) {
                    paths_.push_back(picked);
                    Fill(static_cast<int>(paths_.size()) - 1);
                }
                break;
            }
            case kIdEdit: {
                if (idx < 0 || idx >= static_cast<int>(paths_.size())) {
                    ShowLocalizedMessageBoxW(hwnd_, L"수정할 폴더를 선택하세요.", L"폴더 수정", MB_OK | MB_ICONINFORMATION);
                    break;
                }
                std::wstring picked;
                const std::wstring& current = paths_[static_cast<size_t>(idx)];
                if (PickFolder(hwnd_, L"변경할 폴더 선택", IsDirectoryPath(current) ? current : L"", picked)) {
                    paths_[static_cast<size_t>(idx)] = picked;
                    Fill(idx);
                }
                break;
            }
            case kIdRemove:
                if (idx < 0 || idx >= static_cast<int>(paths_.size())) {
                    ShowLocalizedMessageBoxW(hwnd_, L"삭제할 폴더를 선택하세요.", L"폴더 삭제", MB_OK | MB_ICONINFORMATION);
                } else {
                    paths_.erase(paths_.begin() + idx);
                    Fill(paths_.empty() ? -1 : std::min(idx, static_cast<int>(paths_.size()) - 1));
                }
                break;
            case kIdUp:
                if (idx > 0) {
                    std::swap(paths_[static_cast<size_t>(idx)], paths_[static_cast<size_t>(idx - 1)]);
                    Fill(idx - 1);
                }
                break;
            case kIdDown:
                if (idx >= 0 && idx < static_cast<int>(paths_.size()) - 1) {
                    std::swap(paths_[static_cast<size_t>(idx)], paths_[static_cast<size_t>(idx + 1)]);
                    Fill(idx + 1);
                }
                break;
            default: break;
        }
    }
    bool OnOk() override {
        std::wstring name = Trim(ui::GetText(name_));
        if (name.empty()) {
            Warn(L"그룹 이름을 입력하세요.", L"폴더 그룹 수정");
            SetFocus(name_);
            return false;
        }
        // 폴더 순서가 바뀌거나 삭제되면 탭별 보기 모드 및 색상 목록도 같은 순서로 맞춘다.
        std::vector<ViewMode> newModes;
        std::vector<uint32_t> newColors;
        std::vector<ColumnWidths> newColumns;
        for (const auto& p : paths_) {
            ViewMode m = g_.mode;
            uint32_t c = CLR_INVALID;
            ColumnWidths cw;
            for (size_t i = 0; i < g_.paths.size(); ++i) {
                if (EqualsNoCase(g_.paths[i], p)) {
                    if (i < g_.modes.size()) m = g_.modes[i];
                    if (i < g_.colors.size()) c = g_.colors[i];
                    if (i < g_.columns.size()) cw = g_.columns[i];
                }
            }
            newModes.push_back(m);
            newColors.push_back(c);
            newColumns.push_back(cw);
        }
        g_.name = name;
        g_.paths = paths_;
        g_.modes = newModes;
        g_.colors = newColors;
        g_.columns = newColumns;
        return true;
    }

private:
    void Fill(int select) {
        SendMessageW(list_, LB_RESETCONTENT, 0, 0);
        for (const auto& p : paths_) SendMessageW(list_, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(p.c_str()));
        if (select >= 0) SendMessageW(list_, LB_SETCURSEL, static_cast<WPARAM>(select), 0);
    }
    FolderGroup& g_;
    std::vector<std::wstring> paths_;
    HWND name_ = nullptr, list_ = nullptr;
};

// ---------- 폴더 그룹 관리 ----------
class GroupManagerDlg final : public Dialog {
protected:
    void OnCreate() override {
        MakeLabel(hwnd_, L"저장된 폴더 그룹 목록", 14, 12, 300, 18);
        list_ = MakeControl(hwnd_, L"LISTBOX", L"", WS_BORDER | WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, 14, 34, 330, 170, kIdList);
        MakeButton(hwnd_, L"수정", 14, 214, 72, 26, kIdEdit);
        MakeButton(hwnd_, L"삭제", 92, 214, 72, 26, kIdRemove);
        MakeButton(hwnd_, L"닫기", 272, 214, 72, 26, IDOK, true);
        Fill(-1);
    }
    bool OnOk() override { return true; }
    void OnCommand(int id) override {
        auto& settings = SettingsService::Get();
        int idx = static_cast<int>(SendMessageW(list_, LB_GETCURSEL, 0, 0));
        bool valid = idx >= 0 && idx < static_cast<int>(settings.state.folderGroups.size());
        if (id == kIdEdit) {
            if (!valid) {
                ShowLocalizedMessageBoxW(hwnd_, L"수정할 그룹을 선택하세요.", L"폴더 그룹 관리", MB_OK | MB_ICONINFORMATION);
                return;
            }
            FolderGroup copy = settings.state.folderGroups[static_cast<size_t>(idx)];
            if (FolderGroupEditDialog(hwnd_, copy)) {
                settings.state.folderGroups[static_cast<size_t>(idx)] = copy;
                Save();
                Fill(idx);
            }
        } else if (id == kIdRemove) {
            if (!valid) {
                ShowLocalizedMessageBoxW(hwnd_, L"삭제할 그룹을 선택하세요.", L"폴더 그룹 관리", MB_OK | MB_ICONINFORMATION);
                return;
            }
            const std::wstring& name = settings.state.folderGroups[static_cast<size_t>(idx)].name;
            if (ShowLocalizedMessageBoxW(hwnd_, (L"폴더 그룹 '" + name + L"'을(를) 삭제하시겠습니까?").c_str(), L"폴더 그룹 삭제", MB_YESNO | MB_ICONQUESTION) == IDYES) {
                settings.state.folderGroups.erase(settings.state.folderGroups.begin() + idx);
                Save();
                Fill(-1);
            }
        }
    }

private:
    void Save() {
        std::wstring error;
        if (!SettingsService::Get().Save(&error)) Warn((L"설정을 저장하지 못했습니다: " + error).c_str(), L"폴더 그룹 관리");
    }
    void Fill(int select) {
        SendMessageW(list_, LB_RESETCONTENT, 0, 0);
        for (const auto& g : SettingsService::Get().state.folderGroups) {
            std::wstring line = g.name + L"  (폴더 " + std::to_wstring(g.paths.size()) + L"개)";
            SendMessageW(list_, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(line.c_str()));
        }
        if (select >= 0) SendMessageW(list_, LB_SETCURSEL, static_cast<WPARAM>(select), 0);
    }
    HWND list_ = nullptr;
};

}  // namespace

bool InputDialog(HWND owner, const wchar_t* title, const wchar_t* prompt, std::wstring& text, int selStart, int selEnd,
                 const wchar_t* okLabel, const NameValidator& validate) {
    InputDlg dlg(prompt, text, selStart, selEnd, okLabel, validate);
    return dlg.Run(owner, title, 420, 146);
}

bool BookmarkDialog(HWND owner, Bookmark& bookmark) {
    BookmarkDlg dlg(bookmark);
    return dlg.Run(owner, L"북마크 수정", 440, 176);
}

bool SettingsDialog(HWND owner, ViewMode currentMode) {
    SettingsDlg dlg(currentMode);
    return dlg.Run(owner, L"설정", 620, 400);
}

bool FolderGroupEditDialog(HWND owner, FolderGroup& group) {
    GroupEditDlg dlg(group);
    return dlg.Run(owner, L"폴더 그룹 수정", 490, 334);
}

void FolderGroupManagerDialog(HWND owner) {
    GroupManagerDlg dlg;
    dlg.Run(owner, L"폴더 그룹 관리", 358, 258);
}

bool PickFolder(HWND owner, const wchar_t* title, const std::wstring& initial, std::wstring& out) {
    IFileOpenDialog* dlg = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg))) || !dlg) return false;
    DWORD options = 0;
    dlg->GetOptions(&options);
    dlg->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
    dlg->SetTitle(title);
    if (!initial.empty()) {
        IShellItem* item = nullptr;
        if (SUCCEEDED(SHCreateItemFromParsingName(initial.c_str(), nullptr, IID_PPV_ARGS(&item))) && item) {
            dlg->SetFolder(item);
            item->Release();
        }
    }
    bool ok = false;
    if (SUCCEEDED(dlg->Show(owner))) {
        IShellItem* result = nullptr;
        if (SUCCEEDED(dlg->GetResult(&result)) && result) {
            PWSTR p = nullptr;
            if (SUCCEEDED(result->GetDisplayName(SIGDN_FILESYSPATH, &p)) && p) {
                out = p;
                ok = !out.empty();
                CoTaskMemFree(p);
            }
            result->Release();
        }
    }
    dlg->Release();
    return ok;
}

}  // namespace ft
