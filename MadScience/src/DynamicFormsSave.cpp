#include "DynamicFormsSave.h"

#include <zlib.h>

#include <algorithm>
#include <cstring>
#include <format>
#include <fstream>
#include <iterator>
#include <stdexcept>

namespace SFCF::DynamicForms::SaveScan
{
	namespace
	{
		using Bytes = std::vector<std::uint8_t>;

		template <class T>
		[[nodiscard]] T Read(const Bytes& a_d, std::size_t a_off)
		{
			if (a_off + sizeof(T) > a_d.size()) {
				throw std::runtime_error(std::format("read past the end at {:#x}", a_off));
			}
			T v;
			std::memcpy(&v, a_d.data() + a_off, sizeof(T));
			return v;
		}

		[[nodiscard]] Bytes ReadFile(const std::filesystem::path& a_file)
		{
			std::ifstream in{ a_file, std::ios::binary };
			if (!in) {
				throw std::runtime_error("cannot open the file");
			}
			return Bytes{ std::istreambuf_iterator<char>{ in }, std::istreambuf_iterator<char>{} };
		}

		// BCPS: "BCPS" u32 version, u64 table, u64, u64 dataStart, u64 size,
		// then zlib streams (with padding between them) from dataStart on.
		[[nodiscard]] Bytes Decompress(const Bytes& a_raw)
		{
			if (a_raw.size() < 40 || std::memcmp(a_raw.data(), "BCPS", 4) != 0) {
				throw std::runtime_error("not a BCPS save");
			}
			const auto start = Read<std::uint64_t>(a_raw, 24);
			const auto size = Read<std::uint64_t>(a_raw, 32);
			if (start > a_raw.size() || size > (std::uint64_t{ 1 } << 32)) {
				throw std::runtime_error("bad BCPS header");
			}
			Bytes       out(static_cast<std::size_t>(size));
			std::size_t have = 0;
			std::size_t off = static_cast<std::size_t>(start);
			while (off + 1 < a_raw.size() && have < out.size()) {
				const auto b1 = a_raw[off + 1];
				if (a_raw[off] != 0x78 || (b1 != 0x01 && b1 != 0x5E && b1 != 0x9C && b1 != 0xDA)) {
					++off;
					continue;
				}
				z_stream z{};
				if (::inflateInit(&z) != Z_OK) {
					throw std::runtime_error("inflateInit failed");
				}
				z.next_in = const_cast<Bytef*>(a_raw.data() + off);
				z.avail_in = static_cast<uInt>(std::min<std::size_t>(a_raw.size() - off, 0x7FFFFFFF));
				z.next_out = out.data() + have;
				z.avail_out = static_cast<uInt>(std::min<std::size_t>(out.size() - have, 0x7FFFFFFF));
				const int rc = ::inflate(&z, Z_FINISH);
				const auto used = static_cast<std::size_t>(z.total_in);
				const auto made = static_cast<std::size_t>(z.total_out);
				::inflateEnd(&z);
				if (rc != Z_STREAM_END) {
					if (rc == Z_BUF_ERROR && have + made == out.size()) {
						have += made;  // output full: done
						break;
					}
					++off;  // a chance 0x78 in padding
					continue;
				}
				have += made;
				off += used;
			}
			if (have != out.size()) {
				throw std::runtime_error(std::format("decompressed {} of {} bytes", have, out.size()));
			}
			return out;
		}

		struct Cursor
		{
			const Bytes& d;
			std::size_t  o;

			[[nodiscard]] std::uint32_t VInt()
			{
				const auto b = Read<std::uint8_t>(d, o);
				switch (b & 3) {
				case 0:
					o += 1;
					return b >> 2;
				case 1:
					o += 2;
					return Read<std::uint16_t>(d, o - 2) >> 2;
				case 2:
					o += 4;
					return Read<std::uint32_t>(d, o - 4) >> 2;
				default:
					throw std::runtime_error(std::format("vint size code 3 at {:#x}", o));
				}
			}
		};

		// 0 unless the RefID is a created one: type 2 (FF000000..FF3FFFFF) or,
		// with CreatedIdSpace's extended range, type 3 (FF400000..FF7FFFFF).
		// Both have bit 23 of the 3-byte value set.
		[[nodiscard]] std::uint32_t CreatedID(const std::uint8_t* a_ref)
		{
			if ((a_ref[0] & 0x80) == 0) {
				return 0;
			}
			return 0xFF000000u | (static_cast<std::uint32_t>(a_ref[0] & 0x7F) << 16) |
			       (static_cast<std::uint32_t>(a_ref[1]) << 8) | a_ref[2];
		}

		void Parse(const Bytes& d, Result& r)
		{
			if (d.size() < 16 || std::memcmp(d.data(), "SFS_SAVEGAME", 12) != 0) {
				throw std::runtime_error("no SFS_SAVEGAME header");
			}
			std::size_t o = 16 + Read<std::uint32_t>(d, 12);
			o += 1;  // form version
			for (int i = 0; i < 2; ++i) {
				o += 2 + Read<std::uint16_t>(d, o);
			}
			o += 4 + Read<std::uint32_t>(d, o);  // plugin info
			// FileLocationTable, 25 x u32.
			const auto fidArr = Read<std::uint32_t>(d, o + 0);
			const auto unk3 = Read<std::uint32_t>(d, o + 4);
			const auto gdt1 = Read<std::uint32_t>(d, o + 8);
			const auto gdt2 = Read<std::uint32_t>(d, o + 12);
			const auto cf = Read<std::uint32_t>(d, o + 16);
			const auto gdt3 = Read<std::uint32_t>(d, o + 20);
			const auto ncf = Read<std::uint32_t>(d, o + 36);
			if (gdt1 != o + 100) {
				throw std::runtime_error("location table does not match this layout");
			}

			// Change forms.
			Cursor c{ d, cf };
			for (std::uint32_t i = 0; i < ncf; ++i) {
				const auto h = Read<std::uint8_t>(d, c.o);
				if (h & ~0x3A) {
					throw std::runtime_error(std::format("unknown change-form header {:#04x} at {:#x}", h, c.o));
				}
				c.o += 1;
				if (c.o + 3 > d.size()) {
					throw std::runtime_error("change form past the end");
				}
				const auto owner = CreatedID(d.data() + c.o);
				c.o += 3;
				std::uint32_t flags = 0;
				if (h & 0x02) {
					flags = Read<std::uint32_t>(d, c.o);
					c.o += 4;
				}
				const std::uint32_t nref = (h & 0x08) ? c.VInt() : 0;
				const std::uint32_t nu16 = (h & 0x10) ? c.VInt() : 0;
				const std::uint32_t len = (h & 0x20) ? c.VInt() : 0;
				const std::size_t   end = c.o + std::size_t{ 3 } * nref + std::size_t{ 2 } * nu16 + len;
				if (end > d.size()) {
					throw std::runtime_error("change form body past the end");
				}
				if (owner) {
					r.own[owner] = flags;
				}
				for (std::uint32_t j = 0; j < nref; ++j) {
					const auto id = CreatedID(d.data() + c.o + std::size_t{ 3 } * j);
					if (id && id != owner) {
						r.referenced.insert(id);
					}
				}
				c.o = end;
			}
			if (c.o != gdt3) {
				throw std::runtime_error(std::format("change forms end at {:#x}, expected {:#x}", c.o, gdt3));
			}
			r.changeForms = ncf;

			// FormIDMap id runs at the very end: u32 runs, runs x (start, length).
			std::size_t runs = 0;
			while (d.size() >= 8 * (runs + 1) + 4 && (Read<std::uint32_t>(d, d.size() - 8 * (runs + 1)) >> 24) == 0xFF) {
				++runs;
			}
			const std::size_t runsAt = d.size() - 8 * runs;
			if (runs == 0 || Read<std::uint32_t>(d, runsAt - 4) != runs) {
				throw std::runtime_error("FormIDMap id runs not found");
			}
			std::uint64_t total = 0;
			for (std::size_t j = 0; j < runs; ++j) {
				total += Read<std::uint32_t>(d, runsAt + 8 * j + 4);
			}
			if (total > 0x400000) {
				throw std::runtime_error("FormIDMap lists more ids than exist");
			}
			r.listed.reserve(static_cast<std::size_t>(total));
			for (std::size_t j = 0; j < runs; ++j) {
				const auto first = Read<std::uint32_t>(d, runsAt + 8 * j);
				const auto n = Read<std::uint32_t>(d, runsAt + 8 * j + 4);
				for (std::uint32_t k = 0; k < n; ++k) {
					r.listed.push_back(first + k);
				}
			}
			std::ranges::sort(r.listed);
			// Block header "u32 lo, u32 hi, u32 n" sits before the three key
			// columns (each u32 len, u32 n, n x u32) and the runs blob.
			const std::size_t idsBlob = runsAt - 8;  // u32 len, u32 runs
			const std::size_t header = idsBlob - 3 * (8 + 4 * static_cast<std::size_t>(total)) - 12;
			if (header < d.size() && Read<std::uint32_t>(d, header + 8) == total &&
				(Read<std::uint32_t>(d, header) >> 24) == 0xFF && (Read<std::uint32_t>(d, header + 4) >> 24) == 0xFF) {
				r.dataLoadHigh = Read<std::uint32_t>(d, header + 4);
			} else {
				throw std::runtime_error("FormIDMap header not found");
			}

			// Undecoded global data. Any 3 bytes that read as the RefID of a
			// listed id count as a possible reference, except in global data 1:
			// that block is mostly the stored data of the created forms
			// themselves, keyed by their own id (BSComponentDB2 dump, type 6),
			// so an id shows up there without anything referring to it. Only
			// its runs of "created RefID + plugin RefID" pairs are taken: a
			// cloned worldspace's table of clone -> source form.
			const std::unordered_set<std::uint32_t> listedSet(r.listed.begin(), r.listed.end());
			const auto scan = [&](std::size_t a_lo, std::size_t a_hi) {
				a_hi = std::min(a_hi, d.size());
				for (std::size_t p = a_lo; p + 3 <= a_hi; ++p) {
					if ((d[p] & 0x80) != 0) {
						if (const auto id = CreatedID(d.data() + p); listedSet.contains(id)) {
							r.maybeReferenced.insert(id);
						}
					}
				}
			};
			const auto pairRuns = [&](std::size_t a_lo, std::size_t a_hi) {
				a_hi = std::min(a_hi, d.size());
				const auto isPair = [&](std::size_t p) {
					return p + 6 <= a_hi && (d[p] & 0x80) != 0 && (d[p + 3] & 0x80) == 0 && listedSet.contains(CreatedID(d.data() + p));
				};
				for (std::size_t p = a_lo; p + 6 <= a_hi;) {
					std::size_t n = 0;
					while (isPair(p + 6 * n)) {
						++n;
					}
					if (n >= 3) {
						for (std::size_t k = 0; k < n; ++k) {
							r.maybeReferenced.insert(CreatedID(d.data() + p + 6 * k));
						}
						p += 6 * n;
					} else {
						++p;
					}
				}
			};
			pairRuns(gdt1, gdt2);  // global data 1: clone tables only
			scan(gdt2, cf);        // global data 2
			scan(gdt3, fidArr);    // global data 3 (process lists, scripts)
			scan(unk3, header);    // trailing tables before the FormIDMap
		}
	}

	Stamp StampOf(const std::filesystem::path& a_file)
	{
		Stamp         s;
		std::ifstream in(a_file, std::ios::binary);
		if (!in) {
			return s;
		}
		std::vector<char> buf(1 << 16);
		uLong             crc = crc32(0L, Z_NULL, 0);
		while (in) {
			in.read(buf.data(), static_cast<std::streamsize>(buf.size()));
			const auto n = in.gcount();
			if (n <= 0) {
				break;
			}
			crc = crc32(crc, reinterpret_cast<const Bytef*>(buf.data()), static_cast<uInt>(n));
			s.size += static_cast<std::uint64_t>(n);
		}
		s.crc = static_cast<std::uint32_t>(crc);
		s.ok = s.size > 0 && !in.bad();
		return s;
	}

	Result Scan(const std::filesystem::path& a_file)
	{
		Result r;
		try {
			const auto body = Decompress(ReadFile(a_file));
			Parse(body, r);
			r.ok = true;
		} catch (const std::exception& e) {
			r = {};
			r.why = e.what();
		}
		return r;
	}
}
