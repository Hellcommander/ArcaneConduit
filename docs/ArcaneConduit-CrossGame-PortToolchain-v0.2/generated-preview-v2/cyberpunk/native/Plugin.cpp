#include <RED4ext/RED4ext.hpp>
#include <RED4ext/RTTITypes.hpp>
#include <RED4ext/Scripting/IScriptable.hpp>
#include "Essence.hpp"
#include "CatalogRuntime.hpp"
struct ArcaneConduitPort : RED4ext::IScriptable { RED4ext::CClass* GetNativeType(); };
RED4ext::TTypedClass<ArcaneConduitPort> cls("ArcaneConduitPort");
RED4ext::CClass* ArcaneConduitPort::GetNativeType() { return &cls; }
void GetEssence(RED4ext::IScriptable*, RED4ext::CStackFrame* frame, float* out, const RED4ext::rtti::IType*) {
    std::int32_t character{};
    RED4ext::GetParameter(frame, &character);
    frame->code++;
    *out = ACport::essence.Get(static_cast<std::uint32_t>(character));
}
void GetMaxEssence(RED4ext::IScriptable*, RED4ext::CStackFrame* frame, float* out, const RED4ext::rtti::IType*) {
    std::int32_t character{};
    RED4ext::GetParameter(frame, &character);
    frame->code++;
    *out = ACport::essence.Max(static_cast<std::uint32_t>(character));
}
void GetEssencePercent(RED4ext::IScriptable*, RED4ext::CStackFrame* frame, float* out, const RED4ext::rtti::IType*) {
    std::int32_t character{};
    RED4ext::GetParameter(frame, &character);
    frame->code++;
    *out = ACport::essence.Percent(static_cast<std::uint32_t>(character));
}
void GetEssenceRechargeRate(RED4ext::IScriptable*, RED4ext::CStackFrame* frame, float* out, const RED4ext::rtti::IType*) {
    std::int32_t character{};
    RED4ext::GetParameter(frame, &character);
    frame->code++;
    *out = ACport::essence.Rate(static_cast<std::uint32_t>(character));
}
void TickEssence(RED4ext::IScriptable*, RED4ext::CStackFrame* frame, float* out, const RED4ext::rtti::IType*) {
    std::int32_t character{};
    RED4ext::GetParameter(frame, &character);
    float seconds{};
    RED4ext::GetParameter(frame, &seconds);
    frame->code++;
    *out = ACport::essence.Tick(static_cast<std::uint32_t>(character), seconds);
}
void SpendEssence(RED4ext::IScriptable*, RED4ext::CStackFrame* frame, bool* out, const RED4ext::rtti::IType*) {
    std::int32_t character{};
    RED4ext::GetParameter(frame, &character);
    float amount{};
    RED4ext::GetParameter(frame, &amount);
    frame->code++;
    *out = ACport::essence.Spend(static_cast<std::uint32_t>(character), amount);
}
void DrainEssence(RED4ext::IScriptable*, RED4ext::CStackFrame* frame, void* out, const RED4ext::rtti::IType*) {
    std::int32_t character{};
    RED4ext::GetParameter(frame, &character);
    float amount{};
    RED4ext::GetParameter(frame, &amount);
    frame->code++;
    ACport::essence.Drain(static_cast<std::uint32_t>(character), amount);
}
void RefillEssence(RED4ext::IScriptable*, RED4ext::CStackFrame* frame, void* out, const RED4ext::rtti::IType*) {
    std::int32_t character{};
    RED4ext::GetParameter(frame, &character);
    frame->code++;
    ACport::essence.Refill(static_cast<std::uint32_t>(character));
}
void ConfigureCharacter(RED4ext::IScriptable*, RED4ext::CStackFrame* frame, bool* out, const RED4ext::rtti::IType*) {
    std::int32_t character{};
    RED4ext::GetParameter(frame, &character);
    std::int32_t rank{};
    RED4ext::GetParameter(frame, &rank);
    float bonus{};
    RED4ext::GetParameter(frame, &bonus);
    float gearCapacity{};
    RED4ext::GetParameter(frame, &gearCapacity);
    float gearRegen{};
    RED4ext::GetParameter(frame, &gearRegen);
    float gearDelay{};
    RED4ext::GetParameter(frame, &gearDelay);
    float gearCost{};
    RED4ext::GetParameter(frame, &gearCost);
    bool inCombat{};
    RED4ext::GetParameter(frame, &inCombat);
    frame->code++;
    *out = ACport::essence.Configure(static_cast<std::uint32_t>(character), rank, bonus, gearCapacity, gearRegen, gearDelay, gearCost, inCombat);
}
void BeginCharge(RED4ext::IScriptable*, RED4ext::CStackFrame* frame, bool* out, const RED4ext::rtti::IType*) {
    std::int32_t character{};
    RED4ext::GetParameter(frame, &character);
    std::int32_t slot{};
    RED4ext::GetParameter(frame, &slot);
    float nominal{};
    RED4ext::GetParameter(frame, &nominal);
    frame->code++;
    *out = ACport::essence.Begin(static_cast<std::uint32_t>(character), slot, nominal);
}
void CommitCharge(RED4ext::IScriptable*, RED4ext::CStackFrame* frame, bool* out, const RED4ext::rtti::IType*) {
    std::int32_t character{};
    RED4ext::GetParameter(frame, &character);
    std::int32_t slot{};
    RED4ext::GetParameter(frame, &slot);
    frame->code++;
    *out = ACport::essence.Commit(static_cast<std::uint32_t>(character), slot);
}
void CancelCharge(RED4ext::IScriptable*, RED4ext::CStackFrame* frame, bool* out, const RED4ext::rtti::IType*) {
    std::int32_t character{};
    RED4ext::GetParameter(frame, &character);
    std::int32_t slot{};
    RED4ext::GetParameter(frame, &slot);
    frame->code++;
    *out = ACport::essence.Cancel(static_cast<std::uint32_t>(character), slot);
}
void ForgetCharacter(RED4ext::IScriptable*, RED4ext::CStackFrame* frame, void* out, const RED4ext::rtti::IType*) {
    std::int32_t character{};
    RED4ext::GetParameter(frame, &character);
    frame->code++;
    ACport::essence.Forget(static_cast<std::uint32_t>(character)); ACport::catalogRuntime.Forget(character);
}
void ResetSession(RED4ext::IScriptable*, RED4ext::CStackFrame* frame, void* out, const RED4ext::rtti::IType*) {
    frame->code++;
    ACport::essence.Reset(); ACport::catalogRuntime.Reset();
}
void PortCatalogCount(RED4ext::IScriptable*, RED4ext::CStackFrame* frame, std::int32_t* out, const RED4ext::rtti::IType*) {
    std::int32_t kind{};
    RED4ext::GetParameter(frame, &kind);
    frame->code++;
    *out = ACport::catalogRuntime.Count(kind);
}
void PortSetRune(RED4ext::IScriptable*, RED4ext::CStackFrame* frame, bool* out, const RED4ext::rtti::IType*) {
    std::int32_t actor{};
    RED4ext::GetParameter(frame, &actor);
    std::int32_t weapon{};
    RED4ext::GetParameter(frame, &weapon);
    std::int32_t x{};
    RED4ext::GetParameter(frame, &x);
    std::int32_t y{};
    RED4ext::GetParameter(frame, &y);
    std::int32_t kind{};
    RED4ext::GetParameter(frame, &kind);
    std::int32_t index{};
    RED4ext::GetParameter(frame, &index);
    frame->code++;
    *out = ACport::catalogRuntime.SetRune(actor, weapon, x, y, kind, index);
}
void PortCompileWeapon(RED4ext::IScriptable*, RED4ext::CStackFrame* frame, bool* out, const RED4ext::rtti::IType*) {
    std::int32_t actor{};
    RED4ext::GetParameter(frame, &actor);
    std::int32_t weapon{};
    RED4ext::GetParameter(frame, &weapon);
    frame->code++;
    *out = ACport::catalogRuntime.CompileWeapon(actor, weapon);
}
void PortCompiledCost(RED4ext::IScriptable*, RED4ext::CStackFrame* frame, float* out, const RED4ext::rtti::IType*) {
    std::int32_t actor{};
    RED4ext::GetParameter(frame, &actor);
    std::int32_t weapon{};
    RED4ext::GetParameter(frame, &weapon);
    frame->code++;
    *out = ACport::catalogRuntime.Cost(actor, weapon);
}
void PortCompiledBranches(RED4ext::IScriptable*, RED4ext::CStackFrame* frame, std::int32_t* out, const RED4ext::rtti::IType*) {
    std::int32_t actor{};
    RED4ext::GetParameter(frame, &actor);
    std::int32_t weapon{};
    RED4ext::GetParameter(frame, &weapon);
    frame->code++;
    *out = ACport::catalogRuntime.Branches(actor, weapon);
}
void PortUnresolved(RED4ext::IScriptable*, RED4ext::CStackFrame* frame, std::int32_t* out, const RED4ext::rtti::IType*) {
    std::int32_t actor{};
    RED4ext::GetParameter(frame, &actor);
    std::int32_t weapon{};
    RED4ext::GetParameter(frame, &weapon);
    frame->code++;
    *out = ACport::catalogRuntime.Unresolved(actor, weapon);
}
void PortVirtualRecordCount(RED4ext::IScriptable*, RED4ext::CStackFrame* frame, std::int32_t* out, const RED4ext::rtti::IType*) {
    frame->code++;
    *out = ACport::catalogRuntime.VirtualCount();
}
void RegisterTypes() { RED4ext::CNamePool::Add("ArcaneConduitPort"); cls.flags.isNative=true; RED4ext::CRTTISystem::Get()->RegisterType(&cls); }
void PostRegisterTypes() { cls.parent=RED4ext::CRTTISystem::Get()->GetClass("IScriptable");
    auto fGetEssence=RED4ext::CClassFunction::Create(&cls,"GetEssence","GetEssence", &GetEssence);
    fGetEssence->flags.isNative = true;
    fGetEssence->AddParam("Int32","character");
    fGetEssence->SetReturnType("Float");
    cls.RegisterFunction(fGetEssence);
    auto fGetMaxEssence=RED4ext::CClassFunction::Create(&cls,"GetMaxEssence","GetMaxEssence", &GetMaxEssence);
    fGetMaxEssence->flags.isNative = true;
    fGetMaxEssence->AddParam("Int32","character");
    fGetMaxEssence->SetReturnType("Float");
    cls.RegisterFunction(fGetMaxEssence);
    auto fGetEssencePercent=RED4ext::CClassFunction::Create(&cls,"GetEssencePercent","GetEssencePercent", &GetEssencePercent);
    fGetEssencePercent->flags.isNative = true;
    fGetEssencePercent->AddParam("Int32","character");
    fGetEssencePercent->SetReturnType("Float");
    cls.RegisterFunction(fGetEssencePercent);
    auto fGetEssenceRechargeRate=RED4ext::CClassFunction::Create(&cls,"GetEssenceRechargeRate","GetEssenceRechargeRate", &GetEssenceRechargeRate);
    fGetEssenceRechargeRate->flags.isNative = true;
    fGetEssenceRechargeRate->AddParam("Int32","character");
    fGetEssenceRechargeRate->SetReturnType("Float");
    cls.RegisterFunction(fGetEssenceRechargeRate);
    auto fTickEssence=RED4ext::CClassFunction::Create(&cls,"TickEssence","TickEssence", &TickEssence);
    fTickEssence->flags.isNative = true;
    fTickEssence->AddParam("Int32","character");
    fTickEssence->AddParam("Float","seconds");
    fTickEssence->SetReturnType("Float");
    cls.RegisterFunction(fTickEssence);
    auto fSpendEssence=RED4ext::CClassFunction::Create(&cls,"SpendEssence","SpendEssence", &SpendEssence);
    fSpendEssence->flags.isNative = true;
    fSpendEssence->AddParam("Int32","character");
    fSpendEssence->AddParam("Float","amount");
    fSpendEssence->SetReturnType("Bool");
    cls.RegisterFunction(fSpendEssence);
    auto fDrainEssence=RED4ext::CClassFunction::Create(&cls,"DrainEssence","DrainEssence", &DrainEssence);
    fDrainEssence->flags.isNative = true;
    fDrainEssence->AddParam("Int32","character");
    fDrainEssence->AddParam("Float","amount");
    cls.RegisterFunction(fDrainEssence);
    auto fRefillEssence=RED4ext::CClassFunction::Create(&cls,"RefillEssence","RefillEssence", &RefillEssence);
    fRefillEssence->flags.isNative = true;
    fRefillEssence->AddParam("Int32","character");
    cls.RegisterFunction(fRefillEssence);
    auto fConfigureCharacter=RED4ext::CClassFunction::Create(&cls,"ConfigureCharacter","ConfigureCharacter", &ConfigureCharacter);
    fConfigureCharacter->flags.isNative = true;
    fConfigureCharacter->AddParam("Int32","character");
    fConfigureCharacter->AddParam("Int32","rank");
    fConfigureCharacter->AddParam("Float","bonus");
    fConfigureCharacter->AddParam("Float","gearCapacity");
    fConfigureCharacter->AddParam("Float","gearRegen");
    fConfigureCharacter->AddParam("Float","gearDelay");
    fConfigureCharacter->AddParam("Float","gearCost");
    fConfigureCharacter->AddParam("Bool","inCombat");
    fConfigureCharacter->SetReturnType("Bool");
    cls.RegisterFunction(fConfigureCharacter);
    auto fBeginCharge=RED4ext::CClassFunction::Create(&cls,"BeginCharge","BeginCharge", &BeginCharge);
    fBeginCharge->flags.isNative = true;
    fBeginCharge->AddParam("Int32","character");
    fBeginCharge->AddParam("Int32","slot");
    fBeginCharge->AddParam("Float","nominal");
    fBeginCharge->SetReturnType("Bool");
    cls.RegisterFunction(fBeginCharge);
    auto fCommitCharge=RED4ext::CClassFunction::Create(&cls,"CommitCharge","CommitCharge", &CommitCharge);
    fCommitCharge->flags.isNative = true;
    fCommitCharge->AddParam("Int32","character");
    fCommitCharge->AddParam("Int32","slot");
    fCommitCharge->SetReturnType("Bool");
    cls.RegisterFunction(fCommitCharge);
    auto fCancelCharge=RED4ext::CClassFunction::Create(&cls,"CancelCharge","CancelCharge", &CancelCharge);
    fCancelCharge->flags.isNative = true;
    fCancelCharge->AddParam("Int32","character");
    fCancelCharge->AddParam("Int32","slot");
    fCancelCharge->SetReturnType("Bool");
    cls.RegisterFunction(fCancelCharge);
    auto fForgetCharacter=RED4ext::CClassFunction::Create(&cls,"ForgetCharacter","ForgetCharacter", &ForgetCharacter);
    fForgetCharacter->flags.isNative = true;
    fForgetCharacter->AddParam("Int32","character");
    cls.RegisterFunction(fForgetCharacter);
    auto fResetSession=RED4ext::CClassFunction::Create(&cls,"ResetSession","ResetSession", &ResetSession);
    fResetSession->flags.isNative = true;
    cls.RegisterFunction(fResetSession);
    auto fPortCatalogCount=RED4ext::CClassFunction::Create(&cls,"PortCatalogCount","PortCatalogCount", &PortCatalogCount);
    fPortCatalogCount->flags.isNative = true;
    fPortCatalogCount->AddParam("Int32","kind");
    fPortCatalogCount->SetReturnType("Int32");
    cls.RegisterFunction(fPortCatalogCount);
    auto fPortSetRune=RED4ext::CClassFunction::Create(&cls,"PortSetRune","PortSetRune", &PortSetRune);
    fPortSetRune->flags.isNative = true;
    fPortSetRune->AddParam("Int32","actor");
    fPortSetRune->AddParam("Int32","weapon");
    fPortSetRune->AddParam("Int32","x");
    fPortSetRune->AddParam("Int32","y");
    fPortSetRune->AddParam("Int32","kind");
    fPortSetRune->AddParam("Int32","index");
    fPortSetRune->SetReturnType("Bool");
    cls.RegisterFunction(fPortSetRune);
    auto fPortCompileWeapon=RED4ext::CClassFunction::Create(&cls,"PortCompileWeapon","PortCompileWeapon", &PortCompileWeapon);
    fPortCompileWeapon->flags.isNative = true;
    fPortCompileWeapon->AddParam("Int32","actor");
    fPortCompileWeapon->AddParam("Int32","weapon");
    fPortCompileWeapon->SetReturnType("Bool");
    cls.RegisterFunction(fPortCompileWeapon);
    auto fPortCompiledCost=RED4ext::CClassFunction::Create(&cls,"PortCompiledCost","PortCompiledCost", &PortCompiledCost);
    fPortCompiledCost->flags.isNative = true;
    fPortCompiledCost->AddParam("Int32","actor");
    fPortCompiledCost->AddParam("Int32","weapon");
    fPortCompiledCost->SetReturnType("Float");
    cls.RegisterFunction(fPortCompiledCost);
    auto fPortCompiledBranches=RED4ext::CClassFunction::Create(&cls,"PortCompiledBranches","PortCompiledBranches", &PortCompiledBranches);
    fPortCompiledBranches->flags.isNative = true;
    fPortCompiledBranches->AddParam("Int32","actor");
    fPortCompiledBranches->AddParam("Int32","weapon");
    fPortCompiledBranches->SetReturnType("Int32");
    cls.RegisterFunction(fPortCompiledBranches);
    auto fPortUnresolved=RED4ext::CClassFunction::Create(&cls,"PortUnresolved","PortUnresolved", &PortUnresolved);
    fPortUnresolved->flags.isNative = true;
    fPortUnresolved->AddParam("Int32","actor");
    fPortUnresolved->AddParam("Int32","weapon");
    fPortUnresolved->SetReturnType("Int32");
    cls.RegisterFunction(fPortUnresolved);
    auto fPortVirtualRecordCount=RED4ext::CClassFunction::Create(&cls,"PortVirtualRecordCount","PortVirtualRecordCount", &PortVirtualRecordCount);
    fPortVirtualRecordCount->flags.isNative = true;
    fPortVirtualRecordCount->SetReturnType("Int32");
    cls.RegisterFunction(fPortVirtualRecordCount);
}
RED4EXT_C_EXPORT bool RED4EXT_CALL Main(RED4ext::v1::PluginHandle, RED4ext::v1::EMainReason reason, const RED4ext::v1::Sdk*) {
    if(reason==RED4ext::v1::EMainReason::Load) { auto rtti=RED4ext::CRTTISystem::Get(); rtti->AddRegisterCallback(RegisterTypes); rtti->AddPostRegisterCallback(PostRegisterTypes); }
    if(reason==RED4ext::v1::EMainReason::Unload) { ACport::essence.Reset(); ACport::catalogRuntime.Reset(); } return true; }
RED4EXT_C_EXPORT void RED4EXT_CALL Query(RED4ext::v1::PluginInfo* info) {
    info->name=L"ArcaneConduitPort"; info->author=L"Arendeth"; info->version=RED4EXT_V1_SEMVER(0,2,0);
    info->runtime=RED4EXT_V1_RUNTIME_VERSION_LATEST; info->sdk=RED4EXT_V1_SDK_VERSION_CURRENT; }
RED4EXT_C_EXPORT uint32_t RED4EXT_CALL Supports() { return RED4EXT_API_VERSION_1; }
