// 메인 창: 직접 그리는 제목 표시줄, 단일/좌우 분할 레이아웃, 전역 단축키, 파일 작업 실행, 설정 저장
#pragma once
#include "PaneView.h"

namespace ft {

class MainWindow {
public:
    static MainWindow* Create(HINSTANCE instance, int showCommand);
    HWND hwnd() const { return hwnd_; }
    void ApplyTheme();

    // 메시지 루프에서 TranslateMessage 전에 호출. 처리했으면 true.
    bool PreTranslate(const MSG& msg);

private:
    MainWindow() = default;
    static LRESULT CALLBACK WndProc(HWND, UINT, WPARAM, LPARAM);
    LRESULT HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam);

    // 제목 표시줄에서 마우스가 가리킬 수 있는 곳
    enum class TitleHit { None, Caption, Menu, Settings, Dual, Mode, Mini, Min, Max, Close };

    void CreateChildren();
    void LayoutAll();
    void LayoutTitleBar();
    void SetDual(bool enabled);
    void SetActive(PaneView* pane);
    void OpenSettings();
    void ToggleBookmarkBar();
    void RunAction(PaneView* pane, FileAction action);
    void OnOperationDone(OpResult* result);
    void RefreshVisible();
    void ToggleMini();
    void ApplyMiniAlwaysOnTop();
    void SaveState();
    bool OnClose();
    bool HandleKey(WPARAM key);
    PaneView* PaneFromWindow(HWND window) const;
    PaneView* ActivePane() const { return active_ ? active_ : left_.get(); }
    RECT PaneArea() const;
    RECT SplitterRect() const;

    // 제목 표시줄
    TitleHit HitTitle(int x, int y) const;
    void PaintTitleBar(HDC dc);
    void SetTitleHot(TitleHit hit);
    void InvalidateTitle();
    void ExecuteTitleButton(TitleHit hit);
    void ShowMainMenu();
    void ShowViewModeMenu();
    void ApplyViewMode(int index);

    HWND hwnd_ = nullptr;
    HWND lastFocus_ = nullptr;
    HWND tip_ = nullptr;
    std::unique_ptr<PaneView> left_, right_;
    PaneView* active_ = nullptr;
    bool dual_ = false;
    bool busy_ = false;
    PaneView* postDeletePane_ = nullptr;
    std::wstring postDeleteTargetName_;
    PaneView* postRenamePane_ = nullptr;
    std::wstring postRenameTargetName_;
    bool draggingSplitter_ = false;
    double leftFrac_ = 0.5;       // 좌우 분할 시 왼쪽 패널 비율
    UINT_PTR imageTimer_ = 0;

    RECT rcTitle_{}, rcMenu_{}, rcSettings_{}, rcDual_{}, rcMode_{}, rcMini_{}, rcMin_{}, rcMax_{}, rcClose_{}, rcSep_{};
    TitleHit hotTitle_ = TitleHit::None, pressedTitle_ = TitleHit::None;
    bool trackLeave_ = false, trackNcLeave_ = false;
};

}  // namespace ft
