#include "WorldRay.h"

#ifndef NOMINMAX
#	define NOMINMAX
#endif
#include <Windows.h>
#undef ERROR

#include "EmitQueue.h"
#include "Essence.h"
#include "Havok.h"

#include "RE/A/Actor.h"

#include "REX/LOG.h"


#include <algorithm>
#include <cmath>
#include <format>
#include <string>
#include <cstring>

namespace ARC::WorldRay
{
	namespace
	{
		// Starfield.exe 1.16.244 (verified from the exe on disk, 2026-12-06).
		constexpr std::uintptr_t kCastRayRva = 0x232F460;         // hknpBSWorld::CastRay(query*, collector*)
		constexpr std::uintptr_t kClosestHitVtblRva = 0x3BBCD78;  // hknpClosestHitCollector::vftable
		constexpr std::uintptr_t kWorldGlobalRva = 0x5F601F8;     // the wrapper reads *(*this + 0x50)
		constexpr std::uintptr_t kWorldVtblRvas[] = { 0x3BBB188, 0x4D62020 };  // hknpWorld, hknpBSWorld primary

		// mov r11,rsp; mov [r11+10h],rbx; mov [r11+18h],rbp; push rsi; push rdi; push r14; sub rsp,0D0h
		constexpr std::uint8_t kCastRayBytes[] = {
			0x4C, 0x8B, 0xDC, 0x49, 0x89, 0x5B, 0x10, 0x49, 0x89, 0x6B, 0x18,
			0x56, 0x57, 0x41, 0x56, 0x48, 0x81, 0xEC, 0xD0, 0x00, 0x00, 0x00
		};

		constexpr std::uint32_t kEarlyOut = 0x5F7FFFF0;   // DAT_14587a830 (x4)
		constexpr std::uint32_t kFractionInit = 0x7F7FFFEE;
		constexpr std::uint32_t kInvZero = 0x7F7FFFEE;    // 1/0 stand-in (DAT_144f065b0)

		using CastRayFn = void (*)(void* a_query, void* a_collector);

		std::uintptr_t g_base{ 0 };
		std::uintptr_t g_end{ 0 };
		CastRayFn      g_cast{ nullptr };
		std::uintptr_t g_collectorVtbl{ 0 };
		bool           g_ready{ false };
		int            g_loggedHits{ 0 };
		bool           g_loggedFault{ false };

		struct alignas(16) Query
		{
			std::uint8_t b[0x70];
		};
		struct alignas(16) Collector
		{
			std::uint8_t b[0xA0];
		};

		template <class T>
		void Put(std::uint8_t* a_buf, std::size_t a_off, T a_v)
		{
			std::memcpy(a_buf + a_off, &a_v, sizeof(T));
		}
		template <class T>
		T Get(const std::uint8_t* a_buf, std::size_t a_off)
		{
			T v{};
			std::memcpy(&v, a_buf + a_off, sizeof(T));
			return v;
		}

		[[nodiscard]] bool InImage(std::uintptr_t a_p, std::size_t a_len = 1)
		{
			return a_p >= g_base && a_p + a_len <= g_end;
		}

		[[nodiscard]] bool RttiNameIs(std::uintptr_t a_vtbl, const char* a_name)
		{
			if (!InImage(a_vtbl - 8, 8)) {
				return false;
			}
			const auto col = *reinterpret_cast<const std::uintptr_t*>(a_vtbl - 8);
			if (!InImage(col, 0x18)) {
				return false;
			}
			const auto sig = *reinterpret_cast<const std::uint32_t*>(col);
			const auto off = *reinterpret_cast<const std::uint32_t*>(col + 4);
			const auto td = *reinterpret_cast<const std::uint32_t*>(col + 0xC);
			if (sig != 1 || off != 0 || !InImage(g_base + td + 0x10, std::strlen(a_name) + 1)) {
				return false;
			}
			return std::strcmp(reinterpret_cast<const char*>(g_base + td + 0x10), a_name) == 0;
		}

		// SEH only; no C++ objects with destructors in here.
		bool GuardedCast(CastRayFn a_fn, void* a_query, void* a_collector)
		{
			__try {
				a_fn(a_query, a_collector);
				return true;
			} __except (EXCEPTION_EXECUTE_HANDLER) {
				return false;
			}
		}

		[[nodiscard]] float Len(const RE::NiPoint3& a_v) { return std::sqrt(a_v.x * a_v.x + a_v.y * a_v.y + a_v.z * a_v.z); }
	}

	bool Init()
	{
		g_ready = false;
		g_base = reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
		const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(g_base);
		const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(g_base + dos->e_lfanew);
		g_end = g_base + nt->OptionalHeader.SizeOfImage;

		const auto cast = g_base + kCastRayRva;
		if (!InImage(cast, sizeof(kCastRayBytes)) || std::memcmp(reinterpret_cast<const void*>(cast), kCastRayBytes, sizeof(kCastRayBytes)) != 0) {
			REX::WARN("[WorldRay] hknpBSWorld::CastRay not found at rva {:#x} (different game version?). World raycast is off.", kCastRayRva);
			return false;
		}
		const auto vtbl = g_base + kClosestHitVtblRva;
		if (!RttiNameIs(vtbl, ".?AVhknpClosestHitCollector@@")) {
			REX::WARN("[WorldRay] hknpClosestHitCollector vtable not at rva {:#x} (different game version?). World raycast is off.", kClosestHitVtblRva);
			return false;
		}
		for (const auto rva : kWorldVtblRvas) {
			if (!RttiNameIs(g_base + rva, rva == kWorldVtblRvas[0] ? ".?AVhknpWorld@@" : ".?AVhknpBSWorld@@")) {
				REX::WARN("[WorldRay] hknpWorld vtable check failed at rva {:#x}. World raycast is off.", rva);
				return false;
			}
		}
		g_cast = reinterpret_cast<CastRayFn>(cast);
		g_collectorVtbl = vtbl;
		g_ready = true;
		REX::INFO("[WorldRay] raycast bound: CastRay rva {:#x}, closest-hit collector vtable rva {:#x}.", kCastRayRva, kClosestHitVtblRva);
		return true;
	}

	bool Ready() { return g_ready; }

	bool WorldLoaded()
	{
		if (!g_ready) {
			return false;
		}
		const auto holder = *reinterpret_cast<const std::uintptr_t*>(g_base + kWorldGlobalRva);
		if (!holder) {
			return false;
		}
		std::uintptr_t world = 0;
		__try {
			world = *reinterpret_cast<const std::uintptr_t*>(holder + 0x50);
			if (!world) {
				return false;
			}
			const auto vt = *reinterpret_cast<const std::uintptr_t*>(world);
			for (const auto rva : kWorldVtblRvas) {
				if (vt == g_base + rva) {
					return true;
				}
			}
		} __except (EXCEPTION_EXECUTE_HANDLER) {
			return false;
		}
		return false;
	}

	namespace
	{
		using WorldCastFn = void (*)(void* a_iface, void* a_query, void* a_collector);
		constexpr std::uintptr_t kWorldCastRva = 0x30CBEF0;  // world+0x20 interface slot 41 "TtWorldCastRay"
		constexpr std::uintptr_t kGalaxyShiftRva = 0x5F60200; // subtracted from the origin by the wrapper

		// Which route a cast takes. Set by the first self-test to the one that hits.
		enum class Route : int { kWrapper, kCellDirect, kGlobalDirect };
		Route g_route{ Route::kCellDirect };  // proven 2026-12-07; the wrapper's global world is empty indoors
		bool  g_routeChosen{ false };

		void BuildQuery(Query& q, const RE::NiPoint3& a_from, const RE::NiPoint3& a_dir)
		{
			Put<std::uint16_t>(q.b, 0x10, 0xFFFF);
			Put<std::uint16_t>(q.b, 0x20, 1);
			Put<std::uint8_t>(q.b, 0x22, 0xFB);
			const float o[4] = { a_from.x, a_from.y, a_from.z, 0.0f };
			const float dv[4] = { a_dir.x, a_dir.y, a_dir.z, 1.0f };
			std::memcpy(q.b + 0x30, o, 16);
			std::memcpy(q.b + 0x40, dv, 16);
			const float d[3] = { a_dir.x, a_dir.y, a_dir.z };
			for (int i = 0; i < 3; ++i) {
				if (d[i] == 0.0f) {
					Put<std::uint32_t>(q.b, 0x50 + i * 4, kInvZero);
				} else {
					Put<float>(q.b, 0x50 + i * 4, 1.0f / d[i]);
				}
			}
			Put<float>(q.b, 0x5C, 1.0f);
			Put<std::uint32_t>(q.b, 0x60, 0);
		}

		void BuildCollector(Collector& c)
		{
			Put<std::uintptr_t>(c.b, 0x00, g_collectorVtbl);
			for (int i = 0; i < 4; ++i) {
				Put<std::uint32_t>(c.b, 0x10 + i * 4, kEarlyOut);
			}
			Put<std::uint32_t>(c.b, 0x50, kFractionInit);
			Put<std::uint32_t>(c.b, 0x58, 0xFFFFFF);
			Put<std::uint32_t>(c.b, 0x5C, 0xFFFFFFFF);
			Put<std::uint8_t>(c.b, 0x60, 0x0F);
			Put<std::uint16_t>(c.b, 0x68, 0xFFFF);
			Put<std::uint32_t>(c.b, 0x78, 0xFFFFFF);
			Put<std::uint32_t>(c.b, 0x7C, 0xFFFFFFFF);
			Put<std::uint8_t>(c.b, 0x80, 0x0F);
			Put<std::uint16_t>(c.b, 0x88, 0xFFFF);
		}

		bool GuardedWorldCast(WorldCastFn a_fn, void* a_iface, void* a_query, void* a_collector)
		{
			__try {
				a_fn(a_iface, a_query, a_collector);
				return true;
			} __except (EXCEPTION_EXECUTE_HANDLER) {
				return false;
			}
		}

		// The world's own cast through its interface (as the gravity gun pick does): no galaxy shift.
		[[nodiscard]] bool DirectCast(void* a_world, Query& q, Collector& c)
		{
			if (!a_world) {
				return false;
			}
			auto* iface = reinterpret_cast<std::uint8_t*>(a_world) + 0x20;
			std::uintptr_t fn = 0;
			__try {
				const auto vt = *reinterpret_cast<const std::uintptr_t*>(iface);
				fn = reinterpret_cast<const std::uintptr_t*>(vt)[41];
			} __except (EXCEPTION_EXECUTE_HANDLER) {
				return false;
			}
			if (fn != g_base + kWorldCastRva) {
				return false;  // not the interface we mapped
			}
			return GuardedWorldCast(reinterpret_cast<WorldCastFn>(fn), iface, q.b, c.b);
		}

		constexpr std::uintptr_t kExteriorBhkWorldRva = 0x61DF6E8;  // *DAT_1461df6e8: bhkWorld* for exteriors

		[[nodiscard]] bool IsHknpWorld(std::uintptr_t a_world)
		{
			if (!a_world) {
				return false;
			}
			const auto vt = *reinterpret_cast<const std::uintptr_t*>(a_world);
			for (const auto rva : kWorldVtblRvas) {
				if (vt == g_base + rva) {
					return true;
				}
			}
			return false;
		}

		// The physics world of a reference's cell, chosen as the engine does it (callers of
		// ExtraHavok GetWorld, rva 0x5105C0, e.g. FUN_140F173E0): cell = ref+0xB0; if the
		// cell's flags (+0x48) have bit 1 (interior) the bhkWorld comes from ExtraHavok
		// (type 1) in the cell's extra list (*(cell+0x50): head +0x08, type bitmap +0x18,
		// node type byte +0x12, next +0x08; ExtraHavok+0x18 = bhkWorld*), else from the
		// exterior global. hknpWorld = bhkWorld+0x50. The list is read without its lock
		// (Havok.cpp explains the hang the lock caused). Havok::NPWorldOf skipped the
		// interior check and crashed on the QASmoke cell.
		[[nodiscard]] void* CellWorldRaw(std::uintptr_t a_cell, bool* a_interior)
		{
			if (!a_cell || !g_base) {
				return nullptr;
			}
			__try {
				const bool interior = (*reinterpret_cast<const std::uint8_t*>(a_cell + 0x48) & 1) != 0;
				if (a_interior) {
					*a_interior = interior;
				}
				std::uintptr_t bhk = 0;
				if (interior) {
					const auto list = *reinterpret_cast<const std::uintptr_t*>(a_cell + 0x50);
					if (!list) {
						return nullptr;
					}
					const auto bits = *reinterpret_cast<const std::uintptr_t*>(list + 0x18);
					if (!bits || (*reinterpret_cast<const std::uint8_t*>(bits) & 0x02) == 0) {
						return nullptr;
					}
					for (auto node = *reinterpret_cast<const std::uintptr_t*>(list + 0x08); node;
						 node = *reinterpret_cast<const std::uintptr_t*>(node + 0x08)) {
						if (*reinterpret_cast<const std::uint8_t*>(node + 0x12) == 1) {
							bhk = *reinterpret_cast<const std::uintptr_t*>(node + 0x18);
							break;
						}
					}
				} else {
					bhk = *reinterpret_cast<const std::uintptr_t*>(g_base + kExteriorBhkWorldRva);
				}
				if (!bhk) {
					return nullptr;
				}
				const auto np = *reinterpret_cast<const std::uintptr_t*>(bhk + 0x50);
				return IsHknpWorld(np) ? reinterpret_cast<void*>(np) : nullptr;
			} __except (EXCEPTION_EXECUTE_HANDLER) {
				return nullptr;
			}
		}

		[[nodiscard]] void* SafeCellWorld(RE::TESObjectREFR* a_ref, bool* a_interior = nullptr)
		{
			if (!a_ref) {
				return nullptr;
			}
			std::uintptr_t cell = 0;
			__try {
				cell = *reinterpret_cast<const std::uintptr_t*>(reinterpret_cast<std::uintptr_t>(a_ref) + 0xB0);
			} __except (EXCEPTION_EXECUTE_HANDLER) {
				return nullptr;
			}
			return CellWorldRaw(cell, a_interior);
		}

		[[nodiscard]] void* GlobalWorld()
		{
			if (!WorldLoaded()) {
				return nullptr;
			}
			const auto holder = *reinterpret_cast<const std::uintptr_t*>(g_base + kWorldGlobalRva);
			return *reinterpret_cast<void* const*>(holder + 0x50);
		}

		[[nodiscard]] Hit CastVia(Route a_route, RE::TESObjectREFR* a_ref, const RE::NiPoint3& a_from, const RE::NiPoint3& a_to)
		{
			Hit out{};
			if (!g_ready) {
				return out;
			}
			RE::NiPoint3 dir{ a_to.x - a_from.x, a_to.y - a_from.y, a_to.z - a_from.z };
			const float  len = Len(dir);
			if (!std::isfinite(len) || len < 1e-4f) {
				return out;
			}
			Query q{};
			BuildQuery(q, a_from, dir);
			Collector c{};
			BuildCollector(c);

			bool ok = false;
			switch (a_route) {
			case Route::kWrapper:
				ok = WorldLoaded() && GuardedCast(g_cast, q.b, c.b);
				break;
			case Route::kCellDirect:
				ok = DirectCast(SafeCellWorld(a_ref), q, c);
				break;
			case Route::kGlobalDirect:
				ok = DirectCast(GlobalWorld(), q, c);
				break;
			}
			if (!ok) {
				return out;
			}

			const auto hits = Get<std::int32_t>(c.b, 0x0C);
			if (hits <= 0) {
				out.queried = hits == 0;
				return out;
			}
			const float  f = Get<float>(c.b, 0x50);
			RE::NiPoint3 fieldPos{ Get<float>(c.b, 0x30), Get<float>(c.b, 0x34), Get<float>(c.b, 0x38) };
			RE::NiPoint3 fracPos{ a_from.x + dir.x * f, a_from.y + dir.y * f, a_from.z + dir.z * f };
			RE::NiPoint3 n{ Get<float>(c.b, 0x40), Get<float>(c.b, 0x44), Get<float>(c.b, 0x48) };
			const bool   fracOk = std::isfinite(f) && f >= 0.0f && f <= 1.001f;
			if (!fracOk) {
				return out;
			}
			// The fraction along our own ray is frame-free; the position field is in Havok space.
			out.point = fracPos;
			out.distance = f * len;
			const float nl = Len(n);
			out.normal = (std::isfinite(nl) && nl > 0.5f && nl < 1.5f) ? RE::NiPoint3{ n.x / nl, n.y / nl, n.z / nl } : RE::NiPoint3{};
			out.body = Get<std::uint32_t>(c.b, 0x78) & 0xFFFFFF;
			out.queried = true;
			out.hit = true;
			if (g_loggedHits < 12) {
				++g_loggedHits;
				REX::INFO("[WorldRay] hit: frac={:.4f} at ({:.2f}, {:.2f}, {:.2f}), field ({:.2f}, {:.2f}, {:.2f}), n ({:.2f}, {:.2f}, {:.2f}), body {:#x}",
					f, fracPos.x, fracPos.y, fracPos.z, fieldPos.x, fieldPos.y, fieldPos.z, n.x, n.y, n.z, out.body);
			}
			return out;
		}

		struct BodySample
		{
			std::uint32_t id;
			float         x, y, z;
			std::uint32_t flags;
		};

		// Up to a_max bodies of a world, SEH-guarded (layout as the gravity gun reads it:
		// bodies +0x38 stride 0xB0, count +0x40; body +0x30 position, +0x50 id, +0x54 flags).
		int ReadBodies(void* a_world, BodySample* a_out, int a_max, std::uint32_t& a_count)
		{
			int n = 0;
			a_count = 0;
			__try {
				const auto world = reinterpret_cast<std::uintptr_t>(a_world);
				a_count = *reinterpret_cast<const std::uint32_t*>(world + 0x40);
				const auto bodies = *reinterpret_cast<const std::uintptr_t*>(world + 0x38);
				if (!bodies) {
					return 0;
				}
				for (std::uint32_t i = 0; i < a_count && n < a_max; ++i) {
					const auto b = bodies + static_cast<std::uintptr_t>(i) * 0xB0;
					const auto flags = *reinterpret_cast<const std::uint32_t*>(b + 0x54);
					if ((flags & 3) == 0) {
						continue;
					}
					a_out[n++] = { *reinterpret_cast<const std::uint32_t*>(b + 0x50),
						*reinterpret_cast<const float*>(b + 0x30), *reinterpret_cast<const float*>(b + 0x34),
						*reinterpret_cast<const float*>(b + 0x38), flags };
				}
			} __except (EXCEPTION_EXECUTE_HANDLER) {
				return -1;
			}
			return n;
		}

		RE::TESObjectREFR* g_lastRef{ nullptr };
	}

	void* CellWorld(const RE::TESObjectCELL* a_cell, bool* a_interior)
	{
		if (!g_base) {
			g_base = reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
		}
		return CellWorldRaw(reinterpret_cast<std::uintptr_t>(a_cell), a_interior);
	}

	Hit CastFor(RE::Actor* caster, const RE::NiPoint3& from, const RE::NiPoint3& to)
	{
		return CastVia(g_route, caster, from, to);
	}

	Hit Cast(const RE::NiPoint3& a_from, const RE::NiPoint3& a_to)
	{
		// The cell world is the caster's; without one the player's cell is the right guess.
		return CastVia(g_route, g_lastRef ? g_lastRef : Essence::PlayerActor(), a_from, a_to);
	}

	void SelfTest(RE::Actor* a_actor)
	{
		if (!a_actor || g_routeChosen) {
			return;
		}
		const auto feet = a_actor->GetPosition();
		const RE::NiPoint3 top{ feet.x, feet.y, feet.z + 2.0f };
		const RE::NiPoint3 bottom{ feet.x, feet.y, feet.z - 5.0f };
		const RE::NiPoint3 topU{ feet.x, feet.y, feet.z + 100.0f };
		const RE::NiPoint3 bottomU{ feet.x, feet.y, feet.z - 400.0f };
		float shift[4]{};
		std::memcpy(shift, reinterpret_cast<const void*>(g_base + kGalaxyShiftRva), sizeof(shift));
		bool interior = false;
		void* cellWorld = SafeCellWorld(a_actor, &interior);
		REX::INFO("[WorldRay] self-test: actor ({:.2f}, {:.2f}, {:.2f}); global world {:p}, cell world {:p} ({}); galaxy shift ({:.2f}, {:.2f}, {:.2f})",
			feet.x, feet.y, feet.z, GlobalWorld(), cellWorld, interior ? "interior" : "exterior", shift[0], shift[1], shift[2]);
		const char* names[] = { "wrapper", "cell direct", "global direct" };
		for (int r = 0; r < 3; ++r) {
			const auto short_ = CastVia(static_cast<Route>(r), a_actor, top, bottom);
			const auto long_ = CastVia(static_cast<Route>(r), a_actor, topU, bottomU);
			REX::INFO("[WorldRay]   {}: down 7 {}, down 500 {}", names[r],
				short_.hit ? std::format("HIT z {:.2f}", short_.point.z) : std::string("no hit"),
				long_.hit ? std::format("HIT z {:.2f}", long_.point.z) : std::string("no hit"));
			if (!g_routeChosen && (short_.hit || long_.hit)) {
				g_route = static_cast<Route>(r);
				g_routeChosen = true;
			}
		}
		// Where are the bodies? Nearest to the actor in raw coordinates, then a cast straight down onto it.
		static BodySample samples[4096];
		std::uint32_t     count = 0;
		const int         n = ReadBodies(cellWorld ? cellWorld : GlobalWorld(), samples, 4096, count);
		REX::INFO("[WorldRay] {} world: {} bodies, {} read", cellWorld ? "cell" : "global", count, n);
		if (n > 0) {
			std::sort(samples, samples + n, [&](const BodySample& a, const BodySample& b) {
				const auto da = (a.x - feet.x) * (a.x - feet.x) + (a.y - feet.y) * (a.y - feet.y) + (a.z - feet.z) * (a.z - feet.z);
				const auto db = (b.x - feet.x) * (b.x - feet.x) + (b.y - feet.y) * (b.y - feet.y) + (b.z - feet.z) * (b.z - feet.z);
				return da < db;
			});
			for (int i = 0; i < std::min(n, 6); ++i) {
				REX::INFO("[WorldRay]   body {:#x} at ({:.2f}, {:.2f}, {:.2f}) flags {:#x}", samples[i].id, samples[i].x, samples[i].y, samples[i].z, samples[i].flags);
			}
			const RE::NiPoint3 above{ samples[0].x, samples[0].y, samples[0].z + 3.0f };
			const RE::NiPoint3 below{ samples[0].x, samples[0].y, samples[0].z - 3.0f };
			for (int r = 0; r < 3; ++r) {
				const auto h = CastVia(static_cast<Route>(r), a_actor, above, below);
				REX::INFO("[WorldRay]   {} onto nearest body: {}", names[r], h.hit ? std::format("HIT z {:.2f} body {:#x}", h.point.z, h.body) : std::string("no hit"));
				if (!g_routeChosen && h.hit) {
					g_route = static_cast<Route>(r);
					g_routeChosen = true;
				}
			}
		}
		REX::INFO("[WorldRay] route: {}", g_routeChosen ? names[static_cast<int>(g_route)] : "none hits (ray stays off for placement)");
	}

	bool AimPoint(RE::Actor* a_actor, float a_maxUnits, RE::NiPoint3& a_out)
	{
		if (!a_actor || !g_ready || a_maxUnits <= 0.0f) {
			return false;
		}
		RE::NiPoint3 origin;
		RE::NiPoint3 dir;
		bool         fromCamera = FLP::Emit::AimLook(a_actor, origin, dir) && dir.Unitize() > 0.0f;
		if (!fromCamera) {
			// Third person / no camera aim: the actor's own facing from eye height
			// (same fallback as FluxRuntime AimFrom). Positions are metres; eyes ~1.6 m.
			const float yaw = a_actor->GetAngleZ();
			const float pitch = a_actor->GetAngleX();
			const float flat = std::cos(pitch);
			dir = RE::NiPoint3{ std::sin(yaw) * flat, std::cos(yaw) * flat, -std::sin(pitch) };
			origin = a_actor->GetPosition();
			origin.z += 1.6f;  // metres
			if (dir.Unitize() <= 0.0f) {
				return false;
			}
		}
		// Start half a metre ahead of the eye so the caster's own capsule is not the hit
		// (positions are metres: QASmoke eye 2 above the feet, corridor wall 64 m away).
		const RE::NiPoint3 from{ origin.x + dir.x * 0.5f, origin.y + dir.y * 0.5f, origin.z + dir.z * 0.5f };
		const RE::NiPoint3 to{ origin.x + dir.x * a_maxUnits, origin.y + dir.y * a_maxUnits, origin.z + dir.z * a_maxUnits };
		g_lastRef = a_actor;
		SelfTest(a_actor);
		const auto hit = Cast(from, to);
		static int logged = 0;
		if (logged < 8) {
			++logged;
			REX::INFO("[WorldRay] aim ray ({}) from ({:.0f}, {:.0f}, {:.0f}) dir ({:.2f}, {:.2f}, {:.2f}) max {:.0f}: {}",
				fromCamera ? "camera" : "actor facing", from.x, from.y, from.z, dir.x, dir.y, dir.z, a_maxUnits,
				hit.hit ? std::format("hit ({:.0f}, {:.0f}, {:.0f}) at {:.0f}", hit.point.x, hit.point.y, hit.point.z, hit.distance) :
				          std::string("no hit"));
		}
		if (!hit.hit) {
			return false;
		}
		a_out = hit.point;
		return true;
	}
}
