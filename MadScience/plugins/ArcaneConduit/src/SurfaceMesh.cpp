#include "SurfaceMesh.h"

#include <queue>

#include "Util/Bus.h"
#include "Util/Jobs.h"
#include "Util/TickProfile.h"
#include "Util/EditorIDIndex.h"
#include "Util/ProcessActors.h"
#include "WorldRay.h"
#include "RE/T/TESObjectCELL.h"
#include "Targeting.h"
#include "RoboKitten.h"

#include "../../CreatureMount/src/Mount.h"

#include "RE/A/Actor.h"
#include "RE/N/NiAVObject.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/T/TESRace.h"
#include "RE/T/TESForm.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <map>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace ARC::SurfaceMesh
{
	namespace
	{
		// Actors near the player. Not SFCF::ProcessActors: on 1.16.244 its process lists come back empty (the
		// 2026-12-07 kitten test scanned 0 actors every time, so no kitten was ever found). Targeting's
		// ActorsNearPoint also walks the player's cell, which works (hostile lookups use it).
		template <class F>
		void ForEachNearbyActor(float a_range, F&& a_fn)
		{
			// Raw walk of the player's cell, no filter: Targeting::ActorsNearPoint drops dead / downed actors, and the
			// 2026-12-07 QASmoke run met the player and a spawned rat but never the kitten.
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!player) {
				return;
			}
			a_fn(player);
			auto* cell = player->parentCell;
			if (!cell) {
				return;
			}
			const auto p = player->GetPosition();
			cell->ForEachReferenceInRange(RE::NiPoint3A(p.x, p.y, p.z), a_range, [&](const RE::NiPointer<RE::TESObjectREFR>& a_ref) {
				auto* a = a_ref ? a_ref->As<RE::Actor>() : nullptr;
				if (a && a != player) {
					a_fn(a);
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
		}
	}

	namespace
	{
		// --- tuning (metres; the Robo-Kitten is ~0.3 m tall, ~1 m long in game) ---------
		constexpr float kCell = 0.25f;          // grid spacing
		constexpr float kDefaultRadius = 6.0f;  // mapped disc around the actor
		constexpr float kMaxRadius = 12.0f;
		constexpr float kRayAbove = 4.5f;       // rays start this far above the actor's feet (below a ceiling)
		constexpr float kRayBelow = 2.0f;       // ... and end this far below
		constexpr float kHeadroom = 0.45f;      // clear space needed above a top
		constexpr float kStep = 0.12f;          // walkable step between neighbouring samples
		constexpr float kPerchRise = 0.25f;     // patch counts as a perch this far above the floor
		constexpr float kJumpUp = 1.1f;         // highest jump (in-game size)
		constexpr float kJumpAcross = 1.8f;     // longest horizontal jump
		constexpr float kClimbUp = 4.0f;        // highest climb (needs a face to run up)
		constexpr float kDropDown = 2.5f;       // deepest drop
		constexpr int   kRaysPerFrame = 48;     // ray budget on the main tick (all watchers)
		constexpr float kRefreshSeconds = 1.5f; // re-sample a ring when the map is this old
		constexpr float kMoveRebuild = 1.0f;    // actor moved this far -> recenter the map
		constexpr std::size_t kMinPatchSamples = 3;
		constexpr float kMountMinRadius = 0.9f; // a creature this big (3D bound) can be climbed

		constexpr auto kTopicWatch = "Nav.Surface.Watch";
		constexpr auto kTopicUnwatch = "Nav.Surface.Unwatch";
		constexpr auto kTopicBuilt = "Nav.Surface.Built";

		struct Sample
		{
			float z{ 0.0f };
			bool  valid{ false };   // a top was hit
			bool  clear{ false };   // and has headroom
		};

		// One watcher's raw heightfield: a square grid centred on `cx, cy` at grid scale.
		struct BuildJob;
		struct Field
		{
			std::uint32_t       actor{ 0 };
			float               radius{ kDefaultRadius };
			float               cx{ 0.0f }, cy{ 0.0f }, floorZ{ 0.0f };
			float               rayTop{ 0.0f };     // sample rays start here: under the ceiling, if any
			int                 n{ 0 };             // samples per side
			std::vector<Sample> samples;            // n * n
			std::vector<int>    queue;              // sample indices still to cast
			std::size_t         cursor{ 0 };
			float               age{ 0.0f };
			bool                passOpen{ false };  // a sampling pass is running; build when it ends
			bool                needsCeiling{ true };
			std::weak_ptr<BuildJob> building;
			std::shared_ptr<BuildJob> validating;
			std::vector<Patch>  patches;            // latest build
			std::vector<Link>   links;
			std::vector<LivingMount> mounts;        // refreshed every pass
		};

		struct BuildJob
		{
			bool powered = false;
			std::uint32_t       actor{ 0 };
			float               cx{ 0.0f }, cy{ 0.0f }, floorZ{ 0.0f };
			int                 n{ 0 };
			std::vector<Sample> samples;
			// results
			std::size_t         checked{ 0 }, kept{ 0 };  // climb validation on the main tick
			std::vector<Patch>  patches;
			std::vector<Link>   links;
			std::vector<int>    sampleToPatch;
		};

		std::map<std::uint32_t, Field> g_fields;
		std::unordered_map<std::uint32_t, std::string> g_seatNames;
		std::uint64_t g_fieldEra{ 0 };
		std::uint32_t g_lastServed{ 0 };

		void SyncWorld()
		{
			if (const auto era = SFCF::Bus::Era(); era != g_fieldEra) {
				g_fields.clear();
				g_seatNames.clear();
				g_fieldEra = era;
			}
		}
		// Robo-Kittens near the player (RoboKitten::IsKittenActor) are watched automatically.
		constexpr float       kAutoScanSeconds = 2.0f;
		float                 g_autoTimer{ 0.0f };

		SFCF::Bus::Token g_watchSub, g_unwatchSub;
		std::uint64_t    g_rays{ 0 }, g_builds{ 0 };
		float            g_statTimer{ 0.0f };

		[[nodiscard]] RE::Actor* Resolve(std::uint32_t a_id)
		{
			auto* form = RE::TESForm::LookupByID(a_id);
			return form ? form->As<RE::Actor>() : nullptr;
		}

		[[nodiscard]] RE::NiPoint3 SamplePoint(const Field& a_f, int a_i)
		{
			const int   gx = a_i % a_f.n;
			const int   gy = a_i / a_f.n;
			const float half = (a_f.n - 1) * 0.5f;
			return { a_f.cx + (gx - half) * kCell, a_f.cy + (gy - half) * kCell, a_f.floorZ };
		}

		void Recenter(Field& a_f, const RE::NiPoint3& a_at)
		{
			// Snap the centre to the grid so samples line up across rebuilds.
			a_f.cx = std::round(a_at.x / kCell) * kCell;
			a_f.cy = std::round(a_at.y / kCell) * kCell;
			a_f.floorZ = a_at.z;
			a_f.building.reset();
			a_f.validating.reset();
			a_f.patches.clear();
			a_f.links.clear();
			a_f.mounts.clear();
			a_f.needsCeiling = true;
			a_f.n = static_cast<int>(std::ceil(a_f.radius * 2.0f / kCell)) | 1;
			a_f.samples.assign(static_cast<std::size_t>(a_f.n) * a_f.n, Sample{});
			if (a_f.queue.empty()) {
				const float r2 = a_f.radius * a_f.radius;
				// Cast inner samples first so the area right around the actor fills soonest.
				for (int i = 0; i < a_f.n * a_f.n; ++i) {
					const auto p = SamplePoint(a_f, i);
					const float dx = p.x - a_f.cx, dy = p.y - a_f.cy;
					if (dx * dx + dy * dy <= r2) {
						a_f.queue.push_back(i);
					}
				}
				std::sort(a_f.queue.begin(), a_f.queue.end(), [&](int a, int b) {
					const auto pa = SamplePoint(a_f, a), pb = SamplePoint(a_f, b);
					return (pa.x - a_f.cx) * (pa.x - a_f.cx) + (pa.y - a_f.cy) * (pa.y - a_f.cy) <
					       (pb.x - a_f.cx) * (pb.x - a_f.cx) + (pb.y - a_f.cy) * (pb.y - a_f.cy);
				});
			}
			a_f.cursor = 0;
			a_f.age = 0.0f;
			a_f.passOpen = true;
		}

		[[nodiscard]] Sample CastSample(const Field& a_f, int a_i)
		{
			const auto  p = SamplePoint(a_f, a_i);
			const RE::NiPoint3 from{ p.x, p.y, a_f.rayTop };
			const RE::NiPoint3 to{ p.x, p.y, a_f.floorZ - kRayBelow };
			const auto hit = WorldRay::Cast(from, to);
			++g_rays;
			Sample s;
			if (!hit.hit) {
				return s;
			}
			// Only roughly level tops: a steep normal is a wall side, not a top.
			if (hit.normal.z < 0.7f && (hit.normal.x != 0.0f || hit.normal.y != 0.0f || hit.normal.z != 0.0f)) {
				return s;
			}
			s.valid = true;
			s.z = hit.point.z;
			const RE::NiPoint3 up0{ p.x, p.y, s.z + 0.05f };
			const RE::NiPoint3 up1{ p.x, p.y, s.z + kHeadroom };
			const auto roof = WorldRay::Cast(up0, up1);
			++g_rays;
			s.clear = !roof.hit;
			return s;
		}

		// --- worker: pure data ----------------------------------------------------------
		void BuildOnWorker(BuildJob& a_job)
		{
			const int n = a_job.n;
			const int total = n * n;
			a_job.sampleToPatch.assign(static_cast<std::size_t>(total), -1);
			std::vector<std::vector<int>> members;

			// Flood fill: neighbours (4-way) join when both have headroom and the step is small.
			for (int i = 0; i < total; ++i) {
				const auto& s = a_job.samples[static_cast<std::size_t>(i)];
				if (!s.valid || !s.clear || a_job.sampleToPatch[static_cast<std::size_t>(i)] >= 0) {
					continue;
				}
				const int pid = static_cast<int>(members.size());
				members.emplace_back();
				std::vector<int> stack{ i };
				a_job.sampleToPatch[static_cast<std::size_t>(i)] = pid;
				while (!stack.empty()) {
					const int c = stack.back();
					stack.pop_back();
					members[static_cast<std::size_t>(pid)].push_back(c);
					const int cx = c % n, cy = c / n;
					const int nb[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
					for (const auto& d : nb) {
						const int x = cx + d[0], y = cy + d[1];
						if (x < 0 || y < 0 || x >= n || y >= n) {
							continue;
						}
						const int j = y * n + x;
						const auto& t = a_job.samples[static_cast<std::size_t>(j)];
						if (!t.valid || !t.clear || a_job.sampleToPatch[static_cast<std::size_t>(j)] >= 0) {
							continue;
						}
						if (std::fabs(t.z - a_job.samples[static_cast<std::size_t>(c)].z) > kStep) {
							continue;
						}
						a_job.sampleToPatch[static_cast<std::size_t>(j)] = pid;
						stack.push_back(j);
					}
				}
			}

			// Patches (tiny specks dropped: a stray hit on a pipe is not somewhere to stand).
			const float half = (n - 1) * 0.5f;
			std::vector<int> remap(members.size(), -1);
			for (std::size_t p = 0; p < members.size(); ++p) {
				const auto& m = members[p];
				if (m.size() < kMinPatchSamples) {
					continue;
				}
				Patch out;
				out.id = static_cast<std::uint32_t>(a_job.patches.size());
				out.minX = out.minY = 1e30f;
				out.maxX = out.maxY = -1e30f;
				double sx = 0, sy = 0, sz = 0;
				for (int c : m) {
					const float x = a_job.cx + ((c % n) - half) * kCell;
					const float y = a_job.cy + ((c / n) - half) * kCell;
					const float z = a_job.samples[static_cast<std::size_t>(c)].z;
					sx += x; sy += y; sz += z;
					out.minX = (std::min)(out.minX, x); out.maxX = (std::max)(out.maxX, x);
					out.minY = (std::min)(out.minY, y); out.maxY = (std::max)(out.maxY, y);
				}
				out.x = static_cast<float>(sx / m.size());
				out.y = static_cast<float>(sy / m.size());
				out.z = static_cast<float>(sz / m.size());
				out.area = static_cast<float>(m.size()) * kCell * kCell;
				out.perch = out.z > a_job.floorZ + kPerchRise;
				remap[p] = static_cast<int>(out.id);
				a_job.patches.push_back(out);
			}
			for (auto& v : a_job.sampleToPatch) {
				v = v >= 0 ? remap[static_cast<std::size_t>(v)] : -1;
			}

			// Links: for each pair of patches, the closest pair of their samples decides the
			// kind (rise and gap). Boundary samples only would be cheaper; patch counts are small
			// (tens), so a capped scan is fine on a worker.
			const auto np = a_job.patches.size();
			std::vector<std::vector<int>> cellsOf(np);
			for (int c = 0; c < total; ++c) {
				const int p = a_job.sampleToPatch[static_cast<std::size_t>(c)];
				if (p >= 0) {
					cellsOf[static_cast<std::size_t>(p)].push_back(c);
				}
			}
			auto pos = [&](int c) {
				return RE::NiPoint3{ a_job.cx + ((c % n) - half) * kCell, a_job.cy + ((c / n) - half) * kCell,
				                     a_job.samples[static_cast<std::size_t>(c)].z };
			};
			for (std::size_t a = 0; a < np; ++a) {
				for (std::size_t b = 0; b < np; ++b) {
					if (a == b) {
						continue;
					}
					const auto& pa = a_job.patches[a];
					const auto& pb = a_job.patches[b];
					// Quick reject on the boxes.
					const float bx = (std::max)(0.0f, (std::max)(pa.minX - pb.maxX, pb.minX - pa.maxX));
					const float by = (std::max)(0.0f, (std::max)(pa.minY - pb.maxY, pb.minY - pa.maxY));
					if (std::sqrt(bx * bx + by * by) > (a_job.powered ? 4.0f : kJumpAcross) + kCell) {
						continue;
					}
					float best = 1e30f;
					int   ca = -1, cb = -1;
					const auto& A = cellsOf[a];
					const auto& B = cellsOf[b];
					const std::size_t stepA = (std::max)(std::size_t{ 1 }, A.size() / 64);
					const std::size_t stepB = (std::max)(std::size_t{ 1 }, B.size() / 64);
					for (std::size_t i = 0; i < A.size(); i += stepA) {
						const auto p = pos(A[i]);
						for (std::size_t j = 0; j < B.size(); j += stepB) {
							const auto q = pos(B[j]);
							const float d = (p.x - q.x) * (p.x - q.x) + (p.y - q.y) * (p.y - q.y);
							if (d < best) {
								best = d;
								ca = A[i];
								cb = B[j];
							}
						}
					}
					if (ca < 0) {
						continue;
					}
					const auto  s = pos(ca), l = pos(cb);
					const float gap = std::sqrt(best);
					const float rise = l.z - s.z;
					Link link;
					link.from = pa.id;
					link.to = pb.id;
					link.rise = rise;
					link.gap = gap;
					link.start = s;
					link.land = l;
					if (std::fabs(rise) <= kStep && gap <= kCell * 1.5f) {
						link.kind = LinkKind::kWalk;
					} else if (rise > 0.0f && rise <= kJumpUp && gap <= kJumpAcross) {
						link.kind = LinkKind::kJump;
					} else if (rise > kJumpUp && rise <= kClimbUp && gap <= kCell * 2.0f) {
						link.kind = LinkKind::kClimb;   // a face to run up, right next to the top
					} else if (rise < 0.0f && -rise <= kDropDown && gap <= kJumpAcross) {
						link.kind = LinkKind::kDrop;
					} else if (rise <= 0.0f && -rise <= kDropDown && gap <= kJumpAcross) {
						link.kind = LinkKind::kJump;	// level or slightly down, across a gap
					} else if (a_job.powered && gap <= 4.0f && std::abs(rise) <= 3.0f) {
						link.kind = rise < -kStep ? LinkKind::kDrop : LinkKind::kJump;
					} else {
						continue;
					}
					a_job.links.push_back(link);
				}
			}
		}

		void GatherMounts(Field& a_f)
		{
			a_f.mounts.clear();
			const float r2 = a_f.radius * a_f.radius;
			auto* player = RE::PlayerCharacter::GetSingleton();
			ForEachNearbyActor(120.0f, [&](RE::Actor* a_actor) {
				if (!a_actor || a_actor->GetFormID() == a_f.actor || a_actor->IsDeleted() || a_actor->IsDisabled()) {
					return;
				}
				const auto at = a_actor->GetPosition();
				const float dx = at.x - a_f.cx, dy = at.y - a_f.cy;
				if (dx * dx + dy * dy > r2) {
					return;
				}
				const bool isPlayer = player && a_actor == player;
				if (isPlayer) {
					return;   // the player is never a climbing mount (RoboKitten skips it); its seat search was the slow one
				}
				float radius = 0.0f;
				{
					const auto lock = a_actor->loadedData.LockRead();   // same read as CreatureMount's Root3D
					const auto* data = *lock;
					const auto* root = data ? data->data3D.get() : nullptr;
					radius = root ? root->worldBound.radius : 0.0f;
				}
				if (!isPlayer && radius < kMountMinRadius) {
					return;
				}
				LivingMount m;
				m.actor = a_actor->GetFormID();
				m.radius = radius;
				m.player = isPlayer;
				m.dead = a_actor->IsDead();
				// Seat node name found once per actor (the full search walks the whole tree case-insensitively, ~0.4 s
				// hitches every pass, 2026-12-07); afterwards only the exact-name lookup runs.
				// A miss is not kept: CreatureMount caches the pick itself now and reports none while the creature's
				// sidecar files are still being read on a worker, so a miss can turn into a seat a moment later.
				auto sn = g_seatNames.find(m.actor);
				if (sn == g_seatNames.end()) {
					std::string name;
					RE::NiPoint3 at{};
					if (!CMT::SeatNode(a_actor, at, &name) || name.empty()) {
						return;
					}
					sn = g_seatNames.emplace(m.actor, name).first;
				}
				if (sn->second.empty() || !CMT::NodeWorld(a_actor, sn->second, m.seat)) {
					return;
				}
				a_f.mounts.push_back(m);
			});
		}

		void StartBuild(Field& a_f)
		{
			auto job = std::make_shared<BuildJob>();
			job->actor = a_f.actor;
			job->powered = RoboKitten::IsKittenActor(Resolve(a_f.actor));
			job->cx = a_f.cx;
			job->cy = a_f.cy;
			job->floorZ = a_f.floorZ;
			job->n = a_f.n;
			job->samples = a_f.samples;
			a_f.building = job;
			auto apply = [job]() {
				const auto it = g_fields.find(job->actor);
				if (it != g_fields.end() && it->second.building.lock() == job) {
					it->second.validating = job;
				}
			};
			if (SFCF::Jobs::Enabled()) {
				(void)SFCF::Jobs::TrySubmit([job] { BuildOnWorker(*job); }, std::move(apply));
			} else {
				BuildOnWorker(*job);
				apply();
			}
		}

		bool HasClimbFace(const Link& l)
		{
			RE::NiPoint3 dir{ l.land.x - l.start.x, l.land.y - l.start.y, 0.0f };
			const float len = std::sqrt(dir.x * dir.x + dir.y * dir.y);
			if (len < 1e-3f) {
				return false;
			}
			dir.x /= len;
			dir.y /= len;
			const float zMid = l.start.z + l.rise * 0.5f;
			const RE::NiPoint3 a{ l.start.x - dir.x * 0.3f, l.start.y - dir.y * 0.3f, zMid };
			const RE::NiPoint3 b{ l.land.x + dir.x * 0.2f, l.land.y + dir.y * 0.2f, zMid };
			const auto face = WorldRay::Cast(a, b);
			++g_rays;
			return face.hit;
		}

		void ValidateBuild(Field& f, int& budget)
		{
			auto& job = *f.validating;
			while (job.checked < job.links.size()) {
				const auto& link = job.links[job.checked];
				if (link.kind == LinkKind::kClimb) {
					if (!budget) {
						return;
					}
					--budget;
					if (!HasClimbFace(link)) {
						if (job.powered && link.rise <= 3.0f) {
							job.links[job.checked].kind = LinkKind::kJump;
						} else {
						++job.checked;
						continue;
						}
					}
				}
				if (job.powered && (link.kind == LinkKind::kJump || link.kind == LinkKind::kDrop)) {
					constexpr int segments = 4;
					if (budget < segments) return;
					const float apex = JumpApex(link.start, link.land);
					auto prev = link.start;
					prev.z += 0.12f;
					bool blocked = false;
					for (int i = 1; i <= segments; ++i) {
						const float t = static_cast<float>(i) / segments;
						auto point = link.start + (link.land - link.start) * t;
						point.z += 0.12f + 4.0f * apex * t * (1.0f - t);
						--budget;
						++g_rays;
						if (WorldRay::Cast(prev, point).hit) {
							blocked = true;
							break;
						}
						prev = point;
					}
					if (blocked) {
						++job.checked;
						continue;
					}
				}
				job.links[job.kept++] = link;
				++job.checked;
			}
			job.links.resize(job.kept);
			f.patches = std::move(job.patches);
			f.links = std::move(job.links);
			f.validating.reset();
			++g_builds;
			std::int64_t perches = 0;
			for (const auto& p : f.patches) {
				perches += p.perch ? 1 : 0;
			}
			SFCF::Bus::Event out;
			out.topic = kTopicBuilt;
			out.form = f.actor;
			out.value = static_cast<std::int64_t>(f.patches.size());
			out.other = static_cast<std::uint32_t>(perches);
			SFCF::Bus::Publish(std::move(out));
		}
	}

	void Init()
	{
		g_watchSub = SFCF::Bus::Subscribe(kTopicWatch, [](const SFCF::Bus::Event& e) {
			Watch(Resolve(e.form), e.x);
		});
		g_unwatchSub = SFCF::Bus::Subscribe(kTopicUnwatch, [](const SFCF::Bus::Event& e) {
			if (auto it = g_fields.find(e.form); it != g_fields.end()) {
				g_fields.erase(it);
			}
		});
		REX::INFO("[SurfaceMesh] ready: navmesh-less tops mapped by rays ({} m grid, {} rays/frame).", kCell, kRaysPerFrame);
	}

	void Watch(RE::Actor* a_actor, float a_radius)
	{
		if (!a_actor) {
			return;
		}
		SyncWorld();
		auto& f = g_fields[a_actor->GetFormID()];
		f.actor = a_actor->GetFormID();
		f.queue.clear();
		f.radius = a_radius > 0.0f ? (std::min)(a_radius, kMaxRadius) : kDefaultRadius;
		Recenter(f, a_actor->GetPosition());
	}

	void Unwatch(RE::Actor* a_actor)
	{
		if (a_actor) {
			g_fields.erase(a_actor->GetFormID());
		}
	}

	void Update(float a_seconds)
	{
		SyncWorld();
		// Not WorldLoaded(): that checks the global physics world, which is empty indoors;
		// Cast() picks the actor's cell world itself and just misses when there is none.
		if (!WorldRay::Ready()) {
			return;
		}
		g_autoTimer += a_seconds;
		if (g_autoTimer >= kAutoScanSeconds) {
			g_autoTimer = 0.0f;
			SFCF_TICK(ForEachNearbyActor(120.0f, [](RE::Actor* a_actor) {
				if (!a_actor || g_fields.contains(a_actor->GetFormID())) {
					return;
				}
				if (RoboKitten::IsKittenActor(a_actor)) {
					Watch(a_actor, 0.0f);
					REX::INFO("[SurfaceMesh] auto-watching {:08X} (Robo-Kitten).", a_actor->GetFormID());
				}
			}));
		}
		if (g_fields.empty()) {
			return;
		}
		int budget = kRaysPerFrame;
		auto next = g_fields.upper_bound(g_lastServed);
		for (auto remaining = g_fields.size(); remaining > 0; --remaining) {
			if (next == g_fields.end()) {
				next = g_fields.begin();
			}
			auto it = next++;
			auto& f = it->second;
			const int before = budget;
			auto* actor = Resolve(f.actor);
			if (!actor || actor->IsDeleted() || actor->IsDisabled()) {
				g_fields.erase(it);
				continue;
			}
			f.age += a_seconds;
			const auto at = actor->GetPosition();
			const float dx = at.x - f.cx, dy = at.y - f.cy;
			if (dx * dx + dy * dy > kMoveRebuild * kMoveRebuild || std::fabs(at.z - f.floorZ) > 0.6f) {
				SFCF_TICK(Recenter(f, at));   // moved: a fresh field around the new spot
			} else if (!f.passOpen && f.building.expired() && f.age > kRefreshSeconds) {
				f.cursor = 0;      // re-sample: barrels roll, crates get pushed
				f.age = 0.0f;
				f.passOpen = true;
			}
			if (f.needsCeiling && budget > 0) {
				const RE::NiPoint3 from{ f.cx, f.cy, f.floorZ + 0.3f };
				const RE::NiPoint3 to{ f.cx, f.cy, f.floorZ + kRayAbove };
				const auto roof = WorldRay::Cast(from, to);
				f.rayTop = roof.hit ? roof.point.z - 0.05f : to.z;
				f.needsCeiling = false;
				++g_rays;
				--budget;
			}
			while (!f.needsCeiling && budget >= 2 && f.cursor < f.queue.size()) {
				const int i = f.queue[f.cursor++];
				SFCF_TICK(f.samples[static_cast<std::size_t>(i)] = CastSample(f, i));
				budget -= 2;
			}
			if (f.passOpen && f.cursor >= f.queue.size()) {
				f.passOpen = false;
				SFCF_TICK(GatherMounts(f));
				SFCF_TICK(StartBuild(f));
			}
			if (f.validating) {
				ValidateBuild(f, budget);
			}
			if (budget != before) {
				g_lastServed = it->first;
			}
		}
		g_statTimer += a_seconds;
		if (g_statTimer > 30.0f) {
			g_statTimer = 0.0f;
			LogStats();
		}
	}

	std::vector<Patch> Patches(std::uint32_t a_actorFormID)
	{
		SyncWorld();
		const auto it = g_fields.find(a_actorFormID);
		return it == g_fields.end() ? std::vector<Patch>{} : it->second.patches;
	}

	std::vector<Link> Links(std::uint32_t a_actorFormID)
	{
		SyncWorld();
		const auto it = g_fields.find(a_actorFormID);
		return it == g_fields.end() ? std::vector<Link>{} : it->second.links;
	}

	std::vector<LivingMount> Mounts(std::uint32_t a_actorFormID)
	{
		SyncWorld();
		const auto it = g_fields.find(a_actorFormID);
		return it == g_fields.end() ? std::vector<LivingMount>{} : it->second.mounts;
	}

	bool TopAt(std::uint32_t a_actorFormID, const RE::NiPoint3& a_at, RE::NiPoint3& a_out)
	{
		SyncWorld();
		const auto it = g_fields.find(a_actorFormID);
		if (it == g_fields.end() || it->second.n == 0) {
			return false;
		}
		const auto& f = it->second;
		const float half = (f.n - 1) * 0.5f;
		const int gx = static_cast<int>(std::lround((a_at.x - f.cx) / kCell + half));
		const int gy = static_cast<int>(std::lround((a_at.y - f.cy) / kCell + half));
		if (gx < 0 || gy < 0 || gx >= f.n || gy >= f.n) {
			return false;
		}
		const auto& s = f.samples[static_cast<std::size_t>(gy * f.n + gx)];
		if (!s.valid || !s.clear) {
			return false;
		}
		a_out = { f.cx + (gx - half) * kCell, f.cy + (gy - half) * kCell, s.z };
		return true;
	}

	namespace
	{
		[[nodiscard]] const Patch* PatchAt(const std::vector<Patch>& a_patches, const RE::NiPoint3& a_p, bool a_nearestXY)
		{
			const Patch* best = nullptr;
			float        bestD = 1e9f;
			for (const auto& p : a_patches) {
				const bool inside = a_p.x >= p.minX - 0.15f && a_p.x <= p.maxX + 0.15f && a_p.y >= p.minY - 0.15f && a_p.y <= p.maxY + 0.15f;
				const float dz = std::abs(a_p.z - p.z);
				float d;
				if (inside && dz < 0.6f) {
					d = dz;   // standing on it
				} else {
					const float dx = a_p.x - p.x, dy = a_p.y - p.y;
					d = 10.0f + std::sqrt(dx * dx + dy * dy) + (a_nearestXY ? 0.0f : dz * 2.0f);
				}
				if (d < bestD) {
					bestD = d;
					best = &p;
				}
			}
			return best;
		}
	}

	constexpr float kRouteClimbMax = 1.5f;   // metres

	bool Route(std::uint32_t a_actorFormID, const RE::NiPoint3& a_from, const RE::NiPoint3& a_goal, std::vector<Waypoint>& a_out)
	{
		a_out.clear();
		SyncWorld();
		const auto field = g_fields.find(a_actorFormID);
		if (field == g_fields.end() || field->second.patches.empty()) {
			return false;
		}
		const auto& patches = field->second.patches;
		const auto& links = field->second.links;
		const auto* start = PatchAt(patches, a_from, false);
		const auto* goal = PatchAt(patches, a_goal, true);
		if (!start || !goal) {
			return false;
		}
		// A* over patches; cost = metres walked + effort for jumps (x1.5), climbs (x3), drops (x1.2).
		std::unordered_map<std::uint32_t, const Patch*> byId;
		for (const auto& p : patches) {
			byId[p.id] = &p;
		}
		std::unordered_multimap<std::uint32_t, const Link*> out;
		for (const auto& l : links) {
			out.emplace(l.from, &l);
		}
		struct Node
		{
			float       g{ 1e9f };
			const Link* via{ nullptr };
			bool        closed{ false };
		};
		std::unordered_map<std::uint32_t, Node> nodes;
		const auto h = [&](const Patch* a_p) {
			const float dx = a_p->x - goal->x, dy = a_p->y - goal->y;
			return std::sqrt(dx * dx + dy * dy);
		};
		using Item = std::pair<float, std::uint32_t>;
		std::priority_queue<Item, std::vector<Item>, std::greater<>> open;
		nodes[start->id].g = 0.0f;
		open.push({ h(start), start->id });
		while (!open.empty()) {
			const auto [f, id] = open.top();
			open.pop();
			auto& n = nodes[id];
			if (n.closed) {
				continue;
			}
			n.closed = true;
			if (id == goal->id) {
				break;
			}
			const auto* from = byId[id];
			const auto  range = out.equal_range(id);
			for (auto it = range.first; it != range.second; ++it) {
				const Link* l = it->second;
				// Kitten scale (2026-12-07, user: "it jumped really high in the air"): routes never scale more than
				// kRouteClimbMax; the map keeps taller climbs for other uses.
				if (l->kind == LinkKind::kClimb && l->rise > kRouteClimbMax) {
					continue;
				}
				auto        found = byId.find(l->to);
				if (found == byId.end()) {
					continue;
				}
				const float walk = std::sqrt((l->start.x - from->x) * (l->start.x - from->x) + (l->start.y - from->y) * (l->start.y - from->y));
				const float mult = l->kind == LinkKind::kClimb ? 3.0f : l->kind == LinkKind::kJump ? 1.5f : l->kind == LinkKind::kDrop ? 1.2f : 1.0f;
				const float g = n.g + walk + mult * (l->gap + std::abs(l->rise)) + 0.3f;
				auto&       m = nodes[l->to];
				if (!m.closed && g < m.g) {
					m.g = g;
					m.via = l;
					open.push({ g + h(found->second), l->to });
				}
			}
		}
		if (!nodes[goal->id].closed && goal != start) {
			return false;
		}
		std::vector<const Link*> chain;
		for (std::uint32_t id = goal->id; id != start->id;) {
			const Link* l = nodes[id].via;
			if (!l) {
				return false;
			}
			chain.push_back(l);
			id = l->from;
		}
		std::reverse(chain.begin(), chain.end());
		for (const Link* l : chain) {
			a_out.push_back({ l->start, LinkKind::kWalk });
			a_out.push_back({ l->land, l->kind });
		}
		// Last leg: the goal clamped onto the goal patch, height from the heightfield.
		RE::NiPoint3 end{ std::clamp(a_goal.x, goal->minX, goal->maxX), std::clamp(a_goal.y, goal->minY, goal->maxY), goal->z };
		RE::NiPoint3 top{};
		if (TopAt(a_actorFormID, end, top)) {
			end.z = top.z;
		}
		a_out.push_back({ end, LinkKind::kWalk });
		return true;
	}

	void LogStats()
	{
		std::size_t patches = 0, perches = 0, links = 0, climbs = 0, mounts = 0;
		for (const auto& [id, f] : g_fields) {
			patches += f.patches.size();
			links += f.links.size();
			mounts += f.mounts.size();
			for (const auto& l : f.links) {
				climbs += l.kind == LinkKind::kClimb ? 1 : 0;
			}
			for (const auto& p : f.patches) {
				perches += p.perch ? 1 : 0;
			}
		}
		REX::INFO("[SurfaceMesh] {} watched, {} rays, {} builds; last maps: {} patches ({} perches), {} links ({} climbs), {} living mounts.",
			g_fields.size(), g_rays, g_builds, patches, perches, links, climbs, mounts);
	}
}
