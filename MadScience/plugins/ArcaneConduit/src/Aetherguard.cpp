#include "Aetherguard.h"
#include "GravityPoleaxe.h"
#include "Motion.h"
#include "RE/A/ActorValueInfo.h"
#include <format>
#include "Muzzle.h"
#include "SpellForms.h"
#include "RE/S/SpellItem.h"
#include "RE/N/NiQuaternion.h"
#include "RE/N/NiUpdateData.h"
#include <cstring>
#include "Apotheosis.h"
#include "PlanetContext.h"
#include "PhantomStrike.h"
#include "AdaptiveWhip.h"
#include "MeleeDamage.h"
#include "MeleeMesh.h"
#include "NativeMelee.h"
#include "AstralRuntime.h"
#include "RE/N/NiNode.h"
#include "Parts.h"
#include "MaterialCatalog.h"
#include "VisualFx.h"
#include "RE/B/BGSKeyword.h"
#include "RE/B/BGSTransform.h"
#include "RE/B/BGSKeywordForm.h"
#include "RE/B/BGSMod.h"
#include "Havok.h"
#include "../../../../docs/Aetherguard-Concepts/Combat/AetherguardControls.h"
#include "../../../../docs/Aetherguard-Concepts/Combat/Reactions.h"
#include "../../../../docs/Aetherguard-Concepts/Combat/Loadout.h"
#include "../../../../docs/Aetherguard-Concepts/Combat/Combinations.h"
#include "../../../../docs/Aetherguard-Concepts/Combat/Tactics.h"
#include "DynamicAV.h"
#include "DynamicForms.h"
#include "VirtualIds.h"
#include "Util/Bus.h"
#include "RE/B/BGSEquipSlot.h"
#include "RE/B/BGSEquipType.h"
#include "Essence.h"
#include "Input.h"
#include "Kinetics.h"
#include "NativePerks.h"
#include "NonLethal.h"
#include "SaveSidecar.h"
#include "Targeting.h"
#include "VmBridge.h"
#include "WorldRay.h"
#include "Util/EditorIDIndex.h"
#include "Util/FormLookup.h"
#include "Util/Ini.h"
#include "Util/WorldGate.h"

#include "RE/A/ActorEquipManager.h"
#include "RE/A/ActorValues.h"
#include "RE/B/BGSObjectInstance.h"
#include "RE/B/BGSInventoryItem.h"
#include "RE/E/Events.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/P/PlayerCamera.h"
#include "RE/T/TESObjectARMO.h"
#include "RE/T/TESObjectWEAP.h"
#include "RE/T/TESNPC.h"
#include "RE/T/TESRace.h"
#include "RE/U/UI.h"
#include "REL/Relocation.h"
#include "REX/LOG.h"
#include "SFSE/InputMap.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <map>
#include <mutex>

namespace ARC::Aetherguard
{
	namespace
	{
		namespace ag = ::aetherguard;
		using Point = RE::NiPoint3;
		using ID = std::uint32_t;
		constexpr auto section = "Aetherguard";

		struct Binding
		{
			const char* name;
			ID key;
			ID pad;
			ID keySerial{};
			ID padSerial{};

			bool Held() const { return Input::Held(key) || Input::Held(pad); }

			bool Pressed()
			{
				const auto keyboard = Input::UnclaimedPressSerial(key);
				const auto controller = Input::UnclaimedPressSerial(pad);
				const bool pressed = keyboard != keySerial || controller != padSerial;
				keySerial = keyboard;
				padSerial = controller;
				return pressed;
			}
		};

		Binding attack{"Attack", 256, 281}, guard{"Guard", 257, 280};
		Binding kick{"Kick", 42, 275}, low{"Low", 29, 274};
		Binding chain{"Chain", 258, 273}, cycle{"Style", 47, 268};
		Binding auxiliary{"Auxiliary",260,266};
		const std::array bindings{&attack, &guard, &kick, &low, &chain, &cycle, &auxiliary};
		bool preserveMain{}, feetOnly{};

		void Capture(bool active)
		{
			for (auto* binding : bindings) {
				// Keep the native block active so hit events carry percentBlocked.
				if (binding != &guard && (!active || (preserveMain ?
				    binding==&auxiliary || binding==&cycle || (!feetOnly && binding==&chain) :
				    binding!=&auxiliary))) {
					Input::CaptureAetherguard(binding->key, active);
					Input::CaptureAetherguard(binding->pad, active);
				}
				binding->Pressed(); // discard presses from menus and prior equipment
			}
		}

		bool Configure(const SFCF::Ini& ini)
		{
			std::set<ID> used;
			for (auto* binding : bindings) {
				const auto key = ini.GetUInt(section, std::string("i") + binding->name, binding->key);
				const auto pad = ini.GetUInt(section, std::string("iPad") + binding->name, binding->pad);
				if (!key || key >= SFSE::InputMap::kMacro_MouseWheelOffset ||
				    pad < SFSE::InputMap::kMacro_GamepadOffset || pad >= SFSE::InputMap::kMaxMacros ||
				    !used.insert(static_cast<ID>(key)).second || !used.insert(static_cast<ID>(pad)).second) {
					REX::WARN("[Aetherguard] Invalid or duplicate {} binding", binding->name);
					return false;
				}
				binding->key = static_cast<ID>(key);
				binding->pad = static_cast<ID>(pad);
				Input::Watch(binding->key);
				Input::Watch(binding->pad);
			}
			return true;
		}

		bool Playing(RE::Actor* player)
		{
			auto* ui = RE::UI::GetSingleton();
			if (!player || !ui || SFCF::WorldGate::Paused() || !player->parentCell || player->IsDead() ||
			    player->GetSpaceship() || !Input::Installed()) return false;
			// Same draw state used by the sibling DualWield module.
			if ((*(reinterpret_cast<const std::uint8_t*>(player) + 0xFC) & 7) < 3) return false;
			for (const char* name : {"PauseMenu", "DialogueMenu", "ContainerMenu", "DataMenu",
				"LoadingMenu", "MessageBoxMenu", "WorkshopMenu", "WeaponsCraftingMenu",
				"WeaponModificationMenu", "CraftingMenu", "MainMenu", "SpaceshipEditorMenu",
				"PhotoModeMenu", "Console", "InventoryMenu", "BarterMenu", "FavoritesMenu", "StarMapMenu"}) {
				if (ui->IsMenuOpen(RE::BSFixedString{name})) return false;
			}
			return true;
		}

		bool Clear(RE::Actor* player, const Point& from, const Point& to)
		{
			const auto ray = WorldRay::CastFor(player, from, to);
			return ray.queried && !ray.hit;
		}

		bool Visible(RE::Actor* player, RE::Actor* target)
		{
			const auto chest = player->GetPosition() + Point{0, 0, 1.2f};
			const auto end = target->GetPosition() + Point{0, 0, 1.2f};
			auto direction = end - chest;
			const float distance = direction.Unitize();
			// Trim actor radii at both ends of the sight line.
			if (!(distance > 0.f)) return false;
			const float trim = std::min(.42f, distance * .4f);
			return Clear(player, chest + direction * trim, end - direction * trim);
		}

		RE::Actor* Acquire(RE::Actor* player, float range, float cone, float minimum)
		{
			const auto yaw = player->GetAngleZ();
			const Point forward{std::sin(yaw), std::cos(yaw), 0};
			for (auto* target : Targeting::HostilesInRange(player, range)) {
				if (!target || target->parentCell != player->parentCell || target->IsDisabled()) continue;
				auto line = target->GetPosition() - player->GetPosition();
				if (line.Unitize() > minimum && line.Dot(forward) >= cone && Visible(player, target)) {
					return target;
				}
			}
			return nullptr;
		}

		// Use the same walkable-ground test as ReturnFromSummon. Sample the body
		// width at three heights and require headroom at each proposed step.
		std::optional<Point> GroundStep(RE::Actor* player, Point desired, const Point& direction)
		{
			const auto feet = player->GetPosition();
			desired.z = feet.z;
			const auto floor = WorldRay::CastFor(player, desired + Point{0, 0, .38f}, desired - Point{0, 0, .48f});
			if (!floor.queried || !floor.hit || !(floor.normal.z >= .65f)) return {};
			const auto next = floor.point + Point{0, 0, .04f};
			if (!(std::abs(next.z - feet.z) <= .36f)) return {};
			const Point lateral{direction.y * .32f, -direction.x * .32f, 0};
			for (const auto side : {Point{}, lateral, lateral * -1.f}) {
				const auto front = side + direction * .35f;
				if (!Clear(player, next + front + Point{0, 0, .16f}, next + front + Point{0, 0, 1.95f})) return {};
				for (float height : {.25f, 1.f, 1.82f}) {
					const auto offset = front + Point{0, 0, height};
					if (!Clear(player, feet + offset, next + offset)) return {};
				}
			}
			return next;
		}

		bool Airborne(RE::Actor* player) {
			if (player->IsInZeroGravity()) return true;
			const auto feet=player->GetPosition();
			const auto floor=WorldRay::CastFor(player,feet+Point{0,0,.22f},feet-Point{0,0,.13f});
			return floor.queried && !floor.hit;
		}

		std::optional<Point> FlightStep(RE::Actor* player,Point desired,Point heading) {
			const auto feet=player->GetPosition();
			const Point side{heading.y*.32f,-heading.x*.32f,0};
			for (auto shift:{Point{},side,side*-1.f}) {
				const auto front=shift+heading*.35f;
				for (float z:{.2f,1.f,1.85f}) {
					const auto offset=front+Point{0,0,z};
					if (!Clear(player,feet+offset,desired+offset)) return {};
				}
			}
			return desired;
		}

		struct Pull
		{
			ID target;
			ag::Lunge request;
			Point start;
			ag::Time started;
		};

		// Only value data crosses the hit sink. Never call the combat
		// controller from a native hit callback or keep borrowed event pointers.
		bool traceMelee{};
		struct BlockSink final : RE::BSTEventSink<RE::TESHitEvent>
		{
			std::atomic<ag::Sequence> active{}, confirmed{};
			std::vector<AdaptiveWhip::BlockLoad> hits,impacts;
			std::mutex contactLock;
			std::vector<ag::WeaponContact> pending,contacts;
			std::vector<MeleeMesh::HitEvent> incoming,delivered;
			std::uint64_t serial{};
			MeleeMesh::Receipt Track(MeleeMesh::ImpactSource source,ag::Time now)
			{
				std::scoped_lock lock(contactLock);
				return {source,serial,now+300};
			}

			void BeginTick(bool discard=false)
			{
				std::scoped_lock lock(contactLock);
				contacts.clear();
				delivered.clear();
				if (discard) incoming.clear();
				else delivered.swap(incoming);
				impacts.clear();
				if (discard) hits.clear();
				else impacts.swap(hits);
				if (discard) pending.clear();
				else contacts.swap(pending);
			}

			RE::BSEventNotifyControl ProcessEvent(const RE::TESHitEvent& event,
				RE::BSTEventSource<RE::TESHitEvent>*) override
			{
				const auto token = active.load();
				const auto next = RE::BSEventNotifyControl::kContinue;
				if (!event.usesHitData) return next;
				// On 1.16.244 the word at 0x88 is a pointer. Read the damage
				// fields used by the verified hit builder and block calculation.
				const auto amount=[&](unsigned offset,float legacy) {
					if (!NativeMelee::contact.queue) return legacy;
					float value;
					std::memcpy(&value,reinterpret_cast<const unsigned char*>(&event.hitData)+offset,sizeof(value));
					return value;
				};
				const float health=amount(0x90,0.f);
				const float physical=amount(0x98,event.hitData.physicalDamage);
				const float blocked=amount(0xb8,event.hitData.percentBlocked);
				if (NativeMelee::contact.queue && event.cause && event.target && !event.hitData.ammo &&
				    !event.projectileFormID && event.hitData.weapon.object) {
					const auto& h=event.hitData;
					unsigned index;
					std::memcpy(&index,reinterpret_cast<const unsigned char*>(&h)+0xdc,sizeof(index));
					const auto& p=h.impactData.location;
					const MeleeMesh::ImpactSource source{event.cause->GetFormID(),event.target->GetFormID(),
					    h.weapon.object->GetFormID(),index,h.weapon.instanceData.get(),{p.x,p.y,p.z}};
					const auto verdict=blocked>0 ? MeleeMesh::Verdict::blocked :
					    (blocked==0 && std::isfinite(health) && health>0 ? MeleeMesh::Verdict::hit : MeleeMesh::Verdict::miss);
					std::scoped_lock lock(contactLock);
					if (incoming.size()<128) incoming.push_back({source,++serial,verdict});
				}
				if (traceMelee && event.usesHitData && event.cause && event.target &&
				    !event.hitData.ammo && !event.projectileFormID && event.hitData.weapon.object) {
					const auto& h=event.hitData;
					REX::INFO("[MeshMelee] event actor={:08X} target={:08X} weapon={:08X} health={} physical={} resistedPhysical={} resistedTyped={} blocked={}",
					    event.cause->GetFormID(),event.target->GetFormID(),h.weapon.object->GetFormID(),
					    health,physical,amount(0xbc,h.resistedPhysicalDamage),amount(0xc0,h.resistedTypedDamage),blocked);
				}
				if (event.usesHitData && event.cause && event.target && !event.hitData.ammo &&
				    event.projectileFormID==0 && blocked<=0.f &&
				    (health>0.f || physical>0.f)) {
					const auto* object=event.hitData.weapon.object;
					const ID weapon=object ? static_cast<ID>(object->GetFormID()) : static_cast<ID>(event.sourceFormID);
					if (weapon) {
						std::scoped_lock lock(contactLock);
						if (pending.size()<64)
							pending.push_back({event.cause->GetFormID(),event.target->GetFormID(),weapon});
					}
				}
				if (!(blocked>0.f)) return next;
				auto* player = Essence::PlayerActor();
				if (!player || event.target.get() != player || !event.cause || event.cause.get() == player) return next;
				const auto& location = event.hitData.impactData.location;
				// The hit event supplies damage, not a measured impulse. Use it
				// as a bounded recoil estimate without modifying native damage.
				const float damage=physical;
				if (std::isfinite(damage) && damage>=0 && std::isfinite(location.x+location.y+location.z)) {
					std::scoped_lock lock(contactLock);
					if (hits.size()<8) hits.push_back({location.x,location.y,location.z,
					    std::clamp(.45f+.32f*std::sqrt(damage),.45f,3.5f)});
				}
				if (!token) return next;
				const auto delta = Point{location.x, location.y, location.z} - player->GetPosition();
				const float yaw = player->GetAngleZ();
				const float right = delta.x * std::cos(yaw) - delta.y * std::sin(yaw);
				const float front = delta.x * std::sin(yaw) + delta.y * std::cos(yaw);
				const auto side = (token & 1) ? ag::Side::right : ag::Side::left;
				const auto height = (token & 2) ? ag::Height::high : ag::Height::low;
				if (ag::CoversImpact(side, height, right, front, delta.z)) confirmed.store(token);
				return next;
			}
		} blocks;

		ag::Catalog catalog;
		namespace av = SFCF::DynamicAV;
		av::Handle powerAV[2]{}, costAV[2]{};

		void DeclarePoleaxe(av::Handle power,av::Handle drain,av::Handle rise);
		void DeclareValues()
		{
			auto declare=[](std::string name) {
				av::Declaration d;
				d.name=std::move(name);
				d.defaultValue=1.f;
				d.minValue=0.f;
				d.maxValue=10.f;
				d.source="Aetherguard";
				if (!av::Find(d.name)) (void)av::Declare(d);
				return av::Find(d.name);
			};
			DeclarePoleaxe(declare("GravityPoleaxePowerMult"),declare("GravityPoleaxeEssenceMult"),declare("GravityPoleaxeLiftMult"));
			for (int i=0;i<2;++i) {
				const std::string prefix=i ? "AetherguardFoot" : "AetherguardFist";
				powerAV[i]=declare(prefix+"DamageMult");
				costAV[i]=declare(prefix+"OxygenMult");
			}
		}

		bool SendReaction(ID id, const std::string& event)
		{
			auto* actor = RE::TESForm::LookupByID<RE::Actor>(id);
			return actor && !actor->IsDisabled() && !actor->IsDead() &&
			       actor->NotifyAnimationGraphImpl(RE::BSFixedString{event.c_str()});
		}

		bool LandingRoom(RE::Actor* target, const Point& away, float length)
		{
			const auto feet = target->GetPosition();
			const Point width{away.y * .32f, -away.x * .32f, 0};
			for (const auto side : {Point{}, width, width * -1.f}) {
				for (float fraction : {.4f, .7f, 1.f}) {
					const auto point = feet + side + away * (fraction * length);
					const auto floor = WorldRay::CastFor(target, point + Point{0,0,.22f}, point - Point{0,0,.24f});
					if (!floor.queried || !floor.hit || !(floor.normal.z > .9f) ||
					    !(std::abs(floor.point.z - feet.z) <= .10f)) return false;
				}
				for (float height : {.16f, .55f, 1.1f}) {
					const auto start = feet + side + Point{0,0,height};
					if (!Clear(target, start, start + away * length)) return false;
				}
			}
			return true;
		}

		bool NpcGuarding(ID actor,ag::Height lane);

		ag::ExertionRules ExertionSettings()
		{
			static REL::Relocation<float*> conversion{REL::ID(908676)}; // fOxygenToCarbonDioxideMult
			static REL::Relocation<float*> healthCost{REL::ID(908679)}; // fOxygenToHealthMult
			static REL::Relocation<float*> healthFloor{REL::ID(908682)}; // fMinimumHealthPercentageForOxygenUse
			return {*conversion,*healthCost,*healthFloor};
		}

		ag::ExertionMeters ReadMeters(RE::Actor* actor,const RE::ActorValue& values)
		{
			return {actor->GetActorValue(*values.oxygen),actor->GetActorValue(*values.carbonDioxide),
			    actor->GetPermanentActorValue(*values.oxygen),actor->GetActorValue(*values.health),
			    actor->GetPermanentActorValue(*values.health)};
		}

		bool meshDamageEnabled{};
		float poseSeconds{};
		ag::LimbCondition ReadLimbs(RE::Actor* actor,const RE::ActorValue& values)
		{
			const auto read=[&](auto* av) {
				if (!av) return 1.f;
				return ag::LimbCondition::fraction(actor->GetActorValue(*av),actor->GetPermanentActorValue(*av));
			};
			return {{read(values.leftAttackCondition),read(values.rightAttackCondition)},
			        {read(values.leftMobilityCondition),read(values.rightMobilityCondition)}};
		}
		struct GameHost final : ag::Host
		{
			ag::Gear gear;
			ag::Footwear footwear{};
			bool basic{},autonomous{};
			ag::Input strikeInput{};
			ID whipTarget{};
			ID opponent{}; // NPC target, zero for the player
			RE::Actor* player{}; // borrowed during Update only
			float damage{18.f};
			ag::Sequence sequence{};
			std::optional<Pull> pull;
			ID landingTarget{};
			ag::Reactions reactions;
			ag::Time tickTime{};
			ag::WeaponStats strikeStats;
			std::array<ID,6> strikeGear{};
			NativeMelee::Source strikeWeapon;
			MeleeMesh::Receipt receipt{};
			float strikePower{1.f};
			Point contactPoint{};
			ag::Sequence priced{}, bootAction{},freeAction{};
			bool pendingBoot{};
			bool strikeFoot{};
			ag::Height strikeHeight{};
			ag::Sequence weaponGuard{};
			bool sentBlock{};
			MeleeMesh::SwingDamage swingDamage;
			NativeMelee::Binding bladeWeapon;
			ID dispatchedTarget{};
			ag::Action blade{};
			ID bladeForm{};
			float bladeOxygen{};
			bool meshPrimary{}, declined{}, captured{}, nextSlash{};
			ag::Time returnUntil{};

			void StopBlade(RE::Actor* actor,bool complete=false)
			{
				if (actor && swingDamage.running()) {
					const auto end=ag::GraphEvent(blade,false,complete?ag::Exit::complete:ag::Exit::interrupt);
					(void)actor->NotifyAnimationGraphImpl(RE::BSFixedString{end.c_str()});
				}
				swingDamage={};
				dispatchedTarget=0;
				bladeWeapon={};
			}

			void ResetBlade(RE::Actor* actor)
			{
				StopBlade(actor);
				if (captured) {
					Input::CaptureAetherguard(attack.key,false);
					Input::CaptureAetherguard(attack.pad,false);
				}
				meshPrimary=declined=captured=nextSlash=false;
				bladeForm=0;
				returnUntil=0;
			}

			bool StartBlade(bool follow,AdaptiveWhip::Command command={})
			{
				if (!player || !meshPrimary || swingDamage.running() || WeaponAnimating()) return false;
				if (!bladeWeapon.capture(player,bladeForm,gear.leftPrimary)) {
					declined=true;
					return false;
				}
				bool locked=false;
				if (player->GetGraphVariableImplBool(RE::BSFixedString{"bDontAllowAttack"},locked) && locked)
					return false;
				const bool reverse=command.reverse(follow || (nextSlash && tickTime<returnUntil));
				const auto& row=catalog.moves.find(reverse?"ag_whip:slash":"ag_whip:cut")->second;
				blade={blade.sequence+1,row.id,row.cue,gear.leftPrimary?ag::Side::left:ag::Side::right};
				const auto event=ag::GraphEvent(blade,false);
				const bool accepted=player->NotifyAnimationGraphImpl(RE::BSFixedString{event.c_str()});
				if (!swingDamage.begin(tickTime,row.startup,row.duration,accepted)) {
					declined=true;
					REX::WARN("[Aetherguard] Rejected mesh swing {}, restoring native input",event);
					return false;
				}
				nextSlash=!reverse;
				returnUntil=tickTime+row.duration+500;
				return true;
			}

			std::optional<ag::WeaponStats> Quote(ag::Side side,std::string_view move,ag::Input input) const
			{
				if (basic) {
					if (input!=ag::Input::lowKick) return {};
					return ag::WeaponStats{8.f,18.f,1.f};
				}
				const auto stats=gear.Source(side,input);
				if (!player || !stats) return {};
				const bool foot=ag::FootInput(input);
				const auto mult=[&](av::Handle h) { return h ? av::Get(player,h) : 1.f; };
				return ag::Price(*stats,mult(powerAV[foot]),mult(costAV[foot])*catalog.Cost(move));
			}

			bool BeginStrike(ag::Action action, ag::Input input) override
			{
				const auto* values=RE::ActorValue::GetSingleton();
				if (!values || !values->oxygen) return false;
				const auto price=Quote(action.side,action.move,input);
				if (!price) return false;
				const bool foot=ag::FootInput(input);
				const bool right=action.side==ag::Side::right;
				const auto source=strikeGear[MeleeMesh::limbSlot(foot,right)];
				NativeMelee::Source candidate;
				const auto role=foot?MeleeMesh::WeaponRole::boot:MeleeMesh::WeaponRole::fist;
				if (source && NativeMelee::contact.queue && !candidate.capture(player,source,!right,role))
					return false;
				strikeWeapon=std::move(candidate);
				receipt={};
				strikePower=powerAV[foot]?av::Get(player,powerAV[foot]):1.f;
				strikeStats=*price;
				strikeHeight=input==ag::Input::lowPunch || input==ag::Input::lowKick ? ag::Height::low : ag::Height::high;
				pendingBoot=ag::FootInput(input) && gear.primary;
				strikeFoot=ag::FootInput(input);
				strikeInput=input;
				priced=action.sequence;
				return true;
			}

			bool Spend(ag::Action action,ag::Time from,ag::Time to,ag::Time duration) override
			{
				if (!player || priced!=action.sequence || duration<=0) return false;
				return Exert(ag::Slice(strikeStats.oxygen,from,to,duration));
			}

			bool Exert(float amount)
			{
				if (amount<=0) return true;
				if (!opponent) {
					// 1.16.244, ID 102900 (RVA 01A63BA0). Positive cost in O2
					// units. The engine handles ModOxygenUse, O2, CO2, the
					// health floor and player feedback. Never debit O2 again.
					using UseOxygen = void (*)(RE::Actor*,float);
					static REL::Relocation<UseOxygen> spend{REL::ID(102900)};
					spend(player,amount);
					return true;
				}
				const auto* values=RE::ActorValue::GetSingleton();
				if (!values || !values->oxygen || !values->carbonDioxide || !values->health) return false;
				const auto& oxygen=*values->oxygen;
				const auto& co2=*values->carbonDioxide;
				const auto& health=*values->health;
				const auto change=ag::ActorExertion(amount,ReadMeters(player,*values),ExertionSettings(),
				    [this](float delta) { return NativePerks::ModOxygenUse(player,delta); });
				if (!change) return false;
				if (change->oxygenUsed>0)
					player->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage,oxygen,-change->oxygenUsed);
				if (change->co2Added>0)
					player->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage,co2,change->co2Added);
				if (change->healthLost>0)
					player->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage,health,-change->healthLost);
				return true;
			}
			Point anchor;

			void React(const ag::Strike& strike, RE::Actor* target)
			{
				const auto it = catalog.reactions.find(strike.action.move);
				if (it == catalog.reactions.end() || target->IsDead() || target->IsDisabled()) return;
				const auto& row = it->second;
				auto* npc = target->GetNPC();
				auto* race = npc ? npc->GetRace() : nullptr;
				auto away = target->GetPosition() - player->GetPosition();
				const auto elevation = away.z;
				away.z = 0;
				const float gap = away.Unitize();
				const auto yaw = player->GetAngleZ(), other = target->GetAngleZ();
				const Point forward{std::sin(yaw),std::cos(yaw),0};
				const Point facing{std::sin(other),std::cos(other),0};
				const ag::Contact contact{gap, elevation, forward.Dot(away), -facing.Dot(away),
				    race && race->GetFormID() == 0x347D,
				    !player->IsInZeroGravity() && !target->IsInZeroGravity(), true};
				if (!ag::CanReact(row, ag::Result::hit, contact) ||
				    !LandingRoom(target, facing * -1.f, row.clearance)) return;
				anchor = target->GetPosition();
				reactions.Begin(row, strike.action.side, target->GetFormID(), tickTime, SendReaction);
			}

			void AdvanceReaction()
			{
				if (!reactions.target) return;
				auto* actor = RE::TESForm::LookupByID<RE::Actor>(reactions.target);
				reactions.Tick(tickTime, actor && !actor->IsDead() && !actor->IsDisabled() &&
				    actor->parentCell == player->parentCell && !actor->IsInZeroGravity() &&
				    actor->GetPosition().GetDistance(anchor) < .35f, SendReaction);
			}

			bool Graph(ag::Action action, std::optional<ag::Exit> exit = {})
			{
				if (!player) return false;
				// Boots with a melee weapon keep the native upper-body guard.
				// Player block already passes through to the game.
				if (action.sequence==weaponGuard) {
					if (!opponent) return true;
					if (!exit) {
						bool blocking=false;
						player->GetGraphVariableImplBool(RE::BSFixedString{"IsBlocking"},blocking);
						sentBlock=!blocking && player->NotifyAnimationGraphImpl(RE::BSFixedString{"BlockStart"});
						return blocking || sentBlock;
					} else if (sentBlock) {
						(void)player->NotifyAnimationGraphImpl(RE::BSFixedString{"BlockStop"});
						sentBlock=false;
					}
					return true;
				}
				const auto event = ag::GraphEvent(action,action.sequence==bootAction,exit,gear.grip,
				                                  action.sequence==freeAction);
				const bool accepted=player->NotifyAnimationGraphImpl(RE::BSFixedString{event.c_str()});
				if (!accepted && !exit)
					REX::WARN("[Aetherguard] Actor {:08X} rejected graph event {}",player->GetFormID(),event);
				return accepted;
			}

			bool OnActionStarted(ag::Action action) override
			{
				// End the old weapon layer before a queued kick enters its graph.
				// A delayed global interrupt would also stop the new action.
				StopBlade(player,true);
				if (pull) reactions.Stop(SendReaction);
				sequence = action.sequence;
				bootAction=priced==sequence && pendingBoot ? sequence : 0;
				weaponGuard=priced!=sequence && gear.WeaponGuard() ? sequence : 0;
				// A new strike can be priced before the old layer receives
				// its exit. Commit the new arm mask only at action start.
				freeAction=gear.primary && !gear.HandsBusy() && !bootAction && !weaponGuard &&
				    !action.fromMelee && !action.mixedChain && !pull ? sequence : 0;
				return Graph(action);
			}
			void OnActionEnded(ag::Action action, ag::Exit reason) override
			{
				if (priced==action.sequence) { strikeWeapon={}; receipt={}; }
				if (!opponent) blocks.active.store(0);
				Graph(action, reason);
			}

			ag::Result PollStrike(const ag::Strike& strike) override
			{
				if (priced!=strike.action.sequence || !player || !strikeWeapon.current(player))
					return ag::Result::whiff;
				const auto id=receipt.expected.target;
				const auto verdict=receipt.poll(tickTime,blocks.delivered);
				if (verdict==MeleeMesh::Verdict::waiting) return ag::Result::submitted;
				if (verdict==MeleeMesh::Verdict::blocked) return ag::Result::blocked;
				if (verdict!=MeleeMesh::Verdict::hit) return ag::Result::whiff;
				auto* target=RE::TESForm::LookupByID<RE::Actor>(id);
				if (target && target!=Essence::PlayerActor() && target->parentCell==player->parentCell)
					React(strike,target);
				return ag::Result::hit;
			}

			ag::Result ResolveStrike(const ag::Strike& strike) override
			{
				if (strike.action.sequence!=priced) return ag::Result::whiff;
				float impact=1.f;
				if (autonomous) {
					const auto* av=RE::ActorValue::GetSingleton();
					if (!av || !ReadLimbs(player,*av).fitness(strike.action.side,strikeInput))
						return ag::Result::whiff;
				}
				// Only the landing strike is committed to the grappled actor.
				// The landing limb still has to intersect that actor.
				const auto fixed=whipTarget ? whipTarget : strike.action.mixedChain ? landingTarget : opponent;
				if (strike.action.mixedChain && !fixed) return ag::Result::whiff;
				auto* target=fixed ? RE::TESForm::LookupByID<RE::Actor>(fixed) : nullptr;
				if (fixed && !target) return ag::Result::whiff;
				if (!whipTarget) {
					const bool left=strike.action.side==ag::Side::left;
					const bool guarded=strikeFoot && (gear.feet[!left] || gear.overlay);
					const auto* key=!strikeFoot ? (left?"AG_L_glove":"AG_R_glove") :
					    guarded ? (left?"AG_L_shoe":"AG_R_shoe") : (left?"NPC_L_foot":"NPC_R_foot");
					bool blocked=false;
					auto* required=target;
					target=nullptr;
					MeleeMesh::query(player,required,nullptr,key,[](auto){return true;},[&](const MeleeMesh::Hit& hit) {
						if (!hit.shield) {
							const auto speed=hit.normalSpeed;
							const float kg=strikeFoot?4.f:2.f+strikeStats.kg;
							impact=strikeFoot ? ag::KickScale(speed,guarded?ag::Footwear::guard:footwear) :
							    MeleeMesh::energyScale(kg,speed,73.5f);
							auto materials=hit.materials;
							if(strikeFoot && !guarded && !materials.specified) {
								if(footwear==ag::Footwear::suit) materials.tool={2.4f,.55f,0,0};
								if(footwear==ag::Footwear::shoe) materials.tool={1.2f,.35f,0,0};
							}
							impact=materials.apply(impact,kg,speed);
							if (traceMelee) REX::INFO("[MeshMelee] limb actor={:08X} part={} kg={} speed={} scale={}",
							    player->GetFormID(),hit.node,kg,speed,impact);
							if (!(impact>0)) return false;
						}
						target=hit.actor;
						contactPoint=hit.point;
						blocked=hit.shield;
						return true;
					},false,poseSeconds);
					if (blocked) return ag::Result::blocked;
					if (!target) return ag::Result::pending;
				}
				if (!target || target->IsDead() || target->IsDisabled() || player->parentCell!=target->parentCell ||
				    (!target->IsHostileToActor(player) && !player->IsHostileToActor(target))) return ag::Result::whiff;
				const bool native=strikeWeapon.key.form!=0;
				bool blocking = false;
				const auto yaw = target->GetAngleZ();
				const Point facing{std::sin(yaw), std::cos(yaw), 0};
				if (facing.Dot(player->GetPosition() - target->GetPosition()) > 0.f &&
				    (NpcGuarding(target->GetFormID(),strikeHeight) ||
				     (!native && target->GetGraphVariableImplBool(RE::BSFixedString{"IsBlocking"}, blocking) && blocking))) {
					return ag::Result::blocked;
				}
				const auto* values = RE::ActorValue::GetSingleton();
				if (!values || !values->health) return ag::Result::whiff;
				const float before = target->GetActorValue(*values->health);
				const auto scale=damage/18.f*strike.damageFactor*impact;
				if (native) {
					if (Apotheosis::Ignores(target)) return ag::Result::whiff;
					const bool stun=NonLethal::Active();
					float factor=scale*strikePower;
					if (!stun) {
						const auto resist=target->GetSpaceship()?PhantomStrike::CrashResist(target->GetSpaceship()):
						    PhantomStrike::CrashResist(target);
						factor=PlanetContext::Damage(factor*(1.f-resist));
					}
					const bool sent=strikeWeapon.apply(player,target,contactPoint,factor,
					    [&](MeleeMesh::HitStorage& hit) {
						    const auto amount=hit.read<float>(0x90);
						    blocking=hit.read<float>(0xb8)>0;
						    if (whipTarget) REX::INFO("[WhipDamage] sequence={} target={:08X} weapon={:08X} native={:.3f} blocked={} stun={}",
						        priced,whipTarget,strikeWeapon.key.form,amount,blocking,stun);
						    if (traceMelee) REX::INFO("[MeshMelee] actor={:08X} target={:08X} source={:08X} move={} damage={} blocked={} stun={}",
						        player->GetFormID(),target->GetFormID(),strikeWeapon.key.form,strike.action.move,amount,blocking,stun);
						    if (stun) {
							    if (blocking) return false;
							    if (!(amount>0)) return false;
							    Kinetics::ApplyPressure(target,amount);
						    } else {
							    const auto& key=strikeWeapon.key;
							    receipt=blocks.Track({key.actor,target->GetFormID(),key.form,strikeWeapon.index,
							        key.instance,{hit.read<float>(0),hit.read<float>(4),hit.read<float>(8)}},tickTime);
							    if (traceMelee) REX::INFO("[MeshMelee] sequence={} slot={} source={:08X} instance={} critical={} effect={}",
							        priced,strikeWeapon.index,key.form,key.instance,hit.read<const void*>(0x68),hit.read<const void*>(0x70));
							    NativeMelee::contact.submit(*NativeMelee::contact.queue,target,&hit);
						    }
						    return true;
					    });
					if (blocking) return ag::Result::blocked;
					if (!sent) return ag::Result::whiff;
					if (stun) return ag::Result::hit;
					if (!(target->GetActorValue(*values->health)<before) && !target->IsDead())
						return ag::Result::submitted;
				} else {
					// Overlay-only bare kicks and unsupported runtimes retain the legacy path.
					Kinetics::ApplyPressure(target,scale*strikeStats.damage);
				}
				if (!(target->GetActorValue(*values->health) < before) && !target->IsDead()) return ag::Result::whiff;
				if (!whipTarget && target!=Essence::PlayerActor()) React(strike, target);
				return ag::Result::hit;
			}

			ag::SwingTiming WeaponTiming() const override
			{
				return gear.primaryRule ? gear.primaryRule->timing : ag::SwingTiming{};
			}

			bool WeaponAnimating() const override
			{
				bool active=false;
				return player &&
				    player->GetGraphVariableImplBool(RE::BSFixedString{"IsAttacking"},active) && active;
			}

			bool ResumeMelee() override { return !meshPrimary || StartBlade(true); }

			bool RequestMelee(ag::Swing swing) override
			{
				// Never send a native damage event for an owned mesh swing.
				const auto* event=gear.SwingEvent(swing);
				if (!player || !opponent || !event) return false;
				// NPC_MeleeAttacks has numbered transitions. Respect the native
				// attack lock even though these bypass the generic input event.
				bool locked=false;
				if (player->GetGraphVariableImplBool(RE::BSFixedString{"bDontAllowAttack"},locked) && locked)
					return false;
				if (meshPrimary) return StartBlade(swing==ag::Swing::followUp);
				return player->NotifyAnimationGraphImpl(RE::BSFixedString{event});
			}

			bool PairedMelee(ag::Side side) const override { return gear.Paired(side); }

			bool BeginPlayerPull(const ag::Lunge& request) override
			{
				if (opponent || (gear.primary && !request.action.mixedChain) ||
				    (request.action.mixedChain && request.timeout<=ag::mixedLaunchMs)) return false;
				auto* target = Acquire(player, request.range, .94f, request.stopDistance + .15f);
				if (!target) return false;
				if (!BeginStrike(request.action,ag::Input::chain)) return false;
				landingTarget=0;
				pull = Pull{target->GetFormID(), request, player->GetPosition(),tickTime};
				return true;
			}

			void CancelPlayerPull(ag::Sequence ticket) override
			{
				if (pull && pull->request.action.sequence == ticket) pull.reset();
			}

			void AdvancePull(ag::Combat& combat, ag::Time now, float elapsed,
			    GravityPoleaxe::Momentum* release=nullptr,Point* heading=nullptr)
			{
				if (!pull) return;
				const auto& request = pull->request;
				const auto finish = [&](bool arrived) {
					const auto ticket = request.action.sequence;
					landingTarget=arrived && request.action.mixedChain ? pull->target : 0;
					pull.reset();
					combat.LungeFinished(ticket, arrived, now);
				};
				auto* target = RE::TESForm::LookupByID<RE::Actor>(pull->target);
				const auto feet = player->GetPosition();
				if (!target || target->IsDead() || target->IsDisabled() || target->parentCell != player->parentCell ||
				    !target->IsHostileToActor(player) || !Visible(player, target) ||
				    feet.GetDistance(pull->start) > request.range) return finish(false);
				auto direction = target->GetPosition() - feet;
				const float elevation = std::abs(direction.z);
				if (elevation > 1.25f) return finish(false);
				direction.z = 0;
				const float distance = direction.Unitize();
				if (!(distance > .5f && distance <= request.range)) return finish(false);
				const float remaining = distance - request.stopDistance;
				elapsed=ag::PullSeconds(now-pull->started,elapsed,request.action.mixedChain);
				if (elapsed<=0.f) return;
				if (remaining <= .08f) {
					const auto ground = GroundStep(player, feet + direction * .025f, direction);
					return finish(elevation < .5f && remaining >= -.18f && ground && std::abs(ground->z - feet.z) <= .12f);
				}
				// Keep a final stretch for free travel. Ordinary chain attacks
				// retain their existing target tracking and arrival routes.
				const bool transfer=release && heading && request.action.mixedChain;
				const float step=std::min({transfer?remaining*.5f:remaining,24.f*elapsed,.8f});
				const auto next = transfer && Airborne(player) ?
				    FlightStep(player,feet+direction*step,direction) : GroundStep(player, feet + direction * step, direction);
				if (!next || !(next->GetDistance(pull->start) <= request.range)) return finish(false);
				player->SetPosition(*next, true);
				if (transfer && remaining-step<=4.81f && player->GetPosition().GetDistance(*next)<.025f) {
					*heading=direction;
					release->release(std::min(24.f,step/elapsed),remaining-step);
					// End the graph now. No target or arrival strike survives release.
					return finish(false);
				}
				// GroundStep validated this endpoint. Resolve on this frame
				// so a long pull need not spend another tick at the target.
				if (request.action.mixedChain && step>=remaining &&
				    std::abs(target->GetPosition().z-next->z)<.5f &&
				    player->GetPosition().GetDistance(*next)<.025f) finish(true);
			}
		} host;

		namespace aw = ARC::AdaptiveWhip;
		GameHost whipHost;
		struct WhipImpact {
			MeleeMesh::Receipt receipt;
			std::uint64_t sequence;
			aw::Fittings parts;
			aw::GripHit grip;
			bool edged,disarm;
		};
		std::vector<WhipImpact> delayedWhip;
		float whipBladeCost=12.f;
		ag::Action whipAction{};
		bool whipGraphStarted=false;
		float gestureDegrees=3.5f, followTime{};
		ID gestureModifier=0x38; // Left Alt
		ID gyreModifier=0x38;
		bool gyreModifierDown{};
		aw::Gesture gesture{};
		aw::Look look{};
		aw::GestureDatabase gestures;
		const aw::GestureMap* selectedGestures=&aw::defaults;
		aw::DirectGesture limbStroke{},bladeStroke{};
		aw::GuardGesture guardStroke{};
		aw::Move bufferedWhip{};
		bool capturingWhip{};

		// Recipes stay on the source plugin. These per-save OMODs represent
		// only the whip response, never a copy of the provider's costs or perks.
		namespace WhipDatabase {
			namespace df=SFCF::DynamicForms;
			using Mod=RE::BGSMod::Attachment::Mod;
			constexpr auto owner="AdaptiveWhipParts";
			constexpr auto blacksite="avontechblacksiteblueprints.esm";
			struct Rule { std::string file,slot; aw::Element effect; };
			std::map<std::string,Rule> extra;

			// Both plugins own only their local records. Resolve the six points
			// after data load, without writing a WEAP override or a small master.
			void BindWorkbench(RE::TESObjectWEAP* whip)
			{
				constexpr auto file="ArcaneConduit_WhipWorkbench.esm";
				// PTT2 slot 5 is Workbench3D. Keep other mods' explicit views.
				auto& bench=whip->previewTransform.transforms[5];
				if (auto* view=SFCF::Forms::ByEditorID<RE::BGSTransform>("Arc_Whip_WorkbenchView")) {
					const ID id=view->GetFormID();
					if (SFCF::EditorIDIndex::RuntimeFormID(file,id&0xfffu)==id &&
					    (!bench || bench->GetFormID()==0x2efd80)) bench=view;
				}
				if (auto* sword=RE::TESForm::LookupByID<RE::TESObjectWEAP>(0x26d8a1)) {
					for (unsigned i=0;i<8;++i)
						if (!whip->previewTransform.transforms[i])
							whip->previewTransform.transforms[i]=sword->previewTransform.transforms[i];
				}
				REX::INFO("[AdaptiveWhip] workbench preview {:08X}",bench?ID(bench->GetFormID()):0u);
				using Key=RE::BGSKeyword;
				const auto local=[](const char* name) -> Key* {
					auto* key=SFCF::Forms::ByEditorID<Key>(name);
					if (!key) return nullptr;
					const ID id=key->GetFormID();
					return SFCF::EditorIDIndex::RuntimeFormID(file,id&0xfffu)==id ? key : nullptr;
				};
				const std::array sockets{RE::TESForm::LookupByID<Key>(0x2fb3c0),
				    RE::TESForm::LookupByID<Key>(0x2fb3c2),RE::TESForm::LookupByID<Key>(0x3197c8),
				    local("ap_Arc_Whip_Core"),local("ap_Arc_Whip_Edge"),local("ap_Arc_Whip_Lash")};
				const std::array families{RE::TESForm::LookupByID<Key>(0x1f70b9),local("ma_Arc_Whip")};
				const bool ready=aw::bindWorkbench(*whip,sockets,families);
				REX::INFO("[AdaptiveWhip] runtime workbench sockets bound={}",ready);
			}

			Rule Resolve(const std::string& edid,ID attached=0)
			{
				aw::Fittings probe;
				probe.read(edid);
				Rule rule{blacksite,probe.blade!=aw::Element::none?"Blade":"Handle",probe.element()};
				if (auto it=extra.find(edid); it!=extra.end()) rule=it->second;
				if (rule.effect==aw::Element::none) return {};
				auto* part=SFCF::Forms::ByEditorID<Mod>(edid);
				if (!part || (attached && part->GetFormID()!=attached) || !part->attachPoint ||
				    !part->name.c_str() || std::string_view(part->name.c_str())!="TESObjectWEAP_InstanceData" ||
				    part->attachPoint->GetFormID()!=(rule.slot=="Blade"?0x2fb3c0u:0x2fb3c2u)) return {};
				const ID id=part->GetFormID();
				const ID local=id & (id>>24==0xfe ? 0xfffu : id>>24==0xfd ? 0xffffu : 0xffffffu);
				if (!local || SFCF::EditorIDIndex::RuntimeFormID(rule.file,local)!=id) return {};
				return rule;
			}

			Mod* Template(aw::Element element)
			{
				const auto* name=element==aw::Element::ember?"mod_Arc_Whip_Ember":
					element==aw::Element::rime?"mod_Arc_Whip_Rime":
					element==aw::Element::arc?"mod_Arc_Whip_Arc":"mod_Arc_Whip_StockCore";
				return SFCF::Forms::ByEditorID<Mod>(name);
			}

			bool Apply(Mod* dst,aw::Element element)
			{
				if (!dst) return false;
				dst->data.properties.resize(0);
				dst->attachPoint=nullptr;
				dst->priority=0;
				dst->name=RE::BSFixedString{};
				static_cast<RE::TESFullName&>(*dst).fullName=std::string_view{"Standard elemental core"};
				auto* src=Template(element);
				if (!src || !src->attachPoint || src->data.properties.size()!=1) return false;
				dst->data.properties.reserve(1);
				if (!dst->data.properties.capacity()) return false;
				dst->data.properties.push_back(src->data.properties[0]);
				dst->name=src->name;
				dst->priority=src->priority;
				dst->attachPoint=src->attachPoint;
				static_cast<RE::TESFullName&>(*dst).fullName=static_cast<RE::TESFullName&>(*src).fullName;
				return true;
			}

			void Install(const SFCF::Ini& ini)
			{
				extra.clear();
				for (const auto& [ed,entry]:ini.GetSectionPairs("WhipElementParts")) {
					const auto a=entry.find('|'),b=entry.rfind('|');
					if (!a || a==b || ed.empty()) continue;
					const auto slot=entry.substr(a+1,b-a-1),kind=entry.substr(b+1);
					if (slot!="Blade" && slot!="Handle") continue;
					aw::Fittings effect;
					effect.read("Arc_Whip_"+kind);
					if (effect.core!=aw::Element::none) extra[ed]={entry.substr(0,a),slot,effect.core};
				}
				df::RegisterOwner(owner,[](RE::TESForm* f,const nlohmann::json& data) {
					if (df::InEarlyRestore()) return true;
					auto* mod=f->As<Mod>();
					if (!mod) return false;
					Rule rule{};
					if (data.is_object() && data.contains("source") && data["source"].is_string())
						rule=Resolve(data["source"].get<std::string>());
					if (!data.is_object() || !data.contains("file") || data["file"]!=rule.file ||
					    !data.contains("slot") || data["slot"]!=rule.slot) rule={};
					(void)Apply(mod,rule.effect);
					return true;
				});
			}

			void Fit(aw::Fittings& parts,ID attached)
			{
				std::string edid{SFCF::EditorIDIndex::EditorIDOf(attached)};
				if (edid.empty()) {
					auto* mod=RE::TESForm::LookupByID<Mod>(attached);
					if (!mod || !mod->GetFormEditorID()) return;
					edid=mod->GetFormEditorID();
				}
				if (edid.starts_with("mod_Arc_Whip_")) { parts.read(edid); return; }
				if (!edid.starts_with("atbb_omod_mod_Tanto_") && !extra.contains(edid)) return;
				const auto rule=Resolve(edid,attached);
				if (rule.effect==aw::Element::none) return;
				auto& effect=rule.slot=="Blade"?parts.blade:parts.handle;
				effect=rule.effect; // Direct lookup if the factory is unavailable.
				if (!df::Available() || !Template(rule.effect)) return;
				const auto key=rule.file+"|"+rule.slot+"|"+edid;
				auto* form=df::Find(owner,key);
				if (!form) {
					form=df::CreateNew(owner,RE::FormType::kOMOD,
					    {{"source",edid},{"file",rule.file},{"slot",rule.slot}},key);
					if (form) (void)Apply(form->As<Mod>(),rule.effect);
				}
				auto* mod=form ? form->As<Mod>() : nullptr;
				if (!mod || !mod->attachPoint || mod->data.properties.size()!=1) return;
				df::Touch(form);
				auto* marker=mod->data.properties[0].type4Val.value1;
				if (!marker) return;
				for (const auto* name:{"Arc_Whip_Ember","Arc_Whip_Rime","Arc_Whip_Arc"})
					if (marker==SFCF::Forms::ByEditorID<RE::BGSKeyword>(name)) {
						aw::Fittings live;
						live.read(name);
						effect=live.core;
						break;
					}
			}
		}

		aw::Fittings WhipParts(RE::Actor* actor,ID weapon)
		{
			aw::Fittings parts;
			std::vector<ID> attachments;
			actor->ForEachEquippedItem([&](const RE::BGSInventoryItem& item) {
				using Result=RE::BSContainer::ForEachResult;
				if (!item.IsEquipped() || !item.object || item.object->GetFormID()!=weapon)
					return Result::kContinue;
				for (const auto& stack:item.stacks)
					for (auto id:Parts::AttachmentIDs(stack.extra.get())) attachments.push_back(id);
				if (item.instanceData) {
					if (auto* keys=item.instanceData->GetKeywordData())
						keys->ForEachKeyword([&](RE::BGSKeyword* kw) {
							if (kw) {
								auto edid=SFCF::EditorIDIndex::EditorIDOf(kw->GetFormID());
								if (!edid.empty()) parts.read(edid);
								else if (const char* id=kw->GetFormEditorID()) parts.read(id);
							}
							return Result::kContinue;
						});
				}
				return Result::kStop;
			});
			for (const auto id:attachments) WhipDatabase::Fit(parts,id);
			return parts;
		}

		bool FixedAnchor(RE::Actor* player,Point point,unsigned& id,bool acquire)
		{
			const auto eye=player->GetPosition()+Point{0,0,1.55f};
			auto dir=point-eye;
			const float range=dir.Unitize();
			if (!(range>.65f && range<=aw::Anchor::reach+.25f)) return false;
			auto hit=WorldRay::CastFor(player,eye+dir*.45f,point+dir*.10f);
			if (!hit.queried || !hit.hit || !(hit.point.GetDistance(point)<.12f) ||
			    Havok::OwnsBody(player,hit.body)) return false;
			Point pos{},axes[3]{};
			unsigned current{};
			if (!Havok::ContactFrame(Havok::NPWorldOf(player),hit.body,current,pos,axes,true)) return false;
			if (acquire) id=current;
			return current==id;
		}

		bool AimAnchor(RE::Actor* player,aw::Anchor& anchor)
		{
			Point hit{};
			if (!WorldRay::AimPoint(player,aw::Anchor::reach,hit)) return false;
			auto dir=hit-player->GetPosition();
			if (!(dir.z>=-.35f && dir.z<=3.5f)) return false;
			dir.z=0;
			const float span=dir.Unitize();
			if (!(span>1.6f && span<=aw::Anchor::reach) ||
			    !FixedAnchor(player,hit,anchor.body,true) ||
			    !GroundStep(player,player->GetPosition()+dir*.08f,dir)) return false;
			anchor.point={hit.x,hit.y,hit.z};
			anchor.active=true;
			return true;
		}

		bool ReelPlayer(RE::Actor* player,aw::State& w)
		{
			auto& a=w.anchor;
			if (w.previous>=aw::Anchor::release) return true;
			const Point point{a.point[0],a.point[1],a.point[2]};
			if (!FixedAnchor(player,point,a.body,false)) return false;
			auto dir=point-player->GetPosition();
			dir.z=0;
			const float range=dir.Unitize();
			if (!(range>.65f && range<=aw::Anchor::reach+.25f)) return false;
			float distance=a.distance(w.previous,w.age,range);
			while (distance>.0001f) {
				const float step=std::min(distance,.30f);
				const auto next=GroundStep(player,player->GetPosition()+dir*step,dir);
				if (!next) return false;
				player->SetPosition(*next,true);
				if (!(player->GetPosition().GetDistance(*next)<.035f)) return false;
				distance-=step;
			}
			return true;
		}

		void EndWhip(RE::Actor* player, bool complete=false)
		{
			delayedWhip.clear();
			auto& w=aw::state;
			if (player && w.move) {
				// A mesh-only stroke owns no animation layer to interrupt.
				whipHost.player=whipGraphStarted ? player : nullptr;
				whipHost.OnActionEnded(whipAction,complete?ag::Exit::complete:ag::Exit::interrupt);
				whipHost.player=nullptr;
			}
			w.stop();
			whipGraphStarted=false;
			whipHost.strikeWeapon={};
			if (!complete) {
				gesture={};
				bufferedWhip=aw::idle;
				followTime=0;
			}
		}

		void ReleaseWhip(RE::Actor* player)
		{
			EndWhip(player);
			aw::state={};
			if (capturingWhip) {
				Input::CaptureAetherguard(attack.key,false);
				Input::CaptureAetherguard(attack.pad,false);
				capturingWhip=false;
			}
		}

		void DriveWhip(RE::Actor* player, ID weapon, const ag::WeaponStats& stats, float dt, bool busy)
		{
			auto& w=aw::state;
			w.weapon=weapon;
			w.rig=aw::profile(weapon);
			w.tetherHeld=w.rig->tether && kick.Held();
			w.guard=guard.Held();
			if (!w.guard || !w.bound || w.stowed) w.loads.clear();
			else for (const auto& hit:blocks.impacts) if (w.loads.size()<8) w.loads.push_back(hit);
			const bool pressed=attack.Pressed();
			if (capturingWhip!=w.bound) {
				capturingWhip=w.bound;
				Input::CaptureAetherguard(attack.key,capturingWhip);
				Input::CaptureAetherguard(attack.pad,capturingWhip);
				EndWhip(player);
				return;
			}
			bool staggered=false;
			player->GetGraphVariableImplBool(RE::BSFixedString{"IsStaggering"},staggered);
			if (!w.bound || w.stowed || w.special || busy || w.guard || staggered || dt>.18f) return EndWhip(player);
			followTime=std::max(0.f,followTime-dt);
			auto key=std::exchange(w.request,0u);
			// An alternative for layouts where V also controls the camera.
			if (key==1 && w.tetherHeld) key=4;
			auto spendBlades=[&](float cost) {
				return !Essence::Exhausted() && Essence::Spend(player,cost);
			};
			// Only buffer in the recovery interval where form changes are locked.
			const bool recovery=w.move && gestureDegrees>0 && w.duration-w.age<aw::State::recoveryInput;
			const bool start=pressed && (!w.move || recovery) && !bufferedWhip;
			look.feed(gesture,start);
			if (w.move && pressed && !recovery && !w.shift(whipBladeCost,spendBlades))
				VmBridge::NotifyHud("Insufficient Arcane Essence to deploy whip blades");
			if (recovery && gesture.tracking && !attack.Held()) {
				bufferedWhip=gesture.resolve(false,w.move==aw::cut || w.move==aw::crack);
				gesture.tracking=false;
			}
			if (!w.move) {
				auto m=key==1?aw::crack:key==2?aw::wave:key==4?aw::hook:aw::idle;
				if (!m) m=bufferedWhip ? bufferedWhip : gesture.resolve(attack.Held(),followTime>0);
				if (!m) return;
				bufferedWhip=aw::idle;
				gesture.tracking=false;
				followTime=0;
				const auto& row=catalog.moves.find(aw::ids[m])->second;
				aw::Anchor anchor;
				if (key==4 && w.tetherHeld && !AimAnchor(player,anchor)) {
					VmBridge::NotifyHud("Aim at a fixed surface within 5 m over walkable ground");
					return;
				}
				auto price=ag::Price(stats,1.f,catalog.Cost(row.id));
				if (!price) return;
				if (NativeMelee::contact.queue &&
				    !whipHost.strikeWeapon.capture(player,weapon,false,MeleeMesh::WeaponRole::segmented)) return;
				w.begin(m,float(row.startup)*.001f,float(row.duration)*.001f);
				w.anchor=anchor;
				w.fittings=WhipParts(player,weapon);
				whipAction={w.sequence,row.id,row.cue,ag::Side::right};
				whipHost.priced=w.sequence;
				whipHost.strikeStats=*price;
				whipHost.damage=host.damage;
				whipHost.player=player;
				whipGraphStarted=whipHost.OnActionStarted(whipAction);
				// Some replacement graphs lack the custom cue. Keep only the
				// simulated whip stroke, never issue a second native attack.
				const bool busyArm=!whipGraphStarted && whipHost.WeaponAnimating();
				whipHost.player=nullptr;
				if (!whipGraphStarted) {
					bool locked=false,blocking=false;
					if (w.rig!=&aw::profiles[0] || busyArm ||
					    (player->GetGraphVariableImplBool(RE::BSFixedString{"bDontAllowAttack"},locked) && locked) ||
					    (player->GetGraphVariableImplBool(RE::BSFixedString{"IsBlocking"},blocking) && blocking))
						return EndWhip(player);
					REX::INFO("[AdaptiveWhip] mesh-only stroke {} sequence {}",row.id,w.sequence);
				}
				if (!w.deploy(whipBladeCost,spendBlades)) {
					EndWhip(player);
					VmBridge::NotifyHud("Insufficient Arcane Essence to deploy whip blades");
					return;
				}
				REX::INFO("[AdaptiveWhip] {} {} sequence {}",w.rig->stem,row.id,w.sequence);
			}
			w.previous=w.age;
			w.age=std::min(w.duration,w.age+dt);
			const auto ms=[](float t){return ag::Time(std::lround(1000*t));};
			whipHost.player=player;
			const bool paid=whipHost.Spend(whipAction,ms(w.previous),ms(w.age),ms(w.duration));
			whipHost.player=nullptr;
			if (!paid) return EndWhip(player);
			if (w.anchor.active && !ReelPlayer(player,w)) return EndWhip(player);
			if (w.age>=w.duration) {
				if (w.move==aw::cut || w.move==aw::crack) followTime=.55f;
				EndWhip(player,true);
			}
		}

		struct Kit
		{
			std::string key;
			std::string style;
			ag::Side side;
			std::string legacy{};
		};
		ag::Combinations combinations;

		ag::Combat combat{catalog, host};
		ag::Controls controls;
		std::map<ID, Kit> kits;
		std::mutex saveLock;
		std::string gyreLayout{GravityPoleaxe::Moves::defaults};
		std::map<std::string, std::string> selections;
		const Kit* equipped{};
		std::string currentStyle;
		double milliseconds{};
		ID cell{};

		// A fitted set occupies a single accessory slot. Only swap an already
		// worn set, never add items or evict a different mod's accessory.
		std::map<ID, ID> suitFits;
		ID bodyFit{};
		ag::Time checkFitAt{};

		void RegisterFits(const SFCF::Ini& ini)
		{
			if (!ini.GetBool(section, "bSwitchOwnedFits", true)) return;
			auto fit = [](ID local) -> ID {
				const ID id = SFCF::EditorIDIndex::RuntimeFormID("ArcaneConduit-Aetherguard.esm", local);
				return id && RE::TESForm::LookupByID<RE::TESObjectARMO>(id) ? id : 0;
			};
			bodyFit = fit(0x814);
			if (!bodyFit) return;
			if (const auto miner = fit(0x81C)) {
				for (ID suit : {0x26BF1, 0x5278E, 0x6AC00, 0x102E42, 0x25176B}) suitFits[suit] = miner;
			}
			if (const auto marine = fit(0x824)) {
				for (ID suit : {0xEF9AD, 0xEF9AE, 0xEF9AF, 0xEF9B0, 0x1F22BB, 0x257805,
						0x257808, 0x257809, 0x25780A, 0x398103, 0x398104, 0x398108, 0x39810A})
					suitFits[suit] = marine;
			}
			const ID tech = SFCF::EditorIDIndex::RuntimeFormID("X001Technician.esm", 0x9BE);
			if (const auto technician = fit(0x82C); technician && tech) suitFits[tech] = technician;
			for (const auto& [suit, overlay] : ini.GetSectionPairs("AetherguardFits")) {
				if (!overlay.starts_with("Arc_ARMO_Aetherguard_")) continue;
				auto* layer = SFCF::Forms::ByEditorID<RE::TESObjectARMO>(suit);
				auto* guards = SFCF::Forms::ByEditorID<RE::TESObjectARMO>(overlay);
				if (layer && guards) suitFits[layer->GetFormID()] = guards->GetFormID();
			}
		}

		void SwitchOwnedFit(RE::Actor* player, ag::Time now)
		{
			if (!bodyFit || now < checkFitAt || combat.GetPhase() != ag::Phase::idle) return;
			checkFitAt = now + 500;
			ID worn = 0, desired = 0;
			bool ambiguous = false;
			player->ForEachEquippedItem([&](const RE::BGSInventoryItem& item) {
				if (item.object && item.IsEquipped()) {
					const ID id = item.object->GetFormID();
					if (const auto it = suitFits.find(id); it != suitFits.end()) {
						if (desired && desired != it->second) ambiguous = true;
						desired = it->second;
					}
					if (id == bodyFit) worn = id;
					for (const auto& entry : suitFits) {
						if (id == entry.second) worn = id;
					}
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
			// Unknown equipment may have a manual fit. Leave it alone.
			if (!worn || !desired || worn == desired || ambiguous) return;
			RE::TESObjectARMO* armor = nullptr;
			RE::TBO_InstanceData* data = nullptr;
			player->ForEachInventoryItem([&](const RE::BGSInventoryItem& item) {
				if (item.object && item.object->GetFormID() == desired) {
					armor = item.object->As<RE::TESObjectARMO>();
					data = item.instanceData.get();
					return RE::BSContainer::ForEachResult::kStop;
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
			auto* mgr = RE::ActorEquipManager::GetSingleton();
			if (!armor || !mgr) return;
			RE::BGSObjectInstance instance{armor, data};
			checkFitAt = now + 3000;
			if (!mgr->EquipObject(player, instance, nullptr, false, true, false, true, false))
				REX::WARN("[Aetherguard] Fitted set {:08X} could not be equipped", desired);
		}

		void RegisterKit(ID id, Kit kit)
		{
			if (!id || !RE::TESForm::LookupByID<RE::TESObjectWEAP>(id)) {
				REX::WARN("[Aetherguard] Missing weapon {}", kit.key);
				return;
			}
			if (!catalog.styles.contains(kit.style)) {
				REX::WARN("[Aetherguard] Missing style {}, using default", kit.style);
				kit.style = "aetherguard:default";
			}
			kits.try_emplace(id, std::move(kit));
		}

		std::map<ID,const ag::Loadout*> staticGear;
		std::vector<const ag::Loadout*> dynamicGear;
		bool configured{};
		struct Equipment
		{
			ag::Footwear footwear{};
			bool basic{};
			bool bladeOnly{};
			ag::Combination combo{};
			Kit kit;
			ag::Gear stats;
			std::optional<ag::WeaponStats> melee;
			std::array<ID,6> items{}; // L/R fist, L/R foot, main, overlay
			bool bootsOnly{};
		};
		// Gameplay owns collision tests. The existing third-person callback
		// receives only a short-lived world pose, never an actor pointer.
		struct OrbitFrame {
			Point eye{};
			RE::NiMatrix3 basis{};
			float blend{};
			std::chrono::steady_clock::time_point expires{};
		} orbitFrame;
		std::mutex orbitLock;

		struct Poleaxe {
			GravityPoleaxe::Spin spin;
			using Heat=GravityPoleaxe::Heat;
			av::Handle heatAV{},ward{};
			RE::ActorValueInfo* thermal{};
			float heat{}, cooldown{}, trail{};
			Point previous{},edge{},socket{};
			bool sampled{},heldGrip{};
			std::map<ID,float> contacts;
			struct Flame { Point pos,velocity; float life,damage; ID cell; };
			std::vector<Flame> flames;
			std::map<ID,float> scorched;

			void storeHeat(RE::Actor* actor,float next) {
				if (next==heat) return;
				const int bucket=int(next/25);
				if (bucket>int(heat/25) || (heat>=100 && next<100)) {
					const int fill=std::clamp(int(next/12.5f),0,16);
					const auto bar=std::string(fill,'|')+std::string(16-fill,'.');
					const auto msg=std::format("Gyre  [{} : {}]  {}%{}",bar.substr(0,8),bar.substr(8),
					    int(next),next>100?"  OVERHEAT":"");
					(void)VmBridge::NotifyHud(msg.c_str());
				}
				heat=next;
				if (heatAV) av::Set(actor,heatAV,heat);
			}
			static void sparks(Point p,Point dir,float intensity) {
				const unsigned count=4+unsigned(10*intensity);
				if (auto mat=FLP::Catalog::Lookup("ember")) VisualFx::Overlay(p,dir,*mat,count,1.4f,.28f);
				if (auto mat=FLP::Catalog::Lookup("iron")) VisualFx::Overlay(p,dir,*mat,count,4.f,.11f);
			}
			void burn(RE::Actor* actor,float amount,Point p) {
				if (!(amount>0) || actor->IsDead()) return;
				const float resist=thermal?actor->GetActorValue(*thermal):0.f;
				const float factor=Heat::exposure(resist,ward?av::Get(actor,ward):0.f);
				sparks(p,Point{0,0,1},std::min(1.f,amount/20.f));
				if (factor>0) Kinetics::ApplyPressure(actor,amount*factor);
			}
			static bool enemy(RE::Actor* player,RE::Actor* victim) {
				return victim && victim!=player && !victim->IsDead() && !victim->IsDisabled() &&
				    victim->parentCell==player->parentCell && victim->IsHostileToActor(player) &&
				    !Apotheosis::Ignores(victim);
			}
			void wind(RE::Actor* player,float scale) {
				const bool ring=spin.rotor>.5f;
				const float cost=Heat::windCost(ring);
				if (cooldown>0 || heat<cost) return;
				const float damage=(12.f+24.f*Heat::excess(heat))*scale;
				const auto pos=player->GetPosition();
				const float yaw=player->GetAngleZ();
				const int count=ring?12:5;
				for (int i=0;i<count;++i) {
					const float angle=yaw+(ring?6.2831853f*i/count:.19f*(i-2));
					const Point dir{std::sin(angle),std::cos(angle),0};
					const Point from=pos+Point{0,0,ring?2.12f:1.2f};
					const Point start=from+dir*.92f;
					if (!Clear(player,from+dir*.38f,start)) continue;
					flames.push_back({start,dir*(ring?5.f:9.f)+Point{0,0,ring?-1.5f:0.f},
					    ring?.88f:1.f,damage,player->parentCell->GetFormID()});
				}
				if (!flames.empty()) {
					storeHeat(player,heat-cost);
					cooldown=1.15f;
				}
			}
			void tick(RE::Actor* player,float dt) {
				if (!player || !player->parentCell || player->IsDead() || !(dt>0 && dt<=.18f)) {
					flames.clear();
					return;
				}
				if (heatAV) heat=std::clamp(av::Get(player,heatAV),0.f,200.f);
				if (!spin.active || spin.age<.24f) storeHeat(player,Heat::advance(heat,dt,0,0));
				cooldown=std::max(0.f,cooldown-dt);
				auto decay=[dt](auto& map) {
					for (auto it=map.begin();it!=map.end();) {
						if ((it->second-=dt)<=0) it=map.erase(it);
						else ++it;
					}
				};
				decay(contacts);
				decay(scorched);
				if (flames.empty()) return;
				auto nearby=Targeting::HostilesNearPoint(player,player->GetPosition(),22.f);
				nearby.push_back(player);
				std::erase_if(flames,[&](Flame& f) {
					if (f.cell!=player->parentCell->GetFormID()) return true;
					const float slice=std::min(dt,f.life);
					const auto end=f.pos+f.velocity*slice;
					auto ray=WorldRay::CastFor(player,f.pos,end);
					if (!ray.queried) return true;
					const auto to=ray.hit?ray.point:end;
					if (!(to.GetDistance(f.pos)<=end.GetDistance(f.pos)+.025f)) return true;
					if (auto mat=FLP::Catalog::Lookup("ember"))
						VisualFx::Overlay(f.pos,f.velocity,*mat,5,f.velocity.Length(),slice+.055f);
					for (auto* v:nearby) {
						if (v!=player && !enemy(player,v)) continue;
						const auto skin=AstralFire::OrbContact(v,f.pos,to,.18f,false);
						const auto shield=AstralFire::OrbContact(v,f.pos,to,.18f,true);
						if (shield<=1 && shield<=skin) return true;
						if (skin>1) continue;
						if (!scorched.contains(v->GetFormID())) {
							scorched[v->GetFormID()]=.36f;
							burn(v,f.damage,to);
							if (v!=player && !v->IsDead()) (void)Motion::Push(v,f.velocity*.45f);
						}
						return true;
					}
					f.pos=end;
					return ray.hit || (f.life-=dt)<=0;
				});
			}

			std::array<ID,6> required{};
			av::Handle power{},drain{},rise{};
			struct Pose {
				RE::NiPointer<RE::NiAVObject> node;
				RE::NiMatrix3 rest{},last{};
				Point offset{},placed{};
				float restScale{},shownScale{};
				void update() {
					RE::NiUpdateData data{};
					(void)node->UpdateWorldData(&data);
					(void)node->UpdateTransformAndBounds(&data);
				}
				void clear() {
					if (!node) return;
					// Animation may already have supplied a fresh pose.
					if (node->parent) {
						if (!std::memcmp(&node->local.rotate,&last,sizeof(last)))
							node->local.rotate=rest;
						if (node->local.translate.GetDistance(placed)<.0001f) node->local.translate=offset;
						if (shownScale>0 && node->local.scale==shownScale) node->local.scale=restScale;
						update();
					}
					node.reset();
				}
				void apply(RE::NiAVObject* part,const RE::NiMatrix3& yaw,const Point* position,float projection=0) {
					if (!part || !part->parent || !(part->parent->world.scale>.001f)) return;
					node.reset(part);
					rest=node->local.rotate;
					offset=node->local.translate;
					const auto& parent=node->parent->world;
					restScale=node->local.scale;
					shownScale=projection/parent.scale;
					if (shownScale>0) node->local.scale=shownScale;
					const auto inverse=parent.rotate.Transpose();
					last=node->local.rotate=inverse*yaw*(position?RE::NiMatrix3::IDENTITY:parent.rotate*rest);
					placed=node->local.translate=position?inverse*(*position-parent.translate)*(1.f/parent.scale):offset;
					update();
				}
			} body, blades[2][9];

			struct Recoil {
				GravityPoleaxe::GuardBreak clock;
				Pose pose;
				ID cell{};
			};
			std::map<ID,Recoil> recoil;
			bool exposed(ID id) const {
				const auto it=recoil.find(id);
				return it!=recoil.end() && it->second.clock.exposed();
			}
			static void dropGuard(RE::Actor* actor) {
				bool blocking=false;
				if (actor->GetGraphVariableImplBool(RE::BSFixedString{"IsBlocking"},blocking) && blocking)
					(void)actor->NotifyAnimationGraphImpl(RE::BSFixedString{"BlockStop"});
			}
			bool blocked(RE::Actor* player,const MeleeMesh::Hit& hit) {
				auto* actor=hit.actor;
				const ID id=actor->GetFormID();
				if (exposed(id)) return hit.shield; // steel still stops steel
				bool native=false;
				const float yaw=actor->GetAngleZ();
				const Point toward{std::sin(yaw),std::cos(yaw),0};
				if (!hit.shield && (toward.Dot(player->GetPosition()-actor->GetPosition())<=0 ||
				    !(NpcGuarding(id,ag::Height::high) || NpcGuarding(id,ag::Height::low) ||
				      (actor->GetGraphVariableImplBool(RE::BSFixedString{"IsBlocking"},native) && native)))) return false;
				if (!recoil.contains(id)) {
					recoil[id].cell=actor->parentCell->GetFormID();
					dropGuard(actor);
					(void)actor->NotifyAnimationGraphImpl(RE::BSFixedString{"staggerStart"});
				}
				return true;
			}
			void updateRecoil(RE::Actor* pc,float dt) {
				for (auto it=recoil.begin();it!=recoil.end();) {
					auto& r=it->second;
					auto* actor=RE::TESForm::LookupByID<RE::Actor>(it->first);
					r.clock.age+=dt;
					r.pose.clear();
					if (!pc || !pc->parentCell || !actor || actor->IsDead() || actor->IsDisabled() ||
					    actor->parentCell!=pc->parentCell || pc->parentCell->GetFormID()!=r.cell || r.clock.ready()) {
						it=recoil.erase(it);
						continue;
					}
					if (r.clock.exposed()) dropGuard(actor);
					if (r.clock.age<GravityPoleaxe::GuardBreak::turn) {
						RE::NiPointer<RE::NiAVObject> model;
						{
							const auto lock=actor->loadedData.LockRead();
							if (*lock) model=(*lock)->data3D;
						}
						if (model) {
							RE::NiQuaternion q;
							RE::NiMatrix3 turn;
							q.FromAngleAxis(r.clock.yaw(),Point{0,0,1});
							q.ToMatrix(turn);
							r.pose.apply(model->GetObjectByName(RE::BSFixedString{"COM"}),turn,nullptr);
						}
					}
					++it;
				}
			}
			void clearPose() {
				for (auto& view:blades) for (auto& p:view) p.clear();
				body.clear();
			}
			GravityPoleaxe::Momentum momentum;
			Point headingVector{},lastCoast{};
			float releaseYaw{};
			bool pending{};
			GravityPoleaxe::Descent descent;
			float lastAltitude{};
			GravityPoleaxe::Orbit orbit;
			Point lookAhead{};
			void frameSpin(RE::Actor* player,float dt) {
				orbit.update(dt,spin.rotor);
				const auto feet=player->GetPosition();
				auto travel=sampled?feet-previous:Point{};
				travel.z=0;
				const float moved=travel.Unitize();
				if (!(moved>.0001f && moved<dt*32.f)) travel={};
				const auto lead=travel*std::min(.62f,moved*.055f/dt);
				lookAhead+=(lead-lookAhead)*(1.f-std::exp(-6.f*dt));
				const float yaw=player->GetAngleZ(), pitch=orbit.pitch(player->GetAngleX());
				const Point right{std::cos(yaw),-std::sin(yaw),0};
				const Point forward{std::sin(yaw)*std::cos(pitch),std::cos(yaw)*std::cos(pitch),-std::sin(pitch)};
				const Point up=right.Cross(forward);
				const auto basis=RE::NiMatrix3(right.x,forward.x,up.x,0.f,
				    right.y,forward.y,up.y,0.f,right.z,forward.z,up.z,0.f);
				const auto focus=feet+Point{0,0,1.02f+.25f*orbit.rotor}+lookAhead;
				float room=orbit.distance();
				for (auto offset:{Point{},right*.18f,right*-.18f,up*.15f,up*-.15f}) {
					const auto start=focus+offset;
					const auto ray=WorldRay::CastFor(player,start,start-forward*room);
					if (!ray.queried) {room=0; break;}
					if (ray.hit && !Havok::OwnsBody(player,ray.body))
						room=std::min(room,ray.point.GetDistance(start)-.24f);
					if (room<1.05f) break;
				}
				OrbitFrame frame{};
				if (room>=1.05f) {
					frame.eye=focus-forward*orbit.clip(dt,room);
					frame.basis=basis;
					frame.blend=orbit.ease();
					frame.expires=std::chrono::steady_clock::now()+std::chrono::milliseconds(140);
				}
				std::scoped_lock lock(orbitLock);
				orbitFrame=frame;
			}
			bool spinCamera{},restoreFirst{};
			float cameraWait{};
			bool thirdPerson(float dt) {
				auto* camera=RE::PlayerCamera::GetSingleton();
				if (!camera || !camera->cameraRoot) return false;
				if (!spinCamera) {
					restoreFirst=camera->IsInFirstPerson() || camera->QCameraEquals(RE::CameraState::kIronSights);
					spinCamera=true;
				}
				if (camera->IsInThirdPerson()) { cameraWait=0; return true; }
				clearPose();
				if (cameraWait==0 && (camera->IsInFirstPerson() || camera->QCameraEquals(RE::CameraState::kIronSights)))
					camera->ForceThirdPerson();
				cameraWait+=dt;
				if (cameraWait>1.f) reset();
				return false;
			}
			void restoreView() {
				{
					std::scoped_lock lock(orbitLock);
					orbitFrame={};
				}
				orbit={};
				lookAhead={};
				spinCamera=false;
				cameraWait=0;
				if (!restoreFirst || SFCF::WorldGate::Paused()) return;
				auto* camera=RE::PlayerCamera::GetSingleton();
				if (!camera || !camera->cameraRoot) return;
				if (camera->QCameraEquals(RE::CameraState::kPCTransition)) return;
				// Never replace a dialogue, photo, spaceship or other special camera.
				restoreFirst=false;
				if (camera->IsInThirdPerson()) camera->ForceFirstPerson();
			}
			void reset() { clearPose(); restoreView(); descent={}; thrust=0; spin={}; sampled=false; pending=false; momentum={}; }
			bool dragFree(RE::Actor* player) const {
				return momentum.speed>0 && PlanetContext::AirDensity()<=0 && Airborne(player);
			}
			void coast(RE::Actor* player,float dt,bool powered=true) {
				// Measure native movement since the previous committed step. Leave
				// both stick and keyboard free. Visual COM yaw never steers the player.
				auto input=player->GetPosition()-lastCoast;
				input.z=0;
				const float yaw=player->GetAngleZ();
				const float heading=std::atan2(headingVector.x,headingVector.y);
				const float length=input.Length();
				const float desiredYaw=length>.002f && length<dt*15.f ?
				    std::atan2(input.x,input.y) : heading+yaw-releaseYaw;
				const float actual=powered?GravityPoleaxe::Momentum::steer(heading,desiredYaw,dt):heading;
				headingVector={std::sin(actual),std::cos(actual),0};
				releaseYaw=yaw;
				const bool airborne=Airborne(player);
				const float drag=GravityPoleaxe::Momentum::resistance(!airborne,PlanetContext::AirDensity());
				float move=momentum.advance(dt,drag,!airborne);
				while (move>.0001f) {
					const float distance=std::min(.30f,move);
					const auto feet=player->GetPosition();
					const auto desired=feet+headingVector*distance;
					std::optional<Point> next;
					if (airborne) {
						next=FlightStep(player,desired,headingVector);
					} else next=GroundStep(player,desired,headingVector);
					if (!next) { momentum.speed=0; break; }
					player->SetPosition(*next,true);
					if (player->GetPosition().GetDistance(*next)>.035f) { momentum.speed=0; break; }
					move-=distance;
				}
				lastCoast=player->GetPosition();
			}

			void showCooling(RE::Actor* player) {
				if (spin.active && spin.age>=.24f) return;
				for (auto& slot:blades) slot[3].clear();
				if (!(heat>0)) return;
				RE::NiPointer<RE::NiAVObject> model;
				{
					const auto lock=player->loadedData.LockRead();
					if (*lock) model=(*lock)->data3D;
				}
				auto* view=Muzzle::ViewModel(player);
				for (unsigned i=0;i<2;++i) {
					auto* root=i?view:model.get();
					if (!root || (i && root==model.get())) continue;
					auto* hand=root->GetObjectByName(RE::BSFixedString{"Weapon"});
					auto* part=hand?hand->GetObjectByName(RE::BSFixedString{"GyreHeat"}):nullptr;
					if (!part || !part->parent) continue;
					const auto& parent=part->parent->world;
					const auto at=parent.translate+parent.rotate*Point{0,.0018f*heat*parent.scale,0};
					blades[i][3].apply(part,parent.rotate,&at);
				}
			}
			void animate(RE::Actor* player,const Point* thrustCenter=nullptr,const RE::NiMatrix3* aim=nullptr) {
				clearPose();
				RE::NiPointer<RE::NiAVObject> model;
				{
					const auto lock=player->loadedData.LockRead();
					if (*lock) model=(*lock)->data3D;
				}
				auto rotate=[](float angle) {
					RE::NiQuaternion q;
					q.FromAngleAxis(angle,Point{0,0,1});
					RE::NiMatrix3 m;
					q.ToMatrix(m);
					return m;
				};
				const float heading=-player->GetAngleZ()+spin.phase;
				if (model && !aim) body.apply(model->GetObjectByName(RE::BSFixedString{"COM"}),rotate(spin.phase),nullptr);
				using Rotor=GravityPoleaxe::Rotor;
				const float deploy=aim?0.f:Rotor::deployment(spin.rotor);
				RE::NiQuaternion cone;
				cone.FromAngleAxis(Rotor::cone(spin.rotor,descent.active?descent.flareAngle:0.f),Point{1,0,0});
				RE::NiMatrix3 tilt;
				cone.ToMatrix(tilt);
				const auto turn=aim?*aim:rotate(heading+spin.bladePhase)*tilt;
				auto* grip=model?model->GetObjectByName(RE::BSFixedString{"Weapon"}):nullptr;
				const auto pos=player->GetPosition();
				heldGrip=grip && grip->world.translate.GetDistance(pos)<2.5f;
				socket=heldGrip?grip->world.translate:pos+rotate(heading)*Point{.34f,.43f,1.1f};
				const auto center=thrustCenter?*thrustCenter:socket*(1.f-spin.rotor)+(pos+Point{0,0,2.33f})*spin.rotor;
				heldGrip=heldGrip && center.GetDistance(socket)<.12f;
				edge=center+turn*Point{.21f,.94f,0};
				const auto indicator=center+turn*Point{0,.0018f*heat,0};
				auto* view=aim?Muzzle::ViewModel(player):nullptr;
				const char* names[]{"GyreSteel","GyreGrip","GyreFlux","GyreHeat","GyrePoint","GyreEdge",
				    "GyreRotor1","GyreRotor2","GyreRotor3"};
				for (unsigned i=0;i<2;++i) {
					auto* root=i?view:model.get();
					if (!root || (i && root==model.get())) continue;
					auto* hand=root->GetObjectByName(RE::BSFixedString{"Weapon"});
					if (!hand) continue;
					for (unsigned j=0;j<6;++j)
						blades[i][j].apply(hand->GetObjectByName(RE::BSFixedString{names[j]}),turn,j==3?&indicator:&center);
					// Yaw each projection in world space about the vertical hub axis.
					// Rotating in the already tilted local plane would dip the opposite tip.
					if (deploy>.001f) for (unsigned j=1;j<=3;++j)
						blades[i][5+j].apply(hand->GetObjectByName(RE::BSFixedString{names[5+j]}),
						    rotate(Rotor::quarter*float(j))*turn,&center,deploy);
				}
			}

			// The contact catalog and render geometry share the same quantized vertices.
			static std::optional<Point> localTip() {
				static const auto apex=[]()->std::optional<Point> {
					WeaveSkin::Catalog source("Data/SFSE/Plugins/ArcaneConduit/MeleeMeshes/Gyre.bin");
					auto shape=source.Find("GyreContact\x1fGyrePoint");
					if (!shape || shape->indices.empty()) return {};
					Point best{};
					for (auto i:shape->indices) {
						const auto v=shape->Local(i);
						if (v.y>best.y) best=Point{float(v.x),float(v.y),float(v.z)};
					}
					if (!(best.y>.4f && best.y<3.f)) return {};
					return best;
				}();
				return apex;
			}

			template<class Resolve>
			void strikeMesh(RE::Actor* player,bool pointOnly,Resolve resolve) {
				// Let Aetherguard resolve swept triangles against the equipped
				// shield and skinned body. A missing surface cannot score a hit.
				auto* part=blades[0][4].node.get();
				if (!part || !part->parent) return;
				auto* hand=part->parent;
				while (hand->parent && std::string_view(hand->name.c_str()?hand->name.c_str():"")!="Weapon")
					hand=hand->parent;
				if (!hand->parent) return;
				MeleeMesh::query(player,nullptr,hand,"GyreContact",
				    [pointOnly](std::string_view name){return name=="GyrePoint" || (!pointOnly && name=="GyreEdge");},
				    resolve,false,0.f);
			}
			std::optional<Point> castPoint(RE::Actor* player) {
				RE::NiPointer<RE::NiAVObject> model;
				{
					const auto lock=player->loadedData.LockRead();
					if (*lock) model=(*lock)->data3D;
				}
				for (auto* root:{Muzzle::ViewModel(player),model.get()}) {
					auto* hand=root?root->GetObjectByName(RE::BSFixedString{"Weapon"}):nullptr;
					auto* axe=hand?hand->GetObjectByName(RE::BSFixedString{"GyrePoint"}):nullptr;
					if (!axe || !(axe->world.scale>.01f)) continue;
					const auto& world=axe->world;
					const auto local=localTip();
					if (!local) return {};
					const auto apex=world.translate+world.rotate*(*local*world.scale);
					if (!(apex.GetDistance(player->GetPosition())<4.5f)) continue;
					auto shaft=apex-world.translate;
					if (!(shaft.Unitize()>.45f) || !Clear(player,world.translate+shaft*.08f,apex)) return {};
					return apex;
				}
				return {};
			}

			template<class Pay>
			void fire(RE::Actor* player,char move,float strength,Pay pay) {
				using Grid=GravityPoleaxe::Moves;
				if (!(strength>0)) return;
				if (move=='6') {
					// Optional legacy catalog spell uses the normal engine caster.
					if (auto* spell=SpellForms::Get("form:Gravlance",false,strength)) {
						auto* target=Targeting::PickSpellTarget(player,spell);
						if (target && target!=player && enemy(player,target) && Visible(player,target) && pay(15))
							(void)VmBridge::CastSpell(player,spell,target);
					}
					return;
				}
				if (move<'0' || move>'3') return;
				const auto origin=castPoint(player);
				if (!origin) return;
				const unsigned mode=move-'0';
				const auto shot=Grid::shots[mode];
				const float yaw=player->GetAngleZ(),pitch=player->GetAngleX();
				const float flat=std::cos(pitch);
				const Point aim{std::sin(yaw)*flat,std::cos(yaw)*flat,-std::sin(pitch)};
				// The elevated orbit looks at the player. Preserve the player's
				// independent aim for a mid-spin release.
				auto dir=spinCamera?aim:Muzzle::Converge(player,*origin,aim);
				if (!(dir.Unitize()>.1f)) return;
				const auto ray=WorldRay::CastFor(player,*origin,*origin+dir*shot.range);
				if (!ray.queried) return;
				float reach=ray.hit?ray.point.GetDistance(*origin):shot.range;
				if (!(reach>.05f && reach<=shot.range+.05f)) return;
				RE::Actor* target=nullptr;
				const auto end=*origin+dir*reach;
				double first=2;
				for (auto* victim:Targeting::HostilesNearPoint(player,player->GetPosition(),shot.range+5.f)) {
					if (!enemy(player,victim)) continue;
					const auto shield=AstralFire::OrbContact(victim,*origin,end,.055f,true,true);
					const auto skin=AstralFire::OrbContact(victim,*origin,end,.055f,false,true);
					if (shield<=1 && shield<=first) { first=shield; target=nullptr; }
					if (skin<=1 && skin<first) { first=skin; target=victim; }
				}
				if (first<=1) reach*=float(first);
				if (!pay(shot.cost)) return;
				if (auto mat=FLP::Catalog::Lookup("vortex_mist")) {
					VisualFx::Overlay(*origin,dir,*mat,24,reach*5.f,.20f);
					VisualFx::OverlayBurst(*origin+dir*reach,*mat,.16f);
				}
				if (auto mat=FLP::Catalog::Lookup("plasma"))
					VisualFx::Overlay(*origin,dir,*mat,12,reach*8.f,.125f);
				if (!target) return;
				Kinetics::ApplyPressure(target,shot.damage*strength);
				if (!target->IsDead()) (void)Motion::Push(target,Grid::impulse(mode,dir)*std::min(strength,2.f));
			}

			char thrust{};
			float thrustAge{};
			Point thrustAxis{},thrustBase{};
			RE::NiMatrix3 thrustRotation{};
			bool struck{};
			void startThrust(RE::Actor* player,char mode) {
				const float yaw=player->GetAngleZ(), pitch=player->GetAngleX();
				const float flat=std::cos(pitch);
				thrustBase=Point{.12f*std::cos(yaw),-.12f*std::sin(yaw),1.28f};
				thrustAxis=Muzzle::Converge(player,player->GetPosition()+thrustBase,
				    {std::sin(yaw)*flat,std::cos(yaw)*flat,-std::sin(pitch)});
				if (!(thrustAxis.Unitize()>.1f)) return;
				auto right=thrustAxis.Cross(Point{0,0,1});
				if (right.Unitize()<.01f) right={std::cos(yaw),-std::sin(yaw),0};
				const auto up=right.Cross(thrustAxis);
				thrustRotation=RE::NiMatrix3(right.x,thrustAxis.x,up.x,0.f,
				    right.y,thrustAxis.y,up.y,0.f,right.z,thrustAxis.z,up.z,0.f);
				thrustAge=0;
				struck=false;
				thrust=mode;
			}
			template<class Pay>
			void advanceThrust(RE::Actor* player,float dt,float damage,float strength,Pay pay) {
				using Grid=GravityPoleaxe::Moves;
				const float before=thrustAge;
				thrustAge+=dt;
				if (thrustAge>=Grid::recovery) return reset();
				const bool peak=before<Grid::extension && thrustAge>=Grid::extension;
				const auto base=player->GetPosition()+thrustBase;
				const auto end=base+thrustAxis*Grid::tipReach(peak?Grid::extension:thrustAge);
				const auto local=localTip();
				if (!local) return reset();
				const auto center=end-thrustRotation*(*local);
				animate(player,&center,&thrustRotation);
				if (before>=Grid::extension) return;
				if (struck) {
					if (peak && thrust=='8') fire(player,'1',strength,pay);
					return;
				}
				double earliest=2;
				RE::Actor* victim=nullptr;
				Point at{};
				strikeMesh(player,true,[&](const MeleeMesh::Hit& hit) {
					if (hit.time<earliest && enemy(player,hit.actor)) {
						earliest=hit.time;
						victim=hit.shield?nullptr:hit.actor;
						at=hit.point;
					}
					return false;
				});
				if (earliest<=1) {
					if (!victim) return reset();
					Kinetics::ApplyPressure(victim,damage*1.18f);
					burn(victim,22.f*Heat::excess(heat),at);
					struck=true;
				}
				if (peak && thrust=='8') fire(player,'1',strength,pay);
			}

			bool descend(RE::Actor* player,float dt) {
				if (!(dt>0 && dt<=.18f) || player->IsInZeroGravity()) {reset();return true;}
				if (!descent.active) {
					REX::INFO("[Gyre] Autorotation lift={} z={}",spin.lift,lastAltitude);
					descent.begin(lastAltitude);
				}
				if (!thirdPerson(dt)) return true;
				if (momentum.speed>0) coast(player,dt,false);
				const auto feet=player->GetPosition();
				if (std::abs(feet.z-descent.altitude)>1.5f) { reset(); return true; }
				float gap=2.f;
				for (auto side:{Point{},Point{.16f,0,0},Point{-.16f,0,0},Point{0,.16f,0},Point{0,-.16f,0}}) {
					const auto ray=WorldRay::CastFor(player,feet+side+Point{0,0,.20f},feet+side-Point{0,0,2.f});
					if (!ray.queried) { reset(); return true; }
					if (ray.hit && ray.normal.z>.45f && !Havok::OwnsBody(player,ray.body))
						gap=std::min(gap,feet.z-ray.point.z);
				}
				const float target=descent.step(dt,gap,spin);
				const bool landed=gap<=.055f || target<=feet.z-gap+.04f;
				if (landed) {
					REX::INFO("[Gyre] Touchdown gap={} z={}",gap,feet.z);
					if (gap>.055f) player->SetPosition(feet+Point{0,0,.04f-gap},true);
					if (!auxiliary.Held() || Essence::Exhausted()) reset();
					else {
						descent.active=false;
						spin.rotor=spin.lift=spin.launch=spin.bladePhase=0;
						sampled=false;
						clearPose();
					}
					return true;
				}
				const float correction=std::clamp(target-feet.z,-.28f,.30f);
				if (correction>0 && !Clear(player,feet+Point{0,0,1.68f},feet+Point{0,0,1.98f+correction})) {
					reset();
					return true;
				}
				player->SetPosition(feet+Point{0,0,correction},true);
				descent.altitude=player->GetPosition().z;
				frameSpin(player,dt);
				animate(player);
				previous=player->GetPosition();
				storeHeat(player,Heat::advance(heat,dt,0,0));
				return true;
			}

			bool alternate{};
			bool drive(RE::Actor* player,const Equipment& gear,float dt,bool press,bool busy,bool gust,bool kickTap) {
				if (!spin.active && !press && !thrust) {
					if (momentum.speed>0 && dt>0 && dt<=.18f && !busy) coast(player,dt,false);
					else momentum={};
					return false;
				}
				bool stagger=false;
				player->GetGraphVariableImplBool(RE::BSFixedString{"IsStaggering"},stagger);
				using State=GravityPoleaxe::Spin;
				using Grid=GravityPoleaxe::Moves;
				const auto layout=PoleaxeMoves({});
				if (!spin.active && press) alternate=kick.Held() || kickTap;
				auto sustain=[&](float dt){return Grid::sustain(dt,spin.rotor,layout[4],layout[5]);};
				auto value=[&](av::Handle h){return h?av::Get(player,h):1.f;};
				auto pay=[&](float amount){
					float cost=amount*value(drain);
					return cost==0 || (!Essence::Exhausted() && Essence::Spend(player,cost));
				};
				if (thrust) {
					if (busy || stagger || !(dt>0 && dt<=.18f) || !gear.melee || !GravityPoleaxe::paired(gear.items,required))
						reset();
					else advanceThrust(player,dt,gear.melee->damage,value(power),pay);
					return true;
				}
				if (!kick.Held()) descent.lockLift=false;
				if (descent.active) return descend(player,dt);
				const bool wantsLift=!descent.lockLift && (kick.Held() || spin.launch>0);
				if (spin.lift>0 && (!wantsLift || !auxiliary.Held() || busy || stagger))
					return descend(player,dt);
				const bool carrying=momentum.retract>0 || momentum.speed>0;
				if (carrying) {
					if (busy || stagger || !(dt>0 && dt<=.18f)) { reset(); return true; }
					if (!auxiliary.Held() || !pay(sustain(dt))) {
						if (spin.lift>0) return descend(player,dt);
						// Propulsion and steering require Essence. Inertia does not.
						if (dragFree(player)) {
							clearPose();
							restoreView();
							spin={};
							sampled=false;
							momentum.retract=0;
							coast(player,dt,false);
						} else reset();
						return true;
					}
					const bool retracting=momentum.retract>0;
					coast(player,dt);
					if (retracting) {
						if (kick.Held() || kickTap) spin.launch=.89f;
						if (momentum.retract>0) return true;
					}
				}
				const float lastAge=spin.age;
				const auto action=spin.step(dt,press,auxiliary.Held(),spin.liftInput(dt,false,kick.Held() && !descent.lockLift,false),
				    busy || stagger || !gear.melee || gear.stats.leftPrimary || !GravityPoleaxe::paired(gear.items,required));
				if (action==State::idle) return false;
				if (action==State::cast) {
					const char move=layout[alternate?1:0];
					reset();
					if (move=='7' || move=='8') startThrust(player,move);
					else fire(player,move,value(power),pay);
				} else if (action==State::stop) reset();
				else if (action!=State::winding) {
					if (lastAge<.24f) REX::INFO("[Gyre] Whirlwind started");
					if (!thirdPerson(dt)) return true;
					if (!carrying && !pay(sustain(spin.age-std::max(lastAge,.24f)))) {
						if (spin.lift>0) return descend(player,dt);
						reset();
						return true;
					}
					const auto pos=player->GetPosition();
					const float liftRate=Grid::rate(layout[5]);
					using Rotor=GravityPoleaxe::Rotor;
					const float dz=std::min(3.f*liftRate-spin.lift,dt*Rotor::thrust(spin.rotor)*std::min(5.f,2.6f*liftRate*value(rise)));
					if (dz>0 && !player->IsInZeroGravity()) {
						bool safe=true;
						for (auto offset:{Point{},Point{.32f,0,0},Point{-.32f,0,0},Point{0,.32f,0},Point{0,-.32f,0}})
							safe &= Clear(player,pos+offset+Point{0,0,1.65f},pos+offset+Point{0,0,Rotor::ceiling()+dz});
						for (int i=0;safe && i<8;++i) {
							const float a=float(i)*Rotor::quarter*.5f;
							safe=Clear(player,pos+Point{0,0,2.33f+dz},
							    pos+Point{Rotor::span*std::cos(a),Rotor::span*std::sin(a),Rotor::ceiling()+dz});
						}
						if (safe) {
							player->SetPosition(pos+Point{0,0,dz},true);
							lastAltitude=player->GetPosition().z;
							if (spin.lift==0 && lastAltitude>pos.z)
								REX::INFO("[Gyre] Lift started z={}",pos.z);
							spin.lift+=std::max(0.f,lastAltitude-pos.z);
							if (spin.lift>=3.f*liftRate-.001f) {
								REX::INFO("[Gyre] Autorotation lift={} z={}",spin.lift,lastAltitude);
								descent.begin(lastAltitude);
							}
						} else if (spin.lift>0) return descend(player,dt);
						else { spin.rotor=0; descent.lockLift=true; }
					}
					frameSpin(player,dt);
					animate(player);
					const float slice=spin.age-std::max(lastAge,.24f);
					const float distance=sampled?previous.GetDistance(pos):0.f;
					const float radians=slice*((spin.age<.85f?16.f:10.f)+12.f*spin.rotor);
					storeHeat(player,Heat::advance(heat,slice,distance,radians));
					const float excess=Heat::excess(heat);
					if (heat>75.f && (trail-=dt)<=0) {
						sparks(edge,Point{0,0,1},excess);
						trail=.09f;
					}
					if (heldGrip && excess>0 && action==State::strike) burn(player,6.f*excess,socket);
					if (player->IsDead()) { reset(); return true; }
					if (gust) {
						const auto release=layout[spin.rotor>.5f?3:2];
						if (release=='4' || release=='5') wind(player,value(power));
						else if (cooldown<=0) {
							fire(player,release,value(power),pay);
							cooldown=.32f;
						}
					}
					previous=pos;
					sampled=true;
					strikeMesh(player,false,[&](const MeleeMesh::Hit& hit) {
						auto* victim=hit.actor;
						if (!enemy(player,victim) || contacts.contains(victim->GetFormID())) return false;
						contacts[victim->GetFormID()]=.30f;
						if (blocked(player,hit)) return false;
						Kinetics::ApplyPressure(victim,gear.melee->damage*.55f*value(power)*Grid::rate(layout[4]));
						burn(victim,22.f*excess,hit.point);
						auto inward=pos-victim->GetPosition();
						inward.z=0;
						if (!victim->IsDead() && inward.Unitize()>1.f)
							(void)Motion::Push(victim,inward*2.f+Point{0,0,.4f+spin.rotor});
						return false;
					});
				}
				return true;
			}
		} poleaxe;

		void DeclarePoleaxe(av::Handle power,av::Handle drain,av::Handle rise) {
			poleaxe.thermal=SFCF::Forms::ByEditorID<RE::ActorValueInfo>("ENV_Resist_Thermal");
			auto pool=[](const char* name,float limit) {
				av::Declaration d;
				d.name=name;
				d.source="Aetherguard";
				d.minValue=d.defaultValue=0.f;
				d.maxValue=limit;
				if (!av::Find(name)) (void)av::Declare(d);
				return av::Find(name);
			};
			poleaxe.heatAV=pool("GravityPoleaxeHeat",200.f);
			poleaxe.ward=pool("GravityPoleaxeFireWard",100.f);
			poleaxe.power=power;
			poleaxe.drain=drain;
			poleaxe.rise=rise;
			auto guardID=[](ID local){return SFCF::EditorIDIndex::RuntimeFormID("ArcaneConduit-Aetherguard.esm",local);};
			poleaxe.required={guardID(0x801),0,guardID(0x805),guardID(0x804),
			    SFCF::EditorIDIndex::RuntimeFormID("ArcaneConduit-GravityPoleaxe.esm",0x800),0};
		}
		Equipment current;

		const ag::Loadout* Mapping(RE::TESForm* form)
		{
			if (auto it=staticGear.find(form->GetFormID()); it!=staticGear.end()) return it->second;
			if ((form->GetFormID()>>24)==0xff && SFCF::DynamicForms::Available()) {
				for (auto* row : dynamicGear)
					if (SFCF::DynamicForms::Find(row->provider,row->key)==form) return row;
			}
			return nullptr;
		}

		std::string Stable(RE::TESForm* form)
		{
			if (!form) return {};
			if (const auto* row=Mapping(form)) return row->id;
			if (const auto it=kits.find(form->GetFormID()); it!=kits.end()) return it->second.key;
			return SFCF::VirtualIds::NameString(form->GetFormID());
		}

		ag::WeaponStats Stats(const RE::BGSInventoryItem& item, RE::TESObjectWEAP* weapon)
		{
			auto* data=item.instanceData ? reinterpret_cast<RE::TESObjectWEAPInstanceData*>(item.instanceData.get())
			                             : weapon->weaponData.get();
			ag::WeaponStats value;
			const auto* general=data && data->WeapDataGeneral ? data->WeapDataGeneral :
			    weapon->weaponData ? weapon->weaponData->WeapDataGeneral : nullptr;
			if (general && std::isfinite(general->baseWeight) && general->baseWeight>0)
				value.kg=general->baseWeight;
			if (data && data->WeaponDamage) value.damage=data->WeaponDamage->attackDamage;
			else if (weapon->weaponData && weapon->weaponData->WeaponDamage)
				value.damage=weapon->weaponData->WeaponDamage->attackDamage;
			if (data && data->WeapDataGeneral) value.oxygen=data->WeapDataGeneral->attackOxygenCost;
			else if (weapon->weaponData && weapon->weaponData->WeapDataGeneral)
				value.oxygen=weapon->weaponData->WeapDataGeneral->attackOxygenCost;
			if (data && data->WeapDataMelee) value.reach=data->WeapDataMelee->reach;
			return value;
		}

		Equipment ReadEquipment(RE::Actor* actor)
		{
			Equipment out{};
			std::array<Kit,6> choices{};
			bool leftWeapon=false;
			std::string_view leftFamily{},primaryFamily{};
			using enum ag::Slot;
			actor->ForEachEquippedItem([&](const RE::BGSInventoryItem& item) {
				const auto next=RE::BSContainer::ForEachResult::kContinue;
				if (!item.object || !item.IsEquipped()) return next;
				const ID id=item.object->GetFormID();
				const auto* row=Mapping(item.object);
				if (auto* armor=item.object->As<RE::TESObjectARMO>()) {
					if (armor->HasKeywordString("ArmorTypeSpacesuitBody")) out.footwear=ag::Footwear::suit;
					else if (out.footwear==ag::Footwear::bare && armor->HasKeywordString("ApparelTypeClothing") &&
					         armor->HasKeywordString("ArmorTypeApparelOrNakedBody")) out.footwear=ag::Footwear::shoe;
				}
				if (row && row->slot==overlay && item.object->As<RE::TESObjectARMO>()) {
					out.items[5]=id;
					out.stats.overlay=true;
					choices[5]={row->id,row->style,row->side};
					return next;
				}
				auto* w=item.object->As<RE::TESObjectWEAP>();
				if (!w) return next;
				auto* equip=static_cast<RE::BGSEquipType*>(w)->equipSlot;
				const ID slot=equip ? static_cast<ID>(equip->GetFormID()) : 0;
				const auto old=kits.find(id);
				if (row && row->slot==foot) {
					const int side=row->side==ag::Side::right;
					if (slot!=(side ? 0x49BE1u : 0x49BE2u)) return next;
					out.items[2+side]=id;
					out.stats.feet[side]=Stats(item,w);
					choices[2+side]={row->id,row->style,row->side};
				} else if ((row && row->slot==fist) || old!=kits.end()) {
					Kit kit=row && row->slot==fist ? Kit{row->id,row->style,row->side} : old->second;
					const int side=kit.side==ag::Side::right;
					if ((slot==0x13F42 && !side) || (slot==0x13F43 && side)) return next;
					out.items[side]=id;
					out.stats.fists[side]=Stats(item,w);
					choices[side]=kit;
				} else if (slot!=0x49BE1 && slot!=0x49BE2 && w->weaponData && w->weaponData->WeapDataGeneral) {
					auto* instance=item.instanceData ?
					    reinterpret_cast<RE::TESObjectWEAPInstanceData*>(item.instanceData.get()) : nullptr;
					const auto type=instance && instance->WeapDataGeneral ?
					    instance->WeapDataGeneral->Type : w->weaponData->WeapDataGeneral->Type;
					if (type>9) return next;
					const bool left=slot==0x13F43 || (item.flags.underlying()&7)==2;
					const auto* rule=row && row->slot==primary ? row : nullptr;
					const auto grip=ag::ResolveGrip(type,rule ? rule->grip : ag::Grip::automatic);
					auto family=ag::Family(grip,type==9 || type==7);
					if (const auto* rig=aw::profile(id))
						family=rig->stem.substr(rig->stem.rfind('_')+1);
					else if (w->HasKeywordString("MS_CombatShield")) family="shield";
					// Prefer a conventional primary regardless of iteration
					// order. Only pair a left weapon with a real right fist.
					if (left) {
						leftWeapon=true;
						leftFamily=family;
						if (out.stats.primary) return next;
					}
					primaryFamily=family;
					out.stats.leftPrimary=left;
					out.melee.reset();
					out.stats.primaryRule=nullptr;
					out.stats.grip=ag::Grip::generic;
					out.items[4]=id;
					out.stats.primary=true;
					out.stats.ranged=type==9 || type==7;
					if (!out.stats.ranged) {
						out.melee=Stats(item,w);
						out.stats.primaryRule=rule;
						out.stats.grip=aw::profile(id)==&aw::profiles[0] ? ag::Grip::longWeapon :
						    grip;
					}
					choices[4]={Stable(w),rule && rule->style!="inherit" ? rule->style : "",ag::Side::left};
				}
				return next;
			});
			const auto& ids=out.items;
			if (leftWeapon && out.stats.fists[0]) return {};
			const int index=out.stats.LeadIndex();
			if (index<0) {
				if (const auto* rig=aw::profile(ids[4]); rig && actor==Essence::PlayerActor() && !out.stats.leftPrimary && out.melee)
					out.kit={std::string(rig->selection),"aetherguard:default",ag::Side::right};
				else if (meshDamageEnabled && out.melee && !rig && actor==Essence::PlayerActor() &&
				         !choices[4].key.empty() && MeleeMesh::registered(SFCF::EditorIDIndex::EditorIDOf(ids[4]))) {
					out.bladeOnly=true;
					out.kit={choices[4].key,"aetherguard:default",ag::Side::right};
				}
			} else {
				out.kit=choices[index];
				out.bootsOnly=index>=2;
				if (ids[4]) {
					if (choices[4].key.empty()) return {};
					out.kit.key=choices[4].key;
					if (!choices[4].style.empty()) out.kit.style=choices[4].style;
				}
			}
			// Resolve only after the existing eligibility checks. A combination
			// never grants a missing weapon or changes ownership of an input.
			if (!out.kit.key.empty()) {
				out.combo=ag::Describe(out.stats,primaryFamily,leftFamily);
				const auto& combo=out.combo;
				out.kit.legacy=out.kit.key;
				out.kit.key=combo.key(out.kit.legacy);
				if (const auto* match=combinations.match(combo)) out.kit.style=match->style;
			}
			return out;
		}

		bool DriveBlade(GameHost& engine,ag::Combat& fight,const Equipment& kit)
		{
			auto* actor=engine.player;
			auto& swing=engine.swingDamage;
			const auto now=engine.tickTime;
			const bool pc=!engine.opponent;
			const auto editor=SFCF::EditorIDIndex::EditorIDOf(kit.items[4]);
			RE::NiPointer<RE::NiAVObject> tree;
			// Zero physical damage can still be a valid elemental or scripted weapon.
			if (meshDamageEnabled && !engine.declined && kit.melee && !aw::profile(kit.items[4]) &&
			    MeleeMesh::registered(editor) && std::isfinite(kit.melee->oxygen) && kit.melee->oxygen>=0) {
				const auto lock=actor->loadedData.LockRead();
				if (auto* data=*lock) tree=data->data3D;
			}
			auto* socket=tree?tree->GetObjectByName(RE::BSFixedString{kit.stats.leftPrimary?"WeaponLeft":"Weapon"}):nullptr;
			const bool ready=socket && MeleeMesh::equipped(socket,editor);
			if (ready && !engine.meshPrimary) {
				NativeMelee::Binding check;
				engine.meshPrimary=check.capture(actor,kit.items[4],kit.stats.leftPrimary);
			} else if (!ready) engine.meshPrimary=false;
			const bool wasCaptured=engine.captured;
			if (pc && wasCaptured!=engine.meshPrimary) {
				engine.captured=engine.meshPrimary;
				Input::CaptureAetherguard(attack.key,engine.captured);
				Input::CaptureAetherguard(attack.pad,engine.captured);
				attack.Pressed(); // original press already belonged to the previous owner
			}
			if (!engine.meshPrimary) {
				if (pc) bladeStroke={};
				engine.StopBlade(actor);
				return wasCaptured;
			}
			bool staggered=false;
			actor->GetGraphVariableImplBool(RE::BSFixedString{"IsStaggering"},staggered);
			const bool press=pc && attack.Pressed();
			if (staggered || (pc && guard.Held()) || (swing.running() && fight.GetPhase()!=ag::Phase::idle)) {
				if (pc) bladeStroke={};
				engine.StopBlade(actor);
				return true;
			}
			if (swing.running()) {
				// The engine may deliver the hit after the contact frame. Only
				// acknowledge this swing's actor, weapon and selected victim.
				if (engine.dispatchedTarget && !kit.bladeOnly) {
					for (const auto& event:blocks.contacts) {
						if (!event.Matches(actor->GetFormID(),kit.items[4],engine.dispatchedTarget,false)) continue;
						engine.dispatchedTarget=0;
						fight.MeleeContact(now);
						if (!swing.running()) return true;
						break;
					}
				}
				const auto previous=swing.elapsed;
				const bool test=swing.advance(now);
				if (!engine.Exert(ag::Slice(engine.bladeOxygen,previous,swing.elapsed,swing.duration))) {
					engine.StopBlade(actor);
					return true;
				}
				if (test) {
					auto* enemy=pc?nullptr:RE::TESForm::LookupByID<RE::Actor>(engine.opponent);
					ID touched{};
					bool shield=false;
					double fraction{};
					float impact{};
					Point point{};
					if (pc || enemy) MeleeMesh::query(actor,enemy,socket,editor,[](auto){return true;},[&](const MeleeMesh::Hit& hit) {
						const auto speed=hit.normalSpeed;
						const auto kg=kit.melee->kg*hit.massFraction;
						impact=hit.materials.apply(MeleeMesh::energyScale(kg,speed,32.f),kg,speed);
						if (!hit.shield && !(impact>0)) return false;
						point=hit.point;
						if (traceMelee) REX::INFO("[MeshMelee] rigid part={} kg={} speed={} scale={}",hit.node,kg,speed,impact);
						touched=hit.actor->GetFormID();
						shield=hit.shield;
						fraction=hit.time;
						return true;
					},false,poseSeconds);
					// Finish the mesh traversal before native callbacks can mutate the scene.
					auto* victim=touched?RE::TESForm::LookupByID<RE::Actor>(touched):nullptr;
					if (victim) {
						const float yaw=victim->GetAngleZ();
						const bool facing=Point{std::sin(yaw),std::cos(yaw),0}.Dot(actor->GetPosition()-victim->GetPosition())>0;
						// Custom guards intercept here. Native blocks, armor and
						// on-hit effects are evaluated by the game itself.
						const bool guarded=shield || (facing && NpcGuarding(touched,ag::Height::high));
						if (swing.impact(fraction,guarded,[&] {
							if (traceMelee) REX::INFO("[MeshMelee] contact actor={:08X} target={:08X} weapon={:08X} hand={} swing={}",
							    actor->GetFormID(),touched,kit.items[4],kit.stats.leftPrimary?1:0,engine.blade.sequence);
							return engine.bladeWeapon.dispatch(actor,victim,kit.items[4],kit.stats.leftPrimary,impact,point);
						})) engine.dispatchedTarget=touched;
					}
				}
				if (swing.elapsed>=swing.duration) engine.StopBlade(actor,true);
			}
			if (!swing.running()) {
				engine.bladeForm=kit.items[4];
				engine.bladeOxygen=kit.melee->oxygen;
				if (pc) {
					auto command=bladeStroke.update(look,press,Input::Held(attack.key));
					if (command.fire) {
						const bool follow=!kit.bladeOnly && fight.MeleePressed(now);
						if (fight.GetPhase()==ag::Phase::idle) engine.StartBlade(follow,command);
					}
				}
			} else if (pc) bladeStroke={};
			return true;
		}

		void ApplyContact(ag::Combat& fight,RE::Actor* actor,const Equipment& kit,ID opponent,ag::Time now)
		{
			if (!kit.melee || kit.kit.key.empty()) return;
			const auto editor=SFCF::EditorIDIndex::EditorIDOf(kit.items[4]);
			if (MeleeMesh::registered(editor)) {
				// A long modded blade can cross the target outside WMEL reach.
				// Only open one combo window for this requested swing. The
				// engine or its provider remains the owner of native damage.
				if (!fight.WaitingForMelee()) return;
				bool attacking=false;
				if (!actor->GetGraphVariableImplBool(RE::BSFixedString{"IsAttacking"},attacking) || !attacking) return;
				RE::NiPointer<RE::NiAVObject> tree;
				{
					const auto lock=actor->loadedData.LockRead();
					if (auto* data=*lock) tree=data->data3D;
				}
				auto* socket=tree?tree->GetObjectByName(RE::BSFixedString{kit.stats.leftPrimary?"WeaponLeft":"Weapon"}):nullptr;
				auto* required=opponent?RE::TESForm::LookupByID<RE::Actor>(opponent):nullptr;
				if (!socket || (opponent && !required)) return;
				bool struck=false;
				MeleeMesh::query(actor,required,socket,editor,[](auto){return true;},[&](const MeleeMesh::Hit& hit) {
					struck=!hit.shield;
					return true;
				});
				if (struck) fight.MeleeContact(now);
				return;
			}
			for (const auto& event : blocks.contacts) {
				if (!event.Matches(actor->GetFormID(),kit.items[4],opponent,kit.stats.ranged)) continue;
				auto* target=RE::TESForm::LookupByID<RE::Actor>(event.target);
				if (!target || target->IsDead() || target->IsDisabled() || target->parentCell!=actor->parentCell ||
				    !actor->IsHostileToActor(target)) continue;
				fight.MeleeContact(now);
				break;
			}
		}

		void Select(std::string style, ag::Time now)
		{
			limbStroke={}; bladeStroke={}; guardStroke={};
			host.ResetBlade(host.player);
			poleaxe.reset();
			ReleaseWhip(host.player);
			host.reactions.Stop(SendReaction);
			controls = {};
			combat.Interrupt(now);
			combat.Equip(style=="native" ? std::string_view{} : std::string_view{style},equipped->side,now,current.combo);
			Capture(false);
			if (style!="native" && !current.bladeOnly) Capture(true);
			currentStyle = std::move(style);
			selectedGestures=&gestures.get(currentStyle);
			const auto message = "Aetherguard  " + currentStyle;
			(void)VmBridge::NotifyHud(message.c_str());
		}

		void OnStyle(const SFCF::Bus::Event& request)
		{
			auto* actor=RE::TESForm::LookupByID<RE::Actor>(request.form);
			if (!actor || actor->IsDisabled() || actor->IsDead()) return;
			const bool isPlayer=actor==Essence::PlayerActor();
			const auto snapshot=ReadEquipment(actor);
			const auto& selected=snapshot.kit;
			if (selected.key.empty()) return;
			const auto actorKey=isPlayer ? std::string("player") : Stable(actor);
			const auto key=ag::ChoiceKey(actorKey,selected.key);
			if (key.empty()) return;
			const auto& ids=snapshot.items;
			const auto weapon=ids[4] ? ids[4] : ids[1] ? ids[1] : ids[0] ? ids[0] : ids[3] ? ids[3] : ids[2] ? ids[2] : ids[5];
			if (request.other && request.other!=weapon) return;
			auto value=selected.style;
			{
				std::scoped_lock lock(saveLock);
				value=ag::SelectedStyle(selections,actorKey,selected.key,selected.legacy,selected.style);
				if (request.text=="reset") {
					if (!selected.legacy.empty() && selections.contains(ag::ChoiceKey(actorKey,selected.legacy)))
						selections[key]="@auto";
					else selections.erase(key);
					value=selected.style;
				} else if (!request.text.empty()) {
					if (request.text=="next") value=ag::NextStyle(catalog,value);
					else if (request.text=="native" || catalog.styles.contains(request.text)) value=request.text;
					else return;
					selections[key]=value;
				}
			}
			SFCF::Bus::Event reply;
			reply.topic="Aetherguard.Style.Selected";
			reply.form=request.form;
			reply.other=weapon;
			reply.text=value;
			(void)SFCF::Bus::Publish(std::move(reply));
		}

		struct Driver
		{
			ag::Combination combo{};
			GameHost engine;
			ag::Combat controller{catalog,engine};
			std::array<ID,6> items{};
			std::string style;
			std::optional<ag::Input> guardHeld;
			ag::Time guardUntil{},evadeUntil{},evadeReady{};
			Point escape{};
			bool automatic{};
			ag::Tactics tactics;
		};
		std::map<ID,Driver> actors;
		bool npcTactics{};
		bool basicNpcKicks{};
		ag::Time scanAt{};
		std::map<ID,ag::Time> manualUntil;

		bool NpcGuarding(ID actor,ag::Height lane)
		{
			const auto it=actors.find(actor);
			return !poleaxe.exposed(actor) && it!=actors.end() && it->second.controller.Guarding(lane);
		}

		std::optional<ag::Height> Incoming(RE::Actor* enemy,RE::Actor* actor)
		{
			const auto* attacker=&host;
			const auto* source=&combat;
			if (enemy==Essence::PlayerActor()) {
				if (!combat.PendingStrike()) return {};
			} else {
				const auto it=actors.find(enemy->GetFormID());
				if (it==actors.end() || it->second.engine.opponent!=actor->GetFormID() ||
				    !it->second.controller.PendingStrike()) return {};
				attacker=&it->second.engine;
				source=&it->second.controller;
			}
			auto delta=actor->GetPosition()-enemy->GetPosition();
			const float yaw=enemy->GetAngleZ();
			const auto move=catalog.moves.find(source->ActiveMove());
			if (move==catalog.moves.end() || delta.Unitize()>move->second.reach*attacker->strikeStats.reach ||
			    delta.Dot(Point{std::sin(yaw),std::cos(yaw),0})<.55f) return {};
			return attacker->strikeHeight;
		}

		void DiscoverFighters(RE::Actor* pc,ag::Time now)
		{
			if (!npcTactics || now<scanAt || !pc || !pc->parentCell || pc->IsDead()) return;
			scanAt=now+400;
			std::erase_if(manualUntil,[&](const auto& entry) { return entry.second<=now; });
			for (auto* actor : Targeting::ActorsInRange(pc,30.f)) {
				if (!actor || actor==pc || actor->parentCell!=pc->parentCell || actor->IsDisabled() ||
				    !actor->IsInCombat()) continue;
				const ID id=actor->GetFormID();
				if (actors.contains(id) || manualUntil.contains(id)) continue;
				auto* target=Targeting::CombatTarget(actor);
				if (!target || target->parentCell!=actor->parentCell ||
				    actor->GetPosition().GetDistance(target->GetPosition())>4.f) continue;
				// Drive validates equipped gear and style before taking any input.
				// Do not walk a fighter's inventory twice on discovery.
				auto& state=actors[id];
				state.automatic=true;
				state.engine.opponent=target->GetFormID();
			}
		}

		bool FighterAirborne(RE::Actor* actor)
		{
			// CommonLib's Actor::IsJumping has ID 0 on 1.16.244. The human
			// locomotion graph exposes this flag for both jumps and falls.
			bool airborne=false;
			return actor->GetGraphVariableImplBool(RE::BSFixedString{"bIsInAir"},airborne) ? airborne : Airborne(actor);
		}

		bool AvoidWhirlwind(Driver& state,RE::Actor* actor,RE::Actor* enemy,ag::Time now)
		{
			if (!state.automatic || !npcTactics || enemy!=Essence::PlayerActor() ||
			    !poleaxe.spin.active || poleaxe.descent.active || poleaxe.spin.age<.24f || actor->IsInZeroGravity() ||
			    FighterAirborne(actor) || NonLethal::IsDown(actor) || !actor->IsInCombat() ||
			    Targeting::CombatTarget(actor)!=enemy) return false;
			auto away=actor->GetPosition()-enemy->GetPosition();
			if (std::abs(away.z)>1.45f) return false;
			away.z=0;
			const float distance=away.Unitize();
			if (!(distance>.01f && distance<2.95f) || !Visible(actor,enemy)) return false;
			auto& fight=state.controller;
			if (fight.GetPhase()==ag::Phase::action || fight.GetPhase()==ag::Phase::pulling ||
			    state.engine.WeaponAnimating()) return false;
			state.tactics.ReleaseGuard(fight,now);
			poleaxe.dropGuard(actor);
			fight.Tick(now);
			if (now>=state.evadeReady) {
				state.evadeReady=now+1050;
				const Point side{away.y,-away.x,0};
				for (auto dir:{away,away*.6f+side*.8f,away*.6f-side*.8f}) {
					if (!LandingRoom(actor,dir,.95f)) continue;
					state.escape=dir;
					state.evadeUntil=now+260;
					break;
				}
			}
			if (now<state.evadeUntil && poseSeconds>0 && poseSeconds<=.10f) {
				const auto desired=actor->GetPosition()+state.escape*std::min(.26f,3.5f*poseSeconds);
				if (auto next=GroundStep(actor,desired,state.escape)) actor->SetPosition(*next,true);
				else state.evadeUntil=0;
			}
			return true;
		}

		bool Think(Driver& state,RE::Actor* actor,RE::Actor* enemy,const Equipment& kit,ag::Time now)
		{
			auto& fight=state.controller;
			auto& engine=state.engine;
			auto delta=enemy->GetPosition()-actor->GetPosition();
			const float distance=delta.Unitize();
			if (!actor->IsInCombat() || Targeting::CombatTarget(actor)!=enemy ||
			    distance>5.f || actor->IsInZeroGravity() || NonLethal::IsDown(actor)) return false;
			const auto* values=RE::ActorValue::GetSingleton();
			if (!values || !values->oxygen || !values->carbonDioxide || !values->health) return false;
			// No automatic input is buffered. Resolve elapsed cost and contact
			// before evaluating just the routes that opened on this tick.
			fight.Tick(now);
			if (!state.tactics.Due(now)) return true;
			const float yaw=actor->GetAngleZ();
			const bool nativeAttack=engine.WeaponAnimating();
			bool staggered=false;
			actor->GetGraphVariableImplBool(RE::BSFixedString{"IsStaggering"},staggered);
			const bool ready=!staggered && !FighterAirborne(actor) && distance<=(kit.basic?1.35f:4.f) &&
			    delta.Dot(Point{std::sin(yaw),std::cos(yaw),0})>=.55f &&
			    !(nativeAttack && fight.GetPhase()==ag::Phase::idle && !fight.HasMeleeOpening()) && Visible(actor,enemy);
			state.tactics.Decide(fight,now,{ReadMeters(actor,*values),ExertionSettings(),distance,
			    engine.strikeStats.oxygen,kit.bootsOnly,kit.stats.WeaponGuard(),ready,Incoming(enemy,actor),
			    kit.basic?std::nullopt:kit.melee,kit.stats,ReadLimbs(actor,*values),kit.basic},
			    [&](ag::Side side,const ag::Move& move,ag::Input input) { return engine.Quote(side,move.id,input); });
			return true;
		}

		bool Drive(ID id,Driver& state,ag::Time now,std::optional<ag::Input> tap={})
		{
			auto* actor=RE::TESForm::LookupByID<RE::Actor>(id);
			auto* enemy=RE::TESForm::LookupByID<RE::Actor>(state.engine.opponent);
			auto* pc=Essence::PlayerActor();
			const auto run=[&]() {
				if (!actor || actor==pc || !pc || !enemy || actor==enemy || actor->IsDead() || actor->IsDisabled() ||
				    enemy->IsDead() || enemy->IsDisabled() || !actor->parentCell || actor->parentCell!=pc->parentCell ||
				    actor->parentCell!=enemy->parentCell || !actor->IsHostileToActor(enemy)) return false;
				auto* npc=actor->GetNPC();
				if (!npc || !npc->GetRace() || npc->GetRace()->GetFormID()!=0x347D) return false;
				if (state.automatic && !tap && state.engine.basic &&
				    state.controller.GetPhase()==ag::Phase::idle && !state.tactics.Due(now)) return true;
				auto kit=ReadEquipment(actor);
				if (kit.kit.key.empty() && state.automatic && !tap && basicNpcKicks) {
					kit.basic=kit.bootsOnly=true;
					kit.kit={"npc:basic","aetherguard:default",ag::Side::right};
				}
				if (kit.kit.key.empty()) return false;
				if (!state.style.empty() && state.engine.basic!=kit.basic) return false;
				auto style=kit.kit.style;
				{
					std::scoped_lock lock(saveLock);
					style=ag::SelectedStyle(selections,Stable(actor),kit.kit.key,kit.kit.legacy,style);
				}
				if (style=="native" || (!state.style.empty() &&
				    (style!=state.style || kit.combo!=state.combo || kit.items!=state.items || kit.stats.grip!=state.engine.gear.grip ||
				     kit.stats.leftPrimary!=state.engine.gear.leftPrimary ||
				     kit.stats.ranged!=state.engine.gear.ranged))) return false;
				const bool initial=state.style.empty();
				state.style=style;
				state.items=kit.items;
				state.engine.gear=kit.stats;
				state.engine.basic=kit.basic;
				state.engine.autonomous=state.automatic && !tap;
				state.engine.footwear=kit.footwear;
				state.engine.strikeGear=kit.items;
				state.engine.tickTime=now;
				state.engine.damage=host.damage;
				state.engine.AdvanceReaction();
				if (initial) {
					state.combo=kit.combo;
					if (!state.controller.Equip(style,kit.kit.side,now,kit.combo)) return false;
				}
				if (poleaxe.exposed(id)) {
					state.tactics.ReleaseGuard(state.controller,now);
					state.guardHeld.reset();
					state.controller.Interrupt(now);
					return true;
				}
				if (!tap && AvoidWhirlwind(state,actor,enemy,now)) return true;
				if (!tap && !kit.basic && !DriveBlade(state.engine,state.controller,kit))
					ApplyContact(state.controller,actor,kit,state.engine.opponent,now);
				if (state.automatic && !tap) return Think(state,actor,enemy,kit,now);
				if (state.automatic) {
					state.tactics.ReleaseGuard(state.controller,now);
					state.automatic=false;
				}
				const bool guardRequest=tap && (*tap==ag::Input::highGuard || *tap==ag::Input::lowGuard);
				if (state.guardHeld && (now>=state.guardUntil || tap==ag::Input::count ||
				    (guardRequest && tap!=state.guardHeld))) {
					state.controller.Release(*state.guardHeld,now);
					state.guardHeld.reset();
				}
				if (guardRequest && (!kit.bootsOnly || kit.stats.WeaponGuard())) {
					// Press before ticking so guard cancels outrank buffered attacks.
					state.controller.Press(*tap,now);
					state.guardHeld=tap;
					state.guardUntil=now+400;
				} else if (tap && *tap!=ag::Input::count && (!kit.bootsOnly || ag::FootInput(*tap))) {
					state.controller.Press(*tap,now);
					state.controller.Release(*tap,now);
				}
				state.controller.Tick(now);
				return state.controller.GetPhase()!=ag::Phase::idle || state.engine.reactions.target!=0;
			};
			state.engine.player=actor;
			const bool keep=run();
			if (!keep) {
				state.engine.ResetBlade(actor);
				state.controller.Interrupt(now);
				state.engine.reactions.Stop(SendReaction);
			}
			state.engine.player=nullptr;
			return keep;
		}

		void ActorInput(const SFCF::Bus::Event& request)
		{
			constexpr std::array names{"high_punch","low_punch","high_kick","low_kick","high_guard","low_guard","release_guard"};
			const auto p=std::find(names.begin(),names.end(),request.text);
			if (p==names.end() || !request.form || !request.other || SFCF::WorldGate::Paused()) return;
			auto [it,inserted]=actors.try_emplace(request.form);
			if (!inserted && it->second.engine.opponent!=request.other) {
				auto& previous=it->second;
				if (!previous.automatic) return;
				// A manual takeover must not redirect an already started hit.
				previous.engine.player=RE::TESForm::LookupByID<RE::Actor>(request.form);
				previous.engine.ResetBlade(previous.engine.player);
				previous.controller.Interrupt(static_cast<ag::Time>(milliseconds));
				previous.engine.reactions.Stop(SendReaction);
				previous.engine.player=nullptr;
			}
			it->second.engine.opponent=request.other;
			if (npcTactics) manualUntil[request.form]=static_cast<ag::Time>(milliseconds)+1500;
			if (!Drive(request.form,it->second,static_cast<ag::Time>(milliseconds),
			           request.text=="release_guard" ? ag::Input::count : static_cast<ag::Input>(p-names.begin()))) actors.erase(it);
		}

		void RegisterSave()
		{
			SFCF::SaveSidecar::Register("GravityPoleaxeMoves",
				[]() -> nlohmann::json { return PoleaxeMoves({}); },
				[](const nlohmann::json* saved) {
					const auto code=saved && saved->is_string()?saved->get<std::string>():std::string{};
					PoleaxeMoves(GravityPoleaxe::Moves::valid(code)?std::string_view(code):GravityPoleaxe::Moves::defaults);
				});
			SFCF::SaveSidecar::Register(section,
				[]() -> nlohmann::json {
					std::scoped_lock lock(saveLock);
					return selections;
				},
				[](const nlohmann::json* saved) {
					Reset();
					std::scoped_lock lock(saveLock);
					selections.clear();
					if (!saved || !saved->is_object()) return;
					for (const auto& [key, value] : saved->items()) {
						if (value.is_string() && (value=="native" || value=="@auto" || catalog.styles.contains(value.get_ref<const std::string&>()))) {
							selections.emplace(key, value.get<std::string>());
						}
					}
				});
		}
	}

	void ApplySpinCamera(void* state)
	{
		OrbitFrame frame;
		{
			std::scoped_lock lock(orbitLock);
			frame=orbitFrame;
		}
		if (std::chrono::steady_clock::now()>=frame.expires) return;
		auto* camera=RE::PlayerCamera::GetSingleton();
		if (!camera || camera->currentState!=state || !camera->IsInThirdPerson() || !camera->cameraRoot) return;
		auto* root=camera->cameraRoot.get();
		const auto diff=frame.eye-root->world.translate;
		if (!(diff.SqrLength()<225.f)) return;
		auto world=root->world;
		world.translate+=diff*frame.blend;
		world.rotate=frame.basis;
		if (root->parent) {
			if (!(root->parent->world.scale>.001f)) return;
			world=root->parent->world.Inverse()*world;
		}
		root->local=world;
		RE::NiUpdateData update{};
		(void)root->Update(&update);
	}

	std::string PoleaxeMoves(std::string_view layout)
	{
		std::scoped_lock lock(saveLock);
		if (GravityPoleaxe::Moves::valid(layout)) gyreLayout=layout;
		return gyreLayout;
	}

	void Init()
	{
		const auto ini = SFCF::Ini::FromPluginModule("ArcaneConduit.ini");
		WhipDatabase::Install(ini);
		try {
			catalog = ag::Catalog::Load("Data/SFSE/Plugins/ArcaneConduit/Aetherguard/Movesets");
		} catch (const std::exception& error) {
			REX::WARN("[Aetherguard] Catalog unavailable: {}", error.what());
			return;
		}
		for (const auto& message : catalog.diagnostics) REX::WARN("[Aetherguard] {}", message);
		if (!catalog.styles.contains("aetherguard:default")) return;
		combinations.load("Data/SFSE/Plugins/ArcaneConduit/Aetherguard/Movesets",catalog,
		    [](const auto& path,unsigned line) {
			    REX::WARN("[Aetherguard] Combination file read error or invalid row {} at {}",path.string(),line);
		    });
		gestures.load("Data/SFSE/Plugins/ArcaneConduit/Aetherguard/Movesets",catalog.styles,
		    [](const auto& path,unsigned line) {
			    REX::WARN("[Aetherguard] Gesture file read error or invalid/conflicting row {} at {}",path.string(),line);
		    });
		selectedGestures=&gestures.get(currentStyle);
		const float damage = ini.GetFloat(section, "fBaseDamage", 18.f);
		if (std::isfinite(damage) && damage > 0.f) host.damage = damage;
		for (const auto& row : catalog.weapons) {
			const ID id = SFCF::EditorIDIndex::RuntimeFormID(row.plugin, row.localForm);
			if ((id >> 24) == 0xFE && row.localForm > 0xFFF) {
				REX::WARN("[Aetherguard] Out-of-range small plugin FormID in {}", row.plugin);
				continue;
			}
			RegisterKit(id, {row.plugin + "/" + std::to_string(row.localForm), row.style, row.side});
		}
		const auto editor = ini.GetString(section, "sWeaponEditorID", "");
		if (!editor.empty()) {
			auto* weapon = SFCF::Forms::ByEditorID<RE::TESObjectWEAP>(editor);
			RegisterKit(weapon ? static_cast<ID>(weapon->GetFormID()) : 0,
				{editor, ini.GetString(section, "sStyle", "aetherguard:default"),
				 ini.GetBool(section, "bLeftLead", false) ? ag::Side::left : ag::Side::right});
		}
		for (const auto& [key, value] : ini.GetSectionPairs("AetherguardRoutes")) {
			if (value == "1" && !combat.PreferRoute(key)) REX::WARN("[Aetherguard] Missing route {}", key);
		}
		REX::INFO("[Aetherguard] {} styles, {} routes, {} mapped weapons", catalog.styles.size(), catalog.routes.size(), kits.size());
		for (const auto& [key,row] : catalog.loadouts) {
			if (!row.key.empty()) {
				dynamicGear.push_back(&row);
				continue;
			}
			const ID id=SFCF::EditorIDIndex::RuntimeFormID(row.provider,row.local);
			if (id && !((id>>24)==0xFE && row.local>0xFFF))
				staticGear.try_emplace(id,&row);
		}
		if (!Configure(ini)) {
			kits.clear();
			return;
		}
		const float degrees=ini.GetFloat(section,"fWhipGestureDegrees",3.5f);
		const auto modifier=ini.GetUInt(section,"iWhipGestureModifier",0x38);
		if (modifier>=SFSE::InputMap::kMacro_MouseWheelOffset || modifier==attack.key || modifier==auxiliary.key || modifier==guard.key) {
			REX::WARN("[Aetherguard] Invalid gesture modifier or duplicate combat key, disabling mouse gestures");
			gestureModifier=0;
		} else gestureModifier=static_cast<ID>(modifier);
		if (gestureModifier) Input::Watch(gestureModifier);
		const auto selector=ini.GetUInt(section,"iGyreModifier",0x38);
		if (selector && selector<SFSE::InputMap::kMacro_MouseWheelOffset &&
		    std::none_of(bindings.begin(),bindings.end(),[selector](const auto* b){return b->key==selector;}))
			gyreModifier=static_cast<ID>(selector);
		else REX::WARN("[Gyre] Invalid or duplicate iGyreModifier, keeping default");
		Input::Watch(gyreModifier);
		if (std::isfinite(degrees)) gestureDegrees=degrees<=0 ? 0.f : std::clamp(degrees,.5f,30.f);
		npcTactics=ini.GetBool(section,"bNpcTactics",true);
		basicNpcKicks=ini.GetBool(section,"bBasicNpcKicks",true);
		const bool handLookup=NativeMelee::engine.bind();
		const bool nativeGear=NativeMelee::contact.bind();
		traceMelee=ini.GetBool(section,"bTraceMeshMelee",false);
		REX::INFO("[Aetherguard] Native limb and segment hit builder enabled={}",nativeGear);
		if (SFCF::EditorIDIndex::RuntimeFormID("ArcaneConduit-Aetherguard.esm",0x800) &&
		    std::all_of(aw::ids.begin()+1,aw::ids.end(),[](auto id){ return catalog.moves.contains(id); })) {
			meshDamageEnabled=ini.GetBool(section,"bMeshWeaponDamage",true) && handLookup && nativeGear &&
			    NativeMelee::bindRigid();
			REX::INFO("[Aetherguard] Equipped native melee dispatch enabled={}",meshDamageEnabled);
			for (unsigned i=0;i<aw::profiles.size();++i) {
				auto* item=SFCF::Forms::ByEditorID<RE::TESObjectWEAP>(aw::profiles[i].editor);
				if (!item || SFCF::EditorIDIndex::RuntimeFormID("ArcaneConduit.esm",item->GetFormID()&0xfffu)!=item->GetFormID()) continue;
				if (!MeleeMesh::registered(aw::profiles[i].editor)) continue;
				aw::enabledWeapons[i]=item->GetFormID();
				WhipDatabase::BindWorkbench(item);
			}
			const float scale=ini.GetFloat(section,"fWhipReturnDamage",.65f);
			const float bladeCost=ini.GetFloat(section,"fWhipBladeEssence",12.f);
			if (std::isfinite(bladeCost) && bladeCost>=0.f) whipBladeCost=bladeCost;
			if (std::isfinite(scale)) aw::returnScale=std::clamp(scale,0.f,3.f);
		}
		configured=true;
		DeclareValues();
		SFCF::Bus::Subscribe("Aetherguard.Style.Select",OnStyle).Release();
		SFCF::Bus::Subscribe("Aetherguard.Actor.Input",ActorInput).Release();
		RegisterFits(ini);
		RegisterSave();
		if (auto* source = RE::TESHitEvent::GetEventSource()) source->RegisterSink(&blocks);
	}

	static void ResetPlayer(RE::Actor* active=nullptr);
	void Reset()
	{
		blocks.BeginTick(true);
		actors.clear();
		manualUntil.clear();
		poleaxe.restoreFirst=false;
		poleaxe.recoil.clear();
		poleaxe.heat=poleaxe.cooldown=0;
		poleaxe.flames.clear();
		poleaxe.contacts.clear();
		poleaxe.scorched.clear();
		scanAt=0;
		ResetPlayer();
	}

	static void ResetPlayer(RE::Actor* active)
	{
		host.ResetBlade(active);
		host.strikeWeapon={};
		poleaxe.reset();
		ReleaseWhip(active);
		if (!equipped) return;
		if (active) host.reactions.Stop(SendReaction);
		else host.reactions={}; // World teardown must not look up a former target.
		// Finish the elapsed slice and send the old graph's end event on a
		// live equipment change. World teardown must not reuse an actor.
		host.player = active;
		combat.Equip({}, equipped->side, static_cast<ag::Time>(milliseconds));
		host.player = nullptr;
		blocks.confirmed.store(0);
		Capture(false);
		controls = {};
		equipped = nullptr;
		cell = 0;
	}

	static bool FinishWhipImpact(RE::Actor*,const WhipImpact&);

	void Update(float elapsed)
	{
		if (!configured) return;
		// NPCs share the combat clock. A paused menu must not advance their
		// strikes or debit oxygen while the player has released input.
		if (SFCF::WorldGate::Paused()) {
			blocks.BeginTick(true);
			return ResetPlayer();
		}
		blocks.BeginTick();
		if (poleaxe.restoreFirst && !poleaxe.spinCamera) poleaxe.restoreView();
		poseSeconds=elapsed;
		milliseconds += 1000.0 * elapsed;
		const auto now = static_cast<ag::Time>(milliseconds);
		poleaxe.updateRecoil(Essence::PlayerActor(),elapsed);
		DiscoverFighters(Essence::PlayerActor(),now);
		for (auto it=actors.begin();it!=actors.end();) {
			if (!Drive(it->first,it->second,now)) it=actors.erase(it);
			else ++it;
		}
		auto* player = Essence::PlayerActor();
		poleaxe.tick(player,elapsed);
		if (!Playing(player)) {
			// Send the interrupt before giving up control on a live holster
			// or menu. A held pose would otherwise survive the next draw.
			const bool live=player && player->parentCell && player->parentCell->GetFormID()==cell &&
			                !player->IsDead() && !player->IsDisabled() && !SFCF::WorldGate::Paused();
			return ResetPlayer(live ? player : nullptr);
		}
		auto next=ReadEquipment(player);
		if (next.kit.key.empty()) return ResetPlayer(player);
		const bool changed=!equipped || next.items!=current.items || next.kit.key!=current.kit.key ||
		                   next.stats.grip!=current.stats.grip || next.stats.ranged!=current.stats.ranged ||
		                   next.stats.leftPrimary!=current.stats.leftPrimary ||
		                   player->parentCell->GetFormID()!=cell;
		if (changed) {
			ResetPlayer(player);
			current=next;
			equipped=&current.kit;
			cell=player->parentCell->GetFormID();
			feetOnly=next.bootsOnly;
			preserveMain=feetOnly || next.stats.primary;
		}
		host.gear=next.stats;
		host.footwear=next.footwear;
		host.strikeGear=next.items;
		host.player=player;
		host.tickTime=now;
		auto style=equipped->style;
		{
			std::scoped_lock lock(saveLock);
			style=ag::SelectedStyle(selections,"player",equipped->key,equipped->legacy,style);
		}
		if (changed || style!=currentStyle) Select(style,now);
		else if (cycle.Pressed() && combat.GetPhase()==ag::Phase::idle) {
			Select(ag::NextStyle(catalog,currentStyle),now);
			std::scoped_lock lock(saveLock);
			selections[equipped->key]=currentStyle;
		}
		if (currentStyle=="native") {
			host.player=nullptr;
			return;
		}
		if (next.items[4] && next.items[4]==poleaxe.required[4]) poleaxe.showCooling(player);
		SwitchOwnedFit(player,now);
		host.AdvanceReaction();
		look={player->GetAngleZ(),player->GetAngleX(),elapsed,gestureDegrees,
		    Input::MouseMotionSerial(),Input::PressSerial(gestureModifier),Input::GestureHeld(gestureModifier),selectedGestures};
		const bool adaptive=next.melee && aw::profile(next.items[4]) && !next.stats.leftPrimary;
		if (adaptive) {
			if (!delayedWhip.empty() && !whipHost.strikeWeapon.current(player)) delayedWhip.clear();
			std::erase_if(delayedWhip,[&](WhipImpact& item) {
				if (item.sequence!=aw::state.sequence || !aw::state.move) return true;
				auto check=item.receipt;
				const auto verdict=check.poll(now,blocks.delivered);
				if (verdict==MeleeMesh::Verdict::hit) FinishWhipImpact(player,item);
				return verdict!=MeleeMesh::Verdict::waiting;
			});
			if (std::exchange(aw::state.landed,false)) combat.MeleeContact(now);
			DriveWhip(player,next.items[4],*next.melee,elapsed,combat.GetPhase()!=ag::Phase::idle);
		}
		else if (aw::state.weapon) ReleaseWhip(player);
		const bool owned=!adaptive && next.melee && DriveBlade(host,combat,next);
		if (next.bladeOnly) {
			host.player=nullptr;
			return;
		}
		if (!adaptive && !owned && next.melee && !changed) {
			// Consume edges even while blocking. A discarded press must
			// never arm a phantom weapon swing on guard release.
			const bool pressed=attack.Pressed();
			if (!guard.Held()) {
				if (pressed) combat.MeleePressed(now);
				ApplyContact(combat,player,next,0,now);
			}
		}
		const auto contact = blocks.confirmed.exchange(0);
		if (contact && contact == blocks.active.load()) {
			combat.ConfirmGuard(contact >> 2, equipped->side, (contact & 2) ? ag::Height::high : ag::Height::low, now);
		}
		auto& trigger=preserveMain ? auxiliary : attack;
		const bool guarding=(!feetOnly || host.gear.WeaponGuard()) && guard.Held();
		const bool lower=low.Held();
		const bool guardLow=guardStroke.update(look,guarding,lower);
		const bool pulling=!feetOnly && chain.Pressed();
		const bool pressed=trigger.Pressed();
		// Keep keyboard crouch available to TacticalProne. Pad retains Low.
		const bool kickTap=kick.Pressed();
		const bool gyre=next.items[4] && next.items[4]==poleaxe.required[4];
		const bool selector=gyre && (Input::GestureHeld(gyreModifier) || Input::Held(low.pad));
		const bool gust=!std::exchange(gyreModifierDown,selector) && selector && poleaxe.spin.age>=.24f;
		const bool start=pressed && selector && preserveMain && !changed;
		const bool paired=next.melee && !next.stats.leftPrimary && GravityPoleaxe::paired(next.items,poleaxe.required);
		if (pressed && gyre)
			REX::INFO("[Gyre] selector={} paired={} start={} idle={} gear={:08X}/{:08X}/{:08X}/{:08X}/{:08X}",
			    selector,paired,start,combat.GetPhase()==ag::Phase::idle,next.items[0],next.items[1],next.items[2],next.items[3],next.items[4]);
		if (paired && !poleaxe.descent.active && poleaxe.spin.lift<=0 && (pulling || host.pull) && (poleaxe.pending || poleaxe.spin.active || start) &&
		    !guarding && !attack.Held() && auxiliary.Held() && elapsed>0 && elapsed<=.18f) {
			// The left-hand cast and the body spin never drive the rig together.
			if (!poleaxe.pending) {
				poleaxe.reset();
				poleaxe.pending=true;
			}
			limbStroke={};
			poleaxe.spin.liftInput(elapsed,true,kick.Held(),kickTap);
			controls.Update(combat,{false,pulling,false,false,lower,guardLow},now);
			host.AdvancePull(combat,now,elapsed,&poleaxe.momentum,&poleaxe.headingVector);
			if (!host.pull) {
				if (poleaxe.momentum.retract>0) {
					poleaxe.lastCoast=player->GetPosition();
					poleaxe.releaseYaw=player->GetAngleZ();
					poleaxe.pending=false;
					poleaxe.spin.active=true;
					poleaxe.spin.age=.24f;
					poleaxe.spin.finishPull(true);
				} else poleaxe.reset();
			}
			host.player=nullptr;
			return;
		}
		if (poleaxe.pending) poleaxe.reset();
		if (poleaxe.drive(player,next,elapsed,start && !pulling,
		    guarding || attack.Held() || combat.GetPhase()!=ag::Phase::idle,gust,kickTap)) {
			limbStroke={};
			controls.Update(combat,{false,pulling && !poleaxe.descent.active,guarding && !poleaxe.descent.active,false,lower,guardLow},now);
			host.AdvancePull(combat,now,elapsed);
			host.player=nullptr;
			return;
		}
		// Defensive cancels and simultaneous lunge inputs keep their exact timing.
		if (guarding || pulling || elapsed>.18f) limbStroke={};
		auto command=limbStroke.update(look,pressed,Input::Held(trigger.key) && !guarding && !pulling,
		    feetOnly || kick.Held(),guarding ? guardLow : lower);
		if (command.fire && command.direction && !host.gear.Source(equipped->side,command.kick ? ag::Input::highKick : ag::Input::highPunch))
		    command.kick=!command.kick;
		controls.Update(combat, {command.fire,pulling,guarding,feetOnly || command.kick,command.low,guardLow},now);
		host.AdvancePull(combat, now, elapsed);
		if (adaptive && combat.GetPhase()!=ag::Phase::idle && aw::state.move) EndWhip(player);
		if (combat.GetPhase() == ag::Phase::guard) {
			const auto ticket = (host.sequence << 2) | (equipped->side == ag::Side::right ? 1u : 0u) |
				(combat.GuardCovers(equipped->side, ag::Height::high) ? 2u : 0u);
			blocks.active.store(ticket);
		}
		host.player = nullptr;
	}

	static void Disarm(RE::Actor* player,RE::Actor* victim,aw::GripHit grip)
	{
		if (!victim->IsHostileToActor(player) || victim->IsDisabled() ||
		    victim->parentCell!=player->parentCell) return;
		const bool left=grip==aw::GripHit::left;
		RE::TESObjectWEAP* held=nullptr;
		victim->ForEachEquippedItem([&](const RE::BGSInventoryItem& item) {
			using Result=RE::BSContainer::ForEachResult;
			if (!item.object || !item.IsEquipped() || item.flags.any(RE::BGSInventoryItem::Flag::kEquipStateLocked))
				return Result::kContinue;
			auto* weap=item.object->As<RE::TESObjectWEAP>();
			if (!weap || weap->HasKeywordString("MS_CombatShield") || weap->HasKeywordString("Arc_kw_AetherguardFist"))
				return Result::kContinue;
			auto* equip=static_cast<RE::BGSEquipType*>(weap)->equipSlot;
			const ID slot=equip ? static_cast<ID>(equip->GetFormID()) : 0;
			if (slot==0x49BE1 || slot==0x49BE2 || left!=(slot==0x13F43 || (item.flags.underlying()&7)==2))
				return Result::kContinue;
			held=weap;
			return Result::kStop;
		});
		if (held) {
			const bool queued=VmBridge::DisarmWhip(player,victim,held,left);
			REX::INFO("[AdaptiveWhip] tip disarm target={:08X} weapon={:08X} left={} queued={}",
			    victim->GetFormID(),held->GetFormID(),left,queued);
		}
	}

	bool WhipContact(ID id,unsigned phase,unsigned seat,aw::GripHit grip,Point at,float speed,float fraction,const MeleeMesh::Interface& materials)
	{
		auto& w=aw::state;
		auto* actor=Essence::PlayerActor();
		if (!Playing(actor) || !w.rig || !seat || seat>w.rig->last()) return false;
		const auto kg=whipHost.strikeStats.kg*fraction;
		const bool lash=w.rig==&aw::profiles[0];
		if (!phase || !id || phase!=w.window() || (lash && speed<MeleeMesh::whipMinNormalSpeed)) return false;
		// Scale the whole native packet (including modded bonuses) once by
		// the link's share. Use the local mass for penetration and hardness.
		const auto scale=lash ? fraction*MeleeMesh::energyScale(whipHost.strikeStats.kg,speed,18.f*w.rig->seats)
		                      : MeleeMesh::energyScale(kg,speed,18.f);
		const auto energy=materials.apply(scale,kg,speed);
		if (!(energy>0) || (!lash && !w.accept(phase,id))) return false;
		if (traceMelee) REX::INFO("[MeshMelee] segment={} kg={} speed={} scale={}",seat,kg,speed,energy);
		const auto& row=catalog.moves.find(whipAction.move)->second;
		const auto parts=w.fittings;
		const bool edged=w.pose(float(seat)/w.rig->last()).edge>=.5f;
		const float factor=parts.multiplier(edged,seat==w.rig->last(),phase);
		whipHost.player=actor;
		whipHost.whipTarget=id;
		whipHost.tickTime=static_cast<ag::Time>(milliseconds);
		whipHost.contactPoint=at;
		const auto result=whipHost.ResolveStrike({whipAction,1.f,
			row.value*factor*energy*(phase==2?aw::returnScale:1.f)});
		whipHost.player=nullptr;
		whipHost.whipTarget=0;
		REX::INFO("[AdaptiveWhip] {} phase={} target={:08X} result={} seat={} kg={:.4f} normalSpeed={:.3f} energyScale={:.3f}",
		    w.sequence,phase,id,int(result),seat,kg,speed,energy);
		if (result!=ag::Result::hit && result!=ag::Result::submitted) return false;
		WhipImpact impact{whipHost.receipt,w.sequence,parts,grip,edged,w.canDisarm(phase,seat,grip!=aw::GripHit::none)};
		impact.receipt.expected.target=id;
		if (result==ag::Result::submitted) {
			if (delayedWhip.size()>=64) return false;
			delayedWhip.push_back(impact);
			return true; // show mesh contact sparks while waiting for damage
		}
		return FinishWhipImpact(actor,impact);
	}

	static bool FinishWhipImpact(RE::Actor* actor,const WhipImpact& impact)
	{
		auto& w=aw::state;
		const auto id=impact.receipt.expected.target;
		const auto& parts=impact.parts;
		const bool edged=impact.edged;
		w.landed=true;
		if (auto* victim=RE::TESForm::LookupByID<RE::Actor>(id); victim && !victim->IsDead()) {
			if (victim->IsDisabled() || victim->parentCell!=actor->parentCell) return false;
			if (parts.bonus()>0) Kinetics::ApplyPressure(victim,parts.bonus());
			if (parts.element()==aw::Element::arc) {
				const auto center=victim->GetPosition();
				for (auto* other:Targeting::HostilesNearPoint(actor,center,2.5f)) {
					if (!other || other==victim || other==actor || other->IsDead() || other->IsDisabled() ||
					    other->parentCell!=actor->parentCell || !other->IsHostileToActor(actor)) continue;
					auto dir=other->GetPosition()-center;
					const float span=dir.Unitize();
					const auto from=center+Point{0,0,1.f};
					if (!(span>.8f && span<=2.5f) || !Clear(actor,from+dir*.4f,from+dir*(span-.4f))) continue;
					Kinetics::ApplyPressure(other,3.f);
					if (auto plasma=FLP::Catalog::Lookup("plasma")) {
						VisualFx::Overlay(from,dir,*plasma,10,span*6.f,.17f);
						VisualFx::OverlayBurst(from+dir*span,*plasma,.085f);
					}
					break;
				}
			}
			if (victim->IsDead()) return true;
			if (impact.disarm) Disarm(actor,victim,impact.grip);
			const bool push=edged && parts.joints==aw::Hinges::breaker;
			const bool pull=!edged && parts.braid==aw::Braid::snare;
			auto delta=actor->GetPosition()-victim->GetPosition();
			delta.z=0;
			const float distance=delta.Unitize();
			if (push) delta=delta*-1.f;
			if ((push || pull || w.move==aw::hook) && distance>(push?.1f:.7f) && LandingRoom(victim,delta,.45f))
				Havok::Impulse(victim,delta*(push?3.f:pull?2.6f:2.f),false);
			if (w.move==aw::hook || parts.element()==aw::Element::rime)
				(void)victim->NotifyAnimationGraphImpl(RE::BSFixedString{"staggerStart"});
		}
		return true;
	}
}

bool ARC::AdaptiveWhip::hit(unsigned target,unsigned phase,unsigned seat,GripHit grip,float x,float y,float z,float speed,float fraction,const MeleeMesh::Interface& materials)
{
	return ARC::Aetherguard::WhipContact(target,phase,seat,grip,{x,y,z},speed,fraction,materials);
}
