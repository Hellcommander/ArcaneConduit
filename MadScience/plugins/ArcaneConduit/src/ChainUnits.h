#pragma once
namespace ARC::ChainUnits {
    // The legacy Flail section uses centimetres throughout. A short length
    // selects already-metric presets, including their speeds and acceleration.
    constexpr float metres(float value, float configuredLength) {
        return configuredLength > 50.f ? value * .01f : value;
    }
    // Chain energy coefficients were tuned against speeds in cm/s.
    constexpr float impactEnergy(float mass, float metresPerSecond) {
        const float speed = metresPerSecond * 100.f;
        return .5f * mass * speed * speed;
    }
}
