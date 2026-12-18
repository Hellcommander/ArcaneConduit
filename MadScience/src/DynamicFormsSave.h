#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

// Reads which created (0xFF) form ids a save file (.sfs) keeps and which of
// them something else in the save still refers to. Pure file work: safe on a
// worker thread, touches no game state.
//
// Format (Starfield 1.16.244, see tools/re/sfs_created_refs.py):
//   BCPS container of zlib streams -> "SFS_SAVEGAME" body.
//   Change-form record: u8 hdr, RefID[3] own id, [u32 flags], [vint refCount],
//   [vint u16Count], [vint dataLen], RefID[refCount] (every form the body
//   reads), u16s, body. RefID top 2 bits: 2 = created 0xFF id (22 bits).
//   FormIDMap block at the end: every created id the save keeps, as runs.
namespace SFCF::DynamicForms::SaveScan
{
	struct Result
	{
		bool        ok{ false };
		std::string why;

		std::uint32_t dataLoadHigh{ 0 };  // allocator "hi" at save time: ids above it were made at runtime
		std::size_t   changeForms{ 0 };

		// Every created id the save keeps (FormIDMap), ascending.
		std::vector<std::uint32_t> listed;
		// Created ids with their own change record -> the record's change flags.
		std::unordered_map<std::uint32_t, std::uint32_t> own;
		// Created ids read by a change record of ANOTHER form.
		std::unordered_set<std::uint32_t> referenced;
		// Listed ids whose 3-byte RefID pattern occurs in the undecoded global
		// data. May be a chance match: treated as "referenced" to stay safe.
		std::unordered_set<std::uint32_t> maybeReferenced;

		[[nodiscard]] bool Referenced(std::uint32_t a_id) const
		{
			return referenced.contains(a_id) || maybeReferenced.contains(a_id);
		}
	};

	[[nodiscard]] Result Scan(const std::filesystem::path& a_file);

	// Identity of a save file: its size and the CRC-32 of its bytes. Used to
	// tie a sidecar to the exact save it was written for.
	struct Stamp
	{
		bool          ok{ false };
		std::uint64_t size{ 0 };
		std::uint32_t crc{ 0 };

		[[nodiscard]] bool operator==(const Stamp&) const = default;
	};
	[[nodiscard]] Stamp StampOf(const std::filesystem::path& a_file);
}
