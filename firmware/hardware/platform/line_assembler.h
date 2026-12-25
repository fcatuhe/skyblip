#ifndef SKYBLIP_HARDWARE_PLATFORM_LINE_ASSEMBLER_H
#define SKYBLIP_HARDWARE_PLATFORM_LINE_ASSEMBLER_H

#include <array>
#include <cstddef>
#include <cstring>

#include "core/util/result.h"

namespace skyblip::platform {

template <size_t kLineBytes>
class LineAssembler {
   public:
    Status feed(char letter) {
        if (letter != '\n') {
            if (bytes_ < kLineBytes)
                line_[bytes_++] = letter;
            else
                too_long_ = true;
            return Status::WouldBlock;
        }
        if (too_long_) {
            reset();
            return Status::Full;
        }
        if (bytes_ > 0 && line_[bytes_ - 1] == '\r') bytes_--;
        return bytes_ > 0 ? Status::Ok : Status::WouldBlock;
    }

    Status take(char* out, size_t capacity, size_t& out_bytes) {
        const bool fits = bytes_ <= capacity;
        if (fits) std::memcpy(out, line_.data(), bytes_);
        out_bytes = fits ? bytes_ : 0;
        reset();
        return fits ? Status::Ok : Status::Full;
    }

    void reset() {
        bytes_ = 0;
        too_long_ = false;
    }

   private:
    std::array<char, kLineBytes> line_{};
    size_t bytes_{0};
    bool too_long_{false};
};

}

#endif
