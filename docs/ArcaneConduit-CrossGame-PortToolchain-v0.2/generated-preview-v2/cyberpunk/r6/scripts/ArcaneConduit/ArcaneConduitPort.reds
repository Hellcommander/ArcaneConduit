// Generated: explicit save-scoped character key. Not the Starfield ABI.
public native class ArcaneConduitPort extends IScriptable {
    public native func GetEssence(character: Int32) -> Float;
    public native func GetMaxEssence(character: Int32) -> Float;
    public native func GetEssencePercent(character: Int32) -> Float;
    public native func GetEssenceRechargeRate(character: Int32) -> Float;
    public native func TickEssence(character: Int32, seconds: Float) -> Float;
    public native func SpendEssence(character: Int32, amount: Float) -> Bool;
    public native func DrainEssence(character: Int32, amount: Float) -> Void;
    public native func RefillEssence(character: Int32) -> Void;
    public native func ConfigureCharacter(character: Int32, rank: Int32, bonus: Float, gearCapacity: Float, gearRegen: Float, gearDelay: Float, gearCost: Float, inCombat: Bool) -> Bool;
    public native func BeginCharge(character: Int32, slot: Int32, nominal: Float) -> Bool;
    public native func CommitCharge(character: Int32, slot: Int32) -> Bool;
    public native func CancelCharge(character: Int32, slot: Int32) -> Bool;
    public native func ForgetCharacter(character: Int32) -> Void;
    public native func ResetSession() -> Void;
    public native func PortCatalogCount(kind: Int32) -> Int32;
    public native func PortSetRune(actor: Int32, weapon: Int32, x: Int32, y: Int32, kind: Int32, index: Int32) -> Bool;
    public native func PortCompileWeapon(actor: Int32, weapon: Int32) -> Bool;
    public native func PortCompiledCost(actor: Int32, weapon: Int32) -> Float;
    public native func PortCompiledBranches(actor: Int32, weapon: Int32) -> Int32;
    public native func PortUnresolved(actor: Int32, weapon: Int32) -> Int32;
    public native func PortVirtualRecordCount() -> Int32;
}
