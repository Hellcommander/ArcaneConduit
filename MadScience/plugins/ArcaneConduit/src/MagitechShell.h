#pragma once
#include <string_view>
namespace ARC::ShellIdentity {
constexpr bool matches(std::string_view projectile,std::string_view ammo) {
    return projectile=="Arc_Proj_MagitechShell" || ammo=="Arc_Ammo_MagitechShell" ||
        ammo=="Arc_Ammo_MagitechShell_Mk2" || ammo=="Arc_Ammo_MagitechShell_Mk3";
}
}
