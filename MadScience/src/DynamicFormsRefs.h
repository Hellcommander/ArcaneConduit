#pragma once

#include <nlohmann/json.hpp>

#include <cstdint>
#include <functional>
#include <string_view>
#include <vector>
#include <unordered_set>

namespace RE
{
	class TESForm;
	class TESObjectREFR;
}

namespace SFCF
{
	class Ini;
}

namespace SFCF::DynamicForms::Refs
{
	// References placed while the game runs, tracked like DynamicForms' base
	// forms: an owner key and a JSON payload per reference, stored in the
	// same per-save sidecar ("refs" array).
	//
	// The engine saves a placed reference itself (base, cell, position,
	// enable state). This module adds what the engine does not give:
	//   - a stable id: the reference's created id gets a fixed save key, so
	//     it is the same id after a relaunch (see DynamicFormsEngine.cpp);
	//   - the owner's payload, re-applied after every load;
	//   - a pool: Remove() parks the reference (disabled) and Place() reuses
	//     a parked reference of the same base before a new created id is
	//     taken. Created ids are a limited range per save.
	//
	// Placement runs through the script VM (ObjectReference.PlaceAtMe, then
	// SetPosition / SetAngle / SetScale / Enable), so it is asynchronous:
	// the reference exists a few frames after Place() returns.
	//
	// All functions: main thread only.

	struct Spot
	{
		// Reference to place at (gives the cell). Required.
		RE::TESObjectREFR* at{ nullptr };
		// World position and rotation (degrees). Used when usePosition is
		// set; otherwise the new reference stays at a_at's position.
		bool  usePosition{ false };
		float x{ 0 }, y{ 0 }, z{ 0 };
		float rx{ 0 }, ry{ 0 }, rz{ 0 };
		float scale{ 1.0f };
		// Persistent references stay in memory when their cell unloads, so
		// they can be moved and re-applied from anywhere; they also cost
		// memory for the whole session. Non-persistent references are only
		// reachable while their cell is loaded.
		bool persistent{ false };
	};

	// Called after a load for every reference of the owner that is in
	// memory, and with a_ref == nullptr when a reference is gone from the
	// save (its record is dropped after the call). Return false to have the
	// reference parked.
	using ApplyFn = std::function<bool(RE::TESObjectREFR* a_ref, const nlohmann::json& a_data)>;

	// Called once the reference is placed, moved and enabled; nullptr when
	// placement failed.
	using PlacedFn = std::function<void(RE::TESObjectREFR* a_ref)>;

	void RegisterOwner(std::string_view a_owner, ApplyFn a_apply);

	// For pooled visuals whose gameplay state ends on load. Park both live
	// and partially placed references instead of finishing a stale enable.
	void RegisterTransientOwner(std::string_view owner);

	// Places a_base at a_spot. False when the request could not be queued.
	bool Place(std::string_view a_owner, RE::TESForm* a_base, const Spot& a_spot, nlohmann::json a_data = {},
		PlacedFn a_done = {});

	// Moves a tracked reference (same cell as a_spot.at when given, else in
	// place). False when it is not ours or not in memory.
	bool Move(RE::TESObjectREFR* a_ref, const Spot& a_spot);

	// Parks the reference: disabled, kept for reuse by Place(). With
	// a_delete it is deleted through the engine and its record dropped.
	bool Remove(RE::TESObjectREFR* a_ref, bool a_delete = false);

	void                         SetData(RE::TESObjectREFR* a_ref, nlohmann::json a_data);
	[[nodiscard]] nlohmann::json Data(const RE::TESObjectREFR* a_ref);
	[[nodiscard]] bool           IsDynamic(const RE::TESObjectREFR* a_ref);
	// Live (not parked) references of the owner that are in memory.
	[[nodiscard]] std::vector<RE::TESObjectREFR*> Owned(std::string_view a_owner);

	// ---- driven by DynamicForms ----
	void Configure(const Ini& a_ini);
	[[nodiscard]] nlohmann::json StateJson();
	// a_early: before the save is read; only the ids are claimed.
	void RestoreFrom(const nlohmann::json& a_doc, bool a_early);
	// Loaded a save that has no sidecar: forget this session's records.
	void Reset();
	// A save starts being written (any thread).
	void OnSaveBegin();
	// Created ids the save just written keeps.
	void OnSaveScanned(const std::vector<std::uint32_t>& a_listed);
	void ProtectTracked(std::unordered_set<std::uint32_t>& ids);
	void Dump();
}
