-- Included by SFCoreFixes/xmake.lua. os.projectdir() is the shared build host.
-- Gameplay modules live under plugins/<name>/ as ordinary C++. They compile
-- into this one DLL so the game maps a single SFSE plugin, but the source
-- stays split so any of them can be lifted back out as its own target.
-- Include dirs are per-file: each module has a Config.h of its own.

local function add_gameplay_sources(dir)
    add_files(dir .. "/src/**.cpp", { includedirs = path.join(os.scriptdir(), dir, "src") })
    add_headerfiles(dir .. "/src/**.h")
end

-- A build never touches Data. It stages the DLL and its data files under
-- <game>/Build/Data (same layout as Data); tools/install_build.py installs
-- them, backing up what it replaces and never overwriting a tuned INI.
local function stage_shared()
    after_build(function(t)
        local game = path.join(os.projectdir(), "..")
        local dest = path.join(game, "Build", "Data", "SFSE", "Plugins")
        os.mkdir(dest)
        os.cp(t:targetfile(), dest)

        local runtime = path.join(game, "ArcaneConduit", "MadScience")
        local styles = path.join(game, "ArcaneConduit", "docs", "Aetherguard-Concepts", "Combat", "Movesets")
        local styleDest = path.join(dest, "ArcaneConduit", "Aetherguard", "Movesets")
        os.mkdir(styleDest)
        os.cp(path.join(styles, "*.aeg"), styleDest)
        local inis = {
            "MadScience.ini",
            "plugins/ArcaneConduit/ArcaneConduit.ini",
            "plugins/EchoIntercept/EchoIntercept.ini",
            "plugins/FluidProbe/FluidProbe.ini",
            "plugins/ShipWeaponPowers/ShipWeaponPowers.ini",
            "plugins/MeleeKnockout/MeleeKnockout.ini",
            "plugins/DualWield/DualWield.ini",
            "plugins/FriendlyFire/FriendlyFire.ini",
            "plugins/CreatureMount/CreatureMount.ini",
            "plugins/FluidProbe/TheUnifyingForcePapyrusExtender.ini",
        }
        for _, rel in ipairs(inis) do
            local owned = rel == "MadScience.ini" or rel:find("^plugins/ArcaneConduit/")
            local src = path.join(owned and runtime or os.projectdir(), rel)
            if os.isfile(src) then
                os.cp(src, dest)
            end
        end

        local matSrc = path.join(os.projectdir(), "plugins", "FluidProbe", "Materials")
        local matDest = path.join(dest, "MadScience", "Materials")
        if os.isdir(matSrc) then
            os.mkdir(matDest)
            os.cp(path.join(matSrc, "*.ini"), matDest)
        end

        local segSrc = path.join(os.projectdir(), "plugins", "FluidProbe", "Segments")
        local segDest = path.join(dest, "MadScience", "Segments")
        if os.isdir(segSrc) then
            os.mkdir(segDest)
            os.cp(path.join(segSrc, "*.json"), segDest)
        end
        local mountSegSrc = path.join(os.projectdir(), "plugins", "CreatureMount", "Segments")
        if os.isdir(mountSegSrc) then
            os.mkdir(segDest)
            os.cp(path.join(mountSegSrc, "*.json"), segDest)
        end

        local mtSrc = path.join(os.projectdir(), "..", "ArcaneConduit", "spells", "MagiTechModifiers.json")
        if os.isfile(mtSrc) then
            local mtDest = path.join(dest, "MadScience")
            os.mkdir(mtDest)
            os.cp(mtSrc, path.join(mtDest, "MagiTechModifiers.json"))
        end

        local essenceGear = path.join(os.projectdir(), "plugins", "ModAssembly", "config", "ArcaneEssence.json")
        if os.isfile(essenceGear) then
            local gearDest = path.join(dest, "MadScience", "ModAssembly")
            os.mkdir(gearDest)
            os.cp(essenceGear, gearDest)
        end

        -- AlchemyBind.json and Binds/*.json are staged by the companion ESM builders
        -- (XEditAssist/tools), next to the plugins they belong to.

        local txSrc = path.join(os.projectdir(), "..", "ArcaneConduit", "Assets", "Transcendence", "ship_registry.json")
        if os.isfile(txSrc) then
            for _, sub in ipairs({ "Biometal", "Transcendence" }) do
                local txDest = path.join(dest, "MadScience", sub)
                os.mkdir(txDest)
                os.cp(txSrc, path.join(txDest, "ship_registry.json"))
            end
        end

        local ndRoot = path.join(os.projectdir(), "..", "ArcaneConduit", "assets", "NovaDriftOption")
        local ndReg = path.join(ndRoot, "registry")
        if os.isdir(ndReg) then
            local ndDest = path.join(dest, "MadScience", "NovaDriftOption")
            os.mkdir(ndDest)
            os.cp(path.join(ndReg, "*.json"), ndDest)
            local ndIni = path.join(ndRoot, "option.ini")
            if os.isfile(ndIni) then
                os.cp(ndIni, path.join(ndDest, "option.ini"))
            end
        end
        local ndData = path.join(ndRoot, "Data")
        if os.isdir(ndData) then
            local gameData = path.join(game, "Build", "Data")
            os.mkdir(path.join(gameData, "Textures", "ArcaneConduit", "NovaDrift"))
            os.mkdir(path.join(gameData, "Materials", "ArcaneConduit"))
            os.mkdir(path.join(gameData, "Sound", "ArcaneConduit"))
            local tex = path.join(ndData, "Textures", "ArcaneConduit", "NovaDrift")
            if os.isdir(tex) then
                os.cp(path.join(tex, "*"), path.join(gameData, "Textures", "ArcaneConduit", "NovaDrift"))
            end
            local mat = path.join(ndData, "Materials", "ArcaneConduit")
            if os.isdir(mat) then
                os.cp(path.join(mat, "*.mat"), path.join(gameData, "Materials", "ArcaneConduit"))
            end
            local snd = path.join(ndData, "Sound", "ArcaneConduit")
            if os.isdir(snd) then
                os.cp(path.join(snd, "*"), path.join(gameData, "Sound", "ArcaneConduit"))
            end
        end

        local spellData = path.join(os.projectdir(), "..", "ArcaneConduit", "spells")
        os.mkdir(path.join(dest, "MadScience"))
        for _, file in ipairs({"ImportedSpellProfiles.json", "SummonTames.json"}) do
            os.cp(path.join(spellData, file), path.join(dest, "MadScience", file))
        end

        local templateSrc = path.join(runtime, "plugins", "ArcaneConduit", "Templates")
        local templateDest = path.join(dest, "ArcaneConduit", "Templates")
        if os.isdir(templateSrc) then
            os.mkdir(templateDest)
            os.cp(path.join(templateSrc, "*.json"), templateDest)
        end
        local schools = path.join(runtime, "plugins", "ArcaneConduit", "schools.json")
        if os.isfile(schools) then
            os.mkdir(path.join(dest, "ArcaneConduit"))
            os.cp(schools, path.join(dest, "ArcaneConduit", "schools.json"))
        end
        local behaviours = path.join(runtime, "plugins", "ArcaneConduit", "behaviours.json")
        if os.isfile(behaviours) then
            os.mkdir(path.join(dest, "ArcaneConduit"))
            os.cp(behaviours, path.join(dest, "ArcaneConduit", "behaviours.json"))
        end

        local magitech = path.join(os.projectdir(), "..", "ArcaneConduit", "spells", "MagiTechModifiers.json")
        if os.isfile(magitech) then
            local magDest = path.join(dest, "MadScience")
            os.mkdir(magDest)
            os.cp(magitech, path.join(magDest, "MagiTechModifiers.json"))
        end

        -- Retired DLL names (SFCoreFixes, ArcaneConduit, ...) are moved out of Data
        -- by tools/install_build.py, with a backup, not deleted here.

        print("staged " .. t:name() .. " -> " .. dest .. "  (install: python tools/install_build.py --apply)")
    end)
end

target("MadScience", function()
    -- Keep compiler debug info in the objects so parallel MSVC jobs do
    -- not depend on mspdbsrv. The linker still emits MadScience.pdb.
    if is_plat("windows") and is_mode("debug", "releasedbg") then
        set_symbols("debug", "embed")
    end

    add_rules("commonlibsf.plugin", {
        name = "MadScience",
        author = "MadScience",
        description = "Mad science magitech: Arcane Conduit, Echo Intercept, Ship Weapon Powers, melee knockout, creature mount. Optional engine extras; no Engine Fixes clones.",
        email = "none@example.com",
        options = {
            sig_scanning = true,
            address_library = true,
        }
    })

    add_deps("zlib_inflate")
    -- Engine fixes and shared utilities stay in the sibling SFCoreFixes project.
    local engine = path.join(os.projectdir(), "src")
    add_files(path.join(engine, "**.cpp"))
    add_headerfiles(path.join(engine, "**.h"))
    add_includedirs(engine)
    add_files("src/**.cpp")
    add_headerfiles("src/**.h")
    add_includedirs("src")
    set_pcxxheader("src/PCH.h")

    local combat = path.join(os.scriptdir(), "../docs/Aetherguard-Concepts/Combat")
    add_files(path.join(combat, "Combat.cpp"), path.join(combat, "Catalog.cpp"))

    add_files("plugins/ArcaneConduit/src/**.cpp", {
        includedirs = { path.join(os.scriptdir(), "plugins/ArcaneConduit/src"), path.join(os.scriptdir(), "plugins/FluidProbe/src"), path.join(os.scriptdir(), "plugins/CreatureMount/src") }
    })
    add_headerfiles("plugins/ArcaneConduit/src/**.h")
    add_includedirs(path.join(os.projectdir(), "../SFMAG/tools/vendor/deps/json/single_include"))
    add_gameplay_sources("plugins/EchoIntercept")
    add_gameplay_sources("plugins/FluidProbe")
    add_files("plugins/ShipWeaponPowers/src/**.cpp", {
        includedirs = {
            path.join(os.scriptdir(), "plugins/ShipWeaponPowers/src"),
            path.join(os.scriptdir(), "plugins/FluidProbe/src"),
            path.join(os.scriptdir(), "plugins/ArcaneConduit/src"),
            path.join(os.scriptdir(), "plugins/CreatureMount/src")
        }
    })
    add_headerfiles("plugins/ShipWeaponPowers/src/**.h")
    add_gameplay_sources("plugins/MeleeKnockout")
    -- DualWield reads keys through the Conduit's input hook (ARC::Input).
    add_files("plugins/DualWield/src/**.cpp", {
        includedirs = { path.join(os.scriptdir(), "plugins/DualWield/src"), path.join(os.scriptdir(), "plugins/ArcaneConduit/src") }
    })
    add_headerfiles("plugins/DualWield/src/**.h")
    add_gameplay_sources("plugins/FriendlyFire")
    add_files("plugins/CreatureMount/src/**.cpp", {
        includedirs = { path.join(os.scriptdir(), "plugins/CreatureMount/src"), path.join(os.scriptdir(), "plugins/FluidProbe/src"), path.join(os.scriptdir(), "plugins/ArcaneConduit/src") }
    })
    add_headerfiles("plugins/CreatureMount/src/**.h")

    add_syslinks("kernel32", "psapi", "ole32", "xaudio2", "mfplat", "mfreadwrite", "mfuuid", "xinput")

    stage_shared()
end)

