// DDS pictures as the game stores them (Art/2DItems icons, UI pieces): the top level decoded to 8-bit RGBA.
// Uncompressed RGBA / BGRA (also with bit masks, older headers), BC1 to BC5 and BC7.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace dds {

struct Image {
    int w = 0, h = 0;
    std::vector<uint8_t> rgba;  // w * h * 4, top row first, not premultiplied
};

// false with the reason in err (not a DDS, a format not handled)
bool decode(const std::string& bytes, Image& out, std::string* err = nullptr);

}  // namespace dds
