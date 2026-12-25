// 설정 데이터 모델과 JSON 변환. C# 버전의 settings.json 과 같은 속성 이름을 사용하므로 그대로 읽을 수 있다.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ft {

enum class ViewMode : int { Details = 0, LargeIcons = 1, MediumIcons = 2 };
enum class UiLanguage : int { Korean, English };
// 파일 목록의 날짜 표시 형식 (설정 > 텍스트 > 날짜)
enum class DateFormat : int { Full, DateOnly, ShortFull, SlashFull, SlashDate };

// 자세히 보기의 크기/날짜 열 너비(DIP). 이름 열은 남는 폭을 쓰므로 저장하지 않는다.
struct ColumnWidths {
    int size = 110;
    int modified = 160;
};

struct Bookmark {
    std::wstring name;
    std::wstring path;
    ColumnWidths columns;   // 이 북마크를 열 때 쓰는 열 너비
};

struct FolderGroup {
    std::wstring name;
    std::vector<std::wstring> paths;
    ViewMode mode = ViewMode::Details;
    std::vector<ViewMode> modes;
    std::vector<uint32_t> colors;
    std::vector<ColumnWidths> columns;   // 경로(탭)마다의 열 너비
};

struct TabState {
    std::wstring path;
    ViewMode mode = ViewMode::Details;
    ColumnWidths columns;
};

struct PaneState {
    std::vector<TabState> tabs;
    int selectedIndex = 0;
};

struct IconMargins {
    int vertical = 10;
    int horizontal = 16;
};

struct ShortcutItem {
    std::string id;
    std::wstring name;
    std::wstring shortcut;
    std::wstring shortcut2{};
};

std::vector<ShortcutItem> DefaultShortcuts();
bool IsFixedShortcutKey(unsigned int key, bool ctrl, bool alt, bool shift);
bool IsFixedShortcut(const std::wstring& shortcut);
bool MatchShortcut(const std::wstring& shortcutStr, unsigned int key, bool ctrl, bool alt, bool shift);

// 화면 요소별 글꼴(설정 > 외형 > 글꼴). 크기는 96dpi 기준 픽셀.
enum class FontElement : int { Tab, Address, Bookmark, Header, Name, Size, Date, Status, Count };
constexpr int kFontElementCount = static_cast<int>(FontElement::Count);
struct FontSetting {
    std::wstring face = L"Segoe UI";
    int size = 11;
};
const wchar_t* FontElementLabel(FontElement e);   // 화면에 보이는 이름(탭바, 주소표시줄, ...)
FontSetting DefaultFont(FontElement e);
std::vector<FontSetting> DefaultFonts();

struct AppSettings {
    std::vector<Bookmark> bookmarks;
    std::vector<FolderGroup> folderGroups;
    PaneState left;
    PaneState right;
    bool dualPane = false;
    IconMargins largeIconMargins;
    IconMargins mediumIconMargins{4, 6};
    std::vector<ShortcutItem> shortcuts = DefaultShortcuts();
    std::optional<double> windowWidth;       // DIP 단위(C# 버전과 동일)
    std::optional<double> windowHeight;
    std::optional<double> miniWindowWidth;
    std::optional<double> miniWindowHeight;
    std::optional<double> dualWindowWidth;
    std::optional<double> leftPaneWidth;
    std::optional<double> rightPaneWidth;
    bool isMaximized = false;
    bool darkMode = false;
    bool miniAlwaysOnTop = false;                     // 미니모드에서만 창을 항상 위에 표시
    bool showBookmarkBar = false;                      // 북마크 줄 표시
    bool showDetailsHeader = true;                     // 자세히 모드일 때 열 제목 표시
    bool showDetailsHeaderText = true;                 // 자세히 모드일 때 열 텍스트 표시
    bool autoFitFontUi = false;                        // 글꼴 크기에 맞춰 줄 높이를 자동 조절
    UiLanguage language = UiLanguage::Korean;
    DateFormat dateFormat = DateFormat::SlashFull;     // 기본: 00/01/01 20:00
    std::vector<FontSetting> fonts = DefaultFonts();   // FontElement 순서, 항상 kFontElementCount 개
};

ViewMode ClampViewMode(int value);

// 문법 오류면 JsonError. 값 형식이 틀린 속성은 기본값으로 둔다.
AppSettings ParseSettings(std::string_view json);
std::string SerializeSettings(const AppSettings& settings);

}  // namespace ft
