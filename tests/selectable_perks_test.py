#!/usr/bin/env python3
"""Run production picker list/card dispatch with deterministic UI and perk stubs."""
import os
from pathlib import Path
import subprocess
import tempfile

from character_card_test import ROOT, function_body

PREAMBLE = r'''
#include "sfall_perks.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include <strings.h>
#include <vector>
namespace fallout {
size_t fileRead(void*, size_t, size_t, File*) { return 0; }
size_t fileWrite(const void*, size_t, size_t, File*) { return 0; }
long fileTell(File*) { return 0; }
int fileGetSize(File*) { return 0; }
constexpr int PERK_WINDOW_WIDTH = 573, PERK_WINDOW_HEIGHT = 230;
constexpr int DIALOG_PICKER_NUM_OPTIONS = 119, firstFakePerkChoice = 256;
enum Perk { PERK_FIRST, PERK_COUNT = 119 };
using SkillDexFrmId = int;
using SkillDexFrameId = int;
using Color = int;
constexpr int COLOR_LIGHT_YELLOW = 1, COLOR_GREEN = 2;
struct Buffer2D {
    Buffer2D(unsigned char*, int, int) {}
};
struct PerkDialogOption { int value; char* name; };
struct GuardedOptions {
    unsigned int before = 0x12345678;
    PerkDialogOption options[119] {};
    unsigned int after = 0x12345678;
} guarded;
#define gPerkDialogOptionList guarded.options
std::vector<SfallFakePerk> perkDialogFakePerks;
unsigned char pixels[573 * 230];
unsigned char* gPerkDialogWindowBuffer = pixels;
struct { unsigned char* getData() { return pixels; } } _perkDialogBackgroundFrmImage;
struct { struct { bool perks_progress_bar = true; } ui; } settings;
int gPerkDialogTopLine, gPerkDialogCurrentLine;
int* gDude;
int realCount = 0, progressBars = 0;
std::string builtinNames[119];
int characterEditorGetPerkSelectionLevel() { return 1; }
int perkGetAvailablePerks(int*, int, Perk* out) {
    for (int i = 0; i < realCount; ++i) out[i] = static_cast<Perk>(i);
    return realCount;
}
struct Object;
void perkAddEffect(Object*, Perk) {}
void perkRemoveEffect(Object*, Perk) {}
char* perkGetName(Perk perk) { assert(perk >= 0 && perk < 119); return builtinNames[perk].data(); }
int perkGetRank(int*, Perk perk) { assert(perk >= 0 && perk < 119); return perk == 0 ? 2 : 0; }
int perkGetMaxRank(Perk perk) { assert(perk >= 0 && perk < 119); return 3; }
SkillDexFrmId perkGetFrmId(Perk perk) { assert(perk >= 0 && perk < 119); return 10 + perk; }
char* perkGetDescription(Perk perk) { assert(perk >= 0 && perk < 119); static char text[] = "Built-in description"; return text; }
void blitBufferToBuffer(...) {}
void fontSetCurrent(int) {}
int fontGetLineHeight() { return 10; }
void fontDrawText2D(const Buffer2D&, int x, int y, const char*, int width, int) { assert(x == 45 && width == 154 && y >= 43 && y < 230); }
void fontDrawText(...) {}
void perkDialogDrawProgressBar(int, int, int, Color) { ++progressBars; }
int compat_stricmp(const char* a, const char* b) { return strcasecmp(a, b); }
std::string cardName, cardDescription, cardRank;
int cardImage;
int perkDialogDrawCard(const SkillDexFrmId& image, const char* name, const char* rank, char* description) {
    cardName = name; cardDescription = description; cardRank = rank ? rank : ""; cardImage = image; return 0;
}
'''

CHECKS = r'''
int main()
{
    for (int i = 0; i < 119; ++i) builtinNames[i] = "Real " + std::to_string(i);
    assert(perkDialogDrawPerks() == 0);
    sfallPerksSetSelectablePerk("A fake", 1, 184, "Fake card");
    perkDialogFakePerks = sfallPerksGetSelectablePerks();
    assert(perkDialogDrawPerks() == 1);
    assert(gPerkDialogOptionList[0].value == 256);
    perkDialogDrawSelectedPerk();
    assert(cardName == "A fake" && cardImage == 184 && cardDescription == "Fake card");
    assert(cardRank.empty() && progressBars == 0);
    sfallPerksSetFakePerk("A fake", 3, 184, "Owned");
    perkDialogDrawSelectedPerk();
    assert(cardRank == "(3)");

    realCount = 2;
    assert(perkDialogDrawPerks() == 3);
    assert(std::string(gPerkDialogOptionList[0].name) == "A fake");
    assert(gPerkDialogOptionList[1].value == 0);
    gPerkDialogCurrentLine = 1;
    perkDialogDrawSelectedPerk();
    assert(cardName == "Real 0" && cardImage == 10 && cardRank == "(2)");

    // Changing the live list cannot invalidate the current dialog's metadata.
    sfallPerksSetSelectablePerk("A fake", 0, 0, "");
    for (int i = 0; i < 150; ++i) sfallPerksSetSelectablePerk(std::to_string(i).c_str(), 1, 154, "New choice");
    gPerkDialogCurrentLine = 0;
    perkDialogDrawSelectedPerk();
    assert(cardName == "A fake" && cardDescription == "Fake card");

    realCount = 119;
    assert(perkDialogDrawPerks() == 119);
    for (const auto& option : gPerkDialogOptionList) assert(option.value < 119);
    realCount = 0;
    perkDialogFakePerks = sfallPerksGetSelectablePerks();
    assert(perkDialogDrawPerks() == 119);
    assert(guarded.before == 0x12345678 && guarded.after == 0x12345678);
    perkDialogFakePerks[0].ownerId = 123;
    perkDialogFakePerks.resize(2);
    assert(perkDialogDrawPerks() == 1);
    assert(gPerkDialogOptionList[0].value == 257);
    assert(perkDialogGetFakePerk(-1) == nullptr);
    assert(perkDialogGetFakePerk(255) == nullptr);
    assert(perkDialogGetFakePerk(258) == nullptr);
    puts("selectable perk picker: all checks passed");
    return 0;
}
} // namespace fallout
int main() { return fallout::main(); }
'''


def main():
    source = PREAMBLE
    for signature in [
        "static int perkDialogOptionCompare(const void* a1, const void* a2)",
        "static SfallFakePerk* perkDialogGetFakePerk(int choice)",
        "static void perkDialogDrawSelectedPerk()",
        "static int perkDialogDrawPerks()",
    ]:
        source += function_body("src/character_editor.cc", signature)
    source += CHECKS
    with tempfile.TemporaryDirectory(prefix="selectable-perks-test-") as directory:
        cpp = Path(directory) / "test.cc"
        binary = Path(directory) / "test"
        cpp.write_text(source)
        subprocess.run([os.environ.get("CXX", "clang++"), "-std=c++17", "-fsanitize=address,undefined", "-fno-omit-frame-pointer", "-I", str(ROOT / "src"), str(cpp), str(ROOT / "src/sfall_perks.cc"), "-o", str(binary)], check=True)
        subprocess.run([str(binary)], check=True)


if __name__ == "__main__":
    main()
