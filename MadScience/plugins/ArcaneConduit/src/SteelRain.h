#pragma once
#include <algorithm>
#include <cmath>

namespace ARC::SteelRain {
    // Level-one duration is (60 + 4) D2R frames. Quantize the number of
    // landings, retaining the exact edited duration across frame rates.
    struct Sequence {
        float duration{2.56f};
        float elapsed{};
        int landed{};
        int count{8};
        explicit Sequence(float scale = 1.f, bool hail = false) {
            // Hailstorm level one lasts (75 + 2) frames at 25 Hz.
            if (hail) duration = 77.f / 25.f;
            duration *= std::clamp(scale, .5f, 1.5f);
            count = static_cast<int>(std::round(duration / (hail ? .308f : .32f)));
        }
        float Progress() const {
            return std::clamp(elapsed * count / duration - landed, 0.f, 1.f);
        }
        template<class Impact>
        bool Advance(float seconds, Impact onHit) {
            if (seconds > 0 && std::isfinite(seconds))
                elapsed = std::min(duration, elapsed + seconds);
            while (landed < count && elapsed + .00001f >= duration * (landed+1) / count)
                onHit(++landed);
            return landed < count;
        }
    };
}
