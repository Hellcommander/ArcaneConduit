#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include "Essence.hpp"
#include "CatalogRuntime.hpp"
namespace {
float GetEssence(RE::StaticFunctionTag*, std::int32_t character) {
    return ACport::essence.Get(static_cast<std::uint32_t>(character)); }
float GetMaxEssence(RE::StaticFunctionTag*, std::int32_t character) {
    return ACport::essence.Max(static_cast<std::uint32_t>(character)); }
float GetEssencePercent(RE::StaticFunctionTag*, std::int32_t character) {
    return ACport::essence.Percent(static_cast<std::uint32_t>(character)); }
float GetEssenceRechargeRate(RE::StaticFunctionTag*, std::int32_t character) {
    return ACport::essence.Rate(static_cast<std::uint32_t>(character)); }
float TickEssence(RE::StaticFunctionTag*, std::int32_t character, float seconds) {
    return ACport::essence.Tick(static_cast<std::uint32_t>(character), seconds); }
bool SpendEssence(RE::StaticFunctionTag*, std::int32_t character, float amount) {
    return ACport::essence.Spend(static_cast<std::uint32_t>(character), amount); }
void DrainEssence(RE::StaticFunctionTag*, std::int32_t character, float amount) {
    ACport::essence.Drain(static_cast<std::uint32_t>(character), amount); }
void RefillEssence(RE::StaticFunctionTag*, std::int32_t character) {
    ACport::essence.Refill(static_cast<std::uint32_t>(character)); }
bool ConfigureCharacter(RE::StaticFunctionTag*, std::int32_t character, std::int32_t rank, float bonus, float gearCapacity, float gearRegen, float gearDelay, float gearCost, bool inCombat) {
    return ACport::essence.Configure(static_cast<std::uint32_t>(character), rank, bonus, gearCapacity, gearRegen, gearDelay, gearCost, inCombat); }
bool BeginCharge(RE::StaticFunctionTag*, std::int32_t character, std::int32_t slot, float nominal) {
    return ACport::essence.Begin(static_cast<std::uint32_t>(character), slot, nominal); }
bool CommitCharge(RE::StaticFunctionTag*, std::int32_t character, std::int32_t slot) {
    return ACport::essence.Commit(static_cast<std::uint32_t>(character), slot); }
bool CancelCharge(RE::StaticFunctionTag*, std::int32_t character, std::int32_t slot) {
    return ACport::essence.Cancel(static_cast<std::uint32_t>(character), slot); }
void ForgetCharacter(RE::StaticFunctionTag*, std::int32_t character) {
    ACport::essence.Forget(static_cast<std::uint32_t>(character)); ACport::catalogRuntime.Forget(character); }
void ResetSession(RE::StaticFunctionTag*) {
    ACport::essence.Reset(); ACport::catalogRuntime.Reset(); }
std::int32_t PortCatalogCount(RE::StaticFunctionTag*, std::int32_t kind) {
    return ACport::catalogRuntime.Count(kind); }
bool PortSetRune(RE::StaticFunctionTag*, std::int32_t actor, std::int32_t weapon, std::int32_t x, std::int32_t y, std::int32_t kind, std::int32_t index) {
    return ACport::catalogRuntime.SetRune(actor, weapon, x, y, kind, index); }
bool PortCompileWeapon(RE::StaticFunctionTag*, std::int32_t actor, std::int32_t weapon) {
    return ACport::catalogRuntime.CompileWeapon(actor, weapon); }
float PortCompiledCost(RE::StaticFunctionTag*, std::int32_t actor, std::int32_t weapon) {
    return ACport::catalogRuntime.Cost(actor, weapon); }
std::int32_t PortCompiledBranches(RE::StaticFunctionTag*, std::int32_t actor, std::int32_t weapon) {
    return ACport::catalogRuntime.Branches(actor, weapon); }
std::int32_t PortUnresolved(RE::StaticFunctionTag*, std::int32_t actor, std::int32_t weapon) {
    return ACport::catalogRuntime.Unresolved(actor, weapon); }
std::int32_t PortVirtualRecordCount(RE::StaticFunctionTag*) {
    return ACport::catalogRuntime.VirtualCount(); }
bool Bind(RE::BSScript::IVirtualMachine* vm) {
    vm->RegisterFunction("GetEssence", "ArcaneConduitPort", GetEssence);
    vm->RegisterFunction("GetMaxEssence", "ArcaneConduitPort", GetMaxEssence);
    vm->RegisterFunction("GetEssencePercent", "ArcaneConduitPort", GetEssencePercent);
    vm->RegisterFunction("GetEssenceRechargeRate", "ArcaneConduitPort", GetEssenceRechargeRate);
    vm->RegisterFunction("TickEssence", "ArcaneConduitPort", TickEssence);
    vm->RegisterFunction("SpendEssence", "ArcaneConduitPort", SpendEssence);
    vm->RegisterFunction("DrainEssence", "ArcaneConduitPort", DrainEssence);
    vm->RegisterFunction("RefillEssence", "ArcaneConduitPort", RefillEssence);
    vm->RegisterFunction("ConfigureCharacter", "ArcaneConduitPort", ConfigureCharacter);
    vm->RegisterFunction("BeginCharge", "ArcaneConduitPort", BeginCharge);
    vm->RegisterFunction("CommitCharge", "ArcaneConduitPort", CommitCharge);
    vm->RegisterFunction("CancelCharge", "ArcaneConduitPort", CancelCharge);
    vm->RegisterFunction("ForgetCharacter", "ArcaneConduitPort", ForgetCharacter);
    vm->RegisterFunction("ResetSession", "ArcaneConduitPort", ResetSession);
    vm->RegisterFunction("PortCatalogCount", "ArcaneConduitPort", PortCatalogCount);
    vm->RegisterFunction("PortSetRune", "ArcaneConduitPort", PortSetRune);
    vm->RegisterFunction("PortCompileWeapon", "ArcaneConduitPort", PortCompileWeapon);
    vm->RegisterFunction("PortCompiledCost", "ArcaneConduitPort", PortCompiledCost);
    vm->RegisterFunction("PortCompiledBranches", "ArcaneConduitPort", PortCompiledBranches);
    vm->RegisterFunction("PortUnresolved", "ArcaneConduitPort", PortUnresolved);
    vm->RegisterFunction("PortVirtualRecordCount", "ArcaneConduitPort", PortVirtualRecordCount);
    return true; }
}
SKSEPluginLoad(const SKSE::LoadInterface* skse) {
    SKSE::Init(skse);
    auto messages=SKSE::GetMessagingInterface();
    if(!messages || !messages->RegisterListener([](SKSE::MessagingInterface::Message* msg) {
        if(msg && (msg->type==SKSE::MessagingInterface::kPreLoadGame || msg->type==SKSE::MessagingInterface::kNewGame)) { ACport::essence.Reset(); ACport::catalogRuntime.Reset(); }
    })) return false;
    auto papyrus=SKSE::GetPapyrusInterface(); return papyrus && papyrus->Register(Bind);
}
