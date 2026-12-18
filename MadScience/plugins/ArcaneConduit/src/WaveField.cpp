#include "WaveField.h"

#include "Essence.h"
#include "FrameBudget.h"
#include "SurfaceFlow.h"
#include "Wetness.h"

#include "EmitQueue.h"
#include "MaterialCatalog.h"

#include "Util/Ini.h"
#include "Util/Jobs.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"

#include "REX/LOG.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

namespace ARC::WaveField
{
	namespace
	{
		constexpr int   kMaxDim = 48;
		constexpr int   kMaxFoam = 16;
		constexpr int   kMaxIngest = 12;

		struct Cell
		{
			float h{ 0 };
			float hv{ 0 };
			float vx{ 0 };
			float vy{ 0 };
			float depth{ 1 };
		};

		struct Grain
		{
			std::uint32_t mat{ 0 };
			float         density{ 0 };
			bool          gas{ false };
			std::uint8_t  life{ 0 };
		};

		struct Foam
		{
			float x{ 0 };
			float y{ 0 };
			float z{ 0 };
			float slope{ 0 };
		};

		struct IngestCmd
		{
			float         x{ 0 };
			float         y{ 0 };
			std::uint32_t mat{ 0 };
			float         density{ 1 };
			bool          gas{ false };
			int           count{ 1 };
		};

		struct Snapshot
		{
			std::uint64_t          serial{ 0 };
			int                    dim{ 32 };
			float                  cx{ 0 };
			float                  cy{ 0 };
			float                  planeZ{ 0 };
			float                  radius{ 420.0f };
			float                  cell{ 1 };
			float                  dt{ 0.016f };
			float                  time{ 0 };
			float                  px{ 0 };
			float                  py{ 0 };
			float                  pz{ 0 };
			float                  pvx{ 0 };
			float                  pvy{ 0 };
			float                  pvz{ 0 };
			bool                   immersed{ false };
			bool                   invert{ false };
			bool                   grains{ true };
			float                  waveSpeed{ 12.0f };
			float                  waveAmp{ 18.0f };
			float                  undertow{ 0.55f };
			float                  suction{ 8.0f };
			float                  breakSlope{ 0.32f };
			float                  damp{ 0.18f };
			float                  couple{ 0.65f };
			std::uint32_t          waterMat{ 0 };
			float                  waterDensity{ 1.0f };
			std::vector<Cell>      grid;
			std::vector<Grain>     sand;
			std::vector<IngestCmd> ingest;
		};

		struct TickResult
		{
			std::uint64_t      serial{ 0 };
			std::vector<Cell>  grid;
			std::vector<Grain> sand;
			std::vector<Foam>  foam;
			float              sampleH{ 0 };
			float              sampleVx{ 0 };
			float              sampleVy{ 0 };
			std::uint32_t      sampleMat{ 0 };
			bool               immersed{ false };
		};

		bool          g_enabled{ true };
		bool          g_grains{ true };
		int           g_dim{ 32 };
		float         g_waveSpeed{ 12.0f };
		float         g_waveAmp{ 18.0f };
		float         g_undertow{ 0.55f };
		float         g_suction{ 8.0f };
		float         g_breakSlope{ 0.32f };
		float         g_damp{ 0.18f };
		float         g_couple{ 0.65f };
		float         g_bobScale{ 1.0f };
		float         g_flowScale{ 1.0f };
		std::uint32_t g_foamCount{ 4 };

		float         g_cx{ 0 };
		float         g_cy{ 0 };
		float         g_planeZ{ 0 };
		float         g_radius{ 0 };
		float         g_depth{ 220.0f };
		std::uint32_t g_material{ 0 };
		float         g_waterDensity{ 1.0f };
		bool          g_invert{ false };
		bool          g_bound{ false };

		float g_time{ 0 };
		float g_statClock{ 0 };
		float g_lastPx{ 0 };
		float g_lastPy{ 0 };
		float g_lastPz{ 0 };
		bool  g_haveLast{ false };

		float         g_sampleH{ 0 };
		float         g_sampleVx{ 0 };
		float         g_sampleVy{ 0 };
		std::uint32_t g_sampleMat{ 0 };

		std::vector<Cell>          g_grid;
		std::vector<Grain>         g_sand;
		std::vector<IngestCmd>     g_ingest;
		std::vector<Foam>          g_crests;
		std::atomic<std::uint64_t> g_serial{ 1 };
		SFCF::Jobs::Pending g_pendingJob;
		float                      g_accum{ 0 };

		[[nodiscard]] int Idx(int a_x, int a_y, int a_dim) noexcept
		{
			return a_y * a_dim + a_x;
		}

		[[nodiscard]] std::uint32_t Mix3(int a_x, int a_y, std::uint64_t a_t) noexcept
		{
			auto n = static_cast<std::uint32_t>(a_x) * 374761393u +
			         static_cast<std::uint32_t>(a_y) * 668265263u +
			         static_cast<std::uint32_t>(a_t) * 1274126177u;
			n ^= n >> 13;
			n *= 1274126177u;
			return n;
		}

		[[nodiscard]] Cell SampleBilinear(const std::vector<Cell>& a_grid, int a_dim, float a_fx, float a_fy)
		{
			Cell out;
			if (a_dim < 2 || a_grid.size() != static_cast<std::size_t>(a_dim * a_dim)) {
				return out;
			}
			const float x = std::clamp(a_fx, 0.0f, static_cast<float>(a_dim - 1) - 0.001f);
			const float y = std::clamp(a_fy, 0.0f, static_cast<float>(a_dim - 1) - 0.001f);
			const int   x0 = static_cast<int>(x);
			const int   y0 = static_cast<int>(y);
			const int   x1 = std::min(a_dim - 1, x0 + 1);
			const int   y1 = std::min(a_dim - 1, y0 + 1);
			const float tx = x - static_cast<float>(x0);
			const float ty = y - static_cast<float>(y0);
			const auto& a = a_grid[static_cast<std::size_t>(Idx(x0, y0, a_dim))];
			const auto& b = a_grid[static_cast<std::size_t>(Idx(x1, y0, a_dim))];
			const auto& c = a_grid[static_cast<std::size_t>(Idx(x0, y1, a_dim))];
			const auto& d = a_grid[static_cast<std::size_t>(Idx(x1, y1, a_dim))];
			const auto  mix = [&](float a0, float a1, float a2, float a3) {
				const float u = a0 + (a1 - a0) * tx;
				const float v = a2 + (a3 - a2) * tx;
				return u + (v - u) * ty;
			};
			out.h = mix(a.h, b.h, c.h, d.h);
			out.hv = mix(a.hv, b.hv, c.hv, d.hv);
			out.vx = mix(a.vx, b.vx, c.vx, d.vx);
			out.vy = mix(a.vy, b.vy, c.vy, d.vy);
			out.depth = mix(a.depth, b.depth, c.depth, d.depth);
			return out;
		}

		void RebuildDepth(std::vector<Cell>& a_grid, int a_dim)
		{
			const float inv = 1.0f / std::max(1.0f, static_cast<float>(a_dim - 1));
			for (int y = 0; y < a_dim; ++y) {
				for (int x = 0; x < a_dim; ++x) {
					const float u = (static_cast<float>(x) * inv - 0.5f) * 2.0f;
					const float v = (static_cast<float>(y) * inv - 0.5f) * 2.0f;
					const float r = std::sqrt(u * u + v * v);
					auto&       cell = a_grid[static_cast<std::size_t>(Idx(x, y, a_dim))];
					cell.depth = std::clamp(1.0f - r, 0.04f, 1.0f);
				}
			}
		}

		void FillBasin(std::vector<Grain>& a_sand, const std::vector<Cell>& a_grid, int a_dim, std::uint32_t a_mat, float a_density)
		{
			a_sand.assign(static_cast<std::size_t>(a_dim * a_dim), Grain{});
			if (a_mat == 0) {
				return;
			}
			for (int i = 0; i < a_dim * a_dim; ++i) {
				if (a_grid[static_cast<std::size_t>(i)].depth > 0.28f) {
					a_sand[static_cast<std::size_t>(i)].mat = a_mat;
					a_sand[static_cast<std::size_t>(i)].density = a_density;
				}
			}
		}

		[[nodiscard]] float Potential(const Cell& a_c, const Grain& a_g) noexcept
		{
			// Liquids drain into deep water and off the crest. Gases climb.
			const float phi = -a_c.depth * 40.0f + a_c.h;
			return a_g.gas ? -phi : phi;
		}

		void PlantIngest(std::vector<Grain>& a_sand, int a_dim, float a_cx, float a_cy, float a_radius, const IngestCmd& a_cmd)
		{
			if (a_dim < 2 || a_cmd.mat == 0 || a_cmd.count <= 0) {
				return;
			}
			const float cell = (2.0f * a_radius) / std::max(1.0f, static_cast<float>(a_dim - 1));
			const int   ox = static_cast<int>(std::floor((a_cmd.x - a_cx + a_radius) / cell));
			const int   oy = static_cast<int>(std::floor((a_cmd.y - a_cy + a_radius) / cell));
			int         left = a_cmd.count;
			for (int r = 0; r < 6 && left > 0; ++r) {
				for (int dy = -r; dy <= r && left > 0; ++dy) {
					for (int dx = -r; dx <= r && left > 0; ++dx) {
						const int x = ox + dx;
						const int y = oy + dy;
						if (x < 1 || y < 1 || x >= a_dim - 1 || y >= a_dim - 1) {
							continue;
						}
						const auto i = static_cast<std::size_t>(Idx(x, y, a_dim));
						auto&      g = a_sand[i];
						if (g.mat != 0 && g.density >= a_cmd.density) {
							continue;
						}
						g.mat = a_cmd.mat;
						g.density = a_cmd.density;
						g.gas = a_cmd.gas;
						g.life = a_cmd.gas ? 10 : 0;
						--left;
					}
				}
			}
		}

		void StepGrains(const Snapshot& a_snap, std::vector<Cell>& a_grid, std::vector<Grain>& a_sand, std::vector<Foam>& a_foam)
		{
			const int dim = a_snap.dim;
			if (!a_snap.grains || dim < 4) {
				return;
			}
			const auto n = static_cast<std::size_t>(dim * dim);
			if (a_sand.size() != n || a_grid.size() != n) {
				a_sand.assign(n, Grain{});
				return;
			}

			for (const auto& cmd : a_snap.ingest) {
				PlantIngest(a_sand, dim, a_snap.cx, a_snap.cy, a_snap.radius, cmd);
			}

			// Noita dirty 8×8 tiles. A still basin (uniform water, no ingest,
			// no foam, no flow) costs nothing; only active grains and a
			// one-tile halo run the CA. 32² is already one job, so a 4-pass
			// checkerboard would only add barriers.
			constexpr int kTile = 8;
			const int     tilesX = (dim + kTile - 1) / kTile;
			const int     tilesN = tilesX * tilesX;
			std::uint8_t  dirty[64]{};
			if (tilesN > 64) {
				return;
			}
			auto mark = [&](int a_x, int a_y) {
				const int tx = std::clamp(a_x, 0, dim - 1) / kTile;
				const int ty = std::clamp(a_y, 0, dim - 1) / kTile;
				for (int dy = -1; dy <= 1; ++dy) {
					for (int dx = -1; dx <= 1; ++dx) {
						const int nx = tx + dx;
						const int ny = ty + dy;
						if (nx < 0 || ny < 0 || nx >= tilesX || ny >= tilesX) {
							continue;
						}
						dirty[ny * tilesX + nx] = 1;
					}
				}
			};
			auto tileLive = [&](int a_x, int a_y) -> bool {
				const int tx = a_x / kTile;
				const int ty = a_y / kTile;
				return dirty[ty * tilesX + tx] != 0;
			};

			bool any = !a_snap.ingest.empty();
			if (any) {
				for (const auto& cmd : a_snap.ingest) {
					const float cell = (2.0f * a_snap.radius) / std::max(1.0f, static_cast<float>(dim - 1));
					mark(
						static_cast<int>(std::floor((cmd.x - a_snap.cx + a_snap.radius) / cell)),
						static_cast<int>(std::floor((cmd.y - a_snap.cy + a_snap.radius) / cell)));
				}
			}
			for (int y = 1; y < dim - 1; ++y) {
				for (int x = 1; x < dim - 1; ++x) {
					const auto i = static_cast<std::size_t>(Idx(x, y, dim));
					const auto& g = a_sand[i];
					if (g.mat == 0) {
						continue;
					}
					const auto& c = a_grid[i];
					if (g.gas || g.life > 0 ||
					    std::abs(g.density - a_snap.waterDensity) > 0.04f ||
					    std::abs(c.vx) > 14.0f || std::abs(c.vy) > 14.0f ||
					    c.depth < 0.10f) {
						mark(x, y);
						any = true;
					}
				}
			}
			if (!any) {
				return;
			}

			auto atG = [&](int x, int y) -> Grain& {
				return a_sand[static_cast<std::size_t>(Idx(std::clamp(x, 0, dim - 1), std::clamp(y, 0, dim - 1), dim))];
			};
			auto atC = [&](int x, int y) -> Cell& {
				return a_grid[static_cast<std::size_t>(Idx(std::clamp(x, 0, dim - 1), std::clamp(y, 0, dim - 1), dim))];
			};

			// Advect one cell along V — the heightfield drives the CA.
			for (int y = 1; y < dim - 1; ++y) {
				for (int x = 1; x < dim - 1; ++x) {
					if (!tileLive(x, y)) {
						continue;
					}
					auto& g = atG(x, y);
					if (g.mat == 0) {
						continue;
					}
					const auto& c = atC(x, y);
					const int   sx = c.vx > 14.0f ? 1 : (c.vx < -14.0f ? -1 : 0);
					const int   sy = c.vy > 14.0f ? 1 : (c.vy < -14.0f ? -1 : 0);
					if (sx == 0 && sy == 0) {
						continue;
					}
					auto& dst = atG(x + sx, y + sy);
					if (dst.mat == 0) {
						dst = g;
						g = {};
					}
				}
			}

			struct Site
			{
				int   i;
				float phi;
			};
			std::vector<Site> order;
			order.reserve(n / 2);
			for (int y = 1; y < dim - 1; ++y) {
				for (int x = 1; x < dim - 1; ++x) {
					if (!tileLive(x, y)) {
						continue;
					}
					const int i = Idx(x, y, dim);
					if (a_sand[static_cast<std::size_t>(i)].mat == 0) {
						continue;
					}
					order.push_back(Site{ i, Potential(a_grid[static_cast<std::size_t>(i)], a_sand[static_cast<std::size_t>(i)]) });
				}
			}
			// Deep / downhill first — Noita's bottom-to-top on this plane.
			std::sort(order.begin(), order.end(), [](const Site& a, const Site& b) {
				return a.phi < b.phi;
			});

			std::vector<std::uint8_t> moved(n, 0);
			constexpr int kOff[8][2] = {
				{ 0, -1 }, { 0, 1 }, { -1, 0 }, { 1, 0 },
				{ -1, -1 }, { 1, -1 }, { -1, 1 }, { 1, 1 }
			};

			for (const auto& site : order) {
				if (moved[static_cast<std::size_t>(site.i)]) {
					continue;
				}
				const int x = site.i % dim;
				const int y = site.i / dim;
				auto&     g = a_sand[static_cast<std::size_t>(site.i)];
				if (g.mat == 0) {
					continue;
				}

				auto& cell = a_grid[static_cast<std::size_t>(site.i)];
				if (!g.gas && cell.depth < 0.10f) {
					g.gas = true;
					g.density = 0.05f;
					g.life = 8;
				}
				if (g.gas && g.life > 0) {
					--g.life;
					if (g.life == 0) {
						if (a_foam.size() < kMaxFoam) {
							const float wx = (static_cast<float>(x) / static_cast<float>(dim - 1) - 0.5f) * 2.0f;
							const float wy = (static_cast<float>(y) / static_cast<float>(dim - 1) - 0.5f) * 2.0f;
							Foam foam;
							foam.x = a_snap.cx + wx * a_snap.radius;
							foam.y = a_snap.cy + wy * a_snap.radius;
							foam.z = a_snap.planeZ + (a_snap.invert ? -cell.h : cell.h);
							foam.slope = 0.4f;
							a_foam.push_back(foam);
						}
						g = {};
						continue;
					}
				}

				struct Nbh
				{
					int   nx;
					int   ny;
					float phi;
				};
				Nbh nb[8];
				int nbN = 0;
				for (const auto& o : kOff) {
					const int nx = x + o[0];
					const int ny = y + o[1];
					if (nx < 1 || ny < 1 || nx >= dim - 1 || ny >= dim - 1) {
						continue;
					}
					const int ni = Idx(nx, ny, dim);
					nb[nbN++] = Nbh{ nx, ny, Potential(a_grid[static_cast<std::size_t>(ni)], g) };
				}
				if (nbN == 0) {
					continue;
				}
				std::sort(nb, nb + nbN, [](const Nbh& a, const Nbh& b) {
					return a.phi < b.phi;
				});
				if ((Mix3(x, y, a_snap.serial) & 1u) != 0 && nbN >= 2) {
					std::swap(nb[std::min(1, nbN - 1)], nb[std::min(2, nbN - 1)]);
				}

				bool did = false;
				for (int k = 0; k < nbN; ++k) {
					const auto& cand = nb[k];
					if (cand.phi >= site.phi && k >= 2) {
						break;
					}
					auto& dst = atG(cand.nx, cand.ny);
					const int di = Idx(cand.nx, cand.ny, dim);
					if (moved[static_cast<std::size_t>(di)]) {
						continue;
					}
					if (dst.mat == 0) {
						dst = g;
						g = {};
						moved[static_cast<std::size_t>(di)] = 1;
						did = true;
						break;
					}
					if (!g.gas && !dst.gas && g.density > dst.density + 0.04f) {
						std::swap(g, dst);
						moved[static_cast<std::size_t>(di)] = 1;
						did = true;
						break;
					}
				}

				if (!did) {
					// Blocked downhill: spread sideways. Many grains doing this
					// at once is the undertow / backflow the player actually sees.
					const auto& side = nb[std::min(nbN - 1, 3)];
					cell.vx += static_cast<float>(side.nx - x) * 10.0f;
					cell.vy += static_cast<float>(side.ny - y) * 10.0f;
					auto& dst = atG(side.nx, side.ny);
					const int di = Idx(side.nx, side.ny, dim);
					if (dst.mat == 0 && !moved[static_cast<std::size_t>(di)]) {
						dst = g;
						g = {};
						moved[static_cast<std::size_t>(di)] = 1;
					}
				}
				moved[static_cast<std::size_t>(site.i)] = 1;
			}

			for (int i = 0; i < dim * dim; ++i) {
				if (a_sand[static_cast<std::size_t>(i)].mat == 0) {
					continue;
				}
				const int x = i % dim;
				const int y = i / dim;
				if (!tileLive(x, y)) {
					continue;
				}
				a_grid[static_cast<std::size_t>(i)].h += 0.28f;
			}
		}

		[[nodiscard]] Snapshot MakeSnapshot(float a_seconds)
		{
			Snapshot snap;
			snap.serial = g_serial.load(std::memory_order_relaxed);
			snap.dim = g_dim;
			snap.cx = g_cx;
			snap.cy = g_cy;
			snap.planeZ = g_planeZ;
			snap.radius = g_radius;
			snap.cell = (2.0f * g_radius) / std::max(1.0f, static_cast<float>(g_dim - 1));
			snap.dt = std::clamp(a_seconds, 1.0f / 240.0f, 1.0f / 20.0f);
			snap.time = g_time;
			snap.invert = g_invert;
			snap.grains = g_grains && FrameBudget::GrainsEnabled();
			snap.waveSpeed = g_waveSpeed;
			snap.waveAmp = g_waveAmp;
			snap.undertow = g_undertow;
			snap.suction = g_suction;
			snap.breakSlope = g_breakSlope;
			snap.damp = g_damp;
			snap.couple = g_couple;
			snap.waterMat = g_material;
			snap.waterDensity = g_waterDensity;
			snap.grid = g_grid;
			snap.sand = g_sand;
			snap.ingest = std::move(g_ingest);
			g_ingest.clear();
			if (auto* player = Essence::PlayerActor()) {
				const auto pos = player->GetPosition();
				snap.px = pos.x;
				snap.py = pos.y;
				snap.pz = pos.z;
				if (g_haveLast) {
					const float idt = 1.0f / snap.dt;
					snap.pvx = (pos.x - g_lastPx) * idt;
					snap.pvy = (pos.y - g_lastPy) * idt;
					snap.pvz = (pos.z - g_lastPz) * idt;
				}
				g_lastPx = pos.x;
				g_lastPy = pos.y;
				g_lastPz = pos.z;
				g_haveLast = true;
				const float dx = pos.x - g_cx;
				const float dy = pos.y - g_cy;
				snap.immersed = dx * dx + dy * dy <= g_radius * g_radius;
			}
			return snap;
		}

		[[nodiscard]] TickResult Simulate(const Snapshot& a_snap)
		{
			TickResult out;
			out.serial = a_snap.serial;
			out.immersed = a_snap.immersed;
			out.grid = a_snap.grid;
			out.sand = a_snap.sand;
			const int   dim = a_snap.dim;
			const float dt = a_snap.dt;
			const float dx = std::max(8.0f, a_snap.cell);
			if (dim < 4 || out.grid.size() != static_cast<std::size_t>(dim * dim)) {
				return out;
			}

			const float windAng = a_snap.time * 0.11f;
			const float windX = std::cos(windAng);
			const float windY = std::sin(windAng);
			const float kWave = 0.014f;
			const float omega = 1.55f;

			auto at = [&](int x, int y) -> Cell& {
				return out.grid[static_cast<std::size_t>(Idx(std::clamp(x, 0, dim - 1), std::clamp(y, 0, dim - 1), dim))];
			};

			std::vector<Cell> next = out.grid;
			const int         px = static_cast<int>(std::floor((a_snap.px - a_snap.cx + a_snap.radius) / dx));
			const int         py = static_cast<int>(std::floor((a_snap.py - a_snap.cy + a_snap.radius) / dx));

			for (const auto& cmd : a_snap.ingest) {
				if (cmd.mat != 0 || cmd.count <= 0) {
					continue;
				}
				const int ox = static_cast<int>(std::floor((cmd.x - a_snap.cx + a_snap.radius) / dx));
				const int oy = static_cast<int>(std::floor((cmd.y - a_snap.cy + a_snap.radius) / dx));
				const float bump = std::clamp(static_cast<float>(cmd.count) * 2.4f, 2.0f, 18.0f);
				for (int iy = -2; iy <= 2; ++iy) {
					for (int ix = -2; ix <= 2; ++ix) {
						const int x = ox + ix;
						const int y = oy + iy;
						if (x < 1 || y < 1 || x >= dim - 1 || y >= dim - 1) {
							continue;
						}
						const float fall = 1.0f - (0.22f * static_cast<float>(std::abs(ix) + std::abs(iy)));
						if (fall <= 0.0f) {
							continue;
						}
						auto& cell = at(x, y);
						cell.h += bump * fall;
						cell.hv += bump * 0.35f * fall;
					}
				}
			}

			for (int y = 1; y < dim - 1; ++y) {
				for (int x = 1; x < dim - 1; ++x) {
					const auto& c = at(x, y);
					const auto& l = at(x - 1, y);
					const auto& r = at(x + 1, y);
					const auto& d = at(x, y - 1);
					const auto& u = at(x, y + 1);

					const float lap = (l.h + r.h + d.h + u.h - 4.0f * c.h) / (dx * dx);
					const float div = ((r.vx - l.vx) + (u.vy - d.vy)) / (2.0f * dx);
					const float c2 = a_snap.waveSpeed * a_snap.waveSpeed * std::max(0.08f, c.depth);

					const float wx = (static_cast<float>(x) / static_cast<float>(dim - 1) - 0.5f) * 2.0f;
					const float wy = (static_cast<float>(y) / static_cast<float>(dim - 1) - 0.5f) * 2.0f;
					const float worldX = a_snap.cx + wx * a_snap.radius;
					const float worldY = a_snap.cy + wy * a_snap.radius;
					const float phase = kWave * (worldX * windX + worldY * windY) - omega * a_snap.time;
					const float gerst = a_snap.waveAmp * (1.35f - c.depth) * std::sin(phase);

					float hv = c.hv + dt * (c2 * lap - a_snap.damp * c.hv);
					float h = c.h + dt * hv + dt * a_snap.couple * div + gerst * dt * 0.85f;

					float       toDeepX = -wx;
					float       toDeepY = -wy;
					const float radial = std::sqrt(wx * wx + wy * wy);
					if (radial > 0.001f) {
						toDeepX /= radial;
						toDeepY /= radial;
					}
					const float shallow = 1.0f - c.depth;
					float       vx = c.vx;
					float       vy = c.vy;
					vx += dt * toDeepX * a_snap.suction * shallow;
					vy += dt * toDeepY * a_snap.suction * shallow;
					const float crest = std::max(0.0f, h);
					vx += dt * windX * crest * 0.22f;
					vy += dt * windY * crest * 0.22f;
					vx *= (1.0f - std::min(0.85f, a_snap.damp * dt * 4.0f));
					vy *= (1.0f - std::min(0.85f, a_snap.damp * dt * 4.0f));

					if (x == px && y == py) {
						h -= std::clamp(a_snap.pvz, -80.0f, 80.0f) * 0.04f;
						vx += a_snap.pvx * 0.12f;
						vy += a_snap.pvy * 0.12f;
					}

					h = std::clamp(h, -a_snap.waveAmp * 1.6f, a_snap.waveAmp * 2.2f);
					hv = std::clamp(hv, -80.0f, 80.0f);
					vx = std::clamp(vx, -90.0f, 90.0f);
					vy = std::clamp(vy, -90.0f, 90.0f);

					auto& n = next[static_cast<std::size_t>(Idx(x, y, dim))];
					n.h = h;
					n.hv = hv;
					n.vx = vx;
					n.vy = vy;
					n.depth = c.depth;

					const float hx = (r.h - l.h) / (2.0f * dx);
					const float hy = (u.h - d.h) / (2.0f * dx);
					const float slope = std::sqrt(hx * hx + hy * hy);
					const float surfacePush = crest * 0.4f + slope;
					const float under = std::sqrt(vx * vx + vy * vy) * 0.01f;
					if (out.foam.size() < kMaxFoam &&
					    h > 3.0f && slope > a_snap.breakSlope && c.depth < 0.48f &&
					    surfacePush > under && hv > 0.0f) {
						Foam foam;
						foam.x = worldX;
						foam.y = worldY;
						foam.z = a_snap.planeZ + (a_snap.invert ? -h : h);
						foam.slope = slope;
						out.foam.push_back(foam);
						if (a_snap.grains && out.sand.size() == static_cast<std::size_t>(dim * dim)) {
							auto& grain = out.sand[static_cast<std::size_t>(Idx(x, y, dim))];
							grain.mat = a_snap.waterMat;
							grain.density = 0.05f;
							grain.gas = true;
							grain.life = 10;
						}
					}
				}
			}

			if (a_snap.immersed && px > 0 && py > 0 && px < dim - 1 && py < dim - 1) {
				constexpr int kWake[5][2] = { { 0, 0 }, { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
				for (const auto& o : kWake) {
					if (out.foam.size() >= kMaxFoam) {
						break;
					}
					const int wx = px + o[0];
					const int wy = py + o[1];
					if (wx < 1 || wy < 1 || wx >= dim - 1 || wy >= dim - 1) {
						continue;
					}
					const auto& c = next[static_cast<std::size_t>(Idx(wx, wy, dim))];
					if (std::abs(c.h) < 1.6f && std::sqrt(c.vx * c.vx + c.vy * c.vy) < 10.0f) {
						continue;
					}
					const float u = (static_cast<float>(wx) / static_cast<float>(dim - 1) - 0.5f) * 2.0f;
					const float v = (static_cast<float>(wy) / static_cast<float>(dim - 1) - 0.5f) * 2.0f;
					Foam foam;
					foam.x = a_snap.cx + u * a_snap.radius;
					foam.y = a_snap.cy + v * a_snap.radius;
					foam.z = a_snap.planeZ + (a_snap.invert ? -c.h : c.h);
					foam.slope = std::abs(c.h) * 0.05f;
					out.foam.push_back(foam);
				}
			}

			for (int i = 0; i < dim; ++i) {
				next[static_cast<std::size_t>(Idx(i, 0, dim))].h = 0;
				next[static_cast<std::size_t>(Idx(i, dim - 1, dim))].h = 0;
				next[static_cast<std::size_t>(Idx(0, i, dim))].h = 0;
				next[static_cast<std::size_t>(Idx(dim - 1, i, dim))].h = 0;
			}

			out.grid = std::move(next);
			StepGrains(a_snap, out.grid, out.sand, out.foam);

			const float fx = (a_snap.px - a_snap.cx + a_snap.radius) / dx;
			const float fy = (a_snap.py - a_snap.cy + a_snap.radius) / dx;
			const auto  s = SampleBilinear(out.grid, dim, fx, fy);
			out.sampleH = s.h;
			out.sampleVx = s.vx * a_snap.undertow;
			out.sampleVy = s.vy * a_snap.undertow;
			if (!out.sand.empty()) {
				const int ix = std::clamp(static_cast<int>(fx), 0, dim - 1);
				const int iy = std::clamp(static_cast<int>(fy), 0, dim - 1);
				out.sampleMat = out.sand[static_cast<std::size_t>(Idx(ix, iy, dim))].mat;
			}
			return out;
		}

		void ApplyResult(TickResult&& a_result, float a_seconds)
		{
			if (a_result.serial != g_serial.load(std::memory_order_acquire)) {
				return;
			}
			g_grid = std::move(a_result.grid);
			g_sand = std::move(a_result.sand);
			g_sampleH = a_result.sampleH;
			g_sampleVx = a_result.sampleVx;
			g_sampleVy = a_result.sampleVy;
			g_sampleMat = a_result.sampleMat;
			g_crests = a_result.foam;

			// Diagnostics for bot runs: one line every 5 s while bound.
			g_statClock += a_seconds;
			if (g_statClock >= 5.0f) {
				g_statClock = 0.0f;
				float maxH = 0.0f;
				float maxV = 0.0f;
				for (const auto& c : g_grid) {
					maxH = std::max(maxH, std::abs(c.h));
					maxV = std::max(maxV, std::sqrt(c.vx * c.vx + c.vy * c.vy));
				}
				std::size_t grains = 0;
				for (const auto& g : g_sand) {
					grains += g.mat != 0 ? 1u : 0u;
				}
				REX::INFO(
					"[WaveField] tick: centre ({:.1f}, {:.1f}) plane {:.2f} radius {:.1f} grid {} | max|H| {:.3f} max|V| {:.3f} crests {} grains {} immersed {} sample H {:.3f}",
					g_cx, g_cy, g_planeZ, g_radius, g_dim, maxH, maxV, a_result.foam.size(), grains,
					a_result.immersed ? 1 : 0, g_sampleH);
			}

			auto* player = Essence::PlayerActor();
			if (a_result.immersed && player && g_flowScale > 0.0f) {
				auto pos = player->GetPosition();
				pos.x += std::clamp(g_sampleVx * a_seconds * g_flowScale, -80.0f * a_seconds, 80.0f * a_seconds);
				pos.y += std::clamp(g_sampleVy * a_seconds * g_flowScale, -80.0f * a_seconds, 80.0f * a_seconds);
				player->SetPosition(pos, true);
			}
			if (a_result.immersed && player) {
				const auto mat = g_sampleMat != 0 ? g_sampleMat : g_material;
				if (mat != 0) {
					Wetness::Splash(player, mat, 0.55f * a_seconds);
				}
			}

			if (g_material == 0) {
				return;
			}
			const auto foamBudget = FrameBudget::ScaleCount(g_foamCount, 0);
			const auto foamN = std::min<std::size_t>(foamBudget, a_result.foam.size());
			if (FrameBudget::SkipCosmetic()) {
				return;
			}
			for (std::size_t i = 0; i < foamN; ++i) {
				const auto& f = a_result.foam[i];
				(void)FLP::Emit::SplashAt(f.x, f.y, f.z, g_material, 3u, 0.35f, 0.40f);
				SurfaceFlow::Stir(
					RE::NiPoint3{ f.x, f.y, f.z }, 48.0f,
					RE::NiPoint3{ 0.0f, 0.0f, 18.0f * f.slope }, 22.0f);
			}
		}
	}

	void Init()
	{
		const auto ini = SFCF::Ini::FromPluginModule("ArcaneConduit.ini");
		g_enabled = ini.GetBool("Anchorage", "bWaveField", true);
		g_grains = ini.GetBool("Anchorage", "bGrainField", true);
		g_dim = static_cast<int>(std::clamp<std::int64_t>(ini.GetInt("Anchorage", "iWaveGrid", 32), 8, kMaxDim));
		g_waveSpeed = ini.GetFloat("Anchorage", "fWaveSpeed", 12.0f);
		g_waveAmp = ini.GetFloat("Anchorage", "fWaveAmp", 18.0f);
		g_undertow = ini.GetFloat("Anchorage", "fUndertow", 0.55f);
		g_suction = ini.GetFloat("Anchorage", "fShoreSuction", 8.0f);
		g_breakSlope = ini.GetFloat("Anchorage", "fBreakSlope", 0.32f);
		g_damp = ini.GetFloat("Anchorage", "fWaveDamp", 0.18f);
		g_couple = ini.GetFloat("Anchorage", "fWaveCouple", 0.65f);
		g_bobScale = ini.GetFloat("Anchorage", "fWaveBob", 1.0f);
		g_flowScale = ini.GetFloat("Anchorage", "fWaveFlow", 1.0f);
		g_foamCount = static_cast<std::uint32_t>(std::clamp<std::int64_t>(ini.GetInt("Anchorage", "iWaveFoam", 8), 0, kMaxFoam));
	}

	void Bind(
		float         a_cx,
		float         a_cy,
		float         a_planeZ,
		float         a_radius,
		float         a_depth,
		std::uint32_t a_material,
		bool          a_invert)
	{
		if (!g_enabled || a_radius <= 8.0f) {
			Clear();
			return;
		}
		const bool moved =
			!g_bound ||
			std::abs(a_cx - g_cx) > 32.0f ||
			std::abs(a_cy - g_cy) > 32.0f ||
			std::abs(a_radius - g_radius) > 16.0f ||
			std::abs(a_depth - g_depth) > 32.0f;
		g_cx = a_cx;
		g_cy = a_cy;
		g_planeZ = a_planeZ;
		g_radius = a_radius;
		g_depth = a_depth;
		g_material = a_material;
		g_invert = a_invert;
		g_bound = true;
		g_waterDensity = a_material ? FLP::Catalog::Get(a_material).density : 1.0f;
		if (moved) {
			g_grid.assign(static_cast<std::size_t>(g_dim * g_dim), Cell{});
			RebuildDepth(g_grid, g_dim);
			if (g_grains) {
				FillBasin(g_sand, g_grid, g_dim, a_material, g_waterDensity);
			} else {
				g_sand.clear();
			}
			g_ingest.clear();
			g_crests.clear();
			g_sampleH = 0;
			g_sampleVx = 0;
			g_sampleVy = 0;
			g_sampleMat = 0;
			g_haveLast = false;
		}
	}

	void Ingest(float a_x, float a_y, std::uint32_t a_mat, float a_mass)
	{
		if (!g_enabled || !g_bound) {
			return;
		}
		// Water is MaterialID 0 — the heightfield itself, not a sand grain.
		const bool water = a_mat == 0;
		if (!water && !g_grains) {
			return;
		}
		const float dx = a_x - g_cx;
		const float dy = a_y - g_cy;
		if (dx * dx + dy * dy > g_radius * g_radius) {
			return;
		}
		if (g_ingest.size() >= kMaxIngest) {
			g_ingest.erase(g_ingest.begin());
		}
		IngestCmd cmd;
		cmd.x = a_x;
		cmd.y = a_y;
		cmd.mat = a_mat;
		cmd.count = static_cast<int>(std::clamp(a_mass * 3.0f, 1.0f, 8.0f));
		if (water) {
			cmd.density = 1.0f;
			cmd.gas = false;
		} else {
			const auto& d = FLP::Catalog::Get(a_mat);
			cmd.density = d.density;
			cmd.gas = d.gas || d.phaseFluid;
		}
		g_ingest.push_back(cmd);
	}

	void Update(float a_seconds)
	{
		if (!g_enabled || !g_bound || a_seconds <= 0.0f) {
			return;
		}
		g_time += a_seconds;
		g_accum += a_seconds;
		const float step = FrameBudget::FixedStep();
		if (g_accum < step) {
			return;
		}
		if (g_pendingJob.Busy()) {
			return;
		}
		float dt = step;
		g_accum -= step;
		if (g_accum >= step && FrameBudget::Quality() > 0.80f) {
			dt += step;
			g_accum -= step;
		}
		if (g_accum > step * 2.0f) {
			g_accum = step * 2.0f;
		}
		auto snap = MakeSnapshot(dt);
		const auto serial = snap.serial;
		std::function<TickResult()> work = [snap = std::move(snap)]() {
			return Simulate(snap);
		};
		std::function<void(TickResult&&)> apply = [serial, dt](TickResult&& a_result) {
			if (a_result.serial != g_serial.load(std::memory_order_acquire) || a_result.serial != serial) {
				return;
			}
			ApplyResult(std::move(a_result), dt);
		};
		SFCF::Jobs::Submit(std::move(work), std::move(apply), &g_pendingJob);
	}

	void Clear()
	{
		g_serial.fetch_add(1, std::memory_order_acq_rel);
		g_pendingJob.Reset();
		g_bound = false;
		g_grid.clear();
		g_sand.clear();
		g_ingest.clear();
		g_crests.clear();
		g_haveLast = false;
		g_sampleH = 0;
		g_sampleVx = 0;
		g_sampleVy = 0;
		g_sampleMat = 0;
		g_time = 0;
		g_accum = 0;
	}

	bool Active() noexcept
	{
		return g_enabled && g_bound;
	}

	float HeightAt(float a_x, float a_y) noexcept
	{
		if (!Active() || g_grid.empty()) {
			return 0.0f;
		}
		const float dx = (2.0f * g_radius) / std::max(1.0f, static_cast<float>(g_dim - 1));
		const float fx = (a_x - g_cx + g_radius) / dx;
		const float fy = (a_y - g_cy + g_radius) / dx;
		const float h = SampleBilinear(g_grid, g_dim, fx, fy).h * g_bobScale;
		return g_invert ? -h : h;
	}

	RE::NiPoint3 FlowAt(float a_x, float a_y) noexcept
	{
		if (!Active() || g_grid.empty()) {
			return {};
		}
		const float dx = (2.0f * g_radius) / std::max(1.0f, static_cast<float>(g_dim - 1));
		const float fx = (a_x - g_cx + g_radius) / dx;
		const float fy = (a_y - g_cy + g_radius) / dx;
		const auto  s = SampleBilinear(g_grid, g_dim, fx, fy);
		return RE::NiPoint3{ s.vx * g_undertow, s.vy * g_undertow, 0.0f };
	}

	bool Contains(float a_x, float a_y) noexcept
	{
		if (!Active()) {
			return false;
		}
		const float dx = a_x - g_cx;
		const float dy = a_y - g_cy;
		return dx * dx + dy * dy <= g_radius * g_radius;
	}

	std::uint32_t BoundMaterial() noexcept
	{
		return Active() ? g_material : 0;
	}

	std::uint32_t GrainAt(float a_x, float a_y) noexcept
	{
		if (!Active() || g_sand.empty()) {
			return 0;
		}
		const float dx = (2.0f * g_radius) / std::max(1.0f, static_cast<float>(g_dim - 1));
		const float fx = (a_x - g_cx + g_radius) / dx;
		const float fy = (a_y - g_cy + g_radius) / dx;
		const int   ix = std::clamp(static_cast<int>(fx), 0, g_dim - 1);
		const int   iy = std::clamp(static_cast<int>(fy), 0, g_dim - 1);
		return g_sand[static_cast<std::size_t>(Idx(ix, iy, g_dim))].mat;
	}

	float PlaneZ() noexcept
	{
		return Active() ? g_planeZ : 0.0f;
	}

	std::uint32_t CopyCrests(Crest* a_out, std::uint32_t a_max) noexcept
	{
		if (!a_out || a_max == 0 || !Active() || g_crests.empty()) {
			return 0;
		}
		const auto n = std::min<std::uint32_t>(a_max, static_cast<std::uint32_t>(g_crests.size()));
		for (std::uint32_t i = 0; i < n; ++i) {
			a_out[i].x = g_crests[i].x;
			a_out[i].y = g_crests[i].y;
			a_out[i].z = g_crests[i].z;
			a_out[i].slope = g_crests[i].slope;
		}
		return n;
	}
}
