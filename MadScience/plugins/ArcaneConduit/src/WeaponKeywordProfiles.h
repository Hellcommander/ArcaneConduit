#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <cstddef>
#include <string_view>

namespace ARC::WeaponKeywordProfiles
{
	// These identities describe the item, independent of game records or FormIDs.
	enum class Role {
		HeavyConduit, Launcher, Forearm, SMG, Bow, Sling, Shield, Chain,
		Rope, Nunchaku, Flail, Whip, Wand, Staff, Orb, Device, Count
	};

	struct Profile
	{
		std::string_view identity;
		const char* gameKeyword;
		const char* existingModKeyword;
		const char* dynamicKeyword;
	};

	inline constexpr std::array profiles{
		Profile{ "conduit.heavy", "WeaponTypeHeavyGun", "", "ArcWeaponHeavyConduit" },
		Profile{ "conduit.launcher", "WeaponTypeExplosive", "", "ArcWeaponLauncher" },
		Profile{ "conduit.forearm", "WeaponTypeForearm", "", "ArcWeaponForearm" },
		Profile{ "conduit.smg", "WeaponTypeSMG", "", "ArcWeaponSMG" },
		Profile{ "conduit.bow", "WeaponTypeBow", "", "ArcWeaponBow" },
		Profile{ "arc7.sling", "WeaponTypePistol", "", "ArcWeaponSling" },
		Profile{ "cs770a.shield", "WeaponTypeShield", "MS_CombatShield", "ArcWeaponShield" },
		Profile{ "magitech.chain", "WeaponTypeChain", "", "ArcWeaponChain" },
		Profile{ "magitech.rope", "WeaponTypeRope", "", "ArcWeaponRope" },
		Profile{ "magitech.nunchaku", "WeaponTypeNunchaku", "", "ArcWeaponNunchaku" },
		Profile{ "magitech.flail", "WeaponTypeFlail", "", "ArcWeaponFlail" },
		Profile{ "magitech.whip", "WeaponTypeWhip", "", "ArcWeaponWhip" },
		Profile{ "magitech.wand", "WeaponTypeWand", "", "ArcWeaponWand" },
		Profile{ "magitech.staff", "WeaponTypeStaff", "", "ArcWeaponStaff" },
		Profile{ "magitech.orb", "WeaponTypeOrb", "", "ArcWeaponOrb" },
		Profile{ "magitech.device", "WeaponTypeDevice", "", "ArcWeaponDevice" },
	};
	static_assert(profiles.size() == static_cast<std::size_t>(Role::Count));

	[[nodiscard]] constexpr const Profile& Of(Role role)
	{
		return profiles[static_cast<std::size_t>(role)];
	}

	struct Item
	{
		std::string_view editorID;
		Role role;
	};

	// These models have no reachable heavy geometry, even before the first
    // animation update. Index zero and ARC-7 keep their own configurable bases.
    [[nodiscard]] constexpr std::string_view FrameBase(std::size_t form) {
        switch(form) {
        case 1: return "Arc_Weap_ConduitLauncher";
        case 2: return "Arc_Weap_ConduitForearm";
        case 3: return "Arc_Weap_ConduitSMG";
        case 4: return "Arc_Weap_ConduitBow";
        default: return {};
        }
    }
    inline constexpr std::array items{
        Item{ FrameBase(1), Role::Launcher },
        Item{ FrameBase(2), Role::Forearm },
        Item{ FrameBase(3), Role::SMG },
        Item{ FrameBase(4), Role::Bow },
		Item{ "Arc_Weap_Conduit", Role::HeavyConduit },
		Item{ "Arc_Weap_MagitechLauncher", Role::Launcher },
		Item{ "Arc_Weap_MagitechLauncher_Mk2", Role::Launcher },
		Item{ "Arc_Weap_MagitechLauncher_Mk3", Role::Launcher },
		Item{ "Arc_Weap_MagitechFlamelord", Role::Launcher },
		Item{ "MS_CS770A", Role::Shield },
		Item{ "Arc_Weap_MagitechChain", Role::Chain },
		Item{ "Arc_Weap_MagitechRope", Role::Rope },
		Item{ "Arc_Weap_MagitechNunchaku", Role::Nunchaku },
		Item{ "Arc_Weap_MagitechFlail", Role::Flail },
		Item{ "Arc_Weap_MagitechWhip", Role::Whip },
		Item{ "Arc_Weap_MagitechWand", Role::Wand },
		Item{ "Arc_Weap_MagitechStaff", Role::Staff },
		Item{ "Arc_Weap_MagitechOrb", Role::Orb },
		Item{ "Arc_Weap_MagitechDevice", Role::Device },
	};

	[[nodiscard]] constexpr Role ForItem(std::string_view editorID)
	{
		if (editorID.starts_with("ARC7_Weapon_") && editorID.size() > 12) return Role::Sling;
		for (const auto& item : items) {
			if (item.editorID == editorID) return item.role;
		}
		return Role::Count;
	}

    // Numeric form indices are the original save format. Role strings also
    // distinguish the static device, shield and individual melee variants.
    inline constexpr std::array craftRoles{
        Role::HeavyConduit, Role::Launcher, Role::Forearm, Role::SMG, Role::Bow, Role::Sling
    };

    [[nodiscard]] constexpr Role FromIdentity(std::string_view id)
    {
        for (std::size_t i = 0; i < profiles.size(); ++i)
            if (profiles[i].identity == id) return static_cast<Role>(i);
        return Role::Count;
    }

    // The DynamicForms owner and key are authoritative. editorID is only
    // metadata from older sidecars, never a request to register an engine ID.
    template<class Json>
    [[nodiscard]] Role KeywordRole(const Json& data)
    {
        if (!data.is_object()) return Role::Count;
        const auto role = data.find("role");
        const auto label = data.find("editorID");
        for (std::size_t i=0; i<profiles.size(); ++i) {
            const auto& p = profiles[i];
            if (role != data.end() && (!role->is_string() || role->template get_ref<const std::string&>() != p.identity)) continue;
            if (label != data.end() && *label != p.dynamicKeyword) continue;
            if (role != data.end() || label != data.end()) return static_cast<Role>(i);
        }
        return Role::Count;
    }

    [[nodiscard]] constexpr Role ForCraft(std::string_view base, std::size_t form)
    {
        if (form >= craftRoles.size()) return Role::Count;
        const auto authored = ForItem(base);
        if (form == 0) return authored;
        if (craftRoles[form] == Role::Sling)
            return authored == Role::Sling ? Role::Sling : Role::Count;
        if (craftRoles[form] == Role::Forearm && authored == Role::Staff) return Role::Forearm;
        if (authored != Role::HeavyConduit && authored != craftRoles[form]) return Role::Count;
        return craftRoles[form];
    }

    template<class Json>
    [[nodiscard]] Role ForPayload(const Json& data, std::string_view fallback)
    {
        if (!data.is_object()) return ForItem(fallback);
        if (const auto id = data.find("weaponRole"); id != data.end() && id->is_string()) {
            const auto role = FromIdentity(id->template get<std::string>());
            if (role != Role::Count) return role;
        }
        const auto base = data.find("base");
        const auto authored = base != data.end() && base->is_string() ?
            ForItem(base->template get<std::string>()) : ForItem(fallback);
        if (const auto form = data.find("conduitWeaponForm"); form != data.end()) {
            if (!form->is_number_integer() || *form < 0 || *form >= craftRoles.size()) return Role::Count;
            const auto i = form->template get<std::size_t>();
            // Form zero was also written for devices and standalone weapons.
            if (i == 0 && authored != Role::Count) return authored;
            return craftRoles[i];
        }
        return authored;
    }

    // Only a compatible authored record can supply the copied weapon data.
    // A historical, unchambered sling remains selectable for refit but has
    // no valid chamber from which to restore sockets, ammo or firing stats.
    [[nodiscard]] constexpr bool Compatible(std::string_view base, Role role)
    {
        if (role == Role::Count) return false;
        if (ForItem(base) == role) return true;
        for (std::size_t i = 1; i < craftRoles.size(); ++i)
            if (role == craftRoles[i]) return ForCraft(base,i) == role;
        return false;
    }

    template<class Json>
    [[nodiscard]] std::string RestoreBase(const Json& data)
    {
        if (!data.is_object()) return {};
        const auto base = data.find("base");
        if (base != data.end() && !base->is_string()) return {};
        const std::string key = base == data.end() ? "Arc_Weap_Conduit" : base->template get<std::string>();
        return Compatible(key,ForPayload(data,key)) ? key : std::string{};
    }
}
