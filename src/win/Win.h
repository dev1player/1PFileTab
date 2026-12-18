// Windows 전용 공통 헤더: 시스템 헤더, 사용자 정의 메시지, 색상/DPI/글꼴, 그리기 도우미
#pragma once

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <objbase.h>
#include <ole2.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <shobjidl.h>

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "../core/FileEntry.h"
#include "../core/NavigationHistory.h"
#include "../core/PathRules.h"
#include "../core/Settings.h"
#include "../core/Text.h"

namespace ft {

// ---- 사용자 정의 창 메시지 (모두 메인 창으로 전달) ----
enum : UINT {
    WM_FT_DIRREAD = WM_APP + 1,   // lParam = DirResult* (수신자가 소유)
    WM_FT_FSCHANGE,               // wParam = 감시 세대, lParam = 감시 창 HWND
    WM_FT_IMAGES,                 // 새 이미지가 준비됨
    WM_FT_OPDONE,                 // lParam = OpResult* (수신자가 소유)
};

enum class FileAction { Open, Copy, Cut, Paste, Delete, Rename, PermanentDelete };

struct OpResult {
    bool ok = false;
    std::wstring error;
};

std::wstring TranslateUiText(std::wstring_view text);
std::wstring TranslateUiMessage(std::wstring_view text);

inline BOOL AppendLocalizedMenuW(HMENU menu, UINT flags, UINT_PTR item, const wchar_t* text) {
    const std::wstring translated = TranslateUiText(text ? text : L"");
    return ::AppendMenuW(menu, flags, item, translated.c_str());
}
inline BOOL AppendLocalizedMenuW(HMENU menu, UINT flags, UINT_PTR item, const std::wstring& text) {
    const std::wstring translated = TranslateUiText(text);
    return ::AppendMenuW(menu, flags, item, translated.c_str());
}
inline int ShowLocalizedMessageBoxW(HWND owner, const wchar_t* text, const wchar_t* title, UINT type) {
    const std::wstring translatedText = TranslateUiMessage(text ? text : L"");
    const std::wstring translatedTitle = TranslateUiText(title ? title : L"");
    return ::MessageBoxW(owner, translatedText.c_str(), translatedTitle.c_str(), type);
}

extern HWND g_mainWnd;   // 메인 창(비동기 작업 완료 메시지 수신)

namespace ui {

// ---- 색상 (동적 테마 지원) ----
extern COLORREF kWindowBg;
extern COLORREF kPanelBg;
extern COLORREF kStripBg;
extern COLORREF kFieldBg;
extern COLORREF kFieldBorder;
extern COLORREF kAddressBg;
extern COLORREF kAddressBorder;
extern COLORREF kBorder;
extern COLORREF kBorderIdle;
extern COLORREF kAccent;
extern COLORREF kText;
extern COLORREF kTextDim;
extern COLORREF kStatusText;
extern COLORREF kButtonBg;
extern COLORREF kButtonBorder;
extern COLORREF kHover;
extern COLORREF kPressed;
extern COLORREF kRowAlt;
extern COLORREF kSelectFill;
extern COLORREF kSelectBorder;
extern COLORREF kSelectFillInactive;
extern COLORREF kHeaderBg;

void SetDarkMode(bool dark);
bool IsDarkMode();
void ApplyWindowTheme(HWND hwnd);

// ---- DPI / 글꼴 (프로세스는 PerMonitorV2, 모든 창이 같은 DPI 를 쓴다고 가정) ----
extern UINT dpi;
extern HFONT font;
extern HFONT fontBold;
extern HFONT fontSmall;   // 열 제목 등 작은 글자
inline int S(int v) { return MulDiv(v, static_cast<int>(dpi), 96); }
void SetDpi(UINT newDpi);   // 글꼴을 다시 만든다
// 화면 요소별 글꼴(설정 > 외형 > 글꼴). bold 는 같은 글꼴의 굵은 모양(선택된 탭 제목 등).
HFONT ElementFont(FontElement e, bool bold = false);
void SetAutoFitFonts(bool on);   // true 면 FitHeight 가 글꼴 크기에 비례해 줄 높이를 늘이고 줄인다
int FitHeight(FontElement e, int baseDip);   // 요소 줄의 높이(화면 px). 자동 조절이 꺼져 있으면 S(baseDip)
void SetElementFonts(const std::vector<FontSetting>& fonts);   // 설정이 바뀌면 호출해 글꼴을 다시 만든다

// ---- 그리기 도우미 ----
void FillRectColor(HDC dc, const RECT& rc, COLORREF color);
void FrameRectColor(HDC dc, const RECT& rc, COLORREF color, int thickness = 1);
void DrawTextIn(HDC dc, const std::wstring& text, RECT rc, UINT flags, COLORREF color, HFONT f = nullptr, bool translateUi = true);
int  TextWidth(HDC dc, const std::wstring& text, HFONT f = nullptr);
int  TextHeight(HDC dc, HFONT f = nullptr);
inline bool PtIn(const RECT& rc, int x, int y) { POINT p{x, y}; return PtInRect(&rc, p) != FALSE; }
inline int RcW(const RECT& rc) { return rc.right - rc.left; }
inline int RcH(const RECT& rc) { return rc.bottom - rc.top; }

std::wstring GetText(HWND hwnd);
void ShowError(HWND owner, const std::wstring& message, const wchar_t* title = L"1P FileTab");
bool Confirm(HWND owner, const std::wstring& message, const wchar_t* title);

}  // namespace ui

// 260자를 넘는 경로를 위해 \\?\ 접두사를 붙인다(이미 있거나 짧으면 그대로).
std::wstring LongPath(const std::wstring& path);

// 환경 변수 확장(PathRules 훅용)
std::wstring ExpandEnv(const std::wstring& s);
std::wstring KnownFolder(const GUID& id);          // SHGetKnownFolderPath 래퍼
std::wstring FormatWin32Error(DWORD code);
void SetDateFormat(DateFormat f);                   // 설정 > 텍스트 > 날짜
std::wstring FormatModified(int64_t fileTime);     // "yyyy-MM-dd HH:mm" (지역 시간)

}  // namespace ft
