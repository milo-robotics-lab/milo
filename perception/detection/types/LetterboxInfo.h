#pragma once

namespace milo {

struct LetterboxInfo {
    float scale_x = 1.0f;
    float scale_y = 1.0f;

    int pad_x = 0;
    int pad_y = 0;

    int original_width = 0;
    int original_height = 0;
};

} // namespace milo