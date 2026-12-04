#include "DebugUI.h"
#include "scenemanager.h"

namespace
{
    // ImGuiの入力はクライアント領域の実ピクセルで扱い、描画は固定解像度のゲーム用バッファへ行う。
    // このバックエンドはDisplayFramebufferScaleへの対応以前のもの。
    void RenderAtGameResolution(ImDrawData* data)
    {
        if (!data || data->DisplaySize.x <= 0 || data->DisplaySize.y <= 0 ||
            Application::GetWidth() == 0 || Application::GetHeight() == 0) return;
        const float scaleX = static_cast<float>(Application::GetWidth()) / data->DisplaySize.x;
        const float scaleY = static_cast<float>(Application::GetHeight()) / data->DisplaySize.y;
        const ImVec2 displayPos = data->DisplayPos;
        const ImVec2 displaySize = data->DisplaySize;
        const ImVec2 framebufferScale = data->FramebufferScale;
        const auto scaleDrawData = [&](float x, float y)
        {
            for (int list = 0; list < data->CmdListsCount; ++list)
                for (auto& vertex : data->CmdLists[list]->VtxBuffer)
                {
                    vertex.pos.x *= x;
                    vertex.pos.y *= y;
                }
            data->ScaleClipRects(ImVec2(x, y));
            data->DisplayPos.x *= x;
            data->DisplayPos.y *= y;
            data->DisplaySize.x *= x;
            data->DisplaySize.y *= y;
        };
        scaleDrawData(scaleX, scaleY);
        data->FramebufferScale = ImVec2(1, 1);
        ImGui_ImplDX11_RenderDrawData(data);
        // ImGuiの描画データを後で使う処理のため、CPU側のデータを復元する。
        scaleDrawData(1.0f / scaleX, 1.0f / scaleY);
        data->DisplayPos = displayPos;
        data->DisplaySize = displaySize;
        data->FramebufferScale = framebufferScale;
    }
}



std::vector<std::function<void(void)>> DebugUI::m_debugfunction;

void DebugUI::Init(ID3D11Device* device, ID3D11DeviceContext* context) 
{

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;     // キーボード操作を有効にする。
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;      // ゲームパッド操作を有効にする。

    // Dear ImGuiの表示スタイルを設定する。
    ImGui::StyleColorsDark();
    //ImGui::StyleColorsLight();

    io.Fonts->Clear();

    ImFontConfig cfg;
    cfg.OversampleH = 2;
    cfg.OversampleV = 1;
    cfg.MergeMode = false;

    // メイリオ or Yu Gothic を推奨（Windows 11 標準搭載）
    io.Fonts->AddFontFromFileTTF(
        "C:\\Windows\\Fonts\\meiryo.ttc",
        18.0f,
        &cfg,
        io.Fonts->GetGlyphRangesJapanese()   // ← ここが重要
    );
    io.Fonts->Build();

    // ウィンドウと描画のバックエンドを設定する。
    ImGui_ImplWin32_Init(Application::GetWindow());
    ImGui_ImplDX11_Init(device, context);
}

void DebugUI::DisposeUI() {
    m_debugfunction.clear();
    // 後始末
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
}

// デバッグ表示関数の登録
void DebugUI::RedistDebugFunction(std::function<void(void)> f) {
    m_debugfunction.push_back(std::move(f));
}

void DebugUI::Render() {
    // ImGuiの新しいフレームを開始
    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();

    // ウィンドウとデバッグ情報の描画
    const auto* scene = SceneManager::GetCurrentScene();
    if (scene && scene->showsDebugInformation())
    {
        ImGui::Begin("Debug Information");
        ImGuiIO& io = ImGui::GetIO();
        ImGui::Text("Application average %.3f ms/frame (%.1f FPS)", 1000.0f / io.Framerate, io.Framerate);

        ImGui::End();
    }

    // デバッグ関数の実行
    for (auto& f : m_debugfunction)
    {
        f();
    }

    // フレームのレンダリングを完了
    ImGui::Render();
    RenderAtGameResolution(ImGui::GetDrawData());
}
