Scriptname ArcaneConduitPort Hidden
; Generated: explicit save-scoped character key. Not the Starfield ABI.
Float Function GetEssence(Int character) Global Native
Float Function GetMaxEssence(Int character) Global Native
Float Function GetEssencePercent(Int character) Global Native
Float Function GetEssenceRechargeRate(Int character) Global Native
Float Function TickEssence(Int character, Float seconds) Global Native
Bool Function SpendEssence(Int character, Float amount) Global Native
Function DrainEssence(Int character, Float amount) Global Native
Function RefillEssence(Int character) Global Native
Bool Function ConfigureCharacter(Int character, Int rank, Float bonus, Float gearCapacity, Float gearRegen, Float gearDelay, Float gearCost, Bool inCombat) Global Native
Bool Function BeginCharge(Int character, Int slot, Float nominal) Global Native
Bool Function CommitCharge(Int character, Int slot) Global Native
Bool Function CancelCharge(Int character, Int slot) Global Native
Function ForgetCharacter(Int character) Global Native
Function ResetSession() Global Native
Int Function PortCatalogCount(Int kind) Global Native
Bool Function PortSetRune(Int actor, Int weapon, Int x, Int y, Int kind, Int index) Global Native
Bool Function PortCompileWeapon(Int actor, Int weapon) Global Native
Float Function PortCompiledCost(Int actor, Int weapon) Global Native
Int Function PortCompiledBranches(Int actor, Int weapon) Global Native
Int Function PortUnresolved(Int actor, Int weapon) Global Native
Int Function PortVirtualRecordCount() Global Native
