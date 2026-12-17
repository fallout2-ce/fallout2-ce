// clang++ -std=c++17 -Isrc tests/sfall_perks_test.cc src/sfall_perks.cc -o /tmp/sfall_perks_test
#include "sfall_perks.h"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>

#include "obj_types.h"
#include "perk_defs.h"

namespace fallout {

Object* gDude = nullptr;
void perkAddEffect(Object*, Perk) { }
void perkRemoveEffect(Object*, Perk) { }

size_t fileRead(void* buffer, size_t size, size_t count, File* stream)
{
    return fread(buffer, size, count, stream->file);
}

size_t fileWrite(const void* buffer, size_t size, size_t count, File* stream)
{
    return fwrite(buffer, size, count, stream->file);
}

long fileTell(File* stream)
{
    return ftell(stream->file);
}

int fileGetSize(File* stream)
{
    long position = ftell(stream->file);
    fseek(stream->file, 0, SEEK_END);
    long size = ftell(stream->file);
    fseek(stream->file, position, SEEK_SET);
    return static_cast<int>(size);
}

} // namespace fallout

using namespace fallout;

static void writeCount(FILE* file, unsigned int count)
{
    for (int index = 0; index < 4; index++) {
        fputc(static_cast<unsigned char>(count >> (8 * index)), file);
    }
}

int main()
{
    sfallPerksReset();
    sfallPerksSetFakePerk("Slot Jinxer", 1, 154, "A toaster's secret.");
    assert(sfallPerksGetFakePerkRank("Slot Jinxer") == 1);
    assert(sfallPerksGetFakePerkRank("slot jinxer") == 0);
    sfallPerksSetFakePerk("Slot Jinxer", -1, 0, "ignored");
    assert(sfallPerksGetFakePerkRank("Slot Jinxer") == 1);
    sfallPerksSetFakePerk(nullptr, 1, 0, "ignored");
    sfallPerksSetFakePerk("ignored", 1, 0, nullptr);
    assert(sfallPerksGetFakePerks().size() == 1);
    sfallPerksSetFakePerk("Slot Jinxer", 200, 155, "Updated");
    assert(sfallPerksGetFakePerkRank("Slot Jinxer") == 100);
    assert(sfallPerksGetFakePerks().size() == 1);
    sfallPerksSetFakePerk("Slot Jinxer", 0, 0, "");
    assert(sfallPerksGetFakePerks().empty());

    std::string longName(80, 'N');
    std::string longDescription(600, 'D');
    sfallPerksSetFakePerk(longName.c_str(), 1, 154, longDescription.c_str());
    assert(strlen(sfallPerksGetFakePerks()[0].name.data()) == 63);
    assert(strlen(sfallPerksGetFakePerks()[0].description.data()) == 511);
    longName.resize(63);
    sfallPerksSetFakePerk(longName.c_str(), 2, 155, longDescription.c_str());
    assert(sfallPerksGetFakePerks().size() == 1);
    assert(strlen(sfallPerksGetFakePerks()[0].description.data()) == 255);

    XFile file {};
    file.file = tmpfile();
    assert(file.file != nullptr);
    assert(sfallPerksSave(&file));
    assert(fileTell(&file) == 12 + 1096);
    rewind(file.file);
    sfallPerksReset();
    assert(sfallPerksLoad(&file));
    assert(sfallPerksGetFakePerkRank(longName.c_str()) == 2);
    assert(sfallPerksGetFakePerks()[0].image == 155);
    fclose(file.file);

    // Independently constructed sfall records, including unsupported sections
    // and owner IDs. Verify offsets, byte order and following-section alignment.
    file.file = tmpfile();
    assert(file.file != nullptr);
    unsigned char record[1096] {};
    record[0] = 3;
    record[4] = 154;
    memcpy(record + 8, "Slot Jinxer", 12);
    memcpy(record + 72, "Description\xE9", 13);
    record[584] = 0xAB;
    record[1090] = 0x78;
    record[1091] = 0x56;
    record[1092] = 0x34;
    record[1093] = 0x12;
    record[1094] = 0xFF;
    record[1095] = 0xFF;
    for (int section = 0; section < 3; section++) {
        writeCount(file.file, 1);
        assert(fwrite(record, sizeof(record), 1, file.file) == 1);
    }
    writeCount(file.file, 0x12345678); // stands in for the arrays section
    rewind(file.file);
    assert(sfallPerksLoad(&file));
    assert(fileTell(&file) == 12 + 3 * 1096);
    assert(fgetc(file.file) == 0x78);
    const auto& perk = sfallPerksGetFakePerks()[0];
    assert(perk.ownerId == 0x12345678 && perk.id == -1);
    assert(perk.rank == 3 && perk.image == 154);
    assert(perk.reserved[0] == 0xAB);
    assert(static_cast<unsigned char>(perk.description[11]) == 0xE9);
    assert(sfallPerksGetFakePerkRank("Slot Jinxer") == 0);

    XFile saved {};
    saved.file = tmpfile();
    assert(saved.file != nullptr && sfallPerksSave(&saved));
    rewind(file.file);
    rewind(saved.file);
    for (int index = 0; index < 12 + 3 * 1096; index++) {
        assert(fgetc(file.file) == fgetc(saved.file));
    }
    fclose(saved.file);
    fclose(file.file);

    // A failed load never replaces existing live state.
    sfallPerksSetFakePerk("Retained", 4, 154, "Live state");
    file.file = tmpfile();
    assert(file.file != nullptr);
    writeCount(file.file, 0xFFFFFFFF);
    rewind(file.file);
    assert(!sfallPerksLoad(&file));
    assert(sfallPerksGetFakePerkRank("Retained") == 4);
    fclose(file.file);

    // Truncate a record while retaining enough later bytes to pass the count
    // bound: the missing next collection count must still fail atomically.
    file.file = tmpfile();
    assert(file.file != nullptr);
    writeCount(file.file, 1);
    assert(fwrite(record, sizeof(record) - 1, 1, file.file) == 1);
    writeCount(file.file, 0);
    rewind(file.file);
    assert(!sfallPerksLoad(&file));
    assert(sfallPerksGetFakePerkRank("Retained") == 4);
    fclose(file.file);

    // Existing CE saves contain three zero counts.
    file.file = tmpfile();
    assert(file.file != nullptr);
    for (int index = 0; index < 3; index++)
        writeCount(file.file, 0);
    rewind(file.file);
    assert(sfallPerksLoad(&file));
    assert(sfallPerksGetFakePerks().empty());
    fclose(file.file);

    sfallPerksSetSelectablePerk("Wolverine", 1, 185, "Original card");
    assert(sfallPerksGetFakePerkRank("Wolverine") == 0);
    assert(sfallPerksGetSelectablePerks().size() == 1);
    sfallPerksSetSelectablePerk("Wolverine", 5, 184, "Updated card");
    sfallPerksSetSelectablePerk("Wolverine", -1, 0, "Ignored");
    assert(sfallPerksGetSelectablePerks().size() == 1);
    assert(sfallPerksGetSelectablePerks()[0].rank == 1);
    assert(sfallPerksGetSelectablePerks()[0].image == 184);
    assert(strcmp(sfallPerksGetSelectablePerks()[0].description.data(), "Updated card") == 0);
    SfallFakePerk choice = sfallPerksGetSelectablePerks()[0];

    // Cancelling the entire editor undoes every pick, including repeated ranks,
    // while leaving independently scripted rewards intact.
    sfallPerksBeginSelection();
    assert(sfallPerksSelectPerk(choice));
    assert(sfallPerksSelectPerk(choice));
    assert(sfallPerksGetFakePerkRank("Wolverine") == 2);
    sfallPerksSetFakePerk("Scripted reward", 1, 154, "Unrelated");
    sfallPerksEndSelection(false);
    assert(sfallPerksGetFakePerkRank("Wolverine") == 0);
    assert(sfallPerksGetFakePerkRank("Scripted reward") == 1);

    sfallPerksSetFakePerk("Wolverine", 7, 185, "Owned card");
    sfallPerksBeginSelection();
    assert(sfallPerksSelectPerk(choice));
    assert(sfallPerksSelectPerk(choice));
    sfallPerksEndSelection(false);
    assert(sfallPerksGetFakePerkRank("Wolverine") == 7);
    sfallPerksBeginSelection();
    assert(sfallPerksSelectPerk(choice));
    sfallPerksEndSelection(true);
    assert(sfallPerksGetFakePerkRank("Wolverine") == 8);
    assert(sfallPerksGetSelectablePerks().size() == 1);
    sfallPerksSetSelectablePerk("Wolverine", 0, 0, "");
    assert(sfallPerksGetSelectablePerks().empty());
    assert(sfallPerksGetFakePerkRank("Wolverine") == 8);

    // The picker uses a metadata snapshot, independent of edits to the list.
    sfallPerksSetSelectablePerk("Low Blood Pressure", 1, 184, "Halves bleeding");
    choice = sfallPerksGetSelectablePerks()[0];
    sfallPerksBeginSelection();
    assert(sfallPerksSelectPerk(choice));
    sfallPerksSetSelectablePerk("Low Blood Pressure", 0, 0, "");
    sfallPerksEndSelection(false);
    assert(sfallPerksGetFakePerkRank("Low Blood Pressure") == 0);
    choice.ownerId = 123;
    sfallPerksBeginSelection();
    assert(sfallPerksSelectPerk(choice));
    assert(sfallPerksGetFakePerkRank("Low Blood Pressure", 123) == 1);
    sfallPerksEndSelection(false);
    assert(sfallPerksGetFakePerkRank("Low Blood Pressure", 123) == 0);
    choice.ownerId = 0;

    // Selected ranks and selectable cards survive serialization; the undo
    // journal does not survive a load or a reset.
    sfallPerksSetSelectablePerk("Low Blood Pressure", 1, 184, "Halves bleeding");
    sfallPerksBeginSelection();
    assert(sfallPerksSelectPerk(choice));
    file.file = tmpfile();
    assert(file.file != nullptr && sfallPerksSave(&file));
    rewind(file.file);
    sfallPerksReset();
    assert(sfallPerksGetSelectablePerks().empty());
    assert(sfallPerksLoad(&file));
    sfallPerksEndSelection(false);
    assert(sfallPerksGetFakePerkRank("Low Blood Pressure") == 1);
    assert(sfallPerksGetSelectablePerks().size() == 1);
    assert(sfallPerksGetSelectablePerks()[0].image == 184);
    fclose(file.file);

    sfallPerksSetFakePerk("Reset", 1, 154, "");
    sfallPerksReset();
    assert(sfallPerksGetFakePerks().empty());
    // Fork additions: fake traits, lookup by id, perkbox state.
    sfallPerksSetFakeTrait("Night Person", 5, 154, "Trait");
    assert(sfallPerksGetFakeTraitRank("Night Person") == 1);
    assert(sfallPerksGetFakeTraitRank(nullptr) == 0);
    assert(sfallPerksGetFakePerkRank("Night Person") == 0);
    sfallPerksSetFakeTrait("Night Person", 0, 0, "");
    assert(sfallPerksGetFakeTraits().empty());
    assert(sfallPerksGetFakePerkRankById(-1) == 0);
    assert(sfallPerksGetFakePerkRankById(12345) == 0);
    sfallPerksSetSelectablePerk("Cleared", 1, 154, "");
    sfallPerksClearSelectablePerks();
    assert(sfallPerksGetSelectablePerks().empty());
    sfallPerksSetHideRealPerks(true);
    sfallPerksSetPerkboxTitle("Mutations");
    assert(sfallPerksGetHideRealPerks());
    assert(strcmp(sfallPerksGetPerkboxTitle(), "Mutations") == 0);
    sfallPerksReset();
    assert(!sfallPerksGetHideRealPerks());
    assert(strcmp(sfallPerksGetPerkboxTitle(), "") == 0);
    puts("sfall fake perks: all checks passed");
}
