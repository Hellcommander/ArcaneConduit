		// Compiled IUPAC elements (ElementId 280–397). Wikipedia densities /
		// melt / boil. Not Base= overlays — silicon is not sand, chlorine is
		// not bleach, carbon is not carbon_fiber.
		void SeedWorldElements()
		{
			using M = Emit::Material;
			constexpr auto kNo = kNoTemp;
			constexpr auto kOff = kNoThreshold;
			const auto water = static_cast<std::uint32_t>(M::Water);
			const auto lava = static_cast<std::uint32_t>(M::Lava);
			const auto acid = static_cast<std::uint32_t>(M::Acid);
			const auto ember = static_cast<std::uint32_t>(M::Ember);
			const auto mist = static_cast<std::uint32_t>(M::Mist);
			const auto flesh = static_cast<std::uint32_t>(M::Flesh);

			struct El
			{
				std::uint8_t z;
				const char*  sym;
				const char*  name;
				float        rho;
				float        meltK;
				float        boilK;
			};
			static constexpr El kEl[] = {
				{ 1, "H", "hydrogen", 8.988e-05f, 14.01f, 20.28f },
				{ 2, "He", "helium", 0.0001785f, 0.0f, 4.22f },
				{ 3, "Li", "lithium", 0.534f, 453.69f, 1560.0f },
				{ 4, "Be", "beryllium", 1.85f, 1560.0f, 2742.0f },
				{ 5, "B", "boron", 2.34f, 2349.0f, 4200.0f },
				{ 6, "C", "carbon", 2.267f, 4000.0f, 4300.0f },
				{ 7, "N", "nitrogen", 0.0012506f, 63.15f, 77.36f },
				{ 8, "O", "oxygen", 0.001429f, 54.36f, 90.2f },
				{ 9, "F", "fluorine", 0.001696f, 53.53f, 85.03f },
				{ 10, "Ne", "neon", 0.0009002f, 24.56f, 27.07f },
				{ 11, "Na", "sodium", 0.968f, 370.87f, 1156.0f },
				{ 12, "Mg", "magnesium", 1.738f, 923.0f, 1363.0f },
				{ 13, "Al", "aluminum", 2.7f, 933.47f, 2792.0f },
				{ 14, "Si", "silicon", 2.329f, 1687.0f, 3538.0f },
				{ 15, "P", "phosphorus", 1.823f, 317.3f, 550.0f },
				{ 16, "S", "sulfur", 2.07f, 388.36f, 717.87f },
				{ 17, "Cl", "chlorine", 0.0032f, 171.6f, 239.11f },
				{ 18, "Ar", "argon", 0.001784f, 83.8f, 87.3f },
				{ 19, "K", "potassium", 0.89f, 336.53f, 1032.0f },
				{ 20, "Ca", "calcium", 1.55f, 1115.0f, 1757.0f },
				{ 21, "Sc", "scandium", 2.985f, 1814.0f, 3109.0f },
				{ 22, "Ti", "titanium", 4.506f, 1941.0f, 3560.0f },
				{ 23, "V", "vanadium", 6.11f, 2183.0f, 3680.0f },
				{ 24, "Cr", "chromium", 7.15f, 2180.0f, 2944.0f },
				{ 25, "Mn", "manganese", 7.21f, 1519.0f, 2334.0f },
				{ 26, "Fe", "iron", 7.874f, 1811.0f, 3134.0f },
				{ 27, "Co", "cobalt", 8.9f, 1768.0f, 3200.0f },
				{ 28, "Ni", "nickel", 8.908f, 1728.0f, 3186.0f },
				{ 29, "Cu", "copper", 8.96f, 1357.77f, 2835.0f },
				{ 30, "Zn", "zinc", 7.14f, 692.88f, 1180.0f },
				{ 31, "Ga", "gallium", 5.91f, 302.91f, 2673.0f },
				{ 32, "Ge", "germanium", 5.323f, 1211.4f, 3106.0f },
				{ 33, "As", "arsenic", 5.727f, 1090.0f, 887.0f },
				{ 34, "Se", "selenium", 4.81f, 453.0f, 958.0f },
				{ 35, "Br", "bromine", 3.1028f, 265.8f, 332.0f },
				{ 36, "Kr", "krypton", 0.003749f, 115.79f, 119.93f },
				{ 37, "Rb", "rubidium", 1.532f, 312.46f, 961.0f },
				{ 38, "Sr", "strontium", 2.64f, 1050.0f, 1655.0f },
				{ 39, "Y", "yttrium", 4.472f, 1799.0f, 3609.0f },
				{ 40, "Zr", "zirconium", 6.52f, 2128.0f, 4682.0f },
				{ 41, "Nb", "niobium", 8.57f, 2750.0f, 5017.0f },
				{ 42, "Mo", "molybdenum", 10.28f, 2896.0f, 4912.0f },
				{ 43, "Tc", "technetium", 11.0f, 2430.0f, 4538.0f },
				{ 44, "Ru", "ruthenium", 12.45f, 2607.0f, 4423.0f },
				{ 45, "Rh", "rhodium", 12.41f, 2237.0f, 3968.0f },
				{ 46, "Pd", "palladium", 12.023f, 1828.05f, 3236.0f },
				{ 47, "Ag", "silver", 10.49f, 1234.93f, 2435.0f },
				{ 48, "Cd", "cadmium", 8.65f, 594.22f, 1040.0f },
				{ 49, "In", "indium", 7.31f, 429.75f, 2345.0f },
				{ 50, "Sn", "tin", 7.265f, 505.08f, 2875.0f },
				{ 51, "Sb", "antimony", 6.697f, 903.78f, 1860.0f },
				{ 52, "Te", "tellurium", 6.24f, 722.66f, 1261.0f },
				{ 53, "I", "iodine", 4.933f, 386.85f, 457.4f },
				{ 54, "Xe", "xenon", 0.005894f, 161.4f, 165.03f },
				{ 55, "Cs", "caesium", 1.93f, 301.59f, 944.0f },
				{ 56, "Ba", "barium", 3.51f, 1000.0f, 2170.0f },
				{ 57, "La", "lanthanum", 6.162f, 1193.0f, 3737.0f },
				{ 58, "Ce", "cerium", 6.77f, 1068.0f, 3716.0f },
				{ 59, "Pr", "praseodymium", 6.77f, 1208.0f, 3793.0f },
				{ 60, "Nd", "neodymium", 7.01f, 1297.0f, 3347.0f },
				{ 61, "Pm", "promethium", 7.26f, 1315.0f, 3273.0f },
				{ 62, "Sm", "samarium", 7.52f, 1345.0f, 2067.0f },
				{ 63, "Eu", "europium", 5.244f, 1099.0f, 1802.0f },
				{ 64, "Gd", "gadolinium", 7.9f, 1585.0f, 3546.0f },
				{ 65, "Tb", "terbium", 8.23f, 1629.0f, 3503.0f },
				{ 66, "Dy", "dysprosium", 8.54f, 1680.0f, 2840.0f },
				{ 67, "Ho", "holmium", 8.79f, 1734.0f, 2993.0f },
				{ 68, "Er", "erbium", 9.066f, 1802.0f, 3141.0f },
				{ 69, "Tm", "thulium", 9.32f, 1818.0f, 2223.0f },
				{ 70, "Yb", "ytterbium", 6.9f, 1097.0f, 1469.0f },
				{ 71, "Lu", "lutetium", 9.841f, 1925.0f, 3675.0f },
				{ 72, "Hf", "hafnium", 13.31f, 2506.0f, 4876.0f },
				{ 73, "Ta", "tantalum", 16.69f, 3290.0f, 5731.0f },
				{ 74, "W", "tungsten", 19.25f, 3695.0f, 6203.0f },
				{ 75, "Re", "rhenium", 21.02f, 3459.0f, 5869.0f },
				{ 76, "Os", "osmium", 22.59f, 3306.0f, 5285.0f },
				{ 77, "Ir", "iridium", 22.56f, 2719.0f, 4701.0f },
				{ 78, "Pt", "platinum", 21.45f, 2041.4f, 4098.0f },
				{ 79, "Au", "gold", 19.3f, 1337.33f, 3129.0f },
				{ 80, "Hg", "mercury", 13.534f, 234.43f, 629.88f },
				{ 81, "Tl", "thallium", 11.85f, 577.0f, 1746.0f },
				{ 82, "Pb", "lead", 11.34f, 600.61f, 2022.0f },
				{ 83, "Bi", "bismuth", 9.78f, 544.7f, 1837.0f },
				{ 84, "Po", "polonium", 9.196f, 527.0f, 1235.0f },
				{ 85, "At", "astatine", 8.93f, 575.0f, 610.0f },
				{ 86, "Rn", "radon", 0.00973f, 202.0f, 211.3f },
				{ 87, "Fr", "francium", 2.48f, 281.0f, 890.0f },
				{ 88, "Ra", "radium", 5.5f, 973.0f, 2010.0f },
				{ 89, "Ac", "actinium", 10.0f, 1323.0f, 3471.0f },
				{ 90, "Th", "thorium", 11.7f, 2115.0f, 5061.0f },
				{ 91, "Pa", "protactinium", 15.37f, 1841.0f, 4300.0f },
				{ 92, "U", "uranium", 19.1f, 1405.3f, 4404.0f },
				{ 93, "Np", "neptunium", 20.45f, 917.0f, 4273.0f },
				{ 94, "Pu", "plutonium", 19.85f, 912.5f, 3501.0f },
				{ 95, "Am", "americium", 12.0f, 1449.0f, 2880.0f },
				{ 96, "Cm", "curium", 13.51f, 1613.0f, 3383.0f },
				{ 97, "Bk", "berkelium", 14.78f, 1259.0f, 2900.0f },
				{ 98, "Cf", "californium", 15.1f, 1173.0f, 1743.0f },
				{ 99, "Es", "einsteinium", 8.84f, 1133.0f, 1269.0f },
				{ 100, "Fm", "fermium", 9.7f, 1125.0f, 0.0f },
				{ 101, "Md", "mendelevium", 10.3f, 1100.0f, 0.0f },
				{ 102, "No", "nobelium", 9.9f, 1100.0f, 0.0f },
				{ 103, "Lr", "lawrencium", 14.4f, 1900.0f, 0.0f },
				{ 104, "Rf", "rutherfordium", 17.0f, 2400.0f, 5800.0f },
				{ 105, "Db", "dubnium", 21.6f, 0.0f, 0.0f },
				{ 106, "Sg", "seaborgium", 23.5f, 0.0f, 0.0f },
				{ 107, "Bh", "bohrium", 26.5f, 0.0f, 0.0f },
				{ 108, "Hs", "hassium", 28.0f, 0.0f, 0.0f },
				{ 109, "Mt", "meitnerium", 27.5f, 0.0f, 0.0f },
				{ 110, "Ds", "darmstadtium", 26.5f, 0.0f, 0.0f },
				{ 111, "Rg", "roentgenium", 23.0f, 0.0f, 0.0f },
				{ 112, "Cn", "copernicium", 14.0f, 283.0f, 340.0f },
				{ 113, "Nh", "nihonium", 16.0f, 700.0f, 1400.0f },
				{ 114, "Fl", "flerovium", 11.4f, 284.0f, 0.0f },
				{ 115, "Mc", "moscovium", 13.5f, 700.0f, 1400.0f },
				{ 116, "Lv", "livermorium", 12.9f, 700.0f, 1100.0f },
				{ 117, "Ts", "tennessine", 7.2f, 700.0f, 883.0f },
				{ 118, "Og", "oganesson", 7.0f, 325.0f, 450.0f },
			};
			static_assert(std::size(kEl) == ElementId::Count);
			static_assert(ElementId::Last - ElementId::First + 1 == ElementId::Count);

			auto kToC = [](float a_k) -> float {
				return a_k > 1.0f ? a_k - 273.15f : kNo;
			};
			auto isAlkali = [](std::uint32_t z) {
				return z == 3 || z == 11 || z == 19 || z == 37 || z == 55 || z == 87;
			};
			auto isAlkE = [](std::uint32_t z) {
				return z == 4 || z == 12 || z == 20 || z == 38 || z == 56 || z == 88;
			};
			auto isHal = [](std::uint32_t z) {
				return z == 9 || z == 17 || z == 35 || z == 53 || z == 85 || z == 117;
			};
			auto isNoble = [](std::uint32_t z) {
				return z == 2 || z == 10 || z == 18 || z == 36 || z == 54 || z == 86 || z == 118;
			};
			auto isFuel = [](std::uint32_t z) {
				return z == 1 || z == 6 || z == 15 || z == 16 || z == 34;
			};
			auto isNobleM = [](std::uint32_t z) {
				return z == 44 || z == 45 || z == 46 || z == 47 || z == 76 || z == 77 || z == 78 || z == 79;
			};
			auto isAcidDie = [&](std::uint32_t z) {
				if (isAlkali(z) || isAlkE(z)) {
					return true;
				}
				switch (z) {
				case 13:
				case 25:
				case 26:
				case 27:
				case 28:
				case 30:
				case 31:
				case 48:
				case 49:
				case 50:
				case 81:
				case 82:
					return true;
				default:
					return false;
				}
			};
			auto isSemi = [](std::uint32_t z) {
				return z == 5 || z == 14 || z == 32 || z == 33 || z == 51 || z == 52;
			};
			auto isGas = [&](std::uint32_t z, float rho) {
				if (isNoble(z) || z == 1 || z == 7 || z == 8 || z == 9 || z == 17) {
					return true;
				}
				return rho > 0.0f && rho < 0.05f;
			};
			auto isLiq = [](std::uint32_t z) {
				return z == 35 || z == 80 || z == 112;
			};
			auto isMetal = [&](std::uint32_t z, float rho) {
				if (isGas(z, rho) || isHal(z) || isFuel(z) || isSemi(z) || z == 7 || z == 8) {
					return false;
				}
				if (z == 6) {
					return false;
				}
				return true;
			};

			auto morph = [&](std::uint32_t a, std::uint32_t b, float delta) {
				g_state.reactions[PackPair(a, b)] = delta;
			};
			auto gpuSelf = [&](std::uint32_t self, std::uint32_t other, std::uint32_t becomes) {
				if (becomes != kReactNone) {
					g_state.particleReact[self * kMaxSlots + other] = becomes;
				}
			};

			const auto likeMetal = static_cast<std::uint32_t>(M::Metal);
			const auto likeWater = static_cast<std::uint32_t>(M::Water);
			const auto likeMist = static_cast<std::uint32_t>(M::Mist);
			const auto likeCeramic = static_cast<std::uint32_t>(M::Ceramic);

			for (const auto& e : kEl) {
				const auto id = ElementId::Slot(e.z);
				if (id == 0 || id >= kMaxSlots) {
					continue;
				}
				const bool gas = isGas(e.z, e.rho);
				const bool liq = !gas && isLiq(e.z);
				const bool semi = isSemi(e.z);
				const bool metalish = isMetal(e.z, e.rho);
				const auto like = gas ? likeMist : (liq ? likeWater : (semi ? likeCeramic : likeMetal));
				auto& d = g_state.defs[id];
				d = g_state.defs[like];
				d.builtin = true;
				d.defined = true;
				g_state.sectionApplied[id] = true;

				const auto nameKey = Lower(e.name);
				const bool nameTaken = g_state.names.find(nameKey) != g_state.names.end();
				if (nameTaken) {
					d.name = std::string{ "element_" } + Lower(e.sym);
				} else {
					d.name = nameKey;
				}

				float dens = 1.0f;
				if (gas) {
					dens = std::clamp(e.rho * 400.0f, 0.06f, 0.22f);
				} else if (liq) {
					dens = std::clamp(e.rho, 0.40f, 2.75f);
				} else {
					dens = std::clamp(2.50f * (std::max(e.rho, 0.40f) / 7.87f), 0.45f, 2.75f);
				}

				float visc = gas ? 0.04f : (liq ? 0.22f : 0.0f);
				float tens = gas ? 0.02f : (liq ? 0.18f : 0.0f);
				float cond = 0.08f;
				if (metalish) {
					cond = isNobleM(e.z) ? 0.90f : 0.72f;
				}
				if (e.z == 6) {
					cond = 0.55f;
				}
				if (gas || isHal(e.z)) {
					cond = isHal(e.z) ? 0.12f : 0.02f;
				}
				float mag = 0.0f;
				if (e.z == 26 || e.z == 27 || e.z == 28) {
					mag = 0.90f;
				} else if (e.z == 64 || e.z == 66) {
					mag = 0.80f;
				}

				const auto meltC = kToC(e.meltK);
				const auto vapC = kToC(e.boilK);
				float ignite = kNo;
				if (isFuel(e.z) || isAlkali(e.z)) {
					ignite = isAlkali(e.z) ? 40.0f : 220.0f;
				}
				std::uint32_t dmg = Dmg::Impact;
				if (metalish) {
					dmg |= Dmg::Metal;
				}
				if (isFuel(e.z) || isAlkali(e.z) || isHal(e.z)) {
					dmg |= Dmg::Fire;
				}
				if (e.z >= 89) {
					dmg |= Dmg::Corruption;
				}
				if (isHal(e.z)) {
					dmg |= Dmg::Arcane;
				}

				float hp = 48.0f;
				if (isAlkali(e.z) || gas) {
					hp = 8.0f;
				} else if (e.z >= 95) {
					hp = 10.0f;
				} else if (e.rho >= 15.0f) {
					hp = 130.0f;
				} else if (semi) {
					hp = 28.0f;
				}

				const auto death = gas || isFuel(e.z) || isAlkali(e.z)
					? DeathKind::Flash
					: (metalish ? DeathKind::Sparks : DeathKind::Motes);
				auto phase = PhaseAction::None;
				if (gas) {
					phase = PhaseAction::PhaseFluid;
				} else if (isFuel(e.z) || isAlkali(e.z)) {
					phase = PhaseAction::Ignite;
				} else if (metalish && cond > 0.6f) {
					phase = PhaseAction::ChainLink;
				}

				float residue = 0.0f;
				if (e.z >= 95) {
					residue = std::clamp(8.0f - static_cast<float>(e.z - 95) * 0.35f, 1.2f, 8.0f);
				}

				ApplyPhys(
					id, dens, visc, tens, cond, mag, gas ? meltC : kNo, meltC, vapC, ignite, dmg,
					gas ? 10 : 4, gas ? 20 : 10, gas ? 0.70f : 0.32f, 0.10f, 0.04f, residue,
					death, phase, kOff, isFuel(e.z) ? 0.45f : kOff, mag > 0.5f ? 0.35f : kOff);

				d.solid = !gas && !liq;
				d.gas = gas;
				d.granular = !gas && !liq;
				d.emitLiquid = true;
				d.tissue = false;
				d.hide = false;
				d.sparks = metalish && !isAlkali(e.z);
				d.shatter = semi || e.z == 6;
				if (e.rho >= 19.0f) {
					d.impulse = 2.0f;
				} else if (gas) {
					d.impulse = 4.5f;
					d.spread = 1.35f;
				}

				if (gas) {
					d.albedoR = 0.78f;
					d.albedoG = 0.88f;
					d.albedoB = 0.95f;
					if (isHal(e.z)) {
						d.albedoR = 0.55f;
						d.albedoG = 0.92f;
						d.albedoB = 0.40f;
					}
				} else if (liq && e.z == 35) {
					d.albedoR = 0.62f;
					d.albedoG = 0.18f;
					d.albedoB = 0.12f;
				} else if (isNobleM(e.z) || e.z == 79) {
					d.albedoR = 0.86f;
					d.albedoG = 0.72f;
					d.albedoB = 0.28f;
				} else if (e.z >= 89) {
					d.albedoR = 0.42f;
					d.albedoG = 0.48f;
					d.albedoB = 0.28f;
				} else if (e.z == 6) {
					d.albedoR = 0.18f;
					d.albedoG = 0.18f;
					d.albedoB = 0.20f;
				} else {
					const float t = std::clamp(e.rho / 22.0f, 0.0f, 1.0f);
					d.albedoR = 0.70f - t * 0.32f;
					d.albedoG = 0.70f - t * 0.30f;
					d.albedoB = 0.72f - t * 0.28f;
				}

				DeriveGpu(d);
				if (gas) {
					d.gravMul = std::clamp(dens, 0.05f, 0.35f);
					d.air = 0.988f;
				}

				AddName(id, d.name, false);
				AddName(id, e.sym, true);
				AddName(id, std::string{ "element_" } + std::to_string(e.z), true);
				AddName(id, std::string{ "z" } + std::to_string(e.z), true);
			}

			AddName(ElementId::Slot(6), "graphite", true);
			AddName(ElementId::Slot(15), "whitephosphorus", true);
			AddName(ElementId::Slot(16), "sulphur", true);
			AddName(ElementId::Slot(55), "cesium", true);

			for (const auto& e : kEl) {
				const auto id = ElementId::Slot(e.z);
				if (isAcidDie(e.z)) {
					gpuSelf(id, acid, kReactDie);
					morph(id, acid, isAlkali(e.z) ? 0.28f : 0.16f);
				}
				if (isAlkali(e.z)) {
					gpuSelf(id, water, kReactDie);
					gpuSelf(water, id, mist);
					morph(id, water, 0.32f);
					gpuSelf(id, lava, ember);
					gpuSelf(id, ember, ember);
				}
				if (isAlkE(e.z)) {
					morph(id, water, 0.14f);
					morph(id, acid, 0.20f);
				}
				if (isFuel(e.z) || e.z == 1) {
					gpuSelf(id, ember, ember);
					gpuSelf(id, lava, ember);
					morph(id, lava, 0.28f);
				}
				if (isHal(e.z)) {
					morph(id, water, 0.14f);
					morph(id, flesh, 0.22f);
					gpuSelf(flesh, id, kReactDie);
					if (e.z == 9 || e.z == 17) {
						gpuSelf(id, likeMetal, kReactDie);
						morph(id, likeMetal, 0.18f);
						gpuSelf(WorldId::Steel, id, kReactDie);
						morph(WorldId::Steel, id, 0.16f);
					}
				}
				if (e.z >= 89 && e.z <= 94) {
					morph(id, acid, 0.12f);
					morph(id, lava, 0.14f);
				}
				if (e.z >= 95) {
					gpuSelf(id, lava, mist);
					morph(id, lava, 0.22f);
				}
			}
		}
