#include "SearchBar.h"
#include "SearchIcons.h"
#include <commctrl.h>
#include <windowsx.h>
#include <algorithm>

namespace ft {

    namespace {
        const wchar_t* kSearchBarClass = L"1PFileTabSearchBar";
        const wchar_t* kFilterPopupClass = L"1PFileTabFilterPopup";
        constexpr UINT_PTR kEditSubclassId = 101;

        enum FilterId : int {
            kIdTypeCombo = 301,
            kIdSubfoldersChk = 302,
            kIdContentEdit = 303,
            kIdSearchBtn = 304
        };
    }  // namespace

    // ======================= Filter Popup =======================

    class FilterPopup {
    public:
        static HWND Create(HWND parent, SearchBar* bar, const TabSearchState& state) {
            auto* fp = new FilterPopup(bar, state);
            HINSTANCE inst = GetModuleHandleW(nullptr);
            HWND hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, kFilterPopupClass, L"",
                WS_POPUP | WS_CLIPCHILDREN, 0, 0, 10, 10, parent, nullptr, inst, fp);
            if (!hwnd) {
                delete fp;
                return nullptr;
            }
            return hwnd;
        }

        ~FilterPopup() {
            if (bgBrush_) DeleteObject(bgBrush_);
            if (editBrush_) DeleteObject(editBrush_);
        }

    private:
        explicit FilterPopup(SearchBar* bar, const TabSearchState& state) : bar_(bar), state_(state) {}

        static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
            FilterPopup* self;
            if (msg == WM_NCCREATE) {
                auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
                self = static_cast<FilterPopup*>(cs->lpCreateParams);
                self->hwnd_ = hwnd;
                SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
            }
            else {
                self = reinterpret_cast<FilterPopup*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
            }
            if (!self) return DefWindowProcW(hwnd, msg, wParam, lParam);
            return self->HandleMessage(msg, wParam, lParam);
        }

        HBRUSH EnsureBgBrush() {
            if (!bgBrush_) bgBrush_ = CreateSolidBrush(ui::kPanelBg);
            return bgBrush_;
        }

        HBRUSH EnsureEditBrush() {
            if (!editBrush_) editBrush_ = CreateSolidBrush(ui::kFieldBg);
            return editBrush_;
        }

        LRESULT HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam) {
            switch (msg) {
            case WM_CREATE:
                ui::ApplyWindowTheme(hwnd_);
                CreateControls();
                return 0;
            case WM_ERASEBKGND:
                return 1;
            case WM_PAINT: {
                PAINTSTRUCT ps;
                HDC dc = BeginPaint(hwnd_, &ps);
                RECT rc{};
                GetClientRect(hwnd_, &rc);
                ui::FillRectColor(dc, rc, ui::kPanelBg);
                ui::FrameRectColor(dc, rc, ui::kFieldBorder);
                EndPaint(hwnd_, &ps);
                return 0;
            }
            case WM_ACTIVATE:
                if (LOWORD(wParam) == WA_INACTIVE) {
                    SaveAndClose(false);
                }
                return 0;
            case WM_COMMAND:
                if (LOWORD(wParam) == kIdSubfoldersChk && HIWORD(wParam) == BN_CLICKED) {
                    state_.searchSubfolders = !state_.searchSubfolders;
                    InvalidateRect(chkSub_, nullptr, FALSE);
                    return 0;
                }
                if (LOWORD(wParam) == kIdSearchBtn) {
                    SaveAndClose(true);
                    return 0;
                }
                break;
            case WM_DRAWITEM: {
                auto* dis = reinterpret_cast<DRAWITEMSTRUCT*>(lParam);
                if (!dis) break;
                HDC dc = dis->hDC;
                RECT rc = dis->rcItem;
                if (dis->CtlID == kIdSubfoldersChk) {
                    ui::FillRectColor(dc, rc, ui::kPanelBg);
                    const int boxSz = ui::S(15);
                    const int boxTop = rc.top + (ui::RcH(rc) - boxSz) / 2;
                    RECT box{ rc.left + ui::S(2), boxTop, rc.left + ui::S(2) + boxSz, boxTop + boxSz };
                    ui::FillRectColor(dc, box, state_.searchSubfolders ? ui::kAccent : ui::kFieldBg);
                    ui::FrameRectColor(dc, box, state_.searchSubfolders ? ui::kAccent : ui::kBorderIdle);
                    if (state_.searchSubfolders) {
                        HPEN pen = CreatePen(PS_SOLID, std::max(1, ui::S(2)), RGB(255, 255, 255));
                        HGDIOBJ oldPen = SelectObject(dc, pen);
                        MoveToEx(dc, box.left + ui::S(3), box.top + ui::S(7), nullptr);
                        LineTo(dc, box.left + ui::S(6), box.top + ui::S(11));
                        LineTo(dc, box.left + ui::S(12), box.top + ui::S(4));
                        SelectObject(dc, oldPen);
                        DeleteObject(pen);
                    }
                    RECT tr{ box.right + ui::S(6), rc.top, rc.right, rc.bottom };
                    wchar_t chkText[64]{};
                    GetWindowTextW(dis->hwndItem, chkText, 64);
                    ui::DrawTextIn(dc, chkText, tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE, ui::kText, ui::font);
                    return TRUE;
                }
                if (dis->CtlID == kIdSearchBtn) {
                    const bool isPressed = (dis->itemState & ODS_SELECTED) != 0;
                    const COLORREF bg = isPressed ? ui::kPressed : ui::kButtonBg;
                    ui::FillRectColor(dc, rc, bg);
                    ui::FrameRectColor(dc, rc, ui::kButtonBorder);
                    wchar_t btnText[64]{};
                    GetWindowTextW(dis->hwndItem, btnText, 64);
                    ui::DrawTextIn(dc, btnText, rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE, ui::kText, ui::font);
                    return TRUE;
                }
                break;
            }
            case WM_CTLCOLORSTATIC:
            case WM_CTLCOLORBTN: {
                HDC dc = reinterpret_cast<HDC>(wParam);
                SetTextColor(dc, ui::kText);
                SetBkColor(dc, ui::kPanelBg);
                return reinterpret_cast<LRESULT>(EnsureBgBrush());
            }
            case WM_CTLCOLOREDIT:
            case WM_CTLCOLORLISTBOX: {
                HDC dc = reinterpret_cast<HDC>(wParam);
                SetTextColor(dc, ui::kText);
                SetBkColor(dc, ui::kFieldBg);
                return reinterpret_cast<LRESULT>(EnsureEditBrush());
            }
            case WM_DESTROY:
                if (tip_) { DestroyWindow(tip_); tip_ = nullptr; }
                if (bgBrush_) { DeleteObject(bgBrush_); bgBrush_ = nullptr; }
                if (editBrush_) { DeleteObject(editBrush_); editBrush_ = nullptr; }
                if (bar_) bar_->OnPopupClosed();
                delete this;
                return 0;
            }
            return DefWindowProcW(hwnd_, msg, wParam, lParam);
        }

        void CreateControls() {
            HINSTANCE inst = GetModuleHandleW(nullptr);
            auto make = [&](const wchar_t* cls, const wchar_t* text, DWORD style, int x, int y, int w, int h, int id) {
                const std::wstring_view className(cls);
                const std::wstring localized = (className == L"STATIC" || className == L"BUTTON") ? TranslateUiText(text ? text : L"") : std::wstring(text ? text : L"");
                HWND c = CreateWindowExW(0, cls, localized.c_str(), WS_CHILD | WS_VISIBLE | style, ui::S(x), ui::S(y), ui::S(w), ui::S(h),
                    hwnd_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), inst, nullptr);
                SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(ui::font), TRUE);
                ui::ApplyWindowTheme(c);
                return c;
                };

            make(L"STATIC", L"유형", SS_LEFT, 14, 14, 40, 20, -1);
            comboType_ = make(L"COMBOBOX", L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, 60, 11, 184, 150, kIdTypeCombo);
            for (const wchar_t* label : { L"모든 폴더와 파일", L"모든 파일", L"이미지", L"영상" }) {
                const std::wstring localized = TranslateUiText(label);
                SendMessageW(comboType_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(localized.c_str()));
            }
            SendMessageW(comboType_, CB_SETCURSEL, static_cast<WPARAM>(state_.type), 0);

            chkSub_ = make(L"BUTTON", L"하위 폴더 검색", WS_TABSTOP | BS_OWNERDRAW, 14, 46, 230, 24, kIdSubfoldersChk);

            HWND lblContent = make(L"STATIC", L"포함 문자", SS_LEFT | SS_NOTIFY, 14, 78, 62, 20, -1);
            editContent_ = make(L"EDIT", state_.contentQuery.c_str(), WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL, 80, 76, 164, 24, kIdContentEdit);

            tip_ = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP,
                CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, hwnd_, nullptr, inst, nullptr);
            if (tip_) {
                TOOLINFOW ti{};
                ti.cbSize = sizeof(ti);
                ti.uFlags = TTF_SUBCLASS | TTF_IDISHWND;
                ti.hwnd = hwnd_;
                ti.lpszText = const_cast<LPWSTR>(L"텍스트 파일 내 포함 문자 검색");

                ti.uId = reinterpret_cast<UINT_PTR>(lblContent);
                SendMessageW(tip_, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&ti));

                ti.uId = reinterpret_cast<UINT_PTR>(editContent_);
                SendMessageW(tip_, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&ti));
            }

            make(L"BUTTON", L"검색", WS_TABSTOP | BS_OWNERDRAW, 174, 108, 70, 26, kIdSearchBtn);
        }

        void SaveAndClose(bool triggerSearch) {
            if (!hwnd_) return;
            int typeIdx = static_cast<int>(SendMessageW(comboType_, CB_GETCURSEL, 0, 0));
            if (typeIdx >= 0 && typeIdx <= 3) state_.type = static_cast<SearchType>(typeIdx);

            int len = GetWindowTextLengthW(editContent_);
            std::wstring content(len + 1, L'\0');
            GetWindowTextW(editContent_, content.data(), len + 1);
            content.resize(len);
            state_.contentQuery = content;

            auto& g = GlobalSearchOptions();
            g.type = state_.type;
            g.searchSubfolders = state_.searchSubfolders;
            g.contentQuery = state_.contentQuery;

            HWND w = hwnd_;
            hwnd_ = nullptr;
            DestroyWindow(w);

            if (bar_) {
                bar_->OnPopupClosed();
                bar_->SetState(state_);
                if (triggerSearch) {
                    bar_->Focus();
                    bar_->CommitSearch();
                }
            }
        }

        HWND hwnd_ = nullptr;
        SearchBar* bar_ = nullptr;
        TabSearchState state_;
        HWND comboType_ = nullptr;
        HWND chkSub_ = nullptr;
        HWND editContent_ = nullptr;
        HWND tip_ = nullptr;
        HBRUSH bgBrush_ = nullptr;
        HBRUSH editBrush_ = nullptr;

        friend class SearchBar;
    };

    // ======================= SearchBar =======================

    bool SearchBar::RegisterWindowClass(HINSTANCE instance) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof wc;
        wc.style = CS_DBLCLKS;
        wc.lpfnWndProc = &SearchBar::WndProc;
        wc.hInstance = instance;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = nullptr;
        wc.lpszClassName = kSearchBarClass;
        if (!RegisterClassExW(&wc)) return false;

        WNDCLASSEXW pc{};
        pc.cbSize = sizeof pc;
        pc.lpfnWndProc = &FilterPopup::WndProc;
        pc.hInstance = instance;
        pc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        pc.hbrBackground = nullptr;
        pc.lpszClassName = kFilterPopupClass;
        return RegisterClassExW(&pc) != 0;
    }

    SearchBar* SearchBar::Create(HWND parent, Callbacks cb) {
        auto* bar = new SearchBar();
        bar->cb_ = std::move(cb);
        HINSTANCE inst = GetModuleHandleW(nullptr);
        bar->hwnd_ = CreateWindowExW(0, kSearchBarClass, L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_TABSTOP,
            0, 0, 10, 10, parent, nullptr, inst, bar);
        if (!bar->hwnd_) {
            delete bar;
            return nullptr;
        }

        bar->edit_ = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
            0, 0, 10, 10, bar->hwnd_, reinterpret_cast<HMENU>(101), inst, nullptr);
        if (bar->edit_) {
            SendMessageW(bar->edit_, WM_SETFONT, reinterpret_cast<WPARAM>(ui::font), TRUE);
            ui::ApplyWindowTheme(bar->edit_);
            SetWindowSubclass(bar->edit_, &SearchBar::EditProc, kEditSubclassId, reinterpret_cast<DWORD_PTR>(bar));
        }
        bar->RebuildEditBrush();
        bar->LayoutChildren();
        return bar;
    }

    SearchBar::~SearchBar() {
        if (popup_) DestroyWindow(popup_);
        if (editBrush_) {
            DeleteObject(editBrush_);
            editBrush_ = nullptr;
        }
        if (hwnd_) {
            SetWindowLongPtrW(hwnd_, GWLP_USERDATA, 0);
            DestroyWindow(hwnd_);
        }
    }

    void SearchBar::RebuildEditBrush() {
        if (editBrush_ && editBrushColor_ == ui::kFieldBg) return;
        if (editBrush_) DeleteObject(editBrush_);
        editBrushColor_ = ui::kFieldBg;
        editBrush_ = CreateSolidBrush(editBrushColor_);
    }

    LRESULT CALLBACK SearchBar::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        SearchBar* self;
        if (msg == WM_NCCREATE) {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
            self = static_cast<SearchBar*>(cs->lpCreateParams);
            self->hwnd_ = hwnd;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        }
        else {
            self = reinterpret_cast<SearchBar*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        }
        if (!self) return DefWindowProcW(hwnd, msg, wParam, lParam);
        return self->HandleMessage(msg, wParam, lParam);
    }

    LRESULT CALLBACK SearchBar::EditProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR uIdSubclass, DWORD_PTR dwRefData) {
        auto* self = reinterpret_cast<SearchBar*>(dwRefData);
        if (self) {
            switch (msg) {
            case WM_KEYDOWN:
                if (wParam == VK_RETURN) {
                    self->CommitSearch();
                    return 0;
                }
                if (wParam == VK_ESCAPE) {
                    if (self->cb_.onClose) self->cb_.onClose();
                    else self->CancelSearch();
                    return 0;
                }
                break;
            case WM_CHAR:
                if (wParam == VK_RETURN || wParam == VK_ESCAPE) return 0;
                break;
            case WM_SETFOCUS:
                InvalidateRect(self->hwnd_, nullptr, FALSE);
                break;
            case WM_KILLFOCUS:
                InvalidateRect(self->hwnd_, nullptr, FALSE);
                PostMessageW(self->hwnd_, kMsgCheckFocus, 0, 0);
                break;
            case WM_NCDESTROY:
                RemoveWindowSubclass(hwnd, &SearchBar::EditProc, uIdSubclass);
                break;
            }
        }
        return DefSubclassProc(hwnd, msg, wParam, lParam);
    }

    LRESULT SearchBar::HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam) {
        switch (msg) {
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: Paint(); return 0;
        case WM_SIZE: LayoutChildren(); return 0;
        case WM_COMMAND:
            // 입력창 내용이 바뀔 때마다 알린다(프로그램이 글자를 넣는 경우는 제외)
            if (LOWORD(wParam) == 101 && HIWORD(wParam) == EN_CHANGE && !updating_ && cb_.onTextChanged) {
                wchar_t buf[512]{};
                GetWindowTextW(edit_, buf, 512);
                cb_.onTextChanged(buf);
                return 0;
            }
            break;
        case WM_SETFOCUS:
            if (edit_) SetFocus(edit_);
            return 0;
        case kMsgCheckFocus: {
            if (!IsWindowVisible(hwnd_)) return 0;
            if (popup_ && IsWindow(popup_)) {
                HWND activeWnd = GetActiveWindow();
                HWND focusWnd = GetFocus();
                if (activeWnd == popup_ || (focusWnd && (focusWnd == popup_ || IsChild(popup_, focusWnd)))) {
                    return 0;
                }
            }
            if (!ContainsFocus() && cb_.onClose) {
                cb_.onClose();
            }
            return 0;
        }
        case WM_CTLCOLOREDIT: {
            HDC dc = reinterpret_cast<HDC>(wParam);
            RebuildEditBrush();
            SetTextColor(dc, ui::kText);
            SetBkColor(dc, ui::kFieldBg);
            return reinterpret_cast<LRESULT>(editBrush_);
        }
        case WM_MOUSEMOVE: {
            POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
            bool hotA = PtInRect(&rcAction_, pt) != FALSE;
            bool hotF = PtInRect(&rcFilter_, pt) != FALSE;
            if (hotA != hotAction_ || hotF != hotFilter_) {
                hotAction_ = hotA;
                hotFilter_ = hotF;
                InvalidateRect(hwnd_, nullptr, FALSE);
            }
            if (!trackLeave_) {
                TRACKMOUSEEVENT tme{ sizeof tme, TME_LEAVE, hwnd_, 0 };
                TrackMouseEvent(&tme);
                trackLeave_ = true;
            }
            return 0;
        }
        case WM_MOUSELEAVE:
            trackLeave_ = false;
            if (hotAction_ || hotFilter_) {
                hotAction_ = hotFilter_ = false;
                InvalidateRect(hwnd_, nullptr, FALSE);
            }
            return 0;
        case WM_SETCURSOR: {
            POINT pt;
            GetCursorPos(&pt);
            ScreenToClient(hwnd_, &pt);
            if (PtInRect(&rcAction_, pt) || PtInRect(&rcFilter_, pt)) {
                SetCursor(LoadCursorW(nullptr, IDC_HAND));
                return TRUE;
            }
            break;
        }
        case WM_LBUTTONDOWN: {
            POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
            if (PtInRect(&rcAction_, pt)) {
                if (state_.active) CancelSearch();
                else CommitSearch();
                return 0;
            }
            if (PtInRect(&rcFilter_, pt)) {
                ToggleFilterPopup();
                return 0;
            }
            if (edit_) SetFocus(edit_);
            return 0;
        }
        }
        return DefWindowProcW(hwnd_, msg, wParam, lParam);
    }

    void SearchBar::LayoutChildren() {
        RECT rc{};
        GetClientRect(hwnd_, &rc);
        int h = rc.bottom;
        int btnW = ui::S(22);

        rcFilter_ = { rc.right - btnW - ui::S(3), (h - btnW) / 2, rc.right - ui::S(3), (h + btnW) / 2 };
        rcAction_ = { rcFilter_.left - btnW - ui::S(2), (h - btnW) / 2, rcFilter_.left - ui::S(2), (h + btnW) / 2 };

        int editX = ui::S(8);
        int editW = std::max(10, static_cast<int>(rcAction_.left - editX - ui::S(4)));
        int editH = ui::S(18);
        if (edit_) MoveWindow(edit_, editX, (h - editH) / 2, editW, editH, TRUE);
        InvalidateRect(hwnd_, nullptr, FALSE);
    }

    void SearchBar::Paint() {
        PAINTSTRUCT ps;
        HDC wdc = BeginPaint(hwnd_, &ps);
        RECT rc{};
        GetClientRect(hwnd_, &rc);
        const int w = ui::RcW(rc);
        const int h = ui::RcH(rc);
        if (w <= 0 || h <= 0) {
            EndPaint(hwnd_, &ps);
            return;
        }

        HDC dc = CreateCompatibleDC(wdc);
        HBITMAP bmp = CreateCompatibleBitmap(wdc, w, h);
        HGDIOBJ oldBmp = SelectObject(dc, bmp);

        bool dark = ui::IsDarkMode();
        bool focused = (GetFocus() == edit_ || GetFocus() == hwnd_);

        // 둥근 모서리 바깥 4귀퉁이를 부모 영역(findRect_)과 동일한 색으로 먼저 채운다.
        ui::FillRectColor(dc, rc, ui::kStripBg);

        // 배경 및 테두리
        COLORREF bgCol = ui::kFieldBg;
        COLORREF borderCol = focused ? ui::kAccent : ui::kFieldBorder;

        HBRUSH bgBrush = CreateSolidBrush(bgCol);
        HPEN borderPen = CreatePen(PS_SOLID, 1, borderCol);
        HGDIOBJ oldBrush = SelectObject(dc, bgBrush);
        HGDIOBJ oldPen = SelectObject(dc, borderPen);

        RoundRect(dc, rc.left, rc.top, rc.right, rc.bottom, ui::S(4), ui::S(4));

        SelectObject(dc, oldPen);
        SelectObject(dc, oldBrush);
        DeleteObject(borderPen);
        DeleteObject(bgBrush);

        // Placeholder 표시
        if (edit_ && GetWindowTextLengthW(edit_) == 0 && !focused) {
            RECT phRc = rc;
            phRc.left += ui::S(8);
            phRc.right = rcAction_.left - ui::S(4);
            ui::DrawTextIn(dc, TranslateUiText(L"찾기 (Ctrl+F)"), phRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE, ui::kTextDim, ui::font);
        }

        // 버튼 호버 배경
        auto drawBtnBg = [&](const RECT& r, bool hot) {
            if (!hot) return;
            HBRUSH hb = CreateSolidBrush(ui::kHover);
            HGDIOBJ ob = SelectObject(dc, hb);
            HGDIOBJ op = SelectObject(dc, GetStockObject(NULL_PEN));
            RoundRect(dc, r.left, r.top, r.right, r.bottom, ui::S(4), ui::S(4));
            SelectObject(dc, op);
            SelectObject(dc, ob);
            DeleteObject(hb);
            };

        drawBtnBg(rcAction_, hotAction_);
        drawBtnBg(rcFilter_, hotFilter_);

        HDC scratchDc = CreateCompatibleDC(dc);

        // 1. 동작 아이콘 (돋보기 또는 X)
        int cxA = (rcAction_.left + rcAction_.right) / 2;
        int cyA = (rcAction_.top + rcAction_.bottom) / 2;

        if (state_.active) {
            // 'X' 아이콘
            HPEN iconPen = CreatePen(PS_SOLID, std::max(1, ui::S(2)), ui::kText);
            HGDIOBJ oldP = SelectObject(dc, iconPen);
            int sz = ui::S(4);
            MoveToEx(dc, cxA - sz, cyA - sz, nullptr);
            LineTo(dc, cxA + sz + 1, cyA + sz + 1);
            MoveToEx(dc, cxA + sz, cyA - sz, nullptr);
            LineTo(dc, cxA - sz - 1, cyA + sz + 1);
            SelectObject(dc, oldP);
            DeleteObject(iconPen);
        }
        else {
            // 돋보기 아이콘 (128x128 크기 기반)
            SearchIcons::DrawSearchIcon(dc, scratchDc, rcAction_, dark);
        }

        // 2. 필터/옵션 아이콘 (128x128 크기 기반)
        bool hasFilter = (state_.type != SearchType::All || state_.searchSubfolders || !state_.contentQuery.empty());
        SearchIcons::DrawFilterIcon(dc, scratchDc, rcFilter_, dark, hasFilter);

        if (scratchDc) DeleteDC(scratchDc);

        BitBlt(wdc, 0, 0, w, h, dc, 0, 0, SRCCOPY);
        SelectObject(dc, oldBmp);
        DeleteObject(bmp);
        DeleteDC(dc);

        EndPaint(hwnd_, &ps);
    }

    void SearchBar::CommitSearch() {
        int len = GetWindowTextLengthW(edit_);
        std::wstring text(len + 1, L'\0');
        GetWindowTextW(edit_, text.data(), len + 1);
        text.resize(len);

        state_.ApplyGlobalOptions();

        // 파일명 입력값 없다 + 포함 문자 입력값 없다 상태에서 엔터키 입력 시 검색 종료 혹은 검색 안 함 처리
        if (text.empty() && state_.contentQuery.empty()) {
            if (state_.active) CancelSearch();
            return;
        }

        state_.query = text;
        state_.active = true;
        InvalidateRect(hwnd_, nullptr, FALSE);
        if (cb_.onSearch) cb_.onSearch(state_);
    }

    void SearchBar::CancelSearch() {
        state_.active = false;
        state_.query.clear();
        updating_ = true;
        SetWindowTextW(edit_, L"");
        updating_ = false;
        InvalidateRect(hwnd_, nullptr, FALSE);
        if (cb_.onCancel) cb_.onCancel();
    }

    void SearchBar::Focus() {
        if (edit_) {
            SetFocus(edit_);
            SendMessageW(edit_, EM_SETSEL, 0, -1);
        }
    }

    void SearchBar::SetState(const TabSearchState& state) {
        state_ = state;
        state_.ApplyGlobalOptions();
        if (edit_) {
            updating_ = true;
            SetWindowTextW(edit_, state_.query.c_str());
            updating_ = false;
            if (state_.active) SendMessageW(edit_, EM_SETSEL, 0, -1);
        }
        InvalidateRect(hwnd_, nullptr, FALSE);
    }

    void SearchBar::OnPopupClosed() {
        popup_ = nullptr;
        popupClosedTick_ = GetTickCount64();
        if (hwnd_) PostMessageW(hwnd_, kMsgCheckFocus, 0, 0);
    }

    void SearchBar::ApplyTheme() {
        RebuildEditBrush();
        if (hwnd_) {
            ui::ApplyWindowTheme(hwnd_);
            InvalidateRect(hwnd_, nullptr, TRUE);
        }
        if (edit_) {
            ui::ApplyWindowTheme(edit_);
            InvalidateRect(edit_, nullptr, TRUE);
        }
    }

    void SearchBar::ApplyDpi() {
        if (edit_) SendMessageW(edit_, WM_SETFONT, reinterpret_cast<WPARAM>(ui::font), TRUE);
        LayoutChildren();
    }

    void SearchBar::SetBounds(int x, int y, int w, int h) {
        MoveWindow(hwnd_, x, y, w, h, TRUE);
    }

    void SearchBar::ToggleFilterPopup() {
        if (popup_) {
            DestroyWindow(popup_);
            popup_ = nullptr;
            popupClosedTick_ = GetTickCount64();
            return;
        }

        if (GetTickCount64() - popupClosedTick_ < 250) {
            return;
        }

        state_.ApplyGlobalOptions();
        // 찾기 상자는 패널 맨 아래에 있으므로 옵션 창은 상자 위쪽에 띄운다.
        RECT barRc{};
        GetWindowRect(hwnd_, &barRc);
        const int popupW = ui::S(260);
        const int popupH = ui::S(148);
        int x = barRc.left + rcFilter_.right - popupW;
        int y = barRc.top - popupH - ui::S(4);

        POINT anchor{ barRc.left, barRc.top };
        HMONITOR hMon = MonitorFromPoint(anchor, MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi{ sizeof mi };
        if (GetMonitorInfoW(hMon, &mi)) {
            if (x + popupW > mi.rcWork.right) x = mi.rcWork.right - popupW;
            if (x < mi.rcWork.left) x = mi.rcWork.left;
            if (y < mi.rcWork.top) y = barRc.bottom + ui::S(4);   // 위쪽 공간이 모자라면 아래로
        }

        popup_ = FilterPopup::Create(hwnd_, this, state_);
        if (popup_) {
            MoveWindow(popup_, x, y, popupW, popupH, FALSE);
            ShowWindow(popup_, SW_SHOW);
        }
    }

}  // namespace ft