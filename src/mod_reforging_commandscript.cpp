/*
 * Credits: silviu20092
 */

#include <unordered_map>
#include "CharacterCache.h"
#include "Chat.h"
#include "DatabaseEnv.h"
#include "ObjectAccessor.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "ScriptMgr.h"
#include "StringConvert.h"
#include "StringFormat.h"
#include "Tokenize.h"
#include "item_reforge.h"

using namespace Acore::ChatCommands;

class mod_reforging_commandscript : public CommandScript
{
private:
    struct SlotSpec
    {
        uint32 slot;
        uint32 item;
        uint32 from;
        uint32 to;
    };

    struct EquippedItem
    {
        uint32 itemGuid;
        uint32 entry;
    };

public:
    mod_reforging_commandscript() : CommandScript("mod_reforging_commandscript") {}

    ChatCommandTable GetCommands() const override
    {
        static ChatCommandTable reforgeTable =
        {
            { "apply", HandleReforgeApplyCommand, SEC_ADMINISTRATOR, Console::Yes },
        };

        static ChatCommandTable commandTable =
        {
            { "reforge", reforgeTable },
        };

        return commandTable;
    }

private:
    static std::string Line(uint32 slot, char const* status, std::string const& text)
    {
        return Acore::StringFormat("{} {} {}", slot, status, text);
    }

    static std::string ReforgeText(uint32 from, uint32 to)
    {
        return Acore::StringFormat("{} -> {}", sItemReforge->StatTypeToString(from),
            sItemReforge->StatTypeToString(to));
    }

    // "" when the spec can be tried against the character, else why it can't
    static std::string Precheck(SlotSpec const& spec, std::vector<bool>& seen)
    {
        if (spec.slot >= EQUIPMENT_SLOT_END)
            return "slot out of range";

        if (seen[spec.slot])
            return "slot given twice";

        seen[spec.slot] = true;

        if ((spec.from == 0) != (spec.to == 0))
            return "from and to must both be 0 or both be stats";

        if (spec.from != 0 && (spec.from == spec.to || !sItemReforge->IsReforgeableStat(spec.from) ||
            !sItemReforge->IsReforgeableStat(spec.to)))
            return "not a reforgeable stat pair";

        return "";
    }

    static bool IsSame(std::optional<ItemReforge::ReforgingData> const& current, SlotSpec const& spec)
    {
        if (!current)
            return spec.from == 0;

        return current->stat_decrease == spec.from && current->stat_increase == spec.to;
    }

    static std::string ApplyOnline(Player* player, Item* item, SlotSpec const& spec)
    {
        auto current = sItemReforge->GetReforgingData(item);
        if (IsSame(current, spec))
            return Line(spec.slot, "unchanged", spec.from ? ReforgeText(spec.from, spec.to) : "no reforge");

        if (spec.from == 0)
        {
            sItemReforge->SetEquippedReforge(player, item, 0, 0, 0);
            return Line(spec.slot, "removed", ReforgeText(current->stat_decrease, current->stat_increase));
        }

        uint32 amount = sItemReforge->ReforgeAmount(item->GetTemplate(), spec.from, spec.to);
        if (!amount)
            return Line(spec.slot, "invalid", "this item can't take that reforge");

        sItemReforge->SetEquippedReforge(player, item, spec.from, spec.to, amount);
        return Line(spec.slot, "applied", ReforgeText(spec.from, spec.to));
    }

    static std::string ApplyOffline(uint32 owner, EquippedItem const& equipped, SlotSpec const& spec)
    {
        ItemTemplate const* proto = sObjectMgr->GetItemTemplate(equipped.entry);
        auto current = sItemReforge->GetReforgingData(equipped.itemGuid);
        if (IsSame(current, spec))
            return Line(spec.slot, "unchanged", spec.from ? ReforgeText(spec.from, spec.to) : "no reforge");

        if (spec.from == 0)
        {
            sItemReforge->EraseStoredReforge(equipped.itemGuid);
            return Line(spec.slot, "removed", ReforgeText(current->stat_decrease, current->stat_increase));
        }

        uint32 amount = sItemReforge->ReforgeAmount(proto, spec.from, spec.to);
        if (!amount)
            return Line(spec.slot, "invalid", "this item can't take that reforge");

        sItemReforge->SetStoredReforge(owner, equipped.itemGuid, spec.from, spec.to, amount);
        return Line(spec.slot, "applied", ReforgeText(spec.from, spec.to));
    }

    static bool HandleReforgeApplyCommand(ChatHandler* handler, std::string charName, Tail args)
    {
        if (!sItemReforge->GetEnabled())
        {
            handler->SendErrorMessage("Reforging is disabled.");
            return false;
        }

        std::vector<SlotSpec> specs;
        for (std::string_view token : Acore::Tokenize(args, ' ', false))
        {
            std::vector<std::string_view> parts = Acore::Tokenize(token, ':', true);
            Optional<uint32> values[4];
            for (size_t i = 0; i < parts.size() && i < 4; ++i)
                values[i] = Acore::StringTo<uint32>(parts[i]);

            if (parts.size() != 4 || !values[0] || !values[1] || !values[2] || !values[3])
            {
                handler->SendErrorMessage("Bad slot spec '{}', expected <slot>:<item>:<from>:<to>.", token);
                return false;
            }

            specs.push_back({ *values[0], *values[1], *values[2], *values[3] });
        }

        if (specs.empty())
        {
            handler->SendErrorMessage("Usage: .reforge apply <character> <slot>:<item>:<from>:<to> ...");
            return false;
        }

        if (!normalizePlayerName(charName))
        {
            handler->SendErrorMessage("Bad character name.");
            return false;
        }

        ObjectGuid guid = sCharacterCache->GetCharacterGuidByName(charName);
        if (!guid)
        {
            handler->SendErrorMessage("Character {} not found.", charName);
            return false;
        }

        Player* player = ObjectAccessor::FindConnectedPlayer(guid);
        if (player && !player->IsInWorld())
        {
            handler->SendErrorMessage("Character {} is changing maps, try again in a moment.", charName);
            return false;
        }

        std::vector<bool> seen(EQUIPMENT_SLOT_END, false);
        std::vector<std::string> invalid;
        for (SlotSpec const& spec : specs)
            invalid.push_back(Precheck(spec, seen));

        std::unordered_map<uint32, EquippedItem> equippedBySlot;
        if (!player)
        {
            QueryResult result = CharacterDatabase.Query("SELECT ci.slot, ci.item, ii.itemEntry FROM "
                "character_inventory ci JOIN item_instance ii ON ii.guid = ci.item WHERE ci.guid = {} AND "
                "ci.bag = 0", guid.GetCounter());
            if (result)
            {
                do
                {
                    Field* fields = result->Fetch();
                    equippedBySlot[fields[0].Get<uint32>()] = { fields[1].Get<uint32>(), fields[2].Get<uint32>() };
                } while (result->NextRow());
            }
        }

        handler->PSendSysMessage("character {} {}", charName, player ? "online" : "offline");

        for (size_t i = 0; i < specs.size(); ++i)
        {
            SlotSpec const& spec = specs[i];
            std::string line;
            if (!invalid[i].empty())
            {
                line = Line(spec.slot, "invalid", invalid[i]);
            }
            else if (player)
            {
                Item* item = player->GetItemByPos(INVENTORY_SLOT_BAG_0, spec.slot);
                if (!item || item->GetEntry() != spec.item)
                    line = Line(spec.slot, "mismatch", item ? Acore::StringFormat("item {} is equipped",
                        item->GetEntry()) : "nothing is equipped");
                else
                    line = ApplyOnline(player, item, spec);
            }
            else
            {
                auto itr = equippedBySlot.find(spec.slot);
                if (itr == equippedBySlot.end() || itr->second.entry != spec.item)
                    line = Line(spec.slot, "mismatch", itr != equippedBySlot.end() ?
                        Acore::StringFormat("item {} is equipped", itr->second.entry) : "nothing is equipped");
                else
                    line = ApplyOffline(guid.GetCounter(), itr->second, spec);
            }

            LOG_INFO("module.reforging", "{}: .reforge apply {}:{}:{}:{} ({}): {}", charName, spec.slot, spec.item,
                spec.from, spec.to, player ? "online" : "offline", line);
            handler->PSendSysMessage("{}", line);
        }

        return true;
    }
};

void AddSC_mod_reforging_commandscript()
{
    new mod_reforging_commandscript();
}
