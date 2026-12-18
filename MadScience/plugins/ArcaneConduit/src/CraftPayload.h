#pragma once
#include "SpellGrid.h"
#include <algorithm>
#include <optional>

namespace ARC::Grid::CraftPayload
{
    struct Entry
    {
        RE::SpellItem* spell{};
        std::optional<Branch::CraftedForm> recipe;
    };

    inline const Branch::CraftedForm* At(const Branch& branch, std::size_t slot)
    {
        const auto found = std::ranges::find(branch.crafted, slot, &Branch::CraftedForm::slot);
        return found == branch.crafted.end() ? nullptr : &*found;
    }

    inline bool Valid(const Branch& branch)
    {
        for (std::size_t i = 0; i < branch.crafted.size(); ++i) {
            const auto& r = branch.crafted[i];
            if (r.slot >= branch.spells.size() || r.recipe.empty() || branch.spells[r.slot] != r.source) return false;
            for (std::size_t j = 0; j < i; ++j) if (branch.crafted[j].slot == r.slot) return false;
        }
        for (std::size_t i = 0; i < branch.spells.size(); ++i)
            if (!branch.spells[i] && !At(branch, i)) return false;
        return true;
    }

    inline std::vector<Entry> Entries(const Branch& branch)
    {
        std::vector<Entry> out;
        out.reserve(branch.spells.size());
        for (std::size_t i = 0; i < branch.spells.size(); ++i) {
            const auto* r = At(branch, i);
            out.push_back({branch.spells[i], r ? std::optional<Branch::CraftedForm>{*r} : std::nullopt});
        }
        return out;
    }

    inline void Assign(Branch& branch, const std::vector<Entry>& entries)
    {
        branch.spells.clear();
        branch.crafted.clear();
        for (const auto& entry : entries) {
            const auto slot = branch.spells.size();
            branch.spells.push_back(entry.spell);
            if (entry.recipe) {
                auto r = *entry.recipe;
                r.slot = slot;
                r.source = entry.spell;
                branch.crafted.push_back(std::move(r));
            }
        }
    }

    // Only ordinary static payloads deduplicate. Every paid-for recipe is an
    // independent entry, including identical recipes from two different banks.
    inline void Append(std::vector<Entry>& entries, Entry entry)
    {
        if (entry.recipe || (entry.spell && std::ranges::none_of(entries, [&](const Entry& old) {
                return !old.recipe && old.spell == entry.spell;
            }))) entries.push_back(std::move(entry));
    }

    // Return true when the partner becomes the primary. Grafting keeps the
    // displaced payload even if its source template equals the new primary.
    inline bool Graft(std::vector<Entry>& entries, const Entry& shape, bool hang)
    {
        if (entries.empty()) {
            entries.push_back(shape);
            return true;
        }
        if (hang) {
            Append(entries, shape);
            return false;
        }
        auto displaced = std::move(entries.front());
        entries.front() = shape;
        Append(entries, std::move(displaced));
        return true;
    }

    // Generic scratch touch delivery needs the weapon's bolt. If two scratch
    // deliveries share a fusion root, lead with touch and dispatch the self /
    // actor-target entries separately. Never replace a native authored shape.
    inline void LeadScratchContact(std::vector<Entry>& entries)
    {
        if (entries.empty() || entries.front().spell || !entries.front().recipe ||
            entries.front().recipe->delivery == "touch") return;
        const auto lead = std::ranges::find_if(entries, [](const Entry& e) {
            return !e.spell && e.recipe && e.recipe->delivery == "touch";
        });
        if (lead != entries.end()) std::rotate(entries.begin(), lead, lead + 1);
    }
}
