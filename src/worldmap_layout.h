#ifndef WORLDMAP_LAYOUT_H
#define WORLDMAP_LAYOUT_H

namespace fallout {

// Shared geometry for rendering and input. Coordinates are local to the window.
struct WorldmapLayout {
    static constexpr int maxVisibleSlots = 15;
    static constexpr int expandedWidth = 890;
    static constexpr int expandedHeight = 720;
    // Destination list spans y=135..533 in the expanded frame.
    static constexpr int expandedListHeight = 399;
    static constexpr int townWidth = 700;
    static constexpr int townHeight = 682;
    // Sfall stretches original town art slightly past the viewport to cover its border.
    static constexpr int scaledTownWidth = 702;
    static constexpr int scaledTownHeight = 684;

    bool expanded = false;
    bool correctTownPositions = false;

    int width() const { return expanded ? expandedWidth : 640; }
    int height() const { return expanded ? expandedHeight : 480; }
    int viewWidth() const { return width() - 190; }
    int viewHeight() const { return height() - 37; }
    int rightX(int x) const { return x + width() - 640; }
    int bottomY(int y) const { return y + height() - 480; }
    int visibleSlots() const { return expanded ? maxVisibleSlots : 7; }
    int listHeight() const { return expanded ? expandedListHeight : 178; }

    int dialX() const { return rightX(532); }
    int listX() const { return rightX(501); }
    int scrollX() const { return rightX(480); }
    int globeX() const { return rightX(495); }
    int globeY() const { return bottomY(330); }
    int carX() const { return rightX(514); }
    int carY() const { return bottomY(336); }
    int carOverlayX() const { return rightX(499); }
    int carOverlayY() const { return bottomY(330); }
    int fuelX() const { return rightX(500); }
    int fuelY() const { return bottomY(339); }
    int switchX() const { return rightX(519); }
    int switchY() const { return bottomY(439); }

    int townX(int x) const { return correctTownPositions ? x + x / 2 : x; }
    int townY(int y) const { return correctTownPositions ? y + y / 2 : y; }

    static WorldmapLayout select(int mode, int screenWidth, int screenHeight, int artWidth, int artHeight,
        int worldWidth, int worldHeight)
    {
        bool expanded = mode > 0 && screenWidth >= expandedWidth && screenHeight >= expandedHeight
            && artWidth == expandedWidth && artHeight == expandedHeight
            && worldWidth >= townWidth && worldHeight >= expandedHeight - 37;
        return { expanded, expanded && mode != 2 };
    }
};

} // namespace fallout

#endif
