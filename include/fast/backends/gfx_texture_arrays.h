#pragma once

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <vector>

namespace Fast {

struct TextureArrayKind {
    uint32_t width, height, levels;
    bool linear_filter;
    uint32_t cms, cmt;

    bool operator==(const TextureArrayKind&) const = default;
};

struct TextureLayer {
    int32_t array = -1; // until the texture is uploaded
    uint32_t layer = 0;

    bool SharesArray(const TextureLayer& other) const {
        return array >= 0 && array == other.array;
    }
};

// Array is the backend's texture object.
template <typename Array> class TextureArrays {
  public:
    // Call this before each upload. make(kind, layers) makes an array when none of this kind has a free layer.
    template <typename Make> Array& Place(TextureLayer& place, const TextureArrayKind& kind, Make&& make) {
        if (place.array >= 0) {
            if (mArrays[place.array].kind == kind) {
                return mArrays[place.array].array;
            }
            mArrays[place.array].freeLayers.push_back(place.layer);
        }
        auto it = std::find_if(mArrays.begin(), mArrays.end(),
                               [&kind](const Entry& entry) { return !entry.freeLayers.empty() && entry.kind == kind; });
        if (it == mArrays.end()) {
            constexpr uint32_t kMaxBytes = 2 * 1024 * 1024;
            constexpr uint32_t kMaxLayers = 256; // what every driver with arrays allows
            const uint32_t layers = std::clamp(kMaxBytes / (kind.width * kind.height * 4), 1u, kMaxLayers);
            it = mArrays.insert(mArrays.end(), Entry{ kind, make(kind, layers), {} });
            for (uint32_t layer = layers; layer-- > 0;) {
                it->freeLayers.push_back(layer);
            }
        }
        place.array = (int32_t)std::distance(mArrays.begin(), it);
        place.layer = it->freeLayers.back();
        it->freeLayers.pop_back();
        return it->array;
    }

    // Every TextureLayer handed out has to be reset too.
    template <typename Free> void Clear(Free&& free) {
        for (Entry& entry : mArrays) {
            free(entry.array);
        }
        mArrays.clear();
    }

  private:
    struct Entry {
        TextureArrayKind kind;
        Array array;
        std::vector<uint32_t> freeLayers;
    };
    std::vector<Entry> mArrays;
};

} // namespace Fast
