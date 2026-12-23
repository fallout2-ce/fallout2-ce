#ifndef FONT_MANAGER_H
#define FONT_MANAGER_H

#include "color.h"
#include "text_font.h"

namespace fallout {

extern FontManager gModernFontManager;

int interfaceFontsInit();
void interfaceFontsExit();
// Larger fonts for text that can take any size, with larger_fonts on: conversations and floating text (font6.aaf), and
// the message box and item counts (font7.aaf). Otherwise it's the usual font, 101.
int interfaceFontGetLarge();
int interfaceFontGetMedium();
// Scaled interface font drawing supports plain color text plus DRAW_TEXT_FLAG_SHADOWED.
// Unsupported flags like DRAW_TEXT_FLAG_MONOSPACED and DRAW_TEXT_FLAG_UNDERLINED are ignored with a debug log.
void interfaceFontDrawTextScaled2D(const Buffer2D& dest, int x, int y, const char* string, ColorWithFlags color, float scale);
int interfaceFontGetStringWidthScaled(const char* string, ColorWithFlags color, float scale);

} // namespace fallout

#endif /* FONT_MANAGER_H */
