#include "KeyConflicts.h"

#include "Util/Ini.h"

#include "RE/B/BSFixedString.h"
#include "RE/G/GameVM.h"
#include "RE/I/IVirtualMachine.h"

#include "REX/LOG.h"

#include <nlohmann/json.hpp>

#ifndef NOMINMAX
#	define NOMINMAX
#endif
#include <Windows.h>

#include <Psapi.h>
#include <intrin.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cwctype>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <variant>
#include <vector>

namespace ARC::KeyConflicts
{
	namespace
	{
		using json = nlohmann::json;
		namespace fs = std::filesystem;

		constexpr auto        kScript = "arc_keyconflicts";
		constexpr auto        kOwnSchema = "arendeth.arcane-conduit";
		constexpr std::size_t kMaxModules = 256;
		constexpr std::size_t kMaxOurKeys = 8;

		using KeyFn = SHORT(WINAPI*)(int);

		// One other SFSE plugin whose keyboard imports are hooked. Entries are
		// filled before g_moduleCount is raised and never move, because the
		// hooks read them from whatever thread the other plugin polls on.
		struct Module
		{
			std::uintptr_t begin{ 0 };
			std::uintptr_t end{ 0 };
			char           name[64]{};
			KeyFn          origAsync{ nullptr };
			KeyFn          origState{ nullptr };

			// Every virtual key this DLL has asked about. A DLL that asks about
			// many is scanning the keyboard, not holding a binding.
			std::array<std::atomic<std::uint64_t>, 4> asked{};
			// Bit i: it asked about g_ourVk[i].
			std::atomic<std::uint32_t> hits{ 0 };

			std::atomic<int>           replayVk{ 0 };
			std::atomic<std::uint64_t> replayFrom{ 0 };
			std::atomic<std::uint64_t> replayUntil{ 0 };
			std::atomic<bool>          replayEdge{ false };
		};

		std::array<Module, kMaxModules> g_modules;
		std::atomic<std::size_t>        g_moduleCount{ 0 };

		std::array<std::atomic<int>, kMaxOurKeys> g_ourVk{};
		std::atomic<std::size_t>                  g_ourCount{ 0 };

		std::atomic<bool>          g_enabled{ false };
		std::atomic<bool>          g_suppress{ true };
		std::atomic<bool>          g_watchPlugins{ true };
		std::atomic<std::uint32_t> g_scannerKeys{ 24 };
		std::atomic<std::uint32_t> g_replayDelayMs{ 250 };
		std::atomic<std::uint64_t> g_ownMutedUntil{ 0 };

		struct OurKey
		{
			std::string setting;  // "OpenGridKey"
			std::string label;    // "Open spell grid"
			std::string keyName;  // "F7"
			int         vk{ 0 };
		};

		struct Conflict
		{
			bool        dll{ false };
			std::string mod;
			std::string action;
			std::string keyName;
			std::string ourSetting;
			int         vk{ 0 };
			std::size_t module{ 0 };  // dll rows
		};

		std::mutex               g_mutex;
		std::vector<OurKey>      g_ourKeys;
		std::vector<Conflict>    g_rows;
		std::vector<std::string> g_exclude;
		bool                     g_loggedOnce{ false };

		// ---- text helpers ---------------------------------------------------

		[[nodiscard]] std::string Lower(std::string a_text)
		{
			std::ranges::transform(a_text, a_text.begin(), [](unsigned char a_c) { return static_cast<char>(std::tolower(a_c)); });
			return a_text;
		}

		// "f7", " F7 " and "F7" are one key.
		[[nodiscard]] std::string NormalKey(std::string_view a_name)
		{
			std::string out;
			for (const unsigned char c : a_name) {
				if (!std::isspace(c)) {
					out.push_back(static_cast<char>(std::toupper(c)));
				}
			}
			return out;
		}

		// Virtual-key code for the names OSF writes that are certain: function
		// keys, letters and digits. Anything else returns 0; such a key is still
		// compared by name against other OSF mods, it only cannot be watched in
		// the DLL hooks or replayed.
		[[nodiscard]] int VirtualKey(const std::string& a_normal)
		{
			if (a_normal.size() == 1) {
				const char c = a_normal[0];
				if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) {
					return c;
				}
				return 0;
			}
			if (a_normal.size() >= 2 && a_normal.size() <= 3 && a_normal[0] == 'F') {
				int n = 0;
				for (std::size_t i = 1; i < a_normal.size(); ++i) {
					if (a_normal[i] < '0' || a_normal[i] > '9') {
						return 0;
					}
					n = n * 10 + (a_normal[i] - '0');
				}
				if (n >= 1 && n <= 24) {
					return VK_F1 + n - 1;
				}
			}
			return 0;
		}

		// Rows are split on ";;" by the view.
		[[nodiscard]] std::string Field(std::string a_text)
		{
			for (std::size_t at = a_text.find(";;"); at != std::string::npos; at = a_text.find(";;", at)) {
				a_text.replace(at, 2, "; ");
			}
			return a_text;
		}

		[[nodiscard]] std::string Narrow(const std::wstring& a_text)
		{
			if (a_text.empty()) {
				return {};
			}
			const int   size = ::WideCharToMultiByte(CP_UTF8, 0, a_text.data(), static_cast<int>(a_text.size()), nullptr, 0, nullptr, nullptr);
			std::string out(static_cast<std::size_t>(std::max(size, 0)), '\0');
			::WideCharToMultiByte(CP_UTF8, 0, a_text.data(), static_cast<int>(a_text.size()), out.data(), size, nullptr, nullptr);
			return out;
		}

		// ---- paths ----------------------------------------------------------

		[[nodiscard]] HMODULE OwnModule()
		{
			static int anchor = 0;
			HMODULE    mod{ nullptr };
			::GetModuleHandleExW(
				GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
				reinterpret_cast<LPCWSTR>(&anchor), &mod);
			return mod;
		}

		[[nodiscard]] std::wstring ModulePath(HMODULE a_module)
		{
			wchar_t    buffer[1024]{};
			const auto len = ::GetModuleFileNameW(a_module, buffer, static_cast<DWORD>(std::size(buffer)));
			return len > 0 && len < std::size(buffer) ? std::wstring(buffer, len) : std::wstring{};
		}

		// Data\SFSE\Plugins, taken from where this DLL sits.
		[[nodiscard]] fs::path PluginsDir()
		{
			return fs::path(ModulePath(OwnModule())).parent_path();
		}

		// ---- OSF Settings schemas -------------------------------------------

		[[nodiscard]] json LoadJson(const fs::path& a_path)
		{
			std::ifstream in(a_path, std::ios::binary);
			if (!in) {
				return json{};
			}
			return json::parse(in, nullptr, false, true);
		}

		struct SchemaKey
		{
			std::string setting;
			std::string label;
			std::string fallback;
		};

		// Any object with "type": "key" and a "key" name is a key setting,
		// wherever the schema nests it.
		void CollectKeys(const json& a_node, std::vector<SchemaKey>& a_out, int a_depth = 0)
		{
			if (a_depth > 12) {
				return;
			}
			if (a_node.is_object()) {
				const auto type = a_node.find("type");
				const auto key = a_node.find("key");
				if (type != a_node.end() && type->is_string() && type->get<std::string>() == "key" &&
					key != a_node.end() && key->is_string()) {
					SchemaKey found;
					found.setting = key->get<std::string>();
					if (const auto label = a_node.find("label"); label != a_node.end() && label->is_string()) {
						found.label = label->get<std::string>();
					}
					if (const auto def = a_node.find("default"); def != a_node.end() && def->is_string()) {
						found.fallback = def->get<std::string>();
					}
					a_out.push_back(std::move(found));
					return;
				}
				for (const auto& item : a_node.items()) {
					CollectKeys(item.value(), a_out, a_depth + 1);
				}
			} else if (a_node.is_array()) {
				for (const auto& item : a_node) {
					CollectKeys(item, a_out, a_depth + 1);
				}
			}
		}

		// The saved value for a setting: a string property named after it, or
		// "<Group>.<setting>", at any depth of the values file. The layout of
		// that file is OSF's own and was not confirmed against a file with a
		// changed key in it, hence the loose match.
		[[nodiscard]] bool FindSaved(const json& a_node, const std::string& a_setting, std::string& a_out, int a_depth = 0)
		{
			if (a_depth > 6 || !a_node.is_object()) {
				return false;
			}
			const std::string dotted = "." + a_setting;
			for (const auto& item : a_node.items()) {
				const auto& name = item.key();
				if (item.value().is_string() && (name == a_setting || name.ends_with(dotted))) {
					a_out = item.value().get<std::string>();
					return true;
				}
			}
			for (const auto& item : a_node.items()) {
				if (FindSaved(item.value(), a_setting, a_out, a_depth + 1)) {
					return true;
				}
			}
			return false;
		}

		struct SchemaFile
		{
			std::string            stem;
			std::string            title;
			std::vector<SchemaKey> keys;
			json                   saved;
		};

		[[nodiscard]] std::vector<SchemaFile> ReadSchemas()
		{
			std::vector<SchemaFile> out;
			const auto              plugins = PluginsDir();
			const auto              schemas = plugins / "OSF" / "Settings" / "schemas";
			const auto              values = plugins / "OSFUI" / "settings" / "values";

			std::error_code ec;
			for (fs::directory_iterator it(schemas, ec), end; !ec && it != end; it.increment(ec)) {
				const auto& path = it->path();
				if (Lower(path.extension().string()) != ".json") {
					continue;
				}
				const json doc = LoadJson(path);
				if (doc.is_discarded() || !doc.is_object()) {
					continue;
				}
				SchemaFile file;
				file.stem = Narrow(path.stem().wstring());
				file.title = file.stem;
				if (const auto title = doc.find("title"); title != doc.end() && title->is_string() && !title->get<std::string>().empty()) {
					file.title = title->get<std::string>();
				}
				CollectKeys(doc, file.keys);
				if (file.keys.empty()) {
					continue;
				}
				file.saved = LoadJson(values / path.filename());
				out.push_back(std::move(file));
			}
			return out;
		}

		[[nodiscard]] std::string CurrentKey(const SchemaFile& a_file, const SchemaKey& a_key)
		{
			std::string saved;
			if (!a_file.saved.is_discarded() && FindSaved(a_file.saved, a_key.setting, saved)) {
				return saved;
			}
			return a_key.fallback;
		}

		// ---- keyboard import hooks ------------------------------------------

		[[nodiscard]] Module* FindModule(const void* a_address)
		{
			const auto        at = reinterpret_cast<std::uintptr_t>(a_address);
			const std::size_t count = g_moduleCount.load(std::memory_order_acquire);
			for (std::size_t i = 0; i < count; ++i) {
				if (at >= g_modules[i].begin && at < g_modules[i].end) {
					return &g_modules[i];
				}
			}
			return nullptr;
		}

		[[nodiscard]] std::uint32_t DistinctKeys(const Module& a_module)
		{
			std::uint32_t n = 0;
			for (const auto& word : a_module.asked) {
				n += static_cast<std::uint32_t>(std::popcount(word.load(std::memory_order_relaxed)));
			}
			return n;
		}

		// What the other plugin is told about a_vk. a_real is the true state.
		[[nodiscard]] SHORT Filter(Module* a_module, int a_vk, SHORT a_real, bool a_async)
		{
			if (!a_module || a_vk < 0 || a_vk > 255) {
				return a_real;
			}
			a_module->asked[static_cast<std::size_t>(a_vk) >> 6].fetch_or(1ull << (a_vk & 63), std::memory_order_relaxed);

			const std::size_t ours = g_ourCount.load(std::memory_order_acquire);
			std::size_t       slot = ours;
			for (std::size_t i = 0; i < ours; ++i) {
				if (g_ourVk[i].load(std::memory_order_relaxed) == a_vk) {
					slot = i;
					break;
				}
			}
			if (slot == ours || DistinctKeys(*a_module) > g_scannerKeys.load(std::memory_order_relaxed)) {
				return a_real;
			}
			a_module->hits.fetch_or(1u << slot, std::memory_order_relaxed);

			if (a_module->replayVk.load(std::memory_order_relaxed) == a_vk) {
				const auto now = ::GetTickCount64();
				if (now >= a_module->replayFrom.load(std::memory_order_relaxed) &&
					now < a_module->replayUntil.load(std::memory_order_relaxed)) {
					// Down, plus "pressed since the last call" once for the
					// plugins that test the low bit.
					if (a_async && a_module->replayEdge.exchange(false)) {
						return static_cast<SHORT>(0x8001);
					}
					return static_cast<SHORT>(0x8000);
				}
			}
			return g_suppress.load(std::memory_order_relaxed) ? SHORT{ 0 } : a_real;
		}

		SHORT WINAPI HookAsync(int a_vk)
		{
			auto*       mod = FindModule(_ReturnAddress());
			const KeyFn real = mod && mod->origAsync ? mod->origAsync : &::GetAsyncKeyState;
			return Filter(mod, a_vk, real(a_vk), true);
		}

		SHORT WINAPI HookState(int a_vk)
		{
			auto*       mod = FindModule(_ReturnAddress());
			const KeyFn real = mod && mod->origState ? mod->origState : &::GetKeyState;
			return Filter(mod, a_vk, real(a_vk), false);
		}

		struct Slots
		{
			void** async{ nullptr };
			void** state{ nullptr };
		};

		// The import-table slots for the two USER32 key queries. Only named
		// imports are matched, and every offset is checked against the image
		// size, since these are other people's DLLs.
		[[nodiscard]] Slots FindSlots(HMODULE a_module, std::size_t a_imageSize)
		{
			Slots       out;
			auto*       base = reinterpret_cast<std::uint8_t*>(a_module);
			const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
			if (a_imageSize < sizeof(IMAGE_DOS_HEADER) || dos->e_magic != IMAGE_DOS_SIGNATURE ||
				static_cast<std::size_t>(dos->e_lfanew) + sizeof(IMAGE_NT_HEADERS64) > a_imageSize) {
				return out;
			}
			const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
			if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) {
				return out;
			}
			const auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
			const auto  inside = [&](std::size_t a_rva, std::size_t a_size) { return a_rva != 0 && a_rva + a_size <= a_imageSize; };
			if (!inside(dir.VirtualAddress, sizeof(IMAGE_IMPORT_DESCRIPTOR))) {
				return out;
			}
			for (std::size_t rva = dir.VirtualAddress; inside(rva, sizeof(IMAGE_IMPORT_DESCRIPTOR)); rva += sizeof(IMAGE_IMPORT_DESCRIPTOR)) {
				const auto* imp = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(base + rva);
				if (!imp->Name) {
					break;
				}
				if (!inside(imp->Name, 11) || !imp->OriginalFirstThunk || !imp->FirstThunk ||
					::_strnicmp(reinterpret_cast<const char*>(base + imp->Name), "user32.dll", 11) != 0) {
					continue;
				}
				std::size_t nameRva = imp->OriginalFirstThunk;
				std::size_t slotRva = imp->FirstThunk;
				for (; inside(nameRva, sizeof(IMAGE_THUNK_DATA64)) && inside(slotRva, sizeof(IMAGE_THUNK_DATA64));
					 nameRva += sizeof(IMAGE_THUNK_DATA64), slotRva += sizeof(IMAGE_THUNK_DATA64)) {
					const auto* name = reinterpret_cast<const IMAGE_THUNK_DATA64*>(base + nameRva);
					if (!name->u1.AddressOfData) {
						break;
					}
					if (IMAGE_SNAP_BY_ORDINAL64(name->u1.Ordinal) || !inside(name->u1.AddressOfData, sizeof(WORD) + 17)) {
						continue;
					}
					const auto* byName = reinterpret_cast<const IMAGE_IMPORT_BY_NAME*>(base + name->u1.AddressOfData);
					auto*       slot = reinterpret_cast<void**>(base + slotRva);
					if (std::strcmp(byName->Name, "GetAsyncKeyState") == 0) {
						out.async = slot;
					} else if (std::strcmp(byName->Name, "GetKeyState") == 0) {
						out.state = slot;
					}
				}
			}
			return out;
		}

		void Swap(void** a_slot, void* a_hook)
		{
			DWORD old{};
			if (::VirtualProtect(a_slot, sizeof(void*), PAGE_READWRITE, &old)) {
				::InterlockedExchangePointer(a_slot, a_hook);
				::VirtualProtect(a_slot, sizeof(void*), old, &old);
			}
		}

		[[nodiscard]] bool Excluded(const std::string& a_stemLower)
		{
			return std::ranges::find(g_exclude, a_stemLower) != g_exclude.end();
		}

		// Hooks every SFSE plugin DLL not hooked yet. Caller holds g_mutex.
		std::size_t HookNewModules()
		{
			std::vector<HMODULE> loaded(1024);
			DWORD                needed = 0;
			const HANDLE         self = ::GetCurrentProcess();
			if (!::EnumProcessModules(self, loaded.data(), static_cast<DWORD>(loaded.size() * sizeof(HMODULE)), &needed)) {
				return 0;
			}
			loaded.resize(std::min<std::size_t>(loaded.size(), needed / sizeof(HMODULE)));

			const HMODULE own = OwnModule();
			std::size_t   added = 0;
			for (const HMODULE mod : loaded) {
				if (mod == own) {
					continue;
				}
				const std::size_t count = g_moduleCount.load(std::memory_order_relaxed);
				if (count >= kMaxModules) {
					break;
				}
				const auto begin = reinterpret_cast<std::uintptr_t>(mod);
				bool       known = false;
				for (std::size_t i = 0; i < count; ++i) {
					known = known || g_modules[i].begin == begin;
				}
				if (known) {
					continue;
				}
				std::wstring path = ModulePath(mod);
				std::wstring lower = path;
				std::ranges::transform(lower, lower.begin(), [](wchar_t a_c) { return static_cast<wchar_t>(std::towlower(a_c)); });
				if (lower.find(L"\\sfse\\plugins\\") == std::wstring::npos) {
					continue;
				}
				const std::string stem = Narrow(fs::path(path).stem().wstring());
				if (Excluded(Lower(stem))) {
					continue;
				}
				MODULEINFO info{};
				if (!::GetModuleInformation(self, mod, &info, sizeof(info)) || info.SizeOfImage == 0) {
					continue;
				}
				const Slots slots = FindSlots(mod, info.SizeOfImage);
				if (!slots.async && !slots.state) {
					continue;
				}

				Module& entry = g_modules[count];
				entry.begin = begin;
				entry.end = begin + info.SizeOfImage;
				strncpy_s(entry.name, stem.c_str(), _TRUNCATE);
				entry.origAsync = slots.async ? reinterpret_cast<KeyFn>(*slots.async) : nullptr;
				entry.origState = slots.state ? reinterpret_cast<KeyFn>(*slots.state) : nullptr;
				g_moduleCount.store(count + 1, std::memory_order_release);

				if (slots.async) {
					Swap(slots.async, reinterpret_cast<void*>(&HookAsync));
				}
				if (slots.state) {
					Swap(slots.state, reinterpret_cast<void*>(&HookState));
				}
				++added;
			}
			return added;
		}

		// ---- replay ---------------------------------------------------------

		void SendKey(int a_vk, std::uint32_t a_delayMs)
		{
			std::thread([a_vk, a_delayMs] {
				::Sleep(a_delayMs);
				INPUT input{};
				input.type = INPUT_KEYBOARD;
				input.ki.wVk = static_cast<WORD>(a_vk);
				input.ki.wScan = static_cast<WORD>(::MapVirtualKeyW(static_cast<UINT>(a_vk), MAPVK_VK_TO_VSC));
				::SendInput(1, &input, sizeof(INPUT));
				::Sleep(60);
				input.ki.dwFlags = KEYEVENTF_KEYUP;
				::SendInput(1, &input, sizeof(INPUT));
			}).detach();
		}

		// ---- Papyrus --------------------------------------------------------

		std::int32_t NativeRefresh(std::monostate)
		{
			return Refresh();
		}

		std::int32_t NativeCount(std::monostate)
		{
			return Count();
		}

		RE::BSFixedString NativeRow(std::monostate, std::int32_t a_index)
		{
			return RE::BSFixedString{ Row(a_index).c_str() };
		}

		bool NativeReplay(std::monostate, std::int32_t a_index)
		{
			return Replay(a_index);
		}

		bool NativeReplayActive(std::monostate)
		{
			return ReplayActive();
		}
	}

	void Init()
	{
		const auto ini = SFCF::Ini::FromPluginModule("ArcaneConduit.ini");
		g_enabled = ini.GetBool("KeyConflicts", "bEnabled", true);
		g_suppress = ini.GetBool("KeyConflicts", "bSuppressPolling", true);
		g_scannerKeys = static_cast<std::uint32_t>(std::clamp<std::int64_t>(ini.GetInt("KeyConflicts", "uScannerKeys", 24), 1, 256));
		g_replayDelayMs = static_cast<std::uint32_t>(std::clamp<std::int64_t>(ini.GetInt("KeyConflicts", "uReplayDelayMs", 250), 0, 5000));
		g_watchPlugins = ini.GetBool("KeyConflicts", "bWatchPlugins", true);

		if (!g_enabled) {
			REX::INFO("[KeyConflicts] off (bEnabled=0).");
			return;
		}

		{
			std::scoped_lock lock(g_mutex);
			g_exclude.clear();
			// OSF delivers our own hotkeys, the menu framework draws overlays
			// for many mods, and the rest are this project's own plugins.
			std::string list = "osfui,osfsettings,osf animation,sfsemenuframework,madscience,sfmag,modbot," +
							   ini.GetString("KeyConflicts", "sExclude", "");
			for (std::size_t from = 0; from <= list.size();) {
				const auto  to = std::min(list.find(',', from), list.size());
				std::string name = Lower(list.substr(from, to - from));
				const auto  first = name.find_first_not_of(" \t");
				const auto  last = name.find_last_not_of(" \t");
				if (first != std::string::npos) {
					name = name.substr(first, last - first + 1);
					if (name.ends_with(".dll")) {
						name.resize(name.size() - 4);
					}
					g_exclude.push_back(std::move(name));
				}
				from = to + 1;
			}
		}

		Refresh();
	}

	void RegisterPapyrus()
	{
		static bool bound = false;
		if (bound) {
			return;
		}
		const auto game = RE::GameVM::GetSingleton();
		auto*      vm = game ? game->GetVM() : nullptr;
		if (!vm) {
			return;
		}
		vm->BindNativeMethod(kScript, "Refresh", &NativeRefresh, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetCount", &NativeCount, std::nullopt, false);
		vm->BindNativeMethod(kScript, "GetRow", &NativeRow, std::nullopt, false);
		vm->BindNativeMethod(kScript, "Replay", &NativeReplay, std::nullopt, false);
		vm->BindNativeMethod(kScript, "IsReplayActive", &NativeReplayActive, std::nullopt, false);
		bound = true;
	}

	std::int32_t Refresh()
	{
		if (!g_enabled) {
			return 0;
		}
		std::scoped_lock lock(g_mutex);

		const auto schemas = ReadSchemas();

		// Our own keys first, so the hooks know what to watch.
		g_ourKeys.clear();
		for (const auto& file : schemas) {
			if (file.stem != kOwnSchema) {
				continue;
			}
			for (const auto& key : file.keys) {
				OurKey ours;
				ours.setting = key.setting;
				ours.label = key.label;
				ours.keyName = NormalKey(CurrentKey(file, key));
				ours.vk = VirtualKey(ours.keyName);
				if (!ours.keyName.empty() && g_ourKeys.size() < kMaxOurKeys) {
					g_ourKeys.push_back(std::move(ours));
				}
			}
		}
		g_ourCount.store(0, std::memory_order_release);
		for (std::size_t i = 0; i < g_ourKeys.size(); ++i) {
			g_ourVk[i].store(g_ourKeys[i].vk, std::memory_order_relaxed);
		}
		g_ourCount.store(g_ourKeys.size(), std::memory_order_release);

		std::size_t hooked = 0;
		if (g_watchPlugins) {
			hooked = HookNewModules();
		}

		g_rows.clear();
		for (const auto& file : schemas) {
			if (file.stem == kOwnSchema) {
				continue;
			}
			for (const auto& key : file.keys) {
				const std::string name = NormalKey(CurrentKey(file, key));
				if (name.empty()) {
					continue;
				}
				for (const auto& ours : g_ourKeys) {
					if (ours.keyName != name) {
						continue;
					}
					Conflict row;
					row.mod = file.title;
					row.action = key.label.empty() ? key.setting : key.label;
					row.keyName = name;
					row.ourSetting = ours.setting;
					row.vk = ours.vk;
					g_rows.push_back(std::move(row));
				}
			}
		}

		const std::size_t modules = g_moduleCount.load(std::memory_order_acquire);
		const auto        limit = g_scannerKeys.load(std::memory_order_relaxed);
		for (std::size_t m = 0; m < modules; ++m) {
			const auto hits = g_modules[m].hits.load(std::memory_order_relaxed);
			if (hits == 0 || DistinctKeys(g_modules[m]) > limit) {
				continue;
			}
			for (std::size_t i = 0; i < g_ourKeys.size(); ++i) {
				if (!(hits & (1u << i)) || g_ourKeys[i].vk == 0) {
					continue;
				}
				Conflict row;
				row.dll = true;
				row.mod = g_modules[m].name;
				row.keyName = g_ourKeys[i].keyName;
				row.ourSetting = g_ourKeys[i].setting;
				row.vk = g_ourKeys[i].vk;
				row.module = m;
				g_rows.push_back(std::move(row));
			}
		}

		if (hooked > 0 || !g_loggedOnce) {
			g_loggedOnce = true;
			REX::INFO("[KeyConflicts] {} key setting(s) of ours, {} plugin DLL(s) watched ({} new), {} conflict(s).",
				g_ourKeys.size(), modules, hooked, g_rows.size());
		}
		for (const auto& row : g_rows) {
			REX::INFO("[KeyConflicts] {} is also on {} ({}{}).", row.mod, row.keyName,
				row.dll ? "plugin polls the key" : "OSF setting: ", row.dll ? "" : row.action);
		}
		return static_cast<std::int32_t>(g_rows.size());
	}

	std::int32_t Count()
	{
		std::scoped_lock lock(g_mutex);
		return static_cast<std::int32_t>(g_rows.size());
	}

	std::string Row(std::int32_t a_index)
	{
		std::scoped_lock lock(g_mutex);
		if (a_index < 0 || static_cast<std::size_t>(a_index) >= g_rows.size()) {
			return {};
		}
		const auto& row = g_rows[static_cast<std::size_t>(a_index)];
		return std::string(row.dll ? "dll" : "osf") + ";;" + Field(row.mod) + ";;" + Field(row.action) + ";;" +
			   Field(row.keyName) + ";;" + Field(row.ourSetting);
	}

	bool Replay(std::int32_t a_index)
	{
		Conflict row;
		{
			std::scoped_lock lock(g_mutex);
			if (a_index < 0 || static_cast<std::size_t>(a_index) >= g_rows.size()) {
				return false;
			}
			row = g_rows[static_cast<std::size_t>(a_index)];
		}
		if (row.vk == 0) {
			return false;
		}
		const auto delay = g_replayDelayMs.load(std::memory_order_relaxed);
		const auto now = ::GetTickCount64();

		if (row.dll) {
			// No real key event: only that one plugin is told the key is down.
			Module& mod = g_modules[row.module];
			mod.replayEdge.store(true, std::memory_order_relaxed);
			mod.replayFrom.store(now + delay, std::memory_order_relaxed);
			mod.replayUntil.store(now + delay + 150, std::memory_order_relaxed);
			mod.replayVk.store(row.vk, std::memory_order_relaxed);
			REX::INFO("[KeyConflicts] {} handed to {}.", row.keyName, row.mod);
			return true;
		}

		g_ownMutedUntil.store(now + delay + 600, std::memory_order_relaxed);
		SendKey(row.vk, delay);
		REX::INFO("[KeyConflicts] {} replayed for {} (OSF setting).", row.keyName, row.mod);
		return true;
	}

	bool ReplayActive()
	{
		return ::GetTickCount64() < g_ownMutedUntil.load(std::memory_order_relaxed);
	}
}
