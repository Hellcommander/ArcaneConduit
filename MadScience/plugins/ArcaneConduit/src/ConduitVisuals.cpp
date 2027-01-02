#include "WeaponPosePass.h"
#include "RE/N/NiUpdateData.h"
#include "ConduitVisuals.h"
#include "ConduitClone.h"
#include "Arc7Motion.h"
#include "Arc7Crystal.h"
#include "Arc7Arms.h"
#include "../../DualWield/src/DualWield.h"
#include "RE/B/BSFixedString.h"
#include "ChargeMode.h"
#include "AsterMotion.h"
#include "RE/P/PlayerCamera.h"
#include "SummonMotion.h"
#include "ImportedSpellRuntime.h"
#include "Targeting.h"
#include "Input.h"
#include "PlaceAim.h"
#include "Ward.h"
#include "Muzzle.h"
#include "Cloak.h"

#include "Config.h"
#include "Conduit.h"
#include "Essence.h"
#include "Overheat.h"
#include "Parts.h"
#include "SpellGrid.h"
#include "VmBridge.h"
#include "VisualFx.h"

#include "FluidTags.h"

#include "Util/Bus.h"
#include "Util/TickProfile.h"

#include "Util/Ini.h"
#include "RE/A/Actor.h"
#include "RE/E/Events.h"
#include "RE/N/NiSmartPointer.h"
#include "RE/N/NiAVObject.h"
#include "RE/N/NiNode.h"
#include "RE/N/NiPoint.h"
#include "RE/N/NiQuaternion.h"

#include "REX/LOG.h"

#include <algorithm>
#include <atomic>
#include <optional>
#include <iterator>
#include <mutex>
#include <cmath>
#include <cctype>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace ARC::ConduitVisuals
{
	namespace
	{
		struct Rest
		{
			RE::NiPoint3 position{};
			float        scale{ 1.0f };
			RE::NiMatrix3 rotate{};
			float		y{ 0.0f };
			bool		 captured{ false };
		};

		struct Profile
		{
			const char* needle{ "" };
			float       expand{ 0.10f };
			float       compress{ 0.0f };
			const char* absorb{ "" };  // comma list; empty = every material
		};

		// Combination of FLP roles. Incoming spell energy only fully drives a
		// node whose absorb list contains that Catalog name (mismatch = 0.28).
		constexpr Profile kProfiles[] = {
			{ "materialstrip", 0.16f, 0.00f, "ember,plasma,mist,slush,gel,iron,tar,prismatic_solvent,oil,ice,blood" },
			{ "lattice",       0.12f, 0.00f, "plasma,mist,ember,prismatic_solvent" },
			{ "weave",         0.08f, 0.00f, "plasma,mist,prismatic_solvent" },
			{ "rails",         0.14f, 0.00f, "ember,plasma,mist,slush,gel,oil,ice" },
			{ "barrel",        0.06f, 0.00f, "ember,plasma,mist,slush,gel" },
			{ "rodring",       0.05f, 0.00f, "plasma,ember,mist" },
			{ "rod_",          0.07f, 0.00f, "plasma,ember,mist" },
			{ "vent_",		0.10f, 0.00f, "mist,plasma,ember,prismatic_solvent,slush,gel" },
			{ "irisports",	0.18f, 0.00f, "mist,plasma,ember,prismatic_solvent,slush,gel,oil" },
			{ "ring_02",	  0.16f, 0.00f, "ember,plasma,mist,slush,gel,oil" },
			{ "ring_",         0.20f, 0.00f, "ember,plasma,mist,slush,gel,oil" },
			{ "focuslens",     0.00f, 0.28f, "plasma,ember,mist,slush,prismatic_solvent" },
			{ "focus",         0.00f, 0.16f, "plasma,ember,mist,slush" },
			{ "griptap",       0.10f, 0.00f, "plasma,mist,ember" },
			{ "grip",          0.07f, 0.00f, "plasma,mist" },
			{ "cell",          0.11f, 0.00f, "plasma,ember,mist,prismatic_solvent" },
			{ "mag",           0.05f, 0.00f, "ember,plasma,mist,slush,gel" },
		};

		std::string                              g_activeMaterial;
		std::uint32_t                            g_activeShader{ 0 };
		bool                                     g_shaderOn{ false };
		float                                    g_refreshLeft{ 0.0f };
		float                                    g_fill{ 0.0f };
		float                                    g_target{ 0.0f };
		// Equip and cast envelopes are continuous across camera switches.
		// Only assemblies with the eight tip emitters use the Aster sequence.
		bool g_aster = false;
		AsterMotion g_motion;
		float g_moduleCharge{ -1.f };
		RE::NiMatrix3 g_orbit{};
		bool g_cancelVisual = false;
		int g_order = 1;
		bool g_cloaked = false;
		bool g_gridChanged = false;  // guarded by g_gridLock
		float g_deploy = 0.0f;
		float g_recovery = 0.0f;
		bool g_closeView = false;
		float g_flash{ 0.0f };
		float g_charge{ 0.0f };
		float g_return{ 0.0f };
		float g_guard{ 0.0f };
		float g_merge{ 0.0f };
		Pattern g_pattern{ Pattern::Outward };
		Pattern g_preview{ Pattern::Outward };
		std::string g_partner;
		bool g_ports{ false };
		float									g_opening{ 0.0f };
		float                                    g_rodTurns{ 0.0f };
		bool                                     g_wasLocked{ false };
		std::string                              g_pulseMat;
		std::string                              g_pulseSchool;
		std::unordered_map<const RE::NiAVObject*, Rest>    g_rest;

		// Update runs on the plugin tick, a job thread the game waits for, so
		// everything it does lands on the frame time. It used to walk the
		// equipped items three times a frame under the inventory lock
		// (Conduit::Equipped), compile the grid twice, and walk the player's
		// whole 3D tree; that cost 15-265 ms a frame by 2026-12-06.
		//
		// Now it is fed by the event bus. Equip changes (TESEquipEvent on the
		// player), grid edits (SpellGrid publishes Conduit.Grid.Changed) and
		// World.Ready are handled on the main tick, which reads the inventory
		// and compiles the grid there, off the job thread, once per change.
		// Update reads the cached results. The Conduit's nodes are found by a
		// walk of the player's 3D only after an equip change or a 3D swap, and
		// then driven directly.
		constexpr const char* kEquipTopic = "Conduit.Equip.Changed";

		std::atomic<bool> g_equipped{ false };
		std::mutex        g_gridLock;  // g_liveMat, g_liveSchool
		std::string       g_liveMat;
		std::string	   g_liveSchool;
		struct CastPulse
		{
			float energy{ -1.0f };
			bool ports{ false };
			std::string material;
			std::string school;
			Pattern pattern{ Pattern::Outward };
			std::string partner;
			bool fused{ false };
		};
		CastPulse g_pending;  // protected by g_gridLock, consumed on the visual tick

		struct Driven
		{
			RE::NiPointer<RE::NiAVObject> obj;
			std::string                   key;  // lower-case node name
		};
		std::vector<Driven>   g_nodes;
		const RE::NiAVObject* g_nodesRoot{ nullptr };
		const RE::NiAVObject* g_bodyRoot{ nullptr };
		float g_frameCheckLeft{ 0.0f };
		// Rescans still to run after an equip change, and the time to the next.
		// The weapon's 3D attaches a few frames after the equip event, so one
		// scan right away is not enough.
		std::atomic<int>      g_rescans{ 0 };
		float                 g_rescanLeft{ 0.0f };
		constexpr float       kRescanDelays[] = { 0.0f, 0.4f, 1.2f };

		std::vector<SFCF::Bus::Token> g_subs;
		bool                          g_installed{ false };

		[[nodiscard]] std::string Lower(std::string a_s)
		{
			std::transform(a_s.begin(), a_s.end(), a_s.begin(), [](unsigned char c) {
				return static_cast<char>(std::tolower(c));
			});
			return a_s;
		}

		[[nodiscard]] std::string_view NodeName(RE::NiAVObject* a_obj)
		{
			if (!a_obj || !a_obj->name.c_str()) {
				return {};
			}
			return a_obj->name.c_str();
		}

		#include "WeaponForms.inl"
		#include "ConduitHands.inl"

		[[nodiscard]] bool IsConduitNode(std::string_view a_name)
		{
			const auto n = Lower(std::string(a_name));
			return n.find("conduit") != std::string::npos ||
			       n.find("flp_materialstrip") != std::string::npos ||
			       n.find("flp_barrelrails") != std::string::npos ||
			       n.find("flp_rodarray") != std::string::npos ||
			       n.find("flp_focusnode") != std::string::npos ||
			       n.find("flp_gripveins") != std::string::npos ||
			       n.find("flp_hexlattice") != std::string::npos ||
			       n.find("flp_weavemodule") != std::string::npos ||
			       n.find("flp_cellbay") != std::string::npos ||
			       n.find("flp_magwell") != std::string::npos;
		}

		[[nodiscard]] const Profile* MatchProfile(std::string_view a_name)
		{
			const auto n = Lower(std::string(a_name));
			for (const auto& p : kProfiles) {
				if (n.find(p.needle) != std::string::npos) {
					return &p;
				}
			}
			return nullptr;
		}

		[[nodiscard]] bool Absorbs(const Profile& a_p, std::string_view a_material)
		{
			if (!a_p.absorb || !a_p.absorb[0] || a_material.empty()) {
				return true;
			}
			const auto mat = Lower(std::string(a_material));
			std::string_view list{ a_p.absorb };
			std::size_t      start = 0;
			while (start <= list.size()) {
				const auto comma = list.find(',', start);
				const auto tok = list.substr(start, comma == std::string_view::npos ? list.npos : comma - start);
				if (Lower(std::string(tok)) == mat) {
					return true;
				}
				if (comma == std::string_view::npos) {
					break;
				}
				start = comma + 1;
			}
			return false;
		}

		[[nodiscard]] RE::NiAVObject* Root3D(RE::TESObjectREFR* a_ref)
		{
			if (!a_ref) {
				return nullptr;
			}
			const auto lock = a_ref->loadedData.LockRead();
			const auto* data = *lock;
			return data ? data->data3D.get() : nullptr;
		}

		// Main tick. Material and school of the live loadout's root branch,
		// from one compile per grid change.
		void RefreshGrid()
		{
			const auto spell = Grid::Compile();
			std::string mat;
			std::string school;
			if (spell.valid && !spell.branches.empty()) {
				mat = spell.branches.front().material;
				school = spell.branches.front().school;
			}
			const std::scoped_lock lock(g_gridLock);
			g_liveMat = std::move(mat);
			g_liveSchool = std::move(school);
			g_preview = spell.valid && !spell.branches.empty() && !spell.branches.front().spells.empty() ?
				SummonPattern(spell.branches.front().spells.front(), Pattern::Outward) : Pattern::Outward;
			g_gridChanged = true;
			g_pending = {};
		}

		// Main tick. Re-reads the inventory once per equip change and asks
		// Update to find the gun's nodes again.
        std::atomic<int> g_confirmEquip{0};
        void RefreshEquip()
		{
            // TESEquipEvent can precede the inventory hand flags and payload.
            // Recheck on the game tick after both short and delayed attaches.
            g_confirmEquip.store(3);
			ConduitClone::RefreshFuses(Essence::PlayerActor());
            g_requestedKit.store(ConduitClone::HandForm(Essence::PlayerActor(), false));
			g_requestedLeft.store(ConduitClone::HandForm(Essence::PlayerActor(), true));
			g_equipped.store(Conduit::Equipped());
			g_rescans.store(static_cast<int>(std::size(kRescanDelays)));
		}

		class EquipSink final : public RE::BSTEventSink<RE::TESEquipEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(
				const RE::TESEquipEvent& a_event,
				RE::BSTEventSource<RE::TESEquipEvent>* /*a_source*/) override
			{
				auto* actor = a_event.actor.get();
				if (actor && actor->IsPlayerRef()) {
					SFCF::Bus::Event e;
					e.topic = kEquipTopic;
					e.form = a_event.baseObject;
					e.value = a_event.equipped ? 1 : 0;
					e.coalesce = true;
					SFCF::Bus::Publish(std::move(e));
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};
		EquipSink g_equipSink;

		void StopTint(RE::Actor* a_player)
		{
			if (g_shaderOn && g_activeShader && a_player) {
				(void)VmBridge::StopShader(g_activeShader, a_player);
			}
			g_shaderOn = false;
			g_activeShader = 0;
			g_activeMaterial.clear();
			g_refreshLeft = 0.0f;
		}

		void PlayTint(RE::Actor* a_player, std::string_view a_material)
		{
			if (!a_player) {
				return;
			}
			const auto& cfg = Config::Get();
			const auto shader = cfg.ConduitVisualShader(VisualFx::GradeAlias(a_material));
			if (!shader) {
				return;
			}
			if (g_shaderOn && g_activeShader && g_activeShader != shader) {
				(void)VmBridge::StopShader(g_activeShader, a_player);
				g_shaderOn = false;
			}
			const float hold = std::max(1.5f, cfg.ConduitVisualRefresh());
			g_shaderOn = VmBridge::PlayShader(shader, a_player, hold);
			g_activeShader = shader;
			g_activeMaterial = std::string(a_material);
			g_refreshLeft = hold * 0.65f;
		}

		void RestoreNode(RE::NiAVObject* a_obj)
		{
			if (!a_obj) {
				return;
			}
			const auto name = std::string(NodeName(a_obj));
			if (auto it = g_rest.find(a_obj); it != g_rest.end() && it->second.captured) {
				a_obj->local.scale = it->second.scale;
				if (name.starts_with("Conduit_AimGlyph")) {
					a_obj->local.translate = it->second.position;
					a_obj->flags |= 1;
				}
				if (name.starts_with("Conduit_Flux") || name.starts_with("Conduit_Petal") || name.starts_with("Conduit_Spark"))
					a_obj->local.translate = it->second.position;
				if (name.starts_with("Conduit_Spark")) a_obj->flags &= ~std::uint64_t{ 1 };
				if (name == "Conduit_IrisPorts" || name.starts_with("Conduit_Flux")) {
					a_obj->flags |= 1;
				}
				a_obj->local.rotate = it->second.rotate;
				if (name == "Conduit_Ring_01" || name == "Conduit_Ring_02" ||
					name == "Conduit_Ring_Sigils_Light" || name == "Conduit_FocusLens" ||
					Lower(name).starts_with("conduit_rod_") || Lower(name).starts_with("conduit_vent_") ||
					name == "Conduit_IrisPorts" || name == "Conduit_Trigger") {
					a_obj->local.translate.y = it->second.y;
				}
			}
			if (auto* node = a_obj->GetAsNiNode()) {
				for (auto& child : node->Children()) {
					RestoreNode(child.get());
				}
			}
		}

		// Drives one Conduit node found by CollectNodes. Each matched node gets
		// its own factor, as when the whole tree was walked every frame.
		void DriveOne(
			RE::NiAVObject*    a_obj,
			const std::string& a_key,
			float              a_fill,
			std::string_view   a_material,
			std::string_view   a_school)
		{
			if (!a_obj) {
				return;
			}
			const auto name = NodeName(a_obj);
			{
				const auto& key = a_key;
				if (key=="conduitdummyspine") return; // engine attachment, not an animated part
                auto& rest = g_rest[a_obj];
				if (!rest.captured) {
					rest.position = a_obj->local.translate;
					rest.scale = a_obj->local.scale;
					rest.rotate = a_obj->local.rotate;
					rest.y = a_obj->local.translate.y;
					rest.captured = true;
				}

				if (key.starts_with("conduit_aimglyph")) {
					// The two glyphs are separate planes on the removable optic.
					// Project the same camera line used by Muzzle into each plane.
					a_obj->flags |= 1;
					a_obj->local.translate = rest.position;
					auto* cam = RE::PlayerCamera::GetSingleton();
					if (!cam || !cam->cameraRoot || !a_obj->parent ||
						!cam->QCameraEquals(RE::CameraState::kIronSights)) return;
					const auto& eye = cam->cameraRoot->world;
					const auto& frame = a_obj->parent->world;
					if (frame.scale <= .0001f) return;
					const RE::NiPoint3 forward{0.f, 1.f, 0.f};
					const auto ray = eye.rotate * forward;
					const auto normal = frame.rotate * forward;
					const auto center = frame.translate + (frame.rotate * rest.position) * frame.scale;
					const auto delta = center - eye.translate;
					const float cosine = ray.Dot(normal);
					if (cosine < .85f) return;
					const float distance = delta.Dot(normal) / cosine;
					if (distance < .04f || distance > 2.f) return;
					const auto offset = ray * distance - delta;
					const float dx = offset.Dot(frame.rotate * RE::NiPoint3{1.f,0.f,0.f}) / frame.scale;
					const float dz = offset.Dot(frame.rotate * RE::NiPoint3{0.f,0.f,1.f}) / frame.scale;
					if (!(std::abs(dx) < .075f && std::abs(dz) < .075f)) return;
					a_obj->local.translate.x += dx;
					a_obj->local.translate.z += dz;
					a_obj->flags &= ~std::uint64_t{1};
					return;
				}
				// Rigid slot roots carry sockets. Only the local artwork underneath may deform.
				if (key.starts_with("weap_conduit")) {
					return;
				}
				float factor = 1.0f;
				if (const auto* p = MatchProfile(name)) {
					const auto tags = FLP::ParseTags(name);
					float      expand = p->expand;
					float      compress = p->compress;
					if (tags.hasExpand && tags.expand > 0.0f) {
						expand = tags.expand;
					}
					if (tags.hasCompress && tags.compress > 0.0f) {
						compress = tags.compress;
					}
					float drive = a_fill;
					const bool tagged = Absorbs(*p, a_material);
					if (!tagged) {
						drive *= 0.28f;
					}
					const auto school = Lower(std::string(a_school));
					if (school.find("volt") != std::string::npos || school.find("plasma") != std::string::npos) {
						if (key.find("rod") != std::string::npos) {
							drive = std::min(1.0f, drive * 1.15f);
						}
					}
					if (school.find("cryo") != std::string::npos || school.find("frost") != std::string::npos) {
						if (key.find("focus") != std::string::npos) {
							compress *= 1.2f;
						}
					}
					factor = std::max(0.08f, 1.0f + expand * drive - compress * drive);
					factor *= VisualFx::MeshScale();
					if (VisualFx::Resolve().hydraTurrets &&
					    (key.find("weave") != std::string::npos ||
					     key.find("lattice") != std::string::npos ||
					     key.find("rod") != std::string::npos)) {
						factor *= 1.06f;
					}
				}

				// Bound travel around the individual pivots even with stacked warp/Hydra modifiers.
				if (key == "conduit_ring_01" || key == "conduit_ring_02") {
					factor = std::clamp(factor, 0.88f, 1.21f);
				} else if (key == "conduit_ring_sigils" || key == "conduit_ring_iris") {
					factor = std::clamp(factor, 0.85f, 1.22f);
				} else if (key == "conduit_focus" || key == "conduit_focuslens") {
					factor = std::clamp(factor, 0.60f, 1.08f);
				} else if (key.starts_with("conduit_rod")) {
					factor = std::clamp(factor, 0.91f, 1.09f);
				} else if (key.starts_with("conduit_vent_") || key == "conduit_irisports") {
					const bool port = key == "conduit_irisports";
					const float travel = g_wasLocked || (g_pattern == Pattern::Self || g_pattern == Pattern::Ward || g_pattern == Pattern::Cloak) || (port && !g_ports) ? 0.0f : g_flash;
					if (port) {
						a_obj->flags = travel > 0.0f ? (a_obj->flags & ~std::uint64_t{ 1 }) : (a_obj->flags | 1);
					}
					a_obj->local.translate.y = rest.y + travel * (port ? 0.014f : 0.006f);
					factor = 1.0f + travel * (std::clamp(factor, 1.0f, 1.20f) - 1.0f);
				} else if (key == "conduit_trigger") {
					a_obj->local.translate.y = rest.y - 0.005f * g_flash;
				} else if (key == "conduit_fireplate") {
					factor = 1.0f + 0.12f * g_flash;
				} else if (key == "conduit_lattice") {
					factor = 1.0f + std::clamp(factor - 1.0f, -0.05f, 0.08f) *
						(0.7f + 0.3f * std::sin(g_rodTurns * 6.2831853f));
				} else if (key == "conduit_materialstrip" || key == "conduit_grip") {
					factor = std::clamp(factor, 0.98f, 1.02f);
				} else if (key.starts_with("conduit_")) {
					factor = std::clamp(factor, 0.9f, 1.12f);
				}
				// Body: staggered iris fan and a travelling ring wave. In the sight
				// picture both banks unlock together with a shorter linear stroke.
				const float t = 1.0f - g_recovery;
				if (key.starts_with("conduit_spark") && key.back() >= '0' && key.back() <= '5') {
					const auto bead = g_motion.Particle(key.back() - '0');
					a_obj->local.translate = RE::NiPoint3{ bead.x, rest.y + bead.y, bead.z };
					a_obj->local.scale = rest.scale * std::max(.001f, bead.scale);
					a_obj->flags = bead.scale > .01f ? (a_obj->flags & ~std::uint64_t{ 1 }) : (a_obj->flags | 1);
					return;
				}
				if (key == "conduit_dial_l" || key == "conduit_dial_r") {
					RE::NiQuaternion q;
					q.FromAngleAxis((key.back() == 'l' ? -1.f : 1.f) * g_motion.DialAngle(), RE::NiPoint3{ 1.f, 0.f, 0.f });
					RE::NiMatrix3 turn;
					q.ToMatrix(turn);
					a_obj->local.rotate = rest.rotate * turn;
					a_obj->local.scale = rest.scale;
					return;
				}
				if (key.starts_with("conduit_flux")) {
					// Each ray is authored at its open tip. Scaling about that
					// point advances a luminous bead to the shared focus.
					const bool core = key == "conduit_fluxcore";
					const float grow = core ? g_motion.focus : g_motion.Strand(key.back() - '0');
					a_obj->local.translate = g_orbit * rest.position;
					a_obj->local.rotate = g_orbit * rest.rotate;
					if (core) a_obj->local.translate.y = rest.y - .32f * g_motion.recall;
					a_obj->flags = grow > 0.001f ? (a_obj->flags & ~std::uint64_t{ 1 }) : (a_obj->flags | 1);
					a_obj->local.scale = rest.scale * std::max(0.001f, grow);
					return;
				}
				const float sweep = std::sin(3.14159265f * g_deploy);
				const float kick = g_pattern == Pattern::Outward && !g_wasLocked ?
					6.0f * t * g_recovery * g_recovery * g_recovery : 0.0f;
				const float stroke = g_closeView ? 0.38f : 1.0f;
				constexpr std::string_view petal = "conduit_petal";
				if (key.starts_with(petal) && key.size() > petal.size() &&
					key[petal.size()] >= '0' && key[petal.size()] <= '7') {
					// The local pivot is at the brass pin. Tangent cross +Y points outwards.
					const int index = key[petal.size()] - '0';
					const float az = (index + 0.5f) * 0.78539816f;
					RE::NiQuaternion hinge;
					const float delay = g_closeView ? 0.0f : 0.045f * (index % 4);
					const float u = std::clamp((g_deploy - delay) / (1.0f - delay), 0.0f, 1.0f);
					const float fan = std::sin(3.14159265f * u);
					const float aperture = g_wasLocked ? g_opening : std::clamp(
						g_opening * u + stroke * (0.26f * fan + 0.20f * kick), 0.0f, 0.38f);
					// Fully folded at idle. The two upper petals flank the sight notch.
					const float bloomAngle = g_motion.Hinge(index, g_closeView, g_cloaked, g_order);
					if (g_aster) factor = 1.0f;
					hinge.FromAngleAxis(g_aster ? bloomAngle * AsterMotion::kPetalTravel : aperture, RE::NiPoint3{ std::sin(az), 0.0f, -std::cos(az) });
					RE::NiMatrix3 tilt;
					hinge.ToMatrix(tilt);
					a_obj->local.rotate = rest.rotate * tilt;
					if (g_aster) {
						a_obj->local.translate = g_orbit * rest.position;
						a_obj->local.rotate = g_orbit * a_obj->local.rotate;
					}
				} else if (key.starts_with("conduit_rod_0") && key.size() == 14 && key.back() >= '1' && key.back() <= '5') {
					const float phase = (key.back() - '1') * 1.25663706f;
					const float angle = g_aster ? g_motion.cage : g_rodTurns * 6.2831853f;
					a_obj->local.translate.y = rest.y + (g_aster ? .0025f * g_motion.drive : .012f * a_fill) * std::sin(angle + phase);
					RE::NiQuaternion spin;
					spin.FromAngleAxis(g_aster ? angle : angle + 0.12f * a_fill * std::sin(phase + angle), RE::NiPoint3{ 0.0f, 1.0f, 0.0f });
					RE::NiMatrix3 yaw;
					spin.ToMatrix(yaw);
					a_obj->local.rotate = rest.rotate * yaw;
				} else if (key.find("rodring") != std::string::npos) {
					RE::NiQuaternion spin;
					spin.FromAngleAxis(g_aster ? -g_motion.cage : g_rodTurns * 6.2831853f, RE::NiPoint3{ 0.0f, 1.0f, 0.0f });
					RE::NiMatrix3 yaw;
					spin.ToMatrix(yaw);
					a_obj->local.rotate = rest.rotate * yaw;
				} else {
					a_obj->local.rotate = rest.rotate;
				}

				// Move only along the loom axis. The rail, attachments and projectile
				// origin keep their rest positions throughout the cast.
				const float merge = std::sin(g_merge * 3.14159265f);
				const float back = std::sin(g_return * 3.14159265f);
				if (key == "conduit_ring_01" || key == "conduit_ring_02") {
					const float side = key == "conduit_ring_01" ? 1.0f : -1.0f;
					a_obj->local.translate.y = rest.y + side * (0.038f * g_charge + 0.068f * merge)
						- 0.025f * back + 0.018f * g_guard
						- stroke * (0.028f * kick + side * 0.022f * sweep);
					const float wave = g_closeView ? 0.0f : std::sin(6.2831853f * t) * g_recovery;
					if (g_aster) a_obj->local.translate.y = rest.y + g_motion.RingOffset(side);
					RE::NiQuaternion twist;
					twist.FromAngleAxis(g_aster ? g_motion.RingAngle(side) : side * stroke * (1.57f * sweep + 0.84f * kick + 0.65f * wave +
						0.90f * g_charge + 0.38f * g_guard), RE::NiPoint3{ 0.0f, 1.0f, 0.0f });
					RE::NiMatrix3 turn;
					twist.ToMatrix(turn);
					a_obj->local.rotate = rest.rotate * turn;
					factor = g_aster ? 1.f + .05f * g_motion.drive + .04f * g_motion.guard :
						std::min(1.21f, factor + 0.13f * g_guard);
				} else if (key == "conduit_ring_sigils_light") {
					a_obj->local.translate.y = rest.y + (g_aster ? -.004f * g_motion.recall : -.065f * back);
					RE::NiQuaternion circuit;
					circuit.FromAngleAxis(-6.2831853f * (g_merge + g_charge * 0.75f + g_return),
						RE::NiPoint3{ 0.0f, 1.0f, 0.0f });
					RE::NiMatrix3 spin;
					circuit.ToMatrix(spin);
					a_obj->local.rotate = rest.rotate * spin;
				} else if (key == "conduit_focuslens") {
					a_obj->local.translate.y = g_aster ? rest.y + g_motion.LensOffset() : rest.y - 0.036f * g_charge - 0.065f * back - stroke * 0.022f * kick;
					factor *= 1.0f - 0.25f * g_charge;
					if (g_aster && g_motion.marker > 0.f)
						factor *= .90f + .08f * std::sin(g_motion.phase);
				} else if (key == "conduit_ring_iris" && g_aster) {
					const float signal = g_motion.channel || g_motion.fused ?
						.5f + .5f * std::sin(g_motion.phase) : g_motion.marker;
					factor = std::clamp(factor + .12f * signal, .85f, 1.22f);
				}
				// Split portions of the Aster shell share seams.
				if (g_aster && (key.starts_with("conduit_rod") || key.starts_with("conduit_lattice") ||
					key.starts_with("conduit_mag") || key.starts_with("conduit_cell") ||
					key.starts_with("conduit_weave") || key.starts_with("conduit_grip") ||
					key.starts_with("conduit_barrel") || key == "conduit_focus")) factor = 1.f;
				a_obj->local.scale = rest.scale * factor;
			}
		}

		// [ConduitVisuals] bNodeDump=1 in ArcaneConduit.ini logs each found node's
		// subtree, parent chain and position on every scan (debug level). Off by
		// default: building it cost frames (2026-12-06).
		[[nodiscard]] bool NodeDump()
		{
			static const bool on = SFCF::Ini::FromPluginModule("ArcaneConduit.ini").GetBool("ConduitVisuals", "bNodeDump", false);
			return on;
		}

		void CollectNodes(RE::NiAVObject* a_obj, int a_depth)
		{
			if (!a_obj || a_depth > 64) {
				return;
			}
			const auto name = NodeName(a_obj);
			if (IsConduitNode(name)) {
				g_nodes.push_back(Driven{ RE::NiPointer<RE::NiAVObject>(a_obj), Lower(std::string(name)) });
			}
			if (auto* node = a_obj->GetAsNiNode()) {
				for (auto& child : node->Children()) {
					CollectNodes(child.get(), a_depth + 1);
				}
			}
		}

		// School glow on the gun itself (2026-12-07, replaces the EFSH on the whole
		// player, which looked like thermal vision). Every glowing part carries one
		// hidden "Tint_<School>" copy of its geometry_0 with that school's emission
		// (ArcaneConduit/tools/conduit_tint.py); the docked spell's school copy is
		// shown and the plain geometry_0 (blue) hidden. A school without a copy keeps
		// the plain look. [ConduitVisuals] bSchoolTint=0 turns it off.
		struct TintNode
		{
			RE::NiPointer<RE::NiAVObject> obj;
			std::string                   school;  // lower case; empty = the plain geometry_0
		};
		std::vector<TintNode> g_tints;
		std::string           g_tintShown{ "\x01" };  // forces the first apply

		[[nodiscard]] bool SchoolTint()
		{
			static const bool on = SFCF::Ini::FromPluginModule("ArcaneConduit.ini").GetBool("ConduitVisuals", "bSchoolTint", true);
			return on;
		}

		void CollectTints(RE::NiAVObject* a_obj, int a_depth)
		{
			auto* node = a_obj && a_depth <= 32 ? a_obj->GetAsNiNode() : nullptr;
			if (!node) {
				return;
			}
			bool tinted = false;
			for (auto& child : node->Children()) {
				if (child && NodeName(child.get()).starts_with("Tint_")) {
					tinted = true;
					break;
				}
			}
			for (auto& child : node->Children()) {
				if (!child) {
					continue;
				}
				const auto name = NodeName(child.get());
				if (name.starts_with("Tint_")) {
					g_tints.push_back({ RE::NiPointer<RE::NiAVObject>(child.get()), Lower(std::string(name.substr(5))) });
				} else if (tinted && name == "geometry_0") {
					g_tints.push_back({ RE::NiPointer<RE::NiAVObject>(child.get()), {} });
				} else {
					CollectTints(child.get(), a_depth + 1);
				}
			}
		}

		void ApplyTint(std::string_view a_school)
		{
			const auto want = Lower(std::string(a_school));
			const auto signature = want + "/" + g_partner;
			if (signature == g_tintShown || g_tints.empty()) {
				return;
			}
			const bool have = !want.empty() &&
			                  std::ranges::any_of(g_tints, [&](const TintNode& t) { return t.school == want; });
			for (const auto& t : g_tints) {
				const bool inner = !g_partner.empty() && t.school == g_partner && g_partner != want;
				const bool show = inner || (t.school.empty() ? !have : (have && t.school == want));
				if (auto* o = t.obj.get()) {
					// The second iris nests inside the first. Only change our own iris copies.
					if (o->parent && NodeName(o->parent).starts_with("Conduit_Ring_Iris")) {
						o->local.scale = inner ? 0.72f : 1.0f;
					}
					o->flags = show ? (o->flags & ~std::uint64_t{ 1 }) : (o->flags | 1);
				}
			}
			g_tintShown = signature;
			REX::INFO("[ConduitVisuals] gun glow: {}", have ? std::string(a_school) : std::string("plain (no copy for this school)"));
		}

		void DriveMesh(
			RE::Actor*       a_player,
			float            a_seconds,
			float            a_fill,
			std::string_view a_material,
			std::string_view a_school)
		{
			auto* body = Root3D(a_player);
			auto* view = Muzzle::ViewModel(a_player);
			auto* root = view ? view : body;
			g_closeView = view != nullptr;
			if (!root) {
				KitHands::Clear();
				ClearKits();
				for (const auto& d : g_nodes) RestoreNode(d.obj.get());
				g_rest.clear();
				g_tints.clear();
				g_nodes.clear();
				g_nodesRoot = nullptr;
				g_bodyRoot = nullptr;
				return;
			}
			const auto kit = g_requestedKit.load();
			const auto off = g_requestedLeft.load() == Kit::Sling ? Kit::Sling : Kit::Standard;
			const bool changed = kit != g_visibleKit || off != g_visibleLeft;
			auto* separateView = view != body ? view : nullptr;
			const bool drawn=(reinterpret_cast<const std::uint8_t*>(a_player)[0xFC]&7)>=3;
            static bool wasDrawn=false;
            bool scan = changed || root != g_nodesRoot || body != g_bodyRoot || drawn!=wasDrawn;
            wasDrawn=drawn;
// Detect a late 3D replacement even after the equip rescans finish.
			// An unchanged attachment must not restart the hand blend or drum.
			g_frameCheckLeft -= a_seconds;
			if (!scan && g_frameCheckLeft <= 0.f) {
				g_frameCheckLeft = .25f;
				scan = KitRig::Frame(body) != g_bodyKit.frame.get() ||
				       KitRig::Frame(separateView) != g_viewKit.frame.get() ||
				       (off == Kit::Sling && (KitRig::Frame(body,true) != g_leftBody.frame.get() ||
				         KitRig::Frame(separateView,true) != g_leftView.frame.get()));
			}
			if (const int left = g_rescans.load(); left > 0) {
				g_rescanLeft -= a_seconds;
				if (g_rescanLeft <= 0.0f) {
					scan = true;
					g_rescans.store(left - 1);
					const auto next = std::size(kRescanDelays) - static_cast<std::size_t>(left - 1);
					g_rescanLeft = next < std::size(kRescanDelays) ? kRescanDelays[next] : 0.0f;
				}
			}
			if (scan) {
				if (kit != g_visibleKit) {
					ResetKitMotion();
				}
				g_visibleKit = kit;
				g_visibleLeft = off;
				g_bodyRoot = body;
				g_frameCheckLeft = .25f;
				// A previous view can become the new body. Restore both before
				// either one captures a new baseline from the shared subtree.
				g_bodyKit.Clear();
				g_viewKit.Clear();
				g_leftBody.Clear();
				g_leftView.Clear();
				g_leftBody.Bind(body,off,true);
				g_leftView.Bind(separateView,off,true);
				g_bodyKit.Bind(body,kit);
				g_viewKit.Bind(separateView,kit);
				const bool heavySupport = kit == Kit::Standard && off == Kit::Standard && drawn &&
				                          g_bodyKit.frame && KitHands::Enabled() && !DW::Offhand();
				KitHands::body.Bind(heavySupport ||
				                    (kit != Kit::Sling && off != Kit::Sling && !g_bodyKit.moving.empty() && KitHands::Enabled()) ? body : nullptr,
				                    heavySupport ? g_bodyKit.frame.get() : nullptr);
				const bool viewSupport = kit == Kit::Standard && off == Kit::Standard && drawn &&
                    g_viewKit.frame && KitHands::Enabled() && !DW::Offhand();
                KitHands::view.Bind(viewSupport ||
                    (kit != Kit::Sling && off != Kit::Sling && !g_viewKit.moving.empty() && KitHands::Enabled()) ? separateView : nullptr,
                    viewSupport ? g_viewKit.frame.get() : nullptr);
				// Do not carry a transform from the body onto a same-named view node.
				for (const auto& d : g_nodes) RestoreNode(d.obj.get());
				g_rest.clear();
				g_nodesRoot = root;
				g_nodes.clear();
				SFCF_TICK(CollectNodes(root, 0));
				if (g_nodes.empty() && view && body && view != body) {
					SFCF_TICK(CollectNodes(body, 0));
				}
				g_aster = std::ranges::any_of(g_nodes, [](const Driven& d) { return d.key == "conduit_fluxcore"; });
				g_tints.clear();
				for (const auto& d : g_nodes) {
					CollectTints(d.obj.get(), 0);
				}
				g_tintShown = "\x01";  // new nodes: apply again
				// What the gun in hand is made of: one line per Conduit node,
				// with its children, scale, hidden bit and bound. Answers "is
				// the part attached?" vs "attached but not drawn" from the log.
				REX::INFO("[ConduitVisuals] scan: {} Conduit node(s) on the player", g_nodes.size());
				                static unsigned samples{};
                int lines = NodeDump() ? 0 : (drawn && samples++<6 ? 22 : 24);  // the dump walks every subtree: only on request
				for (const auto& d : g_nodes) {
					if (++lines > 24) {
						break;
					}
					auto* o = d.obj.get();
					// The whole subtree, nested in braces, so attached parts
					// show whatever their root is called ("WEAPON" for the spine).
					std::string kids;
					int         count = 0;
					auto        walk = [&](auto&& self, RE::NiAVObject* a_at, int a_depth) -> void {
                        if (!a_at || a_depth > 8 || ++count > 120) {
                            return;
                        }
                        kids += std::string(NodeName(a_at));
                        if (a_at->flags & 1) {
                            kids += "(hidden)";
                        }
                        if (auto* node = a_at->GetAsNiNode()) {
                            bool open = false;
                            for (auto& child : node->Children()) {
                                if (child) {
                                    kids += open ? ", " : " {";
                                    open = true;
                                    self(self, child.get(), a_depth + 1);
                                }
                            }
                            if (open) {
                                kids += "}";
                            }
                        }
					};
					walk(walk, o, 0);
					// Where it hangs: parent chain up to the root, and the world
					// position next to the player's, to tell holster from hand.
					std::string chain;
					int         up = 0;
					for (auto* p = o->parent; p && up < 12; p = p->parent, ++up) {
						chain += std::string(NodeName(p));
						if (p->flags & 1) {
							chain += "(hidden)";
						}
						chain += " < ";
					}
					const auto& w = o->world.translate;
					const auto& r = root->world.translate;
					REX::INFO("[ConduitVisuals]   {} scale {:.3f} world {:.3f} hidden {} bound r {:.3f} at ({:.2f}, {:.2f}, {:.2f}) from root | parents: {}| {}",
						d.key, o->local.scale, o->world.scale, (o->flags & 1) != 0, o->worldBound.radius,
						w.x - r.x, w.y - r.y, w.z - r.z, chain, kids);
				}
			}
			if(drawn) {
                auto recover=[&](RE::NiAVObject* model,KitRig& rig,bool left) {
                    if(!model || !rig.frame) return;
                    static const RE::BSFixedString mainSocket("Weapon"),offSocket("WeaponLeft");
                    auto* hand=model->GetObjectByName(left?offSocket:mainSocket);
                    if(!hand || KitRig::Frame(model,left)!=rig.frame.get()) return;
                    auto* part=rig.moving.empty()?rig.frame.get():rig.moving.front().object.get();
                    WeaponVisibility::publish(hand,part,left,model==separateView,false);
                    WeaponVisibility::recover(hand,part,drawn,[&](auto* dirty){
                        RE::NiUpdateData update{};
                        (void)dirty->UpdateWorldData(&update);
                        (void)dirty->UpdateTransformAndBounds(&update);
                        static unsigned reports{};
                        if(reports++<12) REX::INFO("[WeaponVisibility] {} left={} restored {} world={} radius={}",
                            model==body?"body":"view",left,NodeName(dirty),dirty->world.scale,dirty->worldBound.radius);
                    });
                };
                recover(body,g_bodyKit,false);
                recover(separateView,g_viewKit,false);
                if(off==Kit::Sling) {
                    recover(body,g_leftBody,true);
                    recover(separateView,g_leftView,true);
                }
            }
            for (const auto& d : g_nodes) {
				DriveOne(d.obj.get(), d.key, a_fill, a_material, a_school);
			}
			if (SchoolTint()) {
				ApplyTint(a_school);
			}
		}

		// Puts the driven nodes back to their captured rest pose. Uses the
		// cached node list rather than walking the player's 3D again.
		void RestoreMesh(RE::Actor* /*a_player*/)
		{
			for (const auto& d : g_nodes) {
				RestoreNode(d.obj.get());
			}
			g_nodes.clear();
			g_tints.clear();
			g_tintShown = "\x01";
			g_nodesRoot = nullptr;
			g_bodyRoot = nullptr;
			g_rest.clear();
			g_fill = 0.0f;
			g_target = 0.0f;
			g_rodTurns = 0.0f;
			g_opening = 0.0f;
			g_deploy = g_recovery = 0.0f;
			g_motion = {};
			g_aster = false;
			g_flash = g_charge = g_merge = g_return = g_guard = 0.0f;
			g_partner.clear();
			g_pattern = Pattern::Outward;
			g_ports = false;
			g_pulseSchool.clear();
			g_pulseMat.clear();
		}
	}

	void Pulse(float a_energy, std::string_view a_material, std::string_view a_school,
		Pattern a_pattern, std::string_view a_partner, bool a_fused)
	{
		// Snapshot the fitted hardware on the cast thread. Only Update touches the animation.
		const bool ports = a_school != "module" && std::ranges::any_of(Parts::Get().fitted, [](const auto& fit) {
			return Lower(fit.name) == "arc_omod_barrel_irisports";
		});
		const std::scoped_lock lock(g_gridLock);
		if (a_school != "module" || g_pending.energy < 0.0f) {
			g_pending = CastPulse{ std::clamp(a_energy, 0.0f, 1.0f), ports,
				std::string(a_material), std::string(a_school), a_pattern, Lower(std::string(a_partner)), a_fused };
		}
	}

	Pattern SummonPattern(RE::SpellItem* spell, Pattern fallback)
	{
		if (!spell) return fallback;
		const auto* id = spell->GetFormEditorID();
		if ((id && SummonMotion::IsDeployment(id)) || spell->HasKeywordString(Targeting::kTurretKeyword))
			return Pattern::Turret;
		if ((Targeting::IsFluxSpell(spell) && std::string_view(FluxRuntime::ModeName(spell)) == "summon") ||
			Targeting::IsAmalgamSpell(spell) || Targeting::IsAngelSpell(spell) || Targeting::IsRatSwarmSpell(spell) ||
			Targeting::IsHostSpell(spell) || spell->HasKeywordString(Targeting::kDroneKeyword) ||
			(id && std::string_view(id) == "Arc_Spell_VoltCompanion"))
			return Pattern::Creature;
		return fallback;
	}

	// Spell modules run before Update on the game thread. Consume each
	// report once so the first frame without a report releases the bloom.
	void ReportCharge(float fraction)
	{
		g_moduleCharge = std::max(g_moduleCharge, std::clamp(fraction, 0.f, 1.f));
	}

	void CancelCast()
	{
		const std::scoped_lock lock(g_gridLock);
		g_cancelVisual = true;
		g_pending = {};
	}

	void Update(float a_seconds)
	{
		const float moduleCharge = g_moduleCharge;
		g_moduleCharge = -1.f;
		const auto& cfg = Config::Get();
		auto*       player = Essence::PlayerActor();

        static float confirmDelay{};
        const int pending=g_confirmEquip.load();
        // Scripted equips and delayed assembly can finish after the equip bus settles.
        if (player && (pending==3 || (confirmDelay-=a_seconds)<=0.f)) {
            const auto right=ConduitClone::HandForm(player,false);
            const auto left=ConduitClone::HandForm(player,true);
            const bool equipped=right!=Kit::Standard || left==Kit::Sling || Conduit::Equipped();
            if (right!=g_requestedKit.load() || left!=g_requestedLeft.load() || equipped!=g_equipped.load()) {
                REX::INFO("[ConduitVisuals] hand refresh right={} left={} equipped={}",int(right),int(left),equipped);
                g_requestedKit.store(right);
                g_requestedLeft.store(left);
                g_equipped.store(equipped);
                g_rescans.store(static_cast<int>(std::size(kRescanDelays)));
            }
            confirmDelay=pending==3?.25f:1.f;
            int expected=pending;
            if (pending>0) g_confirmEquip.compare_exchange_strong(expected,pending-1);
        }

		// A workbench can replace the fuse without a new equip event.
        static float untilRefresh{};
        if (player && (g_requestedKit.load()==ConduitClone::WeaponForm::Sling ||
                       g_requestedLeft.load()==ConduitClone::WeaponForm::Sling) &&
            (untilRefresh-=a_seconds)<=0.f) {
            ConduitClone::RefreshFuses(player);
            untilRefresh=.2f;
        }
        if (!player || !g_equipped.load()) {
			Arc7::visible.store(0);
			KitHands::Clear();
			ClearKits();
			if (g_shaderOn) {
				StopTint(player);
			}
			if (!g_rest.empty() || g_deploy > 0.0f) {
				RestoreMesh(player);
			}
			g_wasLocked = false;
			return;
		}

		const bool locked = Overheat::ShutDown();
		if (locked && !g_wasLocked) {
			g_partner.clear();
			g_merge = g_return = g_recovery = g_flash = 0.f;
			g_pulseSchool.clear();
			g_pulseMat.clear();
			g_target = 1.0f;
			g_fill = 1.0f;
		}
		if (!locked && g_wasLocked) {
			g_target = 0.15f;
		}
		g_wasLocked = locked;

		std::string liveMat;
		std::string liveSchool;
		{
			const std::scoped_lock lock(g_gridLock);
			liveMat = g_liveMat;
			liveSchool = g_liveSchool;
			if (PlaceAim::Aiming() || ChargeMode::Gathering()) g_motion.kind = g_preview;
			if (g_gridChanged || g_cancelVisual) {
				const float angle = g_motion.spin, cage = g_motion.cage, flow = g_motion.flow;
				const float fold = std::min(.60f, g_motion.progress);
				g_target = 0.f;
				g_motion = {};
				g_motion.spin = angle;
				g_motion.cage = cage;
				g_motion.flow = flow;
				if (g_cancelVisual) g_motion.progress = fold;
				g_cancelVisual = g_gridChanged = false;
				g_partner.clear();
				g_pulseMat.clear();
				g_pulseSchool.clear();
				g_merge = g_return = g_recovery = g_flash = 0.0f;
				g_pattern = Pattern::Outward;
			}
			if (g_pending.energy >= 0.0f) {
				if (!locked) {
					g_target = g_pending.energy;
					g_fill = std::max(g_fill, g_target);
					if (g_pending.school != "module") {
						g_pattern = g_pending.pattern;
						g_ports = g_pending.ports && (g_pattern == Pattern::Outward || g_pattern == Pattern::Channel || g_pattern == Pattern::Place ||
							g_pattern == Pattern::Creature || g_pattern == Pattern::Turret);
						g_partner = std::move(g_pending.partner);
						g_merge = g_pending.fused ? 1.0f : 0.0f;
						g_return = g_pattern == Pattern::Self ? 1.0f : 0.0f;
						g_flash = 1.0f;
						g_kitFired = true;
						g_motion.Begin(g_pattern, g_pending.energy, g_pending.fused);
						g_recovery = 1.0f;
						g_pulseMat = std::move(g_pending.material);
						g_pulseSchool = std::move(g_pending.school);
					}
				}
				g_pending = {};
			}
		}
		const auto mat = g_pulseMat.empty() ? liveMat : g_pulseMat;
		// A previous discharge must never override a newly selected grid.
		const auto school = g_motion.casting && !g_pulseSchool.empty() ? g_pulseSchool : liveSchool;

		if (cfg.ConduitVisualsEnabled()) {
			if (mat.empty()) {
				if (g_shaderOn) {
					StopTint(player);
				}
			} else {
				g_refreshLeft -= a_seconds;
				if (Lower(mat) != Lower(g_activeMaterial) || !g_shaderOn || g_refreshLeft <= 0.0f) {
					PlayTint(player, mat);
				}
			}
		}

		const float heat = Overheat::Fraction();
		g_charge = locked ? 0.0f : std::max(ChargeMode::Progress(), moduleCharge);
		g_merge = std::max(0.0f, g_merge - 1.6f * a_seconds);
		g_return = std::max(0.0f, g_return - 2.0f * a_seconds);
		if (g_merge == 0.0f && !(g_motion.casting && g_motion.fused)) g_partner.clear();
		const bool ward = Ward::Count() > 0;
		g_cloaked = !ward && Cloak::Count() > 0;
		const bool shielding = !locked && (ward || g_cloaked);
		g_guard += ((shielding ? 1.0f : 0.0f) - g_guard) * (1.0f - std::exp(-16.0f * a_seconds));
		const float idle = std::max(0.12f + 0.35f * heat, g_charge);
		const float dt = std::max(0.0f, a_seconds);
		g_deploy = std::min(1.0f, g_deploy + dt / 0.72f);
		g_recovery = std::max(0.0f, g_recovery - dt / 0.48f);
		const auto id = Lower(school);
		g_order = id == "abyssal" || id == "gravitics" || id == "entropy" ? 3 : 1;
		const float cadence = id == "voltaics" || id == "pyrolysis" ? 14.f :
			id == "cryonics" || id == "hydromancy" ? 4.f : 8.f;
		const bool held = g_motion.channel && (Input::Held(Input::kMouseLeft) || Input::Held(Input::kGamepadRT));
		g_motion.Tick(dt, locked, held, ChargeMode::Gathering(), g_charge, PlaceAim::Aiming(), ward, g_cloaked, cadence, ChargeMode::GatheringFusion(), moduleCharge);
		RE::NiQuaternion orbit;
		orbit.FromAngleAxis(g_motion.spin, RE::NiPoint3{ 0.f, 1.f, 0.f });
		orbit.ToMatrix(g_orbit);
		if (g_motion.channel) g_target = std::max(g_target, g_motion.energy);
		g_flash = std::max(0.0f, g_flash - 3.2f * a_seconds);
		if (g_flash == 0.0f && !locked && !g_motion.casting) {
			g_target = idle;
			g_pulseMat.clear();
			g_pulseSchool.clear();
		}
		if (g_target < idle && !locked) {
			g_target = idle;
		}

		const float rate = locked ? 0.6f : 2.4f;
		if (g_fill < g_target) {
			g_fill = std::min(g_target, g_fill + rate * a_seconds);
		} else {
			g_fill = std::max(g_target, g_fill - 1.6f * a_seconds);
		}

		g_rodTurns += a_seconds * (0.35f + 1.8f * g_fill + (locked ? 0.0f : 0.15f)) *
			VisualFx::RodSpinMul() * (Lower(school) == "voltaics" ? 1.65f : 1.0f);
		if (g_rodTurns > 256.0f) {
			g_rodTurns -= 256.0f;
		}

		// Match the selected iris family even before the first cast.
		const float spread =
			id == "pyrolysis" || id == "entropy" || id == "kinetics" || id == "tactics" ? 0.10f :
			id == "abyssal" || id == "phasics" || id == "gravitics" || id == "vitalics" ? 0.19f :
			id == "cryonics" || id == "hydromancy" || id == "atmospherics" || id == "celestial" ? 0.24f :
			id == "voltaics" || id == "illumination" || id == "photonics" || id == "runics" ? 0.30f : 0.15f;
		const float goal = std::clamp(spread * (1.0f - g_return) + 0.08f * g_fill +
			0.23f * g_guard - 0.09f * g_charge, 0.0f, 0.38f);
		g_opening += (goal - g_opening) * (1.0f - std::exp(-10.0f * std::max(0.0f, a_seconds)));
		DriveMesh(player, a_seconds, g_fill, mat, school);
		DriveKits(dt);
		const unsigned slingMask = (g_visibleKit == Kit::Sling ? 1u : 0u) | (g_visibleLeft == Kit::Sling ? 2u : 0u);
		if (slingMask) {
			for(unsigned h=0;h<2;++h) Arc7::graphClock[h].store(
                (std::uint64_t(g_sling[h].last)<<32) | std::bit_cast<unsigned>(g_sling[h].age));
		}
		Arc7::visible.store(slingMask && KitHands::Enabled() ? slingMask : 0u);
		if (g_visibleKit == Kit::Standard) {
			const auto* camera = RE::PlayerCamera::GetSingleton();
			KitHands::body.TickHeavySupport(g_bodyKit,dt,camera && camera->IsInThirdPerson());
            KitHands::view.TickHeavySupport(g_viewKit,dt,g_closeView && camera && !camera->IsInThirdPerson());
		} else {
			KitHands::body.Tick(g_bodyKit,dt);
            KitHands::view.Tick(g_viewKit,dt);
		}
	}

	void Install()
	{
		if (g_installed) {
			return;
		}
		g_installed = true;

		if (auto* source = RE::TESEquipEvent::GetEventSource()) {
			source->RegisterSink(&g_equipSink);
		} else {
			REX::WARN("[ConduitVisuals] TESEquipEvent source missing; the Conduit look will only refresh on World.Ready.");
		}

		SFCF::Bus::Options opts;
		opts.owner = &g_equipSink;
		g_subs.push_back(SFCF::Bus::Subscribe(kEquipTopic, [](const SFCF::Bus::Event&) { RefreshEquip(); }, opts));
		g_subs.push_back(SFCF::Bus::Subscribe(Grid::kChangedTopic, [](const SFCF::Bus::Event&) { RefreshGrid(); }, opts));
		g_subs.push_back(SFCF::Bus::Subscribe("World.Ready", [](const SFCF::Bus::Event&) {
			RefreshEquip();
			RefreshGrid();
		}, opts));
		REX::INFO("[ConduitVisuals] driven by the event bus ({}, {}, World.Ready).", kEquipTopic, Grid::kChangedTopic);
	}
}
