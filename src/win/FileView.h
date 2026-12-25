// 파일 목록 컨트롤. 자세히 / 큰 아이콘(128px) / 보통 아이콘(64px)을 하나의 직접 그리기 창으로 구현한다.
// 보이는 행만 그리고(가상화), 아이콘은 ImageService 에서 즉시 받아 그린다.
#pragma once
#include "FolderTab.h"
#include "Images.h"
#include "Win.h"

namespace ft {

class FileView {
public:
    // 이 컨트롤을 소유한 패널이 구현한다.
    struct Host {
        virtual ~Host() = default;
        virtual void FvActivate() = 0;                   // 클릭/포커스: 활성 패널로 지정
        virtual void FvSelectionChanged() = 0;
        virtual void FvOpen() = 0;                       // 더블 클릭
        virtual void FvContextMenu(POINT screen) = 0;
        virtual void FvSortRequested(SortKey key) = 0;
        virtual void FvColumnsResized() {}               // 열 너비 조절이 끝남(설정 저장 후 호출)
        virtual DWORD FvDropFiles(const std::vector<std::wstring>& paths, const std::wstring& targetDir, DWORD keys, const std::wstring& exe, POINT screen) = 0;
        virtual void FvRenameCommitted(const std::wstring& fullPath, const std::wstring& newName) {}
    };

    static bool RegisterWindowClass(HINSTANCE instance);
    static FileView* Create(HWND parent, Host* host);
    ~FileView();

    HWND hwnd() const { return hwnd_; }

    std::shared_ptr<FolderTab> tab() const { return tab_; }
    void GetViewState(FolderViewState& out) const;
    void SetTab(std::shared_ptr<FolderTab> tab);          // 표시할 탭을 바꾼다(이전 탭의 선택·스크롤은 탭에 저장)
    void OnTabChanged(unsigned what);                     // 현재 탭의 변경 알림(TabChange 비트)
    void SaveStateToTab();
    void ApplyMetrics();                                  // DPI·여백 설정이 바뀌었을 때

    int SelectedCount() const { return selCount_; }
    std::wstring NextSurvivingNameAfterDelete() const;
    std::wstring FirstSelectedName() const;
    std::vector<FileEntry> SelectedEntries() const;
    std::vector<std::wstring> SelectedPaths() const;
    void SelectOnlyByName(const std::wstring& name);      // 선택하고 화면에 보이게 한다
    bool HasFocus() const;
    bool HandleFindKey(WPARAM key);
    void Focus();
    void RepaintNow();
    // Ctrl+F 검색 상자의 입력을 본문에 반영: 2글자 이상이면 일치하는 이름을 강조하고 Tab 으로 옮겨 다닌다
    void SetLiveFind(const std::wstring& text);
    void ClearLiveFind();
    void FindStep(bool reverse);
    void FitColumns();   // 한 번만: 크기·날짜 열을 글자에 맞추고 나머지를 이름 열로
    std::wstring FullPath(const FileEntry& e) const;
    DWORD HandleDroppedFiles(const std::vector<std::wstring>& paths, int targetItemIdx, DWORD keyState, POINT screen);
    void BeginRename();
    bool IsRenaming() const { return renameEdit_ != nullptr; }
    void CancelRename();

private:
    friend class FileDropTarget;
    FileView() = default;
    static LRESULT CALLBACK WndProc(HWND, UINT, WPARAM, LPARAM);
    static LRESULT CALLBACK RenameEditProc(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);
    LRESULT HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam);

    // 배치
    struct Metrics {
        int rowH = 30, headerH = 18, iconPx = 64, tileW = 100, tileH = 100, nameIcon = 20;
    };
    void ComputeLayout();
    int ItemCount() const { return items_ ? static_cast<int>(items_->size()) : 0; }
    int ContentHeight() const;
    int MaxScroll() const;
    void UpdateScrollBar();
    void SetScroll(int y);
    void EnsureVisible(int index);
    int  HitTest(int x, int y) const;
    RECT ItemRect(int index) const;         // 클라이언트 좌표
    RECT ThumbRect() const;
    void ColumnLayout(int& nameW, int& sizeW, int& modW) const;
    ColumnWidths MeasureFitColumns() const;   // 크기/날짜 열이 글자에 딱 맞는 너비(DIP)
    int  HeaderDivider(int x) const;        // 1 = 이름|크기, 2 = 크기|수정, 0 = 없음
    int  HeaderColumn(int x) const;

    // 선택
    void ClearSelection();
    void SelectOnly(int i);
    void SelectRange(int a, int b);
    void ToggleSelect(int i);
    void NotifySelection();
    void MoveFocus(int target, bool extend, bool ctrlOnly);
    void RestoreSelection(const std::vector<std::wstring>& names, const std::wstring& focusName);
    bool SelectTopVisibleItemIfNeeded();

    // 그리기
    void Paint();
    void PaintDetails(HDC dc, uint64_t frame);
    void PaintTiles(HDC dc, uint64_t frame);
    void DrawSortArrow(HDC dc, int cx, int cy, bool descending);

    // 메시지 처리
    void OnLButtonDown(int x, int y, WPARAM keys);
    void OnMouseMove(int x, int y, WPARAM keys);
    void OnLButtonUp(int x, int y);
    void OnKeyDown(WPARAM key);
    void OnChar(wchar_t ch);
    void UpdateFind();
    void EndFind(bool restore);
    void PaintFindBar(HDC dc);
    void DrawFindName(HDC dc, int index, const std::wstring& name, RECT rc, UINT flags);
    bool Finding() const { return findActive_; }
    std::wstring Query() const { return typeBuf_ + composing_; }   // 확정된 글자 + IME 조합 중인 글자
    void BeginTypeSession(DWORD now);
    void OnComposition(const std::wstring& comp);        // IME 조합 문자열이 바뀜(한글 입력 중)
    void RefreshFindMatches();                           // 포커스는 옮기지 않고 일치 목록만 다시 만든다
    void OnWheel(int delta);
    void UpdateTooltipText(NMTTDISPINFOW* info);
    RECT RenameEditRect(int index) const;
    void PositionRenameEdit();
    void FinishRename(bool commit);

    HWND hwnd_ = nullptr;
    HWND tip_ = nullptr;
    Host* host_ = nullptr;
    std::shared_ptr<FolderTab> tab_;
    std::shared_ptr<const std::vector<FileEntry>> items_;
    std::wstring dir_;
    ViewMode mode_ = ViewMode::Details;
    Metrics m_;
    int cw_ = 0, ch_ = 0;
    int cols_ = 1;
    int scrollY_ = 0;

    std::vector<char> sel_;
    int selCount_ = 0;
    int anchor_ = -1, focus_ = -1;
    bool pendingInitialSelection_ = false;

    // 크기/날짜 열 너비는 SettingsService 의 공통 값을 쓴다(보기 모드·패널과 무관, 재시작 후에도 유지)
    static constexpr int kNameMinDip = 130;

    // 마우스 상태
    void SetDropHover(int index);
    int dropHover_ = -1;
    bool rightCandidate_ = false;
    bool dragCandidate_ = false;
    POINT downPt_{0, 0};
    bool draggingThumb_ = false;
    bool marqueePending_ = false;
    bool marqueeActive_ = false;
    POINT marqueeStart_{0, 0};     // 콘텐츠 좌표(x, y + scrollY_)
    POINT marqueeCur_{0, 0};       // 클라이언트 좌표
    std::vector<char> marqueeBaseSel_;
    int dragStartY_ = 0;
    int dragStartScroll_ = 0;
    int collapseTo_ = -1;       // 여러 항목 선택 중 클릭: 버튼을 뗄 때 이 항목만 선택
    int resizingCol_ = 0;       // 헤더 구분선 드래그 중인 열(1 또는 2)
    int resizeStartX_ = 0, resizeStartDip_ = 0;
    int headerDown_ = -1;       // 헤더 클릭 후보 열
    bool resized_ = false;
    int hot_ = -1;
    std::wstring tipText_;

    std::wstring typeBuf_;
    std::wstring composing_;     // IME 가 조합 중인 글자(아직 확정 전)
    bool liveFind_ = false;      // 검색 상자 입력으로 찾기 중
    bool typeSession_ = false;   // 첫 글자를 입력한 뒤 검색 입력이 이어지는 중
    bool findActive_ = false;
    DWORD firstCharTick_ = 0;
    std::vector<int> findMatches_;
    std::vector<char> findSavedSelection_;
    int findSavedFocus_ = -1, findSavedAnchor_ = -1, findSavedScroll_ = 0;
    int findSavedCount_ = 0;
    int fullH_ = 0;

    // 그리기 자원
    HDC memDc_ = nullptr, scratchDc_ = nullptr;
    HBITMAP backBmp_ = nullptr, backOld_ = nullptr;
    int backW_ = 0, backH_ = 0;
    EpochPtr epoch_ = std::make_shared<std::atomic<uint64_t>>(0);
    IDropTarget* dropTarget_ = nullptr;

    // 인라인 이름 바꾸기
    HWND renameEdit_ = nullptr;
    int renameIndex_ = -1;
    std::wstring renameOldName_;
    std::wstring renameOldPath_;
    bool renameFinishing_ = false;
    HBRUSH renameBrush_ = nullptr;
    COLORREF renameBrushColor_ = CLR_INVALID;
};

}  // namespace ft
