#include "sfall_perks.h"

#include <algorithm>
#include <cstring>
#include <limits>
#include <string>
#include <utility>

namespace fallout {

// Keep all three collections, including currently unsupported traits and NPC
// entries, so loading/saving does not discard sfall save data.
static std::array<std::vector<SfallFakePerk>, 3> collections;
static constexpr size_t fakeTraitsIndex = 0;
static constexpr size_t ownedPerksIndex = 1;
static constexpr size_t selectablePerksIndex = 2;
static constexpr size_t fakePerkRecordSize = 1096;
static std::vector<std::string> selectedPerkNames;
static bool hideRealPerks = false;
static std::string perkboxTitle;

static uint32_t readLittleEndian(const unsigned char* bytes)
{
    return static_cast<uint32_t>(bytes[0])
        | (static_cast<uint32_t>(bytes[1]) << 8)
        | (static_cast<uint32_t>(bytes[2]) << 16)
        | (static_cast<uint32_t>(bytes[3]) << 24);
}

static void writeLittleEndian(unsigned char* bytes, uint32_t value)
{
    for (int index = 0; index < 4; index++) {
        bytes[index] = static_cast<unsigned char>(value >> (8 * index));
    }
}

void sfallPerksReset()
{
    for (auto& collection : collections) {
        collection.clear();
    }
    selectedPerkNames.clear();
    hideRealPerks = false;
    perkboxTitle.clear();
}

static void setFakePerk(std::vector<SfallFakePerk>& perks, const char* name, int rank, int image, const char* description)
{
    if (name == nullptr || description == nullptr || rank < 0) {
        return;
    }

    auto it = std::find_if(perks.begin(), perks.end(), [name](const SfallFakePerk& perk) {
        return perk.ownerId == 0 && strcmp(perk.name.data(), name) == 0;
    });
    if (rank == 0) {
        if (it != perks.end()) {
            perks.erase(it);
        }
        return;
    }

    bool isNew = it == perks.end();
    if (isNew) {
        perks.emplace_back();
        it = perks.end() - 1;
        strncpy(it->name.data(), name, it->name.size() - 1);
    }
    it->rank = rank;
    it->image = image;
    // sfall allows 511 description bytes on creation, 255 on updates.
    size_t descriptionLimit = isNew ? it->description.size() - 1 : 255;
    strncpy(it->description.data(), description, descriptionLimit);
    it->description[descriptionLimit] = '\0';
}

void sfallPerksSetFakePerk(const char* name, int rank, int image, const char* description)
{
    setFakePerk(collections[ownedPerksIndex], name, std::min(rank, 100), image, description);
}

int sfallPerksGetFakePerkRankById(int id)
{
    if (id < 0) {
        return 0;
    }
    for (const auto& perk : collections[ownedPerksIndex]) {
        if (perk.ownerId == 0 && perk.id == id) {
            return perk.rank;
        }
    }
    return 0;
}

void sfallPerksSetFakeTrait(const char* name, int active, int image, const char* description)
{
    setFakePerk(collections[fakeTraitsIndex], name, std::min(active, 1), image, description);
}

int sfallPerksGetFakeTraitRank(const char* name)
{
    if (name == nullptr) {
        return 0;
    }
    for (const auto& trait : collections[fakeTraitsIndex]) {
        if (trait.ownerId == 0 && strcmp(trait.name.data(), name) == 0) {
            return trait.rank;
        }
    }
    return 0;
}

const std::vector<SfallFakePerk>& sfallPerksGetFakeTraits()
{
    return collections[fakeTraitsIndex];
}

void sfallPerksSetHideRealPerks(bool hide)
{
    hideRealPerks = hide;
}

bool sfallPerksGetHideRealPerks()
{
    return hideRealPerks;
}

void sfallPerksSetPerkboxTitle(const char* title)
{
    perkboxTitle = title != nullptr ? title : "";
}

const char* sfallPerksGetPerkboxTitle()
{
    return perkboxTitle.c_str();
}

void sfallPerksSetSelectablePerk(const char* name, int active, int image, const char* description)
{
    setFakePerk(collections[selectablePerksIndex], name, std::min(active, 1), image, description);
}

void sfallPerksClearSelectablePerks()
{
    collections[selectablePerksIndex].clear();
}

const std::vector<SfallFakePerk>& sfallPerksGetSelectablePerks()
{
    return collections[selectablePerksIndex];
}

void sfallPerksBeginSelection()
{
    selectedPerkNames.clear();
}

bool sfallPerksSelectPerk(const SfallFakePerk& perk)
{
    if (perk.ownerId != 0) {
        return false;
    }
    auto& perks = collections[ownedPerksIndex];
    auto it = std::find_if(perks.begin(), perks.end(), [&perk](const SfallFakePerk& owned) {
        return owned.ownerId == perk.ownerId && strcmp(owned.name.data(), perk.name.data()) == 0;
    });
    if (it != perks.end() && it->rank == std::numeric_limits<int32_t>::max()) {
        return false;
    }
    selectedPerkNames.emplace_back(perk.name.data());
    if (it != perks.end()) {
        it->rank++;
    } else {
        perks.push_back(perk);
        perks.back().rank = 1;
    }
    return true;
}

void sfallPerksEndSelection(bool accepted)
{
    if (!accepted) {
        auto& perks = collections[ownedPerksIndex];
        for (auto selected = selectedPerkNames.rbegin(); selected != selectedPerkNames.rend(); ++selected) {
            auto it = std::find_if(perks.begin(), perks.end(), [&selected](const SfallFakePerk& owned) {
                return owned.ownerId == 0 && *selected == owned.name.data();
            });
            if (it != perks.end() && --it->rank == 0) {
                perks.erase(it);
            }
        }
    }
    selectedPerkNames.clear();
}

int sfallPerksGetFakePerkRank(const char* name)
{
    if (name != nullptr && name[0] != '\0') {
        for (const auto& perk : collections[ownedPerksIndex]) {
            if (perk.ownerId == 0 && strcmp(perk.name.data(), name) == 0) {
                return perk.rank;
            }
        }
    }
    return 0;
}

const std::vector<SfallFakePerk>& sfallPerksGetFakePerks()
{
    return collections[ownedPerksIndex];
}

bool sfallPerksSave(File* stream)
{
    for (const auto& collection : collections) {
        unsigned char count[4];
        writeLittleEndian(count, static_cast<uint32_t>(collection.size()));
        if (fileWrite(count, sizeof(count), 1, stream) != 1) {
            return false;
        }
        for (const auto& perk : collection) {
            unsigned char record[fakePerkRecordSize] {};
            writeLittleEndian(record, static_cast<uint32_t>(perk.rank));
            writeLittleEndian(record + 4, static_cast<uint32_t>(perk.image));
            memcpy(record + 8, perk.name.data(), perk.name.size());
            memcpy(record + 72, perk.description.data(), perk.description.size());
            memcpy(record + 584, perk.reserved.data(), perk.reserved.size());
            writeLittleEndian(record + 1090, static_cast<uint32_t>(perk.ownerId));
            uint16_t id = static_cast<uint16_t>(perk.id);
            record[1094] = static_cast<unsigned char>(id);
            record[1095] = static_cast<unsigned char>(id >> 8);
            if (fileWrite(record, sizeof(record), 1, stream) != 1) {
                return false;
            }
        }
    }
    return true;
}

bool sfallPerksLoad(File* stream)
{
    std::array<std::vector<SfallFakePerk>, 3> loaded;
    for (auto& collection : loaded) {
        unsigned char bytes[4];
        if (fileRead(bytes, sizeof(bytes), 1, stream) != 1) {
            return false;
        }
        uint32_t count = readLittleEndian(bytes);
        long remaining = fileGetSize(stream) - fileTell(stream);
        if (remaining < 0 || count > static_cast<unsigned long>(remaining) / fakePerkRecordSize) {
            return false;
        }
        for (uint32_t index = 0; index < count; index++) {
            unsigned char record[fakePerkRecordSize];
            if (fileRead(record, sizeof(record), 1, stream) != 1) {
                return false;
            }
            SfallFakePerk perk;
            perk.rank = static_cast<int32_t>(readLittleEndian(record));
            perk.image = static_cast<int32_t>(readLittleEndian(record + 4));
            memcpy(perk.name.data(), record + 8, perk.name.size());
            memcpy(perk.description.data(), record + 72, perk.description.size());
            perk.name.back() = '\0';
            perk.description.back() = '\0';
            memcpy(perk.reserved.data(), record + 584, perk.reserved.size());
            perk.ownerId = static_cast<int32_t>(readLittleEndian(record + 1090));
            perk.id = static_cast<int16_t>(record[1094] | (static_cast<uint16_t>(record[1095]) << 8));
            collection.push_back(perk);
        }
    }
    collections = std::move(loaded);
    selectedPerkNames.clear();
    return true;
}

} // namespace fallout
