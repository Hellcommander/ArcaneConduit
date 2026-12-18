#include "../src/CraftPayload.h"
#include <cassert>
#include <iostream>

using namespace ARC::Grid;
using namespace ARC::Grid::CraftPayload;

// Pointer identity is enough; no engine objects are dereferenced.
RE::SpellItem* id(std::size_t n) { return reinterpret_cast<RE::SpellItem*>(n); }
Entry recipe(RE::SpellItem* source, const char* text, const char* delivery)
{
    return {source, Branch::CraftedForm{source, 0, text, delivery, 0}};
}

int main()
{
    Branch root, shape;
    auto* shared = id(1);
    Assign(root, {recipe(shared, "fire", "touch")});
    Assign(shape, {recipe(shared, "frost", "touch")});
    auto entries = Entries(root);
    Append(entries, Entries(shape).front());
    Assign(root, entries);
    assert(Valid(root));
    assert(root.spells.size() == 2 && root.crafted.size() == 2);
    assert(At(root, 0)->recipe == "fire" && At(root, 1)->recipe == "frost");

    // Same static template, true shape graft: main becomes the partner, the
    // displaced authored recipe is retained as a payload with a new slot.
    entries = {recipe(shared, "fire", "touch")};
    assert(Graft(entries, recipe(shared, "frost", "touch"), false));
    Assign(root, entries);
    assert(Valid(root));
    assert(At(root, 0)->recipe == "frost" && At(root, 1)->recipe == "fire");

    // New spells need no static pointer. A scratch self effect and a scratch
    // contact effect must coexist and preserve per-entry delivery.
    entries = {recipe(nullptr, "heal", "self")};
    Append(entries, recipe(nullptr, "shock", "touch"));
    Assign(root, entries);
    assert(Valid(root));
    assert(At(root, 0)->delivery == "self" && At(root, 1)->delivery == "touch");
    LeadScratchContact(entries);
    Assign(root, entries);
    assert(At(root, 0)->recipe == "shock" && At(root, 1)->recipe == "heal");

    // Actor-only and contact spells have independent delivery. Contact owns
    // the weapon bolt; actor-target dispatch remains a separate recipe.
    entries = {recipe(nullptr, "fear", "actor"), recipe(nullptr, "shock", "touch")};
    LeadScratchContact(entries);
    Assign(root, entries);
    assert(At(root, 0)->recipe == "shock" && At(root, 1)->delivery == "actor");

    // Override carries rather than replaces the crafted recipe. Static
    // duplicates still deduplicate; a static payload may share a donor with
    // a crafted payload without being considered the same effect.
    entries = {{shared, std::nullopt}, recipe(shared, "fire", "touch")};
    Append(entries, {shared, std::nullopt});
    Append(entries, recipe(shared, "fire", "touch"));
    Assign(root, entries);
    assert(Valid(root) && root.spells.size() == 3);
    assert(!At(root, 0) && At(root, 1) && At(root, 2));

    // Trigger promotion removes an entry then remaps the remaining slots.
    auto child = entries[1];
    entries.erase(entries.begin() + 1);
    Assign(root, entries);
    Assign(shape, {child});
    assert(Valid(root) && Valid(shape));
    assert(At(root, 1)->recipe == "fire" && At(shape, 0)->recipe == "fire");

    root.crafted[0].slot = 10;
    assert(!Valid(root));
    root.crafted[0].slot = 0;
    root.crafted.push_back(root.crafted[0]);
    assert(!Valid(root));
    std::cout << "CraftPayload: eight regression groups passed\n";
}
