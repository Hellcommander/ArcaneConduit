#pragma once

#include "MaterialThermalCore.h"
#include "WeaveSpatial.h"
#include "WeaveSurface.h"

#include <array>
#include <cstdint>
#include <span>

namespace ARC::AstralFire
{
	using WeaveSpatial::Point;
	using WeaveSpatial::Sphere;
	using WeaveSpatial::Track;
	constexpr double dt = 1.0 / 120;
	constexpr std::size_t maxPatches = 32;

	// Authoring reference in metres, seconds and fictional joules. The two
	// fields are independent. Neither the root nor the link is a collider.
	struct Pose { Sphere cryonic, ember; Point emitter; };
	struct Motion
	{
		Point muzzle, velocity, gravity;
		Point right, up; // orthonormal launch frame
		double separation{ 0.55 }, radius{ 0.16 }, radiansPerSecond{ 6 };

		Pose At(double t) const
		{
			const auto center = muzzle + velocity*t + gravity*(0.5*t*t);
			const auto angle = t*radiansPerSecond;
			const auto offset = (right*std::cos(angle) + up*std::sin(angle))*separation;
			return { { center + offset, radius }, { center - offset, radius }, center };
		}
	};

	// An analytic test scene uses half-spaces. A positive signed distance
	// is free space. This is not a substitute for the game's physics query.
	struct Plane { Point normal; double offset; };
	inline WeaveSpatial::Interval FirstBlock(const Pose& a, const Pose& b, std::span<const Plane> world)
	{
		WeaveSpatial::Interval first{ WeaveSpatial::Result::Clear, 1, 1 };
		for (auto plane : world) {
			const double length = std::sqrt(plane.normal.Dot(plane.normal));
			if (!(length > 0 && std::isfinite(length) && std::isfinite(plane.offset))) return {};
			for (auto t : { Track{a.cryonic,b.cryonic}, Track{a.ember,b.ember} }) {
				const auto gap = [&](Sphere s) {
					return (plane.normal.Dot(s.center)-plane.offset)/length - s.radius;
				};
				const double start = gap(t.start), end = gap(t.end);
				if (!std::isfinite(start) || !std::isfinite(end)) return {};
				if (start <= 0 || end <= 0) {
					const double entry = start <= 0 ? 0 : start/(start-end);
					first = { WeaveSpatial::Result::Contact, std::min(first.enter, entry), 1 };
				}
			}
		}
		return first;
	}

	// Keep unsimulated motion pending across short hitches. Bound the backlog
	// by slowing simulation time, never by skipping ahead in the trajectory.
	struct Clock
	{
		double debt{}, discarded{};
		unsigned tick{};
		template<class Step>
		unsigned Advance(double seconds, bool paused, Step&& step)
		{
			if (paused || !(seconds > 0 && std::isfinite(seconds))) return 0;
			const double accepted = std::min(seconds, std::max(0.0, 0.25-debt));
			discarded += seconds-accepted;
			debt += accepted;
			unsigned count = 0;
			while (count < 8 && debt+1e-12 >= dt) {
				if (!step(tick, tick*dt, (tick+1)*dt)) break;
				debt = std::max(0.0, debt-dt);
				++tick;
				++count;
			}
			return count;
		}
	};

	// Enthalpy is authoritative. Project to the shared material model for
	// temperature and phase, without accumulating float roundoff each tick.
	struct Patch
	{
		std::uint64_t key{}; // caller's generation-qualified surface region
		MaterialThermal::Profile material{};
		double joules{}, response{ 1 }, recentDelta{}, stress{};
		Track surface{};
		bool animated{};
		WeaveSpatial::Interval coldWindow{}, hotWindow{};

		auto State() const { return MaterialThermal::FromEnthalpy(static_cast<float>(joules), material); }
		double Floor() const { return (-80.0 - material.meltC)*material.capacity; }
		double Ceiling() const
		{
			return (300.0 - material.meltC)*material.Capacity(1) + (material.phase ? material.latent : 0);
		}
		bool Valid() const
		{
			return key && material.capacity > 0 && material.capacity <= 1e6 &&
				material.liquidCapacity >= 0 && material.liquidCapacity <= 1e6 &&
				material.meltC >= -80 && material.meltC <= 300 &&
				(!material.phase || (material.latent > 0 && material.latent <= 1e8)) &&
				response >= 0 && response <= 1 && joules >= Floor() && joules <= Ceiling() &&
				std::isfinite(recentDelta) && stress >= 0 && stress <= 1;
		}
		void Apply(double delta)
		{
			const double before = State().temperatureC;
			joules = std::clamp(joules + delta, Floor(), Ceiling());
			const double change = State().temperatureC - before;
			// Only a reversal of a real temperature excursion earns cycling stress.
			if (change*recentDelta < 0 && std::abs(recentDelta) > 2)
				stress = std::min(1.0, stress + std::min(std::abs(change), std::abs(recentDelta))/40);
			recentDelta = std::clamp(recentDelta + change, -100.0, 100.0);
		}
	};

	// One call per verified adjacency per step. No atmospheric water source.
	inline void Conduct(Patch& a, Patch& b)
	{
		if (!a.Valid() || !b.Valid() || a.key == b.key) return;
		const double gradient = a.State().temperatureC - b.State().temperatureC;
		Patch& hot = gradient > 0 ? a : b;
		Patch& cold = gradient > 0 ? b : a;
		const double capacity = std::min({ a.material.capacity, b.material.capacity,
			a.material.Capacity(1), b.material.Capacity(1) });
		const double q = std::min({ hot.joules - hot.Floor(), cold.Ceiling() - cold.joules,
			std::abs(gradient)*capacity*dt*std::min(a.response, b.response) });
		if (q <= 0) return;
		hot.joules -= q;
		cold.joules += q;
		const double stress = std::clamp((std::abs(gradient)-15)/100, 0.0, 1.0)*dt;
		a.stress = std::min(1.0, a.stress + stress);
		b.stress = std::min(1.0, b.stress + stress);
	}

	struct Ledger
	{
		double work{}, hot{}, storage{}, photons{}, pulse{};
		double extracted{}, deposited{}, emitted{}, waste{};
		double Stored() const { return work + hot + storage + photons + pulse; }
		double Balance() const { return Stored() + deposited + emitted + waste - extracted; }
	};

	struct Exposure
	{
		std::uint64_t key{};
		WeaveSpatial::Interval cold, hot;
		double removed{}, added{};
	};
	struct Frame
	{
		std::uint64_t cast{};
		unsigned tick{};
		Pose start{}, end{};
		// Earliest verified world obstruction on either lobe, 1 for clear.
		// Unknown world state must never be interpreted as an unobstructed path.
		double clearUntil{ -1 };
		bool terminal{};  // Includes a world hit at exactly the end of the step.
	};

	class Converter
	{
	public:
		Converter(std::uint64_t id, double paidWork, bool reducedFlashing = true) :
			cast(id), smooth(reducedFlashing)
		{
			if (!id || !(paidWork > 0 && paidWork <= 1e8)) expired = true;
			else energy.work = paidWork;
		}
		const Ledger& Energy() const { return energy; }
		std::span<const Exposure> Evidence() const { return { evidence.data(), count }; }
		double LightJ() const { return light; }
		bool Done() const { return expired; }

		void Expire()
		{
			energy.waste += energy.Stored();
			energy.work = energy.hot = energy.storage = energy.photons = energy.pulse = 0;
			expired = true;
		}

		bool Step(const Frame& f, std::span<Patch> patches, const WeaveMesh::Basis* basis = nullptr, bool rendered = false)
		{
			if (expired || f.cast != cast || f.tick != next || patches.size() > maxPatches ||
				!(f.clearUntil >= 0 && f.clearUntil <= 1)) return false;
			const Track cold{ f.start.cryonic, f.end.cryonic }, hot{ f.start.ember, f.end.ember };
			if (WeaveSpatial::Sweep(cold, hot).result == WeaveSpatial::Result::Unknown ||
				!std::isfinite(f.start.emitter.Dot(f.start.emitter)) ||
				!std::isfinite(f.end.emitter.Dot(f.end.emitter))) return false;

			if (rendered && !basis) return false;
			const WeaveMesh::Basis axes = basis ? *basis : WeaveMesh::Basis{};
			const auto coldMesh = rendered ? WeaveSurface::SweepRegion(axes,cold) : WeaveSurface::SweepMesh{};
			const auto hotMesh = rendered ? WeaveSurface::SweepRegion(axes,hot) : WeaveSurface::SweepMesh{};
			const WeaveMesh::Lobe cryonic{axes.Evaluate(cold.start), axes.Evaluate(cold.end)};
			const WeaveMesh::Lobe ember{axes.Evaluate(hot.start), axes.Evaluate(hot.end)};
			std::array<Patch*, maxPatches> order{};
			std::array<Exposure, maxPatches> batch{};
			std::array<double, 4*maxPatches + 2> edges{ 0, f.clearUntil };
			std::size_t n = 2;
			for (std::size_t i = 0; i < patches.size(); ++i) order[i] = &patches[i];
			std::sort(order.begin(), order.begin()+patches.size(),
				[](auto a, auto b) { return a->key < b->key; });
			for (std::size_t i = 0; i < patches.size(); ++i) {
				auto& p = *order[i];
				if (!p.Valid() || (i && order[i-1]->key == p.key)) return false;
				batch[i] = { p.key,
					p.animated ? p.coldWindow : rendered ? coldMesh.Contact(p.surface,f.clearUntil) : basis ? cryonic.Contact(p.surface,f.clearUntil) : WeaveSpatial::Sweep(cold,p.surface,0,f.clearUntil),
					p.animated ? p.hotWindow : rendered ? hotMesh.Contact(p.surface,f.clearUntil) : basis ? ember.Contact(p.surface,f.clearUntil) : WeaveSpatial::Sweep(hot,p.surface,0,f.clearUntil) };
				for (auto window : { batch[i].cold, batch[i].hot }) {
					if (window.result == WeaveSpatial::Result::Unknown) return false;
					if (!window.Hit()) continue;
					edges[n++] = window.enter;
					edges[n++] = window.leave;
				}
			}

			// Split by contact time so a late extraction cannot fund an earlier hit.
			std::sort(edges.begin(), edges.begin()+n);
			count = patches.size();
			evidence = batch;
			for (auto& p : patches) {
				p.recentDelta *= std::exp(-dt*f.clearUntil);
				p.stress *= std::exp(-dt*f.clearUntil*0.5);
			}
			for (std::size_t j = 1; j < n; ++j) {
				const double seconds = (edges[j]-edges[j-1])*dt;
				if (seconds <= 0) continue;
				const auto active = [&](auto w) {
					return w.Hit() && w.enter <= edges[j-1] && w.leave >= edges[j];
				};
				double source = 6000*seconds, sink = 4500*seconds;
				for (std::size_t i = 0; i < count; ++i) {
					auto& p = *order[i];
					if (!active(evidence[i].cold)) continue;
					const double cop = 3/(1 + std::abs(p.State().temperatureC - 20.0)/100);
					const double q = std::min({ source, 6000*seconds*p.response, p.joules-p.Floor(),
						energy.work*cop, (500-energy.hot)/0.40, (300-energy.photons)/0.35,
						(250-energy.storage)/0.15 });
					if (q <= 0) continue;
					source -= q;
					p.Apply(-q);
					evidence[i].removed += q;
					energy.extracted += q;
					energy.work = std::max(0.0, energy.work-q/cop);
					energy.hot += q*0.40;
					energy.photons += q*0.35;
					energy.storage += q*0.15;
					energy.waste += q*0.10 + q/cop;
				}
				for (std::size_t i = 0; i < count; ++i) {
					auto& p = *order[i];
					if (!active(evidence[i].hot)) continue;
					const double q = std::min({ sink, 4500*seconds*p.response,
						p.Ceiling()-p.joules, energy.hot + energy.storage });
					if (q <= 0) continue;
					sink -= q;
					const double direct = std::min(q, energy.hot);
					energy.hot -= direct;
					energy.storage = std::max(0.0, energy.storage-(q-direct));
					p.Apply(q);
					evidence[i].added += q;
					energy.deposited += q;
				}
			}
			Emit(dt*f.clearUntil);
			if (++next >= 600 || f.terminal || f.clearUntil < 1) Expire();
			return true;
		}

	private:
		void Emit(double seconds)
		{
			cooldown = std::max(0.0, cooldown-seconds);
			if (!smooth && !cooldown && energy.photons >= 100 && !energy.pulse) {
				energy.photons -= 100;
				energy.pulse = 100;
				cooldown = 0.5;
			}
			auto& buffer = smooth ? energy.photons : energy.pulse;
			light = std::min(buffer, seconds*(smooth ? 450 : 100/0.06));
			buffer -= light;
			energy.emitted += light;
		}
		Ledger energy{};
		std::array<Exposure, maxPatches> evidence{};
		std::size_t count{};
		std::uint64_t cast;
		unsigned next{};
		double cooldown{}, light{};
		bool smooth, expired{};
	};
}
