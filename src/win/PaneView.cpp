// PaneView: 창 생성, 탭 모델, 동작(열기·새 폴더·북마크·폴더 그룹), 메뉴, 드롭 대상
#include "PaneView.h"

#include <algorithm>

#include "Dialogs.h"
#include "SettingsService.h"

namespace ft {

namespace {
const wchar_t* kPaneClass = L"1PFileTabPane";
constexpr UINT_PTR kRefreshTimer = 1;

enum Cmd : UINT {
    kCmdOpen = 1, kCmdNewFolder, kCmdOpenTerminal, kCmdCopy, kCmdPaste, kCmdRename, kCmdDelete,
    kCmdExtractToFolder = 10, kCmdCompressArchive,
    kCmdRefresh = 30, kCmdCloseTab = 40, kCmdBmEdit = 50, kCmdBmDelete,
    kCmdCut = 70, kCmdProperties, kCmdRunPowerShell,
    kCmdGroupEdit = 60, kCmdGroupDelete
};

enum class ArchiverKind { None, Bandizip, SevenZip, Alzip, WinRar, WindowsBuiltIn };

struct ArchiverInfo {
    ArchiverKind kind = ArchiverKind::None;
    std::wstring name;
    std::wstring exePath;
};

std::wstring QuoteArg(const std::wstring& s) {
    return L"\"" + s + L"\"";
}

std::wstring GetExtLower(const std::wstring& path) {
    std::wstring ext = path::Extension(path);
    for (auto& c : ext) c = static_cast<wchar_t>(towlower(c));
    return ext;
}

bool IsArchiveFile(const std::wstring& path) {
    const std::wstring ext = GetExtLower(path);
    return ext == L".zip" || ext == L".7z" || ext == L".rar" || ext == L".alz" || ext == L".egg" ||
           ext == L".tar" || ext == L".gz" || ext == L".tgz" || ext == L".bz2" || ext == L".xz" ||
           ext == L".cab" || ext == L".iso" || ext == L".z01" || ext == L".001";
}

std::wstring StripArchiveExt(const std::wstring& fileName) {
    std::wstring lower = fileName;
    for (auto& c : lower) c = static_cast<wchar_t>(towlower(c));
    if (lower.size() > 7 && lower.substr(lower.size() - 7) == L".tar.gz")
        return fileName.substr(0, fileName.size() - 7);
    if (lower.size() > 8 && lower.substr(lower.size() - 8) == L".tar.bz2")
        return fileName.substr(0, fileName.size() - 8);
    if (lower.size() > 7 && lower.substr(lower.size() - 7) == L".tar.xz")
        return fileName.substr(0, fileName.size() - 7);
    const size_t dot = fileName.find_last_of(L'.');
    if (dot != std::wstring::npos && dot > 0) return fileName.substr(0, dot);
    return fileName + L"_extracted";
}

std::wstring ReadRegString(HKEY root, const wchar_t* subKey, const wchar_t* valueName) {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(root, subKey, 0, KEY_READ, &hKey) != ERROR_SUCCESS) return {};
    DWORD type = 0, cb = 0;
    std::wstring result;
    if (RegQueryValueExW(hKey, valueName, nullptr, &type, nullptr, &cb) == ERROR_SUCCESS &&
        (type == REG_SZ || type == REG_EXPAND_SZ) && cb >= sizeof(wchar_t)) {
        result.resize(cb / sizeof(wchar_t));
        if (RegQueryValueExW(hKey, valueName, nullptr, &type, reinterpret_cast<LPBYTE>(result.data()), &cb) == ERROR_SUCCESS) {
            while (!result.empty() && result.back() == L'\0') result.pop_back();
            if (type == REG_EXPAND_SZ && !result.empty()) {
                DWORD req = ExpandEnvironmentStringsW(result.c_str(), nullptr, 0);
                if (req > 0) {
                    std::wstring exp(req, L'\0');
                    ExpandEnvironmentStringsW(result.c_str(), exp.data(), req);
                    while (!exp.empty() && exp.back() == L'\0') exp.pop_back();
                    result = std::move(exp);
                }
            }
        } else {
            result.clear();
        }
    }
    RegCloseKey(hKey);
    return result;
}

std::wstring UnquoteExePath(std::wstring s) {
    s = Trim(s);
    if (s.size() >= 2 && s.front() == L'"') {
        size_t end = s.find(L'"', 1);
        if (end != std::wstring::npos) return s.substr(1, end - 1);
    }
    size_t exePos = s.find(L".exe");
    if (exePos == std::wstring::npos) exePos = s.find(L".EXE");
    if (exePos != std::wstring::npos) return s.substr(0, exePos + 4);
    return s;
}

std::wstring FindInstalledExe(const wchar_t* appPathKey, const std::vector<std::wstring>& candidates) {
    for (HKEY root : {HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE}) {
        std::wstring regPath = ReadRegString(root, appPathKey, nullptr);
        regPath = UnquoteExePath(regPath);
        if (!regPath.empty() && PathExists(regPath) && !IsDirectoryPath(regPath)) return regPath;
    }
    for (const auto& c : candidates) {
        if (!c.empty() && PathExists(c) && !IsDirectoryPath(c)) return c;
    }
    return {};
}

std::wstring EnvPath(const wchar_t* var, const wchar_t* rel) {
    wchar_t buf[MAX_PATH]{};
    DWORD n = GetEnvironmentVariableW(var, buf, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return {};
    return path::Combine(buf, rel);
}

ArchiverInfo DetectPrimaryArchiver() {
    // 1. 반디집 (Bandizip.exe - GUI 실행 파일. bz.exe와 동일한 명령 체계를 지원하며 진행창/오류창을 표시한다)
    {
        std::wstring exe = FindInstalledExe(
            L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\App Paths\\Bandizip.exe",
            {
                EnvPath(L"ProgramFiles", L"Bandizip\\Bandizip.exe"),
                EnvPath(L"ProgramFiles(x86)", L"Bandizip\\Bandizip.exe"),
                EnvPath(L"LOCALAPPDATA", L"Programs\\Bandizip\\Bandizip.exe")
            });
        if (!exe.empty()) {
            return {ArchiverKind::Bandizip, L"반디집", std::move(exe)};
        }
    }
    // 2. 7-Zip
    {
        std::wstring exe = FindInstalledExe(
            L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\App Paths\\7zFM.exe",
            {
                EnvPath(L"ProgramFiles", L"7-Zip\\7zG.exe"),
                EnvPath(L"ProgramFiles(x86)", L"7-Zip\\7zG.exe"),
                EnvPath(L"ProgramFiles", L"7-Zip\\7zFM.exe"),
                EnvPath(L"ProgramFiles(x86)", L"7-Zip\\7zFM.exe")
            });
        if (!exe.empty()) {
            // 7zFM.exe가 반환된 경우 같은 폴더에 7zG.exe(GUI 진행창 지원)가 있으면 우선 사용
            std::wstring dir = path::Parent(exe);
            std::wstring guiExe = path::Combine(dir, L"7zG.exe");
            if (PathExists(guiExe) && !IsDirectoryPath(guiExe)) exe = std::move(guiExe);
            return {ArchiverKind::SevenZip, L"7-Zip", std::move(exe)};
        }
    }
    // 3. 알집 (ALZip)
    {
        std::wstring exe = FindInstalledExe(
            L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\App Paths\\ALZip.exe",
            {
                EnvPath(L"ProgramFiles(x86)", L"ESTsoft\\ALZip\\ALZip.exe"),
                EnvPath(L"ProgramFiles", L"ESTsoft\\ALZip\\ALZip.exe")
            });
        if (!exe.empty()) return {ArchiverKind::Alzip, L"알집", std::move(exe)};
    }
    // 4. WinRAR
    {
        std::wstring exe = FindInstalledExe(
            L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\App Paths\\WinRAR.exe",
            {
                EnvPath(L"ProgramFiles", L"WinRAR\\WinRAR.exe"),
                EnvPath(L"ProgramFiles(x86)", L"WinRAR\\WinRAR.exe")
            });
        if (!exe.empty()) return {ArchiverKind::WinRar, L"WinRAR", std::move(exe)};
    }
    // 5. Windows 기본 ZIP 지원 (PowerShell Compress-Archive / Expand-Archive)
    return {ArchiverKind::WindowsBuiltIn, L"Windows", L"powershell.exe"};
}

bool LaunchProcessDetached(const std::wstring& exe, const std::wstring& args, const std::wstring& workDir, bool hideWindow = false) {
    std::wstring cmdLine = QuoteArg(exe) + L" " + args;
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    if (hideWindow) {
        si.dwFlags = STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
    }
    PROCESS_INFORMATION pi{};
    std::vector<wchar_t> mutableCmd(cmdLine.begin(), cmdLine.end());
    mutableCmd.push_back(L'\0');
    const wchar_t* cwd = (!workDir.empty() && IsDirectoryPath(workDir)) ? workDir.c_str() : nullptr;
    if (!CreateProcessW(exe.c_str(), mutableCmd.data(), nullptr, nullptr, FALSE,
                        hideWindow ? CREATE_NO_WINDOW : 0, nullptr, cwd, &si, &pi)) {
        return false;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

std::wstring EscapePsSingleQuoted(const std::wstring& s) {
    std::wstring out;
    out.reserve(s.size() + 8);
    for (wchar_t c : s) {
        if (c == L'\'') out += L"''";
        else out.push_back(c);
    }
    return out;
}

void ExecuteExtractToFolder(HWND owner, const ArchiverInfo& archiver, const std::wstring& archivePath) {
    const std::wstring parentDir = path::Parent(archivePath);
    const std::wstring folderName = StripArchiveExt(path::FileName(archivePath));
    const std::wstring destDir = path::Combine(parentDir, folderName);

    bool ok = false;
    switch (archiver.kind) {
        case ArchiverKind::Bandizip: {
            // 반디집: Bandizip.exe x -aou -o:"대상폴더" "압축파일"
            // (-aou: 같은 이름 파일이 있으면 자동으로 이름 변경, 대상 폴더는 반디집이 알아서 생성)
            std::wstring args = L"x -aou -o:" + QuoteArg(destDir) + L" " + QuoteArg(archivePath);
            ok = LaunchProcessDetached(archiver.exePath, args, parentDir);
            break;
        }
        case ArchiverKind::SevenZip: {
            // 7-Zip: 7zG.exe x "압축파일" -o"대상폴더"
            std::wstring args = L"x " + QuoteArg(archivePath) + L" -o" + QuoteArg(destDir);
            ok = LaunchProcessDetached(archiver.exePath, args, parentDir);
            break;
        }
        case ArchiverKind::Alzip: {
            // 알집: ALZip.exe -x "압축파일" "대상폴더"
            CreateDirectoryW(destDir.c_str(), nullptr);
            std::wstring args = L"-x " + QuoteArg(archivePath) + L" " + QuoteArg(destDir);
            ok = LaunchProcessDetached(archiver.exePath, args, parentDir);
            break;
        }
        case ArchiverKind::WinRar: {
            // WinRAR: WinRAR.exe x "압축파일" "대상폴더\"
            CreateDirectoryW(destDir.c_str(), nullptr);
            std::wstring destSlash = destDir;
            if (!destSlash.empty() && destSlash.back() != L'\\') destSlash.push_back(L'\\');
            std::wstring args = L"x " + QuoteArg(archivePath) + L" " + QuoteArg(destSlash);
            ok = LaunchProcessDetached(archiver.exePath, args, parentDir);
            break;
        }
        case ArchiverKind::WindowsBuiltIn: {
            std::wstring psCmd = L"-NoProfile -NonInteractive -Command \"Expand-Archive -LiteralPath '" +
                                 EscapePsSingleQuoted(archivePath) + L"' -DestinationPath '" +
                                 EscapePsSingleQuoted(destDir) + L"' -Force\"";
            wchar_t sysDir[MAX_PATH]{};
            GetSystemDirectoryW(sysDir, MAX_PATH);
            std::wstring psExe = path::Combine(sysDir, L"WindowsPowerShell\\v1.0\\powershell.exe");
            ok = LaunchProcessDetached(psExe, psCmd, parentDir, true);
            break;
        }
        default:
            break;
    }
    if (!ok) {
        ui::ShowError(owner, L"압축을 풀 수 없습니다.", L"압축 풀기");
    }
}

void ExecuteCompressArchive(HWND owner, const ArchiverInfo& archiver, const std::vector<std::wstring>& paths, const std::wstring& currentDir) {
    if (paths.empty()) return;
    std::wstring baseDir = !currentDir.empty() ? currentDir : path::Parent(paths[0]);
    std::wstring baseName;
    if (paths.size() == 1) {
        std::wstring p = paths[0];
        while (p.size() > 3 && (p.back() == L'\\' || p.back() == L'/')) p.pop_back();
        baseName = path::FileName(p);
        if (!IsDirectoryPath(p)) {
            const size_t dot = baseName.find_last_of(L'.');
            if (dot != std::wstring::npos && dot > 0) baseName = baseName.substr(0, dot);
        }
    } else {
        std::wstring d = baseDir;
        while (d.size() > 3 && (d.back() == L'\\' || d.back() == L'/')) d.pop_back();
        baseName = path::FileName(d);
    }
    if (baseName.empty()) baseName = L"Archive";

    bool ok = false;
    switch (archiver.kind) {
        case ArchiverKind::Bandizip: {
            // 반디집 "새 압축 파일" 대화상자 열기: Bandizip.exe cd "기본이름.zip" "파일1" "파일2" ...
            // (바로 압축하지 않고, 사용자가 이름/형식/옵션을 정한 뒤 압축을 실행한다)
            // 명령 형식이 <명령> <압축파일> <파일들...> 이므로 압축 파일 이름을 먼저 넘긴다.
            std::wstring zipPath = path::Combine(baseDir, baseName + L".zip");
            int suffix = 2;
            while (PathExists(zipPath)) {
                zipPath = path::Combine(baseDir, baseName + L" (" + std::to_wstring(suffix++) + L").zip");
            }
            std::wstring args = L"cd " + QuoteArg(zipPath);
            for (const auto& p : paths) {
                std::wstring item = p;
                // 폴더 경로 끝의 백슬래시는 닫는 따옴표를 이스케이프시키므로 제거
                while (item.size() > 3 && (item.back() == L'\\' || item.back() == L'/')) item.pop_back();
                args += L" " + QuoteArg(item);
            }
            ok = LaunchProcessDetached(archiver.exePath, args, baseDir);
            break;
        }
        case ArchiverKind::SevenZip: {
            // 7-Zip 압축 대화상자 열기: 7zG.exe a -ad "파일1" "파일2" ...
            std::wstring args = L"a -ad";
            for (const auto& p : paths) args += L" " + QuoteArg(p);
            ok = LaunchProcessDetached(archiver.exePath, args, baseDir);
            break;
        }
        case ArchiverKind::Alzip: {
            // 알집 압축 대화상자: ALZip.exe -a "파일1" "파일2" ...
            std::wstring args = L"-a";
            for (const auto& p : paths) args += L" " + QuoteArg(p);
            ok = LaunchProcessDetached(archiver.exePath, args, baseDir);
            break;
        }
        case ArchiverKind::WinRar: {
            // WinRAR 압축 대화상자: WinRAR.exe a "파일1" "파일2" ...
            std::wstring args = L"a";
            for (const auto& p : paths) args += L" " + QuoteArg(p);
            ok = LaunchProcessDetached(archiver.exePath, args, baseDir);
            break;
        }
        case ArchiverKind::WindowsBuiltIn: {
            std::wstring zipPath = path::Combine(baseDir, baseName + L".zip");
            int suffix = 2;
            while (PathExists(zipPath)) {
                zipPath = path::Combine(baseDir, baseName + L" (" + std::to_wstring(suffix++) + L").zip");
            }
            std::wstring listLiteral;
            for (size_t i = 0; i < paths.size(); ++i) {
                if (i > 0) listLiteral += L", ";
                listLiteral += L"'" + EscapePsSingleQuoted(paths[i]) + L"'";
            }
            std::wstring psCmd = L"-NoProfile -NonInteractive -Command \"Compress-Archive -LiteralPath @(" +
                                 listLiteral + L") -DestinationPath '" +
                                 EscapePsSingleQuoted(zipPath) + L"' -Force\"";
            wchar_t sysDir[MAX_PATH]{};
            GetSystemDirectoryW(sysDir, MAX_PATH);
            std::wstring psExe = path::Combine(sysDir, L"WindowsPowerShell\\v1.0\\powershell.exe");
            ok = LaunchProcessDetached(psExe, psCmd, baseDir, true);
            break;
        }
        default:
            break;
    }
    if (!ok) {
        ui::ShowError(owner, L"압축을 시작할 수 없습니다.", L"압축하기");
    }
}
}  // namespace

// ======================= 북마크 드롭 대상 (탐색기에서 폴더를 끌어다 놓기) =======================

class PaneDropTarget final : public IDropTarget {
public:
    explicit PaneDropTarget(PaneView* pane) : pane_(pane) {}

    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override {
        if (riid == IID_IUnknown || riid == IID_IDropTarget) {
            *ppv = static_cast<IDropTarget*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return ++refs_; }
    STDMETHODIMP_(ULONG) Release() override {
        ULONG r = --refs_;
        if (r == 0) delete this;
        return r;
    }
    STDMETHODIMP DragEnter(IDataObject* data, DWORD keyState, POINTL pt, DWORD* effect) override {
        FORMATETC fmt{CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
        right_ = (keyState & MK_RBUTTON) != 0;
        hasFiles_ = data && SUCCEEDED(data->QueryGetData(&fmt));
        *effect = Effect(keyState);
        return S_OK;
    }
    STDMETHODIMP DragOver(DWORD keyState, POINTL pt, DWORD* effect) override {
        *effect = Effect(keyState);
        return S_OK;
    }
    STDMETHODIMP DragLeave() override {
        hasFiles_ = false;
        return S_OK;
    }
    STDMETHODIMP Drop(IDataObject* data, DWORD keyState, POINTL pt, DWORD* effect) override {
        *effect = DROPEFFECT_NONE;
        if (!data || !hasFiles_) return S_OK;
        FORMATETC fmt{CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
        STGMEDIUM medium{};
        if (SUCCEEDED(data->GetData(&fmt, &medium))) {
            std::vector<std::wstring> paths;
            HDROP drop = reinterpret_cast<HDROP>(medium.hGlobal);
            if (drop) {
                UINT count = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
                for (UINT i = 0; i < count; ++i) {
                    UINT len = DragQueryFileW(drop, i, nullptr, 0);
                    std::wstring s(len + 1, L'\0');
                    DragQueryFileW(drop, i, s.data(), len + 1);
                    s.resize(len);
                    paths.push_back(std::move(s));
                }
            }
            ReleaseStgMedium(&medium);

            POINT p{pt.x, pt.y};
            ScreenToClient(pane_->hwnd(), &p);
            if (!right_ && pane_->IsOverBookmarkRow(p)) {
                pane_->AddBookmarksFromPaths(paths);
                *effect = DROPEFFECT_COPY;
            } else {
                *effect = pane_->FvDropFiles(paths, pane_->CurrentPath(), keyState | (right_ ? MK_RBUTTON : 0), L"", {pt.x, pt.y});
            }
        }
        hasFiles_ = false;
        return S_OK;
    }

private:
    DWORD Effect(DWORD keyState) const {
        if (!hasFiles_) return DROPEFFECT_NONE;
        if (keyState & MK_SHIFT) return DROPEFFECT_MOVE;
        return DROPEFFECT_COPY;
    }

    PaneView* pane_;
    ULONG refs_ = 1;
    bool right_ = false;
    bool hasFiles_ = false;
};

// ======================= 생성 / 소멸 =======================

bool PaneView::RegisterWindowClass(HINSTANCE instance) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof wc;
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = &PaneView::WndProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;
    wc.lpszClassName = kPaneClass;
    return RegisterClassExW(&wc) != 0;
}

PaneView* PaneView::Create(HWND parent) {
    auto* pane = new PaneView();
    HINSTANCE inst = GetModuleHandleW(nullptr);
    pane->hwnd_ = CreateWindowExW(0, kPaneClass, nullptr, WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, 0, 0, 10, 10, parent, nullptr, inst, pane);
    if (!pane->hwnd_) {
        delete pane;
        return nullptr;
    }
    pane->files_.reset(FileView::Create(pane->hwnd_, pane));
    {
        SearchBar::Callbacks scb;
        scb.onSearch = [pane](const TabSearchState& st) { pane->ExecuteSearch(st); };
        scb.onCancel = [pane]() { pane->CancelSearch(); };
        scb.onClose = [pane]() { pane->CloseFind(); };
        scb.onTextChanged = [pane](const std::wstring& text) {
            if (pane->files_) pane->files_->SetLiveFind(text);   // 입력하는 대로 본문에 강조
        };
        pane->searchBar_.reset(SearchBar::Create(pane->hwnd_, std::move(scb)));
        if (pane->searchBar_) ShowWindow(pane->searchBar_->hwnd(), SW_HIDE);
    }
    pane->edit_ = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL, 0, 0, 10, 10, pane->hwnd_, nullptr, inst, nullptr);
    SendMessageW(pane->edit_, WM_SETFONT, reinterpret_cast<WPARAM>(ui::ElementFont(FontElement::Address)), TRUE);
    SetWindowSubclass(pane->edit_, &PaneView::AddressProc, 1, reinterpret_cast<DWORD_PTR>(pane));

    pane->tip_ = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP, CW_USEDEFAULT,
                                 CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, pane->hwnd_, nullptr, inst, nullptr);
    if (pane->tip_) {
        TOOLINFOW ti{};
        ti.cbSize = sizeof ti;
        ti.uFlags = TTF_SUBCLASS;
        ti.hwnd = pane->hwnd_;
        ti.uId = 1;
        ti.lpszText = LPSTR_TEXTCALLBACKW;
        SendMessageW(pane->tip_, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&ti));
        SendMessageW(pane->tip_, TTM_SETMAXTIPWIDTH, 0, 700);
    }
    pane->dropTarget_ = new PaneDropTarget(pane);
    RegisterDragDrop(pane->hwnd_, pane->dropTarget_);
    pane->Layout();
    return pane;
}

PaneView::~PaneView() {
    Dispose();
    if (hwnd_) {
        RevokeDragDrop(hwnd_);
        SetWindowLongPtrW(hwnd_, GWLP_USERDATA, 0);
    }
    if (dropTarget_) dropTarget_->Release();
    searchBar_.reset();
    files_.reset();
    if (hwnd_) DestroyWindow(hwnd_);
    if (groupMenu_) DestroyMenu(groupMenu_);
    if (memDc_) {
        if (backOld_) SelectObject(memDc_, backOld_);
        DeleteDC(memDc_);
    }
    if (backBmp_) DeleteObject(backBmp_);
}

void PaneView::Dispose() {
    if (disposed_) return;
    disposed_ = true;
    StopWatcher();
    for (auto& t : tabs_) t->Dispose();
}

LRESULT CALLBACK PaneView::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    PaneView* self;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<PaneView*>(cs->lpCreateParams);
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<PaneView*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (!self) return DefWindowProcW(hwnd, msg, wParam, lParam);
    return self->HandleMessage(msg, wParam, lParam);
}

LRESULT CALLBACK PaneView::AddressProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, UINT_PTR, DWORD_PTR ref) {
    auto* pane = reinterpret_cast<PaneView*>(ref);
    switch (msg) {
        case WM_KEYDOWN:
            if (wParam == VK_RETURN) {
                pane->CommitAddress();
                return 0;
            }
            if (wParam == VK_ESCAPE) {
                pane->ExitAddress();
                pane->FocusFiles();
                return 0;
            }
            break;
        case WM_CHAR:
            if (wParam == VK_RETURN || wParam == VK_ESCAPE) return 0;   // 경고음 방지
            break;
        case WM_KILLFOCUS: {
            LRESULT r = DefSubclassProc(hwnd, msg, wParam, lParam);
            if (pane->editing_) pane->ExitAddress();
            return r;
        }
        case WM_NCDESTROY: RemoveWindowSubclass(hwnd, &PaneView::AddressProc, 1); break;
        default: break;
    }
    return DefSubclassProc(hwnd, msg, wParam, lParam);
}

// ======================= 탭 모델 =======================

std::wstring PaneView::HomePath() const {
    std::wstring home = KnownFolder(FOLDERID_Profile);
    return home.empty() ? L"C:\\" : home;
}

std::shared_ptr<FolderTab> PaneView::SelectedTab() const {
    return (selected_ >= 0 && selected_ < static_cast<int>(tabs_.size())) ? tabs_[static_cast<size_t>(selected_)] : nullptr;
}

std::shared_ptr<FolderTab> PaneView::MakeTab(const std::wstring& path, ViewMode mode) {
    auto tab = std::make_shared<FolderTab>(path, mode);
    tab->SetListener([this](FolderTab& t, unsigned what) { OnTabChanged(t, what); });
    tab->SetStateProvider([this, weak = std::weak_ptr<FolderTab>(tab)](FolderViewState& out) {
        auto sel = SelectedTab();
        auto sp = weak.lock();
        if (files_ && sel && sp && sel == sp) {
            files_->GetViewState(out);
        }
    });
    return tab;
}

void PaneView::NewTab() {
    auto cur = SelectedTab();
    auto tab = MakeTab(cur ? cur->Path() : HomePath(), cur ? cur->Mode() : ViewMode::Details);
    tab->SetColor(CLR_INVALID);
    if (cur) tab->columns = cur->columns;   // 새 탭은 현재 탭의 열 너비로 시작
    tabs_.push_back(tab);
    tabsDirty_ = true;
    SelectTab(static_cast<int>(tabs_.size()) - 1);
}

void PaneView::CloseTab(std::shared_ptr<FolderTab> tab) {
    if (!tab) return;
    auto keepAlive = tab;
    int idx = -1;
    for (size_t i = 0; i < tabs_.size(); ++i)
        if (tabs_[i] == keepAlive) idx = static_cast<int>(i);
    if (idx < 0) return;
    keepAlive->Dispose();
    const bool wasSelected = idx == selected_;
    if (tabs_.size() == 1) {   // 마지막 탭을 닫으면 홈 탭 하나를 새로 연다
        tabs_.push_back(MakeTab(HomePath(), ViewMode::Details));
        tabs_.erase(tabs_.begin() + idx);
        tabsDirty_ = true;
        SelectTab(0, true);
        return;
    }
    tabs_.erase(tabs_.begin() + idx);
    tabsDirty_ = true;
    if (wasSelected) {
        selected_ = -1;
        SelectTab(std::min(idx, static_cast<int>(tabs_.size()) - 1), true);
    } else {
        if (selected_ > idx) --selected_;
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

void PaneView::SelectTab(int index, bool force) {
    if (index < 0 || index >= static_cast<int>(tabs_.size())) return;
    if (index == selected_ && !force) return;
    if (index != selected_) {
        if (auto prev = SelectedTab(); prev && prev->findOpen) {
            if (prev->IsSearchActive()) prev->CancelSearch();
            prev->findOpen = false;
            if (files_) files_->ClearLiveFind();
        }
    }
    ExitAddress();
    selected_ = index;
    auto tab = tabs_[static_cast<size_t>(index)];
    files_->SetTab(tab);
    crumbsDirty_ = tabsDirty_ = true;
    EnsureTabVisible(index);
    StartWatcher();
    tab->Refresh();   // 이미 표시 중인 목록은 그대로 두고, 바뀐 경우에만 조용히 갱신된다
    SyncFind();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void PaneView::SelectNextTab(int step) {
    if (tabs_.empty()) return;
    int n = static_cast<int>(tabs_.size());
    SelectTab(((selected_ + step) % n + n) % n);
}

void PaneView::Restore(const PaneState& state) {
    for (auto& t : tabs_) t->Dispose();
    tabs_.clear();
    selected_ = -1;
    for (const auto& ts : state.tabs) {
        std::wstring p, err;
        if (!path::TryNormalize(ts.path, L"", p, &err)) continue;
        auto tab = MakeTab(p, ts.mode);
        tab->columns = ts.columns;
        tabs_.push_back(tab);
    }
    if (tabs_.empty()) tabs_.push_back(MakeTab(HomePath(), ViewMode::Details));
    tabsDirty_ = true;
    SelectTab(std::clamp(state.selectedIndex, 0, static_cast<int>(tabs_.size()) - 1), true);
}

PaneState PaneView::Capture() const {
    PaneState state;
    for (const auto& t : tabs_) state.tabs.push_back({t->Path(), t->Mode(), t->columns});
    state.selectedIndex = std::max(0, selected_);
    return state;
}

void PaneView::ExecuteSearch(const TabSearchState& state) {
    if (auto t = SelectedTab()) t->ExecuteSearch(state);
}

void PaneView::CancelSearch() {
    if (auto t = SelectedTab()) t->CancelSearch();
}

TabSearchState PaneView::GetCurrentSearchState() const {
    if (auto t = SelectedTab()) return t->GetSearchState();
    return {};
}

// ---- 찾기 상자 ----

void PaneView::SyncFind() {
    if (!searchBar_) return;
    auto tab = SelectedTab();
    const bool show = tab && tab->findOpen;
    if (tab) searchBar_->SetState(tab->GetSearchState());
    if (show != findShown_) {
        findShown_ = show;
        ShowWindow(searchBar_->hwnd(), show ? SW_SHOW : SW_HIDE);
        Layout();
    }
}

void PaneView::OpenFind() {
    auto tab = SelectedTab();
    if (!tab || !searchBar_) return;
    tab->findOpen = true;
    SyncFind();
    searchBar_->Focus();
}

void PaneView::CloseFind() {
    auto tab = SelectedTab();
    if (!tab) return;
    const bool hadFocus = IsFindFocused();
    if (tab->IsSearchActive()) tab->CancelSearch();   // 닫으면 검색 결과 목록도 원래 폴더로 되돌린다
    tab->findOpen = false;
    if (files_) files_->ClearLiveFind();
    SyncFind();
    if (hadFocus) FocusFiles();
}

void PaneView::ToggleFind() {
    auto tab = SelectedTab();
    if (!tab) return;
    if (tab->findOpen) CloseFind();
    else OpenFind();
}

void PaneView::OnTabChanged(FolderTab& tab, unsigned what) {
    if (disposed_) return;
    auto sel = SelectedTab();
    const bool isSelected = sel && sel.get() == &tab;
    if (what & kChangePath) tabsDirty_ = true;
    if (isSelected) {
        if (what & (kChangeEntries | kChangeSort | kChangeMode)) files_->OnTabChanged(what);
        if (what & kChangePath) {
            crumbsDirty_ = true;
            if (!EqualsNoCase(watchedPath_, tab.Path())) StartWatcher();
            SyncFind();
        }
        InvalidateRect(hwnd_, nullptr, FALSE);
    } else if (what & (kChangePath | kChangeMode)) {
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

void PaneView::SetModeOfSelected(ViewMode mode) {
    if (auto t = SelectedTab()) t->SetMode(mode);
}

void PaneView::SetActive(bool active) {
    if (active_ == active) return;
    active_ = active;
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void PaneView::SetPaneVisible(bool visible) {
    visible_ = visible;
    ShowWindow(hwnd_, visible ? SW_SHOW : SW_HIDE);
    if (visible) {
        StartWatcher();
        Refresh();
    } else {
        StopWatcher();
    }
}

void PaneView::ApplyDpi() {
    SendMessageW(edit_, WM_SETFONT, reinterpret_cast<WPARAM>(ui::ElementFont(FontElement::Address)), TRUE);
    if (searchBar_) searchBar_->ApplyDpi();
    tabsDirty_ = bmDirty_ = crumbsDirty_ = true;
    Layout();
    if (files_) files_->ApplyMetrics();
}

void PaneView::OnBookmarkBarToggled() {
    Layout();
}

void PaneView::ApplyTheme() {
    if (searchBar_) searchBar_->ApplyTheme();
    InvalidateRect(hwnd_, nullptr, TRUE);
    if (files_) files_->RepaintNow();
}

void PaneView::OnBookmarksChanged() {
    bmDirty_ = true;
    InvalidateRect(hwnd_, nullptr, FALSE);
}

// ======================= 감시 =======================

void PaneView::StartWatcher() {
    StopWatcher();
    if (!visible_ || disposed_) return;
    auto tab = SelectedTab();
    if (!tab || path::IsThisPc(tab->Path())) return;
    watchedPath_ = tab->Path();
    watcher_.Start(watchedPath_, g_mainWnd, WM_FT_FSCHANGE, watchGen_, reinterpret_cast<LPARAM>(hwnd_));
}

void PaneView::StopWatcher() {
    ++watchGen_;
    if (refreshTimerOn_) {
        KillTimer(hwnd_, kRefreshTimer);
        refreshTimerOn_ = false;
    }
    watchPending_ = false;
    watcher_.Stop();
    watchedPath_.clear();
}

void PaneView::OnFsChange(uintptr_t generation) {
    if (disposed_ || generation != watchGen_) return;
    watchPending_ = true;
    if (!refreshTimerOn_) {
        SetTimer(hwnd_, kRefreshTimer, 450, nullptr);   // 연속 변경을 한 번의 갱신으로 묶는다
        refreshTimerOn_ = true;
    }
}

void PaneView::Refresh() {
    if (auto t = SelectedTab()) t->Refresh();
}

void PaneView::RefreshAndSelect(const std::wstring& name) {
    auto t = SelectedTab();
    if (!t) return;
    t->Refresh([this, name](bool ok) {
        if (ok && !disposed_) {
            SelectAfterRefresh(name);
            FocusFiles();
        }
    });
}

// ======================= 동작 =======================

void PaneView::NavigateSelected(const std::wstring& target) {
    if (auto t = SelectedTab()) t->Navigate(target);
}

void PaneView::Up() {
    auto t = SelectedTab();
    if (!t) return;
    t->Up();
}

void PaneView::ReportOpenFailure(const std::wstring& target) {
    ui::ShowError(hwnd_, L"'" + path::Label(target) + L"'에 액세스할 수 없습니다.\n\n액세스가 거부되었거나 사용 권한이 없습니다.", L"폴더 열기");
}

void PaneView::OpenSelected() {
    auto entries = SelectedEntries();
    auto tab = SelectedTab();
    if (entries.empty() || !tab) return;
    const FileEntry& e = entries[0];
    const std::wstring full = files_->FullPath(e);
    if (e.IsDir()) {
        std::wstring target = (e.attrs & kAttrReparsePoint) ? ResolveDirectoryLink(full) : full;
        tab->Navigate(target, [this, target](bool ok) {
            if (!ok && !disposed_) ReportOpenFailure(target);
        });
        return;
    }
    std::wstring lnkTarget = ResolveShortcutTarget(full);
    if (!lnkTarget.empty() && IsDirectoryPath(lnkTarget)) {
        tab->Navigate(lnkTarget, [this, lnkTarget](bool ok) {
            if (!ok && !disposed_) ReportOpenFailure(lnkTarget);
        });
        return;
    }
    std::wstring error;
    if (!OpenWithShell(hwnd_, full, &error)) ui::ShowError(hwnd_, L"열 수 없습니다: " + error, L"파일 열기");
}

void PaneView::SelectAfterRefresh(const std::wstring& name) {
    if (files_) files_->SelectOnlyByName(name);
}

void PaneView::CreateFolder() {
    auto tab = SelectedTab();
    if (!tab || path::IsThisPc(tab->Path())) return;
    std::wstring name = L"새 폴더";
    auto validate = [](const std::wstring& input) -> std::wstring {
        bool any = false;
        size_t pos = 0;
        while (pos <= input.size()) {
            size_t e = input.find_first_of(L"\\/", pos);
            if (e == std::wstring::npos) e = input.size();
            std::wstring seg = input.substr(pos, e - pos);
            pos = e + 1;
            if (seg.empty()) continue;
            any = true;
            std::wstring err = path::ValidateName(seg);
            if (!err.empty()) return err;
        }
        return any ? std::wstring() : std::wstring(L"폴더 이름을 입력하세요.");
    };
    if (!InputDialog(hwnd_, L"새 폴더", L"새 폴더 이름 ('\\' 로 구분하면 하위 폴더까지 만듭니다)", name, 0, static_cast<int>(name.size()), L"만들기", validate)) {
        FocusFiles();
        return;
    }
    std::vector<std::wstring> segments;
    size_t pos = 0;
    while (pos <= name.size()) {
        size_t e = name.find_first_of(L"\\/", pos);
        if (e == std::wstring::npos) e = name.size();
        if (e > pos) segments.push_back(name.substr(pos, e - pos));
        pos = e + 1;
    }
    if (segments.empty()) {
        FocusFiles();
        return;
    }
    std::wstring target = tab->Path();
    for (const auto& s : segments) target = path::Combine(target, s);
    std::wstring error;
    if (!CreateDirectories(hwnd_, target, &error)) {
        if (!error.empty()) ui::ShowError(hwnd_, L"폴더를 만들 수 없습니다: " + error, L"새 폴더");
        FocusFiles();
        return;
    }
    const std::wstring first = segments[0];
    tab->Refresh([this, first](bool ok) {
        if (ok && !disposed_) {
            SelectAfterRefresh(first);
            FocusFiles();
        }
    });
}

// ---- 북마크 ----

void PaneView::AddBookmarksFromPaths(const std::vector<std::wstring>& paths) {
    auto& settings = SettingsService::Get();
    bool changed = false;
    std::wstring firstError;
    for (const auto& p : paths) {
        std::wstring normalized, err;
        if (!path::TryNormalize(p, L"", normalized, &err) || !IsDirectoryPath(normalized)) continue;   // 폴더만 북마크
        if (settings.AddBookmark(normalized, &err)) {
            changed = true;
            if (auto t = SelectedTab()) settings.state.bookmarks.back().columns = t->columns;   // 현재 탭의 열 너비를 함께 저장
        }
        else if (!err.empty() && firstError.empty()) firstError = err;
    }
    if (changed) {
        std::wstring error;
        if (!settings.Save(&error)) ui::ShowError(hwnd_, L"설정을 저장하지 못했습니다: " + error);
        if (cb.bookmarksChanged) cb.bookmarksChanged();
    }
    if (!firstError.empty()) ui::ShowError(hwnd_, firstError);
}

bool PaneView::IsCurrentPathBookmarked() const {
    auto t = SelectedTab();
    if (!t) return false;
    const std::wstring cur = t->Path();
    if (cur.empty()) return false;
    for (const auto& b : SettingsService::Get().state.bookmarks) {
        if (EqualsNoCase(b.path, cur)) return true;
    }
    return false;
}

void PaneView::ToggleCurrentBookmark() {
    auto t = SelectedTab();
    if (!t) return;
    const std::wstring cur = t->Path();
    if (cur.empty()) return;
    auto& settings = SettingsService::Get();
    for (size_t i = 0; i < settings.state.bookmarks.size(); ++i) {
        if (EqualsNoCase(settings.state.bookmarks[i].path, cur)) {
            DeleteBookmark(static_cast<int>(i));
            return;
        }
    }
    AddBookmarksFromPaths({cur});
}

void PaneView::OpenBookmarkInNewTab(int index) {
    const auto& marks = SettingsService::Get().state.bookmarks;
    if (index < 0 || index >= static_cast<int>(marks.size())) return;
    const Bookmark mark = marks[static_cast<size_t>(index)];
    auto cur = SelectedTab();
    auto tab = MakeTab(mark.path, cur ? cur->Mode() : ViewMode::Details);
    tab->SetColor(CLR_INVALID);
    tab->columns = mark.columns;
    tabs_.push_back(tab);
    tabsDirty_ = true;
    SelectTab(static_cast<int>(tabs_.size()) - 1);
}

void PaneView::AddCurrentBookmark() {
    if (auto t = SelectedTab()) AddBookmarksFromPaths({t->Path()});
}

void PaneView::EditBookmark(int index) {
    auto& settings = SettingsService::Get();
    if (index < 0 || index >= static_cast<int>(settings.state.bookmarks.size())) return;
    Bookmark copy = settings.state.bookmarks[static_cast<size_t>(index)];
    if (!BookmarkDialog(hwnd_, copy)) {
        FocusFiles();
        return;
    }
    settings.state.bookmarks[static_cast<size_t>(index)] = copy;
    std::wstring error;
    if (!settings.Save(&error)) ui::ShowError(hwnd_, L"설정을 저장하지 못했습니다: " + error);
    if (cb.bookmarksChanged) cb.bookmarksChanged();
    FocusFiles();
}

void PaneView::DeleteBookmark(int index) {
    auto& settings = SettingsService::Get();
    if (index < 0 || index >= static_cast<int>(settings.state.bookmarks.size())) return;
    settings.state.bookmarks.erase(settings.state.bookmarks.begin() + index);
    std::wstring error;
    if (!settings.Save(&error)) ui::ShowError(hwnd_, L"설정을 저장하지 못했습니다: " + error);
    if (cb.bookmarksChanged) cb.bookmarksChanged();
}

// ---- 폴더 그룹 ----

void PaneView::AddFolderGroupFromCurrent() {
    FolderGroup group;
    for (const auto& t : tabs_) {
        if (Trim(t->Path()).empty()) continue;
        group.paths.push_back(t->Path());
        group.modes.push_back(t->Mode());
        group.colors.push_back(t->Color());
        group.columns.push_back(t->columns);
    }
    if (group.paths.empty()) return;
    std::wstring trimmed = group.paths[0];
    while (!trimmed.empty() && trimmed.back() == L'\\') trimmed.pop_back();
    group.name = path::FileName(trimmed);
    if (Trim(group.name).empty()) group.name = group.paths[0];
    auto cur = SelectedTab();
    group.mode = cur ? cur->Mode() : ViewMode::Details;
    auto& settings = SettingsService::Get();
    settings.state.folderGroups.push_back(std::move(group));
    std::wstring error;
    if (!settings.Save(&error)) ui::ShowError(hwnd_, L"설정을 저장하지 못했습니다: " + error);
}

void PaneView::LoadFolderGroup(const FolderGroup& group) {
    if (group.paths.empty()) return;
    // 첫 탭만 남기고 모두 닫은 뒤, 그룹의 폴더를 차례로 연다.
    while (tabs_.size() > 1) {
        auto tabToClose = tabs_.back();
        CloseTab(tabToClose);
    }
    auto first = SelectedTab();
    if (!first) return;
    first->SetMode(!group.modes.empty() ? group.modes[0] : group.mode);
    first->Navigate(group.paths[0]);
    if (!group.columns.empty()) first->columns = group.columns[0];
    if (!group.colors.empty()) first->SetColor(group.colors[0]);
    for (size_t i = 1; i < group.paths.size(); ++i) {
        ViewMode m = i < group.modes.size() ? group.modes[i] : group.mode;
        auto tab = MakeTab(group.paths[i], m);
        if (i < group.colors.size()) tab->SetColor(group.colors[i]);
        if (i < group.columns.size()) tab->columns = group.columns[i];
        tabs_.push_back(tab);
        tabsDirty_ = true;
        SelectTab(static_cast<int>(tabs_.size()) - 1);
    }
}

namespace {
// 메뉴 글자에서 '&' 는 단축키 표시이므로 두 번 써서 그대로 보이게 한다.
std::wstring MenuText(const std::wstring& s) {
    std::wstring r;
    r.reserve(s.size());
    for (wchar_t c : s) {
        if (c == L'&') r += L'&';
        r += c;
    }
    return r;
}

// 너무 긴 경로는 앞을 줄여 메뉴 폭이 화면을 넘지 않게 한다.
std::wstring ShortenPathForMenu(const std::wstring& p) {
    constexpr size_t kMax = 70;
    if (p.size() <= kMax) return p;
    return L"…" + p.substr(p.size() - (kMax - 1));
}
}  // namespace

void PaneView::ShowFolderGroupMenu() {
    if (groupMenu_) {
        DestroyMenu(groupMenu_);   // 하위 메뉴도 함께 삭제된다
        groupMenu_ = nullptr;
    }
    groupSubMenus_.clear();
    groupMenu_ = CreatePopupMenu();
    AppendLocalizedMenuW(groupMenu_, MF_STRING, 1, L"폴더 그룹 추가");
    AppendLocalizedMenuW(groupMenu_, MF_STRING, 2, L"폴더 그룹 수정");
    const auto& groups = SettingsService::Get().state.folderGroups;
    if (!groups.empty()) AppendLocalizedMenuW(groupMenu_, MF_SEPARATOR, 0, nullptr);
    // 위치(인덱스)로 알림을 받아야 항목 오른쪽 클릭(WM_MENURBUTTONUP)과 하위 메뉴 항목을 구분할 수 있다.
    MENUINFO mi{};
    mi.cbSize = sizeof mi;
    mi.fMask = MIM_STYLE;
    mi.dwStyle = MNS_NOTIFYBYPOS;
    for (size_t i = 0; i < groups.size(); ++i) {
        HMENU sub = CreatePopupMenu();
        AppendLocalizedMenuW(sub, MF_STRING, 1, L"그룹 열기");
        AppendLocalizedMenuW(sub, MF_SEPARATOR, 0, nullptr);
        for (const auto& p : groups[i].paths) ::AppendMenuW(sub, MF_STRING, 1, MenuText(ShortenPathForMenu(p)).c_str());
        SetMenuInfo(sub, &mi);
        SetMenuDefaultItem(sub, 0, TRUE);
        ::AppendMenuW(groupMenu_, MF_POPUP, reinterpret_cast<UINT_PTR>(sub), MenuText(groups[i].name).c_str());
        groupSubMenus_.push_back(sub);
    }
    SetMenuInfo(groupMenu_, &mi);
    POINT pt{groupBtn_.left, groupBtn_.bottom};
    ClientToScreen(hwnd_, &pt);
    TrackPopupMenuEx(groupMenu_, TPM_LEFTALIGN | TPM_TOPALIGN, pt.x, pt.y, hwnd_, nullptr);
}

void PaneView::OnGroupMenuCommand(HMENU menu, int index) {
    if (index < 0) return;
    if (menu == groupMenu_) {
        if (index == 0) AddFolderGroupFromCurrent();
        else if (index == 1) {
            FolderGroupManagerDialog(GetAncestor(hwnd_, GA_ROOT));
            FocusFiles();
        }
        return;
    }
    // 그룹의 하위 메뉴: 0 = 그룹 열기, 1 = 구분선, 2 이상 = 그룹에 속한 경로
    const auto& groups = SettingsService::Get().state.folderGroups;
    for (size_t gi = 0; gi < groupSubMenus_.size() && gi < groups.size(); ++gi) {
        if (groupSubMenus_[gi] != menu) continue;
        if (index == 0) {
            FolderGroup copy = groups[gi];
            LoadFolderGroup(copy);
        } else if (index >= 2) {
            const size_t pi = static_cast<size_t>(index - 2);
            if (pi < groups[gi].paths.size()) {
                const std::wstring target = groups[gi].paths[pi];
                NavigateSelected(target);
            }
        }
        return;
    }
}

void PaneView::OnGroupMenuRightClick(int index) {
    if (index < 3) return;
    auto& settings = SettingsService::Get();
    size_t gi = static_cast<size_t>(index - 3);
    if (gi >= settings.state.folderGroups.size()) return;
    HMENU sub = CreatePopupMenu();
    AppendLocalizedMenuW(sub, MF_STRING, kCmdGroupEdit, L"폴더 그룹 수정");
    AppendLocalizedMenuW(sub, MF_STRING, kCmdGroupDelete, L"폴더 그룹 삭제");
    POINT pt;
    GetCursorPos(&pt);
    UINT cmd = static_cast<UINT>(TrackPopupMenuEx(sub, TPM_RETURNCMD | TPM_RECURSE | TPM_RIGHTBUTTON, pt.x, pt.y, hwnd_, nullptr));
    DestroyMenu(sub);
    if (cmd == 0) return;
    EndMenu();   // 부모 메뉴를 닫는다
    HWND owner = GetAncestor(hwnd_, GA_ROOT);
    if (cmd == kCmdGroupEdit) {
        FolderGroup copy = settings.state.folderGroups[gi];
        if (FolderGroupEditDialog(owner, copy)) {
            settings.state.folderGroups[gi] = copy;
            std::wstring error;
            if (!settings.Save(&error)) ui::ShowError(owner, L"설정을 저장하지 못했습니다: " + error);
        }
        FocusFiles();
    } else if (cmd == kCmdGroupDelete) {
        if (ShowLocalizedMessageBoxW(owner, (L"폴더 그룹 '" + settings.state.folderGroups[gi].name + L"'을(를) 삭제하시겠습니까?").c_str(), L"폴더 그룹 삭제",
                        MB_YESNO | MB_ICONQUESTION) == IDYES) {
            settings.state.folderGroups.erase(settings.state.folderGroups.begin() + static_cast<std::ptrdiff_t>(gi));
            std::wstring error;
            if (!settings.Save(&error)) ui::ShowError(owner, L"설정을 저장하지 못했습니다: " + error);
        }
        FocusFiles();
    }
}

// ---- 파일 목록 메뉴 ----

void PaneView::ShowFilesMenu(POINT screen) {
    auto entries = SelectedEntries();
    auto selPaths = SelectedPaths();
    HMENU menu = CreatePopupMenu();
    auto flag = [](bool enabled) { return static_cast<UINT>(MF_STRING | (enabled ? MF_ENABLED : MF_GRAYED)); };
    AppendLocalizedMenuW(menu, flag(!entries.empty()), kCmdOpen, L"열기");
    AppendLocalizedMenuW(menu, MF_STRING, kCmdNewFolder, L"새 폴더");
    std::wstring termDir = (entries.size() == 1 && entries[0].IsDir() && !selPaths.empty()) ? selPaths[0] : CurrentPath();
    AppendLocalizedMenuW(menu, flag(!termDir.empty() && !path::IsThisPc(termDir)), kCmdOpenTerminal, L"터미널에서 열기");

    ArchiverInfo archiver = DetectPrimaryArchiver();
    if (!entries.empty() && !selPaths.empty() && archiver.kind != ArchiverKind::None) {
        const bool singleArchive = (entries.size() == 1 && !entries[0].IsDir() && IsArchiveFile(selPaths[0]));
        AppendLocalizedMenuW(menu, MF_SEPARATOR, 0, nullptr);
        if (singleArchive) {
            std::wstring folderName = StripArchiveExt(path::FileName(selPaths[0]));
            std::wstring extractLabel = MenuText(folderName + L"\\에 풀기");
            ::AppendMenuW(menu, MF_STRING, kCmdExtractToFolder, extractLabel.c_str());
        } else {
            ::AppendMenuW(menu, MF_STRING, kCmdCompressArchive, L"압축하기");
        }
    }

    AppendLocalizedMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendLocalizedMenuW(menu, flag(!entries.empty()), kCmdCopy, L"복사\tCtrl+C");
    AppendLocalizedMenuW(menu, flag(!entries.empty()), kCmdCut, L"잘라내기\tCtrl+X");
    AppendLocalizedMenuW(menu, flag(ClipboardHasFiles()), kCmdPaste, L"붙여넣기\tCtrl+V");
    AppendLocalizedMenuW(menu, flag(entries.size() == 1), kCmdRename, L"이름 바꾸기\tF2");
    AppendLocalizedMenuW(menu, flag(!entries.empty()), kCmdDelete, L"삭제\tDel");
    AppendLocalizedMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendLocalizedMenuW(menu, MF_STRING, kCmdRefresh, L"새로 고침\tF5");
    const bool oneFile = selPaths.size() == 1;
    if (oneFile && EqualsNoCase(path::Extension(selPaths[0]), L".ps1"))
        AppendLocalizedMenuW(menu, MF_STRING, kCmdRunPowerShell, L"PowerShell에서 실행");
    AppendLocalizedMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendLocalizedMenuW(menu, flag(oneFile), kCmdProperties, L"속성\tAlt+Enter");

    UINT cmd = static_cast<UINT>(TrackPopupMenuEx(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_LEFTALIGN | TPM_TOPALIGN, screen.x, screen.y, hwnd_, nullptr));
    DestroyMenu(menu);   // 하위 메뉴도 함께 삭제된다
    if (cmd == 0) {
        FocusFiles();
        return;
    }
    switch (cmd) {
        case kCmdOpen: if (cb.action) cb.action(this, FileAction::Open); break;
        case kCmdNewFolder: CreateFolder(); break;
        case kCmdOpenTerminal: {
            if (!termDir.empty() && !path::IsThisPc(termDir)) {
                std::wstring params = L"-d \"" + termDir + L"\"";
                HINSTANCE res = ShellExecuteW(hwnd_, L"open", L"wt.exe", params.c_str(), termDir.c_str(), SW_SHOWNORMAL);
                if (reinterpret_cast<INT_PTR>(res) <= 32) {
                    ShellExecuteW(hwnd_, L"open", L"cmd.exe", nullptr, termDir.c_str(), SW_SHOWNORMAL);
                }
            }
            break;
        }
        case kCmdExtractToFolder:
            if (selPaths.size() == 1) ExecuteExtractToFolder(hwnd_, archiver, selPaths[0]);
            break;
        case kCmdCompressArchive:
            if (!selPaths.empty()) ExecuteCompressArchive(hwnd_, archiver, selPaths, CurrentPath());
            break;
        case kCmdCopy: if (cb.action) cb.action(this, FileAction::Copy); break;
        case kCmdCut: if (cb.action) cb.action(this, FileAction::Cut); break;
        case kCmdPaste: if (cb.action) cb.action(this, FileAction::Paste); break;
        case kCmdRename: if (cb.action) cb.action(this, FileAction::Rename); break;
        case kCmdDelete:
            if (cb.action) cb.action(this, GetKeyState(VK_SHIFT) < 0 ? FileAction::PermanentDelete : FileAction::Delete);
            break;
        case kCmdRunPowerShell: if (selPaths.size() == 1) ShellExecuteW(hwnd_, L"open", L"powershell.exe", (L"-NoProfile -ExecutionPolicy Bypass -File \"" + selPaths[0] + L"\"").c_str(), CurrentPath().c_str(), SW_SHOWNORMAL); break;
        case kCmdProperties: if (selPaths.size() == 1) { SHELLEXECUTEINFOW sei{}; sei.cbSize = sizeof(sei); sei.fMask = SEE_MASK_INVOKEIDLIST; sei.hwnd = hwnd_; sei.lpVerb = L"properties"; sei.lpFile = selPaths[0].c_str(); sei.nShow = SW_SHOWNORMAL; ShellExecuteExW(&sei); } break;
        case kCmdRefresh: Refresh(); break;
        default: break;
    }
}

// ---- FileView::Host ----

void PaneView::FvActivate() {
    if (cb.activated) cb.activated(this);
}
void PaneView::FvSelectionChanged() { InvalidateRect(hwnd_, &statusRect_, FALSE); }
void PaneView::FvOpen() {
    if (cb.action) cb.action(this, FileAction::Open);
}
void PaneView::FvContextMenu(POINT screen) { ShowFilesMenu(screen); }
void PaneView::FvSortRequested(SortKey key) {
    auto tab = SelectedTab();
    if (!tab) return;
    // 같은 열을 오름차순으로 보고 있을 때만 내림차순으로 바꾼다(WPF 버전과 같은 규칙)
    bool desc = tab->SortColumn() == key && !tab->SortDescending();
    tab->Sort(key, desc);
}

void PaneView::FvRenameCommitted(const std::wstring& fullPath, const std::wstring& newName) {
    if (cb.rename) cb.rename(this, fullPath, newName);
}

DWORD PaneView::FvDropFiles(const std::vector<std::wstring>& paths, const std::wstring& targetDir, DWORD keys, const std::wstring& exe, POINT screen) {
    if (paths.empty()) return DROPEFFECT_NONE;
    enum Action { Default, Compress, Copy, Move, Run, Cancel };
    const bool right = (keys & MK_RBUTTON) != 0;
    const bool en = SettingsService::Get().state.language == UiLanguage::English;
    UINT action = exe.empty() ? Default : Run;
    if (right) {
        HMENU menu = CreatePopupMenu();
        if (!menu) return DROPEFFECT_NONE;
        AppendMenuW(menu, MF_STRING, Compress, en ? L"Compress" : L"압축하기");
        AppendMenuW(menu, MF_STRING, Copy, en ? L"Copy" : L"복사하기");
        AppendMenuW(menu, MF_STRING, Move, en ? L"Move" : L"이동하기");
        if (!exe.empty()) AppendMenuW(menu, MF_STRING, Run, en ? L"Open with this program" : L"이 프로그램으로 실행");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, Cancel, en ? L"Cancel" : L"취소");
        action = TrackPopupMenuEx(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, screen.x, screen.y, hwnd_, nullptr);
        DestroyMenu(menu);
        if (action < Compress || action > Run) return DROPEFFECT_NONE;
    }
    if (action == Run) {
        std::wstring args;
        for (const auto& p : paths) {
            if (EqualsNoCase(p, exe) || p.find(L'"') != std::wstring::npos) return DROPEFFECT_NONE;
            if (!args.empty()) args += L" ";
            size_t end = p.size();
            while (end && p[end - 1] == L'\\') --end;
            args += QuoteArg(p + p.substr(end));
        }
        if (!LaunchProcessDetached(exe, args, path::Parent(exe))) {
            ui::ShowError(hwnd_, en ? L"Could not launch the program." : L"프로그램을 실행하지 못했습니다.");
            return DROPEFFECT_NONE;
        }
        return DROPEFFECT_COPY;
    }
    if (targetDir.empty() || path::IsThisPc(targetDir)) return DROPEFFECT_NONE;
    for (const auto& p : paths) if (EqualsNoCase(p, targetDir)) return DROPEFFECT_NONE;
    if (action == Compress) {
        ExecuteCompressArchive(hwnd_, DetectPrimaryArchiver(), paths, targetDir);
        return DROPEFFECT_COPY;
    }
    bool isMove = right ? action == Move : (keys & MK_SHIFT) != 0;
    if (!right && !isMove && !(keys & MK_CONTROL)) {
        wchar_t dstVolume[MAX_PATH]{};
        bool sameVolume = GetVolumePathNameW(targetDir.c_str(), dstVolume, MAX_PATH) != FALSE;
        for (const auto& src : paths) {
            wchar_t srcVolume[MAX_PATH]{};
            if (!GetVolumePathNameW(src.c_str(), srcVolume, MAX_PATH) || _wcsicmp(srcVolume, dstVolume) != 0) { sameVolume = false; break; }
        }
        isMove = sameVolume;
    }
    std::vector<std::wstring> filtered;
    filtered.reserve(paths.size());
    for (const auto& p : paths) {
        if ((right && !isMove) || !EqualsNoCase(path::Parent(p), targetDir)) {
            filtered.push_back(p);
        }
    }
    if (filtered.empty()) return DROPEFFECT_NONE;
    if (isMove) {
        RunMove(filtered, targetDir, hwnd_);
    } else {
        RunCopy(filtered, targetDir, hwnd_);
    }
    return isMove ? DROPEFFECT_MOVE : DROPEFFECT_COPY;
}

// 열 너비를 바꾸면, 같은 폴더를 가리키는 북마크에도 그 너비를 기억시킨 뒤 설정을 저장한다.
void PaneView::FvColumnsResized() {
    if (auto t = SelectedTab()) {
        for (auto& b : SettingsService::Get().state.bookmarks)
            if (EqualsNoCase(b.path, t->Path())) b.columns = t->columns;
    }
    if (cb.columnsChanged) cb.columnsChanged();
}

void PaneView::SetColumnWidthsForAllTabs(const ColumnWidths& columns) {
    for (auto& tab : tabs_) {
        tab->columns = columns;
        for (auto& bookmark : SettingsService::Get().state.bookmarks)
            if (EqualsNoCase(bookmark.path, tab->Path())) bookmark.columns = columns;
    }
    if (files_) files_->RepaintNow();
}

}  // namespace ft
