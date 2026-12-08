// 画面やGPUを使わず、Direct3D 11で実際のシェーダーの組み合わせと洞窟のアトラスを確認する。
#include <d3d11.h>
#include <d3dcompiler.h>
#include "../system/ActorShadows.h"
#include "../scene/TitleShadows.h"
#include "../system/PlayerDepthShadow.h"
#include "../system/CShader.h"
#include "../system/HumanActor.h"
#include "../system/GrassBatch.h"
#include "../system/GroundAimGuide.h"
#include <wrl/client.h>
#include <array>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <stdexcept>

#define STBI_ONLY_PNG
#define STB_IMAGE_IMPLEMENTATION
#include "../system/stb_image.h"

using Microsoft::WRL::ComPtr;
using namespace DirectX;

ComPtr<ID3D11Device> Renderer::m_Device;
ComPtr<ID3D11DeviceContext> Renderer::m_DeviceContext;

void Renderer::Init() {
    const HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0,
        D3D11_SDK_VERSION, &m_Device, nullptr, &m_DeviceContext);
    if (FAILED(hr)) throw std::runtime_error("create WARP device");
}

// HumanActorは、頂点スロット0にエンジンの転置済みワールド変換行列を使用する。
void Renderer::SetWorldMatrix(Matrix4x4* world) {
    ComPtr<ID3D11Buffer> buffer;
    m_DeviceContext->VSGetConstantBuffers(0, 1, &buffer);
    const auto transposed = world->Transpose();
    m_DeviceContext->UpdateSubresource(buffer.Get(), 0, nullptr, &transposed, 0, 0);
}

// 提供された三角形のみの草OBJを読み込むテスト用処理。製品側ではAssimpを使う。
// そのDLLをリンクせず、同じ座標系とUVの変換を再現する。
void CStaticMesh::Load(std::string filename, std::string) {
    if (filename != "assets/model/grass_small_lite.obj") throw std::runtime_error("unexpected grass asset");
    std::ifstream file(filename);
    if (!file) throw std::runtime_error("grass OBJ missing");
    std::vector<Vector3> positions,normals;
    std::vector<Vector2> uvs;
    std::string line;
    while(std::getline(file,line)) {
        std::istringstream row(line); std::string kind; row>>kind;
        if(kind=="v" || kind=="vn") {
            Vector3 value; row>>value.x>>value.y>>value.z; value.z=-value.z;
            (kind=="v" ? positions:normals).push_back(value);
        } else if(kind=="vt") {
            Vector2 value; row>>value.x>>value.y; value.y=1-value.y; uvs.push_back(value);
        } else if(kind=="f") {
            VERTEX_3D face[3]{};
            for(auto& v:face) {
                unsigned p{},t{},n{}; char slash{}; row>>p>>slash>>t>>slash>>n;
                v.Position=positions.at(p-1); v.Normal=normals.at(n-1);
                v.TexCoord=uvs.at(t-1); v.Diffuse=Color(1,1,1,1);
            }
            for(unsigned i:{0u,2u,1u}) {
                m_indices.push_back(UINT(m_vertices.size())); m_vertices.push_back(face[i]);
            }
        }
    }
}

namespace {
constexpr UINT size = 64;
struct Vertex {
    XMFLOAT3 position, normal;
    XMFLOAT4 color;
    XMFLOAT2 uv;
};
struct Material {
    XMFLOAT4 ambient{}, diffuse{1, 1, 1, 1}, specular{}, emission{};
    float shininess{};
    UINT textured{1};
    float pad[2]{};
};
struct Light {
    UINT enabled{1}, pad[3]{};
    XMFLOAT4 direction{0, -1, 0, 0}, diffuse{}, ambient{};
};
struct Mask {
    float scale[2]{0.02f, 0.02f};
    UINT dimensions[2]{2, 2};
};
using Frame = std::array<std::array<unsigned char, 4>, size * size>;

void expect(bool value, const char* reason) {
    if (!value) throw std::runtime_error(reason);
}
void check(HRESULT hr, const char* reason) {
    if (FAILED(hr)) {
        std::fprintf(stderr, "%s: HRESULT %08lx\n", reason, static_cast<unsigned long>(hr));
        throw std::runtime_error(reason);
    }
}
XMFLOAT4X4 matrix(FXMMATRIX value) {
    XMFLOAT4X4 out;
    XMStoreFloat4x4(&out, XMMatrixTranspose(value));
    return out;
}
XMMATRIX overheadView() {
    return XMMatrixLookAtLH(XMVectorSet(0, 350, 0, 1), XMVectorSet(0, 0, 0, 1), XMVectorSet(0, 0, 1, 0));
}
ComPtr<ID3DBlob> compile(const wchar_t* file, const char* profile) {
    ComPtr<ID3DBlob> bytes, errors;
    const auto hr = D3DCompileFromFile(file, nullptr, D3D_COMPILE_STANDARD_FILE_INCLUDE, "main", profile,
        D3DCOMPILE_ENABLE_STRICTNESS, 0, &bytes, &errors);
    if (errors) std::fprintf(stderr, "%s\n", static_cast<const char*>(errors->GetBufferPointer()));
    check(hr, "compile game shader");
    return bytes;
}

struct Warp {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> gpu;
    ComPtr<ID3D11Texture2D> color, readback;
    ComPtr<ID3D11RenderTargetView> target;
    ComPtr<ID3D11ShaderResourceView> atlas, floorTexture, mask;
    ComPtr<ID3D11SamplerState> surfaceSampler;
    ComPtr<ID3D11RasterizerState> raster;
    ComPtr<ID3D11InputLayout> layout;
    ComPtr<ID3D11VertexShader> originalVS, litVS, propsVS, wallVS;
    ComPtr<ID3D11PixelShader> titlePS, floorPS, rockPS, propsPS;

    Warp() {
        Renderer::Init();
        device = Renderer::GetDevice();
        gpu = Renderer::GetDeviceContext();
        auto blob = compile(L"shader/vertexLightingVS.hlsl", "vs_5_0");
        check(device->CreateVertexShader(blob->GetBufferPointer(), blob->GetBufferSize(), nullptr, &originalVS), "original VS");
        const D3D11_INPUT_ELEMENT_DESC inputs[] = {
            {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
            {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
            {"COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0},
            {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 40, D3D11_INPUT_PER_VERTEX_DATA, 0}
        };
        check(device->CreateInputLayout(inputs, 4, blob->GetBufferPointer(), blob->GetBufferSize(), &layout), "vertex layout");
        gpu->IASetInputLayout(layout.Get());
        gpu->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        auto vertexShader = [&](const wchar_t* file, ComPtr<ID3D11VertexShader>& out) {
            auto b = compile(file, "vs_5_0");
            check(device->CreateVertexShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &out), "VS");
        };
        auto pixelShader = [&](const wchar_t* file, ComPtr<ID3D11PixelShader>& out) {
            auto b = compile(file, "ps_5_0");
            check(device->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &out), "PS");
        };
        vertexShader(L"shader/actorFloorVS.hlsl", litVS);
        vertexShader(L"shader/actorPropsVS.hlsl", propsVS);
        vertexShader(L"shader/domeFloorVS.hlsl", wallVS);
        pixelShader(L"shader/caveFloorPS.hlsl", titlePS);
        pixelShader(L"shader/actorFloorPS.hlsl", floorPS);
        pixelShader(L"shader/actorWallPS.hlsl", rockPS);
        pixelShader(L"shader/actorPropsPS.hlsl", propsPS);

        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = desc.Height = size;
        desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
        desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.BindFlags = D3D11_BIND_RENDER_TARGET;
        check(device->CreateTexture2D(&desc, nullptr, &color), "color texture");
        check(device->CreateRenderTargetView(color.Get(), nullptr, &target), "color view");
        desc.BindFlags = 0;
        desc.Usage = D3D11_USAGE_STAGING;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        check(device->CreateTexture2D(&desc, nullptr, &readback), "staging texture");
        D3D11_SAMPLER_DESC sampler{};
        sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
        sampler.MaxAnisotropy = 1;
        sampler.MaxLOD = D3D11_FLOAT32_MAX;
        sampler.ComparisonFunc = D3D11_COMPARISON_ALWAYS;
        check(device->CreateSamplerState(&sampler, &surfaceSampler), "surface sampler");
        gpu->PSSetSamplers(0, 1, surfaceSampler.GetAddressOf());
        D3D11_RASTERIZER_DESC rs{};
        rs.FillMode = D3D11_FILL_SOLID;
        rs.CullMode = D3D11_CULL_NONE;
        rs.DepthClipEnable = TRUE;
        check(device->CreateRasterizerState(&rs, &raster), "rasterizer");
        gpu->RSSetState(raster.Get());
        D3D11_VIEWPORT viewport{0, 0, static_cast<float>(size), static_cast<float>(size), 0, 1};
        gpu->RSSetViewports(1, &viewport);

        int w = 0, h = 0, n = 0;
        auto* image = stbi_load("assets/model/kenney-cave/Textures/colormap.png", &w, &h, &n, 4);
        expect(image != nullptr, "load game cave atlas");
        atlas = texture(w, h, DXGI_FORMAT_R8G8B8A8_UNORM, image, w * 4);
        stbi_image_free(image);
        image = stbi_load("assets/model/kenney-cave/Textures/floor-detail-a.png", &w, &h, &n, 4);
        expect(image != nullptr, "load supplied detailed floor texture");
        floorTexture = texture(w, h, DXGI_FORMAT_R8G8B8A8_UNORM, image, w * 4);
        stbi_image_free(image);
        const unsigned char cells[]{0, 255, 0, 255};
        mask = texture(2, 2, DXGI_FORMAT_R8_UNORM, cells, 2);
        gpu->PSSetShaderResources(0, 1, atlas.GetAddressOf());
        gpu->PSSetShaderResources(1, 1, mask.GetAddressOf());
        constants(0, matrix(XMMatrixIdentity()));
        constants(1, matrix(overheadView()));
        constants(2, matrix(XMMatrixOrthographicLH(360, 360, 1, 1000)));
        constants(3, Material{});
        constants(7, Mask{});
    }
    ComPtr<ID3D11ShaderResourceView> texture(UINT w, UINT h, DXGI_FORMAT format, const void* bytes, UINT pitch) {
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = w;
        desc.Height = h;
        desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
        desc.Format = format;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        desc.Usage = D3D11_USAGE_IMMUTABLE;
        D3D11_SUBRESOURCE_DATA init{bytes, pitch, 0};
        ComPtr<ID3D11Texture2D> t;
        ComPtr<ID3D11ShaderResourceView> view;
        check(device->CreateTexture2D(&desc, &init, &t), "sample texture");
        check(device->CreateShaderResourceView(t.Get(), nullptr, &view), "texture SRV");
        return view;
    }
    template<class T> void constants(UINT slot, const T& value) {
        static_assert(sizeof(T) % 16 == 0);
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = sizeof(T);
        desc.Usage = slot == 0 ? D3D11_USAGE_DEFAULT : D3D11_USAGE_IMMUTABLE;
        desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        D3D11_SUBRESOURCE_DATA init{&value, 0, 0};
        ComPtr<ID3D11Buffer> b;
        check(device->CreateBuffer(&desc, &init, &b), "constant buffer");
        gpu->VSSetConstantBuffers(slot, 1, b.GetAddressOf());
        gpu->PSSetConstantBuffers(slot, 1, b.GetAddressOf());
    }
    void quad(float left, float right, float bottom, float top, float height, bool rock = false) {
        auto vertex = [&](float x, float y) {
            const XMFLOAT2 uv = rock ? XMFLOAT2(0.46875f, 0.825f) : XMFLOAT2((x + 1) * 50.0f, (1 - y) * 50.0f);
            return Vertex{{500.0f * x, height, 500.0f * y}, {0, 1, 0}, {1, 1, 1, 1}, uv};
        };
        const Vertex data[] = {vertex(left, top), vertex(right, top), vertex(left, bottom),
                             vertex(left, bottom), vertex(right, top), vertex(right, bottom)};
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = sizeof(data);
        desc.Usage = D3D11_USAGE_IMMUTABLE;
        desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        D3D11_SUBRESOURCE_DATA init{data, 0, 0};
        ComPtr<ID3D11Buffer> b;
        check(device->CreateBuffer(&desc, &init, &b), "test mesh");
        const UINT stride = sizeof(Vertex), offset = 0;
        gpu->IASetVertexBuffers(0, 1, b.GetAddressOf(), &stride, &offset);
        gpu->Draw(6, 0);
    }
    Frame draw(ID3D11VertexShader* vs, ID3D11PixelShader* ps, bool rock = false) {
        const float clear[]{1, 0, 1, 1};
        gpu->OMSetRenderTargets(1, target.GetAddressOf(), nullptr);
        gpu->ClearRenderTargetView(target.Get(), clear);
        auto* texture = (ps == rockPS.Get() || ps == propsPS.Get()) ? atlas.Get() : floorTexture.Get();
        gpu->PSSetShaderResources(0, 1, &texture);
        gpu->VSSetShader(vs, nullptr, 0);
        gpu->PSSetShader(ps, nullptr, 0);
        quad(-1, 1, -1, 1, -0.2f, rock);
        return readFrame();
    }
    Frame readFrame() {
        gpu->OMSetRenderTargets(0, nullptr, nullptr);
        gpu->CopyResource(readback.Get(), color.Get());
        D3D11_MAPPED_SUBRESOURCE data{};
        check(gpu->Map(readback.Get(), 0, D3D11_MAP_READ, 0, &data), "read pixels");
        Frame frame{};
        for (UINT y = 0; y < size; ++y)
            std::memcpy(frame[y * size].data(), static_cast<const char*>(data.pData) + y * data.RowPitch, size * 4);
        gpu->Unmap(readback.Get(), 0);
        return frame;
    }
};

void testFollowerAnt(Warp& renderer) {
    // 同梱のOBJを、Assimpと同じ座標系とUVの変換で読み込む。
    std::ifstream file("assets/model/follower_ant.obj");
    expect(bool(file), "follower ant OBJ missing");
    std::vector<XMFLOAT3> positions, normals;
    std::vector<XMFLOAT2> uvs;
    std::vector<Vertex> vertices;
    std::string line;
    while (std::getline(file, line)) {
        std::istringstream row(line);
        std::string type;
        row >> type;
        if (type == "v" || type == "vn") {
            XMFLOAT3 value{};
            row >> value.x >> value.y >> value.z;
            value.z = -value.z;
            (type == "v" ? positions : normals).push_back(value);
        } else if (type == "vt") {
            XMFLOAT2 value{};
            row >> value.x >> value.y;
            value.y = 1 - value.y;
            uvs.push_back(value);
        } else if (type == "f") {
            Vertex face[3]{};
            for (auto& vertex : face) {
                unsigned p{}, t{}, n{};
                char slash{};
                row >> p >> slash >> t >> slash >> n;
                expect(bool(row), "invalid ant face");
                vertex = {positions.at(p-1), normals.at(n-1), {1,1,1,1}, uvs.at(t-1)};
            }
            for (unsigned i : {0u, 2u, 1u}) vertices.push_back(face[i]);
        }
    }
    expect(vertices.size() == 16620, "ant triangles were lost");
    D3D11_BUFFER_DESC buffer{};
    buffer.ByteWidth = UINT(vertices.size() * sizeof(Vertex));
    buffer.Usage = D3D11_USAGE_IMMUTABLE;
    buffer.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    D3D11_SUBRESOURCE_DATA data{vertices.data(), 0, 0};
    ComPtr<ID3D11Buffer> mesh;
    check(renderer.device->CreateBuffer(&buffer, &data, &mesh), "ant vertex buffer");
    auto drawMesh = [&] {
        renderer.constants(0, matrix(XMMatrixScaling(0.4f, 0.4f, 0.4f)));
        renderer.gpu->IASetInputLayout(renderer.layout.Get());
        renderer.gpu->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        const UINT stride = sizeof(Vertex), offset = 0;
        renderer.gpu->IASetVertexBuffers(0, 1, mesh.GetAddressOf(), &stride, &offset);
        renderer.gpu->Draw(UINT(vertices.size()), 0);
    };
    int width{}, height{}, channels{};
    auto* pixels = stbi_load("assets/model/follower_ant_atlas.png", &width, &height, &channels, 4);
    expect(pixels != nullptr, "ant atlas missing");
    auto atlas = renderer.texture(UINT(width), UINT(height), DXGI_FORMAT_R8G8B8A8_UNORM, pixels, UINT(width)*4);
    stbi_image_free(pixels);
    Light light;
    light.ambient = {1,1,1,1};
    renderer.constants(4, light);
    Material antMaterial;
    antMaterial.ambient = {1,1,1,1}; // 読み込んだAntAtlasの環境反射色と拡散反射色に合わせる。
    renderer.constants(3, antMaterial);
    renderer.constants(1, matrix(overheadView()));
    renderer.constants(2, matrix(XMMatrixOrthographicLH(14, 14, 1, 1000)));
    CShader actor, caster, floor;
    expect(actor.Create("shader/spotActorVS.hlsl", "shader/spotActorPS.hlsl"), "ant actor shader");
    expect(caster.Create("shader/playerDepthVS.hlsl", ""), "ant caster shader");
    expect(floor.Create("shader/domeFloorVS.hlsl", "shader/domeFloorPS.hlsl"), "ant floor shader");
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = desc.Height = size;
    desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
    desc.Format = DXGI_FORMAT_D32_FLOAT;
    desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    ComPtr<ID3D11Texture2D> depth;
    ComPtr<ID3D11DepthStencilView> depthView;
    check(renderer.device->CreateTexture2D(&desc, nullptr, &depth), "ant depth target");
    check(renderer.device->CreateDepthStencilView(depth.Get(), nullptr, &depthView), "ant depth view");
    const float clear[]{0,0,0,0};
    renderer.gpu->ClearRenderTargetView(renderer.target.Get(), clear);
    renderer.gpu->ClearDepthStencilView(depthView.Get(), D3D11_CLEAR_DEPTH, 1, 0);
    renderer.gpu->OMSetRenderTargets(1, renderer.target.GetAddressOf(), depthView.Get());
    renderer.gpu->OMSetDepthStencilState(nullptr, 0);
    renderer.gpu->PSSetShaderResources(0, 1, atlas.GetAddressOf());
    actor.SetGPU();
    drawMesh();
    const auto frame = renderer.readFrame();
    unsigned yellow = 0, eyes = 0, firstRow = size, lastRow = 0;
    for (unsigned i = 0; i < frame.size(); ++i) {
        const auto& p = frame[i];
        if (p[3]) { firstRow = (std::min)(firstRow, i / size); lastRow = (std::max)(lastRow, i / size); }
        if (p[0] > 100 && p[1] > 80 && p[2] < 35) ++yellow;
        if (p[0] > 10 && p[0] < 60 && p[1] < 50 && p[2] < 50) ++eyes;
    }
    std::printf("Ant: %u yellow pixels, %u eye pixels, rows %u..%u\n", yellow, eyes, firstRow, lastRow);
    expect(yellow > 50 && eyes > 1, "ant body or black eye texture did not render");
    expect(lastRow - firstRow >= 33 && lastRow - firstRow <= 39, "ant no longer matches the old 8-unit follower length");

    PlayerDepthShadow spot;
    expect(spot.create(1024), "ant spot shadow target");
    floor.SetGPU();
    ComPtr<ID3D11VertexShader> floorVS;
    ComPtr<ID3D11PixelShader> floorPS;
    renderer.gpu->VSGetShader(&floorVS, nullptr, nullptr);
    renderer.gpu->PSGetShader(&floorPS, nullptr, nullptr);
    auto shadowFrame = [&](bool cast) {
        expect(spot.renderSpot({0,0,0}, 55, 0.9f, [&] {
            if (cast) { caster.SetGPU(); drawMesh(); }
        }), "ant spotlight pass");
        renderer.constants(0, matrix(XMMatrixIdentity()));
        const auto result = renderer.draw(floorVS.Get(), floorPS.Get());
        PlayerDepthShadow::unbindSpot();
        return result;
    };
    // 蟻の遮光効果を測定できるよう、追加する光を飽和しない明るさに抑える。
    light.ambient = {0.1f,0.1f,0.1f,1};
    renderer.constants(4, light);
    const auto clean = shadowFrame(false), shaded = shadowFrame(true);
    unsigned shadows = 0;
    for (unsigned i = 0; i < clean.size(); ++i) if (shaded[i][0] + 10 < clean[i][0]) ++shadows;
    expect(shadows > 5, "ant mesh did not cast a spotlight shadow");
    expect(shadowFrame(false) == clean, "removed ant left its shadow");
    std::puts("Yellow follower ant pixels, car-length size and spotlight silhouette passed.");
}

void testGrassBatch(Warp& renderer) {
    GrassBatch grass;
    const std::vector<GrassPlacement::Instance> plants{
        {-8,0,0,9,1},{0,0,0.8f,8,1},{8,0,2.0f,10,1}};
    expect(grass.create(plants,[](float,float){return -0.18f;}),"grass batch creation");
    renderer.constants(1,matrix(XMMatrixLookAtLH(XMVectorSet(0,35,45,1),
        XMVectorSet(0,0,0,1),XMVectorSet(0,1,0,0))));
    renderer.constants(2,matrix(XMMatrixOrthographicLH(32,32,1,1000)));
    Light light; light.ambient={1,1,1,1}; renderer.constants(4,light);
    const float clear[4]{};
    renderer.gpu->OMSetRenderTargets(1,renderer.target.GetAddressOf(),nullptr);
    renderer.gpu->ClearRenderTargetView(renderer.target.Get(),clear);
    grass.draw();
    const auto frame=renderer.readFrame();
    unsigned green=0;
    for(const auto& p:frame) if(p[1]>p[0] && p[1]>p[2] && p[1]>20) ++green;
    std::printf("Grass batch has %u green pixels\n",green);
    expect(green>12,"batched grass texture/geometry did not render");
    for(int center:{16,32,48}) {
        unsigned visible=0;
        for(unsigned row=0;row<size;++row) for(int col=center-7;col<=center+7;++col)
            if(frame[row*size+col][1]>20) ++visible;
        std::printf("Grass cluster at column %d has %u visible pixels\n",center,visible);
        expect(visible>2,"a batched grass placement was lost");
    }

    // 実際の白い花のOBJとPNG、および全シーン共通の一括描画処理を使う。
    using Kind=GrassPlacement::Kind;
    GrassBatch mixed;
    renderer.constants(1,matrix(XMMatrixLookAtLH(XMVectorSet(0,35,45,1),
        XMVectorSet(0,8,0,1),XMVectorSet(0,1,0,0))));
    renderer.constants(2,matrix(XMMatrixOrthographicLH(48,40,1,1000)));
    auto render=[&](const std::vector<GrassPlacement::Instance>& instances) {
        expect(mixed.create(instances,[](float,float){return -0.18f;}),"mixed vegetation batch creation");
        renderer.gpu->ClearRenderTargetView(renderer.target.Get(),clear);
        mixed.draw();
        return renderer.readFrame();
    };
    const auto grassOnly=render({{0,0,0,20,1,Kind::Grass}});
    const auto whiteOnly=render({{0,0,0,20,1,Kind::WhiteFlower}});
    const auto both=render({{-10,0,0,20,1,Kind::Grass},{10,0,0,20,1,Kind::WhiteFlower}});
    const auto petals=[](const Frame& image) {
        unsigned count=0;
        for (const auto& p : image)
            if (p[0]>140 && p[1]>140 && p[2]>120 &&
                std::abs(int(p[0])-int(p[1]))<45 && std::abs(int(p[1])-int(p[2]))<45) ++count;
        return count;
    };
    std::printf("White flower pixels: grass=%u flower=%u mixed=%u\n",
        petals(grassOnly),petals(whiteOnly),petals(both));
    expect(petals(whiteOnly)>petals(grassOnly)+2,"white petals did not render with the white atlas");
    expect(petals(both)>2,"flower texture was lost in the mixed batch");
    // +Z側から見るとワールドのX方向が反転し、x=-10の草が右側に見える。
    unsigned greenGrassHalf=0;
    for (unsigned row=0;row<size;++row) for (unsigned col=size/2;col<size;++col) {
        const auto& p=both[row*size+col];
        if (p[1]>p[0] && p[1]>p[2] && p[1]>20) ++greenGrassHalf;
    }
    expect(greenGrassHalf>2,"grass was lost in the mixed batch");
    expect(!mixed.create({},[](float,float){return 0.0f;}),"empty batch should not be ready");
    renderer.gpu->ClearRenderTargetView(renderer.target.Get(),clear);
    mixed.draw();
    expect(renderer.readFrame()==Frame{},"cleared mixed batch still drew old plants");
}

void testStageOnePlayer(Warp& renderer) {
    PlayerDepthShadow map;
    expect(map.create(), "create player depth target");
    compile(L"shader/playerDepthVS.hlsl", "vs_5_0");
    CShader caster;
    expect(caster.Create("shader/playerDepthVS.hlsl", ""), "player depth-only shader");
    auto vs = compile(L"shader/domeFloorVS.hlsl", "vs_5_0");
    auto ps = compile(L"shader/domeFloorPS.hlsl", "ps_5_0");
    ComPtr<ID3D11VertexShader> floorVS;
    ComPtr<ID3D11PixelShader> floorPS;
    check(renderer.device->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, &floorVS), "dome VS");
    check(renderer.device->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, &floorPS), "dome PS");
    Light lighting;
    lighting.diffuse = {0.52f, 0.47f, 0.40f, 1};
    lighting.ambient = {0.24f, 0.25f, 0.27f, 1};
    renderer.constants(4, lighting);
    renderer.constants(2, matrix(XMMatrixOrthographicLH(110, 110, 1, 1000)));

    // ゲームで使うメッシュ、アニメーションクリップ、入力レイアウト、デバッグメニューの初期倍率を使う。
    HumanActor player;
    player.init();
    player.reset();
    SRT pose;
    const Vector3 light(-620, 900, -420);
    const float scale = HumanActor::DEFAULT_MODEL_SCALE;
    auto frame = [&](bool drawPlayer, bool drawOtherCasters = false) {
        renderer.gpu->OMSetRenderTargets(1, renderer.target.GetAddressOf(), nullptr);
        expect(map.render(light, Vector2(1000, 1000), [&] {
            if (drawPlayer) {
                caster.SetGPU();
                player.draw(pose, scale);
            }
            if (drawOtherCasters) {
                caster.SetGPU();
                renderer.gpu->IASetInputLayout(renderer.layout.Get());
                renderer.constants(0, matrix(XMMatrixIdentity()));
                for (float x : {-0.72f, -0.32f, 0.52f})
                    renderer.quad(x - 0.04f, x + 0.04f, -0.04f, 0.04f, 12.0f);
            }
        }), "render player depth");
        ComPtr<ID3D11RenderTargetView> target;
        renderer.gpu->OMGetRenderTargets(1, &target, nullptr);
        expect(target.Get() == renderer.target.Get(), "main color target was not restored");
        renderer.gpu->IASetInputLayout(renderer.layout.Get());
        renderer.constants(0, matrix(XMMatrixIdentity()));
        renderer.constants(3, Material{});
        auto pixels = renderer.draw(floorVS.Get(), floorPS.Get());
        PlayerDepthShadow::unbindFloor();
        return pixels;
    };
    const auto clean = frame(false);
    const auto idle = frame(true);
    size_t shaded = 0;
    for (size_t i = 0; i < clean.size(); ++i) {
        expect(clean[i][0] > 80 && idle[i][0] > 20, "dome fill missing or viewport leaked");
        if (idle[i][0] + 15 < clean[i][0]) ++shaded;
    }
    expect(shaded > 25 && shaded < clean.size() / 5, "missing or oversized player silhouette");
    expect(idle[0] == clean[0] && idle.back() == clean.back(), "shadow escaped its projection");

    player.beginThrow();
    for (int i = 0; i < 7; ++i) player.update(16667, 0, 0.7f);
    expect(frame(true) != idle, "right-hand throw did not change the shadow");
    pose.pos.x = -35;
    const auto moved = frame(true);
    expect(moved != idle && moved[32 * size + 33] == clean[32 * size + 33], "shadow did not follow the player");
    expect(frame(false) == clean, "old depth survived the next frame");
    renderer.constants(7, Mask{});
    expect(frame(true)[32 * size + 33] == std::array<unsigned char, 4>{0,0,0,255}, "sealed floor mask lost");
    Mask open;
    open.dimensions[0] = open.dimensions[1] = 1;
    renderer.constants(7, open);
    renderer.constants(2, matrix(XMMatrixOrthographicLH(1000, 1000, 1, 1000)));
    const auto playerOnly = frame(true);
    const auto all = frame(true, true);
    // 離れた3つのメッシュのワールド座標の中心を、同じドームライトから投影する。
    for (float x : {-360.0f, -160.0f, 260.0f}) {
        const float t = (light.y + 0.2f) / (light.y - 12.0f);
        const auto col = UINT((0.5f + (light.x + t * (x - light.x)) / 1000.0f) * size);
        const auto row = UINT((0.5f - (light.z - t * light.z) / 1000.0f) * size);
        expect(all[row * size + col][0] + 20 < playerOnly[row * size + col][0], "distant caster shadow missing");
    }
    expect(frame(true) == playerOnly, "removed actors left shadows on the floor");
}

void testSoftShadow(Warp& renderer) {
    PlayerDepthShadow map;
    expect(map.create(), "create soft shadow target");
    CShader caster, floor;
    expect(caster.Create("shader/playerDepthVS.hlsl", ""), "soft shadow caster");
    expect(floor.Create("shader/domeFloorVS.hlsl", "shader/domeFloorPS.hlsl"), "soft shadow receiver");
    floor.SetGPU();
    ComPtr<ID3D11VertexShader> floorVS;
    ComPtr<ID3D11PixelShader> floorPS;
    renderer.gpu->VSGetShader(&floorVS, nullptr, nullptr);
    renderer.gpu->PSGetShader(&floorPS, nullptr, nullptr);
    Light light;
    light.diffuse = {0.6f, 0.6f, 0.6f, 1};
    light.ambient = {0.2f, 0.2f, 0.2f, 1};
    renderer.constants(4, light);
    renderer.constants(2, matrix(XMMatrixOrthographicLH(64, 64, 1, 1000)));
    auto frame = [&](bool drawCaster, float offset) {
        renderer.gpu->OMSetRenderTargets(1, renderer.target.GetAddressOf(), nullptr);
        expect(map.render({0, 1600, 0}, {1000, 1000}, [&] {
            if (!drawCaster) return;
            caster.SetGPU();
            renderer.gpu->IASetInputLayout(renderer.layout.Get());
            renderer.constants(0, matrix(XMMatrixTranslation(offset, 0, 0)));
            renderer.quad(-0.04f, 0.04f, -0.04f, 0.04f, 15);
        }), "soft shadow render");
        renderer.constants(0, matrix(XMMatrixIdentity()));
        renderer.constants(3, Material{});
        renderer.gpu->IASetInputLayout(renderer.layout.Get());
        auto result = renderer.draw(floorVS.Get(), floorPS.Get());
        PlayerDepthShadow::unbindFloor();
        ComPtr<ID3D11SamplerState> sampler;
        renderer.gpu->PSGetSamplers(1, 1, &sampler);
        expect(sampler.Get() == nullptr, "comparison sampler leaked");
        return result;
    };
    const auto clean = frame(false, 0);
    const auto soft = frame(true, 0);
    unsigned transitionPixels = 0;
    for (UINT x = 0; x < size; ++x) {
        const auto i = size / 2 * size + x;
        const int darkening = int(clean[i][0]) - int(soft[i][0]);
        const float coverage = darkening / (clean[i][0] * 0.75f);
        if (coverage > 0.08f && coverage < 0.72f) ++transitionPixels;
    }
    std::printf("Soft shadow edge has %u intermediate pixels\n", transitionPixels);
    expect(transitionPixels >= 6, "shadow edge has no soft transition");
    expect(soft[size / 2 * size + size / 2][0] + 65 < clean[size / 2 * size + size / 2][0],
        "filter washed out the shadow center");
    expect(soft[0] == clean[0] && soft.back() == clean.back(), "softness spread over the entire floor");
    expect(frame(true, 0.25f) != soft, "subtexel movement did not update the soft edge");
    expect(frame(false, 0) == clean, "removed caster left a soft shadow");
}

void testPlayerSpot(Warp& renderer) {
    PlayerDepthShadow dome, spot;
    expect(dome.create() && spot.create(1024), "create independent dome and spot maps");
    CShader playerShader, caster, receiver;
    expect(playerShader.Create("shader/spotActorVS.hlsl", "shader/spotActorPS.hlsl"), "shadow-receiving player shader");
    expect(caster.Create("shader/playerDepthVS.hlsl", ""), "spot caster");
    expect(receiver.Create("shader/domeFloorVS.hlsl", "shader/domeFloorPS.hlsl"), "spot floor");
    receiver.SetGPU();
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps;
    renderer.gpu->VSGetShader(&vs, nullptr, nullptr);
    renderer.gpu->PSGetShader(&ps, nullptr, nullptr);
    Light light;
    light.ambient = {0.15f, 0.15f, 0.15f, 1};
    light.diffuse = {0.12f, 0.12f, 0.12f, 1};
    renderer.constants(4, light);
    renderer.constants(2, matrix(XMMatrixOrthographicLH(128, 128, 1, 1000)));
    HumanActor player;
    player.init();
    player.reset();
    auto frame = [&](float x, float radius, float intensity, bool cast, int actorCount = 0) {
        SRT pose;
        pose.pos.x = x;
        expect(dome.render({-620, 1600, -420}, {1000, 1000}, [] {}), "dome before spot");
        if (intensity > 0)
            expect(spot.renderSpot(pose.pos, radius, intensity, [&] {
                if (cast) {
                    caster.SetGPU();
                    player.draw(pose, HumanActor::DEFAULT_MODEL_SCALE);
                }
                caster.SetGPU();
                renderer.gpu->IASetInputLayout(renderer.layout.Get());
                renderer.constants(0, matrix(XMMatrixTranslation(x, 0, 0)));
                // モデルと同程度の大きさの輪郭を離して配置し、共通の静的キャラクター用深度描画を確認する。
                // モデル読み込みライブラリは使用しない。
                for (int i = 0; i < actorCount; ++i) {
                    const float centerX = -24.0f + 24.0f * i;
                    renderer.quad((centerX - 4) / 500, (centerX + 4) / 500,
                        -4.0f / 500, 4.0f / 500, 8);
                }
            }), "spot pass");
        renderer.constants(0, matrix(XMMatrixIdentity()));
        renderer.constants(3, Material{});
        renderer.gpu->IASetInputLayout(renderer.layout.Get());
        auto result = renderer.draw(vs.Get(), ps.Get());
        PlayerDepthShadow::unbindFloor();
        PlayerDepthShadow::unbindSpot();
        return result;
    };
    const auto off = frame(0, 40, 0, false);
    const auto lit = frame(0, 40, 0.9f, false);
    const auto dim = frame(0, 40, 0.25f, false);
    const auto narrowSpot = frame(0, 12, 0.9f, false);
    const auto moved = frame(44, 40, 0.9f, false);
    const auto shadow = frame(0, 40, 0.9f, true);
    constexpr UINT center = (size / 2) * size + size / 2;
    expect(lit[center][0] > dim[center][0] + 10 && dim[center][0] > off[center][0],
        "spot intensity did not change the center");
    expect(narrowSpot[center + 10] == off[center + 10] && lit[center + 10][0] > off[center + 10][0],
        "spot radius did not change the footprint");
    expect(moved[center] == off[center] && moved[center + 22][0] > off[center + 22][0],
        "spot did not follow its target");
    size_t shaded = 0;
    for (size_t i = 0; i < lit.size(); ++i)
        if (shadow[i][0] + 10 < lit[i][0]) ++shaded;
    expect(shaded > 0 && shadow[0] == off[0], "animated player did not occlude the local light");
    expect(frame(0, 40, 0, false) == off, "disabled spot left residual light");

    const auto empty = frame(0, 55, 0.9f, false);
    const auto threeActors = frame(0, 55, 0.9f, false, 3);
    const auto oneActor = frame(0, 55, 0.9f, false, 1);
    for (int i = 0; i < 3; ++i) {
        const float x = -24.0f + 24.0f * i;
        const float t = 100.2f / 92.0f;
        const UINT column = UINT((0.5f + (-36 + (x + 36) * t) / 128) * size);
        const UINT row = UINT((0.5f - (-30 + 30 * t) / 128) * size);
        const UINT pixel = row * size + column;
        expect(threeActors[pixel][0] + 10 < empty[pixel][0], "static actor missed the spotlight shadow");
        if (i > 0)
            expect(oneActor[pixel] == empty[pixel], "removed static actor left its shadow");
    }
    expect(frame(0, 55, 0.9f, false) == empty, "cleared static actors left shadows");
    expect(threeActors[0] == empty[0], "static shadow escaped the spotlight");

    // この面の4頂点がすべて光の範囲外にあっても、その中心は明るくなる必要がある。
    // キャラクター、仕掛け、壁の各マテリアルの描画で確認する。
    CShader actor;
    expect(actor.Create("shader/spotActorVS.hlsl", "shader/spotActorPS.hlsl"), "spotlit actor shaders");
    actor.SetGPU();
    ComPtr<ID3D11VertexShader> actorVS;
    ComPtr<ID3D11PixelShader> actorPS;
    renderer.gpu->VSGetShader(&actorVS, nullptr, nullptr);
    renderer.gpu->PSGetShader(&actorPS, nullptr, nullptr);
    Material neutral;
    neutral.diffuse = {0.4f, 0.4f, 0.4f, 0.8f};
    neutral.textured = 0;
    renderer.constants(3, neutral);
    auto checkReceiver = [&](ID3D11VertexShader* vertex, ID3D11PixelShader* pixel) {
        const auto original = renderer.draw(vertex, pixel);
        expect(spot.renderSpot({0, 0, 0}, 40, 0.9f, [] {}), "bind spot on receiver");
        const auto illuminated = renderer.draw(vertex, pixel);
        PlayerDepthShadow::unbindSpot();
        expect(illuminated[center][0] > original[center][0] + 15, "object did not receive spot");
        expect(illuminated[0] == original[0] && illuminated[center][3] == original[center][3],
            "spot altered distant geometry or alpha");
        expect(renderer.draw(vertex, pixel) == original, "object remained lit after disabling spot");
    };
    checkReceiver(actorVS.Get(), actorPS.Get());
    checkReceiver(renderer.propsVS.Get(), renderer.propsPS.Get());
    checkReceiver(renderer.wallVS.Get(), renderer.rockPS.Get());

    // プレイヤー以外の複数の独立したメッシュが、スポットライトを遮ることを確認する。
    // 床、ほかのキャラクター（プレイヤーを含む）、仕掛け、壁を受光面にする。
    // 形状を削除または移動した後、元の位置の影が消えることも確認する。
    auto checkCasters = [&](ID3D11VertexShader* vertex, ID3D11PixelShader* pixel) {
        const auto unlit = renderer.draw(vertex, pixel);
        auto meshFrame = [&](unsigned mask, float firstOffset = 0.0f) {
            expect(spot.renderSpot({0, 0, 0}, 55, 0.9f, [&] {
                caster.SetGPU();
                renderer.gpu->IASetInputLayout(renderer.layout.Get());
                renderer.constants(0, matrix(XMMatrixIdentity()));
                for (unsigned i = 0; i < 3; ++i) {
                    if (!(mask & (1u << i))) continue;
                    const float x = (float(i) - 1) * 22 + (i == 0 ? firstOffset : 0);
                    const float z = (float(i) - 1) * 10;
                    renderer.quad((x - 4) / 500, (x + 4) / 500,
                        (z - 4) / 500, (z + 4) / 500, 15);
                }
            }), "multiple spotlight casters");
            renderer.constants(0, matrix(XMMatrixIdentity()));
            renderer.gpu->IASetInputLayout(renderer.layout.Get());
            const auto result = renderer.draw(vertex, pixel);
            PlayerDepthShadow::unbindSpot();
            return result;
        };
        const auto clean = meshFrame(0), all = meshFrame(7), firstOnly = meshFrame(1);
        for (unsigned i = 0; i < 3; ++i) {
            // 各メッシュの中心を、実際のスポットライトからy=-0.2へ投影する。
            constexpr float t = 100.2f / 85.0f;
            const float x = -36 + ((float(i) - 1) * 22 + 36) * t;
            const float z = -30 + ((float(i) - 1) * 10 + 30) * t;
            const auto col = UINT((0.5f + x / 128) * size);
            const auto row = UINT((0.5f - z / 128) * size);
            const auto index = row * size + col;
            expect(all[index][0] + 4 < clean[index][0], "non-player spotlight shadow missing");
            if (i > 0) expect(firstOnly[index] == clean[index], "separated caster shadows overlap");
        }
        unsigned softPixels = 0;
        for (size_t i = 0; i < all.size(); ++i) {
            const int localLight = int(clean[i][0]) - int(unlit[i][0]);
            const int blocked = int(clean[i][0]) - int(all[i][0]);
            if (localLight > 20 && blocked > 2 && blocked < localLight - 3) ++softPixels;
        }
        expect(softPixels >= 3, "non-player shadows have no soft PCF edge");
        expect(all[0] == unlit[0], "caster changed a surface outside the spotlight");
        expect(meshFrame(7, 12) != all, "moving a non-player mesh did not move its shadow");
        expect(meshFrame(0) == clean, "removed mesh left a stale spotlight shadow");
        expect(renderer.draw(vertex, pixel) == unlit, "spot bindings leaked after caster removal");
    };
    checkCasters(vs.Get(), ps.Get());
    checkCasters(actorVS.Get(), actorPS.Get());
    checkCasters(renderer.propsVS.Get(), renderer.propsPS.Get());
    checkCasters(renderer.wallVS.Get(), renderer.rockPS.Get());
}

void testTitleGlyph(Warp& renderer) {
    // DirectWriteには、タイトル画面と同じスワップチェーンの設定と同梱フォントを使う。
    HWND window = CreateWindowExW(0, L"STATIC", L"", WS_POPUP, 0, 0, size, size,
        nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    expect(window != nullptr, "create hidden title window");
    ComPtr<IDXGIDevice> device;
    ComPtr<IDXGIAdapter> adapter;
    ComPtr<IDXGIFactory> factory;
    check(renderer.device.As(&device), "DXGI device");
    check(device->GetAdapter(&adapter), "DXGI adapter");
    check(adapter->GetParent(IID_PPV_ARGS(&factory)), "DXGI factory");
    DXGI_SWAP_CHAIN_DESC desc{};
    desc.BufferDesc.Width = desc.BufferDesc.Height = size;
    desc.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = desc.BufferCount = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.OutputWindow = window;
    desc.Windowed = TRUE;
    ComPtr<IDXGISwapChain> chain;
    check(factory->CreateSwapChain(renderer.device.Get(), &desc, &chain), "title swap chain");
    FontData font;
    font.font = FontList::FontName::CaramelHop;
    font.fontSize = 32;
    font.fontWeight = DWRITE_FONT_WEIGHT_BOLD;
    font.textAlignment = DWRITE_TEXT_ALIGNMENT_CENTER;
    font.paragraphAlignment = DWRITE_PARAGRAPH_ALIGNMENT_CENTER;
    DirectWrite writer(font);
    check(writer.Init(chain.Get()), "title font");

    check(writer.DrawString(reinterpret_cast<const char*>(u8"\u30c1\u30ab\u30b3\u30ec"),
        D2D1::RectF(0, 0, 64, 64), D2D1_DRAW_TEXT_OPTIONS_NONE, false, 17), "draw title bitmap font");
    TitleShadows shadows;
    expect(shadows.init(), "title shaders");
    TitleTextRuns runs{};
    Light light;
    light.diffuse = {0.22f, 0.22f, 0.22f, 1};
    light.ambient = {0.12f, 0.12f, 0.12f, 1};
    renderer.constants(4, light);
    renderer.constants(2, matrix(XMMatrixOrthographicLH(size, size, 1, 1000)));
    auto frame = [&] {
        shadows.prepareText(runs, 1);
        expect(shadows.render({1000, 1000}, [&] { shadows.drawText(runs, {32, 32}, 1); }), "title depth map");
        shadows.floorShader.SetGPU();
        ComPtr<ID3D11VertexShader> vs;
        ComPtr<ID3D11PixelShader> ps;
        renderer.gpu->VSGetShader(&vs, nullptr, nullptr);
        renderer.gpu->PSGetShader(&ps, nullptr, nullptr);
        renderer.gpu->IASetInputLayout(renderer.layout.Get());
        renderer.gpu->PSSetShaderResources(0, 1, renderer.atlas.GetAddressOf());
        renderer.constants(0, matrix(XMMatrixIdentity()));
        auto result = renderer.draw(vs.Get(), ps.Get());
        PlayerDepthShadow::unbindFloor();
        return result;
    };
    const auto floor = frame();
    runs[3] = {&writer, u8"\u30ec", {8, 6, 56, 58}, 0, 9};
    const auto mask = writer.CreateGlyphMask(renderer.device.Get(), reinterpret_cast<const char*>(runs[3].text), 48, 52);
    expect(mask.Get() != nullptr, "DirectWrite could not rasterize the title mask");
    ComPtr<ID3D11Resource> resource;
    mask->GetResource(&resource);
    ComPtr<ID3D11Texture2D> source;
    check(resource.As(&source), "glyph texture");
    D3D11_TEXTURE2D_DESC maskDesc{};
    source->GetDesc(&maskDesc);
    maskDesc.Usage = D3D11_USAGE_STAGING;
    maskDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    maskDesc.BindFlags = 0;
    ComPtr<ID3D11Texture2D> staging;
    check(renderer.device->CreateTexture2D(&maskDesc, nullptr, &staging), "glyph readback texture");
    renderer.gpu->CopyResource(staging.Get(), source.Get());
    D3D11_MAPPED_SUBRESOURCE pixels{};
    check(renderer.gpu->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &pixels), "glyph readback");
    unsigned opaque = 0;
    for (UINT y = 0; y < maskDesc.Height; ++y) {
        const auto row = static_cast<const unsigned char*>(pixels.pData) + y * pixels.RowPitch;
        for (UINT x = 0; x < maskDesc.Width; ++x) opaque += row[x * 4 + 3] >= 128;
    }
    renderer.gpu->Unmap(staging.Get(), 0);
    std::printf("Glyph mask has %u covered pixels\n", opaque);
    expect(opaque > 40 && opaque < 1100, "incorrect glyph mask alpha");
    const auto flat = frame();
    size_t ink = 0;
    for (size_t i = 0; i < floor.size(); ++i) {
        expect(floor[i][0] > 40 && floor[i][0] < 80 && floor[i][0] > floor[i][1], "title floor lost its brown tile");
        if (flat[i][0] + 12 < floor[i][0]) ++ink;
    }
    std::printf("Projected glyph has %zu shaded pixels\n", ink);
    expect(ink > 40 && ink < 1100, "missing glyph strokes or opaque text rectangle");
    runs[3].tilt = 17;
    expect(frame() != flat, "letter rotation did not rotate the shadow");
    runs[3].rect = {-110, 6, -62, 58};
    expect(frame() == floor, "shadow remained after the letter moved offscreen");
    writer.Shutdown();
    chain.Reset();
    DestroyWindow(window);
}

void testGroundAimGuide(Warp& renderer) {
    GroundAimGuide guide;
    guide.Init();
    renderer.constants(1, matrix(overheadView()));
    renderer.constants(2, matrix(XMMatrixOrthographicLH(64, 64, 1, 1000)));
    const Color yellow(1.0f, 0.9f, 0.35f, 0.9f);
    std::size_t heightQueries = 0;
    const auto flat = [&](const Vector3&) { ++heightQueries; return 0.0f; };
    const float black[]{0, 0, 0, 1};
    const auto begin = [&] {
        renderer.gpu->OMSetRenderTargets(1, renderer.target.GetAddressOf(), nullptr);
        renderer.gpu->ClearRenderTargetView(renderer.target.Get(), black);
    };
    const auto red = [](const Frame& frame, UINT x, UINT y) { return frame[y * size + x][0]; };
    begin();
    guide.DrawRing(Vector3(0, 0, 0), 10.0f, yellow, flat, 0.6f);
    expect(heightQueries <= 700, "ground aim repeated height queries for shared vertices");
    const auto ring = renderer.readFrame();
    expect(red(ring, 41, 32) > 70, "ground aim ring core missing");
    expect(red(ring, 44, 32) > 0 && red(ring, 44, 32) < red(ring, 41, 32), "ground aim bloom missing");
    expect(red(ring, 47, 32) == 0 && red(ring, 36, 32) == 0, "ground aim became a filled sphere or disc");
    expect(red(ring, 32, 32) > 30, "ground aim center light missing");
    begin();
    guide.DrawRing(Vector3(0, 0, 0), 20.0f, yellow, flat, 0.6f);
    const auto expanded = renderer.readFrame();
    expect(red(expanded, 51, 32) > 70 && red(expanded, 41, 32) == 0, "recall ring did not expand");
    expect(std::abs(int(red(expanded, 32, 32)) - int(red(ring, 32, 32))) <= 1, "center light grew with recall ring");
    begin();
    heightQueries = 0;
    guide.DrawLine(Vector3(-24, 0, 0), Vector3(-10, 0, 0), yellow, 1.0f, flat, 0.6f);
    expect(heightQueries <= 70, "ground aim line repeated height queries for shared vertices");
    const auto line = renderer.readFrame();
    expect(red(line, 16, 32) > 25, "thin aim line missing");
    expect(red(line, 16, 34) > 0 && red(line, 16, 34) < red(line, 16, 32), "thin line bloom missing");
    expect(red(line, 16, 38) == 0, "thin line bloom too wide");

    // 手前の遮蔽物の深度を通り抜けず、後続の透明描画用の設定を復元する。
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = desc.Height = size;
    desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
    desc.Format = DXGI_FORMAT_D32_FLOAT;
    desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    ComPtr<ID3D11Texture2D> depth;
    ComPtr<ID3D11DepthStencilView> depthView;
    check(renderer.device->CreateTexture2D(&desc, nullptr, &depth), "aim depth texture");
    check(renderer.device->CreateDepthStencilView(depth.Get(), nullptr, &depthView), "aim depth view");
    renderer.constants(10, XMFLOAT4(1, 2, 3, 4));
    ComPtr<ID3D11Buffer> oldParameters, newParameters;
    ComPtr<ID3D11RasterizerState> oldRaster, newRaster;
    ComPtr<ID3D11BlendState> oldBlend, newBlend;
    ComPtr<ID3D11DepthStencilState> oldDepth, newDepth;
    UINT oldStencil{}, newStencil{}, oldMask{}, newMask{};
    float oldFactor[4]{}, newFactor[4]{};
    renderer.gpu->PSGetConstantBuffers(10, 1, &oldParameters);
    renderer.gpu->RSGetState(&oldRaster);
    renderer.gpu->OMGetBlendState(&oldBlend, oldFactor, &oldMask);
    renderer.gpu->OMGetDepthStencilState(&oldDepth, &oldStencil);
    begin();
    renderer.gpu->OMSetRenderTargets(1, renderer.target.GetAddressOf(), depthView.Get());
    renderer.gpu->ClearDepthStencilView(depthView.Get(), D3D11_CLEAR_DEPTH, 0.0f, 0);
    guide.DrawRing(Vector3(0, 0, 0), 10.0f, yellow, flat, 0.6f);
    renderer.gpu->PSGetConstantBuffers(10, 1, &newParameters);
    renderer.gpu->RSGetState(&newRaster);
    renderer.gpu->OMGetBlendState(&newBlend, newFactor, &newMask);
    renderer.gpu->OMGetDepthStencilState(&newDepth, &newStencil);
    expect(oldParameters.Get() == newParameters.Get() && oldRaster.Get() == newRaster.Get() &&
        oldBlend.Get() == newBlend.Get() && oldDepth.Get() == newDepth.Get() &&
        oldStencil == newStencil && oldMask == newMask &&
        std::memcmp(oldFactor, newFactor, sizeof(oldFactor)) == 0, "ground aim leaked rendering state");
    const auto hidden = renderer.readFrame();
    expect(std::all_of(hidden.begin(), hidden.end(), [](const auto& pixel) { return pixel[0] == 0; }),
        "ground aim visible through foreground depth");
    begin();
    renderer.gpu->OMSetRenderTargets(1, renderer.target.GetAddressOf(), depthView.Get());
    renderer.gpu->ClearDepthStencilView(depthView.Get(), D3D11_CLEAR_DEPTH, 1.0f, 0);
    guide.DrawRing(Vector3(0, 0, 0), 10.0f, yellow, flat, 0.6f);
    const auto visible = renderer.readFrame();
    expect(red(visible, 41, 32) > 70, "ground aim hidden with open depth");
    std::puts("Ground aim pixels passed: ring, center light, local bloom, thin line, expansion, depth and state restoration.");
}

void testScenePixels() {
    Warp renderer;
    Light light;
    light.diffuse = {0.32f, 0.32f, 0.32f, 1};
    renderer.constants(4, light);
    Mask open;
    open.dimensions[0] = open.dimensions[1] = 1;
    renderer.constants(7, open);
    const auto title = renderer.draw(renderer.originalVS.Get(), renderer.titlePS.Get());
    for (auto pixel : title)
        expect(pixel[0] >= 40 && pixel[0] <= 75 && pixel[0] > pixel[1] && pixel[1] > pixel[2] && pixel[3] == 255,
            "title floor must use the brown detailed tile");

    ActorShadows shadows;
    std::vector<VERTEX_3D> vertices(2);
    vertices[0].Position = {-18, 0, -36};
    vertices[1].Position = {18, 9, 36};
    shadows.registerMesh("test-car", vertices);
    SRT pose;
    auto bindCar = [&] {
        shadows.beginFrame();
        shadows.addModel("test-car", pose);
        expect(shadows.bind(), "upload gameplay footprints");
    };
    bindCar();
    expect(renderer.draw(renderer.originalVS.Get(), renderer.titlePS.Get()) == title, "title sampled actor shadows");
    const auto floor = [&] { return renderer.draw(renderer.litVS.Get(), renderer.floorPS.Get()); };
    ActorShadows::unbind();
    const auto clean = floor();
    expect(clean == title, "unshadowed gameplay floor changed its base color");
    bindCar();
    const auto grounded = floor();
    constexpr int middle = 32 * size + 33;
    expect(grounded[middle][0] + 20 < clean[middle][0], "contact shadow missing at the feet");
    expect(grounded[0] == clean[0], "shadow escaped its footprint");
    expect(grounded[25 * size + 33][0] < clean[25 * size + 33][0] - 5, "long axis of car shadow missing");
    pose.rot.y = XM_PIDIV2;
    bindCar();
    expect(floor()[25 * size + 33] == clean[25 * size + 33], "car shadow did not rotate");

    pose.pos.y = 150;
    bindCar();
    const auto airborne = floor();
    expect(airborne[middle][0] > grounded[middle][0] && airborne[middle][0] < clean[middle][0],
        "airborne caster must have a lighter shadow");
    pose.pos.y = -20;
    bindCar();
    expect(floor() == clean, "caster projected upward through the floor");

    pose.pos.y = 0;
    bindCar();
    renderer.constants(7, Mask{});
    expect(floor()[middle] == std::array<unsigned char, 4>{0,0,0,255}, "restricted floor changed color");
    for (auto* shader : {renderer.rockPS.Get(), renderer.propsPS.Get()}) {
        ActorShadows::unbind();
        const auto before = renderer.draw(shader == renderer.rockPS.Get() ? renderer.wallVS.Get() : renderer.propsVS.Get(), shader, true);
        bindCar();
        const auto after = renderer.draw(shader == renderer.rockPS.Get() ? renderer.wallVS.Get() : renderer.propsVS.Get(), shader, true);
        expect(after[middle][0] < before[middle][0] && after[0] == before[0],
            "stage surface did not receive the local shadow");
    }
    shadows.beginFrame();
    expect(shadows.bind(), "empty shadow list");
    renderer.constants(7, open);
    expect(floor() == clean, "hidden caster left a shadow");
    ActorShadows::unbind();
    testStageOnePlayer(renderer);
    testTitleGlyph(renderer);
    testSoftShadow(renderer);
    testPlayerSpot(renderer);
    testFollowerAnt(renderer);
    testGrassBatch(renderer);
}
}
int main() {
    try {
        compile(L"shader/dustPS.hlsl", "ps_5_0");
        compile(L"shader/groundGuideVS.hlsl", "vs_5_0");
        compile(L"shader/groundGuidePS.hlsl", "ps_5_0");
        {
            Warp renderer;
            testGroundAimGuide(renderer);
        }
        testScenePixels();
        std::puts("Contact shadows and stage 1 animated player depth pixels passed.");
    } catch (const std::exception& e) {
        std::fprintf(stderr, "%s\n", e.what());
        return 1;
    }
}
