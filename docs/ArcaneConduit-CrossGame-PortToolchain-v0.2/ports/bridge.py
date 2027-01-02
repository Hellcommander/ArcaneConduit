"""Translate the supported Starfield native ABI to target script declarations and
native adapters. Unknown signatures are migration blockers, not fake stubs.
"""
import re
from pathlib import Path

# API subset retaining names from arc_conduitbridge.psc. Int character is an
# explicit new parameter, so the same ABI works on either engine.
# (return type, name, core method, [(type, arg), ...])
PLAYER_API = [
    ("Float","GetEssence","Get",[]),
    ("Float","GetMaxEssence","Max",[]),
    ("Float","GetEssencePercent","Percent",[]),
    ("Float","GetEssenceRechargeRate","Rate",[]),
    ("Float","TickEssence","Tick",[("Float","seconds")]),
    ("Bool","SpendEssence","Spend",[("Float","amount")]),
    ("Void","DrainEssence","Drain",[("Float","amount")]),
    ("Void","RefillEssence","Refill",[]),
]
EXTRA_API = [
    ("Bool","ConfigureCharacter","Configure",[("Int","rank"),("Float","bonus"),("Float","gearCapacity"),("Float","gearRegen"),("Float","gearDelay"),("Float","gearCost"),("Bool","inCombat")]),
    ("Bool","BeginCharge","Begin",[("Int","slot"),("Float","nominal")]),
    ("Bool","CommitCharge","Commit",[("Int","slot")]),
    ("Bool","CancelCharge","Cancel",[("Int","slot")]),
    ("Void","ForgetCharacter","Forget",[]),
    ("Void","ResetSession","Reset",[]),
]
# New API (not a claim of original Starfield native ABI compatibility).
CATALOG_API = [
    ("Int","PortCatalogCount","Count",[("Int","kind")]),
    ("Bool","PortSetRune","SetRune",[("Int","actor"),("Int","weapon"),("Int","x"),("Int","y"),("Int","kind"),("Int","index")]),
    ("Bool","PortCompileWeapon","CompileWeapon",[("Int","actor"),("Int","weapon")]),
    ("Float","PortCompiledCost","Cost",[("Int","actor"),("Int","weapon")]),
    ("Int","PortCompiledBranches","Branches",[("Int","actor"),("Int","weapon")]),
    ("Int","PortUnresolved","Unresolved",[("Int","actor"),("Int","weapon")]),
    ("Int","PortVirtualRecordCount","VirtualCount",[]),
]
TYPES = {"Int":("std::int32_t","Int32"),"Float":("float","Float"),"Bool":("bool","Bool"),"Void":("void","Void")}

def clean_psc(text):
    # Preserve newlines in comments so line numbers remain useful. Papyrus
    # documentation blocks and multiline comments are not code.
    def blank(m):
        return "".join("\n" if c=="\n" else " " for c in m.group())
    text = re.sub(r";/.*?/;|\{[^}]*\}",blank,text,flags=re.S)
    return re.sub(r'"(?:\\.|[^"\\])*"|;[^\n]*',lambda m:m.group() if m.group().startswith('"') else blank(m),text)

def declarations(text):
    clean=clean_psc(text)
    result=[]
    # Native declarations can span lines using backslash continuation.
    pattern=r"^\s*(?:(\w+(?:\[\])?)\s+)?Function\s+(\w+)\s*\(([^)]*)\)\s*Global\s+Native\b"
    for m in re.finditer(pattern,clean,re.I|re.M):
        args=[]
        for a in m[3].replace("\\\n"," ").split(","):
            if not a.strip(): continue
            p=re.fullmatch(r"\s*(\w+(?:\[\])?)\s+(\w+)(?:\s*=\s*(.*))?\s*",a,re.S)
            if not p: args.append({"unparsed":a.strip()})
            else: args.append({"type":p[1],"name":p[2],"default":p[3]})
        result.append({"name":m[2],"return":m[1] or "Void","args":args,
                       "line":clean.count("\n",0,m.start(2))+1})
    return result

def generate(source, out, target):
    all_api=declarations(source)
    by_name={d["name"].lower():d for d in all_api}
    selected=[]
    for ret,name,method,args in PLAYER_API:
        d=by_name.get(name.lower())
        if target == "cyberpunk" and (d is None or d["return"].lower()!=ret.lower() or [a.get("type","").lower() for a in d["args"]]!=[t.lower() for t,_ in args]):
            raise ValueError("Source native ABI changed: "+name)
        selected.append((ret,name,method,args))
    supported={x[1].lower() for x in selected}
    for decl in all_api:
        if decl["name"].lower() in supported:
            decl["status"] = "uses-engine-magicka" if target == "skyrim" else "adapter-source"
        else:
            decl["status"] = "requires-engine-adapter"
    api=[(ret,name,method,([] if name=="ResetSession" else [("Int","character")])+args) for ret,name,method,args in selected+EXTRA_API]
    api += CATALOG_API
    def invocation(name,method,args):
        if name.startswith("Port"):
            return "ACport::catalogRuntime."+method+"("+", ".join(n for _,n in args)+");"
        call="ACport::essence."+method+"("+("static_cast<std::uint32_t>(character)"+ "".join(", "+n for _,n in args[1:]) if args else "")+");"
        if name=="ResetSession": call+=" ACport::catalogRuntime.Reset();"
        if name=="ForgetCharacter": call+=" ACport::catalogRuntime.Forget(character);"
        return call
    native=out/"native"
    native.mkdir(parents=True,exist_ok=True)
    if target=="skyrim":
        script=out/"scripts/Source/ArcaneConduitPort.psc"
        lines=["Scriptname ArcaneConduitPort Native Hidden","; Generated: explicit save-scoped character key. Not the Starfield ABI."]
        cpp=['#include <RE/Skyrim.h>','#include <SKSE/SKSE.h>', '#include "CatalogRuntime.hpp"', '#include "SkyrimConduit.hpp"', 'namespace {']
        reg=[]
        for ret,name,method,args in CATALOG_API:
            lines.append(f"{'' if ret=='Void' else ret+' '}Function {name}("+", ".join(f"{t} {n}" for t,n in args)+") Global Native")
            cpp.append(f"{TYPES[ret][0]} {name}(RE::StaticFunctionTag*"+ "".join(f", {TYPES[t][0]} {n}" for t,n in args)+") {")
            cpp.append("    "+("return " if ret!="Void" else "")+invocation(name,method,args)+" }")
            reg.append(f'    vm->RegisterFunction("{name}", "ArcaneConduitPort", {name});')
        lines += [
            "Bool Function FireConduitSpell(Weapon conduit, Spell payload) Global Native",
            "Bool Function PayConduitReload(Weapon conduit, Float staminaCost) Global Native",
        ]
        reg += [
            '    vm->RegisterFunction("FireConduitSpell", "ArcaneConduitPort", ACport::Skyrim::FireConduitSpell);',
            '    vm->RegisterFunction("PayConduitReload", "ArcaneConduitPort", ACport::Skyrim::PayConduitReload);',
        ]
        cpp+=["bool Bind(RE::BSScript::IVirtualMachine* vm) {"]+reg+["    return true; }","}",
              "SKSEPluginInfo(",
              "    .Version = REL::Version{0, 2, 0, 0},",
              '    .Name = "ArcaneConduitPort",',
              '    .Author = "Arendeth",',
              "    .StructCompatibility = SKSE::StructCompatibility::Independent,",
              "    .RuntimeCompatibility = {REL::Version{1, 7, 104, 0}, REL::Version{1, 4, 15, 0}}",
              ")",
              "SKSEPluginLoad(const SKSE::LoadInterface* skse) {",
              "    if (!skse || skse->IsEditor()) return false;",
              "    const auto runtime = skse->RuntimeVersion();",
              "    if (runtime != REL::Version{1, 7, 104, 0} && runtime != REL::Version{1, 4, 15, 0}) return false;",
              "    SKSE::Init(skse);",
              "    auto messages=SKSE::GetMessagingInterface();",
              "    if(!messages || !messages->RegisterListener([](SKSE::MessagingInterface::Message* msg) {",
              "        if(msg && (msg->type==SKSE::MessagingInterface::kPreLoadGame || msg->type==SKSE::MessagingInterface::kNewGame)) { ACport::catalogRuntime.Reset(); }",
              "    })) return false;",
              "    auto papyrus=SKSE::GetPapyrusInterface(); return papyrus && papyrus->Register(Bind);","}"]
    else:
        script=out/"r6/scripts/ArcaneConduit/ArcaneConduitPort.reds"
        lines=["// Generated: explicit save-scoped character key. Not the Starfield ABI.","public native class ArcaneConduitPort extends IScriptable {"]
        cpp=['#include <RED4ext/RED4ext.hpp>','#include <RED4ext/RTTITypes.hpp>','#include <RED4ext/Scripting/IScriptable.hpp>','#include "Essence.hpp"','#include "CatalogRuntime.hpp"',
             'struct ArcaneConduitPort : RED4ext::IScriptable { RED4ext::CClass* GetNativeType() override; };',
             'RED4ext::TTypedClass<ArcaneConduitPort> cls("ArcaneConduitPort");',
             'RED4ext::CClass* ArcaneConduitPort::GetNativeType() { return &cls; }']
        reg=[]
        for ret,name,method,args in api:
            lines.append(f"    public static native func {name}("+", ".join(f"{n}: {TYPES[t][1]}" for t,n in args)+f") -> {TYPES[ret][1]};")
            cpp.append(f"void {name}(RED4ext::IScriptable*, RED4ext::CStackFrame* frame, {TYPES[ret][0]}* out, const RED4ext::rtti::IType*) {{")
            for typ,n in args:
                cpp += [f"    {TYPES[typ][0]} {n}{{}};",f"    RED4ext::GetParameter(frame, &{n});"]
            call = invocation(name,method,args)
            cpp += ["    ++frame->code;", "    "+(f"const auto result = {call} if (out) *out = result;" if ret != "Void" else call), "}"]
            reg+=[f'    auto f{name}=RED4ext::CClassStaticFunction::Create(&cls,"{name}","{name}", &{name});',
                  f'    if (!f{name}) return;', f'    f{name}->flags.isNative = true;', f'    f{name}->flags.isStatic = true;']
            reg += [f'    f{name}->AddParam("{TYPES[t][1]}","{n}");' for t,n in args]
            if ret!="Void": reg.append(f'    f{name}->SetReturnType("{TYPES[ret][1]}");')
            reg.append(f'    cls.RegisterFunction(f{name});')
        lines.append("}")
        cpp+=['void RegisterTypes() { RED4ext::CNamePool::Add("ArcaneConduitPort"); cls.flags.isNative=true; RED4ext::CRTTISystem::Get()->RegisterType(&cls); }',
              'void PostRegisterTypes() { cls.parent=RED4ext::CRTTISystem::Get()->GetClass("IScriptable");']+reg+["}",
              'RED4EXT_C_EXPORT bool RED4EXT_CALL Main(RED4ext::v1::PluginHandle, RED4ext::v1::EMainReason reason, const RED4ext::v1::Sdk*) {',
              '    if(reason==RED4ext::v1::EMainReason::Load) { auto rtti=RED4ext::CRTTISystem::Get(); rtti->AddRegisterCallback(RegisterTypes); rtti->AddPostRegisterCallback(PostRegisterTypes); }',
              '    if(reason==RED4ext::v1::EMainReason::Unload) { ACport::essence.Reset(); ACport::catalogRuntime.Reset(); } return true; }',
              'RED4EXT_C_EXPORT void RED4EXT_CALL Query(RED4ext::v1::PluginInfo* info) {',
              '    info->name=L"ArcaneConduitPort"; info->author=L"Arendeth"; info->version=RED4EXT_V1_SEMVER(0,2,0);',
              '    info->runtime=RED4EXT_V1_RUNTIME_VERSION_2_51; info->sdk=RED4EXT_V1_SDK_VERSION_CURRENT; }',
              'RED4EXT_C_EXPORT uint32_t RED4EXT_CALL Supports() { return RED4EXT_API_VERSION_1; }']
    script.parent.mkdir(parents=True,exist_ok=True)
    script.write_text("\n".join(lines)+"\n",encoding="utf-8")
    (native/"Plugin.cpp").write_text("\n".join(cpp)+"\n",encoding="utf-8")
    return all_api
