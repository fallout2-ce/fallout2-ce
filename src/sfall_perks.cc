#include "sfall_perks.h"

#include <algorithm>
#include <cstring>
#include <limits>
#include <string>
#include <utility>

#include "object.h"
#include "perk.h"

namespace fallout {

// Keep all three collections, including currently unsupported traits and NPC
// entries, so loading/saving does not discard sfall save data.
static std::array<std::vector<SfallFakePerk>, 3> collections;
static constexpr size_t fakeTraitsIndex = 0;
static constexpr size_t ownedPerksIndex = 1;
static constexpr size_t selectablePerksIndex = 2;
static constexpr size_t fakePerkRecordSize = 1096;
struct SelectedPerkRecord {
    std::string name;
    int32_t ownerId = 0;
    int16_t id = -1;
    bool addedTrait = false;
    bool addedPerk = false;
    bool removeSelectable = false;
};

static std::vector<SelectedPerkRecord> selectedPerkRecords;
static int addPerkMode = 2;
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
    selectedPerkRecords.clear();
    addPerkMode = 2;
    hideRealPerks = false;
    perkboxTitle.clear();
}

static void setFakePerk(std::vector<SfallFakePerk>& perks, const char* name, int rank, int image, const char* description, int32_t ownerId)
{
    if (name == nullptr || description == nullptr || rank < 0) {
        return;
    }

    auto it = std::find_if(perks.begin(), perks.end(), [name, ownerId](const SfallFakePerk& perk) {
        return perk.ownerId == ownerId && strcmp(perk.name.data(), name) == 0;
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
        it->ownerId = ownerId;
    }
    it->rank = rank;
    it->image = image;
    // sfall allows 511 description bytes on creation, 255 on updates.
    size_t descriptionLimit = isNew ? it->description.size() - 1 : 255;
    strncpy(it->description.data(), description, descriptionLimit);
    it->description[descriptionLimit] = '\0';
}

void sfallPerksSetFakePerk(const char* name, int rank, int image, const char* description, int32_t ownerId)
{
    setFakePerk(collections[ownedPerksIndex], name, std::min(rank, 100), image, description, ownerId);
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

void sfallPerksSetFakeTrait(const char* name, int active, int image, const char* description, int32_t ownerId)
{
    setFakePerk(collections[fakeTraitsIndex], name, std::min(active, 1), image, description, ownerId);
}

int sfallPerksGetFakeTraitRank(const char* name, int32_t ownerId)
{
    if (name == nullptr) {
        return 0;
    }
    for (const auto& trait : collections[fakeTraitsIndex]) {
        if (trait.ownerId == ownerId && strcmp(trait.name.data(), name) == 0) {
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

void sfallPerksSetSelectablePerk(const char* name, int active, int image, const char* description, int32_t ownerId)
{
    setFakePerk(collections[selectablePerksIndex], name, std::min(active, 1), image, description, ownerId);
}

void sfallPerksSetAddMode(int mode)
{
    addPerkMode = mode;
}

int sfallPerksGetAddMode()
{
    return addPerkMode;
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
    selectedPerkRecords.clear();
}

bool sfallPerksSelectPerk(const SfallFakePerk& perk)
{
    SelectedPerkRecord rec;
    rec.name = perk.name.data();
    rec.ownerId = perk.ownerId;
    rec.id = perk.id;

    // Extra perks from Perks.ini (IDs 119..255) always add to owned perks and apply effects.
    if (perk.id >= static_cast<int16_t>(PERK_COUNT)) {
        auto& perks = collections[ownedPerksIndex];
        auto it = std::find_if(perks.begin(), perks.end(), [&perk](const SfallFakePerk& owned) {
            return owned.ownerId == 0 && owned.id == perk.id;
        });
        if (it != perks.end() && it->rank == std::numeric_limits<int32_t>::max()) {
            return false;
        }
        if (it != perks.end()) {
            it->rank++;
        } else {
            perks.push_back(perk);
            perks.back().rank = 1;
            perks.back().ownerId = 0;
        }
        rec.addedPerk = true;
        selectedPerkRecords.push_back(std::move(rec));
        if (gDude != nullptr) {
            perkAddEffect(gDude, static_cast<Perk>(perk.id));
        }
        return true;
    }

    if (addPerkMode & 1) {
        auto& traits = collections[fakeTraitsIndex];
        auto it = std::find_if(traits.begin(), traits.end(), [&perk](const SfallFakePerk& existing) {
            return existing.ownerId == perk.ownerId && strcmp(existing.name.data(), perk.name.data()) == 0;
        });
        if (it == traits.end()) {
            traits.push_back(perk);
            traits.back().rank = 1;
            rec.addedTrait = true;
        }
    }

    if (addPerkMode & 2) {
        auto& perks = collections[ownedPerksIndex];
        auto it = std::find_if(perks.begin(), perks.end(), [&perk](const SfallFakePerk& owned) {
            return owned.ownerId == perk.ownerId && strcmp(owned.name.data(), perk.name.data()) == 0;
        });
        if (it != perks.end() && it->rank == std::numeric_limits<int32_t>::max()) {
            return false;
        }
        if (it != perks.end()) {
            it->rank++;
        } else {
            perks.push_back(perk);
            perks.back().rank = 1;
        }
        rec.addedPerk = true;
    }

    if (addPerkMode & 4) {
        rec.removeSelectable = true;
    }

    selectedPerkRecords.push_back(std::move(rec));
    return true;
}

void sfallPerksEndSelection(bool accepted)
{
    if (!accepted) {
        auto& perks = collections[ownedPerksIndex];
        auto& traits = collections[fakeTraitsIndex];
        for (auto itRec = selectedPerkRecords.rbegin(); itRec != selectedPerkRecords.rend(); ++itRec) {
            if (itRec->id >= static_cast<int16_t>(PERK_COUNT)) {
                auto it = std::find_if(perks.begin(), perks.end(), [&itRec](const SfallFakePerk& owned) {
                    return owned.ownerId == 0 && owned.id == itRec->id;
                });
                if (it != perks.end() && --it->rank == 0) {
                    perks.erase(it);
                }
                if (gDude != nullptr) {
                    perkRemoveEffect(gDude, static_cast<Perk>(itRec->id));
                }
                continue;
            }
            if (itRec->addedTrait) {
                auto it = std::find_if(traits.begin(), traits.end(), [&itRec](const SfallFakePerk& existing) {
                    return existing.ownerId == itRec->ownerId && itRec->name == existing.name.data();
                });
                if (it != traits.end()) {
                    traits.erase(it);
                }
            }
            if (itRec->addedPerk) {
                auto it = std::find_if(perks.begin(), perks.end(), [&itRec](const SfallFakePerk& owned) {
                    return owned.ownerId == itRec->ownerId && itRec->name == owned.name.data();
                });
                if (it != perks.end() && --it->rank == 0) {
                    perks.erase(it);
                }
            }
        }
    } else {
        auto& selectable = collections[selectablePerksIndex];
        for (const auto& rec : selectedPerkRecords) {
            if (rec.removeSelectable) {
                auto it = std::find_if(selectable.begin(), selectable.end(), [&rec](const SfallFakePerk& item) {
                    return item.ownerId == rec.ownerId && rec.name == item.name.data();
                });
                if (it != selectable.end()) {
                    selectable.erase(it);
                }
            }
        }
    }
    selectedPerkRecords.clear();
}

int sfallPerksGetFakePerkRank(const char* name, int32_t ownerId)
{
    if (name != nullptr && name[0] != '\0') {
        for (const auto& perk : collections[ownedPerksIndex]) {
            if (perk.ownerId == ownerId && strcmp(perk.name.data(), name) == 0) {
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
    selectedPerkRecords.clear();
    return true;
}

} // namespace fallout
