#!/usr/bin/env python3
"""Exercise production card/list rendering and word wrapping with bounded font stubs.

Run: python3 tests/character_card_test.py
No game assets or SDL required; uses AddressSanitizer and UndefinedBehaviorSanitizer.
"""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def function_body(path, signature):
    text = (ROOT / path).read_text()
    start = text.index(signature + "\n{")
    opening = text.index("{", start)
    depth = 1
    end = opening + 1
    while depth:
        depth += (text[end] == "{") - (text[end] == "}")
        end += 1
    return text[start:end] + "\n"


PREAMBLE = r'''
#include <algorithm>
#include <cassert>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
constexpr int EDITOR_WINDOW_WIDTH = 640, EDITOR_WINDOW_HEIGHT = 480;
constexpr int WORD_WRAP_MAX_COUNT = 64;
constexpr int PERK_WINDOW_WIDTH = 573, PERK_WINDOW_HEIGHT = 230;
enum class Color { Black, Green, Yellow };
constexpr Color COLOR_BLACK = Color::Black, COLOR_GREEN = Color::Green;
constexpr Color COLOR_LIGHT_YELLOW = Color::Yellow;
using SkillDexFrmId = int;
struct Buffer2D {
    unsigned char* data;
    int width, height;
    Buffer2D(unsigned char* data, int width, int height)
        : data(data), width(width), height(height) {}
};
using ConstBuffer2D = Buffer2D;
void blitBuffer2D(...) {}
struct FrmImage {
    bool lock(int) { return true; }
    int getWidth() { return 1; }
    int getHeight() { return 1; }
    unsigned char* getData() { static unsigned char pixel; return &pixel; }
};
static bool darkImage = true;
int HighRGB(Color) { return darkImage ? 0 : 3; }
void blitBufferToBuffer(...) {}
void windowDrawLine(...) {}
void soundPlayFile(...) {}
void fontSetCurrent(int) {}
static int lineHeight = 10, draws = 0;
int fontGetLineHeight() { return lineHeight; }
int fontGetStringWidth(const char* text) { return strlen(text) * 10; }
int fontGetCharacterWidth(int) { return 10; }
int fontGetLetterSpacing() { return 0; }
int fontGetMonospacedCharacterWidth() { return 10; }
void fontDrawText2D(const Buffer2D& buffer, int x, int y, const char* text, int width, Color)
{
    assert(buffer.data);
    assert((buffer.width == 640 && buffer.height == 480) || (buffer.width == 573 && buffer.height == 230));
    assert(x >= 0 && y >= 0 && y + lineHeight <= buffer.height);
    assert(width >= 0 && x + width <= buffer.width);
    assert(width <= (x == 34 ? 280 : 265));
    // Read every byte of the actual line, as the font renderer would.
    assert(strlen(text) <= 511);
    if (y >= 315 || (buffer.width == 573 && y >= 70)) assert(fontGetStringWidth(text) <= width);
    ++draws;
}
unsigned char pixels[640 * 480];
unsigned char* gCharacterEditorWindowBuffer = pixels;
unsigned char dialogPixels[573 * 230];
unsigned char* gPerkDialogWindowBuffer = dialogPixels;
int gPerkDialogWindow, gPerkDialogCardFrmId;
bool gPerkDialogCardDrawn;
char gPerkDialogCardTitle[64];
int gCharacterEditorWindow;
int gCharacterEditorCardFrmId;
bool gCharacterEditorCardDrawn;
char gCharacterEditorCardTitle[64];
int gCharacterEditorFolderViewMaxLines = 10, gCharacterEditorFolderViewTopLine;
int gCharacterEditorFolderViewCurrentLine, gCharacterEditorFolderViewHighlightedLine;
int gCharacterEditorFolderViewNextY = 100, gCharacterEditorFolderViewOffsetY = 10;
'''

CHECKS = r'''
int main()
{
    std::string name(63, 'W');
    for (bool dark : {true, false}) {
      darkImage = dark;
      for (int height : {1, 10}) {
        lineHeight = height;
        std::vector<char> description(512, 'W');
        description.back() = '\0';
        short breaks[64], count;
        assert(wordWrap(description.data(), 136, breaks, &count) == 0);
        assert(breaks[count - 1] == 512);
        draws = 0;
        assert(characterEditorDrawCardWithOptions(154, name.c_str(), "(100)", description.data()) == 0);
        assert(draws > 1);
        assert(strlen(description.data()) == 511);
        assert(std::string(description.data()) == std::string(511, 'W'));
        assert(strcmp(gCharacterEditorCardTitle, name.c_str()) == 0);
        assert(perkDialogDrawCard(184, name.c_str(), "(100)", description.data()) == 0);
        assert(std::string(description.data()) == std::string(511, 'W'));
        assert(strcmp(gPerkDialogCardTitle, name.c_str()) == 0);
      }
    }
    lineHeight = 10;
    char shortDescription[] = "A toaster's secret.";
    assert(characterEditorDrawCardWithOptions(154, "Slot Jinxer", nullptr, shortDescription) == 0);
    assert(strcmp(shortDescription, "A toaster's secret.") == 0);
    assert(characterEditorFolderViewDrawString(name.c_str()));
    assert(gCharacterEditorFolderViewCurrentLine == 1);
    puts("character cards: all checks passed");
}
'''


def main():
    source = PREAMBLE
    source += function_body("src/word_wrap.cc", "int wordWrap(const char* string, int width, short* breakpoints, short* breakpointsLengthPtr)")
    source += function_body("src/character_editor.cc", "static int characterEditorDrawCardWithOptions(const SkillDexFrmId& frmId, const char* name, const char* attributes, char* description)")
    source += function_body("src/character_editor.cc", "static bool characterEditorFolderViewDrawString(const char* string)")
    source += function_body("src/character_editor.cc", "static int perkDialogDrawCard(const SkillDexFrmId& frmId, const char* name, const char* rank, char* description)")
    source += CHECKS
    with tempfile.TemporaryDirectory(prefix="character-card-test-") as directory:
        cpp = Path(directory) / "test.cc"
        binary = Path(directory) / "test"
        cpp.write_text(source)
        subprocess.run([os.environ.get("CXX", "clang++"), "-std=c++17", "-fsanitize=address,undefined", "-fno-omit-frame-pointer", str(cpp), "-o", str(binary)], check=True)
        subprocess.run([str(binary)], check=True)


if __name__ == "__main__":
    main()
