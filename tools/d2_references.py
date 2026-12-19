"""Exact D2RMM references for new conversions. Legacy presets remain playable."""
CONTENT = frozenset("""
AmazonArcaneBallistics AmazonBloodMagic AmazonSpiritborn
AssassinAlchemyTools AssassinAstralMagic AssassinKnifeArts AssassinRogue
BarbarianBerserker BarbarianChainMagic BarbarianSpiritsShaman DarknessMagicNecro
DruidBaromancy DruidCindertusk DruidEarthMagic DruidGiantRaven DruidHydromancy DruidPoisonDisaster
DruidSummoningRunecaster DruidWeatherMagic DruidWildBoar DruidWildSpirits
NecromancerAcidMagic NecromancerRathma NecromancerSanguimancy PaladinOaths QuillRatDruid
SorceressCosmicMagic SorceressElementalist SorceressSecondPages SorceressSpellwright
WarlockArchetypes WarlockEldritchHorror WarlockRiftcaller WarlockVoidMagic
""".split())
REFERENCE = frozenset("""
ClasslessPages PageBalance ResistCurve SaveFormatExtended SkillModifiers SkillPageIcons SkillTabLayout
""".split())
BODIES = {
    "DruidGiantRaven": {"rv_raven_ai"},
    "DruidWildBoar": {"wb_wild_boar"},
    "QuillRatDruid": {"qr_thornbear", "qr_spikecoat", "qr_quill_nest", "qr_spine_wall"},
}


RETIRED = {"d2_body_qr_quill_bear", "d2_body_rv_giant_raven"}
BODY_PREFIXES = {"rv_": "DruidGiantRaven", "wb_": "DruidWildBoar", "qr_": "QuillRatDruid"}


def allowed(mod, kind, name):
    if mod not in CONTENT:
        return False
    if mod in BODIES and kind == "character":
        return name.lower() in BODIES[mod]
    return True
