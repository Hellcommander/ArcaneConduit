#pragma once
#include "FieldImpact.h"
namespace RE { class Actor; }

namespace ARC {
    namespace GravityMatrix { void ImpactAt(RE::Actor*, const FieldDelivery::Impact&); }
    namespace DevouringChaos { void ImpactAt(RE::Actor*, const FieldDelivery::Impact&); }
    namespace EnergyLeach { void ImpactAt(RE::Actor*, RE::Actor*, float, const FieldDelivery::Impact&); }
    namespace Wildmagic { void ImpactAt(RE::Actor*, const FieldDelivery::Impact&); }
    namespace ChargedRunes { void AttachRecord(std::uint32_t, std::uint32_t, const FieldDelivery::Impact&); }
    namespace Shadowphase {
        void AttachRecord(std::uint32_t, std::uint32_t, const FieldDelivery::Impact&);
        void ForgetRecord(std::uint32_t);
    }
}
