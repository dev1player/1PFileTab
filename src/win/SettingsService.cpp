#include "SettingsService.h"

#include "../core/Json.h"
#include "FsServices.h"
#include <algorithm>
#include <unordered_map>

namespace ft {

namespace {

bool ReadWholeFile(const std::wstring& file, std::string& out) {
    HANDLE h = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size{};
    bool ok = GetFileSizeEx(h, &size) && size.QuadPart < 64 * 1024 * 1024;
    if (ok) {
        out.resize(static_cast<size_t>(size.QuadPart));
        DWORD got = 0;
        ok = size.QuadPart == 0 || (ReadFile(h, out.data(), static_cast<DWORD>(out.size()), &got, nullptr) && got == out.size());
    }
    CloseHandle(h);
    return ok;
}

bool WriteWholeFile(const std::wstring& file, const std::string& data) {
    HANDLE h = CreateFileW(file.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    bool ok = WriteFile(h, data.data(), static_cast<DWORD>(data.size()), &written, nullptr) && written == data.size();
    ok = FlushFileBuffers(h) && ok;
    CloseHandle(h);
    return ok;
}

}  // namespace

SettingsService& SettingsService::Get() {
    static SettingsService* instance = new SettingsService();
    return *instance;
}

SettingsService::SettingsService() {
    std::wstring dir;
    wchar_t env[MAX_PATH * 2];
    DWORD n = GetEnvironmentVariableW(L"ONEP_FILETAB_SETTINGS_DIR", env, MAX_PATH * 2);
    if (n > 0 && n < MAX_PATH * 2) dir = env;
    else dir = path::Combine(KnownFolder(FOLDERID_RoamingAppData), L"1P");
    file_ = path::Combine(dir, L"1PFileTab_settings.json");

    bool existed = PathExists(file_);
    if (existed) {
        std::string text;
        if (!ReadWholeFile(file_, text)) {
            loadWarning = L"설정을 읽지 못해 기본 설정으로 시작했습니다: " + FormatWin32Error(GetLastError());
        } else {
            try {
                state = ParseSettings(text);
            } catch (const std::exception& ex) {
                state = AppSettings();
                loadWarning = L"설정을 읽지 못해 기본 설정으로 시작했습니다: " + FromUtf8(ex.what());
            }
        }
    }
    if (!existed) {
        // 최초 실행: 윈도우 표시 언어가 한국어가 아니면 영어로 시작한다.
        if (PRIMARYLANGID(GetUserDefaultUILanguage()) != LANG_KOREAN) state.language = UiLanguage::English;
    }
    if (!existed || !loadWarning.empty()) {
        for (const std::wstring& p : {KnownFolder(FOLDERID_Profile), KnownFolder(FOLDERID_Documents)}) {
            if (p.empty() || !IsDirectoryPath(p)) continue;
            std::wstring trimmed = p;
            while (!trimmed.empty() && trimmed.back() == L'\\') trimmed.pop_back();
            state.bookmarks.push_back({path::FileName(trimmed), p});
        }
    }
}

bool SettingsService::AddBookmark(const std::wstring& pathIn, std::wstring* error) {
    std::wstring p, why;
    if (!path::TryNormalize(pathIn, L"", p, &why)) {
        if (error) *error = why;
        return false;
    }
    if (!IsDirectoryPath(p)) {
        if (error) *error = L"폴더를 찾을 수 없습니다: " + p;
        return false;
    }
    for (const auto& b : state.bookmarks)
        if (EqualsNoCase(b.path, p)) return false;
    std::wstring name = path::Label(p);
    state.bookmarks.push_back({name, p});
    return true;
}

bool SettingsService::Save(std::wstring* error) {
    std::wstring dir = path::Parent(file_);
    if (!dir.empty()) SHCreateDirectoryExW(nullptr, dir.c_str(), nullptr);
    std::wstring temp = file_ + L".tmp";
    std::string json = SerializeSettings(state);
    if (!WriteWholeFile(temp, json) || !MoveFileExW(temp.c_str(), file_.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        if (error) *error = FormatWin32Error(GetLastError());
        return false;
    }
    return true;
}

std::wstring TranslateUiText(std::wstring_view text) {
    if (SettingsService::Get().state.language != UiLanguage::English) return std::wstring(text);

    static const std::unordered_map<std::wstring_view, std::wstring_view> translations = {
        {L"메뉴", L"Menu"}, {L"설정", L"Settings"}, {L"좌우 분할 (F6)", L"Split panes (F6)"}, {L"보기 모드", L"View mode"},
        {L"이름", L"Name"}, {L"경로", L"Path"}, {L"확인", L"OK"}, {L"취소", L"Cancel"}, {L"만들기", L"Create"},
        {L"변경", L"Rename"}, {L"이름 확인", L"Name validation"}, {L"북마크 수정", L"Edit bookmark"},
        {L"북마크 이름을 입력하세요.", L"Enter a bookmark name."}, {L"경로를 입력하세요.", L"Enter a path."},
        {L"올바르지 않은 경로 형식입니다:", L"The path format is invalid:"}, {L"존재하지 않는 폴더 경로입니다.", L"The folder path does not exist."},
        {L"외형", L"Appearance"}, {L"텍스트", L"Text"}, {L"단축키", L"Shortcuts"}, {L"테마", L"Theme"},
        {L"다크 모드", L"Dark mode"}, {L"아이콘", L"Icons"}, {L"큰 아이콘 여백", L"Large icon spacing"},
        {L"보통 아이콘 여백", L"Medium icon spacing"}, {L"기타", L"Other"}, {L"북마크바 표시", L"Show bookmarks bar"},
        {L"자세히 모드일 때 열제목 표시 안함", L"Hide details column headers"},
        {L"자세히 모드일 때 열 텍스트 표시 안함", L"Hide details header text"}, {L"글꼴", L"Font"},
        {L"선택...", L"Choose..."}, {L"기본값", L"Default"}, {L"글꼴에 맞춰 UI 자동 조절", L"Adjust UI to font size"},
        {L"날짜 표기", L"Date format"}, {L"열 크기 자동 조정", L"Auto-fit column widths"},
        {L"현재 열 크기를 모든 탭에 적용", L"Apply current column widths to all tabs"},
        {L"한국어", L"한국어"}, {L"키보드", L"Keyboard"}, {L"기본값으로 복원", L"Restore defaults"},
        {L"항목", L"Action"}, {L"단축키 1", L"Shortcut 1"}, {L"단축키 2", L"Shortcut 2"},
        {L"글꼴 크기는 6에서 40 사이의 숫자를 입력해 주세요.", L"Font size must be a number from 6 to 40."},
        {L"설정 오류", L"Settings error"}, {L"이 키는 고정 단축키로 사용 중입니다.", L"This key is reserved."},
        {L"Ctrl+Tab 및 Ctrl+Shift+Tab은 탭 전환에 예약되어 있습니다.", L"Ctrl+Tab and Ctrl+Shift+Tab are reserved for switching tabs."},
        {L"큰 아이콘의 상하 여백 값은 0에서 300 사이의 숫자를 입력해 주세요.", L"Large icon vertical spacing must be from 0 to 300."},
        {L"큰 아이콘의 좌우 여백 값은 0에서 300 사이의 숫자를 입력해 주세요.", L"Large icon horizontal spacing must be from 0 to 300."},
        {L"보통 아이콘의 상하 여백 값은 0에서 300 사이의 숫자를 입력해 주세요.", L"Medium icon vertical spacing must be from 0 to 300."},
        {L"보통 아이콘의 좌우 여백 값은 0에서 300 사이의 숫자를 입력해 주세요.", L"Medium icon horizontal spacing must be from 0 to 300."},
        {L"서로 다른 기능에 동일한 단축키가 지정되어 있습니다.", L"The same shortcut is assigned to multiple actions."},
        {L"단축키 설정", L"Shortcut settings"}, {L"폴더 그룹 수정", L"Edit folder group"}, {L"그룹 이름", L"Group name"},
        {L"포함된 폴더 목록", L"Included folders"}, {L"폴더 추가", L"Add folder"}, {L"폴더 수정", L"Edit folder"},
        {L"폴더 삭제", L"Remove folder"}, {L"저장", L"Save"}, {L"닫기", L"Close"},
        {L"그룹에 추가할 폴더 선택", L"Select a folder to add to the group"}, {L"변경할 폴더 선택", L"Select a replacement folder"},
        {L"수정할 폴더를 선택하세요.", L"Select a folder to edit."}, {L"삭제할 폴더를 선택하세요.", L"Select a folder to remove."},
        {L"그룹 이름을 입력하세요.", L"Enter a group name."}, {L"저장된 폴더 그룹 목록", L"Saved folder groups"},
        {L"수정할 그룹을 선택하세요.", L"Select a group to edit."}, {L"삭제할 그룹을 선택하세요.", L"Select a group to remove."},
        {L"폴더 그룹 관리", L"Manage folder groups"}, {L"폴더 그룹 삭제", L"Delete folder group"},
        {L"폴더 그룹 추가", L"Add folder group"}, {L"그룹 열기", L"Open group"},
        {L"새 탭", L"New tab"}, {L"탭 닫기", L"Close tab"}, {L"주소창 입력", L"Edit address"}, {L"상위 폴더", L"Parent folder"},
        {L"뒤로 이동", L"Go back"}, {L"앞으로 이동", L"Go forward"}, {L"현재 폴더 북마크", L"Bookmark current folder"},
        {L"찾기", L"Find"}, {L"북마크바 표시/숨김", L"Show/hide bookmarks bar"},
        {L"자세히", L"Details"}, {L"큰 아이콘", L"Large icons"}, {L"큰 아이콘 (128px)", L"Large icons (128px)"},
        {L"보통 아이콘", L"Medium icons"}, {L"보통 아이콘 (64px)", L"Medium icons (64px)"}, {L"새 탭\tCtrl+T", L"New tab\tCtrl+T"},
        {L"찾기\tCtrl+F", L"Find\tCtrl+F"}, {L"종료", L"Exit"}, {L"열기", L"Open"}, {L"새 폴더", L"New folder"},
        {L"복사\tCtrl+C", L"Copy\tCtrl+C"}, {L"붙여넣기\tCtrl+V", L"Paste\tCtrl+V"},
        {L"이름 바꾸기\tF2", L"Rename\tF2"}, {L"삭제\tDel", L"Delete\tDel"}, {L"북마크에 추가", L"Add to bookmarks"},
        {L"현재 폴더를 북마크에 추가", L"Bookmark current folder"}, {L"보기", L"View"}, {L"새로 고침\tF5", L"Refresh\tF5"},
        {L"탭 닫기\tCtrl+W", L"Close tab\tCtrl+W"}, {L"색 없음", L"No color"}, {L"색 없음 (현재)", L"No color (current)"},
        {L"빨강", L"Red"}, {L"주황", L"Orange"}, {L"노랑", L"Yellow"}, {L"초록", L"Green"}, {L"파랑", L"Blue"},
        {L"보라", L"Purple"}, {L"색 설정...", L"Custom color..."}, {L"탭 색 지정", L"Tab color"},
        {L"새 탭으로 열기", L"Open in new tab"}, {L"북마크 삭제", L"Delete bookmark"},
        {L"열린 탭 목록", L"Open tabs"}, {L"새 탭 (Ctrl+T)", L"New tab (Ctrl+T)"}, {L"상위 폴더 (Alt+↑)", L"Parent folder (Alt+Up)"},
        {L"폴더 그룹", L"Folder groups"}, {L"현재 폴더 북마크 해제", L"Remove current folder bookmark"},
        {L"크기", L"Size"}, {L"날짜", L"Date"},
        {L"찾기 (Ctrl+F)", L"Find (Ctrl+F)"}, {L"유형", L"Type"}, {L"모든 폴더와 파일", L"All folders and files"},
        {L"모든 파일", L"All files"}, {L"이미지", L"Images"}, {L"영상", L"Video"}, {L"하위 폴더 검색", L"Search subfolders"},
        {L"포함 문자", L"Contains text"}, {L"텍스트 파일 내 포함 문자 검색", L"Search text file contents"}, {L"검색", L"Search"},
        {L"오류 코드", L"Error code"}, {L"취소됨", L"Cancelled"}, {L"열기 실패", L"Open failed"},
        {L"폴더를 읽는 중…", L"Reading folder…"}, {L"검색 중…", L"Searching…"},
        {L"이름 바꾸기", L"Rename"}, {L"새 폴더 이름 ('\\' 로 구분하면 하위 폴더까지 만듭니다)", L"New folder name (use '\\' to create nested folders)"},
        {L"파일 작업 실패", L"File operation failed"}, {L"영구 삭제 확인", L"Confirm permanent deletion"}, {L"삭제 확인", L"Confirm deletion"},
        {L"새 이름 (확장자 포함)", L"New name (including extension)"}, {L"진행 중인 파일 작업을 완료하거나 취소한 뒤 종료하세요.", L"Finish or cancel the current file operation before exiting."},
        {L"종료 확인", L"Confirm exit"}, {L"OLE 를 초기화하지 못했습니다.", L"Failed to initialize OLE."},
        {L"창을 만들지 못했습니다.", L"Failed to create the window."}, {L"검색 결과", L"Search results"},
        {L"탭바", L"Tab bar"}, {L"주소표시줄", L"Address bar"}, {L"북마크", L"Bookmarks"}, {L"열 제목", L"Column header"},
        {L"이름 열", L"Name column"}, {L"크기 열", L"Size column"}, {L"날짜 열", L"Date column"},
        {L"하단 정보표시줄", L"Status bar"}, {L"좌우 분할 / 단일 창 전환", L"Toggle split panes"}
    };

    const auto it = translations.find(text);
    if (it != translations.end()) return std::wstring(it->second);
    constexpr std::wstring_view foundSuffix = L"개 항목 찾음";
    constexpr std::wstring_view itemSuffix = L"개 항목";
    const std::wstring_view countSuffix = text.ends_with(foundSuffix) ? foundSuffix : itemSuffix;
    if (text.ends_with(countSuffix)) {
        const std::wstring_view count = text.substr(0, text.size() - countSuffix.size());
        if (!count.empty() && std::all_of(count.begin(), count.end(), [](wchar_t c) { return (c >= L'0' && c <= L'9') || c == L','; }))
            return std::wstring(count) + (countSuffix == foundSuffix ? L" items found" : L" items");
    }
    return std::wstring(text);
}

std::wstring TranslateUiMessage(std::wstring_view text) {
    std::wstring translated = TranslateUiText(text);
    if (translated != text || SettingsService::Get().state.language != UiLanguage::English) return translated;

    struct Prefix { std::wstring_view korean, english; };
    static constexpr Prefix prefixes[] = {
        {L"올바르지 않은 경로 형식입니다:", L"The path format is invalid:"},
        {L"설정을 읽지 못해 기본 설정으로 시작했습니다:", L"Could not read settings; starting with defaults:"},
        {L"설정을 저장하지 못했습니다:", L"Could not save settings:"},
        {L"열 수 없습니다:", L"Cannot open:"},
        {L"폴더를 찾을 수 없습니다:", L"Folder not found:"},
        {L"폴더를 만들 수 없습니다:", L"Could not create folder:"},
        {L"원본 항목이 없습니다:", L"The source item does not exist:"},
        {L"대상 폴더를 찾을 수 없습니다:", L"Destination folder not found:"},
        {L"Windows 파일 작업을 시작하지 못했습니다:", L"Could not start Windows file operation:"},
        {L"대상 폴더를 열 수 없습니다:", L"Could not open destination folder:"},
        {L"항목을 열 수 없습니다:", L"Could not open item:"},
        {L"열기 실패:", L"Open failed:"}
    };
    constexpr std::wstring_view groupPrefix = L"폴더 그룹 '";
    constexpr std::wstring_view groupSuffix = L"'을(를) 삭제하시겠습니까?";
    if (text.starts_with(groupPrefix) && text.ends_with(groupSuffix)) {
        return L"Delete folder group '" + std::wstring(text.substr(groupPrefix.size(), text.size() - groupPrefix.size() - groupSuffix.size())) + L"'?";
    }
    constexpr std::wstring_view deletePrefix = L"선택한 ";
    constexpr std::wstring_view countSeparator = L"개 항목을 ";
    constexpr std::wstring_view previewSeparator = L"\n\n";
    if (text.starts_with(deletePrefix)) {
        const size_t countEnd = text.find(countSeparator, deletePrefix.size());
        if (countEnd != std::wstring_view::npos) {
            const std::wstring_view count = text.substr(deletePrefix.size(), countEnd - deletePrefix.size());
            const size_t previewStart = text.find(previewSeparator, countEnd + countSeparator.size());
            if (previewStart != std::wstring_view::npos) {
                const std::wstring_view body = text.substr(countEnd + countSeparator.size(), previewStart - countEnd - countSeparator.size());
                const std::wstring_view preview = text.substr(previewStart + previewSeparator.size());
                constexpr std::wstring_view permanentPrompt = L"완전히 삭제하시겠습니까?";
                constexpr std::wstring_view permanentSuffix = L"\n\n이 작업은 휴지통을 거치지 않고 영구적으로 삭제되며 되돌릴 수 없습니다.";
                constexpr std::wstring_view regularPrompt = L"삭제하시겠습니까?";
                constexpr std::wstring_view regularSuffix = L"\n\n휴지통을 우선 사용합니다. 사용할 수 없는 위치는 Windows에서 추가 확인합니다.";
                if (body == permanentPrompt && preview.ends_with(permanentSuffix)) {
                    const std::wstring_view names = preview.substr(0, preview.size() - permanentSuffix.size());
                    return L"Permanently delete " + std::wstring(count) + L" items?\n\n" + std::wstring(names) +
                           L"\n\nThis permanently deletes the items without using the Recycle Bin and cannot be undone.";
                }
                if (body == regularPrompt && preview.ends_with(regularSuffix)) {
                    const std::wstring_view names = preview.substr(0, preview.size() - regularSuffix.size());
                    return L"Delete " + std::wstring(count) + L" items?\n\n" + std::wstring(names) +
                           L"\n\nItems are moved to the Recycle Bin when possible. Windows may ask for confirmation otherwise.";
                }
            }
        }
    }
    constexpr std::wstring_view accessSuffix = L"'에 액세스할 수 없습니다.\n\n액세스가 거부되었거나 사용 권한이 없습니다.";
    if (text.starts_with(L"'") && text.ends_with(accessSuffix)) {
        return L"Cannot access '" + std::wstring(text.substr(1, text.size() - 1 - accessSuffix.size())) + L"'.\n\nAccess was denied or you may not have permission.";
    }
    for (const Prefix& prefix : prefixes) {
        if (text.starts_with(prefix.korean))
            return std::wstring(prefix.english) + std::wstring(text.substr(prefix.korean.size()));
    }
    return translated;
}

}  // namespace ft
