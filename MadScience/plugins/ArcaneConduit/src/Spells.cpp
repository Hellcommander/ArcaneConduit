#include "Possess.h"
#include "PassiveStats.h"
#include "Spells.h"
#include "ArendethImpact.h"
#include "RiftDetonation.h"
#include "Audio.h"
#include "WeaponRunes.h"
#include "Arc7Shots.h"
#include "ConduitClone.h"
#include "Muzzle.h"
#include "MouthInput.h"
#include "WorldRay.h"
#include "VisualFx.h"
#include "../../CreatureMount/src/LivingHull.h"
#include "DynamicAV.h"
#include "../../ShipWeaponPowers/src/LivingVitals.h"
#include "RE/T/TESForm.h"
#include "SpellForms.h"
#include "SpellCraft.h"
#include "VoidMagic.h"
#include "Brewing.h"
#include "CraftPayload.h"
#include "FusionLook.h"
#include "TriggerPower.h"
#include "VolatileCorpse.h"
#include "AnchorSwing.h"
#include "SurfaceRide.h"
#include "PrimingResidue.h"
#include <ctime>
#include "RoboKitten.h"

#include "ChargeMode.h"
#include "Behaviour.h"

#include "Util/Ini.h"

#include "Air.h"
#include "Angel.h"
#include "Bloom.h"
#include "Boost.h"
#include "Casters.h"
#include "ChainTether.h"
#include "Cloak.h"
#include "Conduit.h"
#include "ConduitVisuals.h"
#include "Config.h"
#include "ChaosBalls.h"
#include "ConductorStream.h"
#include "FlameLance.h"
#include "ImportedSpellRuntime.h"
#include "MagiTechRuntime.h"
#include "Frostwall.h"
#include "LightningOrb.h"
#include "Voltspike.h"
#include "ArcingBolt.h"
#include "ElectricOrb.h"
#include "MiniTwister.h"
#include "CatchProjectile.h"
#include "ReflectEnergy.h"
#include "BurgeoningGrowth.h"
#include "HostOfChains.h"
#include "ShadowVortex.h"
#include "ElectricCharge.h"
#include "NeedleShower.h"
#include "MagneticTwister.h"
#include "Shrinkwarp.h"
#include "DimRift.h"
#include "Meteorite.h"
#include "MagmaOrb.h"
#include "Nova.h"
#include "VineOrb.h"
#include "DragonBreath.h"
#include "ChargedRunes.h"
#include "Wildmagic.h"
#include "MagiTechRuntime.h"
#include "Hydra.h"
#include "ClusterBomb.h"
#include "Piercing.h"
#include "Forking.h"
#include "Splitter.h"
#include "DevouringChaos.h"
#include "GravityMatrix.h"
#include "EnergyLeach.h"
#include "Storm.h"
#include "Groundburst.h"
#include "Shadowphase.h"
#include "Seeking.h"
#include "LobbingGrenade.h"
#include "Spirally.h"
#include "Twining.h"
#include "NonLethal.h"
#include "Rad.h"
#include "Orbit.h"
#include "Parts.h"
#include "SpiralCold.h"
#include "Construct.h"
#include "SwapPreview.h"
#include "Device.h"
#include "RatSwarm.h"
#include "Discovery.h"
#include "DualCast.h"
#include "Essence.h"
#include "PendingEssence.h"
#include "SpellPages.h"
#include "Field.h"
#include "Flail.h"
#include "Flight.h"
#include "AstralRuntime.h"
#include <functional>
#include "Flora.h"
#include "Gravity.h"
#include "Horror.h"
#include "Host.h"
#include "Amalgam.h"
#include "Imbue.h"
#include "Liquid.h"
#include "Hydro.h"
#include "Mortar.h"
#include "Saw.h"
#include "Horology.h"
#include "SteamCone.h"
#include "Ratchet.h"
#include "Cograil.h"
#include "Glyph.h"
#include "WatchRune.h"
#include "Lane.h"
#include "StarSpike.h"
#include "Umbra.h"
#include "Stake.h"
#include "Prism.h"
#include "CryoCrust.h"
#include "TacticsDash.h"
#include "BreachMark.h"
#include "TracerNet.h"
#include "PilotSeal.h"
#include "GravTether.h"
#include "Lattice.h"
#include "SlowTime.h"
#include "Sway.h"
#include "Telekinesis.h"
#include "LiveProjectile.h"
#include "Overheat.h"
#include "PlaceAim.h"
#include "EmitQueue.h"
#include "Portal.h"
#include "Repair.h"
#include "SpellGrid.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VmBridge.h"
#include "FrameBudget.h"
#include "Util/EditorIDIndex.h"
#include "Util/FormLookup.h"
#include "Ward.h"
#include "Wave.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"

#include "REX/LOG.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <random>
#include <string>
#include <string_view>
#include <vector>

namespace
{
	thread_local std::size_t g_spellFireBranch{ 0 };
	thread_local std::mt19937 g_shotRng{ std::random_device{}() };
}

namespace ARC::Mouth
{
    static Pull pull;
    static Grid::CompiledSpell snapshot;
    static Behaviour::Resolved rule;
    static float markerDelay{};
    static thread_local float power=1.f;
    float Power(){return power;}
    bool Ship(RE::Actor* actor){
        return actor && !actor->IsPlayerRef() && CMT::Living::VesselFor(actor->GetFormID())!=0;
    }
    void Refund(RE::Actor* actor,float amount){
        namespace dav=SFCF::DynamicAV;
        const auto id=CMT::Living::VesselFor(actor->GetFormID());
        if(auto* ship=RE::TESForm::LookupByID<RE::TESObjectREFR>(id))
            dav::Restore(ship,dav::Find(SWP::Animal::essenceName),amount);
    }
    bool Held(std::uint32_t actor,bool ordinary){
        if(!actor || actor==0x14) return ordinary;
        const auto vessel=CMT::Living::VesselFor(actor);
        if(!vessel) return ordinary;
        return pull.active && pull.mode==Mode::Channel && pull.body==actor && pull.ship==vessel;
    }
    struct Dispatch {
        float before=power;
        const RE::NiPoint3* previous=PlaceAim::mouthPoint;
        Dispatch(float strength,const RE::NiPoint3* at){power=strength;PlaceAim::mouthPoint=at;}
        ~Dispatch(){power=before;PlaceAim::mouthPoint=previous;}
    };
}

namespace ARC::Spells
{
	namespace
	{
		// A branch waiting on its trigger condition.
		struct Pending
		{
            RE::TESFormID mouthBody{},mouthShip{};
			Flight::ImpactTicket pellet{};
			std::string projectileRecipe;
			RE::TESFormID shooter{};
			float flightLeft{};
			Grid::CompiledSpell spell;       // snapshot, so grid edits mid-flight are safe
			std::size_t         branch{ 0 };
			TriggerKind         kind{ TriggerKind::kNone };
			float               remaining{ 0.0f };
			// Firings left for kPeriodic and kOnDistance; 1 for every other kind.
			std::uint32_t repeatsLeft{ 1 };
			float         interval{ 0.0f };
			float         threshold{ 0.0f };
			float         travelled{ 0.0f };
			// kOnLowEssence / kOnDurability fire on the downward crossing;
			// kOnTension, kOnSpeed, kOnMass and kOnPotential fire on the
			// upward crossing. Same flag either way.
			bool wasBelow{ false };
		};

		std::vector<Pending> g_pending;
		std::chrono::steady_clock::time_point g_lastCast[2]{};
		bool g_castOnce[2]{};

		[[nodiscard]] bool IntervalBlocked()
		{
			const auto hand = WeaponRunes::IsLeft() ? 1 : 0;
            const float minI = (Config::Get().MinCastInterval() + SpellPages::ExtraCastDelay()) * Passive::CastFactor(Passive::outlet.load());
			if (minI <= 0.0f || !g_castOnce[hand]) {
				return false;
			}
			const float dt = std::chrono::duration<float>(
				std::chrono::steady_clock::now() - g_lastCast[hand]).count();
			return dt < minI;
		}

		void MarkAttempt()
		{
			const auto hand = WeaponRunes::IsLeft() ? 1 : 0;
            g_lastCast[hand] = std::chrono::steady_clock::now();
			g_castOnce[hand] = true;
		}

		// A refused trigger pull is logged (at most once a second per reason) so a
		// gun that "stops firing" says why without verbose logging.
		void Refused(std::string_view a_why)
		{
			static std::string                           last;
			static std::chrono::steady_clock::time_point at{};
			const auto                                   now = std::chrono::steady_clock::now();
			if (a_why == last && now - at < std::chrono::seconds(1)) {
				return;
			}
			last = a_why;
			at = now;
			REX::INFO("[Spells] trigger pull did not cast: {}", a_why);
		}

		// The Conduit always fires a spell: with no spell on the grid, the default
		// ([Conduit] sDefaultSpell, Emberlance) is docked on the north edge.
		bool DockDefaultSpell()
		{
			const auto w = Grid::Width();
			const auto h = Grid::Height();
			for (std::uint32_t y = 0; y < h; ++y) {
				for (std::uint32_t x = 0; x < w; ++x) {
					if (Grid::GetCell(static_cast<std::int32_t>(x), static_cast<std::int32_t>(y)).type == Grid::RuneType::kForm) {
						return false;  // a spell is docked; its compile error stands
					}
				}
			}
			static const std::string want =
				SFCF::Ini::FromPluginModule("ArcaneConduit.ini").GetString("Conduit", "sDefaultSpell", "Emberlance");
			if (want.empty()) {
				return false;
			}
			const auto count = static_cast<std::int32_t>(Grid::RuneCount(Grid::RuneType::kForm));
			for (std::int32_t i = 0; i < count; ++i) {
				if (Grid::RuneName(Grid::RuneType::kForm, i) == want) {
					const std::int32_t x = w > 1 ? 1 : 0;
					if (!w || !h || Grid::GetCell(x, 0).type != Grid::RuneType::kEmpty) return false;
					if (Grid::SetCell(x, 0, Grid::RuneType::kForm, i)) {
						REX::INFO("[Spells] no spell on the grid: docked the default '{}' (rune {}).", want, i);
						return true;
					}
					break;
				}
			}
			REX::WARN("[Spells] no spell on the grid and the default '{}' could not be docked.", want);
			return false;
		}
		bool                 g_selfTicking{ false };

		// Set-damage fallback for trigger branches. Returns potential-energy
		// units: P% of the root spell's summed effect magnitude, divided by
		// fPotentialToDamage so the hanging branch sees the same scale a
		// physics-charged root would hand it. 0 when disabled or no root.
		[[nodiscard]] float SetDamageEnergy(const Grid::CompiledSpell& a_spell, float a_percent)
		{
			const auto& cfg = Config::Get();
			const float share = cfg.ConstructSetDamageShare();
			const float toDamage = cfg.ConstructPotentialToDamage();
			if (share <= 0.0f || toDamage <= 0.0f || a_percent <= 0.0f ||
			    a_spell.branches.empty() || a_spell.branches.front().spells.empty()) {
				return 0.0f;
			}
            const auto& branch = a_spell.branches.front();
            auto* root = branch.spells.front();
            float magnitude = 0.0f;
            if (const auto* recipe = Grid::CraftPayload::At(branch, 0)) {
                const auto built = SpellCraft::Decode(recipe->recipe, recipe->index);
                if (!built) return 0.0f;
                for (const auto& effect : built->spec.effects) magnitude += std::max(0.0f, effect.magnitude);
            } else if (root) {
                for (auto* effect : root->listOfEffects) if (effect) magnitude += std::max(0.0f, effect->data.magnitude);
            }

			return magnitude * a_percent * share / toDamage;
		}

		// Fires one branch and queues whatever it triggers in turn, so a chain
		// of triggers keeps unrolling.
		void PlayCastCue(RE::Actor* caster, RE::SpellItem* spell)
		{
			if (!caster || !spell || FrameBudget::SkipCosmetic()) {
				return;
			}
			const char* raw = spell->GetFormEditorID();
			std::string_view id = raw ? raw : "";
			if (id.empty()) {
				id = SFCF::EditorIDIndex::EditorIDOf(spell->GetFormID());
			}
			constexpr std::string_view prefix = "Arc_Spell_";
			if (!id.starts_with(prefix)) {
				return;
			}
			std::string shaderID = "Arc_EFSH_Cast_";
			shaderID.append(id.substr(prefix.size()));
			if (auto* shader = SFCF::Forms::ByEditorID(shaderID)) {
				const bool queued = VmBridge::PlayShader(shader->GetFormID(), caster, 0.55f);
				if (Config::Get().Verbose()) {
					REX::DEBUG("[Spells] cast cue {} queued={}", shaderID, queued);
				}
			}
		}

        namespace ShipAV=SFCF::DynamicAV;
        float ShipFraction(RE::TESFormID id){
            auto* ship=RE::TESForm::LookupByID<RE::TESObjectREFR>(id);
            return ship ? ShipAV::Get(ship,ShipAV::Find(SWP::Animal::essenceName))/SWP::Animal::essenceMax : 0.f;
        }

        // Keep pitch for wall, ceiling and airborne casts. A confirmed marker
        // (including ship mouth aim) takes precedence over the camera.
        RE::NiPoint3 RiftFocus(RE::Actor* caster, bool tear)
        {
            RE::NiPoint3 point{}, eye=caster->GetPosition()+RE::NiPoint3{0,0,1.5f};
            const float range=std::clamp(Config::Get().PlaceAimRange(),2.f,100.f);
            const bool marked=PlaceAim::TakePoint(point);
            if (!marked && !WorldRay::AimPoint(caster,range,point)) {
                RE::NiPoint3 dir{}, camera{};
                if (caster->IsPlayerRef() && FLP::Emit::AimLook(caster,camera,dir) && dir.Unitize()>0.f) {
                    point=camera+dir*range;
                } else if (auto* target=Targeting::CombatTarget(caster)) {
                    dir=target->GetPosition()+RE::NiPoint3{0,0,1.f}-eye;
                    const float distance=dir.Unitize();
                    point=eye+dir*std::min(distance,range);
                } else {
                    const float yaw=caster->GetAngleZ(), pitch=caster->GetAngleX();
                    point=eye+RE::NiPoint3{std::sin(yaw)*std::cos(pitch),
                        std::cos(yaw)*std::cos(pitch),-std::sin(pitch)}*range;
                }
            }
            auto axis=point-eye;
            const float distance=axis.Unitize();
            if (distance<.5f) return point;
            // Only extend beyond a target when the extra space is clear.
            // Check backwards as well so an aimed wall never hides the tear.
            if (tear && WorldRay::Ready()) {
                const auto farSide=point+axis*2.f;
                const auto back=WorldRay::CastFor(caster,farSide,point-axis*.2f);
                if (!back.hit || back.point.GetDistance(point)<.05f) {
                    const auto forward=WorldRay::CastFor(caster,point-axis*.15f,farSide);
                    if (!forward.hit) return farSide;
                }
            }
            return marked ? point : point-axis*.18f;
        }

		bool FireBranch(
			const Grid::CompiledSpell& a_spell,
			std::size_t                a_branch,
			RE::Actor*                 a_caster,
			bool                       a_queueTriggers,
            RE::TESFormID mouthShip = 0,
            const std::function<bool()>& astralCommit = {})
		{
			if (a_branch >= a_spell.branches.size()) {
				return false;
			}

			struct BranchGuard
			{
				std::size_t prev;
				explicit BranchGuard(std::size_t a_index) :
					prev(g_spellFireBranch)
				{
					g_spellFireBranch = a_index;
				}
				~BranchGuard() { g_spellFireBranch = prev; }
			} branchGuard(a_branch);

			auto* player = a_caster;
			if (!player) {
				return false;
			}

			const auto& original = a_spell.branches[a_branch];
            Grid::Branch custom;
            std::vector<RE::SpellItem*> selfRecipes, actorRecipes;
            if (!original.crafted.empty()) {
                if (!Grid::CraftPayload::Valid(original)) {
                    Refused("Invalid crafted payload mapping");
                    return false;
                }
                for (const auto& slot : original.crafted) {
                    if (slot.delivery == "astral") {
                        const auto n = original.crafted.size();
                        if (a_branch || slot.slot || original.spells.size()!=n || !original.children.empty() ||
                            original.projectiles!=1 || n>2 || a_spell.branches.size()!=1) return false;
                        const auto plan = SpellCraft::Decode(slot.recipe,slot.index);
                        std::string shape;
                        if (n==2) {
                            const auto& second = original.crafted[1];
                            if (second.slot!=1 || second.delivery!="astral") return false;
                            const auto donor = SpellCraft::Decode(second.recipe,second.index);
                            if (!donor || donor->spec.delivery!="astral") return false;
                            shape = donor->encoded;
                        }
                        const float scale = ConduitClone::EquippedForm(player)==ConduitClone::WeaponForm::SMG ? 0.65f : 1.f;
                        const float power = scale * (mouthShip ? Mouth::Power() :
                            player==Essence::PlayerActor() ? ChargeMode::CastPower() : 1.f);
                        if (!plan || plan->spec.delivery!="astral" || !AstralFire::Fire(player,plan->encoded,shape,power,astralCommit)) {
                            Refused("Astral Fire needs a clear muzzle, available physics and two visible lobes");
                            return false;
                        }
                        Construct::RememberCast(original.cost*power);
                        Construct::RememberMaterial(original.material);
                        Construct::RememberSchool(original.school);
                        return true;
                    }
                    if (slot.delivery != "bomb") continue;
                    if (a_branch || slot.slot || original.spells.size()!=1 || !original.children.empty() ||
                        original.projectiles!=1 || original.crafted.size()!=1) return false;
                    const auto plan=SpellCraft::Decode(slot.recipe,slot.index);
                    if (!plan || !Brewing::ThrowBomb(player,plan->bomb,plan->throwMode)) {
                        Refused("Bomb throw requires a clear path, hostile target and enough of the selected bomb");
                        return false;
                    }
                    return true;
                }
                custom = original;
                for (const auto& recipe : original.crafted) {
                    auto* form = SpellForms::Craft(recipe.recipe, recipe.index, player);
                    if (!form) {
                        Refused("Dynamic spell creation failed");
                        return false;
                    }
                    custom.spells[recipe.slot] = form;
                    if (recipe.delivery == "self") selfRecipes.push_back(form);
                    if (recipe.delivery == "actor" || recipe.delivery == "aimed") actorRecipes.push_back(form);
                }
            }
            const auto& source = original.crafted.empty() ? original : custom;
            // Resolve the aimed companion before ordinary self-cast routing can
            // detach Possess as a buff or fire it after a failed target check.
            const auto possession = std::ranges::find_if(source.spells, [](auto* spell) {
                return spell && SpellForms::TuningFor(spell,'v').variant == "Possess";
            });
            if (possession != source.spells.end()) {
                if (a_branch || std::ranges::any_of(source.spells, [&](auto* spell) {
                    return spell != *possession && (!Targeting::IsSelfSpell(spell) ||
                        SpellForms::TuningFor(spell,'v').variant == "Possess");
                }) || std::ranges::count(source.spells,*possession) != 1) {
                    Refused("Use one Possess with self spells or add effects inside its recipe");
                    return false;
                }
                if (!FluxRuntime::PossessCompanion(player,*possession)) return false;
                for (auto* spell : source.spells)
                    if (spell != *possession) (void)VmBridge::CastSpell(player,spell,player);
                return true;
            }
            std::vector<RE::SpellItem*> local;
            auto casterBound = [&](RE::SpellItem* s) {
                return std::ranges::find(selfRecipes, s) != selfRecipes.end() ||
                    Behaviour::AuraOf(s) != Behaviour::Aura::None ||
                    (Targeting::IsSelfSpell(s) && !Targeting::IsDeliverySpell(s));
            };
            Grid::Branch routed;
            if (source.spells.size() > 1 && std::ranges::any_of(source.spells, casterBound)) {
                routed = source;
                auto& list = routed.spells;
                // A native ward/field carries the offensive package on its return.
                auto lead = std::ranges::find_if(list, [](auto* s) {
                    return Behaviour::AuraOf(s) != Behaviour::Aura::None;
                });
                if (lead == list.end()) lead = std::ranges::find_if_not(list, casterBound);
                if (lead != list.end()) std::rotate(list.begin(), lead, lead + 1);
                list.erase(std::remove_if(list.begin() + 1, list.end(), [&](auto* s) {
                    if (!casterBound(s)) return false;
                    // A duplicate ordinary aura remains coalesced; distinct
                    // recipe entries (even same dynamic form) each paid for a cast.
                    if (std::ranges::find(selfRecipes, s) != selfRecipes.end() ||
                        (s != list.front() && std::ranges::find(local, s) == local.end())) local.push_back(s);
                    return true;
                }), list.end());
            }

			const auto& branch = routed.spells.empty() ? source : routed;

			// Trigger branches spend a slice of the live potential reservoir.
			// The hanging spell is the effect type; the slice is its power.
			// Root casts do not drain -- they are what generate the store.
			float taken = 0.0f;
			if (a_branch != 0) {
				const auto trigIndex = branch.triggerIndex;
                const bool bespoke = branch.customTrigger.kind != TriggerKind::kNone;
                if (bespoke || (trigIndex >= 0 && static_cast<std::size_t>(trigIndex) < Config::Get().Triggers().size())) {
                    const auto& trig = bespoke ? branch.customTrigger : Config::Get().Triggers()[static_cast<std::size_t>(trigIndex)];
                    if (trig.consumePercent > 0.0f) {
						const float pool = Construct::TotalPotential();
						taken = Construct::ConsumePotential(trig.consumePercent);
						bool fromSetDamage = false;
						if (taken <= 0.0f) {
							// Set-damage fallback: a fixed-damage root stores no
							// potential, so the trigger takes P% of its designer
							// magnitude, mapped back to energy units.
							taken = SetDamageEnergy(a_spell, trig.consumePercent);
							fromSetDamage = taken > 0.0f;
							if (fromSetDamage && Config::Get().Verbose()) {
								REX::DEBUG(
									"[Spells] '{}' no potential; took {:.0f}% of set damage.",
									trig.displayName,
									trig.consumePercent * 100.0f);
							}
						}
						if (taken <= 0.0f) {
							if (Config::Get().Verbose()) {
								REX::DEBUG(
									"[Spells] '{}' starved: no potential left to consume.",
									trig.displayName);
							}
							return false;
						}
						// A set-damage draw drains no construct, so nothing is stressed.
						if (!fromSetDamage) {
							Construct::Wound(
								Config::Get().ConstructTriggerStress() * trig.consumePercent);
						}
						if (!fromSetDamage && Config::Get().Verbose()) {
							REX::DEBUG(
								"[Spells] '{}' consumed {:.0f} of {:.0f} potential ({:.0f}%).",
								trig.displayName,
								taken,
								pool,
								trig.consumePercent * 100.0f);
						}
					}
				}
			}

			// The share the trigger took is what its payload delivers: catalog
			// spells this branch applies are cast as copies scaled to it.
			if (branch.volatileCorpse) {
				VolatileCorpse::Arm(branch.spells, branch.material, player);
			}
			std::optional<TriggerPower::Scope> powerScope;
			if (taken > 0.0f && a_branch != 0) {
				const auto  trigIndex = branch.triggerIndex;
				const auto& triggers = Config::Get().Triggers();
				const std::string trigName = trigIndex >= 0 && static_cast<std::size_t>(trigIndex) < triggers.size() ?
					triggers[static_cast<std::size_t>(trigIndex)].displayName : std::string{};
				powerScope.emplace(taken, branch.spells, trigName, branch.school);
			}

			const float formPower = ConduitClone::EquippedForm(player) == ConduitClone::WeaponForm::SMG ? 0.65f : 1.0f;
			const float castPower = (a_branch ? 1.f : mouthShip ? Mouth::Power() :
                player == Essence::PlayerActor() ? ChargeMode::CastPower() : 1.0f) * formPower;
			Construct::RememberCast(branch.cost * castPower);
			Construct::RememberMaterial(branch.material);
			Construct::RememberReagent(branch.reagent);
			Construct::RememberSchool(branch.school);
            if(!a_branch && player==Essence::PlayerActor())
                LiveProjectile::CrystalLayers(branch.spells,branch.material,branch.school);
			if (taken > 0.0f && !branch.spells.empty()) {
				Construct::RememberPayload(taken, std::max(1u, branch.projectiles));
			}

			auto* primary = branch.spells.empty() ? nullptr : branch.spells.front();
			const auto applyCellEffects = [&]() {
				if (!primary) return;
				const auto traits = SpellForms::TraitsFor(primary);
				if (traits.cellImpact) return;
				if (traits.air.seconds) (void)Air::Fire(player, primary);
				if (traits.gravity.seconds) (void)Gravity::Fire(player, primary);
			};

			// Arcane Anchor Swing: the first pull manifests the anchor, later
			// pulls swing it. Not a normal cast of its carrier spell.
			if (branch.anchorSwing && primary) {
				std::vector<RE::SpellItem*> rest(branch.spells.begin() + 1, branch.spells.end());
				const bool fired = AnchorSwing::Fire(player, primary, std::max(1u, branch.projectiles), &rest);
				if (fired) applyCellEffects();
				return fired;
			}

			// Surface Ride: the cast grounds where it is aimed and travels along
			// surfaces. No surface in reach -> it casts normally below.
			// Ember Torrent: the shot is cast normally below and splits into
			// fire walls where it lands (SurfaceRide::OnApply / its flight time).
			if (branch.emberTorrent && primary && !branch.surfaceRide && !branch.spikeWave && !branch.livingVines) {
				std::vector<RE::SpellItem*> rest(branch.spells.begin() + 1, branch.spells.end());
				SurfaceRide::ArmTorrent(player, primary, &rest, branch.material, castPower);
			}

			if ((branch.surfaceRide || branch.spikeWave || branch.livingVines) && primary) {
				std::vector<RE::SpellItem*> rest(branch.spells.begin() + 1, branch.spells.end());
				if (SurfaceRide::Fire(player, primary, std::max(1u, branch.projectiles), &rest, branch.material, castPower,
						branch.spikeWave && !branch.livingVines, branch.livingVines)) {
					applyCellEffects();
					return true;
				}
			}

			if (Construct::LastReagent() && !Targeting::IsHydroSpell(primary) &&
			    !Targeting::IsMortarSpell(primary)) {
				auto origin = player->GetPosition();
				origin = Muzzle::From(player, origin + RE::NiPoint3{ 0.0f, 0.0f, 1.3f });
				RE::NiPoint3 dir{};
				if (auto* target = Targeting::CombatTarget(player)) {
					dir = target->GetPosition() - origin;
				}
				if (dir.Unitize() <= 0.0f) {
					const float yaw = player->GetAngleZ();
					const float pitch = player->GetAngleX();
					const float flat = std::cos(pitch);
					dir = { std::sin(yaw) * flat, std::cos(yaw) * flat, -std::sin(pitch) };
				}
				const float fat = std::sqrt(static_cast<float>(std::max(1u, branch.projectiles)));
				const auto  n = static_cast<std::uint32_t>(
					std::max(12.0f, static_cast<float>(Config::Get().HydroJetCount()) * fat * 0.45f));
				Hydro::MixInto(player, origin, Muzzle::Converge(player, origin, dir), Construct::LastReagent(), n);
			}

			std::string orbitHint = branch.label;
			if (a_branch != 0) {
				const auto trigIndex = branch.triggerIndex;
				if (trigIndex >= 0 &&
				    static_cast<std::size_t>(trigIndex) < Config::Get().Triggers().size()) {
					const auto& trig = Config::Get().Triggers()[static_cast<std::size_t>(trigIndex)];
					if (!orbitHint.empty()) {
						orbitHint.push_back(' ');
					}
					orbitHint += trig.displayName;
				}
			}
			Orbit::BeginCast(orbitHint, player, primary);

			NonLethal::CastScope    stunScope(branch.spells);
			Rad::CastScope          radScope(branch.spells);
			ChargedRunes::CastScope runeScope(branch.spells);
			Wildmagic::CastScope    wildScope(branch.spells);
			Hydra::CastScope        hydraScope(branch.spells);
			ClusterBomb::CastScope  clusterBombScope(branch.spells);
			Piercing::CastScope     piercingScope(branch.spells);
			Forking::CastScope      forkingScope(branch.spells);
			Splitter::CastScope     splitterScope(branch.spells);
			DevouringChaos::CastScope devouringChaosScope(branch.spells);
			GravityMatrix::CastScope gravityMatrixScope(branch.spells);
			EnergyLeach::CastScope  energyLeachScope(branch.spells);
			Groundburst::CastScope  groundburstScope(branch.spells);
			Shadowphase::CastScope  shadowphaseScope(branch.spells);
			Seeking::CastScope      seekingScope(branch.spells);
			LobbingGrenade::CastScope grenadeScope(branch.spells);
			Spirally::CastScope     spirallyScope(branch.spells);
			Twining::CastScope      twiningScope(branch.spells);

			ShotPatchDef shot = branch.shot;
			if (shot.damageMultLo >= 0.0f && shot.damageMultHi >= 0.0f) {
				const float lo = std::min(shot.damageMultLo, shot.damageMultHi);
				const float hi = std::max(shot.damageMultLo, shot.damageMultHi);
				std::uniform_real_distribution<float> roll(lo, hi);
				shot.damageMult = roll(g_shotRng);
			}
			if (taken > 0.0f) {
				const float dmg = taken * Config::Get().ConstructPotentialToDamage();
				if (shot.damage < 0.0f) {
					shot.damage = dmg;
				} else {
					shot.damage += dmg;
				}
			}
			if (shot.damageMult >= 0.0f && shot.damageMult != 1.0f && shot.damage >= 0.0f) {
				shot.damage *= shot.damageMult;
			}
			// Engine charge (ChargeMode): a short pull is a weaker spell, a full one full power.
			if (const float power = castPower; power != 1.0f) {
				if (shot.damage >= 0.0f) shot.damage *= power;
				shot.damageMult = (shot.damageMult < 0.0f ? 1.0f : shot.damageMult) * power;
			}

			// Magi-Tech spellshapes mutate the live shot (Havok primitive
			// radius/layer, pierce/bounce/homing, lifeScale) before TuneScope.
			MagiTechRuntime::Patch(shot, branch.spells);

			// Branch ShotPatch speed/damage tune for plugin deliveries this cast.
			LiveProjectile::TuneScope shotTune(shot);

			// The branch counts as fired if its primary landed; a failed
			// secondary should degrade the effect, not void the whole cast.
			bool primaryOK = false;
			Flight::ImpactTicket pellet{};

			bool nova = false;
			if (a_branch != 0) {
				const auto trigIndex = branch.triggerIndex;
				if (trigIndex >= 0 &&
				    static_cast<std::size_t>(trigIndex) < Config::Get().Triggers().size()) {
					nova = Config::Get().Triggers()[static_cast<std::size_t>(trigIndex)].nova;
				}
			}
			if (nova) {
				RE::NiPoint3 at = player->GetPosition();
				(void)Triggers::LastHit(at);
				RE::NiPoint3 aim = at - player->GetPosition();
				if (aim.Unitize() <= 0.0001f) {
					const float yaw = player->GetAngleZ();
					const float pitch = player->GetAngleX();
					const float flat = std::cos(pitch);
					aim = { std::sin(yaw) * flat, std::cos(yaw) * flat, -std::sin(pitch) };
				}
				primaryOK = Nova::Detonate(player, at, aim, branch, taken, 0);
			} else if (branch.spells.empty()) {
				if (taken > 0.0f) {
					Construct::Dump(player, player->GetPosition(), 0.0f, taken);
					primaryOK = true;
				}
				Construct::RememberPayload(0.0f, 1);
				return primaryOK;
			}

			// A crystal already in flight owns offensive deliveries. Bypass the
            // ordinary shape launcher, but keep local wards and child triggers.
            if (!a_branch && Arc7::current && player==Essence::PlayerActor() && primary && !casterBound(primary)) {
                primaryOK=LiveProjectile::CarryOnBolt(branch.spells,player);
            } else if (!nova && !a_branch && primary && player==Essence::PlayerActor() &&
                (Targeting::IsChainSpell(primary) || Targeting::IsFlailSpell(primary) ||
                 Targeting::IsHostOfChainsSpell(primary)) && Conduit::Equipped(player)) {
                // Reserve this hand's actual missile. Child branches still use their trigger origin.
                primaryOK=LiveProjectile::CarryOnBolt(branch.spells,player,std::max(1u,branch.projectiles));
            } else if (!nova && a_branch == 0 && LobbingGrenade::ShouldContainer(primary)) {
				const std::vector<RE::SpellItem*> payloads(
					branch.spells.begin() + 1,
					branch.spells.end());
				primaryOK = LobbingGrenade::Throw(
					player,
					primary,
					branch.projectiles,
					&payloads,
					branch.label);
			} else if (!nova && Targeting::IsDeliverySpell(primary)) {
				const std::vector<RE::SpellItem*> payloads(
					branch.spells.begin() + 1,
					branch.spells.end());

				if (Targeting::IsFluxSpell(primary)) {
					primaryOK = FluxRuntime::Fire(player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsGravTetherSpell(primary)) {
					primaryOK = GravTether::Fire(player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsChainSpell(primary)) {
					primaryOK = ChainTether::Fire(player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsElectricOrbSpell(primary)) {
					std::string hint = branch.label;
					const RE::NiPoint3* origin = nullptr;
					RE::NiPoint3        impact;
					const auto          trigIndex = branch.triggerIndex;
					if (a_branch != 0 &&
					    trigIndex >= 0 &&
					    static_cast<std::size_t>(trigIndex) < Config::Get().Triggers().size()) {
						const auto& trig = Config::Get().Triggers()[static_cast<std::size_t>(trigIndex)];
						if (!hint.empty()) {
							hint.push_back(' ');
						}
						hint += trig.displayName;
						const bool atHit =
							trig.kind == TriggerKind::kImpact ||
							trig.kind == TriggerKind::kOnKill ||
							trig.kind == TriggerKind::kOnBroken;
						if (atHit) {
							if (Triggers::LastHit(impact) ||
							    Meteorite::LastImpact(impact) ||
							    MagmaOrb::LastImpact(impact) ||
							    SpiralCold::LastImpact(impact) ||
							    Frostwall::LastImpact(impact) ||
							    ElectricOrb::LastImpact(impact) ||
							    MiniTwister::LastImpact(impact) || Storm::LastImpact(impact) ||
							    CatchProjectile::LastImpact(impact) ||
							    ReflectEnergy::LastImpact(impact) ||
							    BurgeoningGrowth::LastImpact(impact) ||
							    HostOfChains::LastImpact(impact) ||
							    ShadowVortex::LastImpact(impact) ||
							    ElectricCharge::LastImpact(impact) ||
							    NeedleShower::LastImpact(impact) ||
							    MagneticTwister::LastImpact(impact) ||
							    Shrinkwarp::LastImpact(impact) || Mortar::LastImpact(impact) || Hydro::LastImpact(impact)) {
								origin = &impact;
							}
						}
					}
					primaryOK = ElectricOrb::Fire(
						player,
						primary,
						branch.projectiles,
						&payloads,
						hint,
						origin);
				} else if (Targeting::IsMiniTwisterSpell(primary)) {
					std::string hint = branch.label;
					const RE::NiPoint3* origin = nullptr;
					RE::NiPoint3        impact;
					const auto          trigIndex = branch.triggerIndex;
					if (a_branch != 0 &&
					    trigIndex >= 0 &&
					    static_cast<std::size_t>(trigIndex) < Config::Get().Triggers().size()) {
						const auto& trig = Config::Get().Triggers()[static_cast<std::size_t>(trigIndex)];
						if (!hint.empty()) {
							hint.push_back(' ');
						}
						hint += trig.displayName;
						if (Triggers::LastHit(impact) ||
						    Meteorite::LastImpact(impact) ||
						    MagmaOrb::LastImpact(impact) ||
						    SpiralCold::LastImpact(impact) ||
							    Frostwall::LastImpact(impact) ||
						    ElectricOrb::LastImpact(impact) ||
						    MiniTwister::LastImpact(impact) || Storm::LastImpact(impact) ||
						    CatchProjectile::LastImpact(impact) ||
						    ReflectEnergy::LastImpact(impact) ||
						    BurgeoningGrowth::LastImpact(impact) ||
						    HostOfChains::LastImpact(impact) ||
						    ShadowVortex::LastImpact(impact) ||
							    ElectricCharge::LastImpact(impact) ||
							    NeedleShower::LastImpact(impact) ||
							    MagneticTwister::LastImpact(impact) ||
							    Shrinkwarp::LastImpact(impact) || Mortar::LastImpact(impact) || Hydro::LastImpact(impact)) {
							origin = &impact;
						}
					}
					if (branch.customTrigger.kind == TriggerKind::kImpact && Triggers::LastHit(impact))
						origin = &impact;
					primaryOK = MiniTwister::Fire(
						player,
						primary,
						branch.projectiles,
						&payloads,
						hint,
						origin);
				} else if (Targeting::IsLaneSpell(primary)) {
					primaryOK = Lane::Fire(player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsCatchProjectileSpell(primary)) {
					std::string hint = branch.label;
					const RE::NiPoint3* origin = nullptr;
					RE::NiPoint3        impact;
					const auto          trigIndex = branch.triggerIndex;
					if (a_branch != 0 &&
					    trigIndex >= 0 &&
					    static_cast<std::size_t>(trigIndex) < Config::Get().Triggers().size()) {
						const auto& trig = Config::Get().Triggers()[static_cast<std::size_t>(trigIndex)];
						if (!hint.empty()) {
							hint.push_back(' ');
						}
						hint += trig.displayName;
						if (Triggers::LastHit(impact) ||
						    Meteorite::LastImpact(impact) ||
						    MagmaOrb::LastImpact(impact) ||
						    SpiralCold::LastImpact(impact) ||
						    Frostwall::LastImpact(impact) ||
						    ElectricOrb::LastImpact(impact) ||
						    MiniTwister::LastImpact(impact) || Storm::LastImpact(impact) ||
						    CatchProjectile::LastImpact(impact) ||
						    ReflectEnergy::LastImpact(impact) ||
						    BurgeoningGrowth::LastImpact(impact) ||
						    HostOfChains::LastImpact(impact) ||
						    ShadowVortex::LastImpact(impact) ||
							    ElectricCharge::LastImpact(impact) ||
							    NeedleShower::LastImpact(impact) ||
							    MagneticTwister::LastImpact(impact) ||
							    Shrinkwarp::LastImpact(impact) || Mortar::LastImpact(impact) || Hydro::LastImpact(impact)) {
							origin = &impact;
						}
					}
					primaryOK = CatchProjectile::Fire(
						player,
						primary,
						branch.projectiles,
						&payloads,
						hint,
						origin);
				} else if (Targeting::IsReflectEnergySpell(primary)) {
					std::string hint = branch.label;
					const RE::NiPoint3* origin = nullptr;
					RE::NiPoint3        impact;
					const auto          trigIndex = branch.triggerIndex;
					if (a_branch != 0 &&
					    trigIndex >= 0 &&
					    static_cast<std::size_t>(trigIndex) < Config::Get().Triggers().size()) {
						const auto& trig = Config::Get().Triggers()[static_cast<std::size_t>(trigIndex)];
						if (!hint.empty()) {
							hint.push_back(' ');
						}
						hint += trig.displayName;
						if (Triggers::LastHit(impact) ||
						    Meteorite::LastImpact(impact) ||
						    MagmaOrb::LastImpact(impact) ||
						    SpiralCold::LastImpact(impact) ||
						    Frostwall::LastImpact(impact) ||
						    ElectricOrb::LastImpact(impact) ||
						    MiniTwister::LastImpact(impact) || Storm::LastImpact(impact) ||
						    CatchProjectile::LastImpact(impact) ||
						    ReflectEnergy::LastImpact(impact) ||
						    BurgeoningGrowth::LastImpact(impact) ||
						    HostOfChains::LastImpact(impact) ||
						    ShadowVortex::LastImpact(impact) ||
							    ElectricCharge::LastImpact(impact) ||
							    NeedleShower::LastImpact(impact) ||
							    MagneticTwister::LastImpact(impact) ||
							    Shrinkwarp::LastImpact(impact) || Mortar::LastImpact(impact) || Hydro::LastImpact(impact)) {
							origin = &impact;
						}
					}
					primaryOK = ReflectEnergy::Fire(
						player,
						primary,
						branch.projectiles,
						&payloads,
						hint,
						origin);
				} else if (Targeting::IsBurgeoningGrowthSpell(primary)) {
					std::string hint = branch.label;
					const RE::NiPoint3* origin = nullptr;
					RE::NiPoint3        impact;
					const auto          trigIndex = branch.triggerIndex;
					if (a_branch != 0 &&
					    trigIndex >= 0 &&
					    static_cast<std::size_t>(trigIndex) < Config::Get().Triggers().size()) {
						const auto& trig = Config::Get().Triggers()[static_cast<std::size_t>(trigIndex)];
						if (!hint.empty()) {
							hint.push_back(' ');
						}
						hint += trig.displayName;
						const bool atHit =
							trig.kind == TriggerKind::kImpact ||
							trig.kind == TriggerKind::kOnKill ||
							trig.kind == TriggerKind::kOnBroken;
						if (atHit) {
							if (Triggers::LastHit(impact) ||
							    Meteorite::LastImpact(impact) ||
							    MagmaOrb::LastImpact(impact) ||
							    SpiralCold::LastImpact(impact) ||
							    Frostwall::LastImpact(impact) ||
							    ElectricOrb::LastImpact(impact) ||
							    MiniTwister::LastImpact(impact) || Storm::LastImpact(impact) ||
							    CatchProjectile::LastImpact(impact) ||
							    ReflectEnergy::LastImpact(impact) ||
							    BurgeoningGrowth::LastImpact(impact) ||
							    HostOfChains::LastImpact(impact) ||
							    ShadowVortex::LastImpact(impact) ||
							    ElectricCharge::LastImpact(impact) ||
							    NeedleShower::LastImpact(impact) ||
							    MagneticTwister::LastImpact(impact) ||
							    Shrinkwarp::LastImpact(impact) || Mortar::LastImpact(impact) || Hydro::LastImpact(impact)) {
								origin = &impact;
							}
						}
					}
					primaryOK = BurgeoningGrowth::Fire(
						player,
						primary,
						branch.projectiles,
						&payloads,
						hint,
						origin);
				} else if (Targeting::IsHostOfChainsSpell(primary)) {
					std::string hint = branch.label;
					const RE::NiPoint3* origin = nullptr;
					RE::NiPoint3        impact;
					const auto          trigIndex = branch.triggerIndex;
					if (a_branch != 0 &&
					    trigIndex >= 0 &&
					    static_cast<std::size_t>(trigIndex) < Config::Get().Triggers().size()) {
						const auto& trig = Config::Get().Triggers()[static_cast<std::size_t>(trigIndex)];
						if (!hint.empty()) {
							hint.push_back(' ');
						}
						hint += trig.displayName;
						const bool atHit =
							trig.kind == TriggerKind::kImpact ||
							trig.kind == TriggerKind::kOnKill ||
							trig.kind == TriggerKind::kOnBroken;
						if (atHit) {
							if (Triggers::LastHit(impact) ||
							    Meteorite::LastImpact(impact) ||
							    MagmaOrb::LastImpact(impact) ||
							    SpiralCold::LastImpact(impact) ||
							    Frostwall::LastImpact(impact) ||
							    ElectricOrb::LastImpact(impact) ||
							    MiniTwister::LastImpact(impact) || Storm::LastImpact(impact) ||
							    CatchProjectile::LastImpact(impact) ||
							    ReflectEnergy::LastImpact(impact) ||
							    BurgeoningGrowth::LastImpact(impact) ||
							    HostOfChains::LastImpact(impact) ||
							    ShadowVortex::LastImpact(impact) ||
							    ElectricCharge::LastImpact(impact) ||
							    NeedleShower::LastImpact(impact) ||
							    MagneticTwister::LastImpact(impact) ||
							    Shrinkwarp::LastImpact(impact) || Mortar::LastImpact(impact) || Hydro::LastImpact(impact)) {
								origin = &impact;
							}
						}
					}
					primaryOK = HostOfChains::Fire(
						player,
						primary,
						branch.projectiles,
						&payloads,
						hint,
						origin);
				} else if (Targeting::IsShadowVortexSpell(primary)) {
					std::string hint = branch.label;
					const RE::NiPoint3* origin = nullptr;
					RE::NiPoint3        impact;
					const auto          trigIndex = branch.triggerIndex;
					if (a_branch != 0 &&
					    trigIndex >= 0 &&
					    static_cast<std::size_t>(trigIndex) < Config::Get().Triggers().size()) {
						const auto& trig = Config::Get().Triggers()[static_cast<std::size_t>(trigIndex)];
						if (!hint.empty()) {
							hint.push_back(' ');
						}
						hint += trig.displayName;
						const bool atHit =
							trig.kind == TriggerKind::kImpact ||
							trig.kind == TriggerKind::kOnKill ||
							trig.kind == TriggerKind::kOnBroken;
						if (atHit) {
							if (Triggers::LastHit(impact) ||
							    Meteorite::LastImpact(impact) ||
							    MagmaOrb::LastImpact(impact) ||
							    SpiralCold::LastImpact(impact) ||
							    Frostwall::LastImpact(impact) ||
							    ElectricOrb::LastImpact(impact) ||
							    MiniTwister::LastImpact(impact) || Storm::LastImpact(impact) ||
							    CatchProjectile::LastImpact(impact) ||
							    ReflectEnergy::LastImpact(impact) ||
							    BurgeoningGrowth::LastImpact(impact) ||
							    HostOfChains::LastImpact(impact) ||
							    ShadowVortex::LastImpact(impact) ||
							    ElectricCharge::LastImpact(impact) ||
							    NeedleShower::LastImpact(impact) ||
							    MagneticTwister::LastImpact(impact) ||
							    Shrinkwarp::LastImpact(impact) || Mortar::LastImpact(impact) || Hydro::LastImpact(impact)) {
								origin = &impact;
							}
						}
					}
					if (branch.customTrigger.kind == TriggerKind::kImpact && Triggers::LastHit(impact))
						origin = &impact;
					primaryOK = ShadowVortex::Fire(
						player,
						primary,
						branch.projectiles,
						&payloads,
						hint,
						origin);
				} else if (Targeting::IsElectricChargeSpell(primary)) {
					std::string hint = branch.label;
					const RE::NiPoint3* origin = nullptr;
					RE::NiPoint3        impact;
					const auto          trigIndex = branch.triggerIndex;
					if (a_branch != 0 &&
					    trigIndex >= 0 &&
					    static_cast<std::size_t>(trigIndex) < Config::Get().Triggers().size()) {
						const auto& trig = Config::Get().Triggers()[static_cast<std::size_t>(trigIndex)];
						if (!hint.empty()) {
							hint.push_back(' ');
						}
						hint += trig.displayName;
						const bool atHit =
							trig.kind == TriggerKind::kImpact ||
							trig.kind == TriggerKind::kOnKill ||
							trig.kind == TriggerKind::kOnBroken;
						if (atHit) {
							if (Triggers::LastHit(impact) ||
							    Meteorite::LastImpact(impact) ||
							    MagmaOrb::LastImpact(impact) ||
							    SpiralCold::LastImpact(impact) ||
							    Frostwall::LastImpact(impact) ||
							    ElectricOrb::LastImpact(impact) ||
							    MiniTwister::LastImpact(impact) || Storm::LastImpact(impact) ||
							    CatchProjectile::LastImpact(impact) ||
							    ReflectEnergy::LastImpact(impact) ||
							    BurgeoningGrowth::LastImpact(impact) ||
							    HostOfChains::LastImpact(impact) ||
							    ShadowVortex::LastImpact(impact) ||
							    ElectricCharge::LastImpact(impact) ||
							    NeedleShower::LastImpact(impact) ||
							    MagneticTwister::LastImpact(impact) ||
							    Shrinkwarp::LastImpact(impact) || Mortar::LastImpact(impact) || Hydro::LastImpact(impact)) {
								origin = &impact;
							}
						}
					}
					primaryOK = ElectricCharge::Fire(
						player,
						primary,
						branch.projectiles,
						&payloads,
						hint,
						origin);
				} else if (Targeting::IsNeedleShowerSpell(primary)) {
					std::string hint = branch.label;
					const RE::NiPoint3* origin = nullptr;
					RE::NiPoint3        impact;
					const auto          trigIndex = branch.triggerIndex;
					if (a_branch != 0 &&
					    trigIndex >= 0 &&
					    static_cast<std::size_t>(trigIndex) < Config::Get().Triggers().size()) {
						const auto& trig = Config::Get().Triggers()[static_cast<std::size_t>(trigIndex)];
						if (!hint.empty()) {
							hint.push_back(' ');
						}
						hint += trig.displayName;
						const bool atHit =
							trig.kind == TriggerKind::kImpact ||
							trig.kind == TriggerKind::kOnKill ||
							trig.kind == TriggerKind::kOnBroken;
						if (atHit) {
							if (Triggers::LastHit(impact) ||
							    Meteorite::LastImpact(impact) ||
							    MagmaOrb::LastImpact(impact) ||
							    SpiralCold::LastImpact(impact) ||
							    Frostwall::LastImpact(impact) ||
							    ElectricOrb::LastImpact(impact) ||
							    MiniTwister::LastImpact(impact) || Storm::LastImpact(impact) ||
							    CatchProjectile::LastImpact(impact) ||
							    ReflectEnergy::LastImpact(impact) ||
							    BurgeoningGrowth::LastImpact(impact) ||
							    HostOfChains::LastImpact(impact) ||
							    ShadowVortex::LastImpact(impact) ||
							    ElectricCharge::LastImpact(impact) ||
							    NeedleShower::LastImpact(impact) ||
							    MagneticTwister::LastImpact(impact) ||
							    Shrinkwarp::LastImpact(impact) || Mortar::LastImpact(impact) || Hydro::LastImpact(impact)) {
								origin = &impact;
							}
						}
					}
					primaryOK = NeedleShower::Fire(
						player,
						primary,
						branch.projectiles,
						&payloads,
						hint,
						origin);
				} else if (Targeting::IsMagneticTwisterSpell(primary)) {
					std::string hint = branch.label;
					const RE::NiPoint3* origin = nullptr;
					RE::NiPoint3        impact;
					const auto          trigIndex = branch.triggerIndex;
					if (a_branch != 0 &&
					    trigIndex >= 0 &&
					    static_cast<std::size_t>(trigIndex) < Config::Get().Triggers().size()) {
						const auto& trig = Config::Get().Triggers()[static_cast<std::size_t>(trigIndex)];
						if (!hint.empty()) {
							hint.push_back(' ');
						}
						hint += trig.displayName;
						const bool atHit =
							trig.kind == TriggerKind::kImpact ||
							trig.kind == TriggerKind::kOnKill ||
							trig.kind == TriggerKind::kOnBroken;
						if (atHit) {
							if (Triggers::LastHit(impact) ||
							    Meteorite::LastImpact(impact) ||
							    MagmaOrb::LastImpact(impact) ||
							    SpiralCold::LastImpact(impact) ||
							    Frostwall::LastImpact(impact) ||
							    ElectricOrb::LastImpact(impact) ||
							    MiniTwister::LastImpact(impact) || Storm::LastImpact(impact) ||
							    CatchProjectile::LastImpact(impact) ||
							    ReflectEnergy::LastImpact(impact) ||
							    BurgeoningGrowth::LastImpact(impact) ||
							    HostOfChains::LastImpact(impact) ||
							    ShadowVortex::LastImpact(impact) ||
							    ElectricCharge::LastImpact(impact) ||
							    NeedleShower::LastImpact(impact) ||
							    MagneticTwister::LastImpact(impact) ||
							    Shrinkwarp::LastImpact(impact) || Mortar::LastImpact(impact) || Hydro::LastImpact(impact)) {
								origin = &impact;
							}
						}
					}
					if (branch.customTrigger.kind == TriggerKind::kImpact && Triggers::LastHit(impact))
						origin = &impact;
					primaryOK = MagneticTwister::Fire(
						player,
						primary,
						branch.projectiles,
						&payloads,
						hint,
						origin);
				} else if (Targeting::IsShrinkwarpSpell(primary)) {
					std::string hint = branch.label;
					const RE::NiPoint3* origin = nullptr;
					RE::NiPoint3        impact;
					const auto          trigIndex = branch.triggerIndex;
					if (a_branch != 0 &&
					    trigIndex >= 0 &&
					    static_cast<std::size_t>(trigIndex) < Config::Get().Triggers().size()) {
						const auto& trig = Config::Get().Triggers()[static_cast<std::size_t>(trigIndex)];
						if (!hint.empty()) {
							hint.push_back(' ');
						}
						hint += trig.displayName;
						const bool atHit =
							trig.kind == TriggerKind::kImpact ||
							trig.kind == TriggerKind::kOnKill ||
							trig.kind == TriggerKind::kOnBroken;
						if (atHit) {
							if (Triggers::LastHit(impact) ||
							    Meteorite::LastImpact(impact) ||
							    MagmaOrb::LastImpact(impact) ||
							    SpiralCold::LastImpact(impact) ||
							    Frostwall::LastImpact(impact) ||
							    ElectricOrb::LastImpact(impact) ||
							    MiniTwister::LastImpact(impact) || Storm::LastImpact(impact) ||
							    CatchProjectile::LastImpact(impact) ||
							    ReflectEnergy::LastImpact(impact) ||
							    BurgeoningGrowth::LastImpact(impact) ||
							    HostOfChains::LastImpact(impact) ||
							    ShadowVortex::LastImpact(impact) ||
							    ElectricCharge::LastImpact(impact) ||
							    NeedleShower::LastImpact(impact) ||
							    MagneticTwister::LastImpact(impact) ||
							    Shrinkwarp::LastImpact(impact) || Mortar::LastImpact(impact) || Hydro::LastImpact(impact)) {
								origin = &impact;
							}
						}
					}
					primaryOK = Shrinkwarp::Fire(
						player,
						primary,
						branch.projectiles,
						&payloads,
						hint,
						origin);
				} else if (Targeting::IsLightningOrbSpell(primary)) {
					primaryOK = LightningOrb::Fire(player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsVineOrbSpell(primary)) {
					primaryOK = VineOrb::Fire(player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsDragonBreathSpell(primary)) {
					primaryOK = DragonBreath::Fire(player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsMagmaOrbSpell(primary)) {
					primaryOK = MagmaOrb::Fire(player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsMeteoriteSpell(primary)) {
					std::string hint = branch.label;
					const RE::NiPoint3* origin = nullptr;
					RE::NiPoint3        impact;
					const auto          trigIndex = branch.triggerIndex;
					if (a_branch != 0 &&
					    trigIndex >= 0 &&
					    static_cast<std::size_t>(trigIndex) < Config::Get().Triggers().size()) {
						const auto& trig = Config::Get().Triggers()[static_cast<std::size_t>(trigIndex)];
						if (!hint.empty()) {
							hint.push_back(' ');
						}
						hint += trig.displayName;
						const bool atImpact =
							trig.kind == TriggerKind::kImpact ||
							trig.kind == TriggerKind::kOnKill ||
							trig.kind == TriggerKind::kOnBroken;
						if (atImpact) {
							if (Triggers::LastHit(impact) ||
							    Meteorite::LastImpact(impact) ||
							    SpiralCold::LastImpact(impact) ||
							    Frostwall::LastImpact(impact)) {
								origin = &impact;
							}
						}
					}
					primaryOK = Meteorite::Fire(
						player,
						primary,
						branch.projectiles,
						&payloads,
						hint,
						origin);
				} else if (Targeting::IsFrostwallSpell(primary)) {
					const RE::NiPoint3* origin = nullptr;
					RE::NiPoint3        impact;
					const auto          trigIndex = branch.triggerIndex;
					if (a_branch != 0 &&
					    trigIndex >= 0 &&
					    static_cast<std::size_t>(trigIndex) < Config::Get().Triggers().size()) {
						const auto& trig = Config::Get().Triggers()[static_cast<std::size_t>(trigIndex)];
						const bool atImpact =
							trig.kind == TriggerKind::kImpact ||
							trig.kind == TriggerKind::kOnKill ||
							trig.kind == TriggerKind::kOnBroken;
						if (atImpact &&
						    (Triggers::LastHit(impact) ||
						     Frostwall::LastImpact(impact) ||
						     SpiralCold::LastImpact(impact) ||
						     Meteorite::LastImpact(impact))) {
							origin = &impact;
						}
					}
					// Root cast with a confirmed aim marker (PlaceAim): the wall rises there.
					RE::NiPoint3 marked;
					if (!origin && a_branch == 0 && PlaceAim::TakePoint(marked)) {
						origin = &marked;
					}
					primaryOK = Frostwall::Fire(
						player, primary, branch.projectiles, &payloads, origin);
				} else if (Targeting::IsSpiralColdSpell(primary)) {
					std::string hint = branch.label;
					const RE::NiPoint3* origin = nullptr;
					RE::NiPoint3        impact;
					const auto          trigIndex = branch.triggerIndex;
					if (a_branch != 0 &&
					    trigIndex >= 0 &&
					    static_cast<std::size_t>(trigIndex) < Config::Get().Triggers().size()) {
						const auto& trig = Config::Get().Triggers()[static_cast<std::size_t>(trigIndex)];
						if (!hint.empty()) {
							hint.push_back(' ');
						}
						hint += trig.displayName;
						const bool atImpact =
							trig.kind == TriggerKind::kImpact ||
							trig.kind == TriggerKind::kOnKill ||
							trig.kind == TriggerKind::kOnBroken;
						if (atImpact) {
							if (Triggers::LastHit(impact) ||
							    SpiralCold::LastImpact(impact) ||
							    Frostwall::LastImpact(impact) ||
							    Meteorite::LastImpact(impact)) {
								origin = &impact;
							}
						}
					}
					primaryOK = SpiralCold::Fire(
						player,
						primary,
						branch.projectiles,
						&payloads,
						hint,
						origin,
						branch.chargedFrostshard);
				} else if (Targeting::IsDimRiftSpell(primary)) {
					std::string hint = branch.label;
					const RE::NiPoint3* origin = nullptr;
					RE::NiPoint3        impact;
					const auto          trigIndex = branch.triggerIndex;
					if (a_branch != 0 &&
					    trigIndex >= 0 &&
					    static_cast<std::size_t>(trigIndex) < Config::Get().Triggers().size()) {
						const auto& trig = Config::Get().Triggers()[static_cast<std::size_t>(trigIndex)];
						if (!hint.empty()) {
							hint.push_back(' ');
						}
						hint += trig.displayName;
						if (Triggers::LastHit(impact) ||
						    DimRift::LastImpact(impact) ||
						    Meteorite::LastImpact(impact) ||
						    MagmaOrb::LastImpact(impact) ||
						    SpiralCold::LastImpact(impact) ||
							    Frostwall::LastImpact(impact) ||
						    ElectricOrb::LastImpact(impact) ||
						    MiniTwister::LastImpact(impact) || Storm::LastImpact(impact) ||
						    CatchProjectile::LastImpact(impact) ||
						    ReflectEnergy::LastImpact(impact) ||
						    BurgeoningGrowth::LastImpact(impact) ||
						    HostOfChains::LastImpact(impact) ||
						    ShadowVortex::LastImpact(impact) ||
							    ElectricCharge::LastImpact(impact) ||
							    NeedleShower::LastImpact(impact) ||
							    MagneticTwister::LastImpact(impact) ||
							    Shrinkwarp::LastImpact(impact) || Mortar::LastImpact(impact) || Hydro::LastImpact(impact)) {
							origin = &impact;
						}
					}
					primaryOK = DimRift::Fire(
						player,
						primary,
						branch.projectiles,
						&payloads,
						hint,
						origin);
				} else if (Targeting::IsRepairSpell(primary)) {
					primaryOK = Repair::Fire(player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsHostSpell(primary)) {
					primaryOK = Host::Fire(player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsAmalgamSpell(primary)) {
					primaryOK = Amalgam::Fire(player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsMortarSpell(primary)) {
					primaryOK = Mortar::Fire(
						player, primary, branch.projectiles, &payloads, branch.label);
				} else if (Targeting::IsHydroSpell(primary)) {
					primaryOK = Hydro::Fire(player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsLiquidSpell(primary)) {
					primaryOK = Liquid::Fire(player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsHorologySpell(primary)) {
					primaryOK = Horology::Fire(player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsSteamConeSpell(primary)) {
					primaryOK = SteamCone::Fire(player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsRatchetSpell(primary)) {
					primaryOK = Ratchet::Fire(player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsCograilSpell(primary)) {
					primaryOK = Cograil::Fire(player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsGlyphSpell(primary)) {
					primaryOK = Glyph::Fire(player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsWatchRuneSpell(primary)) {
					primaryOK = WatchRune::Fire(player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsStarSpikeSpell(primary)) {
					primaryOK = StarSpike::Fire(player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsUmbraSpell(primary)) {
					primaryOK = Umbra::Fire(player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsStakeSpell(primary)) {
					primaryOK = Stake::Fire(player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsPrismSpell(primary)) {
					primaryOK = Prism::Fire(player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsCryoCrustSpell(primary)) {
					primaryOK = CryoCrust::Fire(player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsTacticsDashSpell(primary)) {
					primaryOK = TacticsDash::Fire(player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsBreachMarkSpell(primary)) {
					primaryOK = BreachMark::Fire(player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsTracerNetSpell(primary)) {
					primaryOK = TracerNet::Fire(player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsPilotSealSpell(primary)) {
					primaryOK = PilotSeal::Fire(player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsLatticeSpell(primary)) {
					primaryOK = Lattice::Fire(player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsFieldSpell(primary)) {
					const auto& triggers = Config::Get().Triggers();
					const bool directImpact = a_branch == 1 && a_spell.branches.size() == 2 &&
						branch.triggerIndex >= 0 &&
						static_cast<std::size_t>(branch.triggerIndex) < triggers.size() &&
						triggers[static_cast<std::size_t>(branch.triggerIndex)].displayName == "OnImpact" &&
						a_spell.branches.front().crafted.empty() && branch.crafted.empty() &&
						Targeting::IsWellSpell(primary);
					RE::NiPoint3 strike{};
					const auto& root = a_spell.branches.front().label;
					const auto component = SpellForms::TraitsFor(primary).tuning.variant;
                    if (a_branch==0 && component=="RiftCollapse") {
                        primaryOK=DimRift::DetonateOwned(player,Passive::Mastery(player,SpellForms::TraitsFor(primary).passives));
                    } else if (a_branch==0 && (component=="RiftSeed" || component=="EventHorizon" ||
                               component=="SpatialCompression" || VoidMagic::IsField(component))) {
                        const bool tear=component=="RiftSeed";
                        strike=RiftFocus(player,tear);
                        primaryOK=Field::AtPoint(player,primary,strike,branch.projectiles,&payloads,tear ? 2.f : -1.f);
                    } else if (branch.customTrigger.kind == TriggerKind::kImpact &&
                        (component == "SpatialCompression" || component == "RiftCollapse" ||
                         component == "RiftSeed" || component == "EventHorizon" ||
                         VoidMagic::IsField(component))) {
                        primaryOK = Triggers::LastHit(strike) &&
                            Field::AtPoint(player, primary, strike, branch.projectiles, &payloads);
                    } else if (directImpact && RiftDetonation::Recipe(root, "OnImpact", branch.label)) {
						primaryOK = Triggers::LastHit(strike) && DimRift::DetonateOrOpen(player, strike);
					} else if (directImpact && root == "Mass Driver Pellet" &&
					           branch.label == "Gravity Well" && Triggers::LastHit(strike)) {
						primaryOK = Field::Compress(player, primary, strike);
					} else {
						primaryOK = Field::Fire(player, primary, branch.projectiles, &payloads);
					}
				} else if (Targeting::IsStormSpell(primary)) {
					std::string hint = branch.label;
					const RE::NiPoint3* origin = nullptr;
					RE::NiPoint3        impact;
					const auto          trigIndex = branch.triggerIndex;
					if (a_branch != 0 &&
					    trigIndex >= 0 &&
					    static_cast<std::size_t>(trigIndex) < Config::Get().Triggers().size()) {
						const auto& trig = Config::Get().Triggers()[static_cast<std::size_t>(trigIndex)];
						if (!hint.empty()) {
							hint.push_back(' ');
						}
						hint += trig.displayName;
						if (Triggers::LastHit(impact) ||
						    Meteorite::LastImpact(impact) ||
						    MagmaOrb::LastImpact(impact) ||
						    SpiralCold::LastImpact(impact) ||
						    Frostwall::LastImpact(impact) ||
						    ElectricOrb::LastImpact(impact) ||
						    MiniTwister::LastImpact(impact) || Storm::LastImpact(impact) ||
						    CatchProjectile::LastImpact(impact) ||
						    ReflectEnergy::LastImpact(impact) ||
						    BurgeoningGrowth::LastImpact(impact) ||
						    HostOfChains::LastImpact(impact) ||
						    ShadowVortex::LastImpact(impact) ||
						    ElectricCharge::LastImpact(impact) ||
						    NeedleShower::LastImpact(impact) ||
						    MagneticTwister::LastImpact(impact) ||
						    Shrinkwarp::LastImpact(impact) || Mortar::LastImpact(impact) || Hydro::LastImpact(impact)) {
							origin = &impact;
						}
					}
					if (branch.customTrigger.kind == TriggerKind::kImpact && Triggers::LastHit(impact))
						origin = &impact;
					primaryOK = Storm::Fire(
						player,
						primary,
						branch.projectiles,
						&payloads,
						hint,
						origin);
				} else if (Targeting::IsPortalSpell(primary)) {
					RE::NiPoint3 hit{};
                    const bool fracture = (a_branch==0 || branch.customTrigger.kind==TriggerKind::kImpact) &&
                        SpellForms::TuningFor(primary, 'P').variant == "TemporalFracture";
                    if (fracture && a_branch==0) hit=RiftFocus(player,false);
                    primaryOK = (!fracture || a_branch==0 || Triggers::LastHit(hit)) &&
                        Portal::Fire(player, primary, branch.projectiles, &payloads, fracture ? &hit : nullptr);
                    if (primaryOK && fracture) Audio::Play("d2_rfc_eject", hit, false);
				} else if (Targeting::IsFlailSpell(primary)) {
					primaryOK = Flail::Fire(player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsBloomSpell(primary)) {
					primaryOK = Bloom::Fire(player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsSawSpell(primary)) {
					primaryOK = Saw::Fire(player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsArcingBoltSpell(primary)) {
					primaryOK = ArcingBolt::Fire(
						player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsVoltspikeSpell(primary)) {
					primaryOK = Voltspike::Fire(
						player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsDeviceSpell(primary)) {
					primaryOK = Device::Fire(
						player, primary, branch.projectiles, &payloads, branch.recallAutomate);
				} else if (Targeting::IsBoostSpell(primary)) {
					primaryOK = Boost::Fire(player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsWardSpell(primary)) {
					primaryOK = Ward::Fire(player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsFlightSpell(primary)) {
					bool bindPellet = false;
					if (a_queueTriggers && a_branch == 0 && a_spell.branches.size() == 2) {
						const auto& follow = a_spell.branches[1];
						const auto& defs = Config::Get().Triggers();
						bindPellet = SpellForms::TraitsFor(primary).bindRiftPellet ||
                            (branch.crafted.empty() && follow.crafted.empty() &&
						    follow.triggerIndex >= 0 && static_cast<std::size_t>(follow.triggerIndex) < defs.size() &&
						    RiftDetonation::Recipe(branch.label, defs[follow.triggerIndex].displayName, follow.label));
					}
					if (bindPellet && SpellForms::TraitsFor(primary).bindRiftPellet) {
                        // Resolve this component on cast. There is no carrier shot
                        // and no deferred impact child to apply the effect twice.
                        primaryOK = DimRift::DetonateOwned(player,Passive::Mastery(player,SpellForms::TraitsFor(primary).passives));
                        a_queueTriggers = false;
                    } else {
                        primaryOK = Flight::Fire(player, primary, branch.projectiles, &payloads,
                            bindPellet ? &pellet : nullptr);
                    }
				} else if (Targeting::IsConductorStreamSpell(primary)) {
					primaryOK = ConductorStream::Fire(
						player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsFlameLanceSpell(primary)) {
					primaryOK = FlameLance::Fire(
						player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsWaveSpell(primary)) {
					primaryOK = Wave::Fire(player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsCloakSpell(primary)) {
					primaryOK = Cloak::Fire(player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsSlowTimeSpell(primary)) {
					primaryOK = SlowTime::Fire(player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsCellGSpell(primary)) {
					primaryOK = Gravity::Fire(player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsAirSpell(primary)) {
					primaryOK = Air::Fire(player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsSwaySpell(primary)) {
					primaryOK = Sway::Fire(player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsFloraSpell(primary)) {
					primaryOK = Flora::Fire(player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsHorrorSpell(primary)) {
					primaryOK = Horror::Fire(player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsAngelSpell(primary)) {
					primaryOK = Angel::Fire(player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsChaosBallSpell(primary)) {
					primaryOK = ChaosBalls::Fire(player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsTelekinesisSpell(primary)) {
					primaryOK = Telekinesis::Fire(player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsRatSwarmSpell(primary)) {
					primaryOK = RatSwarm::Fire(player, primary, branch.projectiles, &payloads);
				} else if (Targeting::IsImbueSpell(primary)) {
					primaryOK = Imbue::Fire(player, primary, branch.projectiles, &payloads);
				} else {
					REX::WARN(
						"[Spells] '{}' is tagged as a delivery but no module claims it.",
						primary->GetFullName());
				}
				if (a_branch != 0 && Amalgam::Count() > 0 && !Targeting::IsAmalgamSpell(primary)) {
					(void)Amalgam::Fire(player, primary, 0, &payloads);
				}
				if (!Targeting::IsHostOfChainsSpell(primary)) {
					HostOfChains::Hang(player, branch.projectiles, &payloads, branch.label);
				}
				if (!Targeting::IsShadowVortexSpell(primary)) {
					ShadowVortex::Hang(player, branch.projectiles, &payloads, branch.label);
				}
				if (!Targeting::IsElectricChargeSpell(primary)) {
					ElectricCharge::Hang(player, branch.projectiles, &payloads, branch.label);
				}
				if (!Targeting::IsNeedleShowerSpell(primary)) {
					NeedleShower::Hang(player, branch.projectiles, &payloads, branch.label);
				}
				if (!Targeting::IsMagneticTwisterSpell(primary)) {
					MagneticTwister::Hang(player, branch.projectiles, &payloads, branch.label);
				}
				if (!Targeting::IsShrinkwarpSpell(primary)) {
					Shrinkwarp::Hang(player, branch.projectiles, &payloads, branch.label);
				}
			} else if (!nova) {
				// Trigger-branch CastSpell shots spawn after this point, so the
				// queue has to be armed first. The root gun projectile
				// InitializeImpl's before Cast() -- that path uses the sticky
				// Arm from SyncLoadout / Cast, not the queue.
				if (!mouthShip && a_branch != 0 && !shot.Empty()) {
					LiveProjectile::Queue(shot, std::max(1u, branch.projectiles));
					LiveProjectile::SetVolley(std::max(1u, branch.projectiles));
				}
				// The trigger pull's own round is the bolt (Skyrim-style): the
				// spells land on whatever it hits. Self spells and trigger
				// branches (which have no round of their own) still apply directly.
				const bool selfCast = primary && (std::ranges::find(selfRecipes, primary) != selfRecipes.end() || Targeting::IsSelfSpell(primary) ||
					(a_branch == 0 && player == Essence::PlayerActor() &&
					 Behaviour::ResolveRoot(a_spell).kind == Behaviour::Kind::Self &&
					 !Targeting::IsSelfSpell(source.spells.front()) && local.empty()));
				// A rune the engine delivers itself (aimed / location, Â§35) flies
				// as its own projectile: no DLL bolt on top.
				const bool engineShot = !mouthShip && primary && (std::ranges::find(actorRecipes, primary) != actorRecipes.end() || SpellForms::EngineDelivered(primary));
                std::vector<RE::SpellItem*> boltSpells = branch.spells;
                std::vector<RE::SpellItem*> direct;
				if (!mouthShip && !selfCast && !engineShot && !boltSpells.empty()) {
                    boltSpells.erase(std::remove_if(boltSpells.begin() + 1, boltSpells.end(), [&](auto* s) {
                        if (std::ranges::find(actorRecipes, s) == actorRecipes.end()) return false;
                        direct.push_back(s);
                        return true;
                    }), boltSpells.end());
                }
                const auto volley = !selfCast && !engineShot
                    ? LiveProjectile::FireVolley(boltSpells, player, branch.projectiles, shot) : std::nullopt;
                const bool onBolt = volley ? *volley :
                    a_branch == 0 && !selfCast && !engineShot && LiveProjectile::CarryOnBolt(boltSpells, player);
                if (onBolt) {
                    for (auto* s : direct) {
                        if (const auto handled = LiveProjectile::CastWithTraits(player, s); handled) {
                            continue;
                        }
                        auto* target = Targeting::PickSpellTarget(player, s);
                        if (!target || !VmBridge::CastSpell(player, s, target))
                            REX::WARN("[Spells] secondary crafted actor-target spell failed to dispatch.");
                    }
                }
				if (onBolt) {
					primaryOK = true;
				}
				for (std::size_t i = 0; !onBolt && !volley && i < branch.spells.size(); ++i) {
					auto* spell = branch.spells[i];
					bool  ok = false;
					if (const auto handled = LiveProjectile::CastWithTraits(player, spell); handled) {
						ok = *handled;
					} else if (auto* target = i == 0 && selfCast ? player : Targeting::PickSpellTarget(player, spell)) {
                        ok = VmBridge::CastSpell(player, spell, target);
                        if (ok && target==player) LiveProjectile::CosmicSelf(player,spell);
					} else if (Config::Get().Verbose()) {
						REX::DEBUG("[Spells] no target in range for '{}'.", spell->GetFullName());
					}
					if (i == 0) {
						primaryOK = ok;
					} else if (!ok) {
						REX::WARN(
							"[Spells] secondary spell {} of {} failed to dispatch.",
							i + 1,
							branch.spells.size());
					}
				}
			}

			if (primaryOK) {
                if (a_branch==0) {
                    const auto traits=SpellForms::TraitsFor(primary);
                    if (!traits.knife && traits.tuning.variant!="SteelRain" && !traits.tuning.projectileImpact &&
                        Passive::Catch(Passive::Rank(player,traits.passives,Passive::KnifeJuggler)))
                        Essence::RefillActive(player,1.f);
                }
				applyCellEffects();
				// Only the root cast plays an actor cue. Triggered children and
				// payloads can fire in large groups on the same frame.
				if (a_branch == 0) {
					PlayCastCue(player, primary);
				}
				// These four authored shields use Flux cloak profiles. Retain their
				// aura, plus the timed ward on first activation. Exclude Shield Pierce.
				if (a_branch == 0 && player == Essence::PlayerActor() &&
					Behaviour::AuraOf(primary) == Behaviour::Aura::Cloak &&
					!std::ranges::any_of(local, [](auto* s) { return Behaviour::AuraOf(s) == Behaviour::Aura::Ward; })) {
					const char* id = primary->GetFormEditorID();
					const std::string_view name = id ? id : "";
					if (name == "Arc_Spell_FluxBloodShield" || name == "Arc_Spell_FluxIceShield" ||
						name == "Arc_Spell_FluxStoneShield" || name == "Arc_Spell_FluxWispShield") {
						Ward::OpenShieldWindow(player, primary, branch.projectiles);
					}
				}
				for (auto* s : local) {
					switch (Behaviour::AuraOf(s)) {
					case Behaviour::Aura::Ward:
						if (Behaviour::AuraOf(primary) != Behaviour::Aura::Ward)
							(void)Ward::Fire(player, s, branch.projectiles);
						break;
					case Behaviour::Aura::Cloak:
						if (Behaviour::AuraOf(primary) != Behaviour::Aura::Cloak)
							(void)Cloak::Fire(player, s, branch.projectiles);
						break;
					default:
                        if (VmBridge::CastSpell(player,s,player)) LiveProjectile::CosmicSelf(player,s);
					}
				}
			}
			Construct::RememberPayload(0.0f, 1);

			if (!a_queueTriggers || (mouthShip && !primaryOK)) {
				return primaryOK;
			}

			for (const auto child : branch.children) {
				if (child >= a_spell.branches.size()) {
					continue;
				}
				const auto& next = a_spell.branches[child];
                const auto trigIndex = next.triggerIndex;
                const bool bespoke = next.customTrigger.kind != TriggerKind::kNone;
                if (!bespoke && (trigIndex < 0 || static_cast<std::size_t>(trigIndex) >= Config::Get().Triggers().size())) continue;
                const auto& trig = bespoke ? next.customTrigger : Config::Get().Triggers()[static_cast<std::size_t>(trigIndex)];

                // Spawn fires in the same breath as the parent -- Rolling Stone
				// and Spiraling Rage both trigger the moment the spell exists,
				// not a frame later.
				if (trig.kind == TriggerKind::kOnCast) {
					(void)FireBranch(a_spell, child, a_caster, a_queueTriggers, mouthShip);
					continue;
				}

				Pending pending;
                pending.mouthShip=mouthShip;
                if(mouthShip) pending.mouthBody=a_caster->GetFormID();
				if (bespoke && trig.kind == TriggerKind::kImpact && !original.crafted.empty() &&
				    original.crafted.front().delivery == "aimed") {
					if (!primaryOK) continue;
					pending.projectileRecipe = original.crafted.front().recipe;
					pending.shooter = player->GetFormID();
					pending.flightLeft = 15.f;  // 60 m at the minimum 5 m/s, plus launch delay.
				}
				pending.spell = a_spell;
				pending.branch = child;
				pending.kind = trig.kind;
				if (trig.kind == TriggerKind::kImpact && child == 1) pending.pellet = pellet;
				pending.remaining = trig.delaySeconds;
				pending.interval = trig.delaySeconds;
				pending.threshold = trig.threshold;
				pending.repeatsLeft = (trig.kind == TriggerKind::kPeriodic ||
				                       trig.kind == TriggerKind::kOnDistance)
					? std::max(1u, trig.repeats)
					: 1u;
				if (trig.kind == TriggerKind::kOnDistance && pending.threshold <= 0.0f) {
					pending.threshold = 900.0f;
				}
				if (trig.kind == TriggerKind::kOnTension && pending.threshold <= 0.0f) {
					pending.threshold = 700.0f;
				}
				if (trig.kind == TriggerKind::kOnSpeed && pending.threshold <= 0.0f) {
					pending.threshold = 900.0f;
				}
				if (trig.kind == TriggerKind::kOnMass && pending.threshold <= 0.0f) {
					pending.threshold = 120.0f;
				}
				if (trig.kind == TriggerKind::kOnPotential && pending.threshold <= 0.0f) {
					pending.threshold = 400.0f;
				}
				if (trig.kind == TriggerKind::kOnDurability && pending.threshold <= 0.0f) {
					pending.threshold = 0.35f;
				}
				pending.wasBelow =
					(trig.kind == TriggerKind::kOnLowEssence &&
					 (mouthShip ? ShipFraction(mouthShip) : Essence::Percent(Essence::PlayerActor())) < trig.threshold) ||
					(trig.kind == TriggerKind::kOnDurability &&
					 Construct::WeakestFraction() < pending.threshold);
				g_pending.push_back(std::move(pending));

				if (Config::Get().Verbose()) {
					REX::DEBUG(
						"[Spells] queued branch {} on trigger '{}'.",
						child,
						trig.displayName);
				}
			}

			return primaryOK;
		}

		// Familiar Relay without a Robo-Kitten: the nearest tamed spell-caster
		// on the player's side (a Xeno Master slot companion or any follower the
		// [Casters] map knows: species keyword, NPC or race EditorID,
		// Arc_XenoCaster, a given loadout) within 40 m carries the branch.
		RE::Actor* TamedRelay()
		{
			auto* player = Essence::PlayerActor();
			if (!player) {
				return nullptr;
			}
			constexpr float kRelayRange = 40.0f;
			RE::Actor*      best = nullptr;
			float           bestD = kRelayRange;
			for (auto* a : Targeting::ActorsNearPoint(player, player->GetPosition(), kRelayRange, player)) {
				if (!a || a->IsDead() || !a->boolBits.all(RE::Actor::BOOL_BITS::kPlayerTeammate) ||
					!Casters::IsCaster(a)) {
					continue;
				}
				const float d = a->GetPosition().GetDistance(player->GetPosition());
				if (d < bestD) {
					bestD = d;
					best = a;
				}
			}
			return best;
		}

		bool FireBranch(const Grid::CompiledSpell& a_spell, std::size_t a_branch)
		{
			// Familiar Pounce: the kitten carries this branch's charge and discharges it on its strike (the player paid).
			if (a_branch < a_spell.branches.size() && a_spell.branches[a_branch].familiarPounce) {
				const Grid::CompiledSpell spell = a_spell;   // the kitten fires it later, from its own tick
				const std::size_t         branch = a_branch;
				if (RoboKitten::HoldCharge([spell, branch](RE::Actor* a_kitten) {
						return FireBranch(spell, branch, a_kitten, true);
					})) {
					return true;
				}
			}
			// Familiar Relay: this branch leaves from the Robo-Kitten at its own target (the player still paid).
			if (a_branch < a_spell.branches.size() && a_spell.branches[a_branch].familiarCarrier) {
				if (auto* kitten = RoboKitten::RelayCaster()) {
					return FireBranch(a_spell, a_branch, kitten, true);
				}
				if (auto* tame = TamedRelay()) {
					static std::uint32_t logged = 0;
					if (logged++ < 5) {
						REX::INFO("[Spells] Familiar Relay: tamed caster {:08X} carries the branch.", tame->GetFormID());
					}
					return FireBranch(a_spell, a_branch, tame, true);
				}
				static float noticeAt = -100.0f;
				const float  now = static_cast<float>(std::clock()) / CLOCKS_PER_SEC;
				if (now - noticeAt > 10.0f) {
					noticeAt = now;
					VmBridge::NotifyHud("Familiar Relay: no familiar in range; casting from the Conduit.");
				}
			}
			return FireBranch(a_spell, a_branch, Essence::PlayerActor(), true);
		}
        bool FirePending(const Pending& pending,RE::Actor* caster=nullptr){
            if(!pending.mouthShip) return caster ? FireBranch(pending.spell,pending.branch,caster,true)
                                                 : FireBranch(pending.spell,pending.branch);
            auto* body=RE::TESForm::LookupByID<RE::Actor>(pending.mouthBody);
            RE::NiPoint3 origin,axis;
            if(!body || body->IsDead() || body->IsDisabled() || !Muzzle::Mouth(body,origin,axis)) return false;
            return FireBranch(pending.spell,pending.branch,body,true,pending.mouthShip);
        }
	}

	void EnsureStarter()
	{
		if (DockDefaultSpell()) Grid::ClearDirty();
	}

	void Init()
	{
		Discovery::Scan();
		// Append after discovered modifiers to preserve saved indices.
		for (const auto* name : {"Thornbear Split Quills","Thornbear Barbed Hide","Thornbear Stampede"}) {
			ModifierDef rune;
			rune.displayName = name;
			rune.capacity = 55.f;
			rune.rank = RuneRank::kRare;
			Config::Get().AppendModifier(std::move(rune));
		}
		Grid::ResolveRunes();
		// 5x5 gives room for a root plus a few trigger branches without the
		// flow walk ever getting expensive. Both loadouts get one; what limits
		// a spell is capacity, not floor space.
		Grid::Reset(5, 5);
		Conduit::Resolve();
		DualCast::Init();
		// Publish the live root before Papyrus reads gridCells and loadout.
		// Leave the secondary bank free for an explicit fusion partner.
		EnsureStarter();
		Overheat::Clear();
		ClearPending();

		REX::INFO(
			"[Spells] Conduit {} -- {:.0f} capacity, {:.0f} fused{}.",
			Conduit::RankName(),
			Conduit::Capacity(),
			Conduit::FusionCapacity(),
			Conduit::FusionUnlocked() ? "" : " (fusion locked at this rank)");
	}

	float CurrentCost()
	{
		return Essence::SpellCost(Essence::PlayerActor(), WeaponRunes::Compile().totalCost);
	}

	std::string Describe()
	{
		return Grid::Describe();
	}

	bool CanCast()
	{
		if (Overheat::ShutDown()) {
			return false;
		}
		if (IntervalBlocked()) {
			return false;
		}
		if (SpellPages::CastBlocked()) {
			return false;
		}
		const auto compiled = WeaponRunes::Compile();
		if (!compiled.valid) {
			return false;
		}
		if (Config::Get().EnforceCapacity() && compiled.capacity > WeaponRunes::Capacity()) {
			return false;
		}
		// Only the root branch is paid for up front; trigger branches are
		// already folded into totalCost, so the whole chain is paid at cast time.
		const float cost = compiled.totalCost * std::max(0.0f, compiled.essenceMultiplier);
		return Essence::CanAfford(Essence::PlayerActor(),
			Essence::SpellCost(Essence::PlayerActor(), Essence::ApplyCellAssist(cost) * SpellPages::EssenceMul()));
	}

    void CancelMouth(){
        Mouth::pull={};
        Mouth::snapshot={};
    }

    bool CastMouth(RE::Actor* body,RE::TESObjectREFR* ship,float dt,bool pressed,bool down)
    {
        using namespace Mouth;
        if(!pressed && !pull.active) return false;
        RE::NiPoint3 origin,axis;
        if(!body || !ship || !Muzzle::Mouth(body,origin,axis)){CancelMouth();return false;}
        const auto& cfg=Config::Get();
        Action action;
        if(pressed){
            CancelMouth();
            snapshot=Grid::Compile();
            if(!snapshot.valid || snapshot.branches.empty()){
                VmBridge::NotifyHud("Choose a valid spell in SpellGrid.");
                return false;
            }
            rule=Behaviour::ResolveRoot(snapshot);
            using K=Behaviour::Kind;
            const auto mode=rule.kind==K::Channel ? Mode::Channel : rule.kind==K::Charge ? Mode::Charge :
                rule.kind==K::Place ? Mode::Place : Mode::Tap;
            action=pull.start(body->GetFormID(),ship->GetFormID(),Grid::ActiveBank(),mode);
            markerDelay=0;
        }else{
            action=pull.update(body->GetFormID(),ship->GetFormID(),Grid::ActiveBank(),down,dt,cfg.PlaceAimTimeout());
        }
        if(action==Action::Cancel){CancelMouth();return false;}
        RE::NiPoint3 point;
        const auto strength=pull.power(rule.fullSeconds,rule.minPower);
        markerDelay-=dt;
        if(pull.mode==Mode::Place){
            if(action==Action::Aim && markerDelay>0) return false;
            markerDelay=cfg.PlaceAimMarkerInterval();
            const auto end=origin+axis*cfg.PlaceAimRange();
            const auto hit=WorldRay::CastFor(body,origin,end);
            point=hit.hit ? hit.point : end;
            if(!ship->IsInSpace(true)){
                const auto floor=WorldRay::CastFor(body,point+RE::NiPoint3{0,0,.3f},point-RE::NiPoint3{0,0,50});
                if(!floor.hit){
                    if(action==Action::Fire) VmBridge::NotifyHud("No surface in reach. Aim the mouth lower.");
                    return false;
                }
                point=floor.point;
            }
            if(action==Action::Aim){
                VisualFx::OverlayBurst(point+RE::NiPoint3{0,0,.05f},Construct::LastMaterial(),cfg.PlaceAimMarkerScale());
                return false;
            }
        }
        if(action!=Action::Fire){
            if(pull.mode==Mode::Charge && markerDelay<=0){
                VisualFx::OverlayBurst(origin,Construct::LastMaterial(),.15f+.5f*strength);
                markerDelay=.12f;
            }
            return false;
        }
        auto spell=std::move(snapshot);
        const auto av=ShipAV::Find(SWP::Animal::essenceName);
        if(!av){CancelMouth();return false;}
        const float cost=spell.totalCost*spell.essenceMultiplier;
        const float available=ShipAV::Get(ship,av);
        const auto result=SWP::Animal::cast(available,cost,
            [&](float n){return ShipAV::Damage(ship,av,n);},
            [&]{
                Dispatch scope(strength,pull.mode==Mode::Place ? &point : nullptr);
                return FireBranch(spell,0,body,true,ship->GetFormID());
            },
            [&](float n){ShipAV::Restore(ship,av,n);});
        if(result!=SWP::Animal::CastResult::fired) CancelMouth();
        if(result==SWP::Animal::CastResult::insufficient){
            VmBridge::NotifyHud(std::format("Ship essence {:.0f} / {:.0f} required",available,cost).c_str());
            return false;
        }
        if(result==SWP::Animal::CastResult::refused){
            VmBridge::NotifyHud("Mouth cast failed. Ship essence retained.");
            return false;
        }
        VmBridge::NotifyHud(std::format("Grid {}   Ship essence {:.0f} / {:.0f}",Grid::ActiveBank()+1,
            ShipAV::Get(ship,av),SWP::Animal::essenceMax).c_str());
        return true;
    }

	bool Cast()
	{
		const auto& cfg = Config::Get();

		// A tripped Conduit refuses everything until it has cooled. Checked
		// first so an overheated weapon costs neither essence nor a compile.
		if (Overheat::ShutDown()) {
			Refused(std::format("Conduit overheated ({:.0f} heat), cooling to {:.0f}",
				Overheat::Heat(), cfg.MaxHeat() * cfg.RestartFraction()));
			return false;
		}

		if (IntervalBlocked()) {
			Refused("pulled again inside the minimum cast interval");
			return false;
		}
		if (SpellPages::CastBlocked()) {
			Refused("oxygen blackout");
			return false;
		}
		const auto assigned = WeaponRunes::Profile();
        if (!assigned && !Grid::Compile().valid) {
            const auto root = Grid::GetCellBank(Grid::ActiveBank(), 1, 0);
            if (root.recipe.empty()) (void)DockDefaultSpell();
        }
        const auto compile = [&](bool fuse) {
            return assigned ? WeaponRunes::Compile(*assigned, fuse) :
                (fuse ? DualCast::Mutate() : Grid::Compile());
        };

		// Fusion is asked for by holding the modifier. A request the hardware
		// or the loadouts cannot honour degrades to a plain cast rather than
		// wasting the trigger pull -- but it says so, because silently firing
		// something other than what was asked for is worse than refusing.
		const auto weaponBudget = WeaponRunes::Capacity();
        bool fused = (DualCast::FusionRequested() || (!WeaponRunes::IsLeft() && ChargeMode::LatchedFusion())) &&
            weaponBudget >= cfg.CapacityForRank(cfg.MinFusionRank());
        auto compiled = compile(fused);

        if (fused && !compiled.valid && compiled.invalidRecipe) {
            Refused(std::format("Cannot fuse: {}", compiled.error));
            return false;
        }
		if (fused && !compiled.valid) {
			if (cfg.Verbose()) {
				REX::DEBUG("[Spells] cannot fuse ({}); casting the live loadout.", compiled.error);
			}
			fused = false;
			compiled = compile(false);
		}

		if (!compiled.valid) {
			Refused(std::format("grid does not compile: {}", compiled.error));
			return false;
		}

		// The native mirrored left fire is a tap. Until it has its own hold
        // and placement state, charge runes fire at minimum power and channel/
        // place runes refuse rather than consuming the right-hand aim state.
        if (WeaponRunes::IsLeft()) {
            const auto rule = Behaviour::ResolveRoot(compiled);
            if (rule.kind == Behaviour::Kind::Channel || rule.kind == Behaviour::Kind::Place) {
                Refused("Left-hand channel and placement controls are not supported yet");
                return false;
            }
            if (rule.kind == Behaviour::Kind::Charge) WeaponRunes::SetLeftPower(rule.minPower);
        }

        // Reaction runes intentionally have no direct cast. Do not bill a
		// failed root, but preserve the grenade's own delayed detonation path.
		if (!compiled.branches.empty()) {
			const auto& runes = compiled.branches.front().spells;
			if (!runes.empty() && Targeting::IsTriggerSpell(runes.front()) &&
				!std::ranges::any_of(runes, [](auto* s) {
					return s && s->HasKeywordString(Targeting::kLobbingGrenadeKeyword);
				}) && !LobbingGrenade::ShouldContainer(runes.front())) {
				Refused("Reaction rune needs a trigger branch or a dual-cast delivery");
				return false;
			}
		}

		// Seat OMOD / [PartMods] overlays before essence or heat so a chamber
		// refuse never bills the caster. Papyrus stays out of this path.
		Parts::Adapt(compiled);
		if (!compiled.valid) {
			Refused(std::format("weapon parts refused the cast: {}", compiled.error));
			return false;
		}

		if (!fused && DualCast::FusionDenied()) {
			static std::chrono::steady_clock::time_point nextNotice{};
			const auto now = std::chrono::steady_clock::now();
			if (now >= nextNotice) {
				nextNotice = now + std::chrono::seconds(2);
				const auto notice = std::format("Fusion requires Conduit rank {}.", cfg.MinFusionRank());
				VmBridge::NotifyHud(notice.c_str());
				if (cfg.Verbose()) {
					REX::DEBUG("[Spells] {}", notice);
				}
			}
		}

		auto* player = Essence::PlayerActor();
		if (!player) {
			return false;
		}

		// Capacity is a hardware limit, so it is checked even unfused: a
		// Single loadouts use the rank limit. The fusion budget is a reference
		// for load-based costs.
		const float budget = fused ? weaponBudget * cfg.FusionCapacityBonus() : weaponBudget;
		if (!fused && cfg.EnforceCapacity() && compiled.capacity > budget) {
			REX::WARN(
				"[Spells] loadout needs {:.0f} capacity; {} holds {:.0f}.",
				compiled.capacity,
				Conduit::RankName(),
				budget);
			return false;
		}

		// Drawback runes make a cast dearer, and fusion is charged per capacity
		// point on top -- forcing two patterns through one array wastes essence
		// as heat, so the surcharge scales with how much was forced.
		float cost = compiled.totalCost * std::max(0.0f, compiled.essenceMultiplier);
		if (fused) {
			cost += compiled.capacity * cfg.FusionEssencePerCapacity();
		}
		cost = Essence::ApplyCellAssist(cost);
		cost *= SpellPages::EssenceMul();
		cost = Essence::SpellCost(player, cost);

		// Fusion also burns extra fuse cells on top of the engine's one per
		// shot. Checked before essence so a refused fusion costs nothing.
		const std::uint32_t fusionCells = fused ? cfg.FusionAmmoCost() : 0u;
		if (fusionCells > 0 && Essence::CellCount(player) < fusionCells) {
			Refused(std::format("fusion needs {} extra fuse cells, have {}", fusionCells, Essence::CellCount(player)));
			return false;
		}

		// Gate before spending so a refused cast never costs essence.
		const float beforeSpend = Essence::Get(player);
		const bool astral = !compiled.branches.empty() && !compiled.branches.front().crafted.empty() &&
			compiled.branches.front().crafted.front().delivery=="astral";
		if (astral) {
			const auto& root = compiled.branches.front();
			if (root.projectiles!=1 || root.crafted.size()!=(fused ? 2u : 1u) ||
				root.familiarCarrier || root.familiarPounce || compiled.branches.size()!=1) {
				Refused("Astral Fire needs a single launch without a relay or extra projectiles");
				return false;
			}
		}
		if (!(astral ? Essence::CanAfford(player,cost) : Essence::SpendOrOvercast(player, cost))) {
			Refused(std::format("not enough essence for '{}': need {:.1f}, have {:.1f}",
				Grid::Describe(compiled), cost, Essence::Get(player)));
			return false;
		}
		const float paid = astral ? 0.f : std::max(0.f, beforeSpend - Essence::Get(player));
		if (!astral) Essence::SpendCells(player, fusionCells);
		bool committed = false;
		const auto commitAstral = [&]() {
			if (committed || (fusionCells && Essence::CellCount(player)<fusionCells)) return false;
			committed = true;
			const float before = Essence::Get(player);
			if (!Essence::SpendOrOvercast(player,cost)) return false;
			if (Essence::SpendCells(player,fusionCells)) return true;
			Essence::Set(player,before);
			return false;
		};
		MarkAttempt();

		// Heat is charged for the attempt, not the result: the array was driven
		// either way. A misfire is billed before the spell is even dispatched,
		// which is what makes running near the capacity limit a real gamble
		// rather than a free reroll.
		const float load = budget > 0.0f ? compiled.capacity / budget : 0.0f;
		Overheat::Add(compiled.capacity, compiled.heatMultiplier, fused);
		// Extra mechanical heat ticks (Pulse / Echo Helix) â€” not a second weave.
		for (std::uint32_t tick = 0; tick < Parts::ExtraHeatTicks(); ++tick) {
			Overheat::Add(compiled.capacity, 1.0f, false);
		}

		float wildExtra = 0.0f;
		float hydraExtra = 0.0f;
		float clusterBombExtra = 0.0f;
		float piercingExtra = 0.0f;
		float forkingExtra = 0.0f;
		float splitterExtra = 0.0f;
		float devouringChaosExtra = 0.0f;
		float gravityMatrixExtra = 0.0f;
		float energyLeachExtra = 0.0f;
		float stormExtra = 0.0f;
		float groundburstExtra = 0.0f;
		float shadowphaseExtra = 0.0f;
		float seekingExtra = 0.0f;
		float grenadeExtra = 0.0f;
		float spirallyExtra = 0.0f;
		float twiningExtra = 0.0f;
		float shadowVortexExtra = 0.0f;
		float electricChargeExtra = 0.0f;
		float needleShowerExtra = 0.0f;
		float magneticTwisterExtra = 0.0f;
		float shrinkwarpExtra = 0.0f;
		for (const auto& branch : compiled.branches) {
			wildExtra = std::max(wildExtra, Wildmagic::ExtraInstabilityFor(branch.spells));
			hydraExtra = std::max(hydraExtra, Hydra::ExtraInstabilityFor(branch.spells));
			clusterBombExtra = std::max(
				clusterBombExtra,
				ClusterBomb::ExtraInstabilityFor(branch.spells));
			piercingExtra = std::max(
				piercingExtra,
				Piercing::ExtraInstabilityFor(branch.spells));
			forkingExtra = std::max(
				forkingExtra,
				Forking::ExtraInstabilityFor(branch.spells));
			splitterExtra = std::max(
				splitterExtra,
				Splitter::ExtraInstabilityFor(branch.spells));
			devouringChaosExtra = std::max(
				devouringChaosExtra,
				DevouringChaos::ExtraInstabilityFor(branch.spells));
			gravityMatrixExtra = std::max(
				gravityMatrixExtra,
				GravityMatrix::ExtraInstabilityFor(branch.spells));
			energyLeachExtra = std::max(
				energyLeachExtra,
				EnergyLeach::ExtraInstabilityFor(branch.spells));
			stormExtra = std::max(
				stormExtra,
				Storm::ExtraInstabilityFor(branch.spells));
			groundburstExtra = std::max(
				groundburstExtra,
				Groundburst::ExtraInstabilityFor(branch.spells));
			shadowphaseExtra = std::max(
				shadowphaseExtra,
				Shadowphase::ExtraInstabilityFor(branch.spells));
			seekingExtra = std::max(
				seekingExtra,
				Seeking::ExtraInstabilityFor(branch.spells));
			grenadeExtra = std::max(
				grenadeExtra,
				LobbingGrenade::ExtraInstabilityFor(branch.spells));
			spirallyExtra = std::max(
				spirallyExtra,
				Spirally::ExtraInstabilityFor(branch.spells));
			twiningExtra = std::max(
				twiningExtra,
				Twining::ExtraInstabilityFor(branch.spells));
			shadowVortexExtra = std::max(
				shadowVortexExtra,
				ShadowVortex::ExtraInstabilityFor(branch.spells));
			electricChargeExtra = std::max(
				electricChargeExtra,
				ElectricCharge::ExtraInstabilityFor(branch.spells));
			needleShowerExtra = std::max(
				needleShowerExtra,
				NeedleShower::ExtraInstabilityFor(branch.spells));
			magneticTwisterExtra = std::max(
				magneticTwisterExtra,
				MagneticTwister::ExtraInstabilityFor(branch.spells));
			shrinkwarpExtra = std::max(
				shrinkwarpExtra,
				Shrinkwarp::ExtraInstabilityFor(branch.spells));
		}
		shadowVortexExtra = std::max(shadowVortexExtra, ShadowVortex::ExtraInstability());
		electricChargeExtra = std::max(electricChargeExtra, ElectricCharge::ExtraInstability());
		needleShowerExtra = std::max(needleShowerExtra, NeedleShower::ExtraInstability());
		magneticTwisterExtra = std::max(magneticTwisterExtra, MagneticTwister::ExtraInstability());
		shrinkwarpExtra = std::max(shrinkwarpExtra, Shrinkwarp::ExtraInstability());
		shadowphaseExtra = std::max(shadowphaseExtra, Shadowphase::ExtraInstability());
		const float novaExtra = Nova::ExtraInstabilityFor(compiled);
		const float breathExtra = SpellPages::ExtraInstability();
		if (Overheat::Misfires(
				load,
				compiled.instability + wildExtra + hydraExtra + clusterBombExtra + piercingExtra +
					forkingExtra + splitterExtra + devouringChaosExtra + gravityMatrixExtra + energyLeachExtra + stormExtra + groundburstExtra + shadowphaseExtra + seekingExtra + grenadeExtra + spirallyExtra + twiningExtra + shadowVortexExtra + electricChargeExtra + needleShowerExtra + magneticTwisterExtra + shrinkwarpExtra + novaExtra +
					breathExtra)) {
			// The essence is gone and the heat is in. Nothing is refunded,
			// because that is the risk the drawback runes were paying for.
			if (astral) (void)commitAstral();
			REX::INFO("[Spells] '{}' destabilised and misfired.", Grid::Describe(compiled));
			return false;
		}

		LiveProjectile::ClearQueue();
		if (!compiled.branches.empty()) {
			LiveProjectile::Arm(compiled.branches[0].shot);
		}
		FusionLook::Arm(compiled, fused);
		PrimingResidue::Arm(compiled, fused, Essence::PlayerActor());

		const auto pendingBefore = g_pending.size();
        const bool dispatched = [&]() {
			if (astral) return FireBranch(compiled,0,player,true,0,commitAstral);
			PendingEssence::Scope payment(paid);
			return FireBranch(compiled, 0);
		}();
		if (!dispatched) {
			// Nothing happened, so refund rather than charge for a no-op, and
			// drop the branches that root queued.
			if (!astral) Essence::Set(player, Essence::Get(player) + paid);
			if (g_pending.size() > pendingBefore) g_pending.resize(pendingBefore);
            REX::WARN("[Spells] dispatch failed for '{}'; essence refunded.", Grid::Describe(compiled));
			return false;
		}

		if (cfg.Verbose()) {
			REX::DEBUG(
				"[Spells] {} '{}' at {:.0f}/{:.0f} capacity, heat {:.0f}.",
				fused ? "fused" : "cast",
				Grid::Describe(compiled),
				compiled.capacity,
				budget,
				Overheat::Heat());
		}

		{
			using Pattern = ConduitVisuals::Pattern;
			const auto inputKind = Behaviour::ResolveRoot(compiled).kind;
			auto pattern = inputKind == Behaviour::Kind::Channel ? Pattern::Channel :
				inputKind == Behaviour::Kind::Place ? Pattern::Place :
				inputKind == Behaviour::Kind::Self ?
				Pattern::Self : Pattern::Outward;
			std::string partner;
			if (fused) {
				const auto other = assigned ? Grid::CompileLayoutBank(*assigned, assigned->storedBank) : Grid::CompileBank(DualCast::Stored());
				if (other.valid && !other.branches.empty()) partner = other.branches.front().school;
			}
			std::string_view mat{};
			std::string_view school{};
			if (!compiled.branches.empty()) {
				mat = compiled.branches.front().material;
				school = compiled.branches.front().school;
				for (auto* s : compiled.branches.front().spells) {
					const auto aura = Behaviour::AuraOf(s);
					if (aura == Behaviour::Aura::None) continue;
					pattern = aura == Behaviour::Aura::Ward ? Pattern::Ward : Pattern::Cloak;
					break;
				}
			}
			if (!compiled.branches.empty() && !compiled.branches.front().spells.empty() &&
				pattern != Pattern::Ward && pattern != Pattern::Cloak)
				pattern = ConduitVisuals::SummonPattern(compiled.branches.front().spells.front(), pattern);
			ConduitVisuals::Pulse(std::clamp(load, 0.2f, 1.0f) * ChargeMode::CastPower(),
				mat, school, pattern, partner, fused);
		}
		return true;
	}

	bool Cast(RE::Actor* a_caster)
	{
		if (!a_caster) {
			return false;
		}
		if (a_caster->boolFlags.all(RE::Actor::BOOL_FLAGS::kCastingDisabled)) return false;
		if (a_caster == Essence::PlayerActor()) {
			return Cast();
		}

		const auto& cfg = Config::Get();
		auto        compiled = Casters::Compile(a_caster);
		if (!compiled.valid) {
			if (cfg.Verbose()) {
				REX::DEBUG("[Spells] NPC cannot cast: {}", compiled.error);
			}
			return false;
		}

		const float budget = Conduit::Capacity(a_caster);
		if (cfg.EnforceCapacity() && compiled.capacity > budget) {
			if (cfg.Verbose()) {
				REX::DEBUG(
					"[Spells] NPC loadout needs {:.0f} capacity; holds {:.0f}.",
					compiled.capacity,
					budget);
			}
			return false;
		}

		float cost = compiled.totalCost * std::max(0.0f, compiled.essenceMultiplier);
		cost = Essence::SpellCost(a_caster, Essence::ApplyCellAssist(cost));
		if (!Essence::Spend(a_caster, cost)) {
			return false;
		}

		if (!compiled.branches.empty()) {
			LiveProjectile::Arm(compiled.branches[0].shot);
		}

		const bool ok = FireBranch(compiled, 0, a_caster, false);
		LiveProjectile::SyncLoadout();
		if (!ok) {
			Essence::Set(a_caster, Essence::Get(a_caster) + cost);
			return false;
		}
		return true;
	}

	void Update(float a_seconds)
	{
		// Always drain this frame's flight, even with nothing waiting. Bloom
		// and flail keep adding while their bodies are in the air; leaving that
		// sitting would dump a whole previous cast into the next AfterRange.
		const float flew = Bloom::ConsumeTravel() + Flail::ConsumeTravel() +
		                   Flight::ConsumeTravel() + Horror::ConsumeTravel() +
		                   Angel::ConsumeTravel() + Telekinesis::ConsumeTravel() +
		                   Device::ConsumeTravel() + Saw::ConsumeTravel() +
		                   ChaosBalls::ConsumeTravel() + LightningOrb::ConsumeTravel() +
		                   ElectricOrb::ConsumeTravel() +
		                   Meteorite::ConsumeTravel() + SpiralCold::ConsumeTravel() +
		                   Orbit::ConsumeTravel() + DimRift::ConsumeTravel() +
		                   Liquid::ConsumeTravel() + MagmaOrb::ConsumeTravel() + AnchorSwing::ConsumeTravel() +
		                   SurfaceRide::ConsumeTravel();

		if (g_pending.empty()) {
			return;
		}

		// FireBranch appends to g_pending, so iterate over a snapshot and rebuild
		// the queue rather than invalidating iterators mid-walk.
		auto due = std::move(g_pending);
		g_pending.clear();

		const float essence = Essence::Percent(Essence::PlayerActor());
		// Instant spells have no flying parent. Approximate travel so a
		// distance trigger on Emberlance still means "after it would have
		// reached that far" rather than never firing.
		constexpr float kVirtualSpeed = 1400.0f;
		const bool      airborne =
			Bloom::Count() > 0 || Flail::Count() > 0 || Flight::Count() > 0 ||
			Horror::Count() > 0 || Angel::Count() > 0 || Telekinesis::Count() > 0 ||
			Device::Count() > 0 || ChaosBalls::Count() > 0 || LightningOrb::Count() > 0 ||
			ElectricOrb::Count() > 0 ||
			MiniTwister::Count() > 0 ||
			BurgeoningGrowth::Count() > 0 ||
			HostOfChains::Count() > 0 ||
			Meteorite::Count() > 0 || SpiralCold::Count() > 0 || Orbit::Count() > 0 ||
			NeedleShower::Count() > 0 ||
			MagneticTwister::Count() > 0 ||
			Shrinkwarp::Count() > 0 ||
			DimRift::Count() > 0 ||
			// Bodies that also report their flight above. Modules that count
			// bodies but report no travel (fields, imbues, breath) stay out:
			// counting them would pin distance triggers at zero travel.
			Saw::Count() > 0 || MagmaOrb::Count() > 0 || AnchorSwing::Count() > 0 ||
			SurfaceRide::Count() > 0;
		const float tickTravel = airborne ? flew : (kVirtualSpeed * a_seconds);

		for (auto& pending : due) {
			if (pending.pellet.id && (pending.pellet.lifetime -= a_seconds) <= 0.0f) continue;
			if (pending.shooter && (pending.flightLeft -= a_seconds) <= 0.f) continue;
			switch (pending.kind) {
			case TriggerKind::kDelay:
				pending.remaining -= a_seconds;
				if (pending.remaining > 0.0f) {
					g_pending.push_back(std::move(pending));
					continue;
				}
				(void)FirePending(pending);
				continue;

			case TriggerKind::kPeriodic:
				pending.remaining -= a_seconds;
				if (pending.remaining > 0.0f) {
					g_pending.push_back(std::move(pending));
					continue;
				}
				(void)FirePending(pending);
				// Requeue until the repeat count is spent.
				if (pending.repeatsLeft > 1) {
					--pending.repeatsLeft;
					pending.remaining = pending.interval;
					g_pending.push_back(std::move(pending));
				}
				continue;

			case TriggerKind::kOnDistance:
				pending.travelled += tickTravel;
				if (pending.travelled < pending.threshold) {
					g_pending.push_back(std::move(pending));
					continue;
				}
				(void)FirePending(pending);
				if (pending.repeatsLeft > 1) {
					--pending.repeatsLeft;
					pending.travelled -= pending.threshold;
					g_pending.push_back(std::move(pending));
				}
				continue;

			case TriggerKind::kOnTension:
			case TriggerKind::kOnSpeed:
			case TriggerKind::kOnMass:
			case TriggerKind::kOnPotential: {
				float peak = 0.0f;
				switch (pending.kind) {
				case TriggerKind::kOnTension:
					peak = Triggers::PeakTension();
					break;
				case TriggerKind::kOnSpeed:
					peak = Triggers::PeakSpeed();
					break;
				case TriggerKind::kOnMass:
					peak = Triggers::PeakMass();
					break;
				default:
					peak = Triggers::PeakPotential();
					break;
				}
				const bool met = peak >= pending.threshold;
				// Rising edge, same as low-essence: a long reel at full
				// stretch must not fire the branch every frame.
				if (met && !pending.wasBelow) {
					(void)FirePending(pending);
					if (pending.repeatsLeft > 1) {
						--pending.repeatsLeft;
						pending.wasBelow = true;
						g_pending.push_back(std::move(pending));
					}
					continue;
				}
				pending.wasBelow = met;
				g_pending.push_back(std::move(pending));
				continue;
			}

			case TriggerKind::kOnLowEssence:
			case TriggerKind::kOnDurability: {
				const bool below = pending.kind == TriggerKind::kOnDurability
					? Construct::WeakestFraction() < pending.threshold
					: (pending.mouthShip ? ShipFraction(pending.mouthShip) : essence) < pending.threshold;
				// Edge-triggered: only the crossing fires, so a long stretch at
				// low essence does not spam the branch every tick.
				if (below && !pending.wasBelow) {
					(void)FirePending(pending);
					continue;
				}
				pending.wasBelow = below;
				g_pending.push_back(std::move(pending));
				continue;
			}

			default:
				// Event-driven kinds wait for Notify().
				g_pending.push_back(std::move(pending));
				continue;
			}
		}
	}

	// A crossing, a damage tick or an unrelated impact cannot detonate a pair.
	// Erase before dispatch so a piercing pellet can only pay and fire once.
	bool NotifyPellet(std::uint64_t ticket, RE::Actor* caster)
	{
		if (!ticket || !caster) return false;
		auto it = std::find_if(g_pending.begin(), g_pending.end(),
		    [ticket](const Pending& p) { return p.pellet.id == ticket; });
		if (it == g_pending.end()) return false;
		auto pending = std::move(*it);
		g_pending.erase(it);
		return FirePending(pending,caster);
	}

	void NotifyProjectile(std::string_view recipe, RE::Actor* caster)
	{
		if (!caster || recipe.empty()) return;
		auto it = std::find_if(g_pending.begin(), g_pending.end(), [&](const Pending& p) {
			return p.shooter == caster->GetFormID() && p.projectileRecipe == recipe;
		});
		if (it == g_pending.end()) return;
		auto pending = std::move(*it);
		g_pending.erase(it);
		(void)FirePending(pending,caster);
	}

	void Notify(TriggerKind a_kind)
	{
		if (g_pending.empty() || !IsEventTrigger(a_kind)) {
			return;
		}

		auto queued = std::move(g_pending);
		g_pending.clear();

		RE::NiPoint3 hit{};
		const bool haveHit = a_kind == TriggerKind::kImpact && Triggers::LastHit(hit);
		bool played = false;
		for (auto& pending : queued) {
			if (pending.pellet.id || pending.shooter || pending.kind != a_kind) {
				g_pending.push_back(std::move(pending));
				continue;
			}
			if (!FirePending(pending) || played || !haveHit) continue;
			const auto& branches = pending.spell.branches;
			if (pending.branch >= branches.size() || branches.size() != 2 || pending.branch != 1) continue;
			const auto& child = branches[1];
			const auto& triggers = Config::Get().Triggers();
			if (child.triggerIndex < 0 || static_cast<std::size_t>(child.triggerIndex) >= triggers.size() ||
			    !branches[0].crafted.empty() || !child.crafted.empty()) continue;
			if (const auto* cue = Arendeth::Sound(branches[0].label,
			        triggers[static_cast<std::size_t>(child.triggerIndex)].displayName, child.label)) {
				played = Audio::Play(cue, hit, false) != 0;
			}
		}
	}

	void ClearPending()
	{
        CancelMouth();
		g_pending.clear();
	}

	void ResetCadence()
	{
		g_castOnce[0] = g_castOnce[1] = false;
		g_lastCast[0] = g_lastCast[1] = {};
	}

	std::uint32_t PendingCount()
	{
		return static_cast<std::uint32_t>(g_pending.size());
	}

	bool TriggerBranch()
	{
		return g_spellFireBranch != 0 || LobbingGrenade::Detonating();
	}

	void SetSelfTicking(bool a_self)
	{
		g_selfTicking = a_self;
	}

	bool SelfTicking()
	{
		return g_selfTicking;
	}
}

namespace ARC::Preview
{
	std::string Trigger(std::size_t a_index)
	{
		const auto& queue = Spells::g_pending;
		if (queue.empty()) return {};
		const auto i = a_index % queue.size();
		const auto& p = queue[i];
		auto line = std::format("Trigger {}/{}: ", i + 1, queue.size());
		const auto rising = [&](const char* name) {
			return std::format("{} {} {:.1f}", name, p.wasBelow ? "reset <" : ">=", p.threshold);
		};
		switch (p.kind) {
		case TriggerKind::kImpact: return line + "impact";
		case TriggerKind::kOnKill: return line + "kill";
		case TriggerKind::kOnDamaged: return line + "take damage";
		case TriggerKind::kOnBroken: return line + "construct break";
		case TriggerKind::kOnCast: return line + "cast";
		case TriggerKind::kDelay:
		case TriggerKind::kPeriodic:
			return line + std::format("in {:.2f}s ({} left)", std::max(0.0f, p.remaining), p.repeatsLeft);
		case TriggerKind::kOnDistance:
			return line + std::format("{:.1f} units to go ({} left)",
				std::max(0.0f, p.threshold - p.travelled), p.repeatsLeft);
		case TriggerKind::kOnTension: return line + rising("tension");
		case TriggerKind::kOnSpeed: return line + rising("speed");
		case TriggerKind::kOnMass: return line + rising("mass");
		case TriggerKind::kOnPotential: return line + rising("TK energy");
		case TriggerKind::kOnDurability:
		case TriggerKind::kOnLowEssence:
			return line + std::format("{} {} {:.1f}%",
				p.kind == TriggerKind::kOnDurability ? "weakest body" : "essence",
				p.wasBelow ? "reset >=" : "<", 100.0f * p.threshold);
		default: return line + "unknown";
		}
	}
}
