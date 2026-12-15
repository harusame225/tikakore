"""床マスクの実際の更新関数を、WindowsのWARP検証用ソースへ組み込む。"""
from pathlib import Path
import sys

root = Path(__file__).resolve().parent.parent
source = (root / "gameobject/field.cpp").read_text(encoding="utf-8-sig")
start = source.index("bool field::setSealedFloorMask(")
end = source.index("{", start) + 1
depth = 1
while depth:
    depth += (source[end] == "{") - (source[end] == "}")
    end += 1
method = source[start:end]

test = r'''
#include "system/renderer.h"
#include <algorithm>
#include <span>
#include <cstdio>
#include <stdexcept>
#include <utility>
#include <vector>

ComPtr<ID3D11Device> Renderer::m_Device;
ComPtr<ID3D11DeviceContext> Renderer::m_DeviceContext;
void require(bool value, const char* reason) {
    if (!value) throw std::runtime_error(reason);
}
void Renderer::Init() {
    require(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0,
        nullptr, 0, D3D11_SDK_VERSION, &m_Device, nullptr, &m_DeviceContext)), "WARP device");
}
// 描画メッシュは不要。製品の更新関数が使うメンバーだけを用意する。
struct field {
    ComPtr<ID3D11ShaderResourceView> m_sealedFloorMask;
    ComPtr<ID3D11Buffer> m_sealedFloorMaskConstants;
    int m_divx{100}, m_divz{100};
    bool setSealedFloorMask(std::span<const uint8_t>, uint32_t, uint32_t);
};
METHOD

std::vector<uint8_t> readPixels(field& floor) {
    ComPtr<ID3D11Resource> resource;
    floor.m_sealedFloorMask->GetResource(&resource);
    ComPtr<ID3D11Texture2D> texture;
    require(SUCCEEDED(resource.As(&texture)), "mask texture");
    D3D11_TEXTURE2D_DESC desc{};
    texture->GetDesc(&desc);
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> staging;
    require(SUCCEEDED(Renderer::GetDevice()->CreateTexture2D(&desc, nullptr, &staging)), "readback texture");
    auto* gpu = Renderer::GetDeviceContext();
    gpu->CopyResource(staging.Get(), texture.Get());
    D3D11_MAPPED_SUBRESOURCE mapped{};
    require(SUCCEEDED(gpu->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped)), "read mask");
    std::vector<uint8_t> result(desc.Width * desc.Height);
    for (UINT y = 0; y < desc.Height; ++y) {
        const auto* row = static_cast<const uint8_t*>(mapped.pData) + mapped.RowPitch * y;
        std::copy(row, row + desc.Width, result.begin() + y * desc.Width);
    }
    gpu->Unmap(staging.Get(), 0);
    return result;
}

int main() {
    try {
        Renderer::Init();
        field floor;
        std::vector<uint8_t> pixels(400 * 400, 255);
        require(floor.setSealedFloorMask(pixels, 400, 400), "initial mask");
        const auto view = floor.m_sealedFloorMask;
        const auto constants = floor.m_sealedFloorMaskConstants;
        for (int board = 0; board < 50; ++board) {
            pixels[board * 401] = 0;
            require(floor.setSealedFloorMask(pixels, 400, 400), "update mask");
            require(floor.m_sealedFloorMask.Get() == view.Get(), "bridge recreated mask texture/view");
            require(floor.m_sealedFloorMaskConstants.Get() == constants.Get(), "bridge recreated mask constants");
        }
        require(readPixels(floor) == pixels, "updated mask pixels differ");
        pixels.assign(16, 0);
        require(floor.setSealedFloorMask(pixels, 4, 4), "resized mask");
        require(floor.m_sealedFloorMask.Get() != view.Get(), "resize reused wrong texture dimensions");
        require(readPixels(floor) == pixels, "resized mask pixels differ");
        require(!floor.setSealedFloorMask(pixels, 3, 3), "invalid dimensions accepted");
        require(floor.setSealedFloorMask({}, 0, 0), "open floor mask");
        require(readPixels(floor) == std::vector<uint8_t>{0}, "open floor fallback differs");
        std::puts("Floor mask GPU reuse passed: 50 bridge updates, stable resources, pixels, resize and open floor.");
    } catch (const std::exception& error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
'''
Path(sys.argv[1]).write_text(test.replace("METHOD", method), encoding="utf-8-sig")
