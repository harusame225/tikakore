//-----------------------------------------------------------------------------
// Includes
//-----------------------------------------------------------------------------
#include <Windows.h>
#include <cstdint>
#include <cmath>
#include "Application.h"
#include "game.h"
#include "system/imgui/imgui.h"

//-----------------------------------------------------------------------------
// Constant Values.
//-----------------------------------------------------------------------------
constexpr auto ClassName = TEXT("2026 GM31 ひな形");        //!< ウィンドウクラス名.
constexpr auto WindowName = TEXT("2026 GM31 ひな形");        //!< ウィンドウ名.

//-----------------------------------------------------------------------------
// Class Static
//-----------------------------------------------------------------------------
HINSTANCE  Application::m_hInst;        //!< インスタンスハンドルです.
HWND       Application::m_hWnd;         //!< ウィンドウハンドルです.
uint32_t   Application::m_Width;        //!< ウィンドウの横幅です.
uint32_t   Application::m_Height;       //!< ウィンドウの縦幅です.
bool       Application::m_isFullscreen = false;
LONG_PTR   Application::m_windowedStyle{};
LONG_PTR   Application::m_windowedExtendedStyle{};
WINDOWPLACEMENT Application::m_windowedPlacement{sizeof(WINDOWPLACEMENT)};

// ImGuiのWin32プロシージャハンドラ(マウス対応)
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

///////////////////////////////////////////////////////////////////////////////
// Application class
///////////////////////////////////////////////////////////////////////////////

/**
 * @brief コンストラクタです.
 * @param width ウィンドウの横幅です.
 * @param height ウィンドウの縦幅です.
 * @details ウィンドウのサイズを初期化し、タイマー精度を設定します。
 */
Application::Application(uint32_t width, uint32_t height)
{
    m_Height = height;
    m_Width = width;

    timeBeginPeriod(1);
}

/**
 * @brief デストラクタです.
 * @details タイマー精度を元に戻します。
 */
Application::~Application()
{
    timeEndPeriod(1);
}

bool Application::ToggleFullscreen()
{
    if (!m_hWnd) return false;
    const auto setAttributes = [&](LONG_PTR style, LONG_PTR extendedStyle)
    {
        SetLastError(ERROR_SUCCESS);
        const bool styled = SetWindowLongPtr(m_hWnd, GWL_STYLE, style) != 0 || GetLastError() == ERROR_SUCCESS;
        SetLastError(ERROR_SUCCESS);
        const bool extended = SetWindowLongPtr(m_hWnd, GWL_EXSTYLE, extendedStyle) != 0 || GetLastError() == ERROR_SUCCESS;
        return styled && extended;
    };
    const auto refreshFrame = [&]()
    {
        return SetWindowPos(m_hWnd, nullptr, 0, 0, 0, 0,
            SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED) != FALSE;
    };
    const LONG_PTR previousStyle = GetWindowLongPtr(m_hWnd, GWL_STYLE);
    const LONG_PTR previousExtendedStyle = GetWindowLongPtr(m_hWnd, GWL_EXSTYLE);
    if (m_isFullscreen)
    {
        RECT fullscreenBounds{};
        if (!GetWindowRect(m_hWnd, &fullscreenBounds)) return false;
        if (!setAttributes(m_windowedStyle, m_windowedExtendedStyle) ||
            !SetWindowPlacement(m_hWnd, &m_windowedPlacement) || !refreshFrame())
        {
            setAttributes(previousStyle, previousExtendedStyle);
            SetWindowPos(m_hWnd, HWND_TOP, fullscreenBounds.left, fullscreenBounds.top,
                fullscreenBounds.right - fullscreenBounds.left, fullscreenBounds.bottom - fullscreenBounds.top,
                SWP_FRAMECHANGED | SWP_SHOWWINDOW);
            return false;
        }
        m_isFullscreen = false;
        return true;
    }

    WINDOWPLACEMENT placement{sizeof(WINDOWPLACEMENT)};
    MONITORINFO monitor{sizeof(MONITORINFO)};
    if (!GetWindowPlacement(m_hWnd, &placement) ||
        !GetMonitorInfo(MonitorFromWindow(m_hWnd, MONITOR_DEFAULTTONEAREST), &monitor)) return false;
    const RECT bounds = monitor.rcMonitor;
    if (bounds.right <= bounds.left || bounds.bottom <= bounds.top) return false;
    const LONG_PTR fullscreenStyle = (previousStyle & ~static_cast<LONG_PTR>(WS_OVERLAPPEDWINDOW)) | WS_POPUP;
    const LONG_PTR fullscreenExtendedStyle = previousExtendedStyle &
        ~static_cast<LONG_PTR>(WS_EX_DLGMODALFRAME | WS_EX_WINDOWEDGE | WS_EX_CLIENTEDGE | WS_EX_STATICEDGE);
    if (!setAttributes(fullscreenStyle, fullscreenExtendedStyle) ||
        !SetWindowPos(m_hWnd, HWND_TOP, bounds.left, bounds.top,
            bounds.right - bounds.left, bounds.bottom - bounds.top, SWP_FRAMECHANGED | SWP_SHOWWINDOW))
    {
        setAttributes(previousStyle, previousExtendedStyle);
        SetWindowPlacement(m_hWnd, &placement);
        refreshFrame();
        return false;
    }
    m_windowedStyle = previousStyle;
    m_windowedExtendedStyle = previousExtendedStyle;
    m_windowedPlacement = placement;
    m_isFullscreen = true;
    return true;
}

POINT Application::ClientToRenderPoint(POINT point)
{
    RECT client{};
    if (!m_hWnd || !GetClientRect(m_hWnd, &client)) return point;
    const int width = client.right - client.left;
    const int height = client.bottom - client.top;
    if (width <= 0 || height <= 0 || m_Width == 0 || m_Height == 0) return point;
    point.x = static_cast<LONG>(std::floor(static_cast<double>(point.x) * m_Width / width));
    point.y = static_cast<LONG>(std::floor(static_cast<double>(point.y) * m_Height / height));
    return point;
}

/**
 * @brief アプリケーションを実行します.
 * @details 初期化に成功した場合、メインループを開始します。
 */
void Application::Run()
{
    if (InitApp())
    {
        MainLoop();
    }

    TermApp();
}

/**
 * @brief アプリケーションの初期化を行います.
 * @return 初期化が成功した場合にtrueを返します。
 * @details ウィンドウの初期化が含まれます。
 */
bool Application::InitApp()
{
    // ウィンドウの初期化.
    if (!InitWnd())
    {
        return false;
    }

    // 正常終了.
    return true;
}

/**
 * @brief アプリケーションの終了処理を行います.
 * @details ウィンドウの終了処理が含まれます。
 */
void Application::TermApp()
{
    // ウィンドウの終了処理.
    TermWnd();
}

/**
 * @brief ウィンドウを初期化します.
 * @return 初期化に成功した場合にtrueを返します。
 * @details ウィンドウクラスの登録とウィンドウの生成を行います。
 */
bool Application::InitWnd()
{
    // インスタンスハンドルを取得.
    auto hInst = GetModuleHandle(nullptr);
    if (hInst == nullptr)
    {
        return false;
    }

    // ウィンドウの設定.
    WNDCLASSEX wc = {};
    wc.cbSize = sizeof(WNDCLASSEX);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hIcon = LoadIcon(hInst, IDI_APPLICATION);
    wc.hCursor = LoadCursor(hInst, IDC_ARROW);
    wc.hbrBackground = GetSysColorBrush(COLOR_BACKGROUND);
    wc.lpszMenuName = nullptr;
    wc.lpszClassName = ClassName;
    wc.hIconSm = LoadIcon(hInst, IDI_APPLICATION);

    // ウィンドウの登録.
    if (!RegisterClassEx(&wc))
    {
        return false;
    }

    // インスタンスハンドル設定.
    m_hInst = hInst;

    // ウィンドウのサイズを設定.
    RECT rc = {};
    rc.right = static_cast<LONG>(m_Width);
    rc.bottom = static_cast<LONG>(m_Height);

    // ウィンドウサイズを調整.
    auto style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU;
    AdjustWindowRect(&rc, style, FALSE);

    // ウィンドウを生成.
    m_hWnd = CreateWindowEx(
        0,
        ClassName,
        WindowName,
        style,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        rc.right - rc.left,
        rc.bottom - rc.top,
        nullptr,
        nullptr,
        m_hInst,
        nullptr);

    if (m_hWnd == nullptr)
    {
        return false;
    }

    // ウィンドウを表示.
    ShowWindow(m_hWnd, SW_SHOWNORMAL);

    // ウィンドウを更新.
    UpdateWindow(m_hWnd);

    // ウィンドウにフォーカスを設定.
    SetFocus(m_hWnd);

    // 正常終了.
    return true;
}

/**
 * @brief ウィンドウの終了処理を行います.
 * @details ウィンドウクラスの登録解除を行います。
 */
void Application::TermWnd()
{
    // ウィンドウの登録を解除.
    if (m_hInst != nullptr)
    {
        UnregisterClass(ClassName, m_hInst);
    }

    m_hInst = nullptr;
    m_hWnd = nullptr;
    m_isFullscreen = false;
}

/**
 * @brief メインループを実行します.
 * @details メッセージを処理します。WM_QUITメッセージを受け取るまで続きます。
 */
void Application::MainLoop()
{
    MSG msg = {};

    gameinit();

    while (WM_QUIT != msg.message)
    {
        if (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE) == TRUE)
        {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
        else {
            // ゲームループ
            gameloop();
        }
    }

    gamedispose();

}

/**
 * @brief ウィンドウプロシージャです.
 * @param hWnd ウィンドウハンドルです.
 * @param msg メッセージです.
 * @param wp WPARAM パラメータです.
 * @param lp LPARAM パラメータです.
 * @return 処理結果を返します.
 * @details ウィンドウのメッセージを処理します。
 */
LRESULT CALLBACK Application::WndProc(HWND hWnd, UINT msg, WPARAM wp, LPARAM lp)
{
    const bool imguiHandled = ImGui_ImplWin32_WndProcHandler(hWnd, msg, wp, lp) != 0;
    // 長押しの自動リピートと、デバッグUIへの文字入力では切り替えない。
    if (msg == WM_KEYDOWN && wp == 'F' && (lp & (static_cast<LPARAM>(1) << 30)) == 0 &&
        (!ImGui::GetCurrentContext() || !ImGui::GetIO().WantCaptureKeyboard))
    {
        ToggleFullscreen();
        return 0;
    }
    if (imguiHandled)
        return true;

    switch (msg)
    {
    case WM_DESTROY:
    {
        PostQuitMessage(0);
    }
    break;

    default:
    { /* DO_NOTHING */ }
    break;
    }

    return DefWindowProc(hWnd, msg, wp, lp);
}
