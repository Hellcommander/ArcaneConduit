		// Shattered Space stand-ins: exotic matter / energy-matter and Vortex
		// condensates. Not DLC loot clones. SPH cannot summon Horrors or
		// teleport actors — these IDs model gravity inversion, phase-out,
		// stasis, and mixed exotic+energy. Unstable/dark/glow are composites.
		void SeedVortexAnomalies()
		{
			using M = Emit::Material;
			constexpr auto kNo = kNoTemp;
			constexpr auto kOff = kNoThreshold;
			static_assert(AnomalyId::Last - AnomalyId::First + 1 == 14);
			const auto exotic = AnomalyId::ExoticMatter;
			const auto energy = AnomalyId::EnergyMatter;
			const auto vMist = AnomalyId::VortexMist;
			const auto phaseV = AnomalyId::PhasingVapor;
			const auto bind = AnomalyId::BindingVortex;
			const auto unstable = AnomalyId::UnstableVortex;
			const auto shard = AnomalyId::VortexShard;
			const auto cyst = AnomalyId::VortexCyst;
			const auto dark = AnomalyId::DarkCyst;
			const auto glow = AnomalyId::GlowCyst;
			const auto gravium = AnomalyId::Gravium;
			const auto dust = AnomalyId::RiftDust;
			const auto glass = AnomalyId::AnaskoGlass;
			const auto vac = AnomalyId::NullVacuum;
			const auto water = static_cast<std::uint32_t>(M::Water);
			const auto lava = static_cast<std::uint32_t>(M::Lava);
			const auto acid = static_cast<std::uint32_t>(M::Acid);
			const auto ice = static_cast<std::uint32_t>(M::Ice);
			const auto metal = static_cast<std::uint32_t>(M::Metal);
			const auto flesh = static_cast<std::uint32_t>(M::Flesh);
			const auto ember = static_cast<std::uint32_t>(M::Ember);
			const auto mist = static_cast<std::uint32_t>(M::Mist);
			const auto plasma = static_cast<std::uint32_t>(M::Plasma);

			auto stamp = [&](
							 std::uint32_t id,
							 std::uint32_t like,
							 const char*   name,
							 float         albedoR,
							 float         albedoG,
							 float         albedoB) -> Def& {
				auto& d = g_state.defs[id];
				d = g_state.defs[like];
				d.name = name;
				d.builtin = true;
				d.defined = true;
				d.albedoR = albedoR;
				d.albedoG = albedoG;
				d.albedoB = albedoB;
				g_state.sectionApplied[id] = true;
				AddName(id, name, false);
				return d;
			};
			auto gpuSelf = [&](std::uint32_t self, std::uint32_t other, std::uint32_t becomes) {
				if (becomes != kReactNone) {
					g_state.particleReact[self * kMaxSlots + other] = becomes;
				}
			};
			auto morph = [&](std::uint32_t a, std::uint32_t b, float delta) {
				g_state.reactions[PackPair(a, b)] = delta;
			};

			{
				auto& d = stamp(exotic, static_cast<std::uint32_t>(M::Mercury), "exotic_matter", 0.22f, 0.08f, 0.38f);
				ApplyPhys(
					exotic, 1.85f, 0.58f, 0.24f, 0.22f, 0.88f, kNo, kNo, kNo, kNo,
					Dmg::Void | Dmg::Impact | Dmg::Arcane, 4, 8, 0.38f, 0.16f, 0.12f, 0.8f,
					DeathKind::Implode, PhaseAction::Teleport, 0.55f, 0.82f, 0.70f);
				d.gas = false;
				d.solid = false;
				d.granular = false;
				d.emitLiquid = true;
				d.gravMul = -0.35f;
				d.air = 0.988f;
				d.hp = 24.0f;
				AddName(exotic, "grav_condensate", true);
				AddName(exotic, "degenerate_matter", true);
				AddName(exotic, "negative_mass", true);
			}
			{
				auto& d = stamp(energy, plasma, "energy_matter", 0.32f, 0.92f, 0.98f);
				ApplyPhys(
					energy, 0.22f, 0.06f, 0.04f, 1.00f, 0.42f, kNo, kNo, kNo, kNo,
					Dmg::Plasma | Dmg::Shock | Dmg::Void, 8, 16, 0.62f, 0.18f, 0.10f, 0.0f,
					DeathKind::Collapse, PhaseAction::ArcBurst, 0.70f, 0.85f, 0.40f);
				d.gas = true;
				d.solid = false;
				d.granular = false;
				d.emitLiquid = true;
				d.phaseFluid = true;
				d.gravMul = 0.10f;
				d.air = 0.992f;
				d.hp = 8.0f;
				AddName(energy, "gravitic_plasma", true);
				AddName(energy, "vortex_plasma", true);
				AddName(energy, "charged_vortex", true);
			}
			{
				auto& d = stamp(vMist, mist, "vortex_mist", 0.42f, 0.55f, 0.88f);
				ApplyPhys(
					vMist, 0.08f, 0.02f, 0.02f, 0.35f, 0.20f, kNo, kNo, kNo, kNo,
					Dmg::Void | Dmg::Arcane, 10, 20, 0.72f, 0.10f, 0.08f, 0.0f,
					DeathKind::Implode, PhaseAction::PhaseOut, 0.60f, 0.90f, kOff);
				d.gas = true;
				d.emitLiquid = true;
				d.gravMul = 0.06f;
				d.air = 0.994f;
				AddName(vMist, "spacetime_tear", true);
				AddName(vMist, "rift_gas", true);
			}
			{
				auto& d = stamp(phaseV, mist, "phasing_vapor", 0.70f, 0.80f, 0.95f);
				ApplyPhys(
					phaseV, 0.10f, 0.03f, 0.02f, 0.28f, 0.12f, kNo, kNo, kNo, kNo,
					Dmg::Void | Dmg::Arcane, 10, 18, 0.70f, 0.14f, 0.10f, 0.0f,
					DeathKind::Collapse, PhaseAction::PhaseOut, 0.75f, 0.88f, kOff);
				d.gas = true;
				d.emitLiquid = true;
				d.gravMul = 0.08f;
				d.air = 0.993f;
				AddName(phaseV, "phase_vapor", true);
				AddName(phaseV, "vortex_phasing", true);
			}
			{
				auto& d = stamp(bind, static_cast<std::uint32_t>(M::Slush), "binding_vortex", 0.55f, 0.78f, 0.92f);
				ApplyPhys(
					bind, 1.15f, 0.80f, 0.36f, 0.18f, 0.10f, -40.0f, -20.0f, kNo, kNo,
					Dmg::Frost | Dmg::Void, 3, 7, 0.28f, 0.12f, 0.06f, 1.4f,
					DeathKind::Crystal, PhaseAction::Crystallize, 0.50f, 0.55f, kOff);
				d.gas = false;
				d.granular = false;
				d.emitLiquid = true;
				d.gravMul = 0.55f;
				d.hp = 18.0f;
				AddName(bind, "stasis_gel", true);
				AddName(bind, "vortex_binding", true);
			}
			{
				auto& d = stamp(shard, static_cast<std::uint32_t>(M::Glass), "vortex_shard", 0.38f, 0.72f, 0.88f);
				ApplyPhys(
					shard, 2.05f, 0.00f, 0.00f, 0.40f, 0.65f, kNo, kNo, kNo, kNo,
					Dmg::Void | Dmg::Impact | Dmg::Arcane, 6, 14, 0.52f, 0.08f, 0.06f, 0.0f,
					DeathKind::Implode, PhaseAction::None, 0.40f, 0.60f, 0.45f);
				d.solid = true;
				d.granular = true;
				d.shatter = true;
				d.emitLiquid = false;
				d.hp = 36.0f;
				DeriveGpu(d);
				AddName(shard, "exotic_crystal", true);
				AddName(shard, "vortex_crystal", true);
			}
			{
				auto& d = stamp(cyst, static_cast<std::uint32_t>(M::Sludge), "vortex_cyst", 0.28f, 0.34f, 0.42f);
				ApplyPhys(
					cyst, 1.28f, 0.78f, 0.32f, 0.12f, 0.08f, kNo, kNo, kNo, kNo,
					Dmg::Corruption | Dmg::Void, 3, 6, 0.28f, 0.14f, 0.08f, 2.2f,
					DeathKind::Residue, PhaseAction::Teleport, 0.45f, 0.50f, kOff);
				d.tissue = true;
				d.granular = false;
				d.emitLiquid = true;
				d.hide = true;
				d.hp = 16.0f;
				DeriveGpu(d);
				AddName(cyst, "exotic_cyst", true);
			}
			{
				auto& d = stamp(gravium, WorldId::Titanium, "gravium", 0.42f, 0.36f, 0.50f);
				ApplyPhys(
					gravium, 2.10f, 0.00f, 0.00f, 0.28f, 0.80f, kNo, 2100.0f, kNo, kNo,
					Dmg::Impact | Dmg::Metal | Dmg::Void, 3, 7, 0.28f, 0.16f, 0.04f, 0.0f,
					DeathKind::Sparks, PhaseAction::ChainLink, kOff, 0.35f, 0.55f);
				d.solid = true;
				d.granular = true;
				d.sparks = true;
				d.emitLiquid = false;
				d.hp = 125.0f;
				DeriveGpu(d);
				AddName(gravium, "grav_alloy", true);
				AddName(gravium, "varuun_alloy", true);
			}
			{
				auto& d = stamp(dust, static_cast<std::uint32_t>(M::Sand), "rift_dust", 0.30f, 0.26f, 0.40f);
				ApplyPhys(
					dust, 0.55f, 0.04f, 0.02f, 0.15f, 0.35f, kNo, kNo, kNo, kNo,
					Dmg::Void | Dmg::Impact, 10, 20, 0.68f, 0.04f, 0.05f, 0.6f,
					DeathKind::Implode, PhaseAction::PhaseOut, 0.40f, 0.50f, 0.25f);
				d.granular = true;
				d.emitLiquid = false;
				d.gravMul = 0.18f;
				d.hp = 10.0f;
				AddName(dust, "anomaly_dust", true);
				AddName(dust, "grav_dust", true);
			}
			{
				auto& d = stamp(glass, static_cast<std::uint32_t>(M::Glass), "anasko_glass", 0.52f, 0.84f, 0.78f);
				ApplyPhys(
					glass, 2.15f, 0.00f, 0.00f, 0.55f, 0.20f, kNo, kNo, kNo, kNo,
					Dmg::Void | Dmg::Arcane | Dmg::Impact, 8, 16, 0.60f, 0.10f, 0.08f, 0.0f,
					DeathKind::Crystal, PhaseAction::PhaseFluid, 0.65f, 0.80f, kOff);
				d.solid = true;
				d.granular = true;
				d.shatter = true;
				d.phaseFluid = true;
				d.emitLiquid = false;
				d.hp = 28.0f;
				DeriveGpu(d);
				AddName(glass, "citadel_glass", true);
				AddName(glass, "vortex_glass", true);
			}
			{
				auto& d = stamp(vac, mist, "null_vacuum", 0.10f, 0.08f, 0.14f);
				ApplyPhys(
					vac, 0.06f, 0.00f, 0.00f, 0.05f, 0.00f, kNo, kNo, kNo, kNo,
					Dmg::Void, 12, 24, 0.80f, 0.20f, 0.14f, 0.0f,
					DeathKind::Collapse, PhaseAction::PhaseOut, 0.85f, 0.95f, kOff);
				d.gas = true;
				d.emitLiquid = true;
				d.gravMul = -0.20f;
				d.air = 0.996f;
				d.hp = 6.0f;
				AddName(vac, "exotic_vacuum", true);
				AddName(vac, "tear_vacuum", true);
			}

			{
				g_state.defs[unstable].name = "unstable_vortex";
				g_state.defs[unstable].builtin = true;
				AddName(unstable, "unstable_vortex", false);
				AddName(unstable, "vortex_unstable", true);
				AddName(unstable, "metastable_vortex", true);
				const std::uint32_t ids[]{ exotic, energy };
				const float         wt[]{ 0.50f, 0.50f };
				BlendFromParents(unstable, ids, wt, 2, true);
			}
			{
				auto& d = g_state.defs[dark];
				d.name = "dark_cyst";
				d.builtin = true;
				AddName(dark, "dark_cyst", false);
				AddName(dark, "dark_vortex_cyst", true);
				const std::uint32_t ids[]{ cyst, vac };
				const float         wt[]{ 0.65f, 0.35f };
				BlendFromParents(dark, ids, wt, 2, true);
				d.tissue = true;
				d.hide = true;
			}
			{
				auto& d = g_state.defs[glow];
				d.name = "glow_cyst";
				d.builtin = true;
				AddName(glow, "glow_cyst", false);
				AddName(glow, "glowing_vortex_cyst", true);
				AddName(glow, "glow_vortex_cyst", true);
				const std::uint32_t ids[]{ cyst, energy };
				const float         wt[]{ 0.60f, 0.40f };
				BlendFromParents(glow, ids, wt, 2, true);
				d.tissue = true;
				d.hide = true;
			}

			gpuSelf(exotic, water, vMist);
			gpuSelf(water, exotic, vMist);
			gpuSelf(exotic, lava, energy);
			gpuSelf(energy, water, vMist);
			gpuSelf(energy, metal, plasma);
			gpuSelf(vMist, flesh, kReactDie);
			gpuSelf(flesh, vMist, kReactDie);
			gpuSelf(vMist, water, mist);
			gpuSelf(vMist, gravium, kReactDie);
			gpuSelf(gravium, vMist, kReactDie);
			gpuSelf(phaseV, flesh, kReactDie);
			gpuSelf(phaseV, metal, mist);
			gpuSelf(metal, phaseV, mist);
			gpuSelf(bind, water, ice);
			gpuSelf(water, bind, ice);
			gpuSelf(shard, water, vMist);
			gpuSelf(dust, water, vMist);
			gpuSelf(vac, water, kReactDie);
			gpuSelf(vac, flesh, kReactDie);
			gpuSelf(vac, metal, kReactDie);
			gpuSelf(glow, ember, energy);
			gpuSelf(glow, lava, energy);
			gpuSelf(dark, flesh, kReactDie);
			gpuSelf(glass, lava, energy);
			gpuSelf(glass, vMist, phaseV);

			morph(exotic, water, 0.18f);
			morph(exotic, lava, 0.22f);
			morph(energy, water, 0.16f);
			morph(energy, metal, 0.20f);
			morph(vMist, flesh, 0.24f);
			morph(bind, water, 0.14f);
			morph(bind, flesh, 0.18f);
			morph(gravium, acid, 0.05f);
			morph(gravium, vMist, 0.22f);
			morph(cyst, acid, 0.16f);
			morph(dark, flesh, 0.26f);
			morph(shard, water, 0.12f);
			morph(dust, water, 0.10f);
			morph(vac, water, 0.20f);
		}

		void SeedCompiledMixes()
		{
			using M = Emit::Material;
			RegisterMix(static_cast<std::uint32_t>(M::Copper), WorldId::Tin, WorldId::Bronze);
			RegisterMix(static_cast<std::uint32_t>(M::Water), static_cast<std::uint32_t>(M::Salt), WorldId::Seawater);
			RegisterMix(static_cast<std::uint32_t>(M::Iron), ElementId::Slot(6), WorldId::Steel);
		}
