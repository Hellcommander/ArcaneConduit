#pragma once
#include <algorithm>
namespace ARC::Arc7 {
    struct Key { float ms, back, lift, pitch, cant, pull, spread, ram, visible, feed; };
    inline constexpr Key fireKeys[] = {
        {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 16.0f, 0.0f, 0.0f, 1.0f, 0.0f},
        {12.0f, 0.6f, -0.7f, -0.45f, 0.1f, 12.0f, 1.0f, -1.0f, 1.0f, 0.0f},
        {24.0f, 3.0f, -1.0f, -0.3f, 0.3f, 3.0f, 3.0f, -4.0f, 0.85f, 0.0f},
        {36.0f, 14.0f, 0.0f, 1.7f, 0.9f, -7.0f, 5.0f, -9.0f, 0.2f, 0.0f},
        {44.0f, 23.0f, 2.0f, 3.1f, 1.4f, -9.0f, 6.0f, -12.0f, 0.0f, 0.0f},
        {62.0f, 29.0f, 5.0f, 4.3f, 2.2f, -4.0f, 3.0f, -8.0f, 0.0f, 1.0f},
        {84.0f, 24.0f, 4.0f, 3.6f, 3.0f, 1.0f, -1.0f, -2.0f, 0.0f, 6.0f},
        {105.0f, 13.0f, 1.0f, 1.3f, 3.6f, 3.0f, -2.0f, 4.0f, 0.04f, 17.0f},
        {128.0f, 4.0f, -1.0f, -0.6f, 3.0f, 0.0f, -0.6f, 2.0f, 0.28f, 32.0f},
        {156.0f, -1.0f, -2.0f, -1.2f, 1.8f, 0.0f, 0.0f, 0.0f, 0.7f, 43.0f},
        {180.0f, 0.0f, -1.0f, -0.7f, 0.8f, 1.0f, 0.0f, 0.0f, 0.95f, 45.0f},
        {210.0f, 2.0f, 0.0f, 0.2f, 0.2f, 6.0f, 0.0f, 0.0f, 1.0f, 45.0f},
        {246.0f, 1.0f, 0.0f, 0.12f, 0.0f, 14.0f, 0.0f, 0.0f, 1.0f, 45.0f},
        {275.0f, 0.0f, 0.0f, 0.0f, 0.0f, 16.0f, 0.0f, 0.0f, 1.0f, 45.0f},
    };
    inline Key FireAt(float age) {
        const float ms=age*1000.f;
        auto a=fireKeys[0];
        for (auto b:fireKeys) {
            if (ms<=a.ms) return a;
            if (ms<b.ms) {
                const float t=(ms-a.ms)/(b.ms-a.ms);
                return {ms,
                    a.back+(b.back-a.back)*t,
                    a.lift+(b.lift-a.lift)*t,
                    a.pitch+(b.pitch-a.pitch)*t,
                    a.cant+(b.cant-a.cant)*t,
                    a.pull+(b.pull-a.pull)*t,
                    a.spread+(b.spread-a.spread)*t,
                    a.ram+(b.ram-a.ram)*t,
                    a.visible+(b.visible-a.visible)*t,
                    a.feed+(b.feed-a.feed)*t,
                };
            }
            a=b;
        }
        return a;
    }
}
