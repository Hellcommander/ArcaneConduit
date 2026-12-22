// Scope-lens proof (2026-12-15): a second camera rendering the world, made the way the
// game makes its menu 3D views (MAP-DualWield.md pass 6b).
//
// Renderer facts (Starfield 1.16.244):
//   - Render views are ECS entities. Registry globals: 0x5975168 views, 0x5975188 outputs,
//     0x5975178 render targets (max 64). Id = 24-bit index | generation << 24, 0xFFFFFF = none.
//   - Create view FUN_1407c9be0(&id); create target FUN_1407ca040(&id); bind view to
//     target FUN_1408415c0(&view, &target); float component FUN_140841200(&view, {2 x
//     shared_ptr<atomic<float>>}) -> pool +0xF8 (0x20 each); view component
//     FUN_140841310(&view, {scene, camera, u32, f32 x3, u32}) -> pool +0x120 (0x1C each);
//     view feature flags FUN_14248d200(&view, flags[0x210] from settings 0x5FD9B78 + 0x90).
//   - NiCamera: alloc 0x220 (pool 0x5E603C0), ctor FUN_142be2be0, setup FUN_142be2e70,
//     frustum FUN_142be2f60(cam, float[6] {l, r, t, b, near, far}), FUN_142be3350(cam, 0);
//     renderer camera id at cam + 0x130.
//   - World object = *(0x5FB08E8): [0x10] World Camera, main view id at +0x3D0.
//   - Each frame FUN_140840180 builds the output's view list: the world view, then
//     FUN_14253f8b0(ui, list, ...) appends the menu 3D views; the list then becomes the
//     output's (one RenderViewSubGraph per view). The lens view is appended after that.
//
// Proof only: LensCreate makes one lens camera + view (optionally with its own render
// target); LensOn adds it to the frame's views; LensDump reports. Nothing is freed.

#include "DualWield.h"

#include "REX/LOG.h"

#include "RE/B/BSFixedString.h"
#include "RE/N/NiAVObject.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>
#include "REL/Relocation.h"
#include "../../ArcaneConduit/src/ProjectileHooks.h"
#include <d3d12.h>

#include <atomic>
#include <cmath>
#include <cstring>
#include <format>
#include <new>
#include <string>

namespace DW::Lens
{
	namespace
	{
		std::uintptr_t g_base{ 0 };
		template <class T>
		T At(std::uintptr_t a_rva)
		{
			return reinterpret_cast<T>(g_base + a_rva);
		}
		template <class T>
		T& Var(std::uintptr_t a_rva)
		{
			return *reinterpret_cast<T*>(g_base + a_rva);
		}

		constexpr std::uintptr_t kOutputUpdate = 0x840180;
		constexpr std::size_t    kOutputUpdateSize = 2494;
		constexpr std::uintptr_t kAddMenuViews = 0x253F8B0;
		constexpr std::uintptr_t kWorld = 0x5FB08E8;
		constexpr std::uintptr_t kRegViews = 0x5975168;
		constexpr std::uintptr_t kSettings = 0x5FD9B78;

		using AddMenuViewsFn = std::uint8_t (*)(void*, void*, std::uint32_t*, std::uint32_t*);
		AddMenuViewsFn g_orig{ nullptr };
		bool           g_hooked{ false };

		std::atomic<bool> g_on{ false };
		std::uint32_t     g_view{ 0xFFFFFF };
		std::uint32_t     g_target{ 0xFFFFFF };
		std::uint32_t     g_output{ 0xFFFFFF };  // the lens's own off-screen output (reg188)
		constexpr std::uintptr_t kRegOutputs = 0x5975188;
		RE::NiAVObject*   g_cam{ nullptr };
		std::atomic<int>  g_appended{ 0 };
		std::atomic<int>  g_noRoom{ 0 };
		float             g_fov{ 8.0f };

		std::uintptr_t World()
		{
			return Var<std::uintptr_t>(kWorld);
		}

		// Component entry of an entity in a pool (write-side index, as the setters use).
		std::byte* Entry(std::uintptr_t a_reg, std::size_t a_poolOff, std::uint32_t a_id, std::size_t a_size)
		{
			if (!a_reg || a_id == 0xFFFFFF) {
				return nullptr;
			}
			const auto pool = *reinterpret_cast<std::uintptr_t*>(a_reg + a_poolOff);
			if (!pool) {
				return nullptr;
			}
			const auto index = *reinterpret_cast<std::uint32_t**>(pool + 0x2C8);
			const auto data = *reinterpret_cast<std::byte**>(pool + 0x3C8);
			if (!index || !data) {
				return nullptr;
			}
			return data + static_cast<std::size_t>(index[a_id & 0xFFFFFF]) * a_size;
		}

		void NodeUpdate(RE::NiAVObject* a_node)
		{
			alignas(16) std::byte data[0x50]{};
			std::memcpy(data + 0x44, reinterpret_cast<const void*>(g_base + 0x5E7A420), 4);
			using Fn = void (*)(void*, void*);
			auto** vtbl = *reinterpret_cast<void***>(a_node);
			reinterpret_cast<Fn>(vtbl[73])(a_node, data);
		}

		// The lens camera looks where the world camera looks (proof: no gun offset yet).
		void FollowWorldCamera()
		{
			const auto w = World();
			auto*      worldCam = w ? *reinterpret_cast<RE::NiAVObject**>(w + 0x10 * 8) : nullptr;
			if (!g_cam || !worldCam) {
				return;
			}
			g_cam->local = worldCam->world;
			NodeUpdate(g_cam);
		}

		std::uint8_t AddMenuViewsHook(void* a_ui, void* a_list, std::uint32_t* a_p3, std::uint32_t* a_p4)
		{
			const auto r = g_orig(a_ui, a_list, a_p3, a_p4);
			if (g_on.load() && g_view != 0xFFFFFF && a_list) {
				FollowWorldCamera();
				// BSTSmallArray<u32, 16 bytes inline>: +0 size, +8 capacity (sign bit set =
				// inline storage at +0x10, else heap pointer at +0x10).
				auto* l = reinterpret_cast<std::byte*>(a_list);
				auto& size = *reinterpret_cast<std::uint32_t*>(l);
				const auto capField = *reinterpret_cast<std::int32_t*>(l + 8);
				const std::uint32_t cap = static_cast<std::uint32_t>(capField) & 0x7FFFFFFF;
				if (size < cap) {
					auto* ids = capField < 0 ? reinterpret_cast<std::uint32_t*>(l + 0x10) : *reinterpret_cast<std::uint32_t**>(l + 0x10);
					ids[size] = g_view;
					++size;
					g_appended.fetch_add(1);
				} else {
					g_noRoom.fetch_add(1);
				}
			}
			return r;
		}
	}

	// ---- GPU probe: HDRCompositeRenderPass execute ---------------------------
	// Render pass vtable 0x4DB13F8, slot 7 = execute FUN_142986050(this, ctx, res):
	// view record = *(ctx + 0x108 + *(u32*)(ctx + 0x140) * 8), view id at +0x24; command
	// context = FUN_142a7d600(ctx); the write target's handle triple sits at +0x60 of the
	// resource handle array (*(res[0]) + 0x10, heap pointer when *(int*)(*res[0]+8) >= 0),
	// resolved by FUN_142b15480(res[1], &triple). The probe logs, once per view id, which
	// pointers inside the resource object / command context answer QueryInterface for
	// ID3D12Resource / ID3D12GraphicsCommandList, and the texture's size and format.
	namespace
	{
		constexpr std::uintptr_t kHdrVtbl = 0x4DB13F8;
		constexpr std::uintptr_t kHdrExec = 0x2986050;
		using ExecFn = void (*)(void*, std::uintptr_t, std::uintptr_t*);
		ExecFn               g_exec{ nullptr };
		bool                 g_gpuHooked{ false };
		std::atomic<int>     g_gpuLogs{ 0 };
		std::atomic<std::uint32_t> g_seen[8]{};
		std::atomic<int>     g_lensExecs{ 0 };

		// Does this pointer answer QueryInterface for the IID? (SEH: candidates are guesses.)
		bool SehQI(void* a_p, const IID& a_iid)
		{
			__try {
				auto*   unk = static_cast<IUnknown*>(a_p);
				void*   out = nullptr;
				HRESULT hr = unk->QueryInterface(a_iid, &out);
				if (SUCCEEDED(hr) && out) {
					static_cast<IUnknown*>(out)->Release();
					return true;
				}
			} __except (EXCEPTION_EXECUTE_HANDLER) {
			}
			return false;
		}

		bool SehRead(const void* a_p, void* a_out, std::size_t a_n)
		{
			__try {
				std::memcpy(a_out, a_p, a_n);
				return true;
			} __except (EXCEPTION_EXECUTE_HANDLER) {
				return false;
			}
		}

		std::uintptr_t SehResolve(std::uintptr_t a_reg, std::uint32_t* a_triple)
		{
			using ResolveFn = std::uintptr_t (*)(std::uintptr_t, std::uint32_t*);
			__try {
				return At<ResolveFn>(0x2B15480)(a_reg, a_triple);
			} __except (EXCEPTION_EXECUTE_HANDLER) {
				return 0;
			}
		}

		bool SehDesc(void* a_res, D3D12_RESOURCE_DESC* a_out)
		{
			__try {
				*a_out = static_cast<ID3D12Resource*>(a_res)->GetDesc();
				return true;
			} __except (EXCEPTION_EXECUTE_HANDLER) {
				return false;
			}
		}

		std::uintptr_t SehCmdCtx(std::uintptr_t a_ctx)
		{
			__try {
				return At<std::uintptr_t (*)(std::uintptr_t)>(0x2A7D600)(a_ctx);
			} __except (EXCEPTION_EXECUTE_HANDLER) {
				return 0;
			}
		}

		bool LooksLikePtr(std::uintptr_t a_v)
		{
			return a_v > 0x10000 && a_v < 0x7FFFFFFFFFFF && (a_v & 7) == 0;
		}

		// Learned vtables (no QueryInterface on guessed pointers: calling a "vtable" of a
		// non-COM object ran random code and crashed the game, run 21:28).
		std::atomic<std::uintptr_t> g_resVt{ 0 };
		std::atomic<std::uintptr_t> g_listVt{ 0 };
		std::atomic<bool>           g_listTried{ false };

		bool SehVtEquals(std::uintptr_t a_p, std::uintptr_t a_vt)
		{
			std::uintptr_t vt = 0;
			return a_vt && SehRead(reinterpret_cast<void*>(a_p), &vt, 8) && vt == a_vt;
		}

		// Learn the command list vtable: device from a verified resource, one throwaway
		// direct command list.
		void SehLearnListVt(ID3D12Resource* a_res)
		{
			__try {
				ID3D12Device* dev = nullptr;
				if (FAILED(a_res->GetDevice(__uuidof(ID3D12Device), reinterpret_cast<void**>(&dev))) || !dev) {
					return;
				}
				ID3D12CommandAllocator* alloc = nullptr;
				ID3D12GraphicsCommandList* list = nullptr;
				if (SUCCEEDED(dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, __uuidof(ID3D12CommandAllocator), reinterpret_cast<void**>(&alloc))) && alloc &&
					SUCCEEDED(dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, alloc, nullptr, __uuidof(ID3D12GraphicsCommandList), reinterpret_cast<void**>(&list))) && list) {
					g_listVt.store(*reinterpret_cast<std::uintptr_t*>(list));
					list->Close();
					list->Release();
				}
				if (alloc) {
					alloc->Release();
				}
				dev->Release();
			} __except (EXCEPTION_EXECUTE_HANDLER) {
			}
		}

		// The resource object's ID3D12Resource: *(obj + 0x58) + 0x38 (run 21:28).
		ID3D12Resource* ResOf(std::uintptr_t a_obj)
		{
			std::uintptr_t sub = 0;
			std::uintptr_t r = 0;
			if (!SehRead(reinterpret_cast<void*>(a_obj + 0x58), &sub, 8) || !LooksLikePtr(sub) ||
				!SehRead(reinterpret_cast<void*>(sub + 0x38), &r, 8) || !LooksLikePtr(r)) {
				return nullptr;
			}
			if (const auto vt = g_resVt.load()) {
				return SehVtEquals(r, vt) ? reinterpret_cast<ID3D12Resource*>(r) : nullptr;
			}
			// First time: this exact pointer was a real ID3D12Resource in run 21:28.
			if (SehQI(reinterpret_cast<void*>(r), __uuidof(ID3D12Resource))) {
				std::uintptr_t vt = 0;
				(void)SehRead(reinterpret_cast<void*>(r), &vt, 8);
				g_resVt.store(vt);
				return reinterpret_cast<ID3D12Resource*>(r);
			}
			return nullptr;
		}

		std::string DescribeTarget(std::uintptr_t a_arr, std::size_t a_off, std::uintptr_t a_reg)
		{
			std::uint32_t triple[3]{};
			if (!a_arr || !SehRead(reinterpret_cast<void*>(a_arr + a_off), triple, sizeof(triple))) {
				return std::format(" [+{:#x}: unreadable]", a_off);
			}
			const std::uintptr_t obj = SehResolve(a_reg, triple);
			std::string s = std::format(" [+{:#x}: {:#x}/{:#x}/{:#x} -> {:#x}", a_off, triple[0], triple[1], triple[2], obj);
			if (LooksLikePtr(obj)) {
				if (auto* r = ResOf(obj)) {
					D3D12_RESOURCE_DESC d{};
					(void)SehDesc(r, &d);
					s += std::format(" res {:#x} {}x{} fmt {} dim {} flags {:#x}", reinterpret_cast<std::uintptr_t>(r), d.Width, d.Height,
						static_cast<int>(d.Format), static_cast<int>(d.Dimension), static_cast<int>(d.Flags));
					if (!g_listTried.exchange(true)) {
						SehLearnListVt(r);
					}
				} else {
					s += " no resource";
				}
			}
			return s + "]";
		}

		std::string FindList(std::uintptr_t a_cmdctx)
		{
			const auto vt = g_listVt.load();
			if (!vt) {
				return "list vtable unknown";
			}
			for (std::size_t o = 0; o < 0x200; o += 8) {
				std::uintptr_t v = 0;
				if (SehRead(reinterpret_cast<void*>(a_cmdctx + o), &v, 8) && LooksLikePtr(v)) {
					if (SehVtEquals(v, vt)) {
						return std::format("ID3D12GraphicsCommandList at +{:#x}", o);
					}
					for (std::size_t o2 = 0; o2 < 0x100; o2 += 8) {
						std::uintptr_t w = 0;
						if (SehRead(reinterpret_cast<void*>(v + o2), &w, 8) && LooksLikePtr(w) && SehVtEquals(w, vt)) {
							return std::format("ID3D12GraphicsCommandList at *(+{:#x})+{:#x}", o, o2);
						}
					}
				}
			}
			return "command list not found";
		}

		void ProbePass(std::uintptr_t a_ctx, std::uintptr_t* a_res)
		{
			std::uint32_t idx = 0;
			std::uintptr_t rec = 0;
			std::uint32_t view = 0xFFFFFF;
			if (!SehRead(reinterpret_cast<void*>(a_ctx + 0x140), &idx, 4) ||
				!SehRead(reinterpret_cast<void*>(a_ctx + 0x108 + static_cast<std::uintptr_t>(idx) * 8), &rec, 8) || !LooksLikePtr(rec) ||
				!SehRead(reinterpret_cast<void*>(rec + 0x24), &view, 4)) {
				return;
			}
			if (view == g_view) {
				g_lensExecs.fetch_add(1);
			}
			for (auto& s : g_seen) {
				std::uint32_t cur = s.load();
				if (cur == view) {
					return;
				}
				if (cur == 0 && s.compare_exchange_strong(cur, view)) {
					break;
				}
				if (&s == &g_seen[7]) {
					return;
				}
			}
			if (g_gpuLogs.fetch_add(1) >= 8) {
				return;
			}
			std::uintptr_t arrHdr = a_res ? a_res[0] : 0;
			std::int32_t   capField = 0;
			std::uintptr_t arr = 0;
			if (arrHdr && SehRead(reinterpret_cast<void*>(arrHdr + 8), &capField, 4)) {
				if (capField < 0) {
					arr = arrHdr + 0x10;
				} else {
					(void)SehRead(reinterpret_cast<void*>(arrHdr + 0x10), &arr, 8);
				}
			}
			std::string out = std::format("[DualWield] GPU probe: HDRComposite for view {:#x}{}:", view, view == g_view ? " (the lens view)" : "");
			out += DescribeTarget(arr, 0x80, a_res ? a_res[1] : 0);  // render target (FUN_1429fd620)
			out += DescribeTarget(arr, 0x60, a_res ? a_res[1] : 0);  // the 16x16 3D table seen in run 21:28
			const std::uintptr_t cmdctx = SehCmdCtx(a_ctx);
			if (LooksLikePtr(cmdctx)) {
				out += std::format("; command context {:#x}: {}", cmdctx, FindList(cmdctx));
			}
			REX::INFO("{}", out);
		}

		void ExecHook(void* a_this, std::uintptr_t a_ctx, std::uintptr_t* a_res)
		{
			g_exec(a_this, a_ctx, a_res);
			ProbePass(a_ctx, a_res);
		}
	}

	bool InstallGpuProbe()
	{
		if (g_gpuHooked) {
			return true;
		}
		auto* slot = reinterpret_cast<std::uintptr_t*>(g_base + kHdrVtbl + 7 * 8);
		if (*slot != g_base + kHdrExec) {
			REX::WARN("[DualWield] GPU probe: HDRComposite slot 7 holds {:#x}, expected {:#x}; not hooked.", *slot - g_base, kHdrExec);
			return false;
		}
		g_exec = reinterpret_cast<ExecFn>(*slot);
		if (!REL::WriteSafeData(reinterpret_cast<std::uintptr_t>(slot), reinterpret_cast<std::uintptr_t>(&ExecHook))) {
			return false;
		}
		g_gpuHooked = true;
		REX::INFO("[DualWield] GPU probe: HDRComposite execute hooked.");
		return true;
	}

	int LensExecs()
	{
		return g_lensExecs.load();
	}

	bool Install()
	{
		if (g_hooked) {
			return true;
		}
		g_base = reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
		const auto* fn = reinterpret_cast<const std::uint8_t*>(g_base + kOutputUpdate);
		std::uintptr_t site = 0;
		int            found = 0;
		for (std::size_t i = 0; i + 5 <= kOutputUpdateSize; ++i) {
			if (fn[i] != 0xE8) {
				continue;
			}
			std::int32_t rel = 0;
			std::memcpy(&rel, fn + i + 1, 4);
			if (kOutputUpdate + i + 5 + rel == kAddMenuViews) {
				site = g_base + kOutputUpdate + i;
				++found;
			}
		}
		if (!found) {
            // Patched destination, same 1.16.244 argument load and result store.
            site=g_base+0x8402D7;
            constexpr unsigned char before[]={0x48,0x8b,0x0d,0xa9,0x98,0x79,0x05};
            constexpr unsigned char after[]={0x88,0x85,0xb0,0,0,0};
            if (std::memcmp(reinterpret_cast<void*>(site-7),before,sizeof(before)) ||
                std::memcmp(reinterpret_cast<void*>(site+5),after,sizeof(after))) return false;
        } else if (found!=1) return false;
        const auto next=ARC::ProjectileHooks::predecessor(site);
        if (!next || next==reinterpret_cast<std::uintptr_t>(&AddMenuViewsHook)) return false;
        g_orig=reinterpret_cast<AddMenuViewsFn>(next);
        REL::GetTrampoline().write_call<5>(site,reinterpret_cast<std::uintptr_t>(&AddMenuViewsHook));
        g_hooked = true;
		REX::INFO("[DualWield] lens probe: view-list hook at {:#x}.", site - g_base);
		(void)InstallGpuProbe();
		return true;
	}

	std::string Create(float a_fovDeg, bool a_target)
	{
		if (!g_hooked) {
			return "not hooked";
		}
		if (g_view != 0xFFFFFF) {
			return std::format("already made: view {:#x} target {:#x}", g_view, g_target);
		}
		const auto w = World();
		const auto reg = Var<std::uintptr_t>(kRegViews);
		const auto settings = Var<std::uintptr_t>(kSettings);
		if (!w || !reg || !settings) {
			return "no world / registry / settings";
		}
		const std::uint32_t worldView = *reinterpret_cast<std::uint32_t*>(w + 0x3D0);
		auto* floats = Entry(reg, 0xF8, worldView, 0x20);
		auto* viewc = Entry(reg, 0x120, worldView, 0x1C);
		if (!floats || !viewc) {
			return std::format("world view {:#x} has no components", worldView);
		}

		// 1. Camera (the menu recipe).
		if (Var<std::int32_t>(0x5E60398) != 2) {
			At<void (*)(void*, void*)>(0x22C7730)(reinterpret_cast<void*>(g_base + 0x5E603C0), reinterpret_cast<void*>(g_base + 0x5E60398));
		}
		void* mem = At<void* (*)(void*, std::size_t, std::size_t, int)>(0x22C7AD0)(reinterpret_cast<void*>(g_base + 0x5E603C0), 0x220, 0x10, 1);
		if (!mem) {
			return "camera alloc failed";
		}
		auto* cam = At<RE::NiAVObject* (*)(void*)>(0x2BE2BE0)(mem);
		reinterpret_cast<std::atomic<std::int32_t>*>(reinterpret_cast<std::byte*>(cam) + 8)->fetch_add(1);  // keep it
		At<void (*)(void*)>(0x2BE2E70)(cam);
		auto* c = reinterpret_cast<std::byte*>(cam);
		const float nearZ = Var<float>(0x5F919B8);
		const float farZ = Var<float>(0x5F919D8);
		*reinterpret_cast<float*>(c + 0x1E0) = farZ / nearZ;
		const float aspect = static_cast<float>(*reinterpret_cast<std::uint32_t*>(settings + 0x40)) /
		                     static_cast<float>(*reinterpret_cast<std::uint32_t*>(settings + 0x3C));
		const float t = std::tan(a_fovDeg * Var<float>(0x4F03E74));
		float       fr[6]{ -(t * aspect), t * aspect, t, -t, nearZ, farZ };
		At<void (*)(void*, float*)>(0x2BE2F60)(cam, fr);
		At<void (*)(void*, int)>(0x2BE3350)(cam, 0);
		std::memcpy(c + 0x70, reinterpret_cast<const void*>(g_base + 0x4AE80F0), 12);
		*reinterpret_cast<float*>(c + 0x1DC) = 1.0f;
		*reinterpret_cast<std::uint32_t*>(c + 0x204) = 0;
		const std::uint32_t camId = *reinterpret_cast<std::uint32_t*>(c + 0x130);
		g_cam = cam;
		g_fov = a_fovDeg;

		// 2. View entity with the world view's components, our camera swapped in.
		std::uint32_t view = 0xFFFFFF;
		At<void (*)(std::uint32_t*)>(0x7C9BE0)(&view);
		if (view == 0xFFFFFF) {
			return "view create failed";
		}
		std::uintptr_t f[4];
		std::memcpy(f, floats, sizeof(f));
		for (const int i : { 1, 3 }) {  // shared_ptr control blocks: one more owner each
			if (f[i]) {
				reinterpret_cast<std::atomic<std::int32_t>*>(f[i] + 8)->fetch_add(1);
			}
		}
		At<void (*)(std::uint32_t*, std::uintptr_t*)>(0x841200)(&view, f);
		std::uint32_t vc[7];
		std::memcpy(vc, viewc, sizeof(vc));
		const std::uint32_t worldCamId = vc[1];
		vc[1] = camId;
		At<void (*)(std::uint32_t*, std::uint32_t*)>(0x841310)(&view, vc);

		// 3. Optional own render target.
		if (a_target) {
			At<void (*)(std::uint32_t*)>(0x7CA040)(&g_target);
			if (g_target != 0xFFFFFF) {
				At<void (*)(std::uint32_t*, std::uint32_t*)>(0x8415C0)(&view, &g_target);
			}
		}

		// 4. Feature flags: the renderer's template, unchanged.
		alignas(16) std::byte flags[0x210];
		std::memcpy(flags, reinterpret_cast<const void*>(settings + 0x90), sizeof(flags));
		At<void (*)(std::uint32_t*, void*)>(0x248D200)(&view, flags);

		g_view = view;
		FollowWorldCamera();
		const auto out = std::format("lens view {:#x} (camera id {:#x}, world view {:#x} camera {:#x}, scene {:#x}), target {:#x}, fov {:.1f}, aspect {:.3f}",
			view, camId, worldView, worldCamId, vc[0], g_target, a_fovDeg, aspect);
		REX::INFO("[DualWield] {}", out);
		return out;
	}

	bool SetOn(bool a_on)
	{
		if (g_view == 0xFFFFFF) {
			return false;
		}
		g_on.store(a_on);
		REX::INFO("[DualWield] lens view {}.", a_on ? "added to the frame's views" : "removed");
		return true;
	}

	// The lens view's own output, made like BGSMoviePlayer's "BinkMovie" output
	// (FUN_1418773b0): create, name/type, config (copied from the main output), plus the
	// view list FUN_140840180 writes for the World each frame (FUN_142914b90).
	std::string MakeOutput()
	{
		if (g_view == 0xFFFFFF) {
			return "no lens view yet (LensCreate first)";
		}
		if (g_output != 0xFFFFFF) {
			return std::format("already made: output {:#x}", g_output);
		}
		const auto w = World();
		const auto reg = Var<std::uintptr_t>(kRegOutputs);
		if (!w || !reg) {
			return "no world / output registry";
		}
		const std::uint32_t mainOut = *reinterpret_cast<std::uint32_t*>(w + 0x3D8);
		// Config from the World's SECOND output (W+0x3DC, type 0x5A): mode (+0x20) 1 = an
		// off-screen output. The main output's mode 4 is the window (its resource is the
		// swap chain); a copy of it got a render object but no GPU resource (run 21:00).
		const std::uint32_t secondOut = *reinterpret_cast<std::uint32_t*>(w + 0x3DC);
		auto* cfg = Entry(reg, 0xE8, secondOut, 0x30);
		if (!cfg) {
			return std::format("main output {:#x} has no config", mainOut);
		}
		std::uint32_t c[12];
		std::memcpy(c, cfg, sizeof(c));
		At<void (*)(std::uint32_t*)>(0x7CA380)(&g_output);
		if (g_output == 0xFFFFFF) {
			return "output create failed";
		}
		{
			alignas(8) std::byte nb[16]{};
			nb[0] = std::byte{ 0x59 };  // the movie player's output type
			auto* name = new (nb + 8) RE::BSFixedString("DWLens");
			At<void (*)(std::uint32_t*, void*)>(0x342CE0)(&g_output, nb);  // moves the name
			name->~BSFixedString();
		}
		At<void (*)(std::uint32_t*, std::uint32_t*)>(0x841410)(&g_output, c);
		{
			std::uint8_t flag = 0;
			At<void (*)(std::uint32_t*, std::uint8_t*)>(0x841500)(&g_output, &flag);
		}
		// BSTSmallArray<u32, 16 bytes inline>: +0 size, +8 capacity|inline flag, +0x10 ids.
		alignas(8) std::uint32_t list[8]{};
		list[0] = 1;
		list[2] = 0x80000004u;
		list[4] = g_view;
		const auto pool = *reinterpret_cast<std::uintptr_t*>(reg + 0x120);
		At<void (*)(std::uintptr_t, std::uint32_t, std::uint32_t*)>(0x2914B90)(pool, g_output & 0xFFFFFF, list);
		const auto out = std::format("lens output {:#x} (main output {:#x}, config {:#x}x{:#x} ...) with view {:#x}", g_output, mainOut, c[0], c[1], g_view);
		REX::INFO("[DualWield] {}", out);
		return out;
	}

	std::string Dump()
	{
		const auto w = World();
		std::string out = std::format("hooked={} on={} view={:#x} target={:#x} appended={} noRoom={} lensComposites={}", g_hooked, g_on.load(), g_view, g_target,
			g_appended.load(), g_noRoom.load(), g_lensExecs.load());
		if (w) {
			out += std::format(" worldView={:#x}", *reinterpret_cast<std::uint32_t*>(w + 0x3D0));
		}
		if (g_cam) {
			const auto& p = g_cam->world.translate;
			out += std::format(" cam=({:.1f},{:.1f},{:.1f})", p.x, p.y, p.z);
		}
		const auto reg = Var<std::uintptr_t>(kRegOutputs);
		auto hex = [](const std::byte* a_p, std::size_t a_n) {
			std::string s;
			for (std::size_t i = 0; i < a_n; i += 4) {
				std::uint32_t v;
				std::memcpy(&v, a_p + i, 4);
				s += std::format("{}{:08x}", i ? " " : "", v);
			}
			return s;
		};
		for (const auto id : { w ? *reinterpret_cast<std::uint32_t*>(w + 0x3D8) : 0xFFFFFFu, w ? *reinterpret_cast<std::uint32_t*>(w + 0x3DC) : 0xFFFFFFu, g_output }) {
			if (id == 0xFFFFFF) {
				continue;
			}
			out += std::format(" | output {:#x}:", id);
			if (auto* e = Entry(reg, 0xE8, id, 0x30)) {
				out += " cfg[" + hex(e, 0x30) + "]";
			}
			if (auto* e = Entry(reg, 0x120, id, 0x20)) {
				const auto n = *reinterpret_cast<std::uint32_t*>(e);
				const auto cap = *reinterpret_cast<std::int32_t*>(e + 8);
				const auto* ids = cap < 0 ? reinterpret_cast<std::uint32_t*>(e + 0x10) : *reinterpret_cast<std::uint32_t**>(e + 0x10);
				out += std::format(" views[{}:", n);
				for (std::uint32_t i = 0; ids && i < n && i < 8; ++i) {
					out += std::format(" {:#x}", ids[i]);
				}
				out += "]";
			}
			if (auto* e = Entry(reg, 0x110, id, 0x38)) {
				out += " p110[" + hex(e, 0x38) + "]";
			}
			// Renderer-private per-output objects (FUN_142aa4c40 / FUN_142aa4f70):
			// block = *(reg188 + 0x138); array k = *(*(block + k) + 8); entry = array[index].
			// +0x38 = the output's render object (FUN_142aa9fb0), +0x20 / +0x28 / +0x10 =
			// resources for config bits 4 / 8 / 0x10.
			if (const auto block = *reinterpret_cast<std::uintptr_t*>(reg + 0x138)) {
				out += " rp[";
				for (const std::size_t k : { 0x10, 0x20, 0x28, 0x30, 0x38 }) {
					const auto sub = *reinterpret_cast<std::uintptr_t*>(block + k);
					const auto arr = sub ? *reinterpret_cast<std::uintptr_t**>(sub + 8) : nullptr;
					out += std::format(" {:#x}={:#x}", k, arr ? arr[id & 0xFFFFFF] : 0);
				}
				out += "]";
			}
		}
		REX::INFO("[DualWield] lens probe: {}", out);
		return out;
	}
}
