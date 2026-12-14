// Citron Spoofer: the "citron" wordmark texture (pre-rasterized from the Citron logo,
// embedded as RGBA in logo_data.h, uploaded to a D3D11 texture here).
#pragma once
#include "imgui.h"
struct ID3D11Device;
struct ID3D11DeviceContext;

namespace citron {
bool        LoadLogo(ID3D11Device* dev, ID3D11DeviceContext* ctx);
bool        LogoReady();
ImTextureID LogoTex();
float       LogoAspect();   // width / height
} // namespace citron
