#include "../src/DeliveryReferences.h"
#include "../src/PortalDelivery.h"
#include <cassert>
#include <vector>

int main()
{
	using namespace ARC::Portal::Delivery;
	struct Case { std::string_view key; Flavor flavor; float duration; };
	const Case cases[]{
		{"ChaoticRift", Flavor::kRift, 20},
		{"VoidMaw", Flavor::kVoid, 13},
		{"TemporalFracture", Flavor::kTemporal, 27},
		{"PlasmaBreach", Flavor::kPlasma, 20},
		{"NaniteGate", Flavor::kNanite, 25}
	};
	for (const auto& c : cases) {
		assert(Resolve(c.key, "VoidTemporalPlasmaNanite") == c.flavor);
		assert(Resolve("", std::string("Arc_Spell_") + std::string(c.key)) == c.flavor);
		assert(Lifetime(c.flavor, 10, 2) == c.duration);
	}
	assert(!Resolve("UnknownVoidMaw", "VoidMaw"));
	assert(!Resolve("voidmaw", "VoidMaw"));
	assert(Resolve("", "Mod_TeMpOrAl_Rift") == Flavor::kTemporal);
	assert(Resolve("", "") == Flavor::kRift);

	using ARC::DeliveryReferences::UsesSpell;
	struct Record { std::uint32_t spell; std::vector<std::uint32_t> payloads; };
	std::vector<Record> live{{1, {2,3}}, {4, {3,5}}};
	assert(UsesSpell(live, 1) && UsesSpell(live, 2) && UsesSpell(live, 3));
	assert(!UsesSpell(live, 0) && !UsesSpell(live, 6));
	live.erase(live.begin());
	assert(!UsesSpell(live, 1) && !UsesSpell(live, 2) && UsesSpell(live, 3));
	live.clear();
	assert(!UsesSpell(live, 3) && !UsesSpell(live, 4));
}
