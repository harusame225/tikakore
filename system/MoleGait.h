#pragma once
#include "renderer.h"

// All visual passes share b10. Zero strength leaves every other model unchanged.
inline void setMoleGait(float phase, float strength)
{
    static ComPtr<ID3D11Buffer> buffer;
    auto* context = Renderer::GetDeviceContext();
    if (strength <= 0)
    {
        ID3D11Buffer* empty = nullptr;
        context->VSSetConstantBuffers(10, 1, &empty);
        return;
    }
    if (!buffer)
    {
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = 16;
        desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        if (FAILED(Renderer::GetDevice()->CreateBuffer(&desc, nullptr, &buffer))) return;
    }
    const float data[4]{phase, strength, 0, 0};
    context->UpdateSubresource(buffer.Get(), 0, nullptr, data, 0, 0);
    context->VSSetConstantBuffers(10, 1, buffer.GetAddressOf());
}
