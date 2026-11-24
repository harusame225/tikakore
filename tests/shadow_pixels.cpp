// Exercise the game's shader pairs and cave atlas on Direct3D 11 without a display or GPU.
#include <d3d11.h>
#include <d3dcompiler.h>
#include <DirectXMath.h>
#include <wrl/client.h>
#include <array>
#include <cstdio>
#include <cstring>
#include <stdexcept>

#define STBI_ONLY_PNG
#define STB_IMAGE_IMPLEMENTATION
#include "../system/stb_image.h"

using Microsoft::WRL::ComPtr;
using namespace DirectX;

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
struct Shadow {
    XMFLOAT4X4 lightVP;
    XMFLOAT4 parameters{1.0f / size, 1.5f, 0.00008f, 0.7f}, options{1, 1, 0, 0};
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
XMMATRIX overheadView(float pixelOffset = 0.0f) {
    const float x = -1000.0f * pixelOffset / size;
    return XMMatrixLookAtLH(XMVectorSet(x, 350, 0, 1), XMVectorSet(x, 0, 0, 1), XMVectorSet(0, 0, 1, 0));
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
    ComPtr<ID3D11Texture2D> color, readback, shadow;
    ComPtr<ID3D11RenderTargetView> target;
    ComPtr<ID3D11DepthStencilView> dsv;
    ComPtr<ID3D11ShaderResourceView> depths, atlas, mask;
    ComPtr<ID3D11SamplerState> surfaceSampler, shadowSampler;
    ComPtr<ID3D11RasterizerState> raster;
    ComPtr<ID3D11InputLayout> layout;
    ComPtr<ID3D11VertexShader> originalVS, litVS, rockVS, depthVS;
    ComPtr<ID3D11PixelShader> titlePS, floorPS, rockPS, depthPS;

    Warp() {
        check(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION,
            &device, nullptr, &gpu), "create WARP device");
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
        vertexShader(L"shader/shadowLitVS.hlsl", litVS);
        vertexShader(L"shader/shadowUnlitVS.hlsl", rockVS);
        vertexShader(L"shader/shadowDepthVS.hlsl", depthVS);
        pixelShader(L"shader/caveFloorPS.hlsl", titlePS);
        pixelShader(L"shader/shadowCaveFloorPS.hlsl", floorPS);
        pixelShader(L"shader/stageWallPS.hlsl", rockPS);
        pixelShader(L"shader/shadowDepthPS.hlsl", depthPS);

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
        desc.Format = DXGI_FORMAT_R32_TYPELESS;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.CPUAccessFlags = 0;
        desc.BindFlags = D3D11_BIND_DEPTH_STENCIL|D3D11_BIND_SHADER_RESOURCE;
        check(device->CreateTexture2D(&desc, nullptr, &shadow), "shadow map");
        D3D11_DEPTH_STENCIL_VIEW_DESC d{};
        d.Format = DXGI_FORMAT_D32_FLOAT;
        d.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
        check(device->CreateDepthStencilView(shadow.Get(), &d, &dsv), "shadow DSV");
        D3D11_SHADER_RESOURCE_VIEW_DESC s{};
        s.Format = DXGI_FORMAT_R32_FLOAT;
        s.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        s.Texture2D.MipLevels = 1;
        check(device->CreateShaderResourceView(shadow.Get(), &s, &depths), "shadow SRV");

        D3D11_SAMPLER_DESC sampler{};
        sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
        sampler.MaxAnisotropy = 1;
        sampler.MaxLOD = D3D11_FLOAT32_MAX;
        sampler.ComparisonFunc = D3D11_COMPARISON_ALWAYS;
        check(device->CreateSamplerState(&sampler, &surfaceSampler), "surface sampler");
        sampler.Filter = D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
        sampler.ComparisonFunc = D3D11_COMPARISON_LESS_EQUAL;
        sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_BORDER;
        for (float& c : sampler.BorderColor) c = 1;
        check(device->CreateSamplerState(&sampler, &shadowSampler), "comparison sampler");
        gpu->PSSetSamplers(0, 1, surfaceSampler.GetAddressOf());
        gpu->PSSetSamplers(1, 1, shadowSampler.GetAddressOf());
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
        desc.Usage = D3D11_USAGE_IMMUTABLE;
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
            const float slope = rock ? 8.0f * x + 5.0f * y : 0.0f;
            return Vertex{{500.0f * x, height - slope, 500.0f * y}, {0, 1, 0}, {1, 1, 1, 1}, uv};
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
    void shadowPass(bool rock) {
        ID3D11ShaderResourceView* none = nullptr;
        gpu->PSSetShaderResources(2, 1, &none);
        gpu->OMSetRenderTargets(0, nullptr, dsv.Get());
        gpu->ClearDepthStencilView(dsv.Get(), D3D11_CLEAR_DEPTH, 1, 0);
        gpu->VSSetShader(depthVS.Get(), nullptr, 0);
        gpu->PSSetShader(depthPS.Get(), nullptr, 0);
        if (rock) quad(-1, 1, -1, 1, -0.2f, true);
        Material opaque;
        opaque.textured = 0;
        constants(3, opaque);
        quad(-0.8f, -0.35f, -0.65f, 0.65f, 69.8f);
        gpu->OMSetRenderTargets(1, target.GetAddressOf(), nullptr);
        gpu->PSSetShaderResources(2, 1, depths.GetAddressOf());
    }
    Frame draw(ID3D11VertexShader* vs, ID3D11PixelShader* ps, bool rock = false) {
        const float clear[]{1, 0, 1, 1};
        gpu->OMSetRenderTargets(1, target.GetAddressOf(), nullptr);
        gpu->ClearRenderTargetView(target.Get(), clear);
        gpu->VSSetShader(vs, nullptr, 0);
        gpu->PSSetShader(ps, nullptr, 0);
        quad(-1, 1, -1, 1, -0.2f, rock);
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
        expect(pixel[0] >= 56 && pixel[0] <= 69 && pixel[0] == pixel[1] && pixel[1] == pixel[2] && pixel[3] == 255,
            "title floor must be dark gray");

    Shadow settings;
    settings.lightVP = matrix(overheadView() * XMMatrixOrthographicLH(1000, 1000, 230, 430));
    renderer.constants(8, settings);
    renderer.shadowPass(false);
    renderer.constants(3, Material{});
    expect(renderer.draw(renderer.originalVS.Get(), renderer.titlePS.Get()) == title, "shadow state changed title on reentry");
    renderer.constants(2, matrix(XMMatrixOrthographicLH(1000, 1000, 1, 1000)));
    light.diffuse = {0.60f, 0.52f, 0.38f, 1};
    light.ambient = {0.10f, 0.11f, 0.14f, 1};
    const auto dir = XMVector3Normalize(XMVectorSet(0.35f, -1, 0.25f, 0));
    XMStoreFloat4(&light.direction, dir);
    renderer.constants(4, light);
    renderer.constants(7, Mask{});
    const auto unshadowed = renderer.draw(renderer.originalVS.Get(), renderer.titlePS.Get());
    settings.options.y = 0;
    renderer.constants(8, settings);
    const auto hard = renderer.draw(renderer.litVS.Get(), renderer.floorPS.Get());
    settings.options.y = 1;
    renderer.constants(8, settings);
    const auto soft = renderer.draw(renderer.litVS.Get(), renderer.floorPS.Get());
    const UINT row = 32 * size;
    for (const Frame* frame : {&hard, &soft}) {
        expect((*frame)[row + 28] == unshadowed[row + 28] && (*frame)[row + 28][0] > 95, "lit stage floor lost its gray material");
        expect((*frame)[row + 13][0] > 25 && (*frame)[row + 13][0] < (*frame)[row + 28][0] - 25, "occluder must cast a visible, nonblack shadow");
        expect((*frame)[row + 48] == std::array<unsigned char, 4>{0, 0, 0, 255}, "sealed floor must stay black");
    }
    expect(soft[row + 21][0] < hard[row + 21][0] - 5 && soft[row + 21][0] > soft[row + 13][0] + 5,
        "soft shadow must interpolate across the hard edge");

    Material rock;
    rock.diffuse = {0.55f, 0.55f, 0.55f, 1};
    renderer.constants(3, rock);
    renderer.shadowPass(true);
    renderer.constants(3, rock);
    for (float offset : {0.0f, 0.27f, 0.63f, -0.38f}) {
        renderer.constants(1, matrix(overheadView(offset)));
        settings.options.x = 0;
        renderer.constants(8, settings);
        auto reference = renderer.draw(renderer.rockVS.Get(), renderer.rockPS.Get(), true);
        expect(reference[row + 38][0] > 40, "rock material did not render");
        for (float softMode : {0.0f, 1.0f}) {
            settings.options = {1, softMode, 0, 0};
            renderer.constants(8, settings);
            auto actual = renderer.draw(renderer.rockVS.Get(), renderer.rockPS.Get(), true);
            for (UINT y = 6; y < 58; ++y) {
                for (UINT x = 28; x < 58; ++x)
                    expect(actual[y * size + x] == reference[y * size + x],
                        "sloped wall flickered or shadowed itself during camera motion");
            }
            expect(actual[row + 13][0] < reference[row + 13][0] - 15, "wall must still receive the blocker's shadow");
        }
    }
}
}
int main() {
    try {
        testScenePixels();
        std::puts("WARP pixel readback passed for the title, open and sealed floors, shadow edges and moving-camera rock faces.");
    } catch (const std::exception& e) {
        std::fprintf(stderr, "%s\n", e.what());
        return 1;
    }
}
