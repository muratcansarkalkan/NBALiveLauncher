#pragma once

#include <d3d9.h>

namespace sportsticker {
// Called on the existing Present thread, after BeginScene. The module owns
// its input state and feed; it does not install any hooks or start a thread.
void Render(IDirect3DDevice9* device, const char* themeName,
    float renderTargetScale, bool inGame);
}
