#include "RiftVisuals.h"
#include "Air.h"
#include "Aetherguard.h"
#include "AlchemyBind.h"
#include "Brewing.h"
#include "Audio.h"
#include "Sway.h"
#include "Anchorage.h"
#include "BiomeMaps.h"
#include "RiftDungeon.h"
#include "BodyMaterial.h"
#include "Hydromeycel.h"
#include "IronShell.h"
#include "Cryosil.h"
#include "Myconidra.h"
#include "SporeFlier.h"
#include "Mycohydra.h"
#include "Burrowback.h"
#include "FogWisp.h"
#include "XenoBrain.h"
#include "BoneGarden.h"
#include "Angel.h"
#include "Bloom.h"
#include "Boost.h"
#include "Casters.h"
#include "SurfaceMesh.h"
#include "RoboKitten.h"
#include "Conduit.h"
#include "ConduitClone.h"
#include "ConduitVisuals.h"
#include "Config.h"
#include "ChaosBalls.h"
#include "Cloak.h"
#include "ArcPath.h"
#include "ConductorStream.h"
#include "LightningOrb.h"
#include "Voltspike.h"
#include "ArcingBolt.h"
#include "Frostwall.h"
#include "Havok.h"
#include "ElectricOrb.h"
#include "MiniTwister.h"
#include "CatchProjectile.h"
#include "ReflectEnergy.h"
#include "BurgeoningGrowth.h"
#include "HostOfChains.h"
#include "ShadowVortex.h"
#include "ElectricCharge.h"
#include "NeedleShower.h"
#include "MagneticTwister.h"
#include "Shrinkwarp.h"
#include "DimRift.h"
#include "Meteorite.h"
#include "MagmaOrb.h"
#include "VineOrb.h"
#include "DragonBreath.h"
#include "ChargedRunes.h"
#include "HollowBurst.h"
#include "Wildmagic.h"
#include "Behaviour.h"
#include "ChargeMode.h"
#include "AimTune.h"
#include "GripArchetype.h"
#include "PlaceAim.h"
#include "MagiTechRuntime.h"
#include "Hydra.h"
#include "ClusterBomb.h"
#include "Piercing.h"
#include "Forking.h"
#include "Splitter.h"
#include "DevouringChaos.h"
#include "GravityMatrix.h"
#include "EnergyLeach.h"
#include "Storm.h"
#include "Groundburst.h"
#include "Shadowphase.h"
#include "Seeking.h"
#include "LobbingGrenade.h"
#include "Spirally.h"
#include "Twining.h"
#include "Nova.h"
#include "Orbit.h"
#include "SpiralCold.h"
#include "Construct.h"
#include "Device.h"
#include "WarpStrike.h"
#include "PhantomStrike.h"
#include "Apotheosis.h"
#include "VoidSlice.h"
#include "StrafingStrikes.h"
#include "RatSwarm.h"
#include "DualCast.h"
#include "Essence.h"
#include "Field.h"
#include "FrameBudget.h"
#include "Vortex.h"
#include "Flail.h"
#include "FlameLance.h"
#include "SummonCapture.h"
#include "ImportedSpellRuntime.h"
#include "MagiTechRuntime.h"
#include "Flight.h"
#include "AstralRuntime.h"
#include "Flora.h"
#include "Gravity.h"
#include "Horror.h"
#include "Host.h"
#include "Amalgam.h"
#include "Imbue.h"
#include "Input.h"
#include "KeyConflicts.h"
#include "Liquid.h"
#include "Hydro.h"
#include "Mortar.h"
#include "MaterialFx.h"
#include "Saw.h"
#include "Horology.h"
#include "SteamCone.h"
#include "Ratchet.h"
#include "Cograil.h"
#include "Glyph.h"
#include "WatchRune.h"
#include "Lane.h"
#include "StarSpike.h"
#include "Umbra.h"
#include "Stake.h"
#include "Prism.h"
#include "CryoCrust.h"
#include "TacticsDash.h"
#include "BreachMark.h"
#include "TracerNet.h"
#include "PilotSeal.h"
#include "GravTether.h"
#include "Lattice.h"
#include "SlowTime.h"
#include "SurfaceFlow.h"
#include "Telekinesis.h"
#include "Kinetics.h"
#include "LandSegments.h"
#include "TerrainOverlay.h"
#include "WaveField.h"
#include "Wetness.h"
#include "LiveProjectile.h"
#include "MagiTechMech.h"
#include "Thornblight.inl"
#include "Motion.h"
#include "NonLethal.h"
#include "Overheat.h"
#include "Persistence.h"
#include "PlanetContext.h"
#include "Portal.h"
#include "Rad.h"
#include "Records.h"
#include "Repair.h"
#include "Spells.h"
#include "StaticMark.h"
#include "Targeting.h"
#include "Templates.h"
#include "Tether.h"
#include "Triggers.h"
#include "VmBridge.h"
#include "VisualFx.h"
#include "SpellArt.inl"
#include "Ward.h"
#include "Wave.h"

#include "Util/MainThread.h"
#include "Util/Memory.h"
#include "Util/SigScan.h"
#include "Util/TickProfile.h"
#include "Util/WorldGate.h"

#include "REX/LOG.h"

#include <algorithm>
#include <chrono>

namespace ARC
{
	namespace
	{
		void RegisterPhysicsTick()
		{
			static bool registered = false;
			if (registered) {
				return;
			}
			registered = true;

			if (!SFCF::MainThread::Available()) {
				REX::WARN(
					"no SFSE task interface; tether reeling and impact damage will "
					"run on the Papyrus fallback tick instead.");
				return;
			}

			// Physics, AI, and TES objects stay on this tick. Heavy math that
			// only needs a snapshot goes through SFCF::Jobs::Submit(work, apply).
			SFCF::MainThread::PostPermanent([]() {
				using clock = std::chrono::steady_clock;
				static auto last = clock::now();

				const auto  now = clock::now();
				const float elapsed = std::chrono::duration<float>(now - last).count();
				last = now;

				// Hitch skip only. Do not raise small dt to 1/240 — that
				// speeds simulation at 240+ FPS. The quality scaler sheds
				// work when the moving-average frame time is over target.
				constexpr float kMaxFrame = 0.25f;
				if (elapsed <= 0.0f || elapsed > kMaxFrame) {
					Aetherguard::Reset();
					return;
				}

				const float seconds = std::min(elapsed, 1.0f / 15.0f);
				FrameBudget::BeginFrame(seconds);
				FrameBudget::ScopedTimer tick("tick");

				SFCF_TICK(Triggers::BeginFrame());
				SFCF_TICK(Targeting::BeginFrame());
				SFCF_TICK(AstralFire::BeginFrame());
				SFCF_TICK(ArcPath::BeginFrame());
				SFCF_TICK(PlanetContext::Update(seconds));
				TerrainOverlay::SetPlanet(PlanetContext::PlanetEditorID());
				{
					FrameBudget::ScopedTimer audio("audio");
					SFCF_TICK(Audio::Update());
				}
				{
					FrameBudget::ScopedTimer vis("visual");
					SFCF_TICK(VisualFx::Update(seconds));
					SFCF_TICK(SpellArt::Tick(seconds));
				}
				Input::BeginCastFrame();
				SFCF_TICK(Aetherguard::Update(elapsed));
				SFCF_TICK(ArcPath::Update(seconds));
				SFCF_TICK(DualCast::Update(seconds));
				SFCF_TICK(MagiTechRuntime::Update(seconds));
				if (const auto hud = MagiTechRuntime::TakeHud(); !hud.empty()) {
					(void)VmBridge::NotifyHud(hud.c_str());
				}
				LiveProjectile::SyncLoadout();
				SFCF_TICK(Brewing::Update(seconds));
				SFCF_TICK(Essence::Tick(Essence::PlayerActor(), seconds));
				SFCF_TICK(Tether::Update(seconds));
				SFCF_TICK(Bloom::Update(seconds));
				SFCF_TICK(Liquid::Update(seconds));
				SFCF_TICK(Hydro::Update(seconds));
				SFCF_TICK(Mortar::Update(seconds));
				SFCF_TICK(Host::Update(seconds));
				SFCF_TICK(Amalgam::Update(seconds));
				SFCF_TICK(SurfaceFlow::Update(seconds));
				SFCF_TICK(MaterialFx::Update(seconds));
				SFCF_TICK(BodyMaterial::Update(seconds));
				RiftVisuals::Begin();
				SFCF_TICK(Field::Update(seconds));
				{
					FrameBudget::ScopedTimer vortex("vortex");
					SFCF_TICK(Vortex::Update(seconds));
				}
				SFCF_TICK(Repair::Update(seconds));
				SFCF_TICK(Portal::Update(seconds));
				SFCF_TICK(DimRift::Update(seconds));
				RiftVisuals::Publish();
				SFCF_TICK(Device::Update(seconds));
				SFCF_TICK(RatSwarm::Update(seconds));
				SFCF_TICK(Flail::Update(seconds));
				SFCF_TICK(Twining::Update(seconds));
				SFCF_TICK(Flight::Update(seconds));
				SFCF_TICK(AstralFire::Update(seconds));
				{
					FrameBudget::ScopedTimer live("projectile");
					SFCF_TICK(LiveProjectile::Update(seconds));
				}
				SFCF_TICK(Saw::Update(seconds));
				SFCF_TICK(Horology::Update(seconds));
				SFCF_TICK(SteamCone::Update(seconds));
				SFCF_TICK(Ratchet::Update(seconds));
				SFCF_TICK(Cograil::Update(seconds));
				SFCF_TICK(Glyph::Update(seconds));
				SFCF_TICK(WatchRune::Update(seconds));
				SFCF_TICK(Lane::Update(seconds));
				SFCF_TICK(StarSpike::Update(seconds));
				SFCF_TICK(Umbra::Update(seconds));
				SFCF_TICK(Stake::Update(seconds));
				SFCF_TICK(Prism::Update(seconds));
				SFCF_TICK(CryoCrust::Update(seconds));
				SFCF_TICK(TacticsDash::Update(seconds));
				SFCF_TICK(BreachMark::Update(seconds));
				SFCF_TICK(TracerNet::Update(seconds));
				SFCF_TICK(PilotSeal::Update(seconds));
				SFCF_TICK(GravTether::Update(seconds));
				SFCF_TICK(Lattice::Update(seconds));
				SFCF_TICK(Wave::Update(seconds));
				SFCF_TICK(ConductorStream::Update(seconds));
				SFCF_TICK(FlameLance::Update(seconds));
				SFCF_TICK(FluxRuntime::Update(seconds));
				SFCF_TICK(MagiTechRuntime::Update(seconds));
				SFCF_TICK(Voltspike::Update(seconds));
				SFCF_TICK(ArcingBolt::Update(seconds));
				SFCF_TICK(Frostwall::Update(seconds));
				SFCF_TICK(Nova::Update(seconds));
				SFCF_TICK(Horror::Update(seconds));
				SFCF_TICK(Angel::Update(seconds));
				SFCF_TICK(ChaosBalls::Update(seconds));
				SFCF_TICK(LightningOrb::Update(seconds));
				SFCF_TICK(ElectricOrb::Update(seconds));
				SFCF_TICK(MiniTwister::Update(seconds));
				SFCF_TICK(CatchProjectile::Update(seconds));
				SFCF_TICK(ReflectEnergy::Update(seconds));
				SFCF_TICK(BurgeoningGrowth::Update(seconds));
				SFCF_TICK(HostOfChains::Update(seconds));
				SFCF_TICK(ShadowVortex::Update(seconds));
				SFCF_TICK(ElectricCharge::Update(seconds));
				SFCF_TICK(NeedleShower::Update(seconds));
				SFCF_TICK(MagneticTwister::Update(seconds));
				SFCF_TICK(Shrinkwarp::Update(seconds));
				SFCF_TICK(Meteorite::Update(seconds));
				SFCF_TICK(MagmaOrb::Update(seconds));
				SFCF_TICK(VineOrb::Update(seconds));
				SFCF_TICK(DragonBreath::Update(seconds));
				SFCF_TICK(ChargedRunes::Update(seconds));
				SFCF_TICK(Wildmagic::Update(seconds));
				SFCF_TICK(Hydra::Update(seconds));
				SFCF_TICK(ClusterBomb::Update(seconds));
				SFCF_TICK(Piercing::Update(seconds));
				SFCF_TICK(Forking::Update(seconds));
				SFCF_TICK(Splitter::Update(seconds));
				SFCF_TICK(DevouringChaos::Update(seconds));
				SFCF_TICK(GravityMatrix::Update(seconds));
				SFCF_TICK(EnergyLeach::Update(seconds));
				SFCF_TICK(Storm::Update(seconds));
				SFCF_TICK(Groundburst::Update(seconds));
				SFCF_TICK(Shadowphase::Update(seconds));
				SFCF_TICK(Seeking::Update(seconds));
				SFCF_TICK(LobbingGrenade::Update(seconds));
				SFCF_TICK(Spirally::Update(seconds));
				SFCF_TICK(SpiralCold::Update(seconds));
				SFCF_TICK(Orbit::Update(seconds));
				SFCF_TICK(Telekinesis::Update(seconds));
				SFCF_TICK(Construct::Update(seconds));
				// Ahead of Kinetics: a carried body is placed here, so the
				// impact tracker samples this frame's position rather than
				// lagging a frame behind every push.
				SFCF_TICK(Motion::Update(seconds));
				SFCF_TICK(Anchorage::Update(seconds));
				SFCF_TICK(RiftDungeon::Update(seconds));
				SFCF_TICK(LandSegments::Update(seconds));
				SFCF_TICK(TerrainOverlay::Update(seconds));
				SFCF_TICK(WaveField::Update(seconds));
				SFCF_TICK(Wetness::Update(seconds));
				SFCF_TICK(Cryosil::Update(seconds));
				SFCF_TICK(StaticMark::Update(seconds));
				SFCF_TICK(Myconidra::Update(seconds));
				SFCF_TICK(Hydromeycel::Update(seconds));
				SFCF_TICK(XenoBrain::Update(seconds));
				SFCF_TICK(BoneGarden::Update(seconds));
				SFCF_TICK(Kinetics::Update(seconds));
				SFCF_TICK(PhantomStrike::Update(seconds));
				SFCF_TICK(Apotheosis::Update(seconds));
				SFCF_TICK(VoidSlice::Update(seconds));
				SFCF_TICK(StrafingStrikes::Update(seconds));
				SFCF_TICK(Overheat::Update(seconds));
				SFCF_TICK(ConduitVisuals::Update(seconds));
				SFCF_TICK(ChargeMode::Update(seconds));
				SFCF_TICK(AimTune::Update(seconds));
				SFCF_TICK(PlaceAim::Update(seconds));
				SFCF_TICK(Triggers::Update(seconds));
				SFCF_TICK(Casters::Update(seconds));
				SFCF_TICK(SurfaceMesh::Update(seconds));
				SFCF_TICK(RoboKitten::Update(seconds));
				SFCF_TICK(MagiTechMech::Update(seconds));
		SFCF_TICK(Thornblight::Update(seconds));
				SFCF_TICK(Imbue::Update(seconds));
				SFCF_TICK(Ward::Update(seconds));
				SFCF_TICK(Cloak::Update(seconds));
				SFCF_TICK(Boost::Update(seconds));
				SFCF_TICK(Gravity::Update(seconds));
				SFCF_TICK(Air::Update(seconds));
				SFCF_TICK(Sway::Update(seconds));
				SFCF_TICK(Flora::Update(seconds));
				SFCF_TICK(SlowTime::Update(seconds));
				SFCF_TICK(Spells::Update(seconds));
				SFCF_TICK(Templates::Tick(seconds));
				SFCF::TickProfile::EndFrame();
			}, "TASK ArcaneConduit tick (total)");

			Tether::SetSelfTicking(true);
			Spells::SetSelfTicking(true);
			Essence::SetSelfTicking(true);
			REX::INFO("ArcaneConduit physics tick registered.");
		}
	}

	void RegisterPapyrus()
	{
		VmBridge::Register();
		RoboKitten::RegisterPapyrus();
		KeyConflicts::RegisterPapyrus();
		SpellArt::Register();
	}

	void OnDataLoaded()
	{
		auto& cfg = Config::Get();
		cfg.Load();

		REX::INFO("ArcaneConduit on game version {}", SFCF::Memory::ModuleVersionString());

		if (!cfg.Enabled()) {
			REX::INFO("ArcaneConduit disabled in config; natives will report inactive.");
			return;
		}

		Gravity::Init();
		Air::Init();
		Havok::Init();
		AstralFire::PrepareCatalogs();
		if (!SFCF::Sig::AddressLibraryPresent()) {
			REX::WARN(
				"[ArcaneConduit] Address Library versionlib for this Starfield.exe is missing. "
				"Signature-bound setters are up; vtable/form-ID features stay off so the game "
				"does not abort.");
			return;
		}

		FrameBudget::Init();
		Saw::InitMarkers();
		Essence::Resolve();
		Anchorage::Load();
		RiftDungeon::Load();
		Myconidra::Load();
		Hydromeycel::Load();
		IronShell::Load();
		SporeFlier::Load();
		Cryosil::Load();
		Mycohydra::Load();
		Burrowback::Load();
		FogWisp::Load();
		XenoBrain::Load();
		BoneGarden::Load();
		BodyMaterial::Load();
		NonLethal::Init();
		Rad::Init();
		ChargedRunes::Init();
		Wildmagic::Init();
		Behaviour::Load();
		ChargeMode::Init();
		AimTune::Init();
		GripArchetype::Init();
		MagiTechRuntime::Init();
		Hydra::Init();
		ClusterBomb::Init();
		Piercing::Init();
		Forking::Init();
		Splitter::Init();
		DevouringChaos::Init();
		GravityMatrix::Init();
		EnergyLeach::Init();
		Storm::Init();
		Groundburst::Init();
		Mortar::Init();
		Shadowphase::Init();
		Seeking::Init();
		LobbingGrenade::Init();
		Spirally::Init();
		Twining::Init();
		Nova::Init();
		Audio::Init();
		// Ahead of Spells::Init so a retuned projectile is already carrying the
		// values the rest of the plugin will read off it.
		Records::Apply();
		AlchemyBind::Apply();
		Brewing::Load();
		ConduitClone::Install();
		Anchorage::Init();
		BiomeMaps::Remap();
		RiftDungeon::Init();
		LandSegments::Init();
		TerrainOverlay::Init();
		WaveField::Init();
		Wetness::Init();
		Myconidra::Init();
		Hydromeycel::Init();
		IronShell::Init();
		SporeFlier::Init();
		Cryosil::Init();
		Mycohydra::Init();
		Burrowback::Init();
		FogWisp::Init();
		FluxCapture::Init();
		XenoBrain::Init();
		BoneGarden::Init();
		BodyMaterial::Init();
		LiveProjectile::Clear();
		LiveProjectile::Install();
		Input::Install();
		Aetherguard::Init();
		KeyConflicts::Init();
		MagiTechMech::Init();
		Thornblight::Init();
		Wave::Init();
		ConductorStream::Init();
		FlameLance::Init();
		FluxRuntime::Init();
		MagiTechRuntime::Init();
		MagiTechMech::Init();
		Thornblight::Init();
		ElectricCharge::Init();
		NeedleShower::Init();
		Shrinkwarp::Init();
		Spells::Init();
		Templates::Init();
		Casters::Init();
		SurfaceMesh::Init();
		RoboKitten::Init();
		Templates::ResetSessionGate();
		Persistence::Install();
		Triggers::Install();
		Imbue::Install();
		FluxCapture::Install();
		Rad::Install();
		Myconidra::Install();
		Hydromeycel::Install();
		BodyMaterial::Install();
		ConduitVisuals::Install();
		Host::Install();
		Amalgam::Install();
		LandSegments::Install();
		TerrainOverlay::Install();
		VmBridge::Register();
		RoboKitten::RegisterPapyrus();
		KeyConflicts::RegisterPapyrus();
		SpellArt::Register();

		Tether::Release();
		Bloom::Clear();
		Liquid::Clear();
		Hydro::Clear();
		Mortar::Clear();
		Host::Clear();
		Amalgam::Clear();
		LandSegments::Clear();
		WaveField::Clear();
		Wetness::Clear();
		StaticMark::Clear();
		SurfaceFlow::Clear();
		MaterialFx::Clear();
		VisualFx::Clear();
		SpellArt::Clear();
		ArcPath::Clear();
		BodyMaterial::Clear();
		Field::Clear();
		Vortex::Clear();
		Repair::Clear();
		Portal::Clear();
		DimRift::Clear();
        Brewing::ClearThrows();
		RiftVisuals::Begin();
		RiftVisuals::Publish();
		Device::Clear();
		WarpStrike::Clear();
		PhantomStrike::Clear();
		Apotheosis::Clear();
		VoidSlice::Clear();
		StrafingStrikes::Clear();
		RatSwarm::Clear();
		Imbue::Clear();
		Saw::Clear();
		Horology::Clear();
		SteamCone::Clear();
		Ratchet::Clear();
		Cograil::Clear();
		Glyph::Clear();
		WatchRune::Clear();
		Lane::Clear();
		StarSpike::Clear();
		Umbra::Clear();
		Stake::Clear();
		Prism::Clear();
		CryoCrust::Clear();
		TacticsDash::Clear();
		BreachMark::Clear();
		TracerNet::Clear();
		PilotSeal::Clear();
		GravTether::Clear();
		Lattice::Clear();
		Flail::Clear();
		Flight::Clear();
		AstralFire::Clear();
		Wave::Clear();
		ConductorStream::Clear();
		FlameLance::Clear();
		FluxRuntime::Clear();
		MagiTechRuntime::Clear();
		MagiTechMech::Clear();
		Thornblight::Clear();
		Voltspike::Clear();
		ArcingBolt::Clear();
		Frostwall::Clear();
		Nova::Clear();
		Horror::Clear();
		Angel::Clear();
		ChaosBalls::Clear();
		LightningOrb::Clear();
		ElectricOrb::Clear();
		MiniTwister::Clear();
		CatchProjectile::Clear();
		ReflectEnergy::Clear();
		BurgeoningGrowth::Clear();
		HostOfChains::Clear();
		ShadowVortex::Clear();
		ElectricCharge::Clear();
		NeedleShower::Clear();
		MagneticTwister::Clear();
		Shrinkwarp::Clear();
		Meteorite::Clear();
		MagmaOrb::Clear();
		VineOrb::Clear();
		DragonBreath::Clear();
		ChargedRunes::Clear();
		HollowBurst::Clear();
		Wildmagic::Clear();
		MagiTechRuntime::Clear();
		Hydra::Clear();
		ClusterBomb::Clear();
		Piercing::Clear();
		Forking::Clear();
		Splitter::Clear();
		DevouringChaos::Clear();
		GravityMatrix::Clear();
		EnergyLeach::Clear();
		Storm::Clear();
		Groundburst::Clear();
		Shadowphase::Clear();
		Seeking::Clear();
		LobbingGrenade::Clear();
		Spirally::Clear();
		Twining::Clear();
		SpiralCold::Clear();
		Orbit::Clear();
		Telekinesis::Clear();
		Ward::Clear();
		Cloak::Clear();
		Boost::Clear();
		Gravity::Clear();
		Air::Clear();
		Sway::Clear();
		Flora::Clear();
		SlowTime::Clear();
		Triggers::Clear();
		Casters::Clear();
		MagiTechMech::Clear();
		Thornblight::Clear();
		Kinetics::Clear();
		PlanetContext::Init();
		Boost::Init();
		Flora::Init();
		Motion::Init();
		Overheat::Clear();
		DualCast::Reset();

		RegisterPhysicsTick();
	}

	void HandleSFSEMessage(std::uint32_t a_type, void* a_data)
	{
		Persistence::HandleSFSEMessage(a_type, a_data);
		if (a_type == SFSE::MessagingInterface::kPreLoadGame || a_type == SFSE::MessagingInterface::kPostLoadGame) {
			Aetherguard::Reset();
		}
		if (a_type == SFSE::MessagingInterface::kPreLoadGame) {
			RoboKitten::OnPreLoadGame();
		}
	}
}
