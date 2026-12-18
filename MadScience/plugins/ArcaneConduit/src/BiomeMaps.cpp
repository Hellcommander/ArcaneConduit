#include "BiomeMaps.h"

#include "Util/FormLookup.h"

#include "RE/T/TESForm.h"

#include "REX/LOG.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <vector>

namespace ARC::BiomeMaps
{
	namespace
	{
		namespace fs = std::filesystem;

		// Any record of this mod: its FormID gives the small-file index of the plugin.
		constexpr const char*  kAnchorForm = "Arc_Star_ChaosAnchorage";
		constexpr std::uint16_t kMagic = 0x0105;
		constexpr std::uint32_t kSmallMask = 0xFF000000u;
		constexpr std::uint32_t kSmallTag = 0xFE000000u;
		constexpr std::uint32_t kIndexMask = 0x00FFF000u;

		[[nodiscard]] fs::path MapFolder()
		{
			wchar_t      buffer[MAX_PATH * 4]{};
			const auto   len = ::GetModuleFileNameW(nullptr, buffer, static_cast<DWORD>(std::size(buffer)));
			const fs::path exe(std::wstring(buffer, len));
			return exe.parent_path() / "Data" / "PlanetData" / "BiomeMaps";
		}

		[[nodiscard]] std::optional<std::uint32_t> Read32(const std::vector<char>& a_buf, std::size_t a_at)
		{
			if (a_at + 4 > a_buf.size()) {
				return std::nullopt;
			}
			std::uint32_t value = 0;
			std::memcpy(&value, a_buf.data() + a_at, 4);
			return value;
		}

		// Offsets of every biome FormID in the file, or empty when the layout is
		// not the one planet_biom.py documents:
		//   u16 magic, u32 n, u32 id[n], u32 hemispheres, then per hemisphere
		//   u32 w, u32 h, u32 cells, u32 id[cells], u32 cells, u8 resource[cells]
		[[nodiscard]] std::vector<std::size_t> IdOffsets(const std::vector<char>& a_buf)
		{
			std::vector<std::size_t> out;
			if (a_buf.size() < 6) {
				return {};
			}
			std::uint16_t magic = 0;
			std::memcpy(&magic, a_buf.data(), 2);
			if (magic != kMagic) {
				return {};
			}
			std::size_t at = 2;
			const auto  count = Read32(a_buf, at);
			if (!count || *count > 4096) {
				return {};
			}
			at += 4;
			for (std::uint32_t i = 0; i < *count; ++i, at += 4) {
				out.push_back(at);
			}
			const auto hemispheres = Read32(a_buf, at);
			if (!hemispheres || *hemispheres > 8) {
				return {};
			}
			at += 4;
			for (std::uint32_t h = 0; h < *hemispheres; ++h) {
				at += 8;  // width, height
				const auto cells = Read32(a_buf, at);
				if (!cells || *cells > (1u << 24)) {
					return {};
				}
				at += 4;
				if (at + static_cast<std::size_t>(*cells) * 4 > a_buf.size()) {
					return {};
				}
				for (std::uint32_t i = 0; i < *cells; ++i, at += 4) {
					out.push_back(at);
				}
				const auto resources = Read32(a_buf, at);
				if (!resources) {
					return {};
				}
				at += 4 + static_cast<std::size_t>(*resources);
			}
			return at == a_buf.size() ? out : std::vector<std::size_t>{};
		}

		[[nodiscard]] bool IsBiome(std::uint32_t a_formID)
		{
			auto* form = SFCF::Forms::ByFormID(a_formID);
			return form && form->GetFormType() == RE::FormType::kBIOM;
		}

		void RemapFile(const fs::path& a_path, std::uint32_t a_index)
		{
			std::vector<char> buf;
			{
				std::ifstream in(a_path, std::ios::binary);
				if (!in) {
					return;
				}
				buf.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
			}
			const auto offsets = IdOffsets(buf);
			if (offsets.empty()) {
				REX::WARN("[BiomeMaps] {}: not a biome map this plugin can read; left alone.", a_path.filename().string());
				return;
			}

			// All of the mod's IDs in one file come from one build, so they share an index.
			std::optional<std::uint32_t> old;
			for (const auto at : offsets) {
				const auto id = *Read32(buf, at);
				if ((id & kSmallMask) != kSmallTag) {
					continue;
				}
				const auto index = id & kIndexMask;
				if (old && *old != index) {
					return;  // several small masters in one map: not ours to judge
				}
				old = index;
			}
			if (!old || *old == a_index) {
				return;
			}
			// Only take the file if, moved to this mod's index, every ID is a biome.
			std::uint32_t lastChecked = 0;
			for (const auto at : offsets) {
				const auto id = *Read32(buf, at);
				if ((id & kSmallMask) != kSmallTag || id == lastChecked) {
					continue;
				}
				lastChecked = id;
				if (!IsBiome((id & ~kIndexMask) | a_index)) {
					return;  // another mod's map
				}
			}
			std::size_t changed = 0;
			for (const auto at : offsets) {
				auto id = *Read32(buf, at);
				if ((id & kSmallMask) == kSmallTag) {
					id = (id & ~kIndexMask) | a_index;
					std::memcpy(buf.data() + at, &id, 4);
					++changed;
				}
			}
			std::ofstream out(a_path, std::ios::binary | std::ios::trunc);
			if (!out || !out.write(buf.data(), static_cast<std::streamsize>(buf.size()))) {
				REX::WARN("[BiomeMaps] {}: could not be rewritten; the planet will show default terrain.", a_path.filename().string());
				return;
			}
			REX::INFO(
				"[BiomeMaps] {}: {} biome cell(s) moved from small index {:03X} to {:03X}.",
				a_path.filename().string(), changed, *old >> 12, a_index >> 12);
		}
	}

	void Remap()
	{
		auto* anchor = SFCF::Forms::ByEditorID(kAnchorForm);
		if (!anchor) {
			return;
		}
		const auto formID = anchor->GetFormID();
		if ((formID & kSmallMask) != kSmallTag) {
			return;  // the plugin is not loaded as a small master: its maps need full IDs, not this
		}
		const auto index = formID & kIndexMask;

		std::error_code ec;
		const auto      folder = MapFolder();
		if (!fs::is_directory(folder, ec)) {
			return;
		}
		std::size_t seen = 0;
		for (const auto& entry : fs::directory_iterator(folder, ec)) {
			if (entry.is_regular_file(ec) && entry.path().extension() == ".biom") {
				++seen;
				RemapFile(entry.path(), index);
			}
		}
		REX::INFO("[BiomeMaps] {} loose biome map(s) checked against small index {:03X}.", seen, index >> 12);
	}
}
