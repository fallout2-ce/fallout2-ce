#ifndef SFALL_PERKS_H
#define SFALL_PERKS_H

#include <array>
#include <cstdint>
#include <vector>

#include "db.h"

namespace fallout {

struct SfallFakePerk {
    int32_t rank = 0;
    int32_t image = 0;
    std::array<char, 64> name {};
    std::array<char, 512> description {};
    std::array<unsigned char, 506> reserved {};
    int32_t ownerId = 0;
    int16_t id = -1;
};

void sfallPerksReset();
void sfallPerksSetFakePerk(const char* name, int rank, int image, const char* description, int32_t ownerId = 0);
int sfallPerksGetFakePerkRank(const char* name, int32_t ownerId = 0);
int sfallPerksGetFakePerkRankById(int id);
const std::vector<SfallFakePerk>& sfallPerksGetFakePerks();
void sfallPerksSetFakeTrait(const char* name, int active, int image, const char* description, int32_t ownerId = 0);
int sfallPerksGetFakeTraitRank(const char* name, int32_t ownerId = 0);
const std::vector<SfallFakePerk>& sfallPerksGetFakeTraits();
void sfallPerksSetSelectablePerk(const char* name, int active, int image, const char* description, int32_t ownerId = 0);
void sfallPerksClearSelectablePerks();
const std::vector<SfallFakePerk>& sfallPerksGetSelectablePerks();
void sfallPerksSetAddMode(int mode);
int sfallPerksGetAddMode();
void sfallPerksSetHideRealPerks(bool hide);
bool sfallPerksGetHideRealPerks();
void sfallPerksSetPerkboxTitle(const char* title);
const char* sfallPerksGetPerkboxTitle();
// Selections remain provisional until the character screen is accepted.
void sfallPerksBeginSelection();
bool sfallPerksSelectPerk(const SfallFakePerk& perk);
void sfallPerksEndSelection(bool accepted);
bool sfallPerksSave(File* stream);
bool sfallPerksLoad(File* stream);

} // namespace fallout

#endif /* SFALL_PERKS_H */
