#pragma once
// A look at a model (.dff) or a texture dictionary (.txd) before the game's RenderWare reader gets it (2.0.3). Skins
// come from other players: the reader trusts every count and size in the file, so a crafted one could make the game read
// or write past its buffers. This walks the file's chunks and checks each count against the bytes there are and each
// index against the count it points into; a file made by the usual tools (ZModeler, Blender's DragonFF, Magic.TXD) passes.
// Empty: nothing wrong found. Otherwise a short reason in English, for the log.
#include <cstddef>
#include <cstdint>
#include <string>

namespace coop::rwcheck {

std::string WhatIsWrongDff(const uint8_t* data, size_t size);
std::string WhatIsWrongTxd(const uint8_t* data, size_t size);

}  // namespace coop::rwcheck
