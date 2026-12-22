#include "Shadowphase.h"
#include "ModifierImpact.h"
#include "ProjectileModifiers.h"

#include "Audio.h"
#include "Config.h"
#include "Construct.h"
#include "DimRift.h"
#include "Essence.h"
#include "Havok.h"
#include "HostOfChains.h"
#include "Motion.h"
#include "Overheat.h"
#include "Piercing.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VisualFx.h"
#include "Wildmagic.h"

#include "RE/A/Actor.h"
#include "RE/B/BSPointerHandle.h"
#include "RE/F/FormTypes.h"
#include "RE/I/ImpactResults.h"
#include "RE/M/MissileProjectile.h"
#include "RE/N/NiPoint.h"
#include "RE/P/Projectile.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <string>
#include <unordered_map>
#include <vector>

namespace ARC::Shadowphase
{
	namespace
	{

		int           g_depth{ 0 };
		int           g_tagDepth{ 0 };
		bool          g_inited{ false };
		bool          g_armed{ false };
		RE::TESFormID g_nextSynthetic{ 0xC5000001 };

		struct Cool
		{
			float remaining{ 0.0f };
		};

		struct Rider
		{
			bool record{};
			std::uint32_t owner{}, material{};
			float Span() const {
				return record ? ProjectileModifiers::PhaseSpan(period, duty, in) : period;
			}
			float         timer{ 0.0f };
			float         period{ 0.18f };
			float         duty{ 0.35f };
			bool          in{ true };
			bool          everIn{ false };
			bool          expired{ false };
			std::uint32_t swaps{ 0 };
			float         outTravel{ 0.0f };
			float         instAcc{ 0.0f };
			std::unordered_map<RE::TESFormID, Cool> cool;
		};

		std::unordered_map<RE::TESFormID, Rider> g_live;
		std::mt19937                             g_rng{ std::random_device{}() };

		[[nodiscard]] bool Enabled()
		{
			return Config::Get().ShadowphaseEnabled();
		}

		[[nodiscard]] std::string Lower(std::string_view a_raw)
		{
			std::string s;
			s.reserve(a_raw.size());
			for (const char c : a_raw) {
				s.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
			}
			return s;
		}

		[[nodiscard]] Wall ParseWall(std::string_view a_raw)
		{
			const auto s = Lower(a_raw);
			if (s == "ricochet" || s == "bounce") {
				return Wall::Ricochet;
			}
			if (s == "embed" || s == "stick") {
				return Wall::Embed;
			}
			return Wall::Detonate;
		}

		[[nodiscard]] float Rand01()
		{
			std::uniform_real_distribution<float> dist(0.0f, 1.0f);
			return dist(g_rng);
		}

		[[nodiscard]] float SignedNoise()
		{
			return (Rand01() * 2.0f) - 1.0f;
		}

		[[nodiscard]] Rider MakeRider()
		{
			const auto& cfg = Config::Get();
			Rider       r;
			r.period = std::clamp(cfg.ShadowphasePeriod(), 0.08f, 0.60f);
			const float jitter = std::clamp(cfg.ShadowphaseJitter(), 0.0f, 0.30f);
			if (jitter > 0.0f) {
				r.period *= 1.0f + SignedNoise() * jitter;
				r.period = std::clamp(r.period, 0.08f, 0.60f);
			}
			r.duty = std::clamp(cfg.ShadowphaseDuty(), 0.25f, 0.75f);
			r.timer = Rand01() * r.period;
			r.in = r.timer < (r.period * r.duty);
			r.everIn = r.in;
			return r;
		}

		[[nodiscard]] Rider* Find(RE::TESFormID a_id)
		{
			if (!a_id) {
				return nullptr;
			}
			const auto it = g_live.find(a_id);
			return it == g_live.end() ? nullptr : &it->second;
		}

		void EvictOldest()
		{
			const auto cap = std::max<std::size_t>(1, Config::Get().ShadowphaseMaxLive());
			while (g_live.size() >= cap) {
				auto oldest = g_live.begin();
				g_live.erase(oldest);
			}
		}

		void PulseIn(const RE::NiPoint3& a_pos, std::uint32_t material)
		{
			if (!Config::Get().ShadowphasePhaseInPulse()) {
				return;
			}
			VisualFx::OverlayBurst(a_pos, material, 0.28f);
		}

		void TetherIn(RE::Actor* a_caster, const RE::NiPoint3& a_pos)
		{
			if (HostOfChains::Count() == 0 || !a_caster) {
				return;
			}
			const auto nearby = Targeting::ActorsNearPoint(a_caster, a_pos, 4.0f, a_caster);
			for (auto* victim : nearby) {
				if (!victim || victim->IsDead()) {
					continue;
				}
				auto pull = a_pos - victim->GetPosition();
				if (pull.Unitize() > 0.0f) {
					(void)Motion::Push(victim, pull * (12.0f * 0.016f));
				}
			}
		}

		void Toggle(Rider& a_r, const RE::NiPoint3& a_pos, RE::Actor* a_caster)
		{
			a_r.in = !a_r.in;
			++a_r.swaps;
			if (a_r.in) {
				a_r.everIn = true;
				PulseIn(a_pos, a_r.record ? a_r.material : Construct::LastMaterial());
				TetherIn(a_caster, a_pos);
			}
			const float per = Config::Get().ShadowphaseInstabilityPerSecond();
			if (per > 0.0f) {
				(void)Overheat::Add(per * a_r.period * 0.35f, 1.0f, false);
			}
		}

		[[nodiscard]] RE::TESObjectREFR* ResolveRefrHandle(std::uint32_t a_raw)
		{
			if (a_raw == 0) {
				return nullptr;
			}
			RE::BSPointerHandle<RE::TESObjectREFR> handle{};
			static_assert(sizeof(handle) == sizeof(RE::BSUntypedPointerHandle<>));
			reinterpret_cast<RE::BSUntypedPointerHandle<>&>(handle) =
				RE::BSUntypedPointerHandle<>{ a_raw };
			return RE::BSPointerHandleManagerInterface<RE::TESObjectREFR>::GetSmartPointer(handle).get();
		}

		[[nodiscard]] RE::Actor* ImpactActor(RE::Projectile* a_proj, const RE::Projectile::ImpactData& a_impact)
		{
			if (!a_proj || a_impact.collidee == 0 || a_impact.collidee == a_proj->shooterHandle) {
				return nullptr;
			}
			auto* hit = ResolveRefrHandle(a_impact.collidee);
			auto* victim = hit ? hit->As<RE::Actor>() : nullptr;
			if (!victim || victim->IsDead()) {
				return nullptr;
			}
			return victim;
		}

		[[nodiscard]] bool HasActorImpact(RE::Projectile* a_proj)
		{
			if (!a_proj) {
				return false;
			}
			for (auto& impact : a_proj->impacts) {
				if (ImpactActor(a_proj, impact)) {
					return true;
				}
			}
			return false;
		}

		void PunchThrough(RE::Projectile* a_proj)
		{
			if (!a_proj) {
				return;
			}
			auto  dir = a_proj->velocity;
			float speed = dir.Unitize();
			if (speed <= 0.0f) {
				dir = a_proj->movementDirection;
				speed = dir.Unitize();
			}
			if (speed <= 0.0f) {
				dir = { 0.0f, 1.0f, 0.0f };
				speed = 11.0f;  // m/s
			}
			const auto pos = a_proj->GetPosition() + (dir * 0.69f);  // metres
			a_proj->data.location = pos;
			a_proj->velocity = dir * speed;
			a_proj->movementDirection = dir;
			(void)Havok::Drive(a_proj, dir * speed);
			for (auto& impact : a_proj->impacts) {
				impact.processed = true;
			}
		}

		void StickInPlace(RE::Projectile* a_proj)
		{
			if (!a_proj) {
				return;
			}
			a_proj->velocity = {};
			(void)Havok::Drive(a_proj, {});
			for (auto& impact : a_proj->impacts) {
				impact.processed = true;
			}
		}

		[[nodiscard]] RE::Actor* ShooterOf(RE::Projectile* a_proj)
		{
			if (!a_proj) {
				return nullptr;
			}
			auto* refr = ResolveRefrHandle(a_proj->shooterHandle);
			return refr ? refr->As<RE::Actor>() : nullptr;
		}
	}

	void Init()
	{
		g_inited = true;
		(void)g_inited;
	}

	void Update(float a_seconds)
	{
		if (a_seconds <= 0.0f || g_live.empty()) {
			return;
		}
		std::vector<RE::TESFormID> done;
		done.reserve(g_live.size());
		for (auto it = g_live.begin(); it != g_live.end();) {
			auto& [id, rider] = *it++;
			if (id >= 0xC5000001 && id <= 0xC5FFFFFF) {
				for (auto& [victim, cool] : rider.cool) {
					cool.remaining -= a_seconds;
				}
				continue;
			}
			auto* proj = RE::TESForm::LookupByID<RE::Projectile>(id);
			if (!proj) {
				done.push_back(id);
				continue;
			}
			auto pos = proj->GetPosition();
			auto dir = proj->velocity;
			float speed = dir.Unitize();
			if (speed <= 0.0f) {
				dir = proj->movementDirection;
				speed = dir.Unitize();
				if (speed <= 0.0f) {
					dir = { 0.0f, 1.0f, 0.0f };
				}
			}
			const float stepped = speed * a_seconds;
			if (!Tick(id, a_seconds, pos, dir, stepped)) {
				auto* caster = ShooterOf(proj);
				// OnExpire removes the rider. Advance the iterator before erasing it.
				if (rider.record) done.push_back(id);
				else OnExpire(id, caster, pos);
				(void)proj->TurnOff(caster, true);
				continue;
			}
			if (!rider.record && Wildmagic::Active() && !rider.in) {
				proj->data.location = pos;
			}
			proj->velocity = dir * std::max(speed, 0.015f);
			proj->movementDirection = dir;
			if (rider.record) continue; // Tick already advanced the contact cooldown.
			for (auto& [victim, cool] : rider.cool) {
				cool.remaining -= a_seconds;
			}
		}
		for (const auto id : done) {
			g_live.erase(id);
		}
	}

	bool SpellHasShadowphase(RE::SpellItem* a_spell)
	{
		return a_spell && a_spell->HasKeywordString(Targeting::kShadowphaseKeyword);
	}

	CastScope::CastScope(const std::vector<RE::SpellItem*>& a_spells)
	{
		if (Enabled()) {
			for (auto* spell : a_spells) {
				if (SpellHasShadowphase(spell)) {
					_tag = true;
					break;
				}
			}
		}
		++g_depth;
		if (_tag) {
			++g_tagDepth;
			g_armed = true;
		} else if (g_tagDepth == 0) {
			g_armed = false;
		}
	}

	CastScope::~CastScope()
	{
		if (_tag && g_tagDepth > 0) {
			--g_tagDepth;
		}
		if (g_depth > 0) {
			--g_depth;
		}
	}

	bool Active()
	{
		return Enabled() && g_tagDepth > 0;
	}

	bool Armed()
	{
		return Enabled() && g_armed;
	}

	bool Live()
	{
		return Active() || Armed() || !g_live.empty();
	}

	bool RiskMode()
	{
		return Config::Get().ShadowphaseRiskMode();
	}

	float ExtraInstability()
	{
		if (!Live()) {
			return 0.0f;
		}
		const float gain = std::max(0.0f, Config::Get().ShadowphaseInstabilityGain());
		const float per = std::max(0.0f, Config::Get().ShadowphaseInstabilityPerSecond());
		return gain + (per * 0.04f * static_cast<float>(std::max<std::size_t>(1, g_live.size())));
	}

	float ExtraInstabilityFor(const std::vector<RE::SpellItem*>& a_spells)
	{
		if (!Enabled()) {
			return 0.0f;
		}
		for (auto* spell : a_spells) {
			if (SpellHasShadowphase(spell)) {
				return std::max(0.0f, Config::Get().ShadowphaseInstabilityGain()) +
					(std::max(0.0f, Config::Get().ShadowphaseInstabilityPerSecond()) * 0.04f);
			}
		}
		return 0.0f;
	}

	bool AnyOut()
	{
		for (const auto& [id, rider] : g_live) {
			if (!rider.in) {
				return true;
			}
		}
		return false;
	}

	bool AnyIn()
	{
		for (const auto& [id, rider] : g_live) {
			if (rider.in) {
				return true;
			}
		}
		return false;
	}

	std::size_t Count()
	{
		return g_live.size();
	}

	RE::TESFormID AllocId()
	{
		const auto id = g_nextSynthetic++;
		if (g_nextSynthetic < 0xC5000001 || g_nextSynthetic > 0xC5FFFFFF) {
			g_nextSynthetic = 0xC5000001;
		}
		return id;
	}

	void Attach(RE::TESFormID a_id)
	{
		if (!a_id || !Enabled()) {
			return;
		}
		if (g_live.contains(a_id)) {
			return;
		}
		EvictOldest();
		g_live[a_id] = MakeRider();
	}

	void AttachRecord(std::uint32_t id, std::uint32_t owner, const FieldDelivery::Impact& launch)
	{
		Attach(id);
		if (auto* rider = Find(id)) {
			rider->record = true;
			rider->material = launch.material;
			rider->owner = owner;
			const auto& tune = launch.traits.tuning;
			rider->period = std::clamp(rider->period / tune.extent, .08f, .60f);
			rider->duty = std::clamp(rider->duty * tune.secondary, .25f, .75f);
			rider->everIn = rider->in = Rand01() < rider->duty;
			rider->timer = Rand01() * rider->Span();
		}
	}

	void ForgetRecord(std::uint32_t id)
	{
		if (const auto* rider = Find(id); rider && rider->record) g_live.erase(id);
	}

	bool Has(RE::TESFormID a_id)
	{
		return Find(a_id) != nullptr;
	}

	bool AllowsHit(RE::TESFormID a_id)
	{
		auto* rider = Find(a_id);
		if (!rider) {
			return true;
		}
		return rider->in && !rider->expired;
	}

	bool AllowsHit(RE::TESFormID a_id, RE::Actor* a_victim)
	{
		auto* rider = Find(a_id);
		if (!rider) {
			return true;
		}
		if (!rider->in || rider->expired) {
			return false;
		}
		if (!a_victim) {
			return true;
		}
		const auto it = rider->cool.find(a_victim->GetFormID());
		if (it != rider->cool.end() && it->second.remaining > 0.0f) {
			return false;
		}
		return true;
	}

	bool MayHitAlly(RE::Actor* a_caster, RE::Actor* a_victim)
	{
		if (!a_caster || !a_victim || a_victim->IsHostileToActor(a_caster)) {
			return true;
		}
		if (a_victim == a_caster) {
			return Config::Get().ShadowphaseHurtsCaster();
		}
		return RiskMode();
	}

	float ScaleDamage(RE::Actor* a_caster, RE::Actor* a_victim, float a_damage)
	{
		float damage = a_damage;
		if (!MayHitAlly(a_caster, a_victim)) {
			return 0.0f;
		}
		if (Piercing::Live()) {
			damage = Piercing::ScaleDamage(a_caster, a_victim, damage);
		}
		const float ignore = std::clamp(Config::Get().ShadowphaseArmorIgnore(), 0.0f, 0.50f);
		if (ignore > 0.0f) {
			damage *= 1.0f + ignore * 0.35f;
		}
		return damage;
	}

	bool Tick(
		RE::TESFormID a_id,
		float         a_dt,
		RE::NiPoint3& a_pos,
		RE::NiPoint3& a_dir,
		float         a_stepped)
	{
		auto* rider = Find(a_id);
		if (!rider) {
			return true;
		}
		if (a_dt <= 0.0f) {
			return !rider->expired;
		}
		if (!rider->in) {
			rider->outTravel += std::max(0.0f, a_stepped);
			const float cap = std::clamp(Config::Get().ShadowphaseMaxOutDistance(), 2.0f, 40.0f);
			if (rider->outTravel >= cap) {
				rider->expired = true;
				return false;
			}
		}
		rider->timer += a_dt;
		while (rider->timer >= rider->Span()) {
			rider->timer -= rider->Span();
			auto* owner = rider->owner ? RE::TESForm::LookupByID<RE::Actor>(rider->owner) : Essence::PlayerActor();
			Toggle(*rider, a_pos, owner);
			const auto maxSwaps = std::clamp(Config::Get().ShadowphaseMaxCount(), 4u, 20u);
			if (rider->swaps >= maxSwaps) {
				rider->expired = true;
				return false;
			}
		}
		if (!rider->record && Wildmagic::Active()) {
			const float mag = (rider->in ? 8.0f : 22.0f) * a_dt;
			a_pos.x += SignedNoise() * mag;
			a_pos.y += SignedNoise() * mag;
			a_pos.z += SignedNoise() * mag * 0.35f;
			if (a_dir.Unitize() > 0.0f) {
				a_dir.x += SignedNoise() * 0.08f;
				a_dir.y += SignedNoise() * 0.08f;
				(void)a_dir.Unitize();
			}
		}
		rider->instAcc += a_dt;
		if (rider->instAcc >= 0.20f) {
			rider->instAcc = 0.0f;
			const float per = Config::Get().ShadowphaseInstabilityPerSecond();
			if (per > 0.0f) {
				(void)Overheat::Add(per * 0.20f, 1.0f, false);
			}
		}
		for (auto& [id, cool] : rider->cool) {
			cool.remaining -= a_dt;
		}
		if (rider->in) {
			VisualFx::OverlayBurst(a_pos, rider->record ? rider->material : Construct::LastMaterial(), 0.06f);
		}
		return !rider->expired;
	}

	bool PassImpact(RE::Projectile* a_proj)
	{
		if (!a_proj) {
			return false;
		}
		const auto id = a_proj->GetFormID();
		auto*      rider = Find(id);
		if (!rider || rider->expired) {
			return false;
		}

		const bool actor = HasActorImpact(a_proj);
		if (!rider->in) {
			PunchThrough(a_proj);
			return true;
		}
		if (actor) {
			RE::Actor* victim = nullptr;
			for (auto& impact : a_proj->impacts) {
				victim = ImpactActor(a_proj, impact);
				if (victim) {
					break;
				}
			}
			if (victim && !AllowsHit(id, victim)) {
				PunchThrough(a_proj);
				return true;
			}
			if (victim) {
				Cool cool;
				cool.remaining = std::clamp(Config::Get().ShadowphaseHitCooldown(), 0.10f, 1.50f);
				rider->cool[victim->GetFormID()] = cool;
			}
			return false;
		}

		const auto wall = ParseWall(Config::Get().ShadowphaseWall());
		if (!rider->record && wall == Wall::Embed) {
			StickInPlace(a_proj);
			return true;
		}
		if (wall == Wall::Ricochet) {
			return false;
		}
		return false;
	}

	bool PrepareWall(RE::Projectile* a_proj)
	{
		if (!a_proj || a_proj->GetFormType() != RE::FormType::kPMIS) {
			return false;
		}
		auto* rider = Find(a_proj->GetFormID());
		if (!rider || !rider->in || rider->expired) {
			return false;
		}
		if (HasActorImpact(a_proj)) {
			return false;
		}
		if (ParseWall(Config::Get().ShadowphaseWall()) != Wall::Ricochet) {
			return false;
		}
		bool any = false;
		for (auto& impact : a_proj->impacts) {
			if (impact.processed) {
				continue;
			}
			if (impact.collidee != 0 && impact.collidee == a_proj->shooterHandle) {
				continue;
			}
			impact.resultOverride = RE::ImpactResult::kBounce;
			any = true;
		}
		if (any) {
			if (auto* missile = a_proj->As<RE::MissileProjectile>()) {
				missile->impactResult = RE::ImpactResult::kBounce;
			}
		}
		return any;
	}

	bool SuppressTriggers(RE::Projectile* a_proj)
	{
		if (!a_proj) {
			return false;
		}
		auto* rider = Find(a_proj->GetFormID());
		return rider && !rider->in;
	}

	void OnExpire(RE::TESFormID a_id, RE::Actor* a_caster, const RE::NiPoint3& a_pos)
	{
		auto* rider = Find(a_id);
		if (!rider) {
			return;
		}
		if (rider->in || rider->everIn) {
			Triggers::RememberHit(a_pos);
			Triggers::ReportImpact();
			if (DimRift::Count() > 0 &&
			    Rand01() < std::clamp(Config::Get().ShadowphaseRiftSeed(), 0.0f, 1.0f)) {
				VisualFx::OverlayBurst(a_pos, Construct::LastMaterial(), 0.55f);
				Audio::Play("rift_collapse", a_pos, false);
			}
		} else {
			const float refund = std::clamp(Config::Get().ShadowphaseRefund(), 0.0f, 0.40f);
			if (refund > 0.0f) {
				Construct::StoreEnergy(Construct::LastCost() * refund);
			}
		}
		(void)a_caster;
		g_live.erase(a_id);
	}

	void Clear()
	{
		g_depth = 0;
		g_tagDepth = 0;
		g_armed = false;
		g_live.clear();
	}
}
