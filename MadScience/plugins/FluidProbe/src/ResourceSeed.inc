		// Starfield wiki resources → catalog IDs.
		// https://starfieldwiki.net/wiki/Starfield:Resources
		// Elements already live on emit / WorldId / ElementId. This seeds
		// compounds, unique ores, harvest organics, and two manufactured fluids.
		// Harvest source tags (Bone, Hide, …) are aliases, not new substances.
		void SeedGameResources()
		{
			using M = Emit::Material;
			constexpr auto kNo = kNoTemp;
			constexpr auto kOff = kNoThreshold;
			static_assert(ResourceId::Last - ResourceId::First + 1 == 47);
			const auto water = static_cast<std::uint32_t>(M::Water);
			const auto lava = static_cast<std::uint32_t>(M::Lava);
			const auto acid = static_cast<std::uint32_t>(M::Acid);
			const auto oil = static_cast<std::uint32_t>(M::Oil);
			const auto ember = static_cast<std::uint32_t>(M::Ember);
			const auto mist = static_cast<std::uint32_t>(M::Mist);
			const auto metal = static_cast<std::uint32_t>(M::Metal);
			const auto flesh = static_cast<std::uint32_t>(M::Flesh);
			const auto mag = static_cast<std::uint32_t>(M::Magnetite);
			const auto silicon = ElementId::Slot(14);
			const auto chlorine = ElementId::Slot(17);
			const auto helium = ElementId::Slot(2);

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
			auto harvest = [&](std::uint32_t id, const char* base) {
				static constexpr const char* kP[] = {
					"bone", "carapace", "flower", "gland", "hide", "leaf",
					"root", "sap", "seed", "stalk", "tissue", "vital_fluids"
				};
				std::string pretty{ base };
				for (auto& c : pretty) {
					if (c == '_') {
						c = ' ';
					}
				}
				for (const auto* p : kP) {
					AddName(id, std::string{ base } + "_" + p, true);
					std::string part{ p };
					for (auto& c : part) {
						if (c == '_') {
							c = ' ';
						}
					}
					AddName(id, pretty + " (" + part + ")", true);
				}
			};
			auto alias = [&](std::uint32_t id, const char* n) { AddName(id, n, true); };

			alias(water, "h2o");
			alias(helium, "helium-3");
			alias(helium, "helium3");
			alias(helium, "he-3");
			alias(helium, "he3");
			alias(WorldId::Titanium, "heart_of_mars");

			{
				auto& d = stamp(ResourceId::Alkanes, static_cast<std::uint32_t>(M::Volatile), "alkanes", 0.82f, 0.88f, 0.92f);
				ApplyPhys(
					ResourceId::Alkanes, 0.14f, 0.04f, 0.03f, 0.02f, 0.00f, kNo, kNo, -80.0f, 40.0f,
					Dmg::Fire, 10, 18, 0.68f, 0.10f, 0.08f, 0.0f,
					DeathKind::Flash, PhaseAction::Ignite, kOff, 0.72f, kOff);
				d.gas = true;
				d.emitLiquid = true;
				d.gravMul = 0.12f;
				d.air = 0.992f;
				alias(ResourceId::Alkanes, "hncn");
				gpuSelf(ResourceId::Alkanes, ember, ember);
				gpuSelf(ResourceId::Alkanes, lava, ember);
				morph(ResourceId::Alkanes, lava, 0.28f);
			}
			{
				auto& d = stamp(ResourceId::Benzene, ResourceId::Alkanes, "benzene", 0.78f, 0.72f, 0.55f);
				ApplyPhys(
					ResourceId::Benzene, 0.16f, 0.05f, 0.04f, 0.03f, 0.00f, 5.5f, 5.5f, 80.0f, 50.0f,
					Dmg::Fire | Dmg::Corruption, 8, 16, 0.62f, 0.12f, 0.08f, 0.0f,
					DeathKind::Flash, PhaseAction::Ignite, kOff, 0.70f, kOff);
				d.gas = true;
				d.emitLiquid = true;
				d.gravMul = 0.14f;
				alias(ResourceId::Benzene, "c6h6");
				alias(ResourceId::Benzene, "benzenes");
				gpuSelf(ResourceId::Benzene, ember, ember);
				gpuSelf(ResourceId::Benzene, lava, ember);
				morph(ResourceId::Benzene, lava, 0.26f);
			}
			{
				auto& d = stamp(ResourceId::CarboxylicAcids, acid, "carboxylic_acids", 0.72f, 0.78f, 0.55f);
				ApplyPhys(
					ResourceId::CarboxylicAcids, 1.05f, 0.38f, 0.18f, 0.22f, 0.00f, 8.0f, kNo, 140.0f, kNo,
					Dmg::Arcane | Dmg::Corruption, 6, 12, 0.50f, 0.10f, 0.04f, 0.8f,
					DeathKind::Residue, PhaseAction::None, kOff, kOff, kOff);
				d.emitLiquid = true;
				alias(ResourceId::CarboxylicAcids, "rcooh");
				alias(ResourceId::CarboxylicAcids, "r-cooh");
				alias(ResourceId::CarboxylicAcids, "carboxylic");
				alias(ResourceId::CarboxylicAcids, "carboxylic_acid");
				morph(ResourceId::CarboxylicAcids, metal, 0.10f);
				morph(WorldId::Steel, ResourceId::CarboxylicAcids, 0.08f);
			}
			{
				g_state.defs[ResourceId::Chlorosilanes].name = "chlorosilanes";
				g_state.defs[ResourceId::Chlorosilanes].builtin = true;
				AddName(ResourceId::Chlorosilanes, "chlorosilanes", false);
				AddName(ResourceId::Chlorosilanes, "sih3cl", true);
				const std::uint32_t ids[]{ silicon, chlorine };
				const float         wt[]{ 0.55f, 0.45f };
				BlendFromParents(ResourceId::Chlorosilanes, ids, wt, 2, true);
				auto& d = g_state.defs[ResourceId::Chlorosilanes];
				d.gas = false;
				d.solid = false;
				d.granular = false;
				d.emitLiquid = true;
				d.albedoR = 0.70f;
				d.albedoG = 0.88f;
				d.albedoB = 0.72f;
				gpuSelf(ResourceId::Chlorosilanes, water, acid);
				morph(ResourceId::Chlorosilanes, water, 0.22f);
			}
			{
				auto& d = stamp(ResourceId::Tetrafluorides, chlorine, "tetrafluorides", 0.55f, 0.90f, 0.62f);
				ApplyPhys(
					ResourceId::Tetrafluorides, 0.18f, 0.03f, 0.02f, 0.10f, 0.00f, kNo, kNo, kNo, kNo,
					Dmg::Fire | Dmg::Arcane | Dmg::Corruption, 10, 18, 0.70f, 0.14f, 0.08f, 0.0f,
					DeathKind::Flash, PhaseAction::PhaseOut, 0.40f, kOff, kOff);
				d.gas = true;
				d.emitLiquid = true;
				d.gravMul = 0.14f;
				alias(ResourceId::Tetrafluorides, "xf4");
				gpuSelf(ResourceId::Tetrafluorides, metal, kReactDie);
				gpuSelf(WorldId::Steel, ResourceId::Tetrafluorides, kReactDie);
				morph(ResourceId::Tetrafluorides, metal, 0.16f);
			}
			{
				auto& d = stamp(ResourceId::IonicLiquids, static_cast<std::uint32_t>(M::Mercury), "ionic_liquids", 0.28f, 0.42f, 0.48f);
				ApplyPhys(
					ResourceId::IonicLiquids, 1.22f, 0.55f, 0.22f, 0.92f, 0.15f, kNo, kNo, kNo, kNo,
					Dmg::Shock | Dmg::Arcane, 4, 8, 0.38f, 0.12f, 0.06f, 0.0f,
					DeathKind::Sparks, PhaseAction::ChainLink, kOff, kOff, 0.30f);
				d.emitLiquid = true;
				alias(ResourceId::IonicLiquids, "il");
				alias(ResourceId::IonicLiquids, "ionic_liquid");
				morph(ResourceId::IonicLiquids, water, 0.10f);
			}

			{
				auto& d = stamp(ResourceId::Aldumite, WorldId::Tungsten, "aldumite", 0.48f, 0.32f, 0.22f);
				ApplyPhys(
					ResourceId::Aldumite, 2.65f, 0.00f, 0.00f, 0.18f, 0.12f, kNo, kNo, kNo, kNo,
					Dmg::Impact | Dmg::Metal, 2, 6, 0.24f, 0.18f, 0.03f, 0.0f,
					DeathKind::Sparks, PhaseAction::None, kOff, kOff, kOff);
				d.solid = true;
				d.granular = true;
				d.sparks = true;
				d.emitLiquid = false;
				d.hp = 150.0f;
				DeriveGpu(d);
				alias(ResourceId::Aldumite, "ad");
				gpuSelf(ResourceId::Aldumite, lava, static_cast<std::uint32_t>(M::MagmaGlass));
			}
			{
				auto& d = stamp(ResourceId::Indicite, WorldId::Aluminum, "indicite", 0.72f, 0.78f, 0.86f);
				ApplyPhys(
					ResourceId::Indicite, 1.10f, 0.00f, 0.00f, 0.25f, 0.00f, kNo, kNo, kNo, kNo,
					Dmg::Impact | Dmg::Arcane, 6, 14, 0.50f, 0.08f, 0.04f, 0.0f,
					DeathKind::Crystal, PhaseAction::None, kOff, 0.40f, kOff);
				d.solid = true;
				d.granular = true;
				d.shatter = true;
				d.emitLiquid = false;
				d.hp = 55.0f;
				DeriveGpu(d);
				alias(ResourceId::Indicite, "ie");
			}
			{
				auto& d = stamp(ResourceId::Rothicite, mag, "rothicite", 0.38f, 0.22f, 0.18f);
				ApplyPhys(
					ResourceId::Rothicite, 2.55f, 0.00f, 0.00f, 0.40f, 0.95f, kNo, kNo, kNo, kNo,
					Dmg::Impact | Dmg::Metal, 3, 8, 0.30f, 0.16f, 0.04f, 0.0f,
					DeathKind::Sparks, PhaseAction::ChainLink, kOff, kOff, 0.50f);
				d.solid = true;
				d.granular = true;
				d.sparks = true;
				d.emitLiquid = false;
				d.hp = 120.0f;
				DeriveGpu(d);
				alias(ResourceId::Rothicite, "rc");
			}
			{
				auto& d = stamp(ResourceId::Tasine, static_cast<std::uint32_t>(M::Mercury), "tasine", 0.22f, 0.55f, 0.62f);
				ApplyPhys(
					ResourceId::Tasine, 1.85f, 0.42f, 0.22f, 0.95f, 0.35f, kNo, kNo, kNo, kNo,
					Dmg::Shock | Dmg::Arcane, 4, 8, 0.36f, 0.14f, 0.06f, 0.0f,
					DeathKind::Sparks, PhaseAction::ChainLink, kOff, kOff, 0.45f);
				d.emitLiquid = true;
				d.hp = 22.0f;
				alias(ResourceId::Tasine, "tsn");
			}
			{
				auto& d = stamp(ResourceId::Veryl, mist, "veryl", 0.62f, 0.70f, 0.92f);
				ApplyPhys(
					ResourceId::Veryl, 0.12f, 0.02f, 0.02f, 0.18f, 0.00f, kNo, kNo, kNo, kNo,
					Dmg::Chill | Dmg::Frost | Dmg::Arcane, 10, 20, 0.72f, 0.08f, 0.05f, 0.0f,
					DeathKind::Crystal, PhaseAction::Crystallize, 0.45f, 0.55f, kOff);
				d.gas = true;
				d.emitLiquid = true;
				d.gravMul = 0.10f;
				alias(ResourceId::Veryl, "vr");
				gpuSelf(ResourceId::Veryl, lava, mist);
			}
			{
				auto& d = stamp(ResourceId::Vytinium, ElementId::Slot(92), "vytinium", 0.32f, 0.38f, 0.22f);
				ApplyPhys(
					ResourceId::Vytinium, 2.70f, 0.00f, 0.00f, 0.22f, 0.08f, kNo, kNo, kNo, kNo,
					Dmg::Impact | Dmg::Corruption | Dmg::Metal, 3, 7, 0.28f, 0.16f, 0.05f, 1.5f,
					DeathKind::Sparks, PhaseAction::None, kOff, kOff, kOff);
				d.solid = true;
				d.granular = true;
				d.sparks = true;
				d.emitLiquid = false;
				d.hp = 135.0f;
				DeriveGpu(d);
				alias(ResourceId::Vytinium, "vy");
				morph(ResourceId::Vytinium, acid, 0.12f);
				morph(ResourceId::Vytinium, lava, 0.14f);
			}
			{
				auto& d = stamp(ResourceId::Caelumite, static_cast<std::uint32_t>(M::Glass), "caelumite", 0.78f, 0.88f, 0.95f);
				ApplyPhys(
					ResourceId::Caelumite, 0.85f, 0.00f, 0.00f, 0.45f, 0.20f, kNo, kNo, kNo, kNo,
					Dmg::Arcane | Dmg::Void | Dmg::Impact, 8, 16, 0.58f, 0.10f, 0.08f, 0.0f,
					DeathKind::Crystal, PhaseAction::PhaseFluid, 0.55f, 0.70f, kOff);
				d.solid = true;
				d.granular = true;
				d.shatter = true;
				d.phaseFluid = true;
				d.emitLiquid = false;
				d.hp = 20.0f;
				DeriveGpu(d);
				alias(ResourceId::Caelumite, "ct");
			}
			{
				g_state.defs[ResourceId::AqueousHematite].name = "aqueous_hematite";
				g_state.defs[ResourceId::AqueousHematite].builtin = true;
				AddName(ResourceId::AqueousHematite, "aqueous_hematite", false);
				AddName(ResourceId::AqueousHematite, "aq", true);
				const std::uint32_t ids[]{ mag, water };
				const float         wt[]{ 0.70f, 0.30f };
				BlendFromParents(ResourceId::AqueousHematite, ids, wt, 2, true);
				auto& d = g_state.defs[ResourceId::AqueousHematite];
				d.solid = false;
				d.gas = false;
				d.granular = false;
				d.emitLiquid = true;
				d.albedoR = 0.55f;
				d.albedoG = 0.22f;
				d.albedoB = 0.16f;
			}

			struct Org
			{
				std::uint32_t id;
				const char*   name;
				std::uint32_t like;
				float         r, g, b;
				bool          liquid;
				bool          tissue;
			};
			const Org orgs[] = {
				{ ResourceId::Adhesive, "adhesive", static_cast<std::uint32_t>(M::Tar), 0.42f, 0.32f, 0.18f, true, false },
				{ ResourceId::AminoAcids, "amino_acids", static_cast<std::uint32_t>(M::Sludge), 0.62f, 0.70f, 0.48f, true, false },
				{ ResourceId::Analgesic, "analgesic", static_cast<std::uint32_t>(M::Gel), 0.85f, 0.88f, 0.92f, true, false },
				{ ResourceId::Antimicrobial, "antimicrobial", static_cast<std::uint32_t>(M::Gel), 0.55f, 0.78f, 0.62f, true, false },
				{ ResourceId::Aromatic, "aromatic", static_cast<std::uint32_t>(M::Volatile), 0.78f, 0.62f, 0.40f, true, false },
				{ ResourceId::Biosuppressant, "biosuppressant", static_cast<std::uint32_t>(M::Sludge), 0.28f, 0.32f, 0.22f, true, false },
				{ ResourceId::Cosmetic, "cosmetic", static_cast<std::uint32_t>(M::Gel), 0.88f, 0.72f, 0.78f, true, false },
				{ ResourceId::Fiber, "fiber", WorldId::Cloth, 0.72f, 0.68f, 0.55f, false, false },
				{ ResourceId::Hallucinogen, "hallucinogen", static_cast<std::uint32_t>(M::Volatile), 0.62f, 0.38f, 0.72f, true, false },
				{ ResourceId::Hypercatalyst, "hypercatalyst", acid, 0.92f, 0.55f, 0.22f, true, false },
				{ ResourceId::Immunostimulant, "immunostimulant", static_cast<std::uint32_t>(M::Gel), 0.45f, 0.72f, 0.85f, true, false },
				{ ResourceId::Lubricant, "lubricant", oil, 0.55f, 0.52f, 0.28f, true, false },
				{ ResourceId::LuxuryTextile, "luxury_textile", WorldId::Cloth, 0.55f, 0.22f, 0.32f, false, false },
				{ ResourceId::Membrane, "membrane", static_cast<std::uint32_t>(M::Slime), 0.72f, 0.78f, 0.62f, true, true },
				{ ResourceId::MemorySubstrate, "memory_substrate", static_cast<std::uint32_t>(M::Gel), 0.32f, 0.48f, 0.62f, true, false },
				{ ResourceId::MetabolicAgent, "metabolic_agent", static_cast<std::uint32_t>(M::Sludge), 0.48f, 0.58f, 0.32f, true, false },
				{ ResourceId::Neurologic, "neurologic", static_cast<std::uint32_t>(M::Gel), 0.72f, 0.55f, 0.82f, true, false },
				{ ResourceId::Nutrient, "nutrient", static_cast<std::uint32_t>(M::Sludge), 0.62f, 0.48f, 0.28f, true, false },
				{ ResourceId::Ornamental, "ornamental", static_cast<std::uint32_t>(M::Glass), 0.82f, 0.68f, 0.42f, false, false },
				{ ResourceId::Pigment, "pigment", static_cast<std::uint32_t>(M::Sludge), 0.55f, 0.22f, 0.48f, true, false },
				{ ResourceId::Polymer, "polymer", static_cast<std::uint32_t>(M::Plastic), 0.70f, 0.72f, 0.68f, false, false },
				{ ResourceId::Sealant, "sealant", static_cast<std::uint32_t>(M::Tar), 0.28f, 0.28f, 0.30f, true, false },
				{ ResourceId::Sedative, "sedative", static_cast<std::uint32_t>(M::Gel), 0.48f, 0.55f, 0.72f, true, false },
				{ ResourceId::Solvent, "solvent", static_cast<std::uint32_t>(M::Volatile), 0.88f, 0.90f, 0.72f, true, false },
				{ ResourceId::Spice, "spice", static_cast<std::uint32_t>(M::Sand), 0.72f, 0.42f, 0.18f, false, false },
				{ ResourceId::Stimulant, "stimulant", static_cast<std::uint32_t>(M::Volatile), 0.92f, 0.78f, 0.32f, true, false },
				{ ResourceId::Structural, "structural", static_cast<std::uint32_t>(M::Bone), 0.62f, 0.58f, 0.48f, false, false },
				{ ResourceId::Toxin, "toxin", acid, 0.42f, 0.72f, 0.28f, true, false },
				{ ResourceId::Spidroin, "high_tensile_spidroin", WorldId::Cloth, 0.88f, 0.86f, 0.78f, false, false },
				{ ResourceId::GastronomicDelight, "gastronomic_delight", WorldId::Honey, 0.82f, 0.48f, 0.22f, true, false },
			};
			for (const auto& o : orgs) {
				auto& d = stamp(o.id, o.like, o.name, o.r, o.g, o.b);
				d.tissue = o.tissue;
				d.emitLiquid = o.liquid;
				d.gas = false;
				if (!o.liquid) {
					d.granular = true;
					d.solid = o.id == ResourceId::Ornamental || o.id == ResourceId::Polymer ||
					          o.id == ResourceId::Structural;
					d.emitLiquid = false;
				} else {
					d.granular = false;
					d.solid = false;
				}
				harvest(o.id, o.name);
			}
			alias(ResourceId::Adhesive, "glue");
			alias(ResourceId::Fiber, "plant_fiber");
			alias(ResourceId::Lubricant, "bio_lube");
			alias(ResourceId::Ornamental, "ornamental_material");
			alias(ResourceId::Spidroin, "spidroin");
			alias(ResourceId::Spidroin, "high-tensile-spidroin");
			alias(ResourceId::Spidroin, "high-tensile_spidroin");
			alias(ResourceId::Spidroin, "high-tensile spidroin");
			alias(ResourceId::Polymer, "organic_polymer");
			alias(ResourceId::Structural, "structural_material");
			alias(ResourceId::GastronomicDelight, "alien_gastronomic_delight");

			gpuSelf(ResourceId::Alkanes, ember, ember);
			gpuSelf(ResourceId::Lubricant, ember, ember);
			gpuSelf(ResourceId::Lubricant, lava, ember);
			gpuSelf(ResourceId::Solvent, ember, ember);
			gpuSelf(ResourceId::Aromatic, ember, ember);
			gpuSelf(ResourceId::Stimulant, ember, ember);
			gpuSelf(ResourceId::Fiber, lava, ember);
			gpuSelf(ResourceId::LuxuryTextile, lava, ember);
			gpuSelf(ResourceId::Toxin, flesh, kReactDie);
			gpuSelf(ResourceId::Hypercatalyst, metal, kReactDie);
			morph(ResourceId::Adhesive, water, 0.08f);
			morph(ResourceId::Sealant, water, 0.06f);
			morph(ResourceId::Lubricant, lava, 0.22f);
			morph(ResourceId::Toxin, flesh, 0.20f);
			morph(ResourceId::Solvent, oil, 0.12f);
			morph(ResourceId::Nutrient, water, 0.08f);
			morph(ResourceId::Fiber, lava, 0.28f);

			{
				g_state.defs[ResourceId::QuarkTissues].name = "quark_degenerate_tissues";
				g_state.defs[ResourceId::QuarkTissues].builtin = true;
				AddName(ResourceId::QuarkTissues, "quark_degenerate_tissues", false);
				AddName(ResourceId::QuarkTissues, "quark_tissue", true);
				AddName(ResourceId::QuarkTissues, "quark-degenerate-tissues", true);
				AddName(ResourceId::QuarkTissues, "quark-degenerate tissues", true);
				const std::uint32_t ids[]{ flesh, AnomalyId::ExoticMatter };
				const float         wt[]{ 0.55f, 0.45f };
				BlendFromParents(ResourceId::QuarkTissues, ids, wt, 2, true);
				auto& d = g_state.defs[ResourceId::QuarkTissues];
				d.tissue = true;
				d.hide = true;
				harvest(ResourceId::QuarkTissues, "quark_tissue");
			}

			{
				auto& d = stamp(ResourceId::IsotopicCoolant, water, "isotopic_coolant", 0.55f, 0.82f, 0.92f);
				ApplyPhys(
					ResourceId::IsotopicCoolant, 1.08f, 0.35f, 0.20f, 0.25f, 0.00f, -40.0f, -40.0f, 85.0f, kNo,
					Dmg::Frost | Dmg::Chill, 6, 12, 0.50f, 0.06f, 0.03f, 0.0f,
					DeathKind::Crystal, PhaseAction::Crystallize, 0.35f, kOff, kOff);
				d.emitLiquid = true;
				gpuSelf(ResourceId::IsotopicCoolant, lava, mist);
				morph(ResourceId::IsotopicCoolant, lava, 0.24f);
			}
			{
				auto& d = stamp(ResourceId::Monopropellant, static_cast<std::uint32_t>(M::Volatile), "monopropellant", 0.72f, 0.82f, 0.55f);
				ApplyPhys(
					ResourceId::Monopropellant, 0.82f, 0.22f, 0.12f, 0.05f, 0.00f, kNo, kNo, 60.0f, 20.0f,
					Dmg::Fire, 8, 16, 0.60f, 0.12f, 0.08f, 0.0f,
					DeathKind::Flash, PhaseAction::Ignite, kOff, 0.78f, kOff);
				d.emitLiquid = true;
				gpuSelf(ResourceId::Monopropellant, ember, ember);
				gpuSelf(ResourceId::Monopropellant, lava, ember);
				morph(ResourceId::Monopropellant, lava, 0.32f);
			}
		}
