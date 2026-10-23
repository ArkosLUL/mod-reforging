/*
 * Credits: silviu20092
 */

#ifndef _ITEM_REFORGE_H_
#define _ITEM_REFORGE_H_

#include "Define.h"
#include <optional>
#include <shared_mutex>
#include <string_view>

class ItemReforge
{
public:
    struct ReforgingData
    {
        uint32 guid;
        uint32 item_guid;
        uint32 stat_decrease;
        uint32 stat_increase;
        uint32 stat_value;
    };
private:
    static constexpr float PERCENTAGE_MIN = 10.0f;
    static constexpr float PERCENTAGE_MAX = 90.0f;
    static constexpr const char* RED_COLOR = "b50505";
    static constexpr const char* GREEN_COLOR = "056e3a";
    static constexpr uint32 MAX_REFORGEABLE_STATS = 15;
    
    bool enabled;
    std::vector<uint32> reforgeableStats;
    float percentage;

	ItemReforge();
	~ItemReforge();

	typedef std::unordered_map<uint32, ReforgingData> ReforgingDataContainer;

    ReforgingDataContainer reforgingDataMap;
    // not recursive: _ApplyItemMods and SendItemPacket both call back into
    // GetReforgingData, so never hold it across either
    mutable std::shared_mutex reforgingDataLock;

    void CleanupDB() const;
    void LogChange(Player const* player, Item const* item, char const* action, uint32 from, uint32 to, uint32 value,
        std::string_view source) const;

    static std::string TextWithColor(const std::string& text, const std::string& color);
public:
    static constexpr const char* DefaultReforgeableStats = "6,13,14,31,32,36,37";
    static constexpr float PERCENTAGE_DEFAULT = 40.0f;
    static constexpr int VISUAL_FEEDBACK_SPELL_ID = 46331;

	static ItemReforge* instance();

    void SetEnabled(bool value);
    bool GetEnabled() const;
    void SetReforgeableStats(const std::string& stats);
    bool IsReforgeableStat(uint32 stat) const;
    const std::vector<uint32>& GetReforgeableStats() const;
    void SetPercentage(float value);
    float GetPercentage() const;

    void LoadFromDB();

    std::string GetSlotIcon(uint8 slot, uint32 width = 30, uint32 height = 30, int x = 0, int y = 0) const;
    std::string GetSlotName(uint8 slot) const;
    std::string StatTypeToString(uint32 statType) const;

    bool IsReforgeable(const Player* player, const Item* item) const;
    bool IsAlreadyReforged(const Item* item) const;
    Item* GetItemInSlot(const Player* player, uint8 slot) const;
    uint32 CalculateReforgePct(int32 value) const;
    std::vector<_ItemStat> LoadItemStatInfo(const Item* item, bool onlyReforgeable = false) const;
    const _ItemStat* FindItemStat(const std::vector<_ItemStat>& stats, uint32 statType) const;

    // source names the caller in the module.reforging log; callers outside this module (playerbots) get the default
    static constexpr std::string_view OTHER_SOURCE = "another module";
    bool Reforge(Player* player, ObjectGuid itemGuid, uint32 statDecrease, uint32 statIncrease,
        std::string_view source = OTHER_SOURCE);
    void SendItemPacket(Player* player, const Item* item) const;
    void SendItemPackets(Player* player) const;
    void HandleReload(Player* player, bool apply) const;
    void HandleReload(bool apply) const;
    std::optional<ReforgingData> GetReforgingData(const Item* item) const;
    std::optional<ReforgingData> GetReforgingData(uint32 itemGuid) const;
    uint32 ReforgeAmount(ItemTemplate const* proto, uint32 from, uint32 to) const;
    void SetStoredReforge(uint32 ownerGuid, uint32 itemGuid, uint32 from, uint32 to, uint32 value);
    void EraseStoredReforge(uint32 itemGuid);
    // from 0 removes. Writes the row right away, unlike RemoveReforge then Reforge: with more than one
    // CharacterDatabase worker their async DELETE and INSERT can land in either order.
    void SetEquippedReforge(Player* player, Item* item, uint32 from, uint32 to, uint32 value);
    std::vector<Item*> GetPlayerItems(const Player* player, bool inBankAlso) const;
    bool CanRemoveReforge(const Item* item) const;
    bool RemoveReforge(Player* player, ObjectGuid itemGuid, std::string_view source = OTHER_SOURCE);
    bool RemoveReforge(Player* player, Item* item, std::string_view source = OTHER_SOURCE);
    void VisualFeedback(Player* player);
    void HandleCharacterRemove(uint32 guid);

    void HandleStatModifier(Player* player, uint32 statType, int32 val, bool apply);

    static void SendMessage(Player* player, const std::string& message);
    static std::string TextRed(const std::string& text);
    static std::string TextGreen(const std::string& text);
    static std::string ItemIcon(const ItemTemplate* proto, uint32 width = 30, uint32 height = 30, int x = 0, int y = 0);
    static std::string ItemNameWithLocale(const Player* player, const ItemTemplate* itemTemplate, int32 randomPropertyId);
    static std::string ItemLink(const Player* player, const ItemTemplate* itemTemplate, int32 randomPropertyId);
    static std::string ItemLinkForUI(const Item* item, const Player* player);
};

#define sItemReforge ItemReforge::instance()

#endif
