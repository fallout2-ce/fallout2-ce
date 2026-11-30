#include "inventory.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

#include "actions.h"
#include "animation.h"
#include "art.h"
#include "color.h"
#include "combat.h"
#include "combat_ai.h"
#include "content_config.h"
#include "critter.h"
#include "dbox.h"
#include "debug.h"
#include "dialog.h"
#include "display_monitor.h"
#include "draw.h"
#include "game.h"
#include "game_dialog.h"
#include "game_mouse.h"
#include "game_sound.h"
#include "input.h"
#include "interface.h"
#include "interpreter_extra.h"
#include "item.h"
#include "kb.h"
#include "light.h"
#include "map.h"
#include "message.h"
#include "mouse.h"
#include "object.h"
#include "party_member.h"
#include "perk.h"
#include "platform_compat.h"
#include "proto.h"
#include "proto_instance.h"
#include "random.h"
#include "reaction.h"
#include "scripts.h"
#include "settings.h"
#include "sfall_script_hooks.h"
#include "skill.h"
#include "stat.h"
#include "svga.h"
#include "text_font.h"
#include "tile.h"
#include "window_manager.h"

namespace fallout {

#define INVENTORY_WINDOW_X 80
#define INVENTORY_WINDOW_Y 0

#define INVENTORY_TRADE_WINDOW_X 80
#define INVENTORY_TRADE_WINDOW_Y 0
#define INVENTORY_TRADE_WINDOW_WIDTH 480
#define INVENTORY_TRADE_WINDOW_HEIGHT 180

constexpr int kTradeSlotCount = 3;
constexpr int kPartySlotWidth = 106;
constexpr int kPartySlotHeight = 69;
constexpr int kPartySlotImageHeight = 139;

#define INVENTORY_LARGE_SLOT_WIDTH 90
#define INVENTORY_LARGE_SLOT_HEIGHT 61

#define INVENTORY_LEFT_HAND_SLOT_X 154
#define INVENTORY_LEFT_HAND_SLOT_Y 286
#define INVENTORY_LEFT_HAND_SLOT_MAX_X (INVENTORY_LEFT_HAND_SLOT_X + INVENTORY_LARGE_SLOT_WIDTH)
#define INVENTORY_LEFT_HAND_SLOT_MAX_Y (INVENTORY_LEFT_HAND_SLOT_Y + INVENTORY_LARGE_SLOT_HEIGHT)

#define INVENTORY_RIGHT_HAND_SLOT_X 245
#define INVENTORY_RIGHT_HAND_SLOT_Y 286
#define INVENTORY_RIGHT_HAND_SLOT_MAX_X (INVENTORY_RIGHT_HAND_SLOT_X + INVENTORY_LARGE_SLOT_WIDTH)
#define INVENTORY_RIGHT_HAND_SLOT_MAX_Y (INVENTORY_RIGHT_HAND_SLOT_Y + INVENTORY_LARGE_SLOT_HEIGHT)

#define INVENTORY_ARMOR_SLOT_X 154
#define INVENTORY_ARMOR_SLOT_Y 183
#define INVENTORY_ARMOR_SLOT_MAX_X (INVENTORY_ARMOR_SLOT_X + INVENTORY_LARGE_SLOT_WIDTH)
#define INVENTORY_ARMOR_SLOT_MAX_Y (INVENTORY_ARMOR_SLOT_Y + INVENTORY_LARGE_SLOT_HEIGHT)

#define INVENTORY_TRADE_SCROLLER_Y 30
#define INVENTORY_TRADE_INNER_SCROLLER_Y 20

#define INVENTORY_TRADE_LEFT_SCROLLER_X 29
#define INVENTORY_TRADE_LEFT_SCROLLER_Y INVENTORY_TRADE_SCROLLER_Y

#define INVENTORY_TRADE_RIGHT_SCROLLER_X 388
#define INVENTORY_TRADE_RIGHT_SCROLLER_Y INVENTORY_TRADE_SCROLLER_Y

#define INVENTORY_TRADE_INNER_LEFT_SCROLLER_X 165
#define INVENTORY_TRADE_INNER_LEFT_SCROLLER_Y INVENTORY_TRADE_INNER_SCROLLER_Y

#define INVENTORY_TRADE_INNER_RIGHT_SCROLLER_X 250
#define INVENTORY_TRADE_INNER_RIGHT_SCROLLER_Y INVENTORY_TRADE_INNER_SCROLLER_Y

#define INVENTORY_TRADE_LEFT_SCROLLER_TRACKING_X 0
#define INVENTORY_TRADE_LEFT_SCROLLER_TRACKING_Y 10
#define INVENTORY_TRADE_LEFT_SCROLLER_TRACKING_MAX_X (INVENTORY_TRADE_LEFT_SCROLLER_TRACKING_X + INVENTORY_SLOT_WIDTH)

#define INVENTORY_TRADE_INNER_LEFT_SCROLLER_TRACKING_X 165
#define INVENTORY_TRADE_INNER_LEFT_SCROLLER_TRACKING_Y 10
#define INVENTORY_TRADE_INNER_LEFT_SCROLLER_TRACKING_MAX_X (INVENTORY_TRADE_INNER_LEFT_SCROLLER_TRACKING_X + INVENTORY_SLOT_WIDTH)

#define INVENTORY_TRADE_INNER_RIGHT_SCROLLER_TRACKING_X 250
#define INVENTORY_TRADE_INNER_RIGHT_SCROLLER_TRACKING_Y 10
#define INVENTORY_TRADE_INNER_RIGHT_SCROLLER_TRACKING_MAX_X (INVENTORY_TRADE_INNER_RIGHT_SCROLLER_TRACKING_X + INVENTORY_SLOT_WIDTH)

#define INVENTORY_TRADE_RIGHT_SCROLLER_TRACKING_X 395
#define INVENTORY_TRADE_RIGHT_SCROLLER_TRACKING_Y 10
#define INVENTORY_TRADE_RIGHT_SCROLLER_TRACKING_MAX_X (INVENTORY_TRADE_RIGHT_SCROLLER_TRACKING_X + INVENTORY_SLOT_WIDTH)

#define INVENTORY_LOOT_LEFT_SCROLLER_X 180
#define INVENTORY_LOOT_LEFT_SCROLLER_Y 37
#define INVENTORY_LOOT_LEFT_SCROLLER_MAX_X (INVENTORY_LOOT_LEFT_SCROLLER_X + INVENTORY_SLOT_WIDTH)

#define INVENTORY_LOOT_RIGHT_SCROLLER_X 297
#define INVENTORY_LOOT_RIGHT_SCROLLER_Y 37
#define INVENTORY_LOOT_RIGHT_SCROLLER_MAX_X (INVENTORY_LOOT_RIGHT_SCROLLER_X + INVENTORY_SLOT_WIDTH)

#define INVENTORY_SCROLLER_X 46
#define INVENTORY_SCROLLER_Y 35
#define INVENTORY_SCROLLER_MAX_X (INVENTORY_SCROLLER_X + INVENTORY_SLOT_WIDTH)

#define INVENTORY_BODY_VIEW_WIDTH 60
#define INVENTORY_BODY_VIEW_HEIGHT 100

#define INVENTORY_PC_BODY_VIEW_X 176
#define INVENTORY_PC_BODY_VIEW_Y 37
#define INVENTORY_PC_BODY_VIEW_MAX_X (INVENTORY_PC_BODY_VIEW_X + INVENTORY_BODY_VIEW_WIDTH)
#define INVENTORY_PC_BODY_VIEW_MAX_Y (INVENTORY_PC_BODY_VIEW_Y + INVENTORY_BODY_VIEW_HEIGHT)

#define INVENTORY_BARTER_LEFT_BODY_VIEW_X 18
#define INVENTORY_BARTER_LEFT_BODY_VIEW_Y 25

#define INVENTORY_LOOT_RIGHT_BODY_VIEW_X 422
#define INVENTORY_LOOT_RIGHT_BODY_VIEW_Y 35

#define INVENTORY_LOOT_LEFT_BODY_VIEW_X 44
#define INVENTORY_LOOT_LEFT_BODY_VIEW_Y 35

#define INVENTORY_SUMMARY_X 298
#define INVENTORY_SUMMARY_Y 45
#define INVENTORY_SUMMARY_WIDTH 154
#define INVENTORY_SUMMARY_HEIGHT 190
#define INVENTORY_SUMMARY_MAX_X 440

#define INVENTORY_WINDOW_WIDTH 499
#define INVENTORY_USE_ON_WINDOW_WIDTH 292
#define INVENTORY_LOOT_WINDOW_WIDTH 537
#define INVENTORY_LOOT_WINDOW_WIDTH_EXPANDED 673

#define INVENTORY_TRADE_WINDOW_WIDTH 480
#define INVENTORY_TIMER_WINDOW_WIDTH 259

#define INVENTORY_TRADE_BACKGROUND_WINDOW_WIDTH 640
#define INVENTORY_TRADE_BACKGROUND_WINDOW_HEIGHT 480
#define INVENTORY_TRADE_WINDOW_OFFSET ((INVENTORY_TRADE_BACKGROUND_WINDOW_WIDTH - INVENTORY_TRADE_WINDOW_WIDTH) / 2)

#define INVENTORY_SLOT_PADDING 4

#define INVENTORY_SCROLLER_X_PAD (INVENTORY_SCROLLER_X + INVENTORY_SLOT_PADDING)
#define INVENTORY_SCROLLER_Y_PAD (INVENTORY_SCROLLER_Y + INVENTORY_SLOT_PADDING)

#define INVENTORY_LOOT_LEFT_SCROLLER_X_PAD (INVENTORY_LOOT_LEFT_SCROLLER_X + INVENTORY_SLOT_PADDING)
#define INVENTORY_LOOT_LEFT_SCROLLER_Y_PAD (INVENTORY_LOOT_LEFT_SCROLLER_Y + INVENTORY_SLOT_PADDING)

#define INVENTORY_LOOT_RIGHT_SCROLLER_X_PAD (INVENTORY_LOOT_RIGHT_SCROLLER_X + INVENTORY_SLOT_PADDING)
#define INVENTORY_LOOT_RIGHT_SCROLLER_Y_PAD (INVENTORY_LOOT_RIGHT_SCROLLER_Y + INVENTORY_SLOT_PADDING)

#define INVENTORY_LOOT_CRITTER_TOGGLE_Y (INVENTORY_LOOT_LEFT_BODY_VIEW_Y + INVENTORY_BODY_VIEW_HEIGHT + 24)
#define INVENTORY_TRADE_LEFT_SCROLLER_X_PAD (INVENTORY_TRADE_LEFT_SCROLLER_Y + INVENTORY_SLOT_PADDING)
#define INVENTORY_TRADE_LEFT_SCROLLER_Y_PAD (INVENTORY_TRADE_LEFT_SCROLLER_Y + INVENTORY_SLOT_PADDING)

#define INVENTORY_TRADE_RIGHT_SCROLLER_X_PAD (INVENTORY_TRADE_RIGHT_SCROLLER_X + INVENTORY_SLOT_PADDING)
#define INVENTORY_TRADE_RIGHT_SCROLLER_Y_PAD (INVENTORY_TRADE_RIGHT_SCROLLER_Y + INVENTORY_SLOT_PADDING)

#define INVENTORY_TRADE_INNER_LEFT_SCROLLER_X_PAD (INVENTORY_TRADE_INNER_LEFT_SCROLLER_X + INVENTORY_SLOT_PADDING)
#define INVENTORY_TRADE_INNER_LEFT_SCROLLER_Y_PAD (INVENTORY_TRADE_INNER_LEFT_SCROLLER_Y + INVENTORY_SLOT_PADDING)

#define INVENTORY_TRADE_INNER_RIGHT_SCROLLER_X_PAD (INVENTORY_TRADE_INNER_RIGHT_SCROLLER_X + INVENTORY_SLOT_PADDING)
#define INVENTORY_TRADE_INNER_RIGHT_SCROLLER_Y_PAD (INVENTORY_TRADE_INNER_RIGHT_SCROLLER_Y + INVENTORY_SLOT_PADDING)

#define INVENTORY_SLOT_WIDTH_PAD (INVENTORY_SLOT_WIDTH - INVENTORY_SLOT_PADDING * 2)
#define INVENTORY_SLOT_HEIGHT_PAD (INVENTORY_SLOT_HEIGHT - INVENTORY_SLOT_PADDING * 2)

#define INVENTORY_NORMAL_WINDOW_PC_ROTATION_DELAY (1000U / ROTATION_COUNT)
#define INVENTORY_FRM_COUNT 12
#define INVENTORY_ROWS 6

#define INVENTORY_HAND_RIGHT_KEY 2600
#define INVENTORY_HAND_LEFT_KEY 2601
#define INVENTORY_ARMOR_KEY 2602
#define PARTY_WEAPON_SLOT_KEY 2603
#define PARTY_ARMOR_SLOT_KEY 2604

typedef enum InventoryArrowFrm {
    INVENTORY_ARROW_FRM_LEFT_ARROW_UP,
    INVENTORY_ARROW_FRM_LEFT_ARROW_DOWN,
    INVENTORY_ARROW_FRM_RIGHT_ARROW_UP,
    INVENTORY_ARROW_FRM_RIGHT_ARROW_DOWN,
    INVENTORY_ARROW_FRM_COUNT,
} InventoryArrowFrm;

typedef enum InventoryWindowCursor {
    INVENTORY_WINDOW_CURSOR_HAND,
    INVENTORY_WINDOW_CURSOR_ARROW,
    INVENTORY_WINDOW_CURSOR_PICK,
    INVENTORY_WINDOW_CURSOR_MENU,
    INVENTORY_WINDOW_CURSOR_BLANK,
    INVENTORY_WINDOW_CURSOR_COUNT,
} InventoryWindowCursor;

typedef enum InventoryWindowType {
    // Normal inventory window with quick character sheet.
    INVENTORY_WINDOW_TYPE_NORMAL,

    // Narrow inventory window with just an item scroller that's shown when
    // a "Use item on" is selected from context menu.
    INVENTORY_WINDOW_TYPE_USE_ITEM_ON,

    // Looting/strealing interface.
    INVENTORY_WINDOW_TYPE_LOOT,

    // Barter interface.
    INVENTORY_WINDOW_TYPE_TRADE,

    // Supplementary "Move items" window. Used to set quantity of items when
    // moving items between inventories.
    INVENTORY_WINDOW_TYPE_MOVE_ITEMS,

    // Supplementary "Set timer" window. Internally it's implemented as "Move
    // items" window but with timer overlay and slightly different adjustment
    // mechanics.
    INVENTORY_WINDOW_TYPE_SET_TIMER,

    INVENTORY_WINDOW_TYPE_COUNT,
} InventoryWindowType;

typedef struct InventoryWindowConfiguration {
    InterfaceFrameId frmId; // artId
    int width;
    int height;
    int x;
    int y;
} InventoryWindowDescription;

typedef struct InventoryCursorData {
    Art* frm;
    unsigned char* frmData;
    int width;
    int height;
    int offsetX;
    int offsetY;
    CacheEntry* frmHandle;
} InventoryCursorData;

typedef enum InventoryMoveResult {
    INVENTORY_MOVE_RESULT_FAILED,
    INVENTORY_MOVE_RESULT_CAUGHT_STEALING,
    INVENTORY_MOVE_RESULT_SUCCESS,
} InventoryMoveResult;

typedef enum InventoryAmmoMoveResult {
    INVENTORY_AMMO_MOVE_RESULT_FAILED = -1,
    INVENTORY_AMMO_MOVE_RESULT_SUCCESS = 0,
    INVENTORY_AMMO_MOVE_RESULT_BLOCKED = 1,
} InventoryAmmoMoveResult;

// offsets for normal inventory window (not steal, loot, &c.)
typedef struct InventoryNormalLayout {
    int columns;
    int visibleSlots;
    int windowWidth;
    int windowHeight;
    int scrollerX;
    int scrollerY;
    int scrollerWidth;
    int scrollerHeight;
    int leftHandSlotX;
    int rightHandSlotX;
    int armorSlotX;
    int bodyViewX;
    int summaryX;
    int scrollButtonX;
    int doneButtonX;
} InventoryNormalLayout;

typedef struct InventoryLootLayout {
    int columns;
    int visibleSlots;
    int windowWidth;
    int windowHeight;
    int leftScrollerX;
    int leftScrollerY;
    int rightScrollerX;
    int rightScrollerY;
    int scrollerWidth;
    int scrollerHeight;
    int leftBodyViewX;
    int rightBodyViewX;
    int leftScrollButtonX;
    int rightScrollButtonX;
    int takeAllButtonX;
    int doneButtonX;
    int prevCritterButtonX;
    int nextCritterButtonX;
    int partySlotX;
    int partyArmorSlotY;
} InventoryLootLayout;

template <typename Context>
struct InventoryScroller {
    Rect hitRect;
    int* offsetPtr;
    int step;
    int visibleSlots;
    int totalItems;
    int keyUp;
    int keyDown;
    int keyPageUp;
    int keyPageDown;
    int keyHome;
    int keyEnd;
    void (*redraw)(int offset, Context* context);
    Context* redrawContext;
    bool refreshWindow;

    void handleInput(int keyCode, MouseButtonEvent mouseEvent) const;

private:
    void jumpTo(int offset) const;
    void scroll(int direction) const;
    void page(int direction) const;
};

struct InventoryContextMenuActions {
    const GameMouseActionMenuItem* items;
    int length;
};

struct InventoryContextMenuSelection {
    InventoryContextMenuActions actions;
    // Null selects the current left-pane root when the action is performed.
    Object* drugRecipient = nullptr;
};

struct InventorySlotSelection {
    Object* item = nullptr;
    Object** itemSlot = nullptr;
    Object* owner = nullptr;
    int quantity = 0;
};

class InventoryContainerPath {
public:
    Object* root() const { return objects_[0]; }
    Object* current() const { return objects_[depth_]; }
    Object* parent() const
    {
        assert(depth_ > 0);
        return objects_[depth_ - 1];
    }
    int depth() const { return depth_; }
    int& offset() { return offsets_[depth_]; }
    int rootOffset() const { return offsets_[0]; }
    Inventory* inventory() const { return inventory_; }
    InventoryItem* slot(int slotIndex) const;
    void setInventory(Inventory* inventory) { inventory_ = inventory; }

    void reset(Object* root)
    {
        depth_ = 0;
        objects_[0] = root;
        offsets_[0] = 0;
        inventory_ = &root->data.inventory;
    }

    void enter(Object* container)
    {
        assert(depth_ < 9);
        depth_++;
        objects_[depth_] = container;
        offsets_[depth_] = 0;
        inventory_ = &container->data.inventory;
    }

    void leave()
    {
        assert(depth_ > 0);
        depth_--;
        inventory_ = &current()->data.inventory;
    }

private:
    Object* objects_[10] {};
    int offsets_[10] {};
    int depth_ = 0;
    Inventory* inventory_ = nullptr;
};

class InventoryPartyNavigator {
public:
    void add(Object* target) { targets_.push_back(target); }
    void select(Object* target);
    bool canCycle() const { return targets_.size() > 1; }
    Object* cycle(int direction);

private:
    std::vector<Object*> targets_;
    int index_ = 0;
};

class InventoryDialogBase {
public:
    explicit InventoryDialogBase(GameMode::Flags initialGameMode)
        : gameMode(initialGameMode)
    {
    }

    virtual ~InventoryDialogBase() = default;
    virtual void run();
    virtual void renderInventory(int stackOffset, int dragSlotIndex) = 0;
    virtual ConstBuffer2D backgroundBuffer(InterfaceFrameId fallbackFrmId, FrmImage& fallbackImage, int& sourceXOffset);
    virtual void renderPortraits();
    virtual InventorySlotSelection resolveItemSlot(int keyCode);
    std::pair<int, int> windowMax() const { return { windowMaxX, windowMaxY }; }
    int hoveredSlotKey() const { return currentHoveredSlotKey; }
    void setHoveredSlotKey(int keyCode) { currentHoveredSlotKey = keyCode; }

protected:
    virtual bool open() = 0;
    virtual bool handleFrame() = 0;
    virtual void close() = 0;
    virtual void updateLayout();
    virtual void createWindow() = 0;
    virtual std::pair<int, int> windowSize() const = 0;
    virtual void drawWindowBackground(Buffer2D dest, InterfaceFrameId fallbackFrmId);
    virtual void createItemButtons() = 0;
    virtual std::pair<int, int> doneButtonPosition() const;
    virtual void createScrollAndBodyButtons() = 0;
    virtual void createAdditionalButtons();
    virtual void resetScrollButtons();
    virtual void contextMenuTick();
    virtual void contextMenuLook(Object* item);
    virtual void contextMenuExamine(Object* item);
    virtual void redrawAfterContextMenu();
    virtual void contextMenuRedraw(int inventoryWindowType, int actionMenuItem);
    virtual void contextMenuRedrawExtra();
    virtual std::pair<int, int> portraitPosition(int index) const = 0;
    virtual int portraitWindow() const;
    virtual InterfaceFrameId portraitBackgroundFrame(int index) const = 0;
    virtual void restorePortraitBackground(Buffer2D dest, const Rect& rect, int index);
    virtual void renderPortraitOverlay(unsigned char* windowBuffer, int pitch, const Rect& rect, int index);
    bool beginPortraitRendering();
    void finishPortraitRendering();
    void renderLeftPortrait(Rotation rotation);
    void renderPortraitArt(Art* art, int frame, Rotation rotation, int index);
    void setupInventory();
    void createStandardWindow(InventoryWindowType inventoryWindowType, bool centerAtVanillaWidth);
    void exitInventory();
    void stripEquippedItems();
    void restoreEquippedItems();
    virtual void enterContainer(int keyCode);
    virtual void exitContainer(int keyCode);
    void openContextMenu(int keyCode, int inventoryWindowType);
    virtual InventoryContextMenuSelection contextMenuSelection(int keyCode,
        Object* item, Object** itemSlot, Object* owner, ItemType itemType) = 0;
    virtual void useContextMenuDrug(Object* item, Object** itemSlot, Object* owner, Object* drugRecipient);
    void removeContextMenuDrug(Object* item, Object** itemSlot, Object* owner, RemoveInventoryObjectHookReason reason);
    int presentContextMenu(int inventoryWindowType, const InventoryContextMenuActions& actions,
        unsigned char* windowBuffer, int x, int y, FrmImage& backgroundFrmImage);
    void performContextMenuAction(int keyCode, int actionMenuItem,
        Object* item, Object** itemSlot, Object* owner, int quantity, ItemType itemType, Object* drugRecipient);
    void dropContextMenuItem(int keyCode, Object* item, Object** itemSlot, Object* owner, int quantity);
    void useContextMenuItem(int keyCode, Object* item, Object** itemSlot,
        Object* owner, ItemType itemType, Object* drugRecipient);
    void unloadContextMenuItem(Object* item, Object** itemSlot, Object* owner);
    void runFrames();
    bool dragItem(Object* item);
    static void createSlotButtons(int baseKeyCode, int scrollerX, int scrollerY, int columns);
    static int createStandardScrollButton(int x, int keyCode, bool up);
    void createSinglePaneScrollAndBodyButtons(int scrollX, int bodyX);
    static void renderSlot(const InventoryItem& inventoryItem, unsigned char* dest, int pitch, bool isDragged);
    static void renderSlotGrid(const Inventory& inventory, int stackOffset, int dragSlotIndex,
        int visibleSlots, int columns, unsigned char* dest, int pitch);

    int visibleSlots = 6;
    int inventoryScrollUpButton = -1;
    int inventoryScrollDownButton = -1;
    int windowMaxX = 0;
    int windowMaxY = 0;
    int currentHoveredSlotKey = -1;
    bool uiWasDisabled = false;

private:
    GameMode::Flags gameMode;
    bool isoWasEnabled = false;
    bool droppedExplosive = false;
    Object* droppedExplosiveOwner = nullptr;
};

class TwoPaneInventoryDialog : public InventoryDialogBase {
public:
    explicit TwoPaneInventoryDialog(GameMode::Flags initialGameMode)
        : InventoryDialogBase(initialGameMode)
    {
    }

    void renderInventory(int stackOffset, int dragSlotIndex) override;
    void renderTargetInventory(int stackOffset, int dragSlotIndex, Inventory* inventory);
    void renderPortraits() override;
    void renderPortraits(const FrmId& targetFrmId);
    InventorySlotSelection resolveItemSlot(int keyCode) override;

protected:
    void resetScrollButtons() override;
    void redrawAfterContextMenu() override;
    void contextMenuRedraw(int inventoryWindowType, int actionMenuItem) override;
    void enterContainer(int keyCode) override;
    void exitContainer(int keyCode) override;
    InventoryContextMenuSelection contextMenuSelection(int keyCode,
        Object* item, Object** itemSlot, Object* owner, ItemType itemType) override;
    virtual FrmId portraitTargetFrmId(const FrmId& frmId) const;
    virtual Rotation portraitTargetRotation() const;
    virtual int portraitTargetFrame(const FrmId& frmId, Art* art) const;
    virtual bool canUnloadContextMenuWeapon(Object* item) const;
    void renderPortraitOverlay(unsigned char* windowBuffer, int pitch, const Rect& rect, int index) override;
    virtual void renderPane(int stackOffset, int dragSlotIndex, Inventory* inventory, bool targetPane) = 0;
    void renderPanes();
    void setLeftPaneCritter(Object* critter, Object* target, InventoryWindowType inventoryWindowType);

    InventoryPartyNavigator partyNavigator;
    int targetScrollUpButton = -1;
    int targetScrollDownButton = -1;
};

struct InventoryTargetScrollerDisplayContext {
    TwoPaneInventoryDialog* dialog;
    Inventory* inventory;
};

class PlayerCharacterInventoryDialog : public InventoryDialogBase {
public:
    PlayerCharacterInventoryDialog()
        : InventoryDialogBase(GameMode::kInventory)
    {
    }

    void run() override;
    const InventoryNormalLayout& layout() const { return dialogLayout; }
    void releaseInventoryArt();
    void renderInventory(int stackOffset, int dragSlotIndex) override;
    ConstBuffer2D backgroundBuffer(InterfaceFrameId fallbackFrmId, FrmImage& fallbackImage, int& sourceXOffset) override;
    void renderSummary();

private:
    bool open() override;
    bool handleFrame() override;
    void close() override;
    void updateLayout() override;
    void createWindow() override;
    std::pair<int, int> windowSize() const override;
    void drawWindowBackground(Buffer2D dest, InterfaceFrameId fallbackFrmId) override;
    void createItemButtons() override;
    std::pair<int, int> doneButtonPosition() const override;
    void createScrollAndBodyButtons() override;
    void createEquipmentButtons();
    void contextMenuTick() override;
    void contextMenuLook(Object* item) override;
    void contextMenuExamine(Object* item) override;
    void contextMenuRedraw(int inventoryWindowType, int actionMenuItem) override;
    InventoryContextMenuSelection contextMenuSelection(int keyCode,
        Object* item, Object** itemSlot, Object* owner, ItemType itemType) override;
    std::pair<int, int> portraitPosition(int index) const override;
    InterfaceFrameId portraitBackgroundFrame(int index) const override;
    bool handleInput(int keyCode, MouseButtonEvent mouseEvent);
    void pickup(int keyCode, int indexOffset);
    void switchHand(Object* sourceItem, Object** targetSlot, Object** sourceSlot, int itemIndex);
    void updateLighting(Object* activeItem);
    void examineItem(Object* critter, Object* item);
    void renderItemDescription(const char* string);
    static void renderItemDescriptionCallback(const char* string);
    static InventoryNormalLayout createLayout(int columns);

    InventoryNormalLayout dialogLayout {};
    FrmImage background;
    Object* oldArmor = nullptr;
    int descriptionLine = 1;
};

class UseItemOnNPCDialog : public InventoryDialogBase {
public:
    explicit UseItemOnNPCDialog(Object* initialTarget)
        : InventoryDialogBase(GameMode::kUseOn)
        , targetObject(initialTarget)
    {
    }

    void run() override;
    void renderInventory(int stackOffset, int dragSlotIndex) override;

private:
    bool open() override;
    bool handleFrame() override;
    void close() override;
    void createWindow() override;
    std::pair<int, int> windowSize() const override;
    void createItemButtons() override;
    std::pair<int, int> doneButtonPosition() const override;
    void createScrollAndBodyButtons() override;
    InventoryContextMenuSelection contextMenuSelection(int keyCode,
        Object* item, Object** itemSlot, Object* owner, ItemType itemType) override;
    std::pair<int, int> portraitPosition(int index) const override;
    InterfaceFrameId portraitBackgroundFrame(int index) const override;

    Object* targetObject;
};

class NPCLootDialog : public TwoPaneInventoryDialog {
public:
    NPCLootDialog(Object* initialLooter, Object* initialTarget)
        : TwoPaneInventoryDialog(GameMode::kLoot)
        , targetObject(initialTarget)
        , looter(initialLooter)
    {
    }

    void run() override;
    const InventoryLootLayout& layout() const { return dialogLayout; }
    virtual void releaseInventoryArt();
    virtual bool hasPartySlots() const;
    virtual Object** getPartySlotItemPtr(InvenSlot slot);
    Object* baseTarget() const { return lootBaseTarget; }
    void resetTargetState();
    void renderPane(int stackOffset, int dragSlotIndex, Inventory* inventory, bool targetPane) override;
    ConstBuffer2D backgroundBuffer(InterfaceFrameId fallbackFrmId, FrmImage& fallbackImage, int& sourceXOffset) override;
    virtual FrmId getTargetDisplayFrmId() const;
    virtual void onContextMenuWeaponUnloaded();

protected:
    InventoryContextMenuSelection contextMenuSelection(int keyCode,
        Object* item, Object** itemSlot, Object* owner, ItemType itemType) override;
    virtual InventoryContextMenuActions lootContextMenuActions(int keyCode,
        Object* item, Object** itemSlot, Object* owner, ItemType itemType, bool isPartyMemberLootInventory);
    void useContextMenuDrug(Object* item, Object** itemSlot, Object* owner, Object* drugRecipient) override;
    bool canUnloadContextMenuWeapon(Object* item) const override;
    virtual void renderPartySlots();
    virtual void createPartySlotButtons();
    virtual void handleSpecialSlotClick(int keyCode);
    virtual bool tryEquipPartyItem(Object* item, bool fromLeftPane);
    virtual bool tryReloadPartyWeapon(Object* ammo, int quantity, int slotIndex);
    virtual bool preparePartyNavigation();
    virtual void setPartyNavigationTarget(Object* partyTarget);
    bool mouseHitTestScroller(bool targetInventory) const;
    void setLootTarget(Object* target);
    void refreshAfterTargetChange();

    Object* targetObject;
    CritterEquipped* targetEquipped = nullptr;
    Object* lootBaseTarget = nullptr;
    int targetEquippedWeight = 0;

private:
    bool open() override;
    bool handleFrame() override;
    void close() override;
    void updateLayout() override;
    void createWindow() override;
    std::pair<int, int> windowSize() const override;
    void drawWindowBackground(Buffer2D dest, InterfaceFrameId fallbackFrmId) override;
    void createItemButtons() override;
    std::pair<int, int> doneButtonPosition() const override;
    void createScrollAndBodyButtons() override;
    void createAdditionalButtons() override;
    std::pair<int, int> portraitPosition(int index) const override;
    InterfaceFrameId portraitBackgroundFrame(int index) const override;
    FrmId portraitTargetFrmId(const FrmId& frmId) const override;
    int portraitTargetFrame(const FrmId& frmId, Art* art) const override;
    void transferSlot(int slotIndex, bool isPlanting);
    void cyclePartyTarget(int direction);
    void cycleCritter(int direction);
    InventoryMoveResult moveItem(Object* item, int slotIndex, Object* targetObj, bool isPlanting, int* stealXpOverridePtr);
    int getSlotX(bool targetInventory, int slotIndex) const;
    int getSlotY(int slotIndex) const;
    void renderPaneWeight(unsigned char* windowBuffer, int pitch, bool targetPane, Object* object, int extraWeight);
    static InventoryLootLayout createLayout(int columns);

    InventoryLootLayout dialogLayout {};
    FrmImage background;
    Object* looter;
    Object* hiddenBox = nullptr;
    CritterEquipped stealTargetEquipped {};
    Object** critters = nullptr;
    int critterCount = 0;
    int critterIndex = 0;
    Object* playerObj = nullptr;
    FrmId savedDudeFrmId = FrmId::Empty();
    bool isCaughtStealing = false;
    int stealingXp = 0;
    int stealingXpBonus = 10;
};

class PartyMemberLootDialog : public NPCLootDialog {
public:
    PartyMemberLootDialog(Object* initialLooter, Object* initialTarget)
        : NPCLootDialog(initialLooter, initialTarget)
    {
    }

    bool hasPartySlots() const override;
    Object** getPartySlotItemPtr(InvenSlot slot) override;
    FrmId getTargetDisplayFrmId() const override;
    void onContextMenuWeaponUnloaded() override;
    void releaseInventoryArt() override;

private:
    InventorySlotSelection resolveItemSlot(int keyCode) override;
    InventoryContextMenuActions lootContextMenuActions(int keyCode,
        Object* item, Object** itemSlot, Object* owner, ItemType itemType, bool isPartyMemberLootInventory) override;
    Rotation portraitTargetRotation() const override;
    void renderPartySlots() override;
    void createPartySlotButtons() override;
    void handleSpecialSlotClick(int keyCode) override;
    bool tryEquipPartyItem(Object* item, bool fromLeftPane) override;
    bool tryReloadPartyWeapon(Object* ammo, int quantity, int slotIndex) override;
    bool preparePartyNavigation() override;
    void setPartyNavigationTarget(Object* partyTarget) override;
    Object* getPartySlotItem(InvenSlot slot);
    Rect getPartySlotRect(InvenSlot slot) const;
    void refreshPartyEquippedAfterAction();
    void recalculatePartyEquippedWeight();
    bool tryUnequipPartyItem(InvenSlot slot);
    bool tryMovePartyItemToLeftPane(InvenSlot slot, Object* item);
    void handlePartySlotPickup(InvenSlot slot);
    static int unequipPartyArmor(Object* critter);

    FrmImage partySlotImage;
    bool switchActivePartyTarget = false;
};

class BarterDialog : public TwoPaneInventoryDialog {
public:
    BarterDialog(int backgroundWin, Object* initialBarterer, Object* initialPlayerTable, Object* initialBartererTable, int initialBarterMod)
        : TwoPaneInventoryDialog(GameMode::kBarter)
        , win(backgroundWin)
        , barterer(initialBarterer)
        , playerTable(initialPlayerTable)
        , bartererTable(initialBartererTable)
        , barterMod(initialBarterMod)
    {
    }

    void run() override;
    int backgroundWindow() const { return win; }
    void renderPane(int stackOffset, int dragSlotIndex, Inventory* inventory, bool targetPane) override;
    ConstBuffer2D backgroundBuffer(InterfaceFrameId fallbackFrmId, FrmImage& fallbackImage, int& sourceXOffset) override;
    void redrawTables() { displayTables(playerTable, bartererTable, -1); }
    InventoryItem* tableItem(bool player, int slotIndex);
    Object* tableOwner(bool player) const { return player ? playerTable : bartererTable; }

private:
    InventorySlotSelection resolveItemSlot(int keyCode) override;
    bool open() override;
    bool handleFrame() override;
    void close() override;
    void createWindow() override;
    std::pair<int, int> windowSize() const override;
    void createItemButtons() override;
    void createScrollAndBodyButtons() override;
    void createAdditionalButtons() override;
    void contextMenuRedrawExtra() override;
    std::pair<int, int> portraitPosition(int index) const override;
    InterfaceFrameId portraitBackgroundFrame(int index) const override;
    int portraitWindow() const override;
    void restorePortraitBackground(Buffer2D dest, const Rect& rect, int index) override;
    void restoreBartererItems();
    void clampTableOffsets();
    std::pair<int, int> computeTablesValue(Object* dude, Object* npc, bool offerButton = false);
    std::pair<int, int> computeTablesWeight(Object* dude, Object* npc);
    int attemptTransaction(Object* dude, Object* offerTable, Object* npc, Object* barterTable);
    int getMovedQuantity(Object* item, int maxQuantity, bool fromPlayer, bool fromInventory, bool immediate);
    void moveToTable(Object* item, int quantity, int slotIndex, int indexOffset, Object* npc, Object* sourceTable, bool fromDude);
    void moveFromTable(Object* item, int quantity, int slotIndex, Object* npc, Object* sourceTable, bool fromDude);
    void displayTables(Object* leftTable, Object* rightTable, int draggedSlotIndex);

    int win;
    Object* barterer;
    Object* playerTable;
    Object* bartererTable;
    int barterMod;
    Object* armor = nullptr;
    Object* item1 = nullptr;
    Object* item2 = nullptr;
    Object* hiddenBox = nullptr;
    Object* playerObj = nullptr;
    FrmId savedDudeFrmId = FrmId::Empty();
    int finalModifier = 0;
    int barterReactionModifier = 0;
    int previousKeyCode = -1;
    int playerTableScrollUpButton = -1;
    int playerTableScrollDownButton = -1;
    int bartererTableScrollUpButton = -1;
    int bartererTableScrollDownButton = -1;
    int playerTableOffset = 0;
    int bartererTableOffset = 0;
};

static int inventoryMessageListInit();
static int inventoryMessageListFree();
static void _display_inventory_info(Object* item, int quantity, unsigned char* dest, int pitch, bool isDragged);
static void inventoryUpdateScrollButtons(int upButton, int downButton, int offset, int totalItems, int visibleSlots, int step = 1);
static int inventoryCommonInit(bool& uiWasDisabled);
static void inventoryCommonFree(bool uiWasDisabled);
static void inventorySetCursor(int cursor);
static void inventoryItemSlotOnMouseEnter(int btn, int keyCode);
static void inventoryItemSlotOnMouseExit(int btn, int keyCode);
static void _adjust_fid();
static void inventoryDrawCenteredText(unsigned char* buffer, int pitch, int width, int x, int y, const char* text, ColorWithFlags color);
static int _drop_into_container(Object* container, Object* item, int sourceIndex, Object** itemSlot, int quantity);
static void inventoryUnloadWeaponToOwner(Object* owner, Object* weapon);
static InventoryAmmoMoveResult _drop_ammo_into_weapon(Object* owner, Object* weapon, Object* ammo, Object** ammoItemSlot, int quantity, int keyCode);
static void _draw_amount(int value, int inventoryWindowType);
static int inventoryQuantitySelect(int inventoryWindowType, Object* item, int maximum, int defaultValue = 1);
static int inventoryQuantityWindowInit(int inventoryWindowType, Object* item);
static int inventoryQuantityWindowFree(int inventoryWindowType);
static void inventoryDisplayMessage(int num);
static bool inventoryBackgroundLoad(FrmImage& image, InterfaceFrameId col1FrmId, const char* col2Name, int columns);
static int inventoryChooseColumns(FrmImage& image, int expandedWidth, InterfaceFrameId col1FrmId, const char* col2Name);
static bool inventoryGetCurrentWindowType(InventoryWindowType* inventoryWindowTypePtr);
static void inventoryNormalClampStackOffset();
static int critterEquippedWeight(const CritterEquipped& equipped);
static int inventoryWrapIndex(int index, int count, int direction);
static int inventoryComputeAlignedMaxOffset(int length, int visibleSlots, int scrollStep);
static int inventoryGetCenteredWindowY(int windowHeight);
static void displayLootPanePartyName(unsigned char* windowBuffer, int windowPitch, const Rect& rect, int index);

// 0x46E6D0 stats_array0
static const Stat gSummaryStats[7] = {
    STAT_CURRENT_HIT_POINTS,
    STAT_ARMOR_CLASS,
    STAT_DAMAGE_THRESHOLD,
    STAT_DAMAGE_THRESHOLD_LASER,
    STAT_DAMAGE_THRESHOLD_FIRE,
    STAT_DAMAGE_THRESHOLD_PLASMA,
    STAT_DAMAGE_THRESHOLD_EXPLOSION,
};

// 0x46E6EC stats_array1
static const Stat gSummaryStats2[7] = {
    STAT_MAXIMUM_HIT_POINTS,
    STAT_INVALID,
    STAT_DAMAGE_RESISTANCE,
    STAT_DAMAGE_RESISTANCE_LASER,
    STAT_DAMAGE_RESISTANCE_FIRE,
    STAT_DAMAGE_RESISTANCE_PLASMA,
    STAT_DAMAGE_RESISTANCE_EXPLOSION,
};

// 0x46E708
static constexpr InterfaceFrmId kInventoryArrowFrmIds[INVENTORY_ARROW_FRM_COUNT] = {
    InterfaceFrameId::LeftArrowUp,
    InterfaceFrameId::LeftArrowDown,
    InterfaceFrameId::RightArrowUp,
    InterfaceFrameId::RightArrowDown,
};

static InventoryDialogBase* gActiveInventoryDialog = nullptr;
static PlayerCharacterInventoryDialog* gActiveCharacterInventoryDialog = nullptr;
static UseItemOnNPCDialog* gActiveUseItemOnDialog = nullptr;
static NPCLootDialog* gActiveLootDialog = nullptr;
static BarterDialog* gActiveBarterDialog = nullptr;

static void inventoryNotifySetup()
{
    if (gActiveLootDialog != nullptr) {
        gActiveLootDialog->resetTargetState();
    }
}

static void inventoryReleaseActiveDialogArt()
{
    if (gActiveCharacterInventoryDialog != nullptr) {
        gActiveCharacterInventoryDialog->releaseInventoryArt();
    }
    if (gActiveLootDialog != nullptr) {
        gActiveLootDialog->releaseInventoryArt();
    }
}

template <typename Dialog>
class ScopedActiveDialog {
public:
    ScopedActiveDialog(Dialog*& active, Dialog& dialog)
        : active_(active)
        , previous_(active)
    {
        active_ = &dialog;
    }

    ~ScopedActiveDialog()
    {
        active_ = previous_;
    }

    ScopedActiveDialog(const ScopedActiveDialog&) = delete;
    ScopedActiveDialog& operator=(const ScopedActiveDialog&) = delete;

private:
    Dialog*& active_;
    Dialog* previous_;
};

static InventoryDialogBase& activeInventoryDialog()
{
    assert(gActiveInventoryDialog != nullptr);
    return *gActiveInventoryDialog;
}

static PlayerCharacterInventoryDialog& activeCharacterInventoryDialog()
{
    assert(gActiveCharacterInventoryDialog != nullptr);
    return *gActiveCharacterInventoryDialog;
}

static const InventoryNormalLayout& inventoryNormalLayout()
{
    return activeCharacterInventoryDialog().layout();
}

static UseItemOnNPCDialog& activeUseItemOnDialog()
{
    assert(gActiveUseItemOnDialog != nullptr);
    return *gActiveUseItemOnDialog;
}

static NPCLootDialog& activeLootDialog()
{
    assert(gActiveLootDialog != nullptr);
    return *gActiveLootDialog;
}

static const InventoryLootLayout& inventoryLootLayout()
{
    return activeLootDialog().layout();
}

static BarterDialog& activeBarterDialog()
{
    assert(gActiveBarterDialog != nullptr);
    return *gActiveBarterDialog;
}

static InventoryDialogBase* inventoryDialogForWindowType(InventoryWindowType inventoryWindowType)
{
    switch (inventoryWindowType) {
    case INVENTORY_WINDOW_TYPE_NORMAL:
        return &activeCharacterInventoryDialog();
    case INVENTORY_WINDOW_TYPE_USE_ITEM_ON:
        return &activeUseItemOnDialog();
    case INVENTORY_WINDOW_TYPE_LOOT:
        return &activeLootDialog();
    case INVENTORY_WINDOW_TYPE_TRADE:
        return &activeBarterDialog();
    default:
        debugPrint("\nCannot select inventory dialog for window type %d.", inventoryWindowType);
        assert(false && "Should be unreachable");
        return nullptr;
    }
}

static TwoPaneInventoryDialog* inventoryTwoPaneDialogForWindowType(InventoryWindowType inventoryWindowType)
{
    switch (inventoryWindowType) {
    case INVENTORY_WINDOW_TYPE_LOOT:
        return &activeLootDialog();
    case INVENTORY_WINDOW_TYPE_TRADE:
        return &activeBarterDialog();
    default:
        debugPrint("\nCannot select two-pane inventory dialog for window type %d.", inventoryWindowType);
        assert(false && "Should be unreachable");
        return nullptr;
    }
}

// 0x519058 inven_dude
static Object* _inven_dude = nullptr;

// Probably fid of armor to display in inventory dialog.
//
// 0x51905C inven_pid
static ProtoId inventoryProtoId = ProtoId::Empty();

// 0x519060 inven_is_initialized
static bool _inven_is_initialized = false;

// 0x519068 iscr_data
static const InventoryWindowDescription gInventoryWindowDescriptions[INVENTORY_WINDOW_TYPE_COUNT] = {
    { InterfaceFrameId::InventoryBox, INVENTORY_WINDOW_WIDTH, 377, 80, 0 },
    { InterfaceFrameId::UseItemOnWindow, INVENTORY_USE_ON_WINDOW_WIDTH, 376, 80, 0 },
    { InterfaceFrameId::LootContainerWindow, INVENTORY_LOOT_WINDOW_WIDTH, 376, 80, 0 },
    { InterfaceFrameId::BarterWindow, INVENTORY_TRADE_WINDOW_WIDTH, 180, 80, 290 },
    { InterfaceFrameId::MoveMultipleItemsInterface, INVENTORY_TIMER_WINDOW_WIDTH, 162, 140, 80 },
    { InterfaceFrameId::MoveMultipleItemsInterface, INVENTORY_TIMER_WINDOW_WIDTH, 162, 140, 80 },
};

// 0x5190F4 ticker
static unsigned int gInventoryWindowDudeRotationTimestamp = 0;

// 0x5190F8 curr_rot
static Rotation gInventoryWindowDudeRotation = ROTATION_NE;

// 0x5190FC num
static constexpr InterfaceFrmId kInventoryWindowCursorFrmIds[INVENTORY_WINDOW_CURSOR_COUNT] = {
    InterfaceFrameId::PointingHand,
    InterfaceFrameId::ActionArrow,
    InterfaceFrameId::ActionPick,
    InterfaceFrameId::ActionMenu,
    InterfaceFrameId::MouseCursorBlank,
};

// 0x519110 last_target
static Object* _last_target = nullptr;

// 0x519114 act_use
static const GameMouseActionMenuItem _act_use[4] = {
    GAME_MOUSE_ACTION_MENU_ITEM_LOOK,
    GAME_MOUSE_ACTION_MENU_ITEM_USE,
    GAME_MOUSE_ACTION_MENU_ITEM_DROP,
    GAME_MOUSE_ACTION_MENU_ITEM_CANCEL,
};

// 0x519124 act_no_use
static const GameMouseActionMenuItem _act_no_use[3] = {
    GAME_MOUSE_ACTION_MENU_ITEM_LOOK,
    GAME_MOUSE_ACTION_MENU_ITEM_DROP,
    GAME_MOUSE_ACTION_MENU_ITEM_CANCEL,
};

// 0x519130 act_just_use
static const GameMouseActionMenuItem _act_just_use[3] = {
    GAME_MOUSE_ACTION_MENU_ITEM_LOOK,
    GAME_MOUSE_ACTION_MENU_ITEM_USE,
    GAME_MOUSE_ACTION_MENU_ITEM_CANCEL,
};

// 0x51913C act_nothing
static const GameMouseActionMenuItem _act_nothing[2] = {
    GAME_MOUSE_ACTION_MENU_ITEM_LOOK,
    GAME_MOUSE_ACTION_MENU_ITEM_CANCEL,
};

// 0x519144 act_weap
static const GameMouseActionMenuItem _act_weap[4] = {
    GAME_MOUSE_ACTION_MENU_ITEM_LOOK,
    GAME_MOUSE_ACTION_MENU_ITEM_UNLOAD,
    GAME_MOUSE_ACTION_MENU_ITEM_DROP,
    GAME_MOUSE_ACTION_MENU_ITEM_CANCEL,
};

// 0x519154 act_weap2
static const GameMouseActionMenuItem _act_weap2[3] = {
    GAME_MOUSE_ACTION_MENU_ITEM_LOOK,
    GAME_MOUSE_ACTION_MENU_ITEM_UNLOAD,
    GAME_MOUSE_ACTION_MENU_ITEM_CANCEL,
};

static InventoryContainerPath gLeftInventoryPath;
static InventoryContainerPath gTargetInventoryPath;

// inventory.msg
//
// 0x59E814 inventry_message_file
static MessageList gInventoryMessageList;

// 0x59E894 mt_wid
static int _mt_wid;

static constexpr int kDefaultInventoryApCost = 4;
static constexpr int kDefaultQuickPocketsApCostReduction = 2;

// Current inventory AP cost
static int inventoryApCost = kDefaultInventoryApCost;
static int inventoryDefaultApCost = kDefaultInventoryApCost;
static int quickPocketsApCostReduction = kDefaultQuickPocketsApCostReduction;

// 0x59E8A8 imdata
static InventoryCursorData gInventoryCursorData[INVENTORY_WINDOW_CURSOR_COUNT];

// 0x59E938 display_msg
static InventoryPrintItemDescriptionHandler* gInventoryPrintItemDescriptionHandler;

// 0x59E940 immode
static int gInventoryCursor;

// 0x59E954 i_worn
static Object* gInventoryArmor;

// 0x59E958 i_lhand
static Object* gInventoryLeftHandItem;

// Rotating character's fid.
//
// 0x59E95C i_fid
static FrmId gInventoryWindowDudeFrmId;

// 0x59E964 i_wid
static int gInventoryWindow = -1;

// item2
// 0x59E968 i_rhand
static Object* gInventoryRightHandItem;

static FrmImage _inventoryFrmImages[INVENTORY_FRM_COUNT];
static FrmImage _moveFrmImages[8];

static bool inventoryBackgroundLoad(FrmImage& image, InterfaceFrameId col1FrmId, const char* col2Name, int columns)
{
    image.unlock();

    if (columns == 1) {
        return image.lock(col1FrmId);
    }

    if (columns == 2) {
        return image.lock(OBJ_TYPE_INTERFACE, col2Name);
    }

    return false;
}

static int buttonCreateSlot(int win, int x, int y, int width, int height, int keyCode, ButtonCallback* onEnter = nullptr, ButtonCallback* onExit = nullptr)
{
    int btn = buttonCreate(win, x, y, width, height, keyCode, -1, keyCode);
    if (btn != -1) {
        buttonSetMouseCallbacks(btn, onEnter, onExit, nullptr, nullptr);
    }
    return btn;
}

static int buttonCreateAction(int win, int x, int y, int width, int height, int keyCode)
{
    return buttonCreate(win, x, y, width, height, -1, -1, keyCode);
}

static int buttonCreateActionWithFrm(int win, int x, int y, int mouseDownEventCode, int mouseUpEventCode, const InterfaceFrmId& normalId, const InterfaceFrmId& pressedId)
{
    int btn = buttonCreateWithFrm(win,
        x, y, -1, -1,
        mouseDownEventCode, mouseUpEventCode,
        normalId, pressedId,
        {}, BUTTON_FLAG_TRANSPARENT);
    if (btn != -1) {
        buttonSetCallbacks(btn, _gsound_red_butt_press, _gsound_red_butt_release);
    }
    return btn;
}

static ConstBuffer2D inventoryGetFallbackBackgroundBuffer(InterfaceFrameId fallbackFrmId, FrmImage& fallbackImage, int& sourceXOffset)
{
    sourceXOffset = 0;
    if (fallbackImage.lock(fallbackFrmId)) {
        return fallbackImage.getBuffer();
    }
    return {};
}

ConstBuffer2D InventoryDialogBase::backgroundBuffer(InterfaceFrameId fallbackFrmId, FrmImage& fallbackImage, int& sourceXOffset)
{
    return inventoryGetFallbackBackgroundBuffer(fallbackFrmId, fallbackImage, sourceXOffset);
}

ConstBuffer2D PlayerCharacterInventoryDialog::backgroundBuffer(InterfaceFrameId, FrmImage&, int& sourceXOffset)
{
    sourceXOffset = 0;
    return background.getBuffer();
}

ConstBuffer2D NPCLootDialog::backgroundBuffer(InterfaceFrameId, FrmImage&, int& sourceXOffset)
{
    sourceXOffset = 0;
    return background.getBuffer();
}

ConstBuffer2D BarterDialog::backgroundBuffer(InterfaceFrameId, FrmImage&, int& sourceXOffset)
{
    sourceXOffset = INVENTORY_TRADE_WINDOW_OFFSET;
    return { windowGetBuffer(win), INVENTORY_TRADE_BACKGROUND_WINDOW_WIDTH, windowGetHeight(win) };
}

void InventoryDialogBase::createSlotButtons(int baseKeyCode, int scrollerX, int scrollerY, int columns)
{
    for (int row = 0; row < INVENTORY_ROWS; row++) {
        for (int column = 0; column < columns; column++) {
            int keyCode = baseKeyCode + row * columns + column;
            buttonCreateSlot(gInventoryWindow,
                scrollerX + column * INVENTORY_SLOT_WIDTH,
                scrollerY + row * INVENTORY_SLOT_HEIGHT,
                INVENTORY_SLOT_WIDTH,
                INVENTORY_SLOT_HEIGHT,
                keyCode,
                inventoryItemSlotOnMouseEnter,
                inventoryItemSlotOnMouseExit);
        }
    }
}

static bool inventoryGetCurrentWindowType(InventoryWindowType* inventoryWindowTypePtr)
{
    if (GameMode::isInGameMode(GameMode::kBarter)) {
        *inventoryWindowTypePtr = INVENTORY_WINDOW_TYPE_TRADE;
        return true;
    }

    if (GameMode::isInGameMode(GameMode::kLoot)) {
        *inventoryWindowTypePtr = INVENTORY_WINDOW_TYPE_LOOT;
        return true;
    }

    if (GameMode::isInGameMode(GameMode::kUseOn)) {
        *inventoryWindowTypePtr = INVENTORY_WINDOW_TYPE_USE_ITEM_ON;
        return true;
    }

    if (GameMode::isInGameMode(GameMode::kInventory)) {
        *inventoryWindowTypePtr = INVENTORY_WINDOW_TYPE_NORMAL;
        return true;
    }

    return false;
}

static int inventoryGetCenteredWindowY(int windowHeight)
{
    return (screenGetVisibleHeight() - windowHeight) / 2;
}

static int inventoryChooseColumns(FrmImage& image, int expandedWidth, InterfaceFrameId col1FrmId, const char* col2Name)
{
    if (settings.ui.inventory_columns <= 1) {
        return 1;
    }

    if (expandedWidth <= screenGetWidth() && inventoryBackgroundLoad(image, col1FrmId, col2Name, 2)) {
        return 2;
    }

    return 1;
}

InventoryNormalLayout PlayerCharacterInventoryDialog::createLayout(int columns)
{
    InventoryNormalLayout layout;
    int shift = (columns - 1) * INVENTORY_SLOT_WIDTH;
    layout.columns = columns;
    layout.visibleSlots = INVENTORY_ROWS * columns;
    layout.windowWidth = INVENTORY_WINDOW_WIDTH + shift;
    layout.windowHeight = gInventoryWindowDescriptions[INVENTORY_WINDOW_TYPE_NORMAL].height;
    layout.scrollerX = INVENTORY_SCROLLER_X;
    layout.scrollerY = INVENTORY_SCROLLER_Y;
    layout.scrollerWidth = columns * INVENTORY_SLOT_WIDTH;
    layout.scrollerHeight = INVENTORY_ROWS * INVENTORY_SLOT_HEIGHT;
    layout.leftHandSlotX = INVENTORY_LEFT_HAND_SLOT_X + shift;
    layout.rightHandSlotX = INVENTORY_RIGHT_HAND_SLOT_X + shift;
    layout.armorSlotX = INVENTORY_ARMOR_SLOT_X + shift;
    layout.bodyViewX = INVENTORY_PC_BODY_VIEW_X + shift;
    layout.summaryX = INVENTORY_SUMMARY_X + shift;
    layout.scrollButtonX = 128 + shift;
    layout.doneButtonX = 437 + shift;
    return layout;
}

InventoryLootLayout NPCLootDialog::createLayout(int columns)
{
    InventoryLootLayout layout;
    int extraColumns = columns - 1;
    int scrollerShift = extraColumns * (367 - INVENTORY_LOOT_RIGHT_SCROLLER_X);
    int leftBodyViewShift = extraColumns * (47 - INVENTORY_LOOT_LEFT_BODY_VIEW_X);
    int rightBodyViewShift = extraColumns * (563 - INVENTORY_LOOT_RIGHT_BODY_VIEW_X);
    int rightPaneShift = extraColumns * (612 - 476);

    layout.columns = columns;
    layout.visibleSlots = INVENTORY_ROWS * columns;
    layout.windowWidth = INVENTORY_LOOT_WINDOW_WIDTH + extraColumns * (INVENTORY_LOOT_WINDOW_WIDTH_EXPANDED - INVENTORY_LOOT_WINDOW_WIDTH);
    layout.windowHeight = gInventoryWindowDescriptions[INVENTORY_WINDOW_TYPE_LOOT].height;
    layout.leftScrollerX = INVENTORY_LOOT_LEFT_SCROLLER_X;
    layout.leftScrollerY = INVENTORY_LOOT_LEFT_SCROLLER_Y;
    layout.rightScrollerX = INVENTORY_LOOT_RIGHT_SCROLLER_X + scrollerShift;
    layout.rightScrollerY = INVENTORY_LOOT_RIGHT_SCROLLER_Y;
    layout.scrollerWidth = columns * INVENTORY_SLOT_WIDTH;
    layout.scrollerHeight = INVENTORY_ROWS * INVENTORY_SLOT_HEIGHT;
    layout.leftBodyViewX = INVENTORY_LOOT_LEFT_BODY_VIEW_X + leftBodyViewShift;
    layout.rightBodyViewX = INVENTORY_LOOT_RIGHT_BODY_VIEW_X + rightBodyViewShift;
    layout.leftScrollButtonX = 128;
    layout.rightScrollButtonX = 379 + rightPaneShift;
    layout.takeAllButtonX = 432 + rightPaneShift;
    layout.doneButtonX = 476 + rightPaneShift;
    // Center the two 20px-wide critter-nav arrows below the right avatar
    int critterBtnCenterX = layout.rightBodyViewX + INVENTORY_BODY_VIEW_WIDTH / 2;
    layout.prevCritterButtonX = critterBtnCenterX - 20;
    layout.nextCritterButtonX = critterBtnCenterX;
    layout.partySlotX = layout.rightBodyViewX - 22;
    layout.partyArmorSlotY = 181;
    return layout;
}

void InventoryDialogBase::updateLayout()
{
}

void PlayerCharacterInventoryDialog::updateLayout()
{
    int columns = inventoryChooseColumns(background, INVENTORY_WINDOW_WIDTH + INVENTORY_SLOT_WIDTH, InterfaceFrameId::InventoryBox, "invbox2.png");
    if (columns == 1) {
        inventoryBackgroundLoad(background, InterfaceFrameId::InventoryBox, "invbox2.png", 1);
    }

    dialogLayout = createLayout(columns);
}

void NPCLootDialog::updateLayout()
{
    int columns = inventoryChooseColumns(background, INVENTORY_LOOT_WINDOW_WIDTH_EXPANDED, InterfaceFrameId::LootContainerWindow, "loot2.png");
    if (columns == 1) {
        inventoryBackgroundLoad(background, InterfaceFrameId::LootContainerWindow, "loot2.png", 1);
    }

    dialogLayout = createLayout(columns);
    visibleSlots = dialogLayout.visibleSlots;
}

void InventoryDialogBase::drawWindowBackground(Buffer2D dest, InterfaceFrameId fallbackFrmId)
{
    FrmImage background;
    if (background.lock(fallbackFrmId)) {
        blitBuffer2D(background.getBuffer(), dest);
    }
}

void PlayerCharacterInventoryDialog::drawWindowBackground(Buffer2D dest, InterfaceFrameId)
{
    assert(background.isLocked());
    blitBuffer2D(background.getBuffer(), dest);
}

void NPCLootDialog::drawWindowBackground(Buffer2D dest, InterfaceFrameId)
{
    assert(background.isLocked());
    blitBuffer2D(background.getBuffer(), dest);
}

static void inventoryNormalClampStackOffset()
{
    int maxOffset = inventoryComputeAlignedMaxOffset(gLeftInventoryPath.inventory()->length, inventoryNormalLayout().visibleSlots, inventoryNormalLayout().columns);
    if (gLeftInventoryPath.offset() > maxOffset) {
        gLeftInventoryPath.offset() = maxOffset;
    }
    if (gLeftInventoryPath.offset() < 0) {
        gLeftInventoryPath.offset() = 0;
    }
}

static void inventoryClampOffset(int* offsetPtr, int inventoryLength, int visibleSlots)
{
    assert(offsetPtr != nullptr);

    int maxOffset = inventoryComputeAlignedMaxOffset(inventoryLength, visibleSlots, 1);
    if (*offsetPtr > maxOffset) {
        *offsetPtr = maxOffset;
    }
    if (*offsetPtr < 0) {
        *offsetPtr = 0;
    }
}

void BarterDialog::clampTableOffsets()
{
    inventoryClampOffset(&playerTableOffset, playerTable->data.inventory.length, visibleSlots);
    inventoryClampOffset(&bartererTableOffset, bartererTable->data.inventory.length, visibleSlots);
}

static InventoryItem* inventoryGetReversedSlot(Inventory* inventory, int index)
{
    if (inventory == nullptr || index < 0 || index >= inventory->length) {
        return nullptr;
    }

    return &(inventory->items[inventory->length - (index + 1)]);
}

InventoryItem* InventoryContainerPath::slot(int slotIndex) const
{
    if (slotIndex < 0) {
        return nullptr;
    }

    return inventoryGetReversedSlot(inventory_, offsets_[depth_] + slotIndex);
}

InventoryItem* BarterDialog::tableItem(bool player, int slotIndex)
{
    Object* table = tableOwner(player);
    int offset = player ? playerTableOffset : bartererTableOffset;
    return inventoryGetReversedSlot(&table->data.inventory, offset + slotIndex);
}

int NPCLootDialog::getSlotX(bool targetInventory, int slotIndex) const
{
    int scrollerX = targetInventory ? dialogLayout.rightScrollerX : dialogLayout.leftScrollerX;
    return scrollerX + slotIndex % dialogLayout.columns * INVENTORY_SLOT_WIDTH;
}

int NPCLootDialog::getSlotY(int slotIndex) const
{
    return dialogLayout.leftScrollerY + slotIndex / dialogLayout.columns * INVENTORY_SLOT_HEIGHT;
}

bool NPCLootDialog::mouseHitTestScroller(bool targetInventory) const
{
    int scrollerX = targetInventory ? dialogLayout.rightScrollerX : dialogLayout.leftScrollerX;
    int scrollerY = targetInventory ? dialogLayout.rightScrollerY : dialogLayout.leftScrollerY;
    return mouseHitTestInWindow(gInventoryWindow,
        scrollerX,
        scrollerY,
        scrollerX + dialogLayout.scrollerWidth,
        scrollerY + dialogLayout.scrollerHeight);
}

void NPCLootDialog::renderPaneWeight(unsigned char* windowBuffer, int pitch, bool targetPane, Object* object, int extraWeight)
{
    int loot_weight_indicator = settings.ui.loot_weight_indicator;

    bool showLabel = dialogLayout.columns > 1;
    bool showDetailed = loot_weight_indicator == 2 && showLabel;
    bool showSize = loot_weight_indicator == 3;
    bool showSimple = loot_weight_indicator == 1 || (loot_weight_indicator == 2 && !showLabel) || showSize;

    if (!showDetailed && !showSimple) {
        return;
    }

    int containerSizeThreshold = settings.ui.loot_container_size_indicator_threshold;

    // Wt.
    MessageListItem messageListItem;
    messageListItem.num = 30;

    if (showLabel) {
        if (!messageListGetItem(&gInventoryMessageList, &messageListItem)) {
            showSimple = true;
            showDetailed = false;
            showLabel = false;
        }
    }

    char formattedText[30];
    formattedText[0] = '\0';

    int oldFont = fontGetCurrent();
    fontSetCurrent(101);

    if (background.isLocked()) {
        int x = targetPane ? dialogLayout.rightScrollerX : dialogLayout.leftScrollerX;
        int y = (targetPane ? dialogLayout.rightScrollerY : dialogLayout.leftScrollerY) + dialogLayout.scrollerHeight + 2;
        blitBufferToBuffer(background.getData() + background.getWidth() * y + x,
            dialogLayout.scrollerWidth,
            fontGetLineHeight(),
            background.getWidth(),
            windowBuffer + pitch * y + x,
            pitch);
    }

    ColorWithFlags color = COLOR_GREEN | DRAW_TEXT_FLAG_NONE;
    int inventoryWeight = objectGetInventoryWeight(object);
    if (ProtoId(object).objectType() == OBJ_TYPE_CRITTER) {
        int currentWeight = inventoryWeight + extraWeight;
        int maxWeight = critterGetStat(object, STAT_CARRY_WEIGHT);
        int weightPercentage = maxWeight < 1 ? 0 : (int)std::ceil(currentWeight * 100 / (float)maxWeight);

        if (showSimple) {
            if (showLabel && !showSize) {
                snprintf(formattedText, sizeof(formattedText), "%s %d/%d", messageListItem.text, currentWeight, maxWeight);
            } else {
                snprintf(formattedText, sizeof(formattedText), "%d/%d", currentWeight, maxWeight);
            }
        } else if (showDetailed) {
            snprintf(formattedText, sizeof(formattedText), "%s %d/%d (%d%%)", messageListItem.text, currentWeight, maxWeight, weightPercentage);
        }

        if (currentWeight > maxWeight) {
            color = COLOR_RED | DRAW_TEXT_FLAG_NONE;
        }
    } else if (targetPane && ProtoId(object).objectType() == OBJ_TYPE_ITEM && itemGetType(object) == ITEM_TYPE_CONTAINER) {
        int currentSize = containerGetTotalSize(object);
        int maxSize = containerGetMaxSize(object);
        int sizePercentage = maxSize < 1 ? 0 : (int)std::ceil(currentSize * 100 / (float)maxSize);

        if (sizePercentage < containerSizeThreshold) {
            fontSetCurrent(oldFont);
            return;
        }

        if (showSize) {
            snprintf(formattedText, sizeof(formattedText), "%d/%d", currentSize, maxSize);
        } else if (showSimple) {
            snprintf(formattedText, sizeof(formattedText), "%d%%", sizePercentage);
        } else if (showDetailed) {
            snprintf(formattedText, sizeof(formattedText), "%s %d (%d%%)", messageListItem.text, inventoryWeight, sizePercentage);
        }
    } else {
        if (showLabel && !showSize) {
            snprintf(formattedText, sizeof(formattedText), "%s %d", messageListItem.text, inventoryWeight);
        } else {
            snprintf(formattedText, sizeof(formattedText), "%d", inventoryWeight);
        }
    }

    if (strlen(formattedText) > 0) {
        int x = targetPane ? dialogLayout.rightScrollerX : dialogLayout.leftScrollerX;
        int y = (targetPane ? dialogLayout.rightScrollerY : dialogLayout.leftScrollerY) + dialogLayout.scrollerHeight + 2;
        inventoryDrawCenteredText(windowBuffer, pitch, dialogLayout.scrollerWidth, x, y, formattedText, color);
    }

    fontSetCurrent(oldFont);
}

static void inventoryScrollerRedrawInventory(int offset, InventoryDialogBase* dialog)
{
    dialog->renderInventory(offset, -1);
}

static void inventoryScrollerRedrawTargetInventory(int offset, InventoryTargetScrollerDisplayContext* displayContext)
{
    displayContext->dialog->renderTargetInventory(offset, -1, displayContext->inventory);
}

static void inventoryScrollerRedrawBarterTables(int, BarterDialog* dialog)
{
    dialog->redrawTables();
}

template <typename Context>
void InventoryScroller<Context>::jumpTo(int offset) const
{
    assert(offsetPtr != nullptr);
    assert(redraw != nullptr);

    int maxOffset = inventoryComputeAlignedMaxOffset(totalItems, visibleSlots, step);
    int nextOffset = std::clamp(offset, 0, maxOffset);
    if (nextOffset == *offsetPtr) {
        return;
    }

    *offsetPtr = nextOffset;
    redraw(*offsetPtr, redrawContext);
    if (refreshWindow) {
        windowRefresh(gInventoryWindow);
    }
}

template <typename Context>
void InventoryScroller<Context>::scroll(int direction) const
{
    assert(offsetPtr != nullptr);
    assert(step > 0);
    assert(redraw != nullptr);

    jumpTo(*offsetPtr + direction * step);
}

template <typename Context>
void InventoryScroller<Context>::page(int direction) const
{
    assert(offsetPtr != nullptr);
    assert(visibleSlots > 0);
    assert(redraw != nullptr);

    jumpTo(*offsetPtr + direction * visibleSlots);
}

template <typename Context>
void InventoryScroller<Context>::handleInput(int keyCode, MouseButtonEvent mouseEvent) const
{
    if (keyUp != -1 && keyCode == keyUp) {
        scroll(-1);
    } else if (keyDown != -1 && keyCode == keyDown) {
        scroll(1);
    } else if (keyPageUp != -1 && keyCode == keyPageUp) {
        page(-1);
    } else if (keyPageDown != -1 && keyCode == keyPageDown) {
        page(1);
    } else if (keyHome != -1 && keyCode == keyHome) {
        jumpTo(0);
    } else if (keyEnd != -1 && keyCode == keyEnd) {
        jumpTo(totalItems - visibleSlots);
    }
    if ((mouseEvent & MouseButtonEvent::Wheel) == MouseButtonEvent::None) {
        return;
    }
    if (!mouseHitTestInWindow(gInventoryWindow, hitRect.left, hitRect.top, hitRect.right, hitRect.bottom)) {
        return;
    }

    int wheelX;
    int wheelY;
    mouseGetWheel(&wheelX, &wheelY);
    if (wheelY > 0) {
        scroll(-1);
    } else if (wheelY < 0) {
        scroll(1);
    }
}

static void inventoryUpdateScrollButtons(int upButton, int downButton, int offset, int totalItems, int visibleSlots, int step)
{
    int maxOffset = inventoryComputeAlignedMaxOffset(totalItems, visibleSlots, step);

    if (upButton != -1) {
        if (offset <= 0) {
            buttonDisable(upButton);
        } else {
            buttonEnable(upButton);
        }
    }

    if (downButton != -1) {
        if (offset >= maxOffset) {
            buttonDisable(downButton);
        } else {
            buttonEnable(downButton);
        }
    }
}

bool NPCLootDialog::hasPartySlots() const
{
    return false;
}

bool PartyMemberLootDialog::hasPartySlots() const
{
    Object* target = baseTarget();
    return layout().columns == 2
        && _gIsSteal
        && gTargetInventoryPath.depth() == 0
        && targetEquipped != nullptr
        && target != nullptr
        && gTargetInventoryPath.root() == target
        && ProtoId(target).objectType() == OBJ_TYPE_CRITTER
        && objectIsPartyMember(target);
}

static bool hasPartySlots()
{
    return gActiveLootDialog != nullptr && gActiveLootDialog->hasPartySlots();
}

void NPCLootDialog::resetTargetState()
{
    targetEquipped = nullptr;
    lootBaseTarget = nullptr;
}

Object** NPCLootDialog::getPartySlotItemPtr(InvenSlot)
{
    return nullptr;
}

Object** PartyMemberLootDialog::getPartySlotItemPtr(InvenSlot slot)
{
    if (!hasPartySlots()) {
        return nullptr;
    }

    switch (slot) {
    case InvenSlot::RightHand:
        return &(targetEquipped->rightHand);
    case InvenSlot::Armor:
        return &(targetEquipped->armor);
    default:
        assert(false);
        return nullptr;
    }
}

Object* PartyMemberLootDialog::getPartySlotItem(InvenSlot slot)
{
    Object** itemSlot = getPartySlotItemPtr(slot);
    return itemSlot != nullptr ? *itemSlot : nullptr;
}

Rect PartyMemberLootDialog::getPartySlotRect(InvenSlot slot) const
{
    Rect rect {};

    switch (slot) {
    case InvenSlot::RightHand:
        rect.left = layout().partySlotX;
        rect.top = layout().partyArmorSlotY + kPartySlotHeight;
        break;
    case InvenSlot::Armor:
        rect.left = layout().partySlotX;
        rect.top = layout().partyArmorSlotY;
        break;
    default:
        assert(false);
        return rect;
    }

    rect.bottom = rect.top + kPartySlotHeight - 1;
    rect.right = rect.left + kPartySlotWidth - 1;
    return rect;
}

void NPCLootDialog::renderPartySlots()
{
}

void PartyMemberLootDialog::renderPartySlots()
{
    if (!partySlotImage.isLocked()) {
        return;
    }

    unsigned char* windowBuffer = windowGetBuffer(gInventoryWindow);
    int pitch = layout().windowWidth;

    Rect armorRect = getPartySlotRect(InvenSlot::Armor);
    Rect weaponRect = getPartySlotRect(InvenSlot::RightHand);
    blitBufferToBuffer(partySlotImage.getData(),
        kPartySlotWidth,
        kPartySlotImageHeight,
        kPartySlotWidth,
        windowBuffer + pitch * armorRect.top + armorRect.left,
        pitch);

    Object* armor = getPartySlotItem(InvenSlot::Armor);
    if (armor != nullptr) {
        int itemX = armorRect.left + (kPartySlotWidth - INVENTORY_LARGE_SLOT_WIDTH) / 2;
        int itemY = armorRect.top + (kPartySlotHeight - INVENTORY_LARGE_SLOT_HEIGHT) / 2 + 3;
        artRender(itemGetInventoryFrmId(armor),
            windowBuffer + pitch * itemY + itemX,
            INVENTORY_LARGE_SLOT_WIDTH,
            INVENTORY_LARGE_SLOT_HEIGHT,
            pitch);
    }

    Object* weapon = getPartySlotItem(InvenSlot::RightHand);
    if (weapon != nullptr) {
        int itemX = weaponRect.left + (kPartySlotWidth - INVENTORY_LARGE_SLOT_WIDTH) / 2;
        int itemY = weaponRect.top + (kPartySlotHeight - INVENTORY_LARGE_SLOT_HEIGHT) / 2 - 3;
        artRender(itemGetInventoryFrmId(weapon),
            windowBuffer + pitch * itemY + itemX,
            INVENTORY_LARGE_SLOT_WIDTH,
            INVENTORY_LARGE_SLOT_HEIGHT,
            pitch);
    }
}

void NPCLootDialog::createPartySlotButtons()
{
}

void PartyMemberLootDialog::createPartySlotButtons()
{
    if (!hasPartySlots()) {
        return;
    }

    bool slotImageLoaded = partySlotImage.lock(OBJ_TYPE_INTERFACE, "partyslot.png");
    if (!slotImageLoaded) {
        return;
    }

    buttonCreateSlot(gInventoryWindow,
        layout().partySlotX,
        layout().partyArmorSlotY,
        kPartySlotWidth,
        kPartySlotHeight,
        PARTY_ARMOR_SLOT_KEY,
        inventoryItemSlotOnMouseEnter,
        inventoryItemSlotOnMouseExit);
    buttonCreateSlot(gInventoryWindow,
        layout().partySlotX,
        layout().partyArmorSlotY + kPartySlotHeight,
        kPartySlotWidth,
        kPartySlotHeight,
        PARTY_WEAPON_SLOT_KEY,
        inventoryItemSlotOnMouseEnter,
        inventoryItemSlotOnMouseExit);
}

FrmId NPCLootDialog::getTargetDisplayFrmId() const
{
    return FrmId(gTargetInventoryPath.current()->fid);
}

FrmId PartyMemberLootDialog::getTargetDisplayFrmId() const
{
    if (!hasPartySlots()) {
        return NPCLootDialog::getTargetDisplayFrmId();
    }

    WeaponAnimation weaponAnimationCode = WeaponAnimation::None;
    Object* rightHandItem = targetEquipped->rightHand;
    if (rightHandItem != nullptr && itemGetType(rightHandItem) == ITEM_TYPE_WEAPON) {
        weaponAnimationCode = weaponGetAnimationCode(rightHandItem);
    }

    return FrmId(lootBaseTarget, ANIM_STAND, weaponAnimationCode, ROTATION_NE);
}

void PlayerCharacterInventoryDialog::releaseInventoryArt()
{
    background.unlock();
}

void NPCLootDialog::releaseInventoryArt()
{
    background.unlock();
}

void PartyMemberLootDialog::releaseInventoryArt()
{
    NPCLootDialog::releaseInventoryArt();
    partySlotImage.unlock();
}

void NPCLootDialog::setLootTarget(Object* target)
{
    assert(target != nullptr);
    assert(hiddenBox != nullptr);

    if (lootBaseTarget != nullptr && lootBaseTarget != target) {
        if (targetEquipped != nullptr) {
            critterRestoreEquipped(lootBaseTarget, *targetEquipped);
        }
        itemMoveAll(hiddenBox, lootBaseTarget);
    }

    itemMoveAllHidden(target, hiddenBox);
    if (targetEquipped != nullptr) {
        *targetEquipped = critterStripEquipped(target);
        targetEquippedWeight = targetEquipped->weight;
    }

    lootBaseTarget = target;
    gTargetInventoryPath.reset(target);
    gInventoryWindowDudeRotationTimestamp = 0;
}

void NPCLootDialog::refreshAfterTargetChange()
{
    renderTargetInventory(0, -1, gTargetInventoryPath.inventory());
    renderInventory(gLeftInventoryPath.offset(), -1);
    renderPortraits(getTargetDisplayFrmId());
}

static int inventoryWrapIndex(int index, int count, int direction)
{
    assert(count > 0);
    return (index + direction + count) % count;
}

void InventoryPartyNavigator::select(Object* target)
{
    for (int index = 0; index < targets_.size(); index++) {
        if (targets_[index] == target) {
            index_ = index;
            break;
        }
    }
}

Object* InventoryPartyNavigator::cycle(int direction)
{
    assert(canCycle());
    index_ = inventoryWrapIndex(index_, targets_.size(), direction);
    return targets_[index_];
}

void NPCLootDialog::onContextMenuWeaponUnloaded()
{
}

void PartyMemberLootDialog::onContextMenuWeaponUnloaded()
{
    if (hasPartySlots()) {
        recalculatePartyEquippedWeight();
    }
}

void PartyMemberLootDialog::recalculatePartyEquippedWeight()
{
    assert(hasPartySlots());

    targetEquipped->weight = critterEquippedWeight(*targetEquipped);
    targetEquippedWeight = targetEquipped->weight;
}

void PartyMemberLootDialog::refreshPartyEquippedAfterAction()
{
    assert(hasPartySlots());

    *targetEquipped = critterStripEquipped(lootBaseTarget);
    targetEquippedWeight = targetEquipped->weight;
    gInventoryWindowDudeRotationTimestamp = 0;
}

int PartyMemberLootDialog::unequipPartyArmor(Object* critter)
{
    Object* armor = critterGetArmor(critter);
    if (armor == nullptr) {
        return -1;
    }

    if (!scriptHooks_InvenWield(critter, armor, InvenSlot::Armor, 0, 0)) {
        return -1;
    }

    armor->flags &= ~OBJECT_WORN;
    adjustCritterStatsOnArmorChange(critter, armor, nullptr);
    return 0;
}

bool PartyMemberLootDialog::tryUnequipPartyItem(InvenSlot slot)
{
    assert(hasPartySlots());

    Object* item = getPartySlotItem(slot);
    if (item == nullptr) {
        return false;
    }

    critterRestoreEquipped(lootBaseTarget, *targetEquipped);

    int rc = -1;
    if (slot == InvenSlot::RightHand) {
        rc = inventoryUnequipFunc(lootBaseTarget, HAND_RIGHT, false);
    } else if (slot == InvenSlot::Armor) {
        rc = unequipPartyArmor(lootBaseTarget);
    }

    if (rc == 0) {
        Object* unequippedItem = inventoryFindById(lootBaseTarget, item->id);
        if (unequippedItem != nullptr) {
            // fix stacking
            itemRemoveQuietly(lootBaseTarget, unequippedItem, 1);
            itemAdd(lootBaseTarget, unequippedItem, 1);
        }
    }

    refreshPartyEquippedAfterAction();
    return rc == 0;
}

bool NPCLootDialog::tryEquipPartyItem(Object*, bool)
{
    return false;
}

bool PartyMemberLootDialog::tryEquipPartyItem(Object* item, bool fromLeftPane)
{
    if (!hasPartySlots() || !partySlotImage.isLocked() || item == nullptr) {
        return false;
    }

    InvenSlot partySlot;
    if (itemGetType(item) == ITEM_TYPE_WEAPON) {
        partySlot = InvenSlot::RightHand;
    } else if (itemGetType(item) == ITEM_TYPE_ARMOR) {
        partySlot = InvenSlot::Armor;
    } else {
        return false;
    }

    Rect rect = getPartySlotRect(partySlot);
    if (!mouseHitTestInWindow(gInventoryWindow, rect.left, rect.top, rect.right + 1, rect.bottom + 1)) {
        return false;
    }

    if (partySlot == InvenSlot::RightHand) {
        if (!scriptHooks_CanUseWeapon(
                critterCanUseWeapon(lootBaseTarget, item, HIT_MODE_RIGHT_WEAPON_PRIMARY),
                lootBaseTarget,
                item,
                HIT_MODE_RIGHT_WEAPON_PRIMARY)) {
            displayMonitorAddMessage("I can't use that."); // TODO: translate
            return false;
        }
    } else if (partySlot == InvenSlot::Armor && !partyMemberProtoIdCanEquipArmor(lootBaseTarget)) {
        displayMonitorAddMessage("I can't use that."); // TODO: translate
        return false;
    }

    critterRestoreEquipped(lootBaseTarget, *targetEquipped);

    // move from player -> party member
    if (fromLeftPane && itemMove(_inven_dude, lootBaseTarget, item, 1) != 0) {
        refreshPartyEquippedAfterAction();
        return false;
    }

    // equip from target's inventory
    int rc = inventoryEquipFunc(lootBaseTarget, item, HAND_RIGHT, false);
    if (rc != 0 && fromLeftPane) {
        itemMove(lootBaseTarget, _inven_dude, item, 1);
    }

    refreshPartyEquippedAfterAction();
    return rc == 0;
}

bool NPCLootDialog::tryReloadPartyWeapon(Object*, int, int)
{
    return false;
}

bool PartyMemberLootDialog::tryReloadPartyWeapon(Object* ammo, int quantity, int slotIndex)
{
    if (!hasPartySlots() || !partySlotImage.isLocked() || !critterIsActive(lootBaseTarget) || ammo == nullptr || itemGetType(ammo) != ITEM_TYPE_AMMO) {
        return false;
    }

    Object* weapon = getPartySlotItem(InvenSlot::RightHand);
    if (weapon == nullptr) {
        return false;
    }

    Rect rect = getPartySlotRect(InvenSlot::RightHand);
    if (!mouseHitTestInWindow(gInventoryWindow, rect.left, rect.top, rect.right + 1, rect.bottom + 1)) {
        return false;
    }

    int keyCode = 2000 + slotIndex;
    InventoryAmmoMoveResult result = _drop_ammo_into_weapon(lootBaseTarget, weapon, ammo, nullptr, quantity, keyCode);
    recalculatePartyEquippedWeight();
    return result == INVENTORY_AMMO_MOVE_RESULT_SUCCESS;
}

bool PartyMemberLootDialog::tryMovePartyItemToLeftPane(InvenSlot slot, Object* item)
{
    if (!hasPartySlots() || item == nullptr) {
        return false;
    }

    if (!tryUnequipPartyItem(slot)) {
        return false;
    }

    Object* movedItem = inventoryFindById(lootBaseTarget, item->id);
    if (movedItem == nullptr) {
        return false;
    }

    if (itemMove(lootBaseTarget, _inven_dude, movedItem, 1) == 0) {
        return true;
    }

    inventoryDisplayMessage(25); // You cannot pick that up. You are at your maximum weight capacity.
    return false;
}

void NPCLootDialog::handleSpecialSlotClick(int)
{
}

void PartyMemberLootDialog::handleSpecialSlotClick(int keyCode)
{
    if ((keyCode != PARTY_WEAPON_SLOT_KEY && keyCode != PARTY_ARMOR_SLOT_KEY) || !hasPartySlots()) {
        return;
    }

    if (gInventoryCursor == INVENTORY_WINDOW_CURSOR_ARROW) {
        openContextMenu(keyCode, INVENTORY_WINDOW_TYPE_LOOT);
    } else {
        handlePartySlotPickup(keyCode == PARTY_WEAPON_SLOT_KEY ? InvenSlot::RightHand : InvenSlot::Armor);
    }
}

void PartyMemberLootDialog::handlePartySlotPickup(InvenSlot slot)
{
    Object* item = getPartySlotItem(slot);
    if (item == nullptr) {
        return;
    }

    Rect rect = getPartySlotRect(slot);
    unsigned char* windowBuffer = windowGetBuffer(gInventoryWindow);
    assert(partySlotImage.isLocked());
    int sourceY = slot == InvenSlot::RightHand ? kPartySlotHeight : 0;
    blitBufferToBuffer(partySlotImage.getData() + kPartySlotWidth * sourceY,
        kPartySlotWidth,
        kPartySlotHeight,
        kPartySlotWidth,
        windowBuffer + layout().windowWidth * rect.top + rect.left,
        layout().windowWidth);
    windowRefreshRect(gInventoryWindow, &rect);

    bool immediate = dragItem(item);

    if (!immediate && mouseHitTestScroller(false)) {
        tryMovePartyItemToLeftPane(slot, item);
    } else if (immediate || mouseHitTestScroller(true)) {
        tryUnequipPartyItem(slot);
    }

    renderPanes();
    renderPortraits(getTargetDisplayFrmId());
    windowRefresh(gInventoryWindow);
    inventorySetCursor(INVENTORY_WINDOW_CURSOR_HAND);
}

static int inventoryComputeAlignedMaxOffset(int length, int visibleSlots, int scrollStep)
{
    int maxOffset = length - visibleSlots;
    if (maxOffset <= 0) {
        return 0;
    }

    return (maxOffset + scrollStep - 1) / scrollStep * scrollStep;
}

// 0x46E724
void inventoryResetDude()
{
    _inven_dude = gDude;
    inventoryProtoId = CritterProtoTypeId::Dude;
}

int inventoryGetInvenApCost()
{
    int quickPockets = 0;
    if (gDude != nullptr) {
        quickPockets = perkGetRank(gDude, PERK_QUICK_POCKETS);
    }

    return std::max(inventoryApCost - quickPocketsApCostReduction * quickPockets, 0);
}

void inventorySetInvenApCost(int cost)
{
    inventoryApCost = std::max(cost, 0);
}

void inventoryResetInvenApCost()
{
    configGetInt(&gContentConfig, CONTENT_CONFIG_COMBAT_SECTION, "inventory_ap_cost", &inventoryDefaultApCost, kDefaultInventoryApCost);
    configGetInt(&gContentConfig, CONTENT_CONFIG_COMBAT_SECTION, "quick_pockets_ap_cost_reduction", &quickPocketsApCostReduction, kDefaultQuickPocketsApCostReduction);

    inventoryApCost = inventoryDefaultApCost;
}

// inven_set_dude
void inventorySetDude(Object* obj, const ProtoId& protoId)
{
    _inven_dude = obj;
    inventoryProtoId = protoId;
}

// TODO(CE): move to more generic location
FrmId inventoryComputeCritterFrmId(Object* critter, const ProtoId& baseProtoId, Object* rightHandItem, Object* leftHandItem, Object* armor, Hand activeHand, AnimationType anim, Rotation rotation)
{
    if (FrmId(critter).objectType() != OBJ_TYPE_CRITTER) {
        return FrmId(critter);
    }

    Proto* proto = nullptr;

    CritterFrameId inventoryFrameId = _art_vault_guy_num;
    if (protoGetProto(baseProtoId, &proto) != -1) {
        inventoryFrameId = FrmId(proto).frameId<CritterFrameId>();
    }

    if (armor != nullptr) {
        if (protoGetProto(armor, &proto) != -1 && proto != nullptr) {
            if (critterGetStat(critter, STAT_GENDER) == GENDER_FEMALE) {
                inventoryFrameId = FrmId(proto->item.data.armor.femaleFid).frameId<CritterFrameId>();
            } else {
                inventoryFrameId = FrmId(proto->item.data.armor.maleFid).frameId<CritterFrameId>();
            }

            if (inventoryFrameId == CritterFrameId::Invalid) {
                inventoryFrameId = _art_vault_guy_num;
            }
        }
    }

    WeaponAnimation animationCode = WeaponAnimation::None;
    Object* itemInHand = activeHand == HAND_RIGHT ? rightHandItem : leftHandItem;
    if (itemInHand != nullptr) {
        if (protoGetProto(itemInHand, &proto) != -1
            && proto != nullptr
            && proto->item.type == ITEM_TYPE_WEAPON) {
            animationCode = proto->item.data.weapon.animationCode;
        }
    }

    return CritterFrmId(inventoryFrameId, anim, animationCode, rotation);
}

// inventory_msg_init
// 0x46E73C
static int inventoryMessageListInit()
{
    char path[COMPAT_MAX_PATH];

    if (!messageListInit(&gInventoryMessageList))
        return -1;

    snprintf(path, sizeof(path), "%s%s", gGameMsgPath, "inventry.msg");
    if (!messageListLoad(&gInventoryMessageList, path))
        return -1;

    messageListRepositorySetStandardMessageList(STANDARD_MESSAGE_LIST_INVENTORY, &gInventoryMessageList);
    return 0;
}

static void inventoryDisplayMessage(int num)
{
    MessageListItem messageListItem;
    messageListItem.num = num;
    if (messageListGetItem(&gInventoryMessageList, &messageListItem)) {
        displayMonitorAddMessage(messageListItem.text);
    }
}

// inventory_msg_free
// 0x46E7A0
static int inventoryMessageListFree()
{
    messageListRepositorySetStandardMessageList(STANDARD_MESSAGE_LIST_INVENTORY, nullptr);
    messageListFree(&gInventoryMessageList);
    return 0;
}

void InventoryDialogBase::run()
{
    ScopedActiveDialog<InventoryDialogBase> activeDialog(gActiveInventoryDialog, *this);
    if (!open()) {
        return;
    }

    ScopedGameMode gm(gameMode);
    runFrames();
    close();
}

void InventoryDialogBase::runFrames()
{
    for (;;) {
        sharedFpsLimiter.mark();

        if (!handleFrame()) {
            break;
        }

        renderPresent();
        sharedFpsLimiter.throttle();
    }
}

// 0x46E7B0
void inventoryOpen()
{
    PlayerCharacterInventoryDialog dialog;
    dialog.run();
}

void PlayerCharacterInventoryDialog::run()
{
    ScopedActiveDialog<PlayerCharacterInventoryDialog> activeDialog(gActiveCharacterInventoryDialog, *this);
    InventoryDialogBase::run();
}

bool PlayerCharacterInventoryDialog::handleFrame()
{
    int keyCode = inputGetInput();
    MouseButtonEvent mouseEvent = mouseGetEvent();
    return handleInput(keyCode, mouseEvent);
}

bool PlayerCharacterInventoryDialog::open()
{
    if (isInCombat()) {
        if (_combat_whose_turn() != _inven_dude) {
            return false;
        }
    }

    if (inventoryCommonInit(uiWasDisabled) == -1) {
        return false;
    }

    if (isInCombat()) {
        if (_inven_dude == gDude) {
            int actionPointsRequired = inventoryGetInvenApCost();
            if (actionPointsRequired > 0 && actionPointsRequired > gDude->data.critter.combat.ap) {
                inventoryDisplayMessage(19); // You don't have enough action points to use inventory.

                // NOTE: Uninline.
                inventoryCommonFree(uiWasDisabled);

                return false;
            }

            if (actionPointsRequired > 0) {
                if (actionPointsRequired > gDude->data.critter.combat.ap) {
                    gDude->data.critter.combat.ap = 0;
                } else {
                    gDude->data.critter.combat.ap -= actionPointsRequired;
                }
                interfaceRenderActionPoints(gDude->data.critter.combat.ap, _combat_free_move);
            }
        }
    }

    oldArmor = critterGetArmor(_inven_dude);
    setupInventory();
    reg_anim_clear(_inven_dude);
    renderSummary();
    renderInventory(gLeftInventoryPath.offset(), -1);
    inventorySetCursor(INVENTORY_WINDOW_CURSOR_HAND);
    return true;
}

void PlayerCharacterInventoryDialog::close()
{
    _inven_dude = gLeftInventoryPath.root();
    _adjust_fid();

    if (_inven_dude == gDude) {
        Rect rect;
        objectSetFrmId(_inven_dude, gInventoryWindowDudeFrmId, &rect);
        tileWindowRefreshRect(&rect, _inven_dude->elevation);
    }

    Object* newArmor = critterGetArmor(_inven_dude);
    if (_inven_dude == gDude) {
        if (oldArmor != newArmor) {
            interfaceRenderArmorClass(true);
        }
    }

    exitInventory();

    // NOTE: Uninline.
    inventoryCommonFree(uiWasDisabled);

    if (_inven_dude == gDude) {
        interfaceUpdateItems(false, INTERFACE_ITEM_ACTION_DEFAULT, INTERFACE_ITEM_ACTION_DEFAULT);
    }
}

bool PlayerCharacterInventoryDialog::handleInput(int keyCode, MouseButtonEvent mouseEvent)
{
    Rect normalRect = { dialogLayout.scrollerX, dialogLayout.scrollerY, dialogLayout.scrollerX + dialogLayout.scrollerWidth, dialogLayout.scrollerY + dialogLayout.scrollerHeight };
    InventoryScroller<InventoryDialogBase> normalScroller {
        normalRect,
        &(gLeftInventoryPath.offset()),
        dialogLayout.columns,
        dialogLayout.visibleSlots,
        gLeftInventoryPath.inventory()->length,
        KEY_ARROW_UP,
        KEY_ARROW_DOWN,
        KEY_PAGE_UP,
        KEY_PAGE_DOWN,
        KEY_HOME,
        KEY_END,
        inventoryScrollerRedrawInventory,
        this,
        false,
    };

    // SFALL: Close with 'I'.
    if (keyCode == KEY_ESCAPE || keyCode == KEY_UPPERCASE_I || keyCode == KEY_LOWERCASE_I) {
        return false;
    }

    if (_game_user_wants_to_quit != GAME_QUIT_REQUEST_NONE) {
        return false;
    }

    renderPortraits();

    if (gameGetState() == GameState::DialogRequested) {
        return false;
    }

    if (keyCode == KEY_CTRL_Q || keyCode == KEY_CTRL_X) {
        showQuitConfirmationDialog();
    } else if (keyCode == 2500) {
        exitContainer(keyCode);
    } else {
        normalScroller.handleInput(keyCode, mouseEvent);

        if ((mouseEvent & MouseButtonEvent::RightButtonDown) != MouseButtonEvent::None) {
            if (gInventoryCursor == INVENTORY_WINDOW_CURSOR_HAND) {
                inventorySetCursor(INVENTORY_WINDOW_CURSOR_ARROW);
            } else if (gInventoryCursor == INVENTORY_WINDOW_CURSOR_ARROW) {
                inventorySetCursor(INVENTORY_WINDOW_CURSOR_HAND);
                renderSummary();
                windowRefresh(gInventoryWindow);
            }
        } else if ((mouseEvent & MouseButtonEvent::LeftButtonDown) != MouseButtonEvent::None) {
            if ((keyCode >= 1000 && keyCode < 1000 + dialogLayout.visibleSlots) || keyCode == INVENTORY_HAND_RIGHT_KEY || keyCode == INVENTORY_HAND_LEFT_KEY || keyCode == INVENTORY_ARMOR_KEY) {
                if (gInventoryCursor == INVENTORY_WINDOW_CURSOR_ARROW) {
                    openContextMenu(keyCode, INVENTORY_WINDOW_TYPE_NORMAL);
                } else {
                    pickup(keyCode, gLeftInventoryPath.offset());
                }
            }
        }
    }

    return true;
}

void PlayerCharacterInventoryDialog::createItemButtons()
{
    createSlotButtons(1000, dialogLayout.scrollerX, dialogLayout.scrollerY, dialogLayout.columns);
    createEquipmentButtons();
}

void UseItemOnNPCDialog::createItemButtons()
{
    for (int index = 0; index < visibleSlots; index++) {
        buttonCreateSlot(gInventoryWindow,
            INVENTORY_SCROLLER_X,
            INVENTORY_SLOT_HEIGHT * (visibleSlots - index - 1) + INVENTORY_SCROLLER_Y,
            INVENTORY_SLOT_WIDTH, INVENTORY_SLOT_HEIGHT,
            999 + visibleSlots - index,
            inventoryItemSlotOnMouseEnter, inventoryItemSlotOnMouseExit);
    }
}

void NPCLootDialog::createItemButtons()
{
    createSlotButtons(1000, dialogLayout.leftScrollerX, dialogLayout.leftScrollerY, dialogLayout.columns);
    createSlotButtons(2000, dialogLayout.rightScrollerX, dialogLayout.rightScrollerY, dialogLayout.columns);
}

std::pair<int, int> InventoryDialogBase::doneButtonPosition() const
{
    return { -1, -1 };
}

std::pair<int, int> PlayerCharacterInventoryDialog::doneButtonPosition() const
{
    return { dialogLayout.doneButtonX, 329 };
}

std::pair<int, int> UseItemOnNPCDialog::doneButtonPosition() const
{
    return { 233, 328 };
}

std::pair<int, int> NPCLootDialog::doneButtonPosition() const
{
    return { dialogLayout.doneButtonX, 331 };
}

int InventoryDialogBase::createStandardScrollButton(int x, int keyCode, bool up)
{
    int button = buttonCreateActionWithFrm(gInventoryWindow,
        x, up ? 39 : 62, keyCode, -1,
        up ? InterfaceFrameId::InventoryButtonOutUp : InterfaceFrameId::InventoryButtonOutDown,
        up ? InterfaceFrameId::InventoryButtonInUp : InterfaceFrameId::InventoryButtonInDown);
    if (button != -1) {
        auto disabledFrm = up ? InterfaceFrameId::InventoryButtonUpDisabled : InterfaceFrameId::InventoryButtonDownDisabled;
        buttonSetDisabledFrm(button, disabledFrm, disabledFrm, disabledFrm);
        buttonDisable(button);
    }
    return button;
}

void InventoryDialogBase::createSinglePaneScrollAndBodyButtons(int scrollX, int bodyX)
{
    inventoryScrollUpButton = createStandardScrollButton(scrollX, KEY_ARROW_UP, true);
    inventoryScrollDownButton = createStandardScrollButton(scrollX, KEY_ARROW_DOWN, false);
    buttonCreateAction(gInventoryWindow, bodyX, INVENTORY_PC_BODY_VIEW_Y,
        INVENTORY_BODY_VIEW_WIDTH, INVENTORY_BODY_VIEW_HEIGHT, 2500);
}

void PlayerCharacterInventoryDialog::createScrollAndBodyButtons()
{
    createSinglePaneScrollAndBodyButtons(dialogLayout.scrollButtonX, dialogLayout.bodyViewX);
}

void UseItemOnNPCDialog::createScrollAndBodyButtons()
{
    createSinglePaneScrollAndBodyButtons(128, INVENTORY_PC_BODY_VIEW_X);
}

void NPCLootDialog::createScrollAndBodyButtons()
{
    inventoryScrollUpButton = createStandardScrollButton(dialogLayout.leftScrollButtonX, KEY_ARROW_UP, true);
    targetScrollUpButton = createStandardScrollButton(dialogLayout.rightScrollButtonX, KEY_CTRL_ARROW_UP, true);
    inventoryScrollDownButton = createStandardScrollButton(dialogLayout.leftScrollButtonX, KEY_ARROW_DOWN, false);
    buttonCreateAction(gInventoryWindow, dialogLayout.leftBodyViewX, INVENTORY_LOOT_LEFT_BODY_VIEW_Y,
        INVENTORY_BODY_VIEW_WIDTH, INVENTORY_BODY_VIEW_HEIGHT, 2500);
    targetScrollDownButton = createStandardScrollButton(dialogLayout.rightScrollButtonX, KEY_CTRL_ARROW_DOWN, false);
    buttonCreateAction(gInventoryWindow, dialogLayout.rightBodyViewX, INVENTORY_LOOT_RIGHT_BODY_VIEW_Y,
        INVENTORY_BODY_VIEW_WIDTH, INVENTORY_BODY_VIEW_HEIGHT, 2501);
}

void InventoryDialogBase::createAdditionalButtons()
{
}

void NPCLootDialog::createAdditionalButtons()
{
    if (!_gIsSteal) {
        buttonCreateActionWithFrm(gInventoryWindow,
            dialogLayout.takeAllButtonX, 204, 2502, -1,
            InterfaceFrameId::InventoryLootAllUp, InterfaceFrameId::InventoryLootAllDown);
    }
}

void PlayerCharacterInventoryDialog::createEquipmentButtons()
{
    buttonCreateSlot(gInventoryWindow, dialogLayout.rightHandSlotX, INVENTORY_RIGHT_HAND_SLOT_Y,
        INVENTORY_LARGE_SLOT_WIDTH, INVENTORY_LARGE_SLOT_HEIGHT, INVENTORY_HAND_RIGHT_KEY,
        inventoryItemSlotOnMouseEnter, inventoryItemSlotOnMouseExit);
    buttonCreateSlot(gInventoryWindow, dialogLayout.leftHandSlotX, INVENTORY_LEFT_HAND_SLOT_Y,
        INVENTORY_LARGE_SLOT_WIDTH, INVENTORY_LARGE_SLOT_HEIGHT, INVENTORY_HAND_LEFT_KEY,
        inventoryItemSlotOnMouseEnter, inventoryItemSlotOnMouseExit);
    buttonCreateSlot(gInventoryWindow, dialogLayout.armorSlotX, INVENTORY_ARMOR_SLOT_Y,
        INVENTORY_LARGE_SLOT_WIDTH, INVENTORY_LARGE_SLOT_HEIGHT, INVENTORY_ARMOR_KEY,
        inventoryItemSlotOnMouseEnter, inventoryItemSlotOnMouseExit);
}

void InventoryDialogBase::createStandardWindow(InventoryWindowType inventoryWindowType, bool centerAtVanillaWidth)
{
    const InventoryWindowDescription* windowDescription = &(gInventoryWindowDescriptions[inventoryWindowType]);
    auto [windowWidth, windowHeight] = windowSize();

    // Maintain original position in original resolution, otherwise center it.
    bool preserveVanillaX = screenGetWidth() == 640
        && windowWidth == windowDescription->width
        && !centerAtVanillaWidth;
    bool preserveVanillaY = screenGetHeight() == 480;
    int inventoryWindowX = preserveVanillaX
        ? INVENTORY_WINDOW_X
        : (screenGetWidth() - windowWidth) / 2;
    int inventoryWindowY = preserveVanillaY
        ? INVENTORY_WINDOW_Y
        : inventoryGetCenteredWindowY(windowHeight);
    gInventoryWindow = windowCreate(
        inventoryWindowX, inventoryWindowY, windowWidth, windowHeight,
        static_cast<ColorWithFlags>(257), WINDOW_MODAL | WINDOW_MOVE_ON_TOP);
    windowMaxX = windowWidth + inventoryWindowX;
    windowMaxY = windowHeight + inventoryWindowY;

    Buffer2D destBuf { windowGetBuffer(gInventoryWindow), windowWidth, windowHeight };
    drawWindowBackground(destBuf, windowDescription->frmId);
    gInventoryPrintItemDescriptionHandler = displayMonitorAddMessage;
}

void PlayerCharacterInventoryDialog::createWindow()
{
    createStandardWindow(INVENTORY_WINDOW_TYPE_NORMAL, false);
}

std::pair<int, int> PlayerCharacterInventoryDialog::windowSize() const
{
    return { dialogLayout.windowWidth, dialogLayout.windowHeight };
}

void UseItemOnNPCDialog::createWindow()
{
    createStandardWindow(INVENTORY_WINDOW_TYPE_USE_ITEM_ON, false);
}

std::pair<int, int> UseItemOnNPCDialog::windowSize() const
{
    const InventoryWindowDescription& description = gInventoryWindowDescriptions[INVENTORY_WINDOW_TYPE_USE_ITEM_ON];
    return { description.width, description.height };
}

void NPCLootDialog::createWindow()
{
    createStandardWindow(INVENTORY_WINDOW_TYPE_LOOT, true);
}

std::pair<int, int> NPCLootDialog::windowSize() const
{
    return { dialogLayout.windowWidth, dialogLayout.windowHeight };
}

std::pair<int, int> BarterDialog::windowSize() const
{
    // Context menus use the nominal height even when the barter window is expanded.
    const InventoryWindowDescription& description = gInventoryWindowDescriptions[INVENTORY_WINDOW_TYPE_TRADE];
    return { description.width, description.height };
}

void BarterDialog::createWindow()
{
    if (win == -1) {
        exit(1);
    }

    int extraSlots = gameDialogIsBarterWindowExpanded() ? kExpandedBarterExtraSlots : 0;
    visibleSlots = kTradeSlotCount + extraSlots;

    int tradeWindowHeight = INVENTORY_TRADE_WINDOW_HEIGHT + extraSlots * INVENTORY_SLOT_HEIGHT;

    // Trade inventory window is a part of game dialog, which is 640x480.
    Rect bgWindowRect;
    windowGetRect(win, &bgWindowRect);
    int tradeWindowX = bgWindowRect.left + INVENTORY_TRADE_WINDOW_X;
    int tradeWindowY = bgWindowRect.top + INVENTORY_TRADE_WINDOW_Y;
    gInventoryWindow = windowCreate(tradeWindowX, tradeWindowY, INVENTORY_TRADE_WINDOW_WIDTH, tradeWindowHeight, static_cast<ColorWithFlags>(257), WINDOW_NONE);
    windowMaxX = tradeWindowX + INVENTORY_TRADE_WINDOW_WIDTH;
    windowMaxY = tradeWindowY + tradeWindowHeight;

    Buffer2D dest { windowGetBuffer(gInventoryWindow), INVENTORY_TRADE_WINDOW_WIDTH, tradeWindowHeight };
    ConstBuffer2D src { windowGetBuffer(win), INVENTORY_TRADE_BACKGROUND_WINDOW_WIDTH, windowGetHeight(win) };
    blitBuffer2D(src, INVENTORY_TRADE_WINDOW_X, 0, INVENTORY_TRADE_WINDOW_WIDTH, tradeWindowHeight, dest);

    gInventoryPrintItemDescriptionHandler = gameDialogRenderSupplementaryMessage;
}

void BarterDialog::createItemButtons()
{
    int y1 = INVENTORY_TRADE_SCROLLER_Y;
    int y2 = INVENTORY_TRADE_INNER_SCROLLER_Y;

    for (int index = 0; index < visibleSlots; index++) {
        buttonCreateSlot(gInventoryWindow, INVENTORY_TRADE_LEFT_SCROLLER_X, y1,
            INVENTORY_SLOT_WIDTH, INVENTORY_SLOT_HEIGHT, 1000 + index,
            inventoryItemSlotOnMouseEnter, inventoryItemSlotOnMouseExit);
        buttonCreateSlot(gInventoryWindow, INVENTORY_TRADE_RIGHT_SCROLLER_X, y1,
            INVENTORY_SLOT_WIDTH, INVENTORY_SLOT_HEIGHT, 2000 + index,
            inventoryItemSlotOnMouseEnter, inventoryItemSlotOnMouseExit);
        buttonCreateSlot(gInventoryWindow, INVENTORY_TRADE_INNER_LEFT_SCROLLER_X, y2,
            INVENTORY_SLOT_WIDTH, INVENTORY_SLOT_HEIGHT, 2300 + index,
            inventoryItemSlotOnMouseEnter, inventoryItemSlotOnMouseExit);
        buttonCreateSlot(gInventoryWindow, INVENTORY_TRADE_INNER_RIGHT_SCROLLER_X, y2,
            INVENTORY_SLOT_WIDTH, INVENTORY_SLOT_HEIGHT, 2400 + index,
            inventoryItemSlotOnMouseEnter, inventoryItemSlotOnMouseExit);
        y1 += INVENTORY_SLOT_HEIGHT;
        y2 += INVENTORY_SLOT_HEIGHT;
    }
}

void BarterDialog::createScrollAndBodyButtons()
{
    inventoryScrollUpButton = buttonCreateActionWithFrm(gInventoryWindow,
        109, 56, KEY_ARROW_UP, -1,
        InterfaceFrameId::DialogUpButtonUp, InterfaceFrameId::DialogUpButtonDown);
    if (inventoryScrollUpButton != -1) {
        buttonSetDisabledFrm(inventoryScrollUpButton, "di_upds.png", "di_upds.png", "di_upds.png");
    }

    targetScrollUpButton = buttonCreateActionWithFrm(gInventoryWindow,
        342, 56, KEY_CTRL_ARROW_UP, -1,
        InterfaceFrameId::DialogUpButtonUp, InterfaceFrameId::DialogUpButtonDown);
    if (targetScrollUpButton != -1) {
        buttonSetDisabledFrm(targetScrollUpButton, "di_upds.png", "di_upds.png", "di_upds.png");
    }

    inventoryScrollDownButton = buttonCreateActionWithFrm(gInventoryWindow,
        109, 82, KEY_ARROW_DOWN, -1,
        InterfaceFrameId::DialogDownButtonUp, InterfaceFrameId::DialogDownButtonDown);
    if (inventoryScrollDownButton != -1) {
        buttonSetDisabledFrm(inventoryScrollDownButton, "di_dnds.png", "di_dnds.png", "di_dnds.png");
    }

    targetScrollDownButton = buttonCreateActionWithFrm(gInventoryWindow,
        342, 82, KEY_CTRL_ARROW_DOWN, -1,
        InterfaceFrameId::DialogDownButtonUp, InterfaceFrameId::DialogDownButtonDown);
    if (targetScrollDownButton != -1) {
        buttonSetDisabledFrm(targetScrollDownButton, "di_dnds.png", "di_dnds.png", "di_dnds.png");
    }

    buttonCreateAction(win,
        INVENTORY_BARTER_LEFT_BODY_VIEW_X, INVENTORY_BARTER_LEFT_BODY_VIEW_Y, INVENTORY_BODY_VIEW_WIDTH, INVENTORY_BODY_VIEW_HEIGHT, 2500);
    buttonCreateAction(win,
        560, 25, INVENTORY_BODY_VIEW_WIDTH, INVENTORY_BODY_VIEW_HEIGHT, 2501);
}

void BarterDialog::createAdditionalButtons()
{
    playerTableScrollUpButton = buttonCreateActionWithFrm(gInventoryWindow,
        128, 113, KEY_PAGE_UP, -1,
        InterfaceFrameId::InventoryButtonOutUp, InterfaceFrameId::InventoryButtonInUp);
    if (playerTableScrollUpButton != -1) {
        buttonSetDisabledFrm(playerTableScrollUpButton,
            InterfaceFrameId::InventoryButtonUpDisabled,
            InterfaceFrameId::InventoryButtonUpDisabled,
            InterfaceFrameId::InventoryButtonUpDisabled);
    }

    playerTableScrollDownButton = buttonCreateActionWithFrm(gInventoryWindow,
        128, 136, KEY_PAGE_DOWN, -1,
        InterfaceFrameId::InventoryButtonOutDown, InterfaceFrameId::InventoryButtonInDown);
    if (playerTableScrollDownButton != -1) {
        buttonSetDisabledFrm(playerTableScrollDownButton,
            InterfaceFrameId::InventoryButtonDownDisabled,
            InterfaceFrameId::InventoryButtonDownDisabled,
            InterfaceFrameId::InventoryButtonDownDisabled);
    }

    bartererTableScrollUpButton = buttonCreateActionWithFrm(gInventoryWindow,
        333, 113, KEY_CTRL_PAGE_UP, -1,
        InterfaceFrameId::InventoryButtonOutUp, InterfaceFrameId::InventoryButtonInUp);
    if (bartererTableScrollUpButton != -1) {
        buttonSetDisabledFrm(bartererTableScrollUpButton,
            InterfaceFrameId::InventoryButtonUpDisabled,
            InterfaceFrameId::InventoryButtonUpDisabled,
            InterfaceFrameId::InventoryButtonUpDisabled);
    }

    bartererTableScrollDownButton = buttonCreateActionWithFrm(gInventoryWindow,
        333, 136, KEY_CTRL_PAGE_DOWN, -1,
        InterfaceFrameId::InventoryButtonOutDown, InterfaceFrameId::InventoryButtonInDown);
    if (bartererTableScrollDownButton != -1) {
        buttonSetDisabledFrm(bartererTableScrollDownButton,
            InterfaceFrameId::InventoryButtonDownDisabled,
            InterfaceFrameId::InventoryButtonDownDisabled,
            InterfaceFrameId::InventoryButtonDownDisabled);
    }
}

void InventoryDialogBase::resetScrollButtons()
{
    inventoryScrollUpButton = -1;
    inventoryScrollDownButton = -1;
}

void TwoPaneInventoryDialog::resetScrollButtons()
{
    InventoryDialogBase::resetScrollButtons();
    targetScrollUpButton = -1;
    targetScrollDownButton = -1;
}

// 0x46EC90
void InventoryDialogBase::setupInventory()
{
    droppedExplosive = false;
    droppedExplosiveOwner = nullptr;
    visibleSlots = 6;
    gLeftInventoryPath.reset(_inven_dude);
    resetScrollButtons();
    updateLayout();
    createWindow();
    createItemButtons();

    std::pair<int, int> doneButtonXY = doneButtonPosition();
    if (doneButtonXY.first != -1) {
        buttonCreateActionWithFrm(gInventoryWindow,
            doneButtonXY.first, doneButtonXY.second,
            -1, KEY_ESCAPE,
            InterfaceFrameId::LittleRedButtonUp,
            InterfaceFrameId::LittleRedButtonDown);
    }

    createScrollAndBodyButtons();
    createAdditionalButtons();
    gInventoryRightHandItem = nullptr;
    gInventoryArmor = nullptr;
    gInventoryLeftHandItem = nullptr;
    inventoryNotifySetup();
    stripEquippedItems();

    _adjust_fid();

    isoWasEnabled = isoDisable();

    _gmouse_disable(0);
    touch_set_touchscreen_mode(true);
    touch_set_pan_mode(true);
}

static CritterEquipped inventoryFindEquippedItems(const Inventory& inventory)
{
    CritterEquipped equipped;
    for (int index = 0; index < inventory.length; index++) {
        Object* item = inventory.items[index].item;
        if ((item->flags & OBJECT_IN_LEFT_HAND) != OBJECT_NONE) {
            if ((item->flags & OBJECT_IN_RIGHT_HAND) != OBJECT_NONE) {
                equipped.rightHand = item;
            }
            equipped.leftHand = item;
        } else if ((item->flags & OBJECT_IN_RIGHT_HAND) != OBJECT_NONE) {
            equipped.rightHand = item;
        } else if ((item->flags & OBJECT_WORN) != OBJECT_NONE) {
            equipped.armor = item;
        }
    }
    return equipped;
}

void InventoryDialogBase::stripEquippedItems()
{
    CritterEquipped equipped = inventoryFindEquippedItems(*gLeftInventoryPath.inventory());
    gInventoryLeftHandItem = equipped.leftHand;
    gInventoryRightHandItem = equipped.rightHand;
    gInventoryArmor = equipped.armor;

    if (gInventoryLeftHandItem != nullptr) {
        itemRemoveWithReason(_inven_dude, gInventoryLeftHandItem, 1, RemoveInventoryObjectHookReason::LeftHandEquipped);
    }

    if (gInventoryRightHandItem != nullptr && gInventoryRightHandItem != gInventoryLeftHandItem) {
        itemRemoveWithReason(_inven_dude, gInventoryRightHandItem, 1, RemoveInventoryObjectHookReason::RightHandEquipped);
    }

    if (gInventoryArmor != nullptr) {
        itemRemoveWithReason(_inven_dude, gInventoryArmor, 1, RemoveInventoryObjectHookReason::ArmorEquipped);
    }
}

void InventoryDialogBase::restoreEquippedItems()
{
    if (gInventoryLeftHandItem != nullptr) {
        gInventoryLeftHandItem->flags |= OBJECT_IN_LEFT_HAND;
        if (gInventoryLeftHandItem == gInventoryRightHandItem) {
            gInventoryLeftHandItem->flags |= OBJECT_IN_RIGHT_HAND;
        }

        itemAdd(_inven_dude, gInventoryLeftHandItem, 1);
    }

    if (gInventoryRightHandItem != nullptr && gInventoryRightHandItem != gInventoryLeftHandItem) {
        gInventoryRightHandItem->flags |= OBJECT_IN_RIGHT_HAND;
        itemAdd(_inven_dude, gInventoryRightHandItem, 1);
    }

    if (gInventoryArmor != nullptr) {
        gInventoryArmor->flags |= OBJECT_WORN;
        itemAdd(_inven_dude, gInventoryArmor, 1);
    }

    gInventoryRightHandItem = nullptr;
    gInventoryArmor = nullptr;
    gInventoryLeftHandItem = nullptr;
}

// 0x46FBD8
void InventoryDialogBase::exitInventory()
{
    _inven_dude = gLeftInventoryPath.root();
    restoreEquippedItems();

    for (int index = 0; index < INVENTORY_FRM_COUNT; index++) {
        _inventoryFrmImages[index].unlock();
    }

    if (isoWasEnabled) {
        isoEnable();
    }

    windowDestroy(gInventoryWindow);
    inventoryReleaseActiveDialogArt();

    _gmouse_enable();
    touch_set_touchscreen_mode(false);
    touch_set_pan_mode(false);

    if (droppedExplosive) {
        Attack attack;
        Object* dropExplosiveOwner = droppedExplosiveOwner != nullptr ? droppedExplosiveOwner : gDude;
        attackInit(&attack, dropExplosiveOwner, nullptr, HIT_MODE_PUNCH, HIT_LOCATION_TORSO);
        attack.attackerFlags = DAM_HIT;
        attack.tile = dropExplosiveOwner->tile;
        _compute_explosion_on_extras(&attack, 0, 0, 1);

        Object* watcher = nullptr;
        for (int index = 0; index < attack.extrasLength; index++) {
            Object* critter = attack.extras[index];
            if (critter != gDude
                && critter->data.critter.combat.team != gDude->data.critter.combat.team
                && rollIsSuccess(statRoll(critter, STAT_PERCEPTION, 0, nullptr))) {
                critterSetWhoHitMe(critter, gDude);

                if (watcher == nullptr) {
                    watcher = critter;
                }
            }
        }

        if (watcher != nullptr) {
            if (!isInCombat()) {
                CombatStartData combat;
                combat.attacker = watcher;
                combat.defender = gDude;
                combat.actionPointsBonus = 0;
                combat.accuracyBonus = 0;
                combat.damageBonus = 0;
                combat.minDamage = 0;
                combat.maxDamage = INT_MAX;
                combat.overrideAttackResults = 0;
                scriptsRequestCombat(&combat);
            }
        }

        droppedExplosive = false;
        droppedExplosiveOwner = nullptr;
    }
}

void InventoryDialogBase::renderSlot(const InventoryItem& inventoryItem, unsigned char* dest, int pitch, bool isDragged)
{
    const FrmId inventoryFrmId = itemGetInventoryFrmId(inventoryItem.item);
    artRender(inventoryFrmId, dest, INVENTORY_SLOT_WIDTH_PAD, INVENTORY_SLOT_HEIGHT_PAD, pitch);
    _display_inventory_info(inventoryItem.item, inventoryItem.quantity, dest, pitch, isDragged);
}

void InventoryDialogBase::renderSlotGrid(const Inventory& inventory, int stackOffset, int dragSlotIndex,
    int visibleSlots, int columns, unsigned char* dest, int pitch)
{
    for (int slotIndex = 0; slotIndex + stackOffset < inventory.length && slotIndex < visibleSlots; slotIndex++) {
        int row = slotIndex / columns;
        int column = slotIndex % columns;
        const InventoryItem& inventoryItem = inventory.items[inventory.length - (slotIndex + stackOffset + 1)];
        renderSlot(inventoryItem,
            dest + pitch * row * INVENTORY_SLOT_HEIGHT + column * INVENTORY_SLOT_WIDTH,
            pitch,
            slotIndex == dragSlotIndex);
    }
}

void TwoPaneInventoryDialog::renderPanes()
{
    renderTargetInventory(gTargetInventoryPath.offset(), -1, gTargetInventoryPath.inventory());
    renderInventory(gLeftInventoryPath.offset(), -1);
}

void TwoPaneInventoryDialog::renderInventory(int stackOffset, int dragSlotIndex)
{
    renderPane(stackOffset, dragSlotIndex, gLeftInventoryPath.inventory(), false);
}

void TwoPaneInventoryDialog::renderTargetInventory(int stackOffset, int dragSlotIndex, Inventory* inventory)
{
    renderPane(stackOffset, dragSlotIndex, inventory, true);
}

void PlayerCharacterInventoryDialog::renderInventory(int stackOffset, int dragSlotIndex)
{
    unsigned char* windowBuffer = windowGetBuffer(gInventoryWindow);
    int pitch = dialogLayout.windowWidth;
    unsigned char* backgroundData = background.getData();
    int backgroundWidth = background.getWidth();
    if (backgroundData != nullptr) {
        blitBufferToBuffer(backgroundData + backgroundWidth * dialogLayout.scrollerY + dialogLayout.scrollerX,
            dialogLayout.scrollerWidth,
            dialogLayout.scrollerHeight,
            backgroundWidth,
            windowBuffer + pitch * dialogLayout.scrollerY + dialogLayout.scrollerX,
            pitch);
        blitBufferToBuffer(backgroundData + backgroundWidth * INVENTORY_ARMOR_SLOT_Y + dialogLayout.armorSlotX,
            INVENTORY_LARGE_SLOT_WIDTH,
            INVENTORY_LARGE_SLOT_HEIGHT,
            backgroundWidth,
            windowBuffer + pitch * INVENTORY_ARMOR_SLOT_Y + dialogLayout.armorSlotX,
            pitch);
        blitBufferToBuffer(backgroundData + backgroundWidth * INVENTORY_LEFT_HAND_SLOT_Y + dialogLayout.leftHandSlotX,
            INVENTORY_LARGE_SLOT_WIDTH * 2,
            INVENTORY_LARGE_SLOT_HEIGHT,
            backgroundWidth,
            windowBuffer + pitch * INVENTORY_LEFT_HAND_SLOT_Y + dialogLayout.leftHandSlotX,
            pitch);
    }

    inventoryUpdateScrollButtons(inventoryScrollUpButton, inventoryScrollDownButton, stackOffset, gLeftInventoryPath.inventory()->length, dialogLayout.visibleSlots, dialogLayout.columns);
    int itemPaddingY = INVENTORY_SLOT_PADDING + (dialogLayout.columns > 1 ? INVENTORY_SLOT_PADDING : 0);
    unsigned char* dest = windowBuffer + pitch * (dialogLayout.scrollerY + itemPaddingY) + dialogLayout.scrollerX + INVENTORY_SLOT_PADDING;
    renderSlotGrid(*gLeftInventoryPath.inventory(), stackOffset, dragSlotIndex, dialogLayout.visibleSlots, dialogLayout.columns, dest, pitch);

    if (gInventoryRightHandItem != nullptr) {
        int width = gInventoryRightHandItem == gInventoryLeftHandItem ? INVENTORY_LARGE_SLOT_WIDTH * 2 : INVENTORY_LARGE_SLOT_WIDTH;
        const FrmId inventoryFrmId = itemGetInventoryFrmId(gInventoryRightHandItem);
        artRender(inventoryFrmId, windowBuffer + pitch * INVENTORY_RIGHT_HAND_SLOT_Y + dialogLayout.rightHandSlotX, width, INVENTORY_LARGE_SLOT_HEIGHT, pitch);
    }

    if (gInventoryLeftHandItem != nullptr && gInventoryLeftHandItem != gInventoryRightHandItem) {
        const FrmId inventoryFrmId = itemGetInventoryFrmId(gInventoryLeftHandItem);
        artRender(inventoryFrmId, windowBuffer + pitch * INVENTORY_LEFT_HAND_SLOT_Y + dialogLayout.leftHandSlotX, INVENTORY_LARGE_SLOT_WIDTH, INVENTORY_LARGE_SLOT_HEIGHT, pitch);
    }

    if (gInventoryArmor != nullptr) {
        const FrmId inventoryFrmId = itemGetInventoryFrmId(gInventoryArmor);
        artRender(inventoryFrmId, windowBuffer + pitch * INVENTORY_ARMOR_SLOT_Y + dialogLayout.armorSlotX, INVENTORY_LARGE_SLOT_WIDTH, INVENTORY_LARGE_SLOT_HEIGHT, pitch);
    }

    windowRefresh(gInventoryWindow);
}

void NPCLootDialog::renderPane(int stackOffset, int dragSlotIndex, Inventory* inventory, bool targetPane)
{
    unsigned char* windowBuffer = windowGetBuffer(gInventoryWindow);
    int pitch = dialogLayout.windowWidth;
    int scrollerX = targetPane ? dialogLayout.rightScrollerX : dialogLayout.leftScrollerX;
    int scrollerY = targetPane ? dialogLayout.rightScrollerY : dialogLayout.leftScrollerY;

    unsigned char* backgroundData = background.getData();
    int backgroundWidth = background.getWidth();
    if (backgroundData != nullptr) {
        blitBufferToBuffer(backgroundData + backgroundWidth * scrollerY + scrollerX,
            dialogLayout.scrollerWidth,
            dialogLayout.scrollerHeight,
            backgroundWidth,
            windowBuffer + pitch * scrollerY + scrollerX,
            pitch);
    }

    if (!targetPane) {
        inventoryUpdateScrollButtons(inventoryScrollUpButton, inventoryScrollDownButton, stackOffset, inventory->length, visibleSlots);
    }

    unsigned char* dest = windowBuffer + pitch * (dialogLayout.leftScrollerY + INVENTORY_SLOT_PADDING) + scrollerX + INVENTORY_SLOT_PADDING;
    renderSlotGrid(*inventory, stackOffset, dragSlotIndex, visibleSlots, dialogLayout.columns, dest, pitch);

    if (targetPane) {
        inventoryUpdateScrollButtons(targetScrollUpButton, targetScrollDownButton, stackOffset, inventory->length, visibleSlots);
        renderPaneWeight(windowBuffer, pitch, true, gTargetInventoryPath.current(), targetEquippedWeight);
        if (hasPartySlots()) {
            renderPartySlots();
        }
    } else {
        renderPaneWeight(windowBuffer, pitch, false, gLeftInventoryPath.root(), 0);
        windowRefresh(gInventoryWindow);
    }
}

void BarterDialog::renderPane(int stackOffset, int dragSlotIndex, Inventory* inventory, bool targetPane)
{
    unsigned char* windowBuffer = windowGetBuffer(gInventoryWindow);
    int scrollerX = targetPane ? INVENTORY_TRADE_RIGHT_SCROLLER_X : INVENTORY_TRADE_LEFT_SCROLLER_X;
    int scrollerY = targetPane ? INVENTORY_TRADE_RIGHT_SCROLLER_Y : INVENTORY_TRADE_LEFT_SCROLLER_Y;
    int scrollerXPad = targetPane ? INVENTORY_TRADE_RIGHT_SCROLLER_X_PAD : INVENTORY_TRADE_LEFT_SCROLLER_X_PAD;
    int scrollerYPad = targetPane ? INVENTORY_TRADE_RIGHT_SCROLLER_Y_PAD : INVENTORY_TRADE_LEFT_SCROLLER_Y_PAD;

    unsigned char* src = windowGetBuffer(win);
    blitBufferToBuffer(src + INVENTORY_TRADE_BACKGROUND_WINDOW_WIDTH * scrollerY + scrollerX + INVENTORY_TRADE_WINDOW_OFFSET,
        INVENTORY_SLOT_WIDTH, INVENTORY_SLOT_HEIGHT * visibleSlots, INVENTORY_TRADE_BACKGROUND_WINDOW_WIDTH,
        windowBuffer + INVENTORY_TRADE_WINDOW_WIDTH * scrollerY + scrollerX, INVENTORY_TRADE_WINDOW_WIDTH);

    if (!targetPane) {
        inventoryUpdateScrollButtons(inventoryScrollUpButton, inventoryScrollDownButton, stackOffset, inventory->length, visibleSlots, 1);
    }

    unsigned char* dest = windowBuffer + INVENTORY_TRADE_WINDOW_WIDTH * scrollerYPad + scrollerXPad;
    renderSlotGrid(*inventory, stackOffset, dragSlotIndex, visibleSlots, 1, dest, INVENTORY_TRADE_WINDOW_WIDTH);

    if (targetPane) {
        inventoryUpdateScrollButtons(targetScrollUpButton, targetScrollDownButton, stackOffset, inventory->length, visibleSlots);
    } else {
        windowRefresh(gInventoryWindow);
    }
}

void UseItemOnNPCDialog::renderInventory(int stackOffset, int dragSlotIndex)
{
    unsigned char* windowBuffer = windowGetBuffer(gInventoryWindow);
    int pitch = INVENTORY_USE_ON_WINDOW_WIDTH;

    {
        FrmImage backgroundFrmImage;
        if (backgroundFrmImage.lock(InterfaceFrameId::UseItemOnWindow)) {
            // Clear scroll view background.
            blitBufferToBuffer(backgroundFrmImage.getData() + pitch * INVENTORY_SCROLLER_Y + INVENTORY_SCROLLER_X,
                INVENTORY_SLOT_WIDTH,
                visibleSlots * INVENTORY_SLOT_HEIGHT,
                pitch,
                windowBuffer + pitch * INVENTORY_SCROLLER_Y + INVENTORY_SCROLLER_X,
                pitch);
        }
    }

    inventoryUpdateScrollButtons(inventoryScrollUpButton, inventoryScrollDownButton, stackOffset, gLeftInventoryPath.inventory()->length, visibleSlots, 1);
    unsigned char* dest = windowBuffer + pitch * INVENTORY_SCROLLER_Y_PAD + INVENTORY_SCROLLER_X_PAD;
    renderSlotGrid(*gLeftInventoryPath.inventory(), stackOffset, dragSlotIndex, visibleSlots, 1, dest, pitch);

    windowRefresh(gInventoryWindow);
}

// Renders inventory item quantity.
//
// 0x4705A0
static void _display_inventory_info(Object* item, int quantity, unsigned char* dest, int pitch, bool isDragged)
{
    int oldFont = fontGetCurrent();
    fontSetCurrent(101);

    char formattedText[12];

    // NOTE: Original code is slightly different and probably used goto.
    int displayQuantity = 0;
    if (itemGetType(item) == ITEM_TYPE_AMMO) {
        displayQuantity = ammoGetCapacity(item) * (quantity - 1);
        if (!isDragged) {
            displayQuantity += ammoGetQuantity(item);
        }
    } else {
        if (quantity > 1) {
            displayQuantity = quantity;
            if (isDragged) {
                // Note: can display "x1" during drag, which is otherwise not possible.
                displayQuantity -= 1;
            }
        }
    }

    if (displayQuantity > 0) {
        snprintf(formattedText, sizeof(formattedText), "x%d", std::clamp(displayQuantity, 0, 99999));
        fontDrawText(dest, formattedText, 80, pitch, COLOR_WHITE);
    }

    fontSetCurrent(oldFont);
}

int InventoryDialogBase::portraitWindow() const
{
    return gInventoryWindow;
}

int BarterDialog::portraitWindow() const
{
    return win;
}

std::pair<int, int> PlayerCharacterInventoryDialog::portraitPosition(int index) const
{
    return { index == 0 ? dialogLayout.bodyViewX : 297, 37 };
}

std::pair<int, int> UseItemOnNPCDialog::portraitPosition(int index) const
{
    return { index == 0 ? 176 : 297, 37 };
}

std::pair<int, int> NPCLootDialog::portraitPosition(int index) const
{
    return index == 0
        ? std::make_pair(dialogLayout.leftBodyViewX, INVENTORY_LOOT_LEFT_BODY_VIEW_Y)
        : std::make_pair(dialogLayout.rightBodyViewX, INVENTORY_LOOT_RIGHT_BODY_VIEW_Y);
}

std::pair<int, int> BarterDialog::portraitPosition(int index) const
{
    return index == 0
        ? std::make_pair(INVENTORY_BARTER_LEFT_BODY_VIEW_X, INVENTORY_BARTER_LEFT_BODY_VIEW_Y)
        : std::make_pair(560, 25);
}

InterfaceFrameId PlayerCharacterInventoryDialog::portraitBackgroundFrame(int) const
{
    return InterfaceFrameId::InventoryBox;
}

InterfaceFrameId UseItemOnNPCDialog::portraitBackgroundFrame(int index) const
{
    return index == 0 ? InterfaceFrameId::UseItemOnWindow : InterfaceFrameId::InventoryBox;
}

InterfaceFrameId NPCLootDialog::portraitBackgroundFrame(int) const
{
    return InterfaceFrameId::LootContainerWindow;
}

InterfaceFrameId BarterDialog::portraitBackgroundFrame(int) const
{
    return gGameDialogSpeakerIsPartyMember ? InterfaceFrameId::TradeWindow : InterfaceFrameId::BarterWindow;
}

void InventoryDialogBase::restorePortraitBackground(Buffer2D dest, const Rect& rect, int index)
{
    FrmImage backgroundImage;
    int sourceXOffset = 0;
    ConstBuffer2D background = backgroundBuffer(portraitBackgroundFrame(index), backgroundImage, sourceXOffset);
    if (background) {
        blitBuffer2D(background,
            rect.left + sourceXOffset,
            rect.top,
            INVENTORY_BODY_VIEW_WIDTH,
            INVENTORY_BODY_VIEW_HEIGHT,
            dest,
            rect.left,
            rect.top);
    }
}

void BarterDialog::restorePortraitBackground(Buffer2D dest, const Rect& rect, int)
{
    FrmImage backgroundImage;
    const InterfaceFrmId backgroundFid = portraitBackgroundFrame(0);
    if (backgroundImage.lock(backgroundFid)) {
        blitBufferToBuffer(backgroundImage.getData() + rect.top * 640 + rect.left,
            INVENTORY_BODY_VIEW_WIDTH,
            INVENTORY_BODY_VIEW_HEIGHT,
            640,
            dest.data + dest.width * rect.top + rect.left,
            dest.width);
    }
}

void InventoryDialogBase::renderPortraitOverlay(unsigned char*, int, const Rect&, int)
{
}

void TwoPaneInventoryDialog::renderPortraitOverlay(unsigned char* windowBuffer, int pitch, const Rect& rect, int index)
{
    displayLootPanePartyName(windowBuffer, pitch, rect, index);
}

FrmId TwoPaneInventoryDialog::portraitTargetFrmId(const FrmId& frmId) const
{
    return frmId;
}

FrmId NPCLootDialog::portraitTargetFrmId(const FrmId&) const
{
    return getTargetDisplayFrmId();
}

Rotation TwoPaneInventoryDialog::portraitTargetRotation() const
{
    return gTargetInventoryPath.current()->rotation;
}

Rotation PartyMemberLootDialog::portraitTargetRotation() const
{
    return hasPartySlots() ? ROTATION_SW : TwoPaneInventoryDialog::portraitTargetRotation();
}

int TwoPaneInventoryDialog::portraitTargetFrame(const FrmId&, Art* art) const
{
    return artGetFrameCount(art) - 1;
}

int NPCLootDialog::portraitTargetFrame(const FrmId& frmId, Art* art) const
{
    Object* target = gTargetInventoryPath.current();
    bool useFirstFrame = frmId.objectType() == OBJ_TYPE_CRITTER
        && frmId.animationType() == ANIM_STAND
        && target != nullptr
        && ProtoId(target).objectType() == OBJ_TYPE_CRITTER
        && (target->data.critter.combat.results & (DAM_DEAD | DAM_KNOCKED_OUT | DAM_KNOCKED_DOWN)) == 0;

    // Living critters use the standing frame; corpses and containers use the last frame.
    return useFirstFrame ? 0 : TwoPaneInventoryDialog::portraitTargetFrame(frmId, art);
}

bool InventoryDialogBase::beginPortraitRendering()
{
    if (getTicksSince(gInventoryWindowDudeRotationTimestamp) < INVENTORY_NORMAL_WINDOW_PC_ROTATION_DELAY) {
        return false;
    }

    gInventoryWindowDudeRotation = gInventoryWindowDudeRotation + 1;

    if (gInventoryWindowDudeRotation == ROTATION_COUNT) {
        gInventoryWindowDudeRotation = ROTATION_FIRST;
    }
    return true;
}

void InventoryDialogBase::finishPortraitRendering()
{
    gInventoryWindowDudeRotationTimestamp = getTicks();
}

void InventoryDialogBase::renderLeftPortrait(Rotation rotation)
{
    if (!gInventoryWindowDudeFrmId.valid()) {
        return;
    }

    CacheEntry* handle;
    Art* art = artLock(gInventoryWindowDudeFrmId, &handle);
    if (art != nullptr) {
        renderPortraitArt(art, 0, rotation, 0);
        artUnlock(handle);
    }
}

void InventoryDialogBase::renderPortraitArt(Art* art, int frame, Rotation rotation, int index)
{
    unsigned char* frameData = artGetFrameData(art, frame, rotation);

    int framePitch = artGetWidth(art, frame, rotation);
    int frameWidth = std::min(framePitch, INVENTORY_BODY_VIEW_WIDTH);
    int frameHeight = std::min(artGetHeight(art, frame, rotation), INVENTORY_BODY_VIEW_HEIGHT);

    int win = portraitWindow();
    unsigned char* windowBuffer = windowGetBuffer(win);
    int windowPitch = windowGetWidth(win);
    auto [x, y] = portraitPosition(index);
    Rect rect { x, y, x + INVENTORY_BODY_VIEW_WIDTH - 1, y + INVENTORY_BODY_VIEW_HEIGHT - 1 };
    Buffer2D dest { windowBuffer, windowPitch, windowGetHeight(win) };
    restorePortraitBackground(dest, rect, index);
    blitBufferToBufferTrans(frameData, frameWidth, frameHeight, framePitch,
        windowBuffer + windowPitch * (rect.top + (INVENTORY_BODY_VIEW_HEIGHT - frameHeight) / 2) + (INVENTORY_BODY_VIEW_WIDTH - frameWidth) / 2 + rect.left,
        windowPitch);
    renderPortraitOverlay(windowBuffer, windowPitch, rect, index);
    windowRefreshRect(win, &rect);
}

// 0x470650 display_body displays both left and right character portraits
void InventoryDialogBase::renderPortraits()
{
    if (!beginPortraitRendering()) {
        return;
    }

    renderLeftPortrait(gInventoryWindowDudeRotation);
    finishPortraitRendering();
}

void TwoPaneInventoryDialog::renderPortraits()
{
    renderPortraits(FrmId::Empty());
}

void TwoPaneInventoryDialog::renderPortraits(const FrmId& frmId)
{
    if (!beginPortraitRendering()) {
        return;
    }

    Rotation leftRotation = frmId.valid() ? ROTATION_SW : gInventoryWindowDudeRotation;
    Rotation targetRotation = frmId.valid() ? portraitTargetRotation() : ROTATION_SE;
    renderLeftPortrait(leftRotation);

    FrmId targetFrmId = portraitTargetFrmId(frmId);
    if (targetFrmId.valid()) {
        CacheEntry* handle;
        Art* art = artLock(targetFrmId, &handle);
        if (art != nullptr) {
            int frame = portraitTargetFrame(targetFrmId, art);
            renderPortraitArt(art, frame, targetRotation, 1);
            artUnlock(handle);
        }
    }

    finishPortraitRendering();
}

// 0x470A2C
static int inventoryCommonInit(bool& uiWasDisabled)
{
    if (inventoryMessageListInit() == -1) {
        return -1;
    }

    uiWasDisabled = gameUiIsDisabled();

    if (uiWasDisabled) {
        gameUiEnable();
    }

    gameMouseObjectsHide();

    gameMouseSetCursor(MOUSE_CURSOR_ARROW);

    int index;
    for (index = 0; index < INVENTORY_WINDOW_CURSOR_COUNT; index++) {
        InventoryCursorData* cursorData = &(gInventoryCursorData[index]);

        Art* frm = artLock(kInventoryWindowCursorFrmIds[index], &(cursorData->frmHandle));
        if (frm == nullptr) {
            break;
        }

        cursorData->frm = frm;
        cursorData->frmData = artGetFrameData(frm);
        cursorData->width = artGetWidth(frm);
        cursorData->height = artGetHeight(frm);
        artGetFrameOffsets(frm, 0, ROTATION_NE, &(cursorData->offsetX), &(cursorData->offsetY));
    }

    if (index != INVENTORY_WINDOW_CURSOR_COUNT) {
        for (; index >= 0; index--) {
            artUnlock(gInventoryCursorData[index].frmHandle);
        }

        if (uiWasDisabled) {
            gameUiDisable(0);
        }

        inventoryMessageListFree();

        return -1;
    }

    _inven_is_initialized = true;
    if (gActiveInventoryDialog != nullptr) {
        gActiveInventoryDialog->setHoveredSlotKey(-1);
    }

    return 0;
}

// NOTE: Inlined.
//
// 0x470B8C
static void inventoryCommonFree(bool uiWasDisabled)
{
    for (int index = 0; index < INVENTORY_WINDOW_CURSOR_COUNT; index++) {
        artUnlock(gInventoryCursorData[index].frmHandle);
    }

    if (uiWasDisabled) {
        gameUiDisable(0);
    }

    // NOTE: Uninline.
    inventoryMessageListFree();

    _inven_is_initialized = 0;
}

// 0x470BCC
static void inventorySetCursor(int cursor)
{
    gInventoryCursor = cursor;

    int hoveredSlotKey = gActiveInventoryDialog != nullptr ? gActiveInventoryDialog->hoveredSlotKey() : -1;
    if (cursor != INVENTORY_WINDOW_CURSOR_ARROW || hoveredSlotKey == -1) {
        InventoryCursorData* cursorData = &(gInventoryCursorData[cursor]);
        mouseSetFrame(cursorData->frmData, cursorData->width, cursorData->height, cursorData->width, cursorData->offsetX, cursorData->offsetY, 0);
    } else {
        inventoryItemSlotOnMouseEnter(-1, hoveredSlotKey);
    }
}

// 0x470C2C
static void inventoryItemSlotOnMouseEnter(int btn, int keyCode)
{
    if (gInventoryCursor == INVENTORY_WINDOW_CURSOR_ARROW) {
        int x;
        int y;
        mouseGetPositionInWindow(gInventoryWindow, &x, &y);

        InventorySlotSelection selection = activeInventoryDialog().resolveItemSlot(keyCode);
        Object* item = selection.item;
        if (selection.quantity != 0) {
            auto [windowMaxX, windowMaxY] = activeInventoryDialog().windowMax();
            gameMouseRenderPrimaryAction(x, y, GAME_MOUSE_ACTION_MENU_ITEM_LOOK, windowMaxX, windowMaxY);

            int cursorHotspotX = 0;
            int cursorHotspotY = 0;
            _gmouse_3d_pick_frame_hot(&cursorHotspotX, &cursorHotspotY);

            InventoryCursorData* cursorData = &(gInventoryCursorData[INVENTORY_WINDOW_CURSOR_PICK]);
            mouseSetFrame(cursorData->frmData, cursorData->width, cursorData->height, cursorData->width, cursorHotspotX, cursorHotspotY, 0);

            if (item != _last_target) {
                objectLookAtFunc(gLeftInventoryPath.root(), item, gInventoryPrintItemDescriptionHandler);
            }
        } else {
            InventoryCursorData* cursorData = &(gInventoryCursorData[INVENTORY_WINDOW_CURSOR_ARROW]);
            mouseSetFrame(cursorData->frmData, cursorData->width, cursorData->height, cursorData->width, cursorData->offsetX, cursorData->offsetY, 0);
        }

        _last_target = item;
    }

    activeInventoryDialog().setHoveredSlotKey(keyCode);
}

// 0x470D1C
static void inventoryItemSlotOnMouseExit(int btn, int keyCode)
{
    if (gInventoryCursor == INVENTORY_WINDOW_CURSOR_ARROW) {
        InventoryCursorData* cursorData = &(gInventoryCursorData[INVENTORY_WINDOW_CURSOR_ARROW]);
        mouseSetFrame(cursorData->frmData, cursorData->width, cursorData->height, cursorData->width, cursorData->offsetX, cursorData->offsetY, 0);
    }

    activeInventoryDialog().setHoveredSlotKey(-1);
}

// 0x470D5C
void PlayerCharacterInventoryDialog::updateLighting(Object* activeItem)
{
    if (gDude == _inven_dude) {
        int lightDistance;
        if (activeItem != nullptr && activeItem->lightDistance > 4) {
            lightDistance = activeItem->lightDistance;
        } else {
            lightDistance = 4;
        }

        Rect rect;
        objectSetLight(_inven_dude, lightDistance, 0x10000, &rect);
        tileWindowRefreshRect(&rect, gElevation);
    }
}

// 0x470DB8
void PlayerCharacterInventoryDialog::pickup(int buttonCode, int indexOffset)
{
    InventorySlotSelection selection = resolveItemSlot(buttonCode);
    Object* item = selection.item;
    Object** itemSlot = selection.itemSlot;
    int count = selection.quantity;
    if (count == 0) {
        return;
    }

    int itemIndex = -1;
    Object* itemInHand = nullptr;
    Rect rect;

    switch (buttonCode) {
    case INVENTORY_HAND_RIGHT_KEY:
        rect.left = dialogLayout.rightHandSlotX;
        rect.top = INVENTORY_RIGHT_HAND_SLOT_Y;
        if (_inven_dude == gDude && interfaceGetCurrentHand() != HAND_LEFT) {
            itemInHand = item;
        }
        break;
    case INVENTORY_HAND_LEFT_KEY:
        rect.left = dialogLayout.leftHandSlotX;
        rect.top = INVENTORY_LEFT_HAND_SLOT_Y;
        if (_inven_dude == gDude && interfaceGetCurrentHand() == HAND_LEFT) {
            itemInHand = item;
        }
        break;
    case INVENTORY_ARMOR_KEY:
        rect.left = dialogLayout.armorSlotX;
        rect.top = INVENTORY_ARMOR_SLOT_Y;
        break;
    default:
        // Normal inventory slot buttons use 1000-based key codes; convert
        // the button code to a zero-based slot index for grid positioning.
        itemIndex = buttonCode - 1000;
        rect.left = dialogLayout.scrollerX + itemIndex % dialogLayout.columns * INVENTORY_SLOT_WIDTH;
        rect.top = INVENTORY_SLOT_HEIGHT * (itemIndex / dialogLayout.columns) + dialogLayout.scrollerY;
        break;
    }

    bool pickUpFromSlot = itemIndex == -1; // true if item was picked up from armor or weapon slots
    if (pickUpFromSlot || gLeftInventoryPath.inventory()->items[gLeftInventoryPath.inventory()->length - (itemIndex + indexOffset + 1)].quantity <= 1) {
        // erase background unless item is part of a 2+ quantity stack
        unsigned char* windowBuffer = windowGetBuffer(gInventoryWindow);
        int width, height;
        if (gInventoryRightHandItem != gInventoryLeftHandItem || item != gInventoryLeftHandItem) {
            if (pickUpFromSlot) {
                height = INVENTORY_LARGE_SLOT_HEIGHT;
                width = INVENTORY_LARGE_SLOT_WIDTH;
            } else {
                height = INVENTORY_SLOT_HEIGHT;
                width = INVENTORY_SLOT_WIDTH;
            }
        } else {
            // seems to wipe both hand slots at once, but I don't know how to trigger this in game
            height = INVENTORY_LARGE_SLOT_HEIGHT;
            width = 180;
            rect.left = dialogLayout.leftHandSlotX;
            rect.top = INVENTORY_LEFT_HAND_SLOT_Y;
        }
        rect.right = rect.left + width - 1;
        rect.bottom = rect.top + height - 1;
        unsigned char* backgroundData = background.getData();
        int backgroundWidth = background.getWidth();
        if (backgroundData != nullptr) {
            blitBufferToBuffer(backgroundData + backgroundWidth * rect.top + rect.left,
                width,
                height,
                backgroundWidth,
                windowBuffer + dialogLayout.windowWidth * rect.top + rect.left,
                dialogLayout.windowWidth);
        }

        windowRefreshRect(gInventoryWindow, &rect);
    } else {
        renderInventory(indexOffset, itemIndex);
    }

    if (itemInHand != nullptr) {
        updateLighting(nullptr);
    }

    // allow ctrl-click to quick unequip or equip item
    bool immediate = dragItem(item);

    // drag into inventory list, or ctrl-click from slot
    if (pickUpFromSlot && (immediate || mouseHitTestInWindow(gInventoryWindow, dialogLayout.scrollerX, dialogLayout.scrollerY, dialogLayout.scrollerX + dialogLayout.scrollerWidth, dialogLayout.scrollerY + dialogLayout.scrollerHeight))) {
        int x;
        int y;
        mouseGetPositionInWindow(gInventoryWindow, &x, &y);

        int row = (y - dialogLayout.scrollerY) / INVENTORY_SLOT_HEIGHT;
        int column = (x - dialogLayout.scrollerX) / INVENTORY_SLOT_WIDTH;
        if (row < 0) {
            row = 0;
        } else if (row >= INVENTORY_ROWS) {
            row = INVENTORY_ROWS - 1;
        }
        if (column < 0) {
            column = 0;
        } else if (column >= dialogLayout.columns) {
            column = dialogLayout.columns - 1;
        }

        int targetIndex = row * dialogLayout.columns + column + indexOffset;
        if (!immediate && targetIndex < gLeftInventoryPath.inventory()->length) {
            Object* targetItem = gLeftInventoryPath.inventory()->items[gLeftInventoryPath.inventory()->length - (targetIndex + 1)].item;
            if (targetItem != item) {
                // Dropping item on top of another item.
                if (itemGetType(targetItem) == ITEM_TYPE_CONTAINER) {
                    if (_drop_into_container(targetItem, item, itemIndex, itemSlot, count) == 0) {
                        itemIndex = 0;
                    }
                } else {
                    if (_drop_ammo_into_weapon(_inven_dude, targetItem, item, itemSlot, count, buttonCode) == INVENTORY_AMMO_MOVE_RESULT_SUCCESS) {
                        itemIndex = 0;
                    }
                }
            }
        }

        if (immediate || itemIndex == -1) {
            if (!scriptHooks_InventoryMove(HOOK_INVENTORYMOVE_MAIN_BACKPACK, item, nullptr)) {
                goto inventory_move_done;
            }

            // TODO: Holy shit, needs refactoring.
            *itemSlot = nullptr;
            if (itemAdd(_inven_dude, item, 1)) {
                *itemSlot = item;
            } else if (itemSlot == &gInventoryArmor) {
                adjustCritterStatsOnArmorChange(gLeftInventoryPath.root(), item, nullptr);
            } else if (gInventoryRightHandItem == gInventoryLeftHandItem) {
                gInventoryLeftHandItem = nullptr;
                gInventoryRightHandItem = nullptr;
            }
        }

    } else if (!pickUpFromSlot && immediate && itemGetType(item) == ITEM_TYPE_AMMO) {
        InventoryAmmoMoveResult ammoMoveResult = _drop_ammo_into_weapon(_inven_dude, gInventoryLeftHandItem, item, itemSlot, count, buttonCode);
        if (ammoMoveResult == INVENTORY_AMMO_MOVE_RESULT_FAILED) {
            ammoMoveResult = _drop_ammo_into_weapon(_inven_dude, gInventoryRightHandItem, item, itemSlot, count, buttonCode);
        }
    } else if (!pickUpFromSlot && immediate && itemGetType(item) != ITEM_TYPE_ARMOR) {
        // ctrl-click non-armor to quick-equip:
        // default to first empty hand, or left hand if both are full
        bool left = gInventoryLeftHandItem == nullptr || gInventoryRightHandItem != nullptr;
        if (left) {
            switchHand(item, &gInventoryLeftHandItem, itemSlot, itemIndex);
        } else {
            switchHand(item, &gInventoryRightHandItem, itemSlot, itemIndex);
        }

        // drop in left hand slot
    } else if (mouseHitTestInWindow(gInventoryWindow, dialogLayout.leftHandSlotX, INVENTORY_LEFT_HAND_SLOT_Y, dialogLayout.leftHandSlotX + INVENTORY_LARGE_SLOT_WIDTH, INVENTORY_LEFT_HAND_SLOT_MAX_Y)) {
        if (gInventoryLeftHandItem != nullptr && itemGetType(gInventoryLeftHandItem) == ITEM_TYPE_CONTAINER && gInventoryLeftHandItem != item) {
            _drop_into_container(gInventoryLeftHandItem, item, itemIndex, itemSlot, count);
        } else if (gInventoryLeftHandItem == nullptr) {
            switchHand(item, &gInventoryLeftHandItem, itemSlot, itemIndex);
        } else if (_drop_ammo_into_weapon(_inven_dude, gInventoryLeftHandItem, item, itemSlot, count, buttonCode) == INVENTORY_AMMO_MOVE_RESULT_FAILED) {
            switchHand(item, &gInventoryLeftHandItem, itemSlot, itemIndex);
        }

        // drop in right hand slot
    } else if (mouseHitTestInWindow(gInventoryWindow, dialogLayout.rightHandSlotX, INVENTORY_RIGHT_HAND_SLOT_Y, dialogLayout.rightHandSlotX + INVENTORY_LARGE_SLOT_WIDTH, INVENTORY_RIGHT_HAND_SLOT_MAX_Y)) {
        if (gInventoryRightHandItem != nullptr && itemGetType(gInventoryRightHandItem) == ITEM_TYPE_CONTAINER && gInventoryRightHandItem != item) {
            _drop_into_container(gInventoryRightHandItem, item, itemIndex, itemSlot, count);
        } else if (gInventoryRightHandItem == nullptr) {
            switchHand(item, &gInventoryRightHandItem, itemSlot, itemIndex);
        } else if (_drop_ammo_into_weapon(_inven_dude, gInventoryRightHandItem, item, itemSlot, count, buttonCode) == INVENTORY_AMMO_MOVE_RESULT_FAILED) {
            switchHand(item, &gInventoryRightHandItem, itemSlot, itemIndex);
        }

    } else if ((immediate && itemGetType(item) == ITEM_TYPE_ARMOR) || mouseHitTestInWindow(gInventoryWindow, dialogLayout.armorSlotX, INVENTORY_ARMOR_SLOT_Y, dialogLayout.armorSlotX + INVENTORY_LARGE_SLOT_WIDTH, INVENTORY_ARMOR_SLOT_MAX_Y)) {
        if (itemGetType(item) == ITEM_TYPE_ARMOR) {
            Object* currentArmor = gInventoryArmor;
            if (!scriptHooks_InventoryMove(HOOK_INVENTORYMOVE_ARMOR_SLOT, item, currentArmor)) {
                goto inventory_move_done;
            }

            int itemAddResult = 0;
            if (itemIndex != -1) {
                itemRemoveWithReason(_inven_dude, item, 1, RemoveInventoryObjectHookReason::EquipArmor);
            }

            if (gInventoryArmor != nullptr) {
                if (itemSlot != nullptr) {
                    *itemSlot = gInventoryArmor;
                } else {
                    gInventoryArmor = nullptr;
                    itemAddResult = itemAdd(_inven_dude, currentArmor, 1);
                }
            } else {
                if (itemSlot != nullptr) {
                    *itemSlot = gInventoryArmor;
                }
            }

            if (itemAddResult != 0) {
                gInventoryArmor = currentArmor;
                if (itemIndex != -1) {
                    itemAdd(_inven_dude, item, 1);
                }
            } else {
                adjustCritterStatsOnArmorChange(gLeftInventoryPath.root(), currentArmor, item);
                gInventoryArmor = item;
            }
        }
    } else if (mouseHitTestInWindow(gInventoryWindow, dialogLayout.bodyViewX, INVENTORY_PC_BODY_VIEW_Y, dialogLayout.bodyViewX + INVENTORY_BODY_VIEW_WIDTH, INVENTORY_PC_BODY_VIEW_MAX_Y)) {
        if (gLeftInventoryPath.depth() == 0) {
            // Call the hook when dropping item on the PC portrait when not in a container.  Return value is irrelevant.
            if (!scriptHooks_InventoryMove(HOOK_INVENTORYMOVE_CHARACTER_PORTRAIT, item, nullptr)) {
                goto inventory_move_done;
            }
        } else {
            // If we are looking inside nested inventory (such as backpack item), we see this item in the PC Body View instead of the player.
            // So we drop item into it.
            _drop_into_container(gLeftInventoryPath.parent(), item, itemIndex, itemSlot, count);
        }
    }

inventory_move_done:
    _adjust_fid();
    renderSummary();
    renderInventory(indexOffset, -1);
    inventorySetCursor(INVENTORY_WINDOW_CURSOR_HAND);
    if (_inven_dude == gDude) {
        Object* item;
        if (interfaceGetCurrentHand() == HAND_LEFT) {
            item = critterGetItem1(_inven_dude);
        } else {
            item = critterGetItem2(_inven_dude);
        }

        if (item != nullptr) {
            updateLighting(item);
        }
    }
}

// 0x4714E0
void PlayerCharacterInventoryDialog::switchHand(Object* sourceItem, Object** targetSlot, Object** sourceSlot, int itemIndex)
{
    if (*targetSlot != nullptr) {
        if (itemGetType(*targetSlot) == ITEM_TYPE_WEAPON && itemGetType(sourceItem) == ITEM_TYPE_AMMO) {
            return;
        }
    }

    HookInventoryMoveType targetSlotType = targetSlot == &gInventoryLeftHandItem
        ? HOOK_INVENTORYMOVE_LEFT_HAND
        : HOOK_INVENTORYMOVE_RIGHT_HAND;
    if (!scriptHooks_InventoryMove(targetSlotType, sourceItem, *targetSlot)) {
        return;
    }

    if (*targetSlot != nullptr) {
        if (sourceSlot != nullptr && (sourceSlot != &gInventoryArmor || itemGetType(*targetSlot) == ITEM_TYPE_ARMOR)) {
            if (sourceSlot == &gInventoryArmor) {
                adjustCritterStatsOnArmorChange(gLeftInventoryPath.root(), gInventoryArmor, *targetSlot);
            }
            *sourceSlot = *targetSlot;
        } else {
            if (itemIndex != -1) {
                itemRemoveWithReason(_inven_dude, sourceItem, 1, RemoveInventoryObjectHookReason::EquipWeapon);
            }

            Object* existingItem = *targetSlot;
            *targetSlot = nullptr;
            if (itemAdd(_inven_dude, existingItem, 1) != 0) {
                itemAdd(_inven_dude, sourceItem, 1);
                return;
            }

            itemIndex = -1;

            if (sourceSlot != nullptr) {
                if (sourceSlot == &gInventoryArmor) {
                    adjustCritterStatsOnArmorChange(gLeftInventoryPath.root(), gInventoryArmor, nullptr);
                }
                *sourceSlot = nullptr;
            }
        }
    } else {
        if (sourceSlot != nullptr) {
            if (sourceSlot == &gInventoryArmor) {
                adjustCritterStatsOnArmorChange(gLeftInventoryPath.root(), gInventoryArmor, nullptr);
            }
            *sourceSlot = nullptr;
        }
    }

    *targetSlot = sourceItem;

    if (itemIndex != -1) {
        itemRemoveWithReason(_inven_dude, sourceItem, 1, RemoveInventoryObjectHookReason::EquipWeapon);
    }
}

// This function removes armor bonuses and effects granted by [oldArmor] and
// adds appropriate bonuses and effects granted by [newArmor]. Both [oldArmor]
// and [newArmor] can be NULL.
//
// 0x4715F8
void adjustCritterStatsOnArmorChange(Object* critter, Object* oldArmor, Object* newArmor)
{
    int armorClassBonus = critterGetBonusStat(critter, STAT_ARMOR_CLASS);
    int oldArmorClass = armorGetArmorClass(oldArmor);
    int newArmorClass = armorGetArmorClass(newArmor);
    critterSetBonusStat(critter, STAT_ARMOR_CLASS, armorClassBonus - oldArmorClass + newArmorClass);

    Stat damageResistanceStat = STAT_DAMAGE_RESISTANCE;
    Stat damageThresholdStat = STAT_DAMAGE_THRESHOLD;
    for (DamageType damageType = DAMAGE_TYPE_FIRST; damageType < DAMAGE_TYPE_COUNT; damageType++) {
        int damageResistanceBonus = critterGetBonusStat(critter, damageResistanceStat);
        int oldArmorDamageResistance = armorGetDamageResistance(oldArmor, damageType);
        int newArmorDamageResistance = armorGetDamageResistance(newArmor, damageType);
        critterSetBonusStat(critter, damageResistanceStat, damageResistanceBonus - oldArmorDamageResistance + newArmorDamageResistance);

        int damageThresholdBonus = critterGetBonusStat(critter, damageThresholdStat);
        int oldArmorDamageThreshold = armorGetDamageThreshold(oldArmor, damageType);
        int newArmorDamageThreshold = armorGetDamageThreshold(newArmor, damageType);
        critterSetBonusStat(critter, damageThresholdStat, damageThresholdBonus - oldArmorDamageThreshold + newArmorDamageThreshold);

        damageResistanceStat++;
        damageThresholdStat++;
    }

    if (objectIsPartyMember(critter)) {
        if (oldArmor != nullptr) {
            Perk perk = armorGetPerk(oldArmor);
            perkRemoveEffect(critter, perk);
        }

        if (newArmor != nullptr) {
            Perk perk = armorGetPerk(newArmor);
            perkAddEffect(critter, perk);
        }
    }
}

// 0x4716E8 adjust_fid
static void _adjust_fid()
{
    const FrmId frmId = inventoryComputeCritterFrmId(_inven_dude,
        inventoryProtoId,
        gInventoryRightHandItem,
        gInventoryLeftHandItem,
        gInventoryArmor,
        interfaceGetCurrentHand(),
        ANIM_STAND,
        ROTATION_NE);
    gInventoryWindowDudeFrmId = scriptHooks_AdjustFid(frmId, frmId);
}

// 0x4717E4 use_inventory_on
void inventoryOpenUseItemOn(Object* targetObj)
{
    UseItemOnNPCDialog dialog(targetObj);
    dialog.run();
}

void UseItemOnNPCDialog::run()
{
    ScopedActiveDialog<UseItemOnNPCDialog> activeDialog(gActiveUseItemOnDialog, *this);
    InventoryDialogBase::run();
}

bool UseItemOnNPCDialog::open()
{
    if (inventoryCommonInit(uiWasDisabled) == -1) {
        return false;
    }

    setupInventory();
    renderInventory(gLeftInventoryPath.offset(), -1);
    inventorySetCursor(INVENTORY_WINDOW_CURSOR_HAND);
    return true;
}

bool UseItemOnNPCDialog::handleFrame()
{
    if (_game_user_wants_to_quit != GAME_QUIT_REQUEST_NONE) {
        return false;
    }

    renderPortraits();

    int keyCode = inputGetInput();
    MouseButtonEvent mouseEvent = mouseGetEvent();
    InventoryScroller<InventoryDialogBase> useItemOnScroller {
        { INVENTORY_SCROLLER_X, INVENTORY_SCROLLER_Y, INVENTORY_SCROLLER_MAX_X, INVENTORY_SLOT_HEIGHT * visibleSlots + INVENTORY_SCROLLER_Y },
        &(gLeftInventoryPath.offset()),
        1,
        visibleSlots,
        gLeftInventoryPath.inventory()->length,
        KEY_ARROW_UP,
        KEY_ARROW_DOWN,
        KEY_PAGE_UP,
        KEY_PAGE_DOWN,
        KEY_HOME,
        KEY_END,
        inventoryScrollerRedrawInventory,
        this,
        false,
    };
    switch (keyCode) {
    case 2500:
        exitContainer(keyCode);
        break;
    default:
        useItemOnScroller.handleInput(keyCode, mouseEvent);

        if ((mouseEvent & MouseButtonEvent::RightButtonDown) != MouseButtonEvent::None) {
            if (gInventoryCursor == INVENTORY_WINDOW_CURSOR_HAND) {
                inventorySetCursor(INVENTORY_WINDOW_CURSOR_ARROW);
            } else {
                inventorySetCursor(INVENTORY_WINDOW_CURSOR_HAND);
            }
        } else if ((mouseEvent & MouseButtonEvent::LeftButtonDown) != MouseButtonEvent::None) {
            if (keyCode >= 1000 && keyCode < 1000 + visibleSlots) {
                if (gInventoryCursor == INVENTORY_WINDOW_CURSOR_ARROW) {
                    openContextMenu(keyCode, INVENTORY_WINDOW_TYPE_USE_ITEM_ON);
                } else {
                    InventoryItem* inventoryItem = gLeftInventoryPath.slot(keyCode - 1000);
                    // SFALL: Fix crash when clicking on empty space in the inventory list
                    // opened by "Use Inventory Item On" (backpack) action icon
                    if (inventoryItem != nullptr) {
                        if (isInCombat()) {
                            if (gDude->data.critter.combat.ap >= 2) {
                                if (_action_use_an_item_on_object(gDude, targetObject, inventoryItem->item) != -1) {
                                    int actionPoints = gDude->data.critter.combat.ap;
                                    if (actionPoints < 2) {
                                        gDude->data.critter.combat.ap = 0;
                                    } else {
                                        gDude->data.critter.combat.ap = actionPoints - 2;
                                    }
                                    interfaceRenderActionPoints(gDude->data.critter.combat.ap, _combat_free_move);
                                }
                            }
                        } else {
                            _action_use_an_item_on_object(gDude, targetObject, inventoryItem->item);
                        }
                        // fix for click through bug
                        gBlockMouseUpEvent = true;
                        keyCode = KEY_ESCAPE;
                    } else {
                        keyCode = -1;
                    }
                }
            }
        }
    }

    return keyCode != KEY_ESCAPE;
}

void UseItemOnNPCDialog::close()
{
    exitInventory();

    // NOTE: Uninline.
    inventoryCommonFree(uiWasDisabled);
}

// 0x471B70
Object* critterGetItem2(Object* critter)
{
    int i;
    Inventory* inventory;
    Object* item;

    if (gInventoryRightHandItem != nullptr && critter == _inven_dude) {
        return gInventoryRightHandItem;
    }

    inventory = &(critter->data.inventory);
    for (i = 0; i < inventory->length; i++) {
        item = inventory->items[i].item;
        if (item->flags & OBJECT_IN_RIGHT_HAND) {
            return item;
        }
    }

    return nullptr;
}

// 0x471BBC
Object* critterGetItem1(Object* critter)
{
    int i;
    Inventory* inventory;
    Object* item;

    if (gInventoryLeftHandItem != nullptr && critter == _inven_dude) {
        return gInventoryLeftHandItem;
    }

    inventory = &(critter->data.inventory);
    for (i = 0; i < inventory->length; i++) {
        item = inventory->items[i].item;
        if (item->flags & OBJECT_IN_LEFT_HAND) {
            return item;
        }
    }

    return nullptr;
}

// 0x471C08
Object* critterGetArmor(Object* critter)
{
    int i;
    Inventory* inventory;
    Object* item;

    if (gInventoryArmor != nullptr && critter == _inven_dude) {
        return gInventoryArmor;
    }

    inventory = &(critter->data.inventory);
    for (i = 0; i < inventory->length; i++) {
        item = inventory->items[i].item;
        if (item->flags & OBJECT_WORN) {
            return item;
        }
    }

    return nullptr;
}

// Critter inventories are displayed without equipped items in almost all cases.  This is accomplished by
// temporarily removing them when inventory is viewed.
static int critterEquippedWeight(const CritterEquipped& equipped)
{
    int weight = 0;
    if (equipped.leftHand != nullptr) {
        weight += itemGetWeight(equipped.leftHand);
    }
    if (equipped.rightHand != nullptr && equipped.rightHand != equipped.leftHand) {
        weight += itemGetWeight(equipped.rightHand);
    }
    if (equipped.armor != nullptr) {
        weight += itemGetWeight(equipped.armor);
    }
    return weight;
}

CritterEquipped critterStripEquipped(Object* critter)
{
    CritterEquipped equipped = inventoryFindEquippedItems(critter->data.inventory);
    equipped.weight = critterEquippedWeight(equipped);
    if (equipped.leftHand != nullptr) {
        itemRemoveWithReason(critter, equipped.leftHand, 1, RemoveInventoryObjectHookReason::LeftHandEquipped);
    }
    if (equipped.rightHand != nullptr && equipped.rightHand != equipped.leftHand) {
        itemRemoveWithReason(critter, equipped.rightHand, 1, RemoveInventoryObjectHookReason::RightHandEquipped);
    }
    if (equipped.armor != nullptr) {
        itemRemoveWithReason(critter, equipped.armor, 1, RemoveInventoryObjectHookReason::ArmorEquipped);
    }
    return equipped;
}

void critterRestoreEquipped(Object* critter, CritterEquipped& equipped)
{
    if (equipped.leftHand != nullptr) {
        equipped.leftHand->flags |= OBJECT_IN_LEFT_HAND;
        if (equipped.leftHand == equipped.rightHand) equipped.leftHand->flags |= OBJECT_IN_RIGHT_HAND;
        itemAdd(critter, equipped.leftHand, 1);
    }
    if (equipped.rightHand != nullptr && equipped.rightHand != equipped.leftHand) {
        equipped.rightHand->flags |= OBJECT_IN_RIGHT_HAND;
        itemAdd(critter, equipped.rightHand, 1);
    }
    if (equipped.armor != nullptr) {
        equipped.armor->flags |= OBJECT_WORN;
        itemAdd(critter, equipped.armor, 1);
    }
    equipped = {};
}

static void inventoryStripEquippedToGlobals(Object* critter)
{
    CritterEquipped equipped = critterStripEquipped(critter);
    gInventoryLeftHandItem = equipped.leftHand;
    gInventoryRightHandItem = equipped.rightHand;
    gInventoryArmor = equipped.armor;
}

static void inventoryRestoreEquippedFromGlobals(Object* critter)
{
    CritterEquipped equipped { gInventoryLeftHandItem, gInventoryRightHandItem, gInventoryArmor };
    critterRestoreEquipped(critter, equipped);
    gInventoryLeftHandItem = nullptr;
    gInventoryRightHandItem = nullptr;
    gInventoryArmor = nullptr;
}

void TwoPaneInventoryDialog::setLeftPaneCritter(Object* critter, Object* target, InventoryWindowType inventoryWindowType)
{
    assert(critter != nullptr);
    assert(target != nullptr);

    // _inven_dude can point at a nested container while browsing bags, but
    // equipped items always need to be restored onto the owning critter.
    inventoryRestoreEquippedFromGlobals(gLeftInventoryPath.root());
    inventoryStripEquippedToGlobals(critter);
    _inven_dude = critter;
    gLeftInventoryPath.reset(critter);

    WeaponAnimation animationCode = WeaponAnimation::None;
    Object* itemInHand = interfaceGetCurrentHand() == HAND_RIGHT ? gInventoryRightHandItem : gInventoryLeftHandItem;
    if (itemInHand != nullptr) {
        Proto* proto = nullptr;
        if (protoGetProto(itemInHand, &proto) != -1
            && proto != nullptr
            && proto->item.type == ITEM_TYPE_WEAPON) {
            animationCode = proto->item.data.weapon.animationCode;
        }
    }

    gInventoryWindowDudeFrmId = FrmId(critter, ANIM_STAND, animationCode, ROTATION_NE);
    gInventoryWindowDudeRotationTimestamp = 0;
    renderInventory(0, -1);
    if (TwoPaneInventoryDialog* dialog = inventoryTwoPaneDialogForWindowType(inventoryWindowType)) {
        dialog->renderPortraits(FrmId(target));
    }
}

// 0x471CA0
Object* objectGetCarriedObjectByProtoId(Object* obj, const ProtoId& protoId)
{
    Inventory* inventory = &(obj->data.inventory);

    for (int index = 0; index < inventory->length; index++) {
        InventoryItem* inventoryItem = &(inventory->items[index]);
        if (ProtoId(inventoryItem->item) == protoId) {
            return inventoryItem->item;
        }

        Object* found = objectGetCarriedObjectByProtoId(inventoryItem->item, protoId);
        if (found != nullptr) {
            return found;
        }
    }

    return nullptr;
}

// 0x471CDC
int objectGetCarriedQuantityByProtoId(Object* object, const ProtoId& protoId)
{
    int quantity = 0;

    Inventory* inventory = &(object->data.inventory);
    for (int index = 0; index < inventory->length; index++) {
        InventoryItem* inventoryItem = &(inventory->items[index]);
        if (ProtoId(inventoryItem->item) == protoId) {
            quantity += inventoryItem->quantity;
        }

        quantity += objectGetCarriedQuantityByProtoId(inventoryItem->item, protoId);
    }

    return quantity;
}

// Renders character's summary of SPECIAL stats, equipped armor bonuses,
// and weapon's damage/range.
//
// 0x471D5C display_stats
void PlayerCharacterInventoryDialog::renderSummary()
{
    Stat summaryStats[7];
    memcpy(summaryStats, gSummaryStats, sizeof(summaryStats));

    Stat summaryStats2[7];
    memcpy(summaryStats2, gSummaryStats2, sizeof(summaryStats2));

    char formattedText[80];

    int oldFont = fontGetCurrent();
    fontSetCurrent(101);

    unsigned char* windowBuffer = windowGetBuffer(gInventoryWindow);
    int pitch = dialogLayout.windowWidth;
    int summaryX = dialogLayout.summaryX;
    int summaryMaxX = summaryX + (INVENTORY_SUMMARY_MAX_X - INVENTORY_SUMMARY_X);

    unsigned char* backgroundData = background.getData();
    int backgroundWidth = background.getWidth();
    if (backgroundData != nullptr) {
        blitBufferToBuffer(backgroundData + backgroundWidth * INVENTORY_SUMMARY_Y + summaryX,
            INVENTORY_SUMMARY_WIDTH,
            INVENTORY_SUMMARY_HEIGHT,
            backgroundWidth,
            windowBuffer + pitch * INVENTORY_SUMMARY_Y + summaryX,
            pitch);
    }

    // Render character name.
    const char* critterName = critterGetName(gLeftInventoryPath.root());
    fontDrawText(windowBuffer + pitch * INVENTORY_SUMMARY_Y + summaryX, critterName, 80, pitch, COLOR_GREEN);

    bufferDrawLine(windowBuffer,
        pitch,
        summaryX,
        3 * fontGetLineHeight() / 2 + INVENTORY_SUMMARY_Y,
        summaryMaxX,
        3 * fontGetLineHeight() / 2 + INVENTORY_SUMMARY_Y,
        COLOR_GREEN);

    MessageListItem messageListItem;

    int offset = pitch * 2 * fontGetLineHeight() + pitch * INVENTORY_SUMMARY_Y + summaryX;
    for (Stat stat = STAT_FIRST; stat < PRIMARY_STAT_COUNT; stat++) {
        messageListItem.num = stat;
        if (messageListGetItem(&gInventoryMessageList, &messageListItem)) {
            fontDrawText(windowBuffer + offset, messageListItem.text, 80, pitch, COLOR_GREEN);
        }

        int value = critterGetStat(gLeftInventoryPath.root(), stat);
        snprintf(formattedText, sizeof(formattedText), "%d", value);
        fontDrawText(windowBuffer + offset + 24, formattedText, 80, pitch, COLOR_GREEN);

        offset += pitch * fontGetLineHeight();
    }

    offset -= pitch * 7 * fontGetLineHeight();

    for (int index = 0; index < 7; index += 1) {
        messageListItem.num = 7 + index;
        if (messageListGetItem(&gInventoryMessageList, &messageListItem)) {
            fontDrawText(windowBuffer + offset + 40, messageListItem.text, 80, pitch, COLOR_GREEN);
        }

        if (summaryStats2[index] == STAT_INVALID) {
            int value = critterGetStat(gLeftInventoryPath.root(), summaryStats[index]);
            snprintf(formattedText, sizeof(formattedText), "   %d", value);
        } else {
            int value1 = critterGetStat(gLeftInventoryPath.root(), summaryStats[index]);
            int value2 = critterGetStat(gLeftInventoryPath.root(), summaryStats2[index]);
            const char* format = index != 0 ? "%d/%d%%" : "%d/%d";
            snprintf(formattedText, sizeof(formattedText), format, value1, value2);
        }

        fontDrawText(windowBuffer + offset + 104, formattedText, 80, pitch, COLOR_GREEN);

        offset += pitch * fontGetLineHeight();
    }

    bufferDrawLine(windowBuffer, pitch, summaryX, 18 * fontGetLineHeight() / 2 + 48, summaryMaxX, 18 * fontGetLineHeight() / 2 + 48, COLOR_GREEN);
    bufferDrawLine(windowBuffer, pitch, summaryX, 26 * fontGetLineHeight() / 2 + 48, summaryMaxX, 26 * fontGetLineHeight() / 2 + 48, COLOR_GREEN);

    Object* itemsInHands[2] = {
        gInventoryLeftHandItem,
        gInventoryRightHandItem,
    };

    const HitMode hitModes[2] = {
        HIT_MODE_LEFT_WEAPON_PRIMARY,
        HIT_MODE_RIGHT_WEAPON_PRIMARY,
    };

    const HitMode secondaryHitModes[2] = {
        HIT_MODE_LEFT_WEAPON_SECONDARY,
        HIT_MODE_RIGHT_WEAPON_SECONDARY,
    };

    const HitMode unarmedHitModes[2] = {
        HIT_MODE_PUNCH,
        HIT_MODE_KICK,
    };

    offset += pitch * fontGetLineHeight();

    for (int index = 0; index < 2; index += 1) {
        Object* item = itemsInHands[index];
        if (item == nullptr) {
            formattedText[0] = '\0';

            // No item
            messageListItem.num = 14;
            if (messageListGetItem(&gInventoryMessageList, &messageListItem)) {
                fontDrawText(windowBuffer + offset, messageListItem.text, 120, pitch, COLOR_GREEN);
            }

            offset += pitch * fontGetLineHeight();

            // Unarmed dmg:
            messageListItem.num = 24;
            if (messageListGetItem(&gInventoryMessageList, &messageListItem)) {
                // SFALL: Display the actual damage values of unarmed attacks.
                // CE: Implementation is different.
                HitMode hitMode = unarmedHitModes[index];
                if (gLeftInventoryPath.root() == gDude) {
                    InterfaceItemAction actions[2];
                    interfaceGetItemActions(&(actions[0]), &(actions[1]));

                    bool isSecondary = actions[index] == INTERFACE_ITEM_ACTION_SECONDARY
                        || actions[index] == INTERFACE_ITEM_ACTION_SECONDARY_AIMING;

                    if (index == HAND_LEFT) {
                        hitMode = unarmedGetPunchHitMode(isSecondary);
                    } else {
                        hitMode = unarmedGetKickHitMode(isSecondary);
                    }
                }

                // Formula is the same as in `weaponGetDamage`.
                int minDamage;
                int maxDamage;
                int bonusDamage = unarmedGetDamage(hitMode, &minDamage, &maxDamage);
                int meleeDamage = critterGetStat(gLeftInventoryPath.root(), STAT_MELEE_DAMAGE);
                // TODO: Localize unarmed attack names.
                snprintf(formattedText, sizeof(formattedText), "%s %d-%d",
                    messageListItem.text,
                    bonusDamage + minDamage,
                    bonusDamage + meleeDamage + maxDamage);
            }

            fontDrawText(windowBuffer + offset, formattedText, 120, pitch, COLOR_GREEN);

            offset += 3 * pitch * fontGetLineHeight();
            continue;
        }

        const char* itemName = itemGetName(item);
        fontDrawText(windowBuffer + offset, itemName, 140, pitch, COLOR_GREEN);

        offset += pitch * fontGetLineHeight();

        ItemType itemType = itemGetType(item);
        if (itemType != ITEM_TYPE_WEAPON) {
            if (itemType == ITEM_TYPE_ARMOR) {
                // (Not worn)
                messageListItem.num = 18;
                if (messageListGetItem(&gInventoryMessageList, &messageListItem)) {
                    fontDrawText(windowBuffer + offset, messageListItem.text, 120, pitch, COLOR_GREEN);
                }
            }

            offset += 3 * pitch * fontGetLineHeight();
            continue;
        }

        // SFALL: Fix displaying secondary mode weapon range.
        HitMode hitMode = hitModes[index];
        if (gLeftInventoryPath.root() == gDude) {
            InterfaceItemAction actions[2];
            interfaceGetItemActions(&(actions[0]), &(actions[1]));

            bool isSecondary = actions[index] == INTERFACE_ITEM_ACTION_SECONDARY
                || actions[index] == INTERFACE_ITEM_ACTION_SECONDARY_AIMING;

            if (isSecondary) {
                hitMode = secondaryHitModes[index];
            }
        }

        int range = weaponGetRange(gLeftInventoryPath.root(), hitMode);

        int damageMin;
        int damageMax;
        weaponGetDamageMinMax(item, &damageMin, &damageMax);

        // CE: Fix displaying secondary mode weapon damage (affects throwable
        // melee weapons - knifes, spears, etc.).
        AttackType attackType = weaponGetAttackTypeForHitMode(item, hitMode);

        formattedText[0] = '\0';

        int meleeDamage;
        if (attackType == ATTACK_TYPE_MELEE || attackType == ATTACK_TYPE_UNARMED) {
            meleeDamage = critterGetStat(gLeftInventoryPath.root(), STAT_MELEE_DAMAGE);

            // SFALL: Display melee damage without "Bonus HtH Damage" bonus.
            if (damageModGetBonusHthDamageFix() && !damageModGetDisplayBonusDamage()) {
                meleeDamage -= 2 * perkGetRank(gDude, PERK_BONUS_HTH_DAMAGE);
            }
        } else {
            meleeDamage = 0;
        }

        messageListItem.num = 15; // Dmg:
        if (messageListGetItem(&gInventoryMessageList, &messageListItem)) {
            if (attackType != 4 && range <= 1) {
                // SFALL: Display bonus damage.
                if (damageModGetBonusHthDamageFix() && damageModGetDisplayBonusDamage()) {
                    // CE: Just in case check for attack type, however it looks
                    // like we cannot be here with anything besides melee or
                    // unarmed.
                    if (gLeftInventoryPath.root() == gDude && (attackType == ATTACK_TYPE_MELEE || attackType == ATTACK_TYPE_UNARMED)) {
                        // See explanation in `weaponGetDamage`.
                        damageMin += 2 * perkGetRank(gDude, PERK_BONUS_HTH_DAMAGE);
                    }
                }
                snprintf(formattedText, sizeof(formattedText), "%s %d-%d", messageListItem.text, damageMin, damageMax + meleeDamage);
            } else {
                MessageListItem rangeMessageListItem;
                rangeMessageListItem.num = 16; // Rng:
                if (messageListGetItem(&gInventoryMessageList, &rangeMessageListItem)) {
                    // SFALL: Display bonus damage.
                    if (damageModGetDisplayBonusDamage()) {
                        // CE: There is a bug in Sfall diplaying wrong damage
                        // bonus for melee weapons with range > 1 (spears,
                        // sledgehammers) and throwables (secondary mode).
                        if (gLeftInventoryPath.root() == gDude && attackType == ATTACK_TYPE_RANGED) {
                            int damageBonus = 2 * perkGetRank(gDude, PERK_BONUS_RANGED_DAMAGE);
                            damageMin += damageBonus;
                            damageMax += damageBonus;
                        }
                    }

                    snprintf(formattedText, sizeof(formattedText), "%s %d-%d   %s %d", messageListItem.text, damageMin, damageMax + meleeDamage, rangeMessageListItem.text, range);
                }
            }

            fontDrawText(windowBuffer + offset, formattedText, 140, pitch, COLOR_GREEN);
        }

        offset += pitch * fontGetLineHeight();

        if (ammoGetCapacity(item) > 0) {
            const ProtoId ammoTypeProtoId = weaponGetAmmoTypeProtoId(item);

            formattedText[0] = '\0';

            messageListItem.num = 17; // Ammo:
            if (messageListGetItem(&gInventoryMessageList, &messageListItem)) {
                if (ammoTypeProtoId.valid()) {
                    if (ammoGetQuantity(item) != 0) {
                        const char* ammoName = protoGetName(ammoTypeProtoId);
                        int capacity = ammoGetCapacity(item);
                        int quantity = ammoGetQuantity(item);
                        snprintf(formattedText, sizeof(formattedText), "%s %d/%d %s", messageListItem.text, quantity, capacity, ammoName);
                    } else {
                        int capacity = ammoGetCapacity(item);
                        int quantity = ammoGetQuantity(item);
                        snprintf(formattedText, sizeof(formattedText), "%s %d/%d", messageListItem.text, quantity, capacity);
                    }
                }
            } else {
                int capacity = ammoGetCapacity(item);
                int quantity = ammoGetQuantity(item);
                snprintf(formattedText, sizeof(formattedText), "%s %d/%d", messageListItem.text, quantity, capacity);
            }

            fontDrawText(windowBuffer + offset, formattedText, 140, pitch, COLOR_GREEN);
        }

        offset += 2 * pitch * fontGetLineHeight();
    }

    // Total wt:
    messageListItem.num = 20;
    if (messageListGetItem(&gInventoryMessageList, &messageListItem)) {
        if (ProtoId(gLeftInventoryPath.root()).objectType() == OBJ_TYPE_CRITTER) {
            int carryWeight = critterGetStat(gLeftInventoryPath.root(), STAT_CARRY_WEIGHT);
            int inventoryWeight = objectGetInventoryWeight(gLeftInventoryPath.root());
            snprintf(formattedText, sizeof(formattedText), "%s %d/%d", messageListItem.text, inventoryWeight, carryWeight);

            Color color = COLOR_GREEN;
            if (critterIsEncumbered(gLeftInventoryPath.root())) {
                color = COLOR_RED;
            }

            fontDrawText(windowBuffer + offset + 15, formattedText, 120, pitch, color);
        } else {
            int inventoryWeight = objectGetInventoryWeight(gLeftInventoryPath.root());
            snprintf(formattedText, sizeof(formattedText), "%s %d", messageListItem.text, inventoryWeight);

            fontDrawText(windowBuffer + offset + 30, formattedText, 80, pitch, COLOR_GREEN);
        }
    }

    fontSetCurrent(oldFont);
}

// Finds next item of given [itemType] (can be -1 which means any type of
// item).
//
// The [index] is used to control where to continue the search from, -1 - from
// the beginning.
//
// 0x472698
Object* inventoryFindByType(Object* obj, ItemType itemType, int* indexPtr)
{
    int dummy = -1;
    if (indexPtr == nullptr) {
        indexPtr = &dummy;
    }

    *indexPtr += 1;

    Inventory* inventory = &(obj->data.inventory);

    // TODO: Refactor with for loop.
    if (*indexPtr >= inventory->length) {
        return nullptr;
    }

    while (itemType != -1 && itemGetType(inventory->items[*indexPtr].item) != itemType) {
        *indexPtr += 1;

        if (*indexPtr >= inventory->length) {
            return nullptr;
        }
    }

    return inventory->items[*indexPtr].item;
}

// Searches for an item with a given id inside given obj's inventory.
//
// 0x4726EC
Object* inventoryFindById(Object* obj, int id)
{
    if (obj->id == id) {
        return obj;
    }

    Inventory* inventory = &(obj->data.inventory);
    for (int index = 0; index < inventory->length; index++) {
        InventoryItem* inventoryItem = &(inventory->items[index]);
        Object* item = inventoryItem->item;
        if (item->id == id) {
            return item;
        }

        if (itemGetType(item) == ITEM_TYPE_CONTAINER) {
            item = inventoryFindById(item, id);
            if (item != nullptr) {
                return item;
            }
        }
    }

    return nullptr;
}

// Returns inventory item at a given index.
//
// 0x472740
Object* inventoryItemByIndex(Object* obj, int index)
{
    Inventory* inventory;

    inventory = &(obj->data.inventory);

    if (index < 0 || index >= inventory->length) {
        return nullptr;
    }

    return inventory->items[index].item;
}

// inven_wield
// 0x472758
int inventoryEquip(Object* critter, Object* item, Hand hand)
{
    return inventoryEquipFunc(critter, item, hand, true);
}

// 0x472768
int inventoryEquipFunc(Object* critter, Object* item, Hand handIndex, bool animate)
{
    ItemType itemType = itemGetType(item);

    InvenSlot invenSlot = itemType == ITEM_TYPE_ARMOR
        ? InvenSlot::Armor
        : (handIndex == HAND_RIGHT ? InvenSlot::RightHand : InvenSlot::LeftHand);
    if (!scriptHooks_InvenWield(critter, item, invenSlot, 1, 0)) {
        return -1;
    }

    if (animate) {
        if (!isoIsDisabled()) {
            reg_anim_begin(ANIMATION_REQUEST_RESERVED);
        }
    }

    if (itemType == ITEM_TYPE_ARMOR) {
        Object* armor = critterGetArmor(critter);
        if (armor != nullptr) {
            armor->flags &= ~OBJECT_WORN;
        }

        item->flags |= OBJECT_WORN;

        CritterFrameId baseFrameId;
        if (critterGetStat(critter, STAT_GENDER) == GENDER_FEMALE) {
            baseFrameId = armorGetFemaleFrameId(item);
        } else {
            baseFrameId = armorGetMaleFrameId(item);
        }

        if (baseFrameId == CritterFrameId::Invalid) {
            baseFrameId = CritterFrameId::First;
        }

        if (critter == gDude) {
            if (!isoIsDisabled()) {
                const CritterFrmId frmId = CritterFrmId(baseFrameId, ANIM_STAND, FrmId(critter).weaponAnimation(), critter->rotation + 1);
                animationRegisterSetFrmId(critter, frmId, 0);
            }
        } else {
            adjustCritterStatsOnArmorChange(critter, armor, item);
        }
    } else {
        Hand hand;
        if (critter == gDude) {
            hand = interfaceGetCurrentHand();
        } else {
            hand = HAND_RIGHT;
        }

        WeaponAnimation weaponAnimationCode = weaponGetAnimationCode(item);
        AnimationType hitModeAnimationCode = weaponGetAnimationForHitMode(item, HIT_MODE_RIGHT_WEAPON_PRIMARY);
        const FrmId frmId = FrmId(critter, hitModeAnimationCode, weaponAnimationCode, critter->rotation + 1);
        if (!frmId.exist()) {
            debugPrint("\ninven_wield failed!  ERROR ERROR ERROR!");
            return -1;
        }

        Object* equippedItem;
        if (handIndex == HAND_RIGHT) {
            equippedItem = critterGetItem2(critter);
            item->flags |= OBJECT_IN_RIGHT_HAND;
        } else {
            equippedItem = critterGetItem1(critter);
            item->flags |= OBJECT_IN_LEFT_HAND;
        }

        Rect rect;
        if (equippedItem != nullptr) {
            equippedItem->flags &= ~OBJECT_IN_ANY_HAND;

            if (ProtoId(equippedItem) == ItemProtoTypeId::LitFlare) {
                critterRestoreLightWithoutFlare(critter);
            }
        }

        if (ProtoId(item) == ItemProtoTypeId::LitFlare) {
            int lightDistance = item->lightDistance;
            if (lightDistance < critter->lightDistance) {
                lightDistance = critter->lightDistance;
            }

            int lightIntensity = item->lightIntensity;
            if (lightIntensity < critter->lightIntensity) {
                lightIntensity = critter->lightIntensity;
            }

            objectSetLight(critter, lightDistance, lightIntensity, &rect);
            tileWindowRefreshRect(&rect, gElevation);
        }

        // SFALL: Fix for "Unlimited Ammo" exploit: one item of a stack is
        // wielded, the rest stays in the inventory. A whole stack in hand
        // (from `wield_obj_critter`, a party member's equipping) shared one
        // weapon's ammo.
        ObjectFlags handFlags = item->flags & OBJECT_IN_ANY_HAND;
        bool removed = itemRemoveWithReason(critter, item, 1, RemoveInventoryObjectHookReason::WieldStack, nullptr) == 0;

        Object* stackInHand = handIndex == HAND_RIGHT ? critterGetItem2(critter) : critterGetItem1(critter);
        if (stackInHand != nullptr) {
            stackInHand->flags &= ~OBJECT_IN_ANY_HAND;
        }

        item->flags |= handFlags;

        if (removed) {
            itemAdd(critter, item, 1);
        }

        if (itemGetType(item) == ITEM_TYPE_WEAPON) {
            weaponAnimationCode = weaponGetAnimationCode(item);
        } else {
            weaponAnimationCode = WeaponAnimation::None;
        }

        if (hand == handIndex) {
            if (FrmId(critter).weaponAnimation() != WeaponAnimation::None) {
                if (animate) {
                    if (!isoIsDisabled()) {
                        const char* soundEffectName = sfxBuildCharName(critter, ANIM_PUT_AWAY, CharacterSoundEffect::Unused);
                        animationRegisterPlaySoundEffect(critter, soundEffectName, 0);
                        animationRegisterAnimate(critter, ANIM_PUT_AWAY, 0);
                    }
                }
            }

            if (animate && !isoIsDisabled()) {
                if (weaponAnimationCode != WeaponAnimation::None) {
                    animationRegisterTakeOutWeapon(critter, weaponAnimationCode, -1);
                } else {
                    const FrmId frmId = FrmId(critter, ANIM_STAND, WeaponAnimation::None, critter->rotation + 1);
                    animationRegisterSetFrmId(critter, frmId, -1);
                }
            } else {
                const FrmId frmId = FrmId(critter, ANIM_STAND, weaponAnimationCode, critter->rotation + 1);
                _dude_stand(critter, critter->rotation, frmId);
            }
        }
    }

    if (animate) {
        if (!isoIsDisabled()) {
            return reg_anim_end();
        }
    }

    return 0;
}

// inven_unwield
// 0x472A54
int inventoryUnequip(Object* critter_obj, Hand hand)
{
    return inventoryUnequipFunc(critter_obj, hand, true);
}

// CE: Restore a critter's own light unless a lit flare is still in either hand.
void critterRestoreLightWithoutFlare(Object* critter)
{
    Object* leftHandItem = critterGetItem1(critter);
    if (leftHandItem != nullptr && ProtoId(leftHandItem) == ItemProtoTypeId::LitFlare) {
        return;
    }

    Object* rightHandItem = critterGetItem2(critter);
    if (rightHandItem != nullptr && ProtoId(rightHandItem) == ItemProtoTypeId::LitFlare) {
        return;
    }

    int lightDistance;
    int lightIntensity;
    if (critter == gDude) {
        lightDistance = 4;
        lightIntensity = LIGHT_INTENSITY_MAX;
    } else {
        Proto* proto;
        if (protoGetProto(critter, &proto) == -1) {
            return;
        }

        lightDistance = proto->lightDistance;
        lightIntensity = proto->lightIntensity;
    }

    Rect rect;
    if (objectSetLight(critter, lightDistance, lightIntensity, &rect) == 0) {
        tileWindowRefreshRect(&rect, critter->elevation);
    }
}

// 0x472A64
int inventoryUnequipFunc(Object* critter, Hand hand, bool animate)
{
    int activeHand;
    Object* item;

    if (critter == gDude) {
        activeHand = interfaceGetCurrentHand();
    } else {
        activeHand = HAND_RIGHT; // NPC's only ever use right slot
    }

    if (hand) {
        item = critterGetItem2(critter);
    } else {
        item = critterGetItem1(critter);
    }

    // Notify scripts before mutating the OBJECT_IN_ANY_HAND flag..
    if (item != nullptr) {
        InvenSlot invenSlot = hand == HAND_RIGHT ? InvenSlot::RightHand : InvenSlot::LeftHand;
        if (!scriptHooks_InvenWield(critter, item, invenSlot, 0, 0)) {
            return -1;
        }
    }

    if (item) {
        item->flags &= ~OBJECT_IN_ANY_HAND;

        // CE: Restore light when unwielding a lit flare.
        if (ProtoId(item) == ItemProtoTypeId::LitFlare) {
            critterRestoreLightWithoutFlare(critter);
        }
    }

    if (activeHand == hand && (FrmId(critter).weaponAnimation() != WeaponAnimation::None)) {
        if (animate && !isoIsDisabled()) {
            reg_anim_begin(ANIMATION_REQUEST_RESERVED);

            const char* sfx = sfxBuildCharName(critter, ANIM_PUT_AWAY, CharacterSoundEffect::Unused);
            animationRegisterPlaySoundEffect(critter, sfx, 0);

            animationRegisterAnimate(critter, ANIM_PUT_AWAY, 0);

            const FrmId frmId = FrmId(critter, ANIM_STAND, WeaponAnimation::None, critter->rotation + 1);
            animationRegisterSetFrmId(critter, frmId, -1);

            return reg_anim_end();
        }

        const FrmId frmId = FrmId(critter, ANIM_STAND, WeaponAnimation::None, critter->rotation + 1);
        _dude_stand(critter, critter->rotation, frmId);
    }

    return 0;
}

static InventorySlotSelection inventorySlotFromItem(InventoryItem* inventoryItem, Object* owner)
{
    if (inventoryItem == nullptr) {
        return {};
    }

    int quantity = inventoryItem->quantity;
    if (quantity == 0 && inventoryItem->item != nullptr) {
        quantity = 1;
    }
    return { inventoryItem->item, nullptr, owner, quantity };
}

// 0x472B54
InventorySlotSelection InventoryDialogBase::resolveItemSlot(int keyCode)
{
    Object** itemSlot = nullptr;
    switch (keyCode) {
    case INVENTORY_HAND_RIGHT_KEY:
        itemSlot = &gInventoryRightHandItem;
        break;
    case INVENTORY_HAND_LEFT_KEY:
        itemSlot = &gInventoryLeftHandItem;
        break;
    case INVENTORY_ARMOR_KEY:
        itemSlot = &gInventoryArmor;
        break;
    default:
        if (keyCode < 2000) {
            return inventorySlotFromItem(gLeftInventoryPath.slot(keyCode - 1000), gLeftInventoryPath.current());
        }
        return {};
    }

    Object* item = *itemSlot;
    return { item, itemSlot, gLeftInventoryPath.root(), item != nullptr ? 1 : 0 };
}

InventorySlotSelection TwoPaneInventoryDialog::resolveItemSlot(int keyCode)
{
    if (keyCode >= 2000 && keyCode < 2300) {
        return inventorySlotFromItem(gTargetInventoryPath.slot(keyCode - 2000), gTargetInventoryPath.current());
    }
    return InventoryDialogBase::resolveItemSlot(keyCode);
}

InventorySlotSelection PartyMemberLootDialog::resolveItemSlot(int keyCode)
{
    if (keyCode == PARTY_WEAPON_SLOT_KEY || keyCode == PARTY_ARMOR_SLOT_KEY) {
        InvenSlot slot = keyCode == PARTY_WEAPON_SLOT_KEY ? InvenSlot::RightHand : InvenSlot::Armor;
        Object** itemSlot = getPartySlotItemPtr(slot);
        Object* item = itemSlot != nullptr ? *itemSlot : nullptr;
        return { item, itemSlot, baseTarget(), item != nullptr ? 1 : 0 };
    }
    return NPCLootDialog::resolveItemSlot(keyCode);
}

InventorySlotSelection BarterDialog::resolveItemSlot(int keyCode)
{
    if (keyCode >= 2300 && keyCode < 2600) {
        bool player = keyCode < 2400;
        int slotIndex = keyCode - (player ? 2300 : 2400);
        return inventorySlotFromItem(tableItem(player, slotIndex), tableOwner(player));
    }
    return TwoPaneInventoryDialog::resolveItemSlot(keyCode);
}

static void inventoryDrawCenteredText(unsigned char* buffer, int pitch, int width, int x, int y, const char* text, ColorWithFlags color)
{
    if (text == nullptr) {
        return;
    }

    int oldFont = fontGetCurrent();
    fontSetCurrent(101);
    int textWidth = std::min(fontGetStringWidth(text), width);
    int textX = x + width / 2 - textWidth / 2;
    fontDrawText(buffer + pitch * y + textX, text, width, pitch, color);
    fontSetCurrent(oldFont);
}

static void displayLootPanePartyName(unsigned char* windowBuffer, int windowPitch, const Rect& rect, int index)
{
    Object* critter = nullptr;
    if (index == 0) {
        if (gLeftInventoryPath.root() != gDude) {
            critter = gLeftInventoryPath.root();
        }
    } else if (index == 1) {
        if (hasPartySlots()) {
            critter = activeLootDialog().baseTarget();
        }
    }

    if (critter == nullptr) {
        return;
    }

    const char* name = critterGetName(critter);
    if (name == nullptr) {
        return;
    }

    int oldFont = fontGetCurrent();
    fontSetCurrent(101);
    int nameY = rect.bottom - fontGetLineHeight();
    fontSetCurrent(oldFont);

    inventoryDrawCenteredText(windowBuffer, windowPitch, INVENTORY_BODY_VIEW_WIDTH, rect.left, nameY, name, COLOR_GREEN | DRAW_TEXT_FLAG_NONE);
}

// Displays item description.
//
// inven_display_msg
// 0x472D24
void PlayerCharacterInventoryDialog::renderItemDescriptionCallback(const char* string)
{
    activeCharacterInventoryDialog().renderItemDescription(string);
}

void PlayerCharacterInventoryDialog::renderItemDescription(const char* string)
{
    int oldFont = fontGetCurrent();
    fontSetCurrent(101);

    if (string == nullptr) {
        fontSetCurrent(oldFont);
        return;
    }

    unsigned char* windowBuffer = windowGetBuffer(gInventoryWindow);
    int pitch = dialogLayout.windowWidth;
    windowBuffer += pitch * INVENTORY_SUMMARY_Y + dialogLayout.summaryX;

    std::string mutableString(string);

    char* c = mutableString.data();
    while (c != nullptr && *c != '\0') {
        descriptionLine += 1;
        if (descriptionLine > 17) {
            debugPrint("\nError: inven_display_msg: out of bounds!");
            goto end;
        }

        char* space = nullptr;
        if (fontGetStringWidth(c) > 152) {
            // Look for next space.
            space = c + 1;
            while (*space != '\0' && *space != ' ') {
                space += 1;
            }

            if (*space == '\0') {
                // This was the last line containing very long word. Text
                // drawing routine will silently truncate it after reaching
                // desired length.
                fontDrawText(windowBuffer + pitch * descriptionLine * fontGetLineHeight(), c, 152, pitch, COLOR_GREEN);
                goto end;
            }

            char* nextSpace = space + 1;
            while (true) {
                while (*nextSpace != '\0' && *nextSpace != ' ') {
                    nextSpace += 1;
                }

                if (*nextSpace == '\0') {
                    break;
                }

                // Break string and measure it.
                *nextSpace = '\0';
                if (fontGetStringWidth(c) >= 152) {
                    // Next space is too far to fit in one line. Restore next
                    // space's character and stop.
                    *nextSpace = ' ';
                    break;
                }

                space = nextSpace;

                // Restore next space's character and continue looping from the
                // next character.
                *nextSpace = ' ';
                nextSpace += 1;
            }

            if (*space == ' ') {
                *space = '\0';
            }
        }

        if (fontGetStringWidth(c) > 152) {
            debugPrint("\nError: inven_display_msg: word too long!");
            goto end;
        }

        fontDrawText(windowBuffer + pitch * descriptionLine * fontGetLineHeight(), c, 152, pitch, COLOR_GREEN);

        if (space != nullptr) {
            c = space + 1;
            if (*space == '\0') {
                *space = ' ';
            }
        } else {
            c = nullptr;
        }
    }

end:
    fontSetCurrent(oldFont);
}

// Examines inventory item.
//
// 0x472EB8
void PlayerCharacterInventoryDialog::examineItem(Object* critter, Object* item)
{
    int oldFont = fontGetCurrent();
    fontSetCurrent(101);

    unsigned char* windowBuffer = windowGetBuffer(gInventoryWindow);
    int pitch = dialogLayout.windowWidth;
    int summaryX = dialogLayout.summaryX;
    int summaryMaxX = summaryX + (INVENTORY_SUMMARY_MAX_X - INVENTORY_SUMMARY_X);

    // Clear item description area.
    unsigned char* backgroundData = background.getData();
    int backgroundWidth = background.getWidth();
    if (backgroundData != nullptr) {
        blitBufferToBuffer(backgroundData + backgroundWidth * INVENTORY_SUMMARY_Y + summaryX,
            INVENTORY_SUMMARY_WIDTH,
            INVENTORY_SUMMARY_HEIGHT,
            backgroundWidth,
            windowBuffer + pitch * INVENTORY_SUMMARY_Y + summaryX,
            pitch);
    }

    // Reset item description lines counter.
    descriptionLine = 0;

    // Render item's name.
    char* itemName = objectGetName(item);
    renderItemDescription(itemName);

    // Increment line counter to accomodate separator below.
    descriptionLine += 1;

    int lineHeight = fontGetLineHeight();

    // Draw separator.
    // SFALL: Fix separator position when item name is longer than one line.
    bufferDrawLine(windowBuffer,
        pitch,
        summaryX,
        (descriptionLine - 1) * lineHeight + lineHeight / 2 + 49,
        summaryMaxX,
        (descriptionLine - 1) * lineHeight + lineHeight / 2 + 49,
        COLOR_GREEN);

    // Examine item.
    objectExamineFunc(critter, item, renderItemDescriptionCallback);

    // Add weight if neccessary.
    int weight = itemGetWeight(item);
    if (weight != 0) {
        MessageListItem messageListItem;
        messageListItem.num = 540;

        if (weight == 1) {
            messageListItem.num = 541;
        }

        if (!messageListGetItem(&gProtoMessageList, &messageListItem)) {
            debugPrint("\nError: Couldn't find message!");
        }

        char formattedText[40];
        snprintf(formattedText, sizeof(formattedText), messageListItem.text, weight);
        renderItemDescription(formattedText);
    }

    fontSetCurrent(oldFont);
}

void InventoryDialogBase::contextMenuTick()
{
}

void InventoryDialogBase::contextMenuLook(Object* item)
{
    objectLookAtFunc(gLeftInventoryPath.root(), item, gInventoryPrintItemDescriptionHandler);
}

void InventoryDialogBase::contextMenuExamine(Object* item)
{
    objectExamineFunc(gLeftInventoryPath.root(), item, gInventoryPrintItemDescriptionHandler);
}

void InventoryDialogBase::redrawAfterContextMenu()
{
    renderInventory(gLeftInventoryPath.offset(), -1);
}

void TwoPaneInventoryDialog::redrawAfterContextMenu()
{
    renderTargetInventory(gTargetInventoryPath.offset(), -1, gTargetInventoryPath.inventory());
    InventoryDialogBase::redrawAfterContextMenu();
}

void InventoryDialogBase::contextMenuRedraw(int, int)
{
    renderInventory(gLeftInventoryPath.offset(), -1);
    contextMenuRedrawExtra();
    _adjust_fid();
}

void InventoryDialogBase::contextMenuRedrawExtra()
{
}

void TwoPaneInventoryDialog::contextMenuRedraw(int inventoryWindowType, int actionMenuItem)
{
    renderTargetInventory(gTargetInventoryPath.offset(), -1, gTargetInventoryPath.inventory());
    InventoryDialogBase::contextMenuRedraw(inventoryWindowType, actionMenuItem);
}

void BarterDialog::contextMenuRedrawExtra()
{
    redrawTables();
}

void PlayerCharacterInventoryDialog::contextMenuTick()
{
    renderPortraits();
}

void PlayerCharacterInventoryDialog::contextMenuLook(Object* item)
{
    examineItem(gLeftInventoryPath.root(), item);
}

void PlayerCharacterInventoryDialog::contextMenuExamine(Object* item)
{
    examineItem(gLeftInventoryPath.root(), item);
}

void PlayerCharacterInventoryDialog::contextMenuRedraw(int inventoryWindowType, int actionMenuItem)
{
    if (actionMenuItem != GAME_MOUSE_ACTION_MENU_ITEM_LOOK) {
        renderSummary();
    }

    InventoryDialogBase::contextMenuRedraw(inventoryWindowType, actionMenuItem);
}

bool TwoPaneInventoryDialog::canUnloadContextMenuWeapon(Object*) const
{
    return true;
}

bool NPCLootDialog::canUnloadContextMenuWeapon(Object* item) const
{
    return !_gIsSteal || objectGetOwner(item) == gDude;
}

InventoryContextMenuActions PartyMemberLootDialog::lootContextMenuActions(int keyCode,
    Object* item, Object** itemSlot, Object* owner, ItemType itemType, bool isPartyMemberLootInventory)
{
    if (keyCode == PARTY_WEAPON_SLOT_KEY || keyCode == PARTY_ARMOR_SLOT_KEY) {
        // Equipped party items cannot be dropped directly from their slots.
        if (keyCode == PARTY_WEAPON_SLOT_KEY && itemType == ITEM_TYPE_WEAPON && weaponCanBeUnloaded(item)) {
            return { _act_weap2, 3 };
        }
        return { _act_nothing, 2 };
    }

    return NPCLootDialog::lootContextMenuActions(keyCode, item, itemSlot, owner, itemType, isPartyMemberLootInventory);
}

static InventoryContextMenuActions inventoryStandardContextMenuActions(
    Object* item, Object** itemSlot, ItemType itemType, bool allowUse)
{
    if (itemType == ITEM_TYPE_WEAPON && weaponCanBeUnloaded(item)) {
        return { _act_weap, 4 };
    }

    if (itemType == ITEM_TYPE_CONTAINER && itemSlot != nullptr) {
        return { _act_no_use, 3 };
    }

    if (allowUse && (_obj_action_can_use(item) || _proto_action_can_use_on(item))) {
        return { _act_use, 4 };
    }
    return { _act_no_use, 3 };
}

InventoryContextMenuSelection PlayerCharacterInventoryDialog::contextMenuSelection(int,
    Object* item, Object** itemSlot, Object*, ItemType itemType)
{
    return { inventoryStandardContextMenuActions(item, itemSlot, itemType, true) };
}

static InventoryContextMenuActions inventoryRestrictedContextMenuActions(Object* item, ItemType itemType,
    bool unloadableWeapon, bool canUnloadWeapon)
{
    if (unloadableWeapon) {
        if (!canUnloadWeapon) {
            return { _act_nothing, 2 };
        }
        if (objectGetOwner(item) != gDude) {
            return { _act_weap2, 3 };
        }
        return { _act_weap, 4 };
    }

    // Containers on barter tables cannot be opened.
    Object* owner = objectGetOwner(item);
    if (owner != gDude) {
        if (itemType == ITEM_TYPE_CONTAINER && (owner == gLeftInventoryPath.current() || owner == gTargetInventoryPath.current())) {
            return { _act_just_use, 3 };
        }
        return { _act_nothing, 2 };
    }
    if (itemType == ITEM_TYPE_CONTAINER) {
        return { _act_use, 4 };
    }
    return { _act_no_use, 3 };
}

InventoryContextMenuSelection TwoPaneInventoryDialog::contextMenuSelection(int,
    Object* item, Object**, Object*, ItemType itemType)
{
    bool unloadableWeapon = itemType == ITEM_TYPE_WEAPON && weaponCanBeUnloaded(item);
    bool canUnloadWeapon = !unloadableWeapon || canUnloadContextMenuWeapon(item);
    return { inventoryRestrictedContextMenuActions(item, itemType, unloadableWeapon, canUnloadWeapon) };
}

InventoryContextMenuSelection NPCLootDialog::contextMenuSelection(int keyCode,
    Object* item, Object** itemSlot, Object* owner, ItemType itemType)
{
    bool isPartyMemberLootInventory = owner != gDude && objectIsPartyMember(owner) && critterIsActive(owner);
    return {
        lootContextMenuActions(keyCode, item, itemSlot, owner, itemType, isPartyMemberLootInventory),
        isPartyMemberLootInventory ? owner : nullptr,
    };
}

InventoryContextMenuActions NPCLootDialog::lootContextMenuActions(int keyCode,
    Object* item, Object** itemSlot, Object* owner, ItemType itemType, bool isPartyMemberLootInventory)
{
    if (isPartyMemberLootInventory) {
        return inventoryStandardContextMenuActions(item, itemSlot, itemType, itemType == ITEM_TYPE_DRUG);
    }

    return TwoPaneInventoryDialog::contextMenuSelection(keyCode, item, itemSlot, owner, itemType).actions;
}

InventoryContextMenuSelection UseItemOnNPCDialog::contextMenuSelection(int,
    Object* item, Object**, Object*, ItemType itemType)
{
    bool unloadableWeapon = itemType == ITEM_TYPE_WEAPON && weaponCanBeUnloaded(item);
    return { inventoryRestrictedContextMenuActions(item, itemType, unloadableWeapon, true) };
}

void InventoryDialogBase::removeContextMenuDrug(Object* item, Object** itemSlot, Object* owner, RemoveInventoryObjectHookReason reason)
{
    if (itemSlot != nullptr) {
        *itemSlot = nullptr;
    } else if (itemRemoveWithReason(owner, item, 1, reason) != 0) {
        debugPrint("\nUnable to remove a used drug from its inventory.");
        return;
    }

    _obj_connect(item, gDude->tile, gDude->elevation, nullptr);
    objectDestroy(item);
}

void InventoryDialogBase::useContextMenuDrug(Object* item, Object** itemSlot, Object* owner, Object* drugRecipient)
{
    Object* critter = drugRecipient != nullptr ? drugRecipient : gLeftInventoryPath.root();
    if (drugItemTakeDrug(critter, item) == USE_ITEM_RESULT_REMOVE) {
        removeContextMenuDrug(item, itemSlot, owner, RemoveInventoryObjectHookReason::ConsumeDrug);
    }
}

void NPCLootDialog::useContextMenuDrug(Object* item, Object** itemSlot, Object* owner, Object* drugRecipient)
{
    if (drugRecipient == nullptr) {
        InventoryDialogBase::useContextMenuDrug(item, itemSlot, owner, drugRecipient);
        return;
    }

    if (objectUseItemOnInternal(gDude, drugRecipient, item) == USE_ITEM_RESULT_REMOVE) {
        removeContextMenuDrug(item, itemSlot, owner, RemoveInventoryObjectHookReason::UseDrugOn);
    }
    scriptsExecMapUpdateProc();
}

// 0x47304C
void InventoryDialogBase::openContextMenu(int keyCode, int inventoryWindowType)
{
    InventorySlotSelection slot = resolveItemSlot(keyCode);
    Object* item = slot.item;
    Object** itemSlot = slot.itemSlot;
    Object* owner = slot.owner;
    int quantity = slot.quantity;
    if (quantity == 0) {
        return;
    }

    ItemType itemType = itemGetType(item);

    MouseButtonEvent mouseEvent;
    do {
        sharedFpsLimiter.mark();

        inputGetInput();

        contextMenuTick();

        mouseEvent = mouseGetEvent();
        if ((mouseEvent & MouseButtonEvent::LeftButtonUp) != MouseButtonEvent::None) {
            contextMenuLook(item);
            windowRefresh(gInventoryWindow);
            return;
        }

        renderPresent();
        sharedFpsLimiter.throttle();
    } while ((mouseEvent & MouseButtonEvent::LeftButtonDownRepeat) != MouseButtonEvent::LeftButtonDownRepeat);

    inventorySetCursor(INVENTORY_WINDOW_CURSOR_BLANK);

    unsigned char* windowBuffer = windowGetBuffer(gInventoryWindow);

    int x;
    int y;
    mouseGetPosition(&x, &y);

    InventoryContextMenuSelection selection = contextMenuSelection(keyCode, item, itemSlot, owner, itemType);

    // Keep any locked background art alive through the action and redraw.
    FrmImage backgroundFrmImage;
    int menuItemIndex = presentContextMenu(inventoryWindowType, selection.actions, windowBuffer, x, y, backgroundFrmImage);
    if (menuItemIndex == -1) {
        return;
    }

    redrawAfterContextMenu();

    int actionMenuItem = selection.actions.items[menuItemIndex];
    performContextMenuAction(keyCode, actionMenuItem, item, itemSlot, owner, quantity, itemType, selection.drugRecipient);

    inventorySetCursor(INVENTORY_WINDOW_CURSOR_ARROW);

    contextMenuRedraw(inventoryWindowType, actionMenuItem);
}

int InventoryDialogBase::presentContextMenu(int inventoryWindowType, const InventoryContextMenuActions& actions,
    unsigned char* windowBuffer, int x, int y, FrmImage& backgroundFrmImage)
{
    const InventoryWindowDescription* windowDescription = &(gInventoryWindowDescriptions[inventoryWindowType]);
    auto [windowWidth, windowHeight] = windowSize();

    Rect windowRect;
    windowGetRect(gInventoryWindow, &windowRect);
    int inventoryWindowX = windowRect.left;
    int inventoryWindowY = windowRect.top;

    if (gameMouseRenderActionMenuItems(x, y, actions.items, actions.length,
            windowWidth + inventoryWindowX,
            windowHeight + inventoryWindowY)
        == -1) {
        inventorySetCursor(INVENTORY_WINDOW_CURSOR_ARROW);
        return -1;
    }

    InventoryCursorData* cursorData = &(gInventoryCursorData[INVENTORY_WINDOW_CURSOR_MENU]);

    int offsetX;
    int offsetY;
    artGetRotationOffsets(cursorData->frm, ROTATION_NE, &offsetX, &offsetY);

    Rect rect;
    rect.left = x - inventoryWindowX - cursorData->width / 2 + offsetX;
    rect.top = y - inventoryWindowY - cursorData->height + 1 + offsetY;
    rect.right = rect.left + cursorData->width - 1;
    rect.bottom = rect.top + cursorData->height - 1;

    int menuButtonHeight = cursorData->height;
    if (rect.top + menuButtonHeight > windowHeight) {
        menuButtonHeight = windowHeight - rect.top;
    }

    int btn = buttonCreate(gInventoryWindow,
        rect.left, rect.top, cursorData->width, menuButtonHeight,
        -1, -1, -1, -1,
        cursorData->frmData, cursorData->frmData,
        nullptr, BUTTON_FLAG_TRANSPARENT);
    windowRefreshRect(gInventoryWindow, &rect);

    int menuItemIndex = 0;
    int previousMouseY = y;
    while ((mouseGetEvent() & MouseButtonEvent::LeftButtonUp) == MouseButtonEvent::None) {
        sharedFpsLimiter.mark();

        inputGetInput();

        contextMenuTick();

        int x;
        int y;
        mouseGetPosition(&x, &y);
        if (y - previousMouseY > 10 || previousMouseY - y > 10) {
            if (y >= previousMouseY || menuItemIndex <= 0) {
                if (previousMouseY < y && menuItemIndex < actions.length - 1) {
                    menuItemIndex++;
                }
            } else {
                menuItemIndex--;
            }
            gameMouseHighlightActionMenuItemAtIndex(menuItemIndex);
            windowRefreshRect(gInventoryWindow, &rect);
            previousMouseY = y;
        }

        renderPresent();
        sharedFpsLimiter.throttle();
    }

    buttonDestroy(btn);

    Buffer2D dst { windowBuffer, windowWidth, windowHeight };
    int sourceXOffset;
    ConstBuffer2D background = backgroundBuffer(windowDescription->frmId, backgroundFrmImage, sourceXOffset);
    if (background) {
        blitBuffer2D(background,
            rect.left + sourceXOffset,
            rect.top,
            cursorData->width,
            menuButtonHeight,
            dst,
            rect.left,
            rect.top);
    }

    _mouse_set_position(x, y);
    return menuItemIndex;
}

void InventoryDialogBase::performContextMenuAction(int keyCode, int actionMenuItem,
    Object* item, Object** itemSlot, Object* owner, int quantity, ItemType itemType, Object* drugRecipient)
{
    switch (actionMenuItem) {
    case GAME_MOUSE_ACTION_MENU_ITEM_DROP:
        dropContextMenuItem(keyCode, item, itemSlot, owner, quantity);
        break;
    case GAME_MOUSE_ACTION_MENU_ITEM_LOOK:
        contextMenuExamine(item);
        break;
    case GAME_MOUSE_ACTION_MENU_ITEM_USE:
        useContextMenuItem(keyCode, item, itemSlot, owner, itemType, drugRecipient);
        break;
    case GAME_MOUSE_ACTION_MENU_ITEM_UNLOAD:
        unloadContextMenuItem(item, itemSlot, owner);
        break;
    default:
        break;
    }
}

void InventoryDialogBase::dropContextMenuItem(int keyCode, Object* item, Object** itemSlot, Object* owner, int quantity)
{
    bool inventoryMoveAlreadyChecked = false;
    if (itemSlot != nullptr) {
        if (!scriptHooks_InventoryMove(HOOK_INVENTORYMOVE_GROUND, item, nullptr)) {
            return;
        }

        inventoryMoveAlreadyChecked = true;
        if (itemSlot == &gInventoryArmor) {
            adjustCritterStatsOnArmorChange(gLeftInventoryPath.root(), item, nullptr);
        }
        itemAdd(owner, item, 1);
        quantity = 1;
        *itemSlot = nullptr;
    }

    if (ProtoId(item) == ItemProtoTypeId::Money) {
        if (quantity > 1) {
            quantity = inventoryQuantitySelect(INVENTORY_WINDOW_TYPE_MOVE_ITEMS, item, quantity);
        } else {
            quantity = 1;
        }

        if (quantity > 0) {
            if (quantity == 1) {
                if (inventoryMoveAlreadyChecked || scriptHooks_InventoryMove(HOOK_INVENTORYMOVE_GROUND, item, nullptr)) {
                    itemSetMoney(item, 1);
                    objectDrop(owner, item);
                }
            } else {
                if (itemRemoveWithReason(owner, item, quantity - 1, RemoveInventoryObjectHookReason::InventoryDropCaps) == 0) {
                    InventorySlotSelection slot = resolveItemSlot(keyCode);
                    Object* item2 = slot.item;
                    itemSlot = slot.itemSlot;
                    owner = slot.owner;
                    if (slot.quantity != 0) {
                        if (scriptHooks_InventoryMove(HOOK_INVENTORYMOVE_GROUND, item2, nullptr)) {
                            itemSetMoney(item2, quantity);
                            objectDrop(owner, item2);
                        } else {
                            itemAdd(owner, item, quantity - 1);
                        }
                    } else {
                        itemAdd(owner, item, quantity - 1);
                    }
                }
            }
        }
    } else if (explosiveIsActiveExplosive(item)) {
        if (inventoryMoveAlreadyChecked || scriptHooks_InventoryMove(HOOK_INVENTORYMOVE_GROUND, item, nullptr)) {
            droppedExplosive = true;
            droppedExplosiveOwner = owner;
            objectDrop(owner, item);
        }
    } else {
        if (quantity > 1) {
            quantity = inventoryQuantitySelect(INVENTORY_WINDOW_TYPE_MOVE_ITEMS, item, quantity);

            for (int index = 0; index < quantity; index++) {
                InventorySlotSelection slot = resolveItemSlot(keyCode);
                item = slot.item;
                itemSlot = slot.itemSlot;
                owner = slot.owner;
                if (slot.quantity != 0) {
                    if (scriptHooks_InventoryMove(HOOK_INVENTORYMOVE_GROUND, item, nullptr)) {
                        objectDrop(owner, item);
                    }
                }
            }
        } else {
            if (inventoryMoveAlreadyChecked || scriptHooks_InventoryMove(HOOK_INVENTORYMOVE_GROUND, item, nullptr)) {
                objectDrop(owner, item);
            }
        }
    }
}

void InventoryDialogBase::useContextMenuItem(int keyCode, Object* item, Object** itemSlot,
    Object* owner, ItemType itemType, Object* drugRecipient)
{
    switch (itemType) {
    case ITEM_TYPE_CONTAINER:
        enterContainer(keyCode);
        break;
    case ITEM_TYPE_DRUG: {
        useContextMenuDrug(item, itemSlot, owner, drugRecipient);
        interfaceRenderHitPoints(true);
        break;
    }
    case ITEM_TYPE_WEAPON:
    case ITEM_TYPE_MISC: {
        if (itemSlot == nullptr) {
            itemRemoveWithReason(owner, item, 1, RemoveInventoryObjectHookReason::UseObj);
        }

        UseItemResultCode useResult;
        if (_obj_action_can_use(item)) {
            useResult = objectUseItemInternal(gLeftInventoryPath.root(), item);
        } else {
            useResult = objectUseItemOnInternal(gLeftInventoryPath.root(), gLeftInventoryPath.root(), item);
        }

        if (useResult == USE_ITEM_RESULT_REMOVE) {
            if (itemSlot != nullptr) {
                *itemSlot = nullptr;
            }

            _obj_connect(item, gDude->tile, gDude->elevation, nullptr);
            objectDestroy(item);
        } else {
            if (itemSlot == nullptr) {
                itemAdd(owner, item, 1);
            }
        }
        break;
    }
    default:
        break;
    }
}

static void inventoryNotifyContextMenuWeaponUnloaded()
{
    if (gActiveLootDialog != nullptr) {
        gActiveLootDialog->onContextMenuWeaponUnloaded();
    }
}

void InventoryDialogBase::unloadContextMenuItem(Object* item, Object** itemSlot, Object* owner)
{
    if (itemSlot == nullptr) {
        itemRemoveWithReason(owner, item, 1, RemoveInventoryObjectHookReason::UnloadWeapon);
    }

    inventoryUnloadWeaponToOwner(owner, item);

    if (itemSlot == nullptr) {
        itemAdd(owner, item, 1);
    }
    inventoryNotifyContextMenuWeaponUnloaded();
}

// 0x473904
int inventoryOpenLooting(Object* looter, Object* target)
{
    // Party membership can change while a stealing dialog is open.
    if (_gIsSteal) {
        PartyMemberLootDialog dialog(looter, target);
        dialog.run();
    } else {
        NPCLootDialog dialog(looter, target);
        dialog.run();
    }
    return 0;
}

void NPCLootDialog::run()
{
    ScopedActiveDialog<NPCLootDialog> activeDialog(gActiveLootDialog, *this);
    InventoryDialogBase::run();
}

bool NPCLootDialog::open()
{
    if (looter != _inven_dude) {
        return false;
    }

    const FrmId targetFrmId = targetObject;
    if (targetFrmId.objectType() == OBJ_TYPE_CRITTER && critterFlagCheck(targetObject, CRITTER_NO_STEAL)) {
        inventoryDisplayMessage(50); // You can't find anything to take from that.
        return false;
    }

    if (targetFrmId.objectType() == OBJ_TYPE_ITEM && itemGetType(targetObject) == ITEM_TYPE_CONTAINER) {
        if (targetObject->frame == 0) {
            CacheEntry* handle;
            Art* frm = artLock(targetFrmId, &handle);
            if (frm != nullptr) {
                int frameCount = artGetFrameCount(frm);
                artUnlock(handle);
                if (frameCount > 1) {
                    return false;
                }
            }
        }
    }

    int sid = -1;
    if (!_gIsSteal && objectGetSid(targetObject, &sid) != -1) {
        scriptSetObjects(sid, looter, nullptr);
        scriptExecProc(sid, SCRIPT_PROC_PICKUP);

        Script* script;
        if (scriptGetScript(sid, &script) != -1) {
            if (script->scriptOverrides) {
                return false;
            }
        }
    }

    if (inventoryCommonInit(uiWasDisabled) == -1) {
        return false;
    }

    if (objectCreateWithFrmIdProtoId(&hiddenBox, FrmId::Empty(), ItemProtoTypeId::JesseContainer) == -1) {
        debugPrint("\nUnable to create the loot hidden-item container.");
        inventoryCommonFree(uiWasDisabled);
        return false;
    }

    setupInventory();
    targetEquipped = _gIsSteal ? &stealTargetEquipped : nullptr;
    lootBaseTarget = nullptr;
    setLootTarget(targetObject);
    createPartySlotButtons();

    auto makeButton = [&](int x, int y, int keyCode) {
        int upFrmId = INVENTORY_ARROW_FRM_LEFT_ARROW_UP;
        int downFrmId = INVENTORY_ARROW_FRM_LEFT_ARROW_DOWN;
        if (keyCode == KEY_ARROW_RIGHT || keyCode == KEY_PAGE_DOWN) {
            upFrmId = INVENTORY_ARROW_FRM_RIGHT_ARROW_UP;
            downFrmId = INVENTORY_ARROW_FRM_RIGHT_ARROW_DOWN;
        }
        int btn = buttonCreateWithFrm(gInventoryWindow,
            x, y, -1, -1, -1, keyCode,
            kInventoryArrowFrmIds[upFrmId],
            kInventoryArrowFrmIds[downFrmId]);
        if (btn != -1) {
            buttonSetCallbacks(btn, _gsound_red_butt_press, _gsound_red_butt_release);
        }
    };

    if (!_gIsSteal) {
        if (FrmId(targetObject).objectType() == OBJ_TYPE_CRITTER) {
            critterCount = objectListCreate(targetObject->tile, targetObject->elevation, OBJ_TYPE_CRITTER, &critters);
            int endIndex = critterCount - 1;
            for (int index = 0; index < critterCount; index++) {
                Object* critter = critters[index];
                if ((critter->data.critter.combat.results & (DAM_DEAD | DAM_KNOCKED_OUT)) == 0) {
                    critters[index] = critters[endIndex];
                    critters[endIndex] = critter;
                    critterCount--;
                    index--;
                    endIndex--;
                } else {
                    critterIndex++;
                }
            }

            if (critterCount == 1) {
                objectListFree(critters);
                critterCount = 0;
            }

            if (critterCount > 1) {
                makeButton(dialogLayout.prevCritterButtonX, INVENTORY_LOOT_CRITTER_TOGGLE_Y, KEY_PAGE_UP);
                makeButton(dialogLayout.nextCritterButtonX, INVENTORY_LOOT_CRITTER_TOGGLE_Y, KEY_PAGE_DOWN);

                for (int index = 0; index < critterCount; index++) {
                    if (targetObject == critters[index]) {
                        critterIndex = index;
                    }
                }
            }
        }
    }

    // Party member navigation: in normal looting left-side arrows and Left/Right
    // switch whose inventory is shown on the left pane. In party quick-loot,
    // Left/Right instead cycles the active right-side party target.
    playerObj = _inven_dude;
    savedDudeFrmId = gInventoryWindowDudeFrmId;
    bool switchActivePartyTarget = preparePartyNavigation();
    if (switchActivePartyTarget && partyNavigator.canCycle()) {
        makeButton(dialogLayout.prevCritterButtonX, INVENTORY_LOOT_CRITTER_TOGGLE_Y, KEY_ARROW_LEFT);
        makeButton(dialogLayout.nextCritterButtonX, INVENTORY_LOOT_CRITTER_TOGGLE_Y, KEY_ARROW_RIGHT);
    } else if (partyNavigator.canCycle()) {
        const int btnCenterX = dialogLayout.leftBodyViewX + INVENTORY_BODY_VIEW_WIDTH / 2;

        makeButton(btnCenterX - 20, INVENTORY_LOOT_CRITTER_TOGGLE_Y, KEY_ARROW_LEFT);
        makeButton(btnCenterX, INVENTORY_LOOT_CRITTER_TOGGLE_Y, KEY_ARROW_RIGHT);
    }

    renderPanes();
    gInventoryWindowDudeRotationTimestamp = 0;
    renderPortraits(FrmId(targetObject));
    inventorySetCursor(INVENTORY_WINDOW_CURSOR_HAND);

    // The base enters loot mode after the window and target are ready.
    return true;
}

void NPCLootDialog::cyclePartyTarget(int direction)
{
    if (!partyNavigator.canCycle()) {
        return;
    }

    setPartyNavigationTarget(partyNavigator.cycle(direction));
}

bool NPCLootDialog::preparePartyNavigation()
{
    if (settings.qol.party_loot_and_barter && (!_gIsSteal || objectIsPartyMember(targetObject))) {
        partyNavigator.add(_inven_dude);
        for (Object* pm : get_all_party_members_objects(false)) {
            if (pm != gDude && pm != targetObject) {
                partyNavigator.add(pm);
            }
        }
    }

    partyNavigator.select(_inven_dude);
    return false;
}

bool PartyMemberLootDialog::preparePartyNavigation()
{
    switchActivePartyTarget = settings.qol.party_loot_and_barter
        && _gIsSteal
        && objectIsPartyMember(targetObject);
    if (!switchActivePartyTarget) {
        return NPCLootDialog::preparePartyNavigation();
    }

    for (Object* pm : get_all_party_members_objects(false)) {
        if (pm != _inven_dude) {
            partyNavigator.add(pm);
        }
    }
    partyNavigator.select(targetObject);
    return true;
}

void NPCLootDialog::setPartyNavigationTarget(Object* partyTarget)
{
    setLeftPaneCritter(partyTarget, targetObject, INVENTORY_WINDOW_TYPE_LOOT);
}

void PartyMemberLootDialog::setPartyNavigationTarget(Object* partyTarget)
{
    if (switchActivePartyTarget) {
        targetObject = partyTarget;
        setLootTarget(targetObject);
        refreshAfterTargetChange();
    } else {
        NPCLootDialog::setPartyNavigationTarget(partyTarget);
    }
}

void NPCLootDialog::cycleCritter(int direction)
{
    if (critterCount == 0) {
        return;
    }

    critterIndex = inventoryWrapIndex(critterIndex, critterCount, direction);
    targetObject = critters[critterIndex];
    setLootTarget(targetObject);
    refreshAfterTargetChange();
}

void NPCLootDialog::transferSlot(int slotIndex, bool isPlanting)
{
    InventoryContainerPath& path = isPlanting ? gLeftInventoryPath : gTargetInventoryPath;
    InventoryItem* inventoryItem = path.slot(slotIndex);
    if (inventoryItem == nullptr) {
        return;
    }

    _gStealCount += 1;
    _gStealSize += itemGetSize(gLeftInventoryPath.current());

    int stealXpOverride = -1;
    InventoryMoveResult rc = moveItem(inventoryItem->item, slotIndex, gTargetInventoryPath.current(), isPlanting, &stealXpOverride);
    if (rc == INVENTORY_MOVE_RESULT_CAUGHT_STEALING) {
        isCaughtStealing = true;
    } else if (rc == INVENTORY_MOVE_RESULT_SUCCESS) {
        stealingXp += stealXpOverride >= 0 ? stealXpOverride : stealingXpBonus;
        stealingXpBonus += 10;
    }

    renderPanes();
    renderPortraits(getTargetDisplayFrmId());
}

bool NPCLootDialog::handleFrame()
{
    MessageListItem messageListItem;
    if (_game_user_wants_to_quit != GAME_QUIT_REQUEST_NONE) {
        return false;
    }

    if (isCaughtStealing) {
        return false;
    }

    int keyCode = inputGetInput();
    MouseButtonEvent mouseEvent = mouseGetEvent();
    InventoryTargetScrollerDisplayContext targetScrollerContext { this, gTargetInventoryPath.inventory() };
    InventoryScroller<InventoryDialogBase> lootInventoryScroller {
        { dialogLayout.leftScrollerX, dialogLayout.leftScrollerY, dialogLayout.leftScrollerX + dialogLayout.scrollerWidth, dialogLayout.leftScrollerY + dialogLayout.scrollerHeight },
        &(gLeftInventoryPath.offset()),
        dialogLayout.columns,
        visibleSlots,
        gLeftInventoryPath.inventory()->length,
        KEY_ARROW_UP,
        KEY_ARROW_DOWN,
        -1,
        -1,
        -1,
        -1,
        inventoryScrollerRedrawInventory,
        this,
        false,
    };
    InventoryScroller<InventoryTargetScrollerDisplayContext> lootTargetScroller {
        { dialogLayout.rightScrollerX, dialogLayout.rightScrollerY, dialogLayout.rightScrollerX + dialogLayout.scrollerWidth, dialogLayout.rightScrollerY + dialogLayout.scrollerHeight },
        &(gTargetInventoryPath.offset()),
        dialogLayout.columns,
        visibleSlots,
        gTargetInventoryPath.inventory()->length,
        KEY_CTRL_ARROW_UP,
        KEY_CTRL_ARROW_DOWN,
        -1,
        -1,
        -1,
        -1,
        inventoryScrollerRedrawTargetInventory,
        &targetScrollerContext,
        true,
    };

    if (keyCode == KEY_CTRL_Q || keyCode == KEY_CTRL_X || keyCode == KEY_F10) {
        showQuitConfirmationDialog();
    }

    if (_game_user_wants_to_quit != GAME_QUIT_REQUEST_NONE) {
        return false;
    }

    if (keyCode == 2502 || keyCode == KEY_LOWERCASE_A) {
        if (!_gIsSteal) {
            if (keyCode == KEY_LOWERCASE_A) {
                soundPlayFile("ib1p1xx1");
            }
            int maxCarryWeight = critterGetStat(_inven_dude, STAT_CARRY_WEIGHT);
            int currentWeight = objectGetInventoryWeight(_inven_dude);
            int newInventoryWeight = objectGetInventoryWeight(targetObject);
            if (newInventoryWeight <= maxCarryWeight - currentWeight) {
                itemMoveAll(targetObject, _inven_dude);
                renderPanes();
            } else {
                // Sorry, you cannot carry that much.
                messageListItem.num = 31;
                if (messageListGetItem(&gInventoryMessageList, &messageListItem)) {
                    showDialogBox(messageListItem.text, nullptr, 0, 169, 117, COLOR_AMBER, nullptr, COLOR_AMBER, 0);
                }
            }
        }

        // change selected party member
    } else if (keyCode == KEY_ARROW_LEFT) {
        cyclePartyTarget(-1);
    } else if (keyCode == KEY_ARROW_RIGHT) {
        cyclePartyTarget(1);
    } else if (keyCode == KEY_PAGE_UP) {
        cycleCritter(-1);
    } else if (keyCode == KEY_PAGE_DOWN) {
        cycleCritter(1);
    } else if (keyCode >= 2500 && keyCode <= 2501) {
        exitContainer(keyCode);
    } else {
        lootInventoryScroller.handleInput(keyCode, mouseEvent);
        lootTargetScroller.handleInput(keyCode, mouseEvent);

        if ((mouseEvent & MouseButtonEvent::RightButtonDown) != MouseButtonEvent::None) {
            if (gInventoryCursor == INVENTORY_WINDOW_CURSOR_HAND) {
                inventorySetCursor(INVENTORY_WINDOW_CURSOR_ARROW);
            } else {
                inventorySetCursor(INVENTORY_WINDOW_CURSOR_HAND);
            }
        } else if ((mouseEvent & MouseButtonEvent::LeftButtonDown) != MouseButtonEvent::None) {
            if (keyCode >= 1000 && keyCode < 1000 + visibleSlots) {
                if (gInventoryCursor == INVENTORY_WINDOW_CURSOR_ARROW) {
                    openContextMenu(keyCode, INVENTORY_WINDOW_TYPE_LOOT);
                } else {
                    transferSlot(keyCode - 1000, true);
                    keyCode = -1;
                }
            } else if (keyCode >= 2000 && keyCode < 2000 + visibleSlots) {
                if (gInventoryCursor == INVENTORY_WINDOW_CURSOR_ARROW) {
                    openContextMenu(keyCode, INVENTORY_WINDOW_TYPE_LOOT);
                } else {
                    transferSlot(keyCode - 2000, false);
                }
            } else {
                handleSpecialSlotClick(keyCode);
            }
        }
    }

    return keyCode != KEY_ESCAPE;
}

void NPCLootDialog::close()
{
    MessageListItem messageListItem;
    int sid = -1;
    if (critterCount != 0) {
        objectListFree(critters);
    }

    if (_gIsSteal) {
        critterRestoreEquipped(targetObject, stealTargetEquipped);
    }

    itemMoveAll(hiddenBox, targetObject);
    objectDestroy(hiddenBox, nullptr);

    if (_gIsSteal && !isCaughtStealing && stealingXp > 0 && !objectIsPartyMember(targetObject)) {
        stealingXp = std::min(300 - skillGetValue(looter, SKILL_STEAL), stealingXp);
        debugPrint("\n[[[%d]]]", 300 - skillGetValue(looter, SKILL_STEAL));

        // SFALL: Display actual xp received.
        int xpGained;
        pcAddExperience(stealingXp, &xpGained);

        // You gain %d experience points for successfully using your Steal skill.
        messageListItem.num = 29;
        if (messageListGetItem(&gInventoryMessageList, &messageListItem)) {
            char formattedText[200];
            snprintf(formattedText, sizeof(formattedText), messageListItem.text, xpGained);
            displayMonitorAddMessage(formattedText);
        }
    }

    targetEquippedWeight = 0;
    resetTargetState();
    gInventoryWindowDudeFrmId = savedDudeFrmId;

    exitInventory();
    _inven_dude = playerObj;

    // NOTE: Uninline.
    inventoryCommonFree(uiWasDisabled);

    if (_gIsSteal && isCaughtStealing && _gStealCount > 0 && objectGetSid(targetObject, &sid) != -1) {
        scriptSetObjects(sid, looter, nullptr);
        scriptExecProc(sid, SCRIPT_PROC_PICKUP);

        // TODO: Looks like inlining, script is not used.
        Script* script;
        scriptGetScript(sid, &script);
    }
}

// 0x4746A0
int inventoryOpenStealing(Object* thief, Object* target)
{
    if (thief == target) {
        return -1;
    }

    _gIsSteal = ProtoId(thief).objectType() == OBJ_TYPE_CRITTER && critterIsActive(target);
    _gStealCount = 0;
    _gStealSize = 0;

    int rc = inventoryOpenLooting(thief, target);

    _gIsSteal = 0;
    _gStealCount = 0;
    _gStealSize = 0;

    return rc;
}

// 0x474708
// note: this is looting and stealing, not the inventory screen
InventoryMoveResult NPCLootDialog::moveItem(Object* item, int slotIndex, Object* targetObj, bool isPlanting, int* stealXpOverridePtr)
{
    assert(stealXpOverridePtr != nullptr);
    *stealXpOverridePtr = -1;

    bool needRefresh = true;

    Rect rect;

    int quantity;
    if (isPlanting) {
        rect.left = getSlotX(false, slotIndex);
        rect.top = getSlotY(slotIndex);

        InventoryItem* inventoryItem = &(gLeftInventoryPath.inventory()->items[gLeftInventoryPath.inventory()->length - (slotIndex + gLeftInventoryPath.offset() + 1)]);
        quantity = inventoryItem->quantity;
        if (quantity > 1) {
            renderInventory(gLeftInventoryPath.offset(), slotIndex);
            needRefresh = false;
        }
    } else {
        rect.left = getSlotX(true, slotIndex);
        rect.top = getSlotY(slotIndex);

        InventoryItem* inventoryItem = &(gTargetInventoryPath.inventory()->items[gTargetInventoryPath.inventory()->length - (slotIndex + gTargetInventoryPath.offset() + 1)]);
        quantity = inventoryItem->quantity;
        if (quantity > 1) {
            renderTargetInventory(gTargetInventoryPath.offset(), slotIndex, gTargetInventoryPath.inventory());
            windowRefresh(gInventoryWindow);
            needRefresh = false;
        }
    }

    if (needRefresh) {
        unsigned char* windowBuffer = windowGetBuffer(gInventoryWindow);

        unsigned char* backgroundData = background.getData();
        int backgroundWidth = background.getWidth();
        if (backgroundData != nullptr) {
            blitBufferToBuffer(backgroundData + backgroundWidth * rect.top + rect.left,
                INVENTORY_SLOT_WIDTH,
                INVENTORY_SLOT_HEIGHT,
                backgroundWidth,
                windowBuffer + dialogLayout.windowWidth * rect.top + rect.left,
                dialogLayout.windowWidth);
        }

        rect.right = rect.left + INVENTORY_SLOT_WIDTH - 1;
        rect.bottom = rect.top + INVENTORY_SLOT_HEIGHT - 1;
        windowRefreshRect(gInventoryWindow, &rect);
    }

    bool immediate = dragItem(item);

    InventoryMoveResult result = INVENTORY_MOVE_RESULT_FAILED;

    if (isPlanting) {
        if (!immediate && tryEquipPartyItem(item, true)) {
            result = INVENTORY_MOVE_RESULT_SUCCESS;
        } else if (immediate || mouseHitTestScroller(true)) {
            int quantityToMove = quantity;
            if (quantity > 1 && !immediate) {
                quantityToMove = inventoryQuantitySelect(INVENTORY_WINDOW_TYPE_MOVE_ITEMS, item, quantity);
            }

            if (quantityToMove != -1) {
                bool skipMove = false;
                if (_gIsSteal && _inven_dude == gDude) {
                    SkillStealResult stealResult = skillsPerformStealing(_inven_dude, targetObj, item, quantityToMove, true, stealXpOverridePtr);
                    if (stealResult == SkillStealResult::Caught) {
                        result = INVENTORY_MOVE_RESULT_CAUGHT_STEALING;
                    } else if (stealResult == SkillStealResult::Fail) {
                        skipMove = true;
                    }
                }

                if (!skipMove && result != INVENTORY_MOVE_RESULT_CAUGHT_STEALING) {
                    if (itemMove(_inven_dude, targetObj, item, quantityToMove) != -1) {
                        result = INVENTORY_MOVE_RESULT_SUCCESS;
                    } else {
                        inventoryDisplayMessage(26); // There is no space left for that item.
                    }
                }
            }
        }
    } else {
        if (!immediate && tryReloadPartyWeapon(item, quantity, slotIndex)) {
            result = INVENTORY_MOVE_RESULT_SUCCESS;
        } else if (!immediate && tryEquipPartyItem(item, false)) {
            result = INVENTORY_MOVE_RESULT_SUCCESS;
        } else if (immediate || mouseHitTestScroller(false)) {
            int quantityToMove = quantity;
            if (quantity > 1 && !immediate) {
                quantityToMove = inventoryQuantitySelect(INVENTORY_WINDOW_TYPE_MOVE_ITEMS, item, quantity);
            }

            if (quantityToMove != -1) {
                bool skipMove = false;
                if (_gIsSteal && _inven_dude == gDude) {
                    SkillStealResult stealResult = skillsPerformStealing(_inven_dude, targetObj, item, quantityToMove, false, stealXpOverridePtr);
                    if (stealResult == SkillStealResult::Caught) {
                        result = INVENTORY_MOVE_RESULT_CAUGHT_STEALING;
                    } else if (stealResult == SkillStealResult::Fail) {
                        skipMove = true;
                    }
                }

                if (!skipMove && result != INVENTORY_MOVE_RESULT_CAUGHT_STEALING) {
                    if (itemMove(targetObj, _inven_dude, item, quantityToMove) == 0) {
                        if ((item->flags & OBJECT_IN_RIGHT_HAND) != OBJECT_NONE) {
                            targetObj->fid = FrmId(targetObj, WeaponAnimation::None, targetObj->rotation + 1).fid();
                        }

                        targetObj->flags &= ~OBJECT_EQUIPPED;

                        result = INVENTORY_MOVE_RESULT_SUCCESS;
                    } else {
                        inventoryDisplayMessage(25); // You cannot pick that up. You are at your maximum weight capacity.
                    }
                }
            }
        }
    }

    inventorySetCursor(INVENTORY_WINDOW_CURSOR_HAND);

    return result;
}

// TODO: move barter related code to separate file

// Calculates value of NPC/barterer (request) and player (offer) tables.
//
// 0x474B2C barter_compute_value
std::pair<int, int> BarterDialog::computeTablesValue(Object* dude, Object* npc, bool offerButton)
{
    assert(!gGameDialogSpeakerIsPartyMember);

    const int rawValue = objectGetCost(bartererTable);
    const int caps = itemGetTotalCaps(bartererTable);
    const int offerValue = objectGetCost(playerTable);

    BarterPriceContext ctx { dude, npc, bartererTable, playerTable, 0, offerValue, rawValue, caps, offerButton, false };

    const int valueMinusCaps = rawValue - caps;
    double perkBonus = 0.0;
    if (dude == gDude) {
        if (perkHasRank(gDude, PERK_MASTER_TRADER)) {
            perkBonus = perkGetMasterTraderBonus();
        }
    }

    const int partyBarter = partyGetBestSkillValue(SKILL_BARTER);
    const int npcBarter = skillGetValue(npc, SKILL_BARTER);

    // TODO: Check in debugger, complex math, probably uses floats, not doubles.
    double barterModMult = (finalModifier + 100.0 - perkBonus) * 0.01;
    const double balancedCost = (160.0 + npcBarter) / (160.0 + partyBarter) * (valueMinusCaps * 2.0);
    if (barterModMult < 0) {
        // TODO: Probably 0.01 as float.
        barterModMult = 0.0099999998;
    }

    ctx.value = static_cast<int>(barterModMult * balancedCost + caps);
    scriptHooks_BarterPrice(&ctx);

    return { ctx.value, ctx.offerValue };
}

// Calculates weight of NPC (request) and player (offer) tables. Used when bartering with party members.
std::pair<int, int> BarterDialog::computeTablesWeight(Object* dude, Object* npc)
{
    assert(gGameDialogSpeakerIsPartyMember);
    const int rawValue = objectGetCost(bartererTable);
    const int caps = itemGetTotalCaps(bartererTable);
    const int offerValue = objectGetCost(playerTable);

    BarterPriceContext ctx { dude, npc, bartererTable, playerTable, 0, offerValue, rawValue, caps, false, true };

    // Hook is invoked but return values are not used. This matches sfall behavior.
    scriptHooks_BarterPrice(&ctx);

    return { objectGetInventoryWeight(bartererTable), objectGetInventoryWeight(playerTable) };
}

// 0x474C50 barter_attempt_transaction
int BarterDialog::attemptTransaction(Object* dude, Object* offerTable, Object* npc, Object* barterTable)
{
    MessageListItem messageListItem;

    // SFALL: Fix for being unable to sell/give items in the barter screen when
    // the player/party member is overloaded: a table that weighs nothing (the
    // player or the party member takes nothing) always fits.
    int weightAvailable = critterGetStat(dude, STAT_CARRY_WEIGHT) - objectGetInventoryWeight(dude);
    int barterTableWeight = objectGetInventoryWeight(barterTable);
    if (barterTableWeight != 0 && barterTableWeight > weightAvailable) {
        // Sorry, you cannot carry that much.
        messageListItem.num = 31;
        if (messageListGetItem(&gInventoryMessageList, &messageListItem)) {
            gameDialogRenderSupplementaryMessage(messageListItem.text);
        }
        return -1;
    }

    if (gGameDialogSpeakerIsPartyMember) {
        int npcWeightAvailable = critterGetStat(npc, STAT_CARRY_WEIGHT) - objectGetInventoryWeight(npc);
        int offerTableWeight = objectGetInventoryWeight(offerTable);
        if (offerTableWeight != 0 && offerTableWeight > npcWeightAvailable) {
            // Sorry, that's too much to carry.
            messageListItem.num = 32;
            if (messageListGetItem(&gInventoryMessageList, &messageListItem)) {
                gameDialogRenderSupplementaryMessage(messageListItem.text);
            }
            return -1;
        }
    } else {
        bool badOffer = false;
        if (offerTable->data.inventory.length == 0) {
            badOffer = true;
        } else {
            if (itemCanSellUsedGeiger()) {
                // SFALL: Fix for being unable to sell used geiger counters or
                // stealth boys: active ones in the offer are turned off. The
                // original checked the offer table's own pid, so nothing
                // active could be sold.
                Object* queuedItem;
                while ((queuedItem = itemGetQueued(offerTable)) != nullptr) {
                    ProtoId queuedItemProtoId = ProtoId(queuedItem);
                    if (queuedItemProtoId != ItemProtoTypeId::ActivatedGeigerCounter && queuedItemProtoId != ItemProtoTypeId::ActivatedStealthBoy) {
                        badOffer = true;
                        break;
                    }

                    miscItemTurnOff(queuedItem);
                }
            } else if (itemIsQueued(offerTable)) {
                if (ProtoId(offerTable) != ItemProtoTypeId::GeigerCounter || miscItemTurnOff(offerTable) == -1) {
                    badOffer = true;
                }
            }
        }

        if (!badOffer) {
            auto [requestValue, offerValue] = computeTablesValue(dude, npc, true);
            if (requestValue > offerValue) {
                badOffer = true;
            }
        }

        if (badOffer) {
            // No, your offer is not good enough.
            messageListItem.num = 28;
            if (messageListGetItem(&gInventoryMessageList, &messageListItem)) {
                gameDialogRenderSupplementaryMessage(messageListItem.text);
            }
            return -1;
        }
    }

    itemMoveAll(barterTable, dude);
    itemMoveAll(offerTable, npc);
    return 0;
}

int BarterDialog::getMovedQuantity(Object* item, int maxQuantity, bool fromPlayer, bool fromInventory, bool immediate)
{
    if (maxQuantity <= 1) {
        return maxQuantity;
    }

    int suggestedValue = 1;
    if (ProtoId(item) == ItemProtoTypeId::Money && !gGameDialogSpeakerIsPartyMember) {
        // Calculate change money automatically
        auto [totalCostNpc, totalCostPlayer] = computeTablesValue(gDude, gTargetInventoryPath.root());
        // Actor's balance: negative - the actor must add money to balance the tables and vice versa
        int balance = fromPlayer ? totalCostPlayer - totalCostNpc : totalCostNpc - totalCostPlayer;

        if ((balance < 0 && fromInventory) || (balance > 0 && !fromInventory)) {
            suggestedValue = std::min(std::abs(balance), maxQuantity);
            if (immediate) {
                return suggestedValue;
            }
        }
    }

    if (immediate) {
        return maxQuantity;
    }

    return inventoryQuantitySelect(INVENTORY_WINDOW_TYPE_MOVE_ITEMS, item, maxQuantity, suggestedValue);
}

bool InventoryDialogBase::dragItem(Object* item)
{
    const Uint8* keyboardState = SDL_GetKeyboardState(nullptr);
    bool immediate = keyboardState[SDL_SCANCODE_LCTRL] || keyboardState[SDL_SCANCODE_RCTRL];
    if (immediate) {
        soundPlayFile("iputdown");
        // prevent item look from occuring after immediate move
        currentHoveredSlotKey = -1;
        return true;
    }

    FrmImage itemInventoryFrmImage;
    const FrmId itemInventoryFrmId = itemGetInventoryFrmId(item);
    if (itemInventoryFrmImage.lock(itemInventoryFrmId)) {
        int width = itemInventoryFrmImage.getWidth();
        int height = itemInventoryFrmImage.getHeight();
        unsigned char* data = itemInventoryFrmImage.getData();
        mouseSetFrame(data, width, height, width, width / 2, height / 2, 0);
        soundPlayFile("ipickup1");
    }

    do {
        sharedFpsLimiter.mark();

        inputGetInput();

        renderPresent();
        sharedFpsLimiter.throttle();
    } while ((mouseGetEvent() & MouseButtonEvent::LeftButtonRepeat) != MouseButtonEvent::None);

    if (itemInventoryFrmImage.isLocked()) {
        itemInventoryFrmImage.unlock();
        soundPlayFile("iputdown");
    }

    return false;
}

// 0x474DAC barter_move_inventory
void BarterDialog::moveToTable(Object* item, int quantity, int slotIndex, int indexOffset, Object* npc, Object* sourceTable, bool fromDude)
{
    Rect rect;
    if (fromDude) {
        rect.left = 31;
        rect.top = INVENTORY_SLOT_HEIGHT * slotIndex + 31;
    } else {
        rect.left = 389;
        rect.top = INVENTORY_SLOT_HEIGHT * slotIndex + 31;
    }

    if (quantity > 1) {
        if (fromDude) {
            renderInventory(indexOffset, slotIndex);
        } else {
            renderTargetInventory(indexOffset, slotIndex, gTargetInventoryPath.inventory());
        }
    } else {
        unsigned char* dest = windowGetBuffer(gInventoryWindow);
        unsigned char* src = windowGetBuffer(win);

        int pitch = INVENTORY_TRADE_BACKGROUND_WINDOW_WIDTH;
        blitBufferToBuffer(src + pitch * rect.top + rect.left + INVENTORY_TRADE_WINDOW_OFFSET, INVENTORY_SLOT_WIDTH, INVENTORY_SLOT_HEIGHT, pitch, dest + INVENTORY_TRADE_WINDOW_WIDTH * rect.top + rect.left, INVENTORY_TRADE_WINDOW_WIDTH);

        rect.right = rect.left + INVENTORY_SLOT_WIDTH - 1;
        rect.bottom = rect.top + INVENTORY_SLOT_HEIGHT - 1;
        windowRefreshRect(gInventoryWindow, &rect);
    }

    bool immediate = dragItem(item);

    if (fromDude) {
        if (immediate || mouseHitTestInWindow(gInventoryWindow, INVENTORY_TRADE_INNER_LEFT_SCROLLER_TRACKING_X, INVENTORY_TRADE_INNER_LEFT_SCROLLER_TRACKING_Y, INVENTORY_TRADE_INNER_LEFT_SCROLLER_TRACKING_MAX_X, INVENTORY_SLOT_HEIGHT * visibleSlots + INVENTORY_TRADE_INNER_LEFT_SCROLLER_TRACKING_Y)) {
            int quantityToMove = getMovedQuantity(item, quantity, true, true, immediate);
            if (quantityToMove != -1) {
                if (itemMoveForce(_inven_dude, sourceTable, item, quantityToMove) == -1) {
                    inventoryDisplayMessage(26); // There is no space left for that item.
                }
            }
        }
    } else {
        if (immediate || mouseHitTestInWindow(gInventoryWindow, INVENTORY_TRADE_INNER_RIGHT_SCROLLER_TRACKING_X, INVENTORY_TRADE_INNER_RIGHT_SCROLLER_TRACKING_Y, INVENTORY_TRADE_INNER_RIGHT_SCROLLER_TRACKING_MAX_X, INVENTORY_SLOT_HEIGHT * visibleSlots + INVENTORY_TRADE_INNER_RIGHT_SCROLLER_TRACKING_Y)) {
            int quantityToMove = getMovedQuantity(item, quantity, false, true, immediate);
            if (quantityToMove != -1) {
                if (itemMoveForce(npc, sourceTable, item, quantityToMove) == -1) {
                    inventoryDisplayMessage(25); // You cannot pick that up. You are at your maximum weight capacity.
                }
            }
        }
    }

    inventorySetCursor(INVENTORY_WINDOW_CURSOR_HAND);
}

// 0x475070 barter_move_from_table_inventory
void BarterDialog::moveFromTable(Object* item, int quantity, int slotIndex, Object* npc, Object* sourceTable, bool fromDude)
{
    Rect rect;
    if (fromDude) {
        rect.left = INVENTORY_TRADE_INNER_LEFT_SCROLLER_X_PAD;
        rect.top = INVENTORY_SLOT_HEIGHT * slotIndex + INVENTORY_TRADE_INNER_LEFT_SCROLLER_Y_PAD;
    } else {
        rect.left = INVENTORY_TRADE_INNER_RIGHT_SCROLLER_X_PAD;
        rect.top = INVENTORY_SLOT_HEIGHT * slotIndex + INVENTORY_TRADE_INNER_RIGHT_SCROLLER_Y_PAD;
    }

    if (quantity > 1) {
        if (fromDude) {
            displayTables(sourceTable, nullptr, slotIndex);
        } else {
            displayTables(nullptr, sourceTable, slotIndex);
        }
    } else {
        unsigned char* dest = windowGetBuffer(gInventoryWindow);
        unsigned char* src = windowGetBuffer(win);

        int pitch = INVENTORY_TRADE_BACKGROUND_WINDOW_WIDTH;
        blitBufferToBuffer(src + pitch * rect.top + rect.left + INVENTORY_TRADE_WINDOW_OFFSET, INVENTORY_SLOT_WIDTH, INVENTORY_SLOT_HEIGHT, pitch, dest + INVENTORY_TRADE_WINDOW_WIDTH * rect.top + rect.left, INVENTORY_TRADE_WINDOW_WIDTH);

        rect.right = rect.left + INVENTORY_SLOT_WIDTH - 1;
        rect.bottom = rect.top + INVENTORY_SLOT_HEIGHT - 1;
        windowRefreshRect(gInventoryWindow, &rect);
    }

    bool immediate = dragItem(item);

    if (fromDude) {
        if (immediate || mouseHitTestInWindow(gInventoryWindow, INVENTORY_TRADE_LEFT_SCROLLER_TRACKING_X, INVENTORY_TRADE_LEFT_SCROLLER_TRACKING_Y, INVENTORY_TRADE_LEFT_SCROLLER_TRACKING_MAX_X, INVENTORY_SLOT_HEIGHT * visibleSlots + INVENTORY_TRADE_LEFT_SCROLLER_TRACKING_Y)) {
            int quantityToMove = getMovedQuantity(item, quantity, true, false, immediate);
            if (quantityToMove != -1) {
                if (itemMoveForce(sourceTable, _inven_dude, item, quantityToMove) == -1) {
                    inventoryDisplayMessage(26); // There is no space left for that item.
                }
            }
        }
    } else {
        if (immediate || mouseHitTestInWindow(gInventoryWindow, INVENTORY_TRADE_RIGHT_SCROLLER_TRACKING_X, INVENTORY_TRADE_RIGHT_SCROLLER_TRACKING_Y, INVENTORY_TRADE_RIGHT_SCROLLER_TRACKING_MAX_X, INVENTORY_SLOT_HEIGHT * visibleSlots + INVENTORY_TRADE_RIGHT_SCROLLER_TRACKING_Y)) {
            int quantityToMove = getMovedQuantity(item, quantity, false, false, immediate);
            if (quantityToMove != -1) {
                if (itemMoveForce(sourceTable, npc, item, quantityToMove) == -1) {
                    inventoryDisplayMessage(25); // You cannot pick that up. You are at your maximum weight capacity.
                }
            }
        }
    }

    inventorySetCursor(INVENTORY_WINDOW_CURSOR_HAND);
}

// 0x475334 display_table_inventories
void BarterDialog::displayTables(Object* leftTable, Object* rightTable, int draggedSlotIndex)
{
    clampTableOffsets();

    unsigned char* windowBuffer = windowGetBuffer(gInventoryWindow);

    int oldFont = fontGetCurrent();
    fontSetCurrent(101);

    char formattedText[80];
    int rectHeight = fontGetLineHeight() + INVENTORY_SLOT_HEIGHT * visibleSlots;

    auto [requestValue, offerValue] = gGameDialogSpeakerIsPartyMember
        ? computeTablesWeight(gDude, gTargetInventoryPath.root())
        : computeTablesValue(gDude, gTargetInventoryPath.root());

    if (leftTable != nullptr) {
        inventoryUpdateScrollButtons(playerTableScrollUpButton, playerTableScrollDownButton,
            playerTableOffset, leftTable->data.inventory.length, visibleSlots);

        unsigned char* src = windowGetBuffer(win);
        blitBufferToBuffer(src + INVENTORY_TRADE_BACKGROUND_WINDOW_WIDTH * INVENTORY_TRADE_INNER_LEFT_SCROLLER_Y + INVENTORY_TRADE_INNER_LEFT_SCROLLER_X_PAD + INVENTORY_TRADE_WINDOW_OFFSET, INVENTORY_SLOT_WIDTH, rectHeight + 1, INVENTORY_TRADE_BACKGROUND_WINDOW_WIDTH, windowBuffer + INVENTORY_TRADE_WINDOW_WIDTH * INVENTORY_TRADE_INNER_LEFT_SCROLLER_Y + INVENTORY_TRADE_INNER_LEFT_SCROLLER_X_PAD, INVENTORY_TRADE_WINDOW_WIDTH);

        unsigned char* dest = windowBuffer + INVENTORY_TRADE_WINDOW_WIDTH * INVENTORY_TRADE_INNER_LEFT_SCROLLER_Y_PAD + INVENTORY_TRADE_INNER_LEFT_SCROLLER_X_PAD;
        Inventory* inventory = &(leftTable->data.inventory);
        renderSlotGrid(*inventory, playerTableOffset, draggedSlotIndex, visibleSlots, 1, dest, INVENTORY_TRADE_WINDOW_WIDTH);

        if (gGameDialogSpeakerIsPartyMember) {
            MessageListItem messageListItem;
            messageListItem.num = 30;

            if (messageListGetItem(&gInventoryMessageList, &messageListItem)) {
                snprintf(formattedText, sizeof(formattedText), "%s %d", messageListItem.text, offerValue);
            }
        } else {
            snprintf(formattedText, sizeof(formattedText), "$%d", offerValue);
        }

        fontDrawText(windowBuffer + INVENTORY_TRADE_WINDOW_WIDTH * (INVENTORY_SLOT_HEIGHT * visibleSlots + INVENTORY_TRADE_INNER_LEFT_SCROLLER_Y_PAD) + INVENTORY_TRADE_INNER_LEFT_SCROLLER_X_PAD, formattedText, 80, INVENTORY_TRADE_WINDOW_WIDTH, COLOR_WHITE);

        Rect rect;
        rect.left = INVENTORY_TRADE_INNER_LEFT_SCROLLER_X_PAD;
        rect.top = INVENTORY_TRADE_INNER_LEFT_SCROLLER_Y_PAD;
        // NOTE: Odd math, the only way to get 223 is to subtract 2.
        rect.right = INVENTORY_TRADE_INNER_LEFT_SCROLLER_X_PAD + INVENTORY_SLOT_WIDTH_PAD - 2;
        rect.bottom = rect.top + rectHeight;
        windowRefreshRect(gInventoryWindow, &rect);
    }

    if (rightTable != nullptr) {
        inventoryUpdateScrollButtons(bartererTableScrollUpButton, bartererTableScrollDownButton,
            bartererTableOffset, rightTable->data.inventory.length, visibleSlots);

        unsigned char* src = windowGetBuffer(win);
        blitBufferToBuffer(src + INVENTORY_TRADE_BACKGROUND_WINDOW_WIDTH * INVENTORY_TRADE_INNER_RIGHT_SCROLLER_Y + INVENTORY_TRADE_INNER_RIGHT_SCROLLER_X_PAD + INVENTORY_TRADE_WINDOW_OFFSET, INVENTORY_SLOT_WIDTH, rectHeight + 1, INVENTORY_TRADE_BACKGROUND_WINDOW_WIDTH, windowBuffer + INVENTORY_TRADE_WINDOW_WIDTH * INVENTORY_TRADE_INNER_RIGHT_SCROLLER_Y + INVENTORY_TRADE_INNER_RIGHT_SCROLLER_X_PAD, INVENTORY_TRADE_WINDOW_WIDTH);

        unsigned char* dest = windowBuffer + INVENTORY_TRADE_WINDOW_WIDTH * INVENTORY_TRADE_INNER_RIGHT_SCROLLER_Y_PAD + INVENTORY_TRADE_INNER_RIGHT_SCROLLER_X_PAD;
        Inventory* inventory = &(rightTable->data.inventory);
        renderSlotGrid(*inventory, bartererTableOffset, draggedSlotIndex, visibleSlots, 1, dest, INVENTORY_TRADE_WINDOW_WIDTH);

        if (gGameDialogSpeakerIsPartyMember) {
            MessageListItem messageListItem;
            messageListItem.num = 30;

            if (messageListGetItem(&gInventoryMessageList, &messageListItem)) {
                snprintf(formattedText, sizeof(formattedText), "%s %d", messageListItem.text, requestValue);
            }
        } else {
            snprintf(formattedText, sizeof(formattedText), "$%d", requestValue);
        }

        fontDrawText(windowBuffer + INVENTORY_TRADE_WINDOW_WIDTH * (INVENTORY_SLOT_HEIGHT * visibleSlots + INVENTORY_TRADE_INNER_RIGHT_SCROLLER_Y_PAD) + INVENTORY_TRADE_INNER_RIGHT_SCROLLER_X_PAD, formattedText, 80, INVENTORY_TRADE_WINDOW_WIDTH, COLOR_WHITE);

        Rect rect;
        rect.left = INVENTORY_TRADE_INNER_RIGHT_SCROLLER_X_PAD;
        rect.top = INVENTORY_TRADE_INNER_RIGHT_SCROLLER_Y_PAD;
        // NOTE: Odd math, likely should be `INVENTORY_SLOT_WIDTH_PAD`.
        rect.right = INVENTORY_TRADE_INNER_RIGHT_SCROLLER_X_PAD + INVENTORY_SLOT_WIDTH;
        rect.bottom = rect.top + rectHeight;
        windowRefreshRect(gInventoryWindow, &rect);
    }

    fontSetCurrent(oldFont);
}

// 0x4757F0 barter_inventory
void barterProcessUI(int win, Object* barterer, Object* playerTable, Object* bartererTable, int barterMod)
{
    BarterDialog dialog(win, barterer, playerTable, bartererTable, barterMod);
    dialog.run();
}

void BarterDialog::run()
{
    ScopedActiveDialog<BarterDialog> activeDialog(gActiveBarterDialog, *this);
    ScopedActiveDialog<InventoryDialogBase> activeInventory(gActiveInventoryDialog, *this);
    ScopedGameMode gm(GameMode::kBarter);
    if (!open()) {
        return;
    }

    runFrames();
    close();
}

bool BarterDialog::open()
{
    finalModifier = barterMod;

    if (inventoryCommonInit(uiWasDisabled) == -1) {
        return false;
    }

    armor = critterGetArmor(barterer);
    if (armor != nullptr) {
        itemRemoveWithReason(barterer, armor, 1, RemoveInventoryObjectHookReason::BarterArmor);
    }

    item2 = critterGetItem2(barterer);
    if (item2 != nullptr) {
        itemRemoveWithReason(barterer, item2, 1, RemoveInventoryObjectHookReason::BarterWeapon);
    } else {
        if (!gGameDialogSpeakerIsPartyMember) {
            item1 = inventoryFindByType(barterer, ITEM_TYPE_WEAPON, nullptr);
            if (item1 != nullptr) {
                itemRemoveWithReason(barterer, item1, 1, RemoveInventoryObjectHookReason::BarterWeapon);
            }
        }
    }

    if (objectCreateWithFrmIdProtoId(&hiddenBox, FrmId::Empty(), ItemProtoTypeId::JesseContainer) == -1) {
        debugPrint("\nUnable to create the barter hidden-item container.");
        restoreBartererItems();
        inventoryCommonFree(uiWasDisabled);
        return false;
    }

    // Sfall: remove hidden items of barterer (relevant to Goris)
    itemMoveAllHidden(barterer, hiddenBox);

    gLeftInventoryPath.setInventory(&(_inven_dude->data.inventory));
    playerTableOffset = 0;
    bartererTableOffset = 0;

    gTargetInventoryPath.reset(barterer);

    playerObj = _inven_dude;
    savedDudeFrmId = gInventoryWindowDudeFrmId;

    partyNavigator.add(_inven_dude);
    if (settings.qol.party_loot_and_barter) {
        for (Object* pm : get_all_party_members_objects(false)) {
            if (pm != gDude && pm != barterer) {
                partyNavigator.add(pm);
            }
        }
    }
    setupInventory();

    renderTargetInventory(gTargetInventoryPath.offset(), -1, gTargetInventoryPath.inventory());
    renderInventory(gLeftInventoryPath.rootOffset(), -1);
    renderPortraits(FrmId(barterer));
    windowRefresh(win);
    displayTables(playerTable, bartererTable, -1);

    inventorySetCursor(INVENTORY_WINDOW_CURSOR_HAND);

    switch (reactionTranslateValue(reactionGetValue(barterer))) {
    case NPC_REACTION_BAD:
        barterReactionModifier = 25;
        break;
    case NPC_REACTION_NEUTRAL:
        break;
    case NPC_REACTION_GOOD:
        barterReactionModifier = -15;
        break;
    default:
        assert(false && "Should be unreachable");
    }

    return true;
}

bool BarterDialog::handleFrame()
{
    int& keyCode = previousKeyCode;
    if (keyCode == KEY_ESCAPE || _game_user_wants_to_quit != GAME_QUIT_REQUEST_NONE) {
        return false;
    }

    keyCode = inputGetInput();
    MouseButtonEvent mouseEvent = mouseGetEvent();
    clampTableOffsets();
    InventoryTargetScrollerDisplayContext targetScrollerContext { this, gTargetInventoryPath.inventory() };
    InventoryScroller<InventoryDialogBase> tradeInventoryScroller {
        { INVENTORY_TRADE_LEFT_SCROLLER_TRACKING_X, INVENTORY_TRADE_LEFT_SCROLLER_TRACKING_Y, INVENTORY_TRADE_LEFT_SCROLLER_TRACKING_MAX_X, INVENTORY_SLOT_HEIGHT * visibleSlots + INVENTORY_TRADE_LEFT_SCROLLER_TRACKING_Y },
        &(gLeftInventoryPath.offset()),
        1,
        visibleSlots,
        gLeftInventoryPath.inventory()->length,
        KEY_ARROW_UP,
        KEY_ARROW_DOWN,
        -1,
        -1,
        -1,
        -1,
        inventoryScrollerRedrawInventory,
        this,
        false,
    };
    InventoryScroller<BarterDialog> tradePlayerTableScroller {
        { INVENTORY_TRADE_INNER_LEFT_SCROLLER_TRACKING_X, INVENTORY_TRADE_INNER_LEFT_SCROLLER_TRACKING_Y, INVENTORY_TRADE_INNER_LEFT_SCROLLER_TRACKING_MAX_X, INVENTORY_SLOT_HEIGHT * visibleSlots + INVENTORY_TRADE_INNER_LEFT_SCROLLER_TRACKING_Y },
        &playerTableOffset,
        1,
        visibleSlots,
        playerTable->data.inventory.length,
        KEY_PAGE_UP,
        KEY_PAGE_DOWN,
        -1,
        -1,
        -1,
        -1,
        inventoryScrollerRedrawBarterTables,
        this,
        false,
    };
    InventoryScroller<InventoryTargetScrollerDisplayContext> tradeTargetScroller {
        { INVENTORY_TRADE_RIGHT_SCROLLER_TRACKING_X, INVENTORY_TRADE_RIGHT_SCROLLER_TRACKING_Y, INVENTORY_TRADE_RIGHT_SCROLLER_TRACKING_MAX_X, INVENTORY_SLOT_HEIGHT * visibleSlots + INVENTORY_TRADE_RIGHT_SCROLLER_TRACKING_Y },
        &(gTargetInventoryPath.offset()),
        1,
        visibleSlots,
        gTargetInventoryPath.inventory()->length,
        KEY_CTRL_ARROW_UP,
        KEY_CTRL_ARROW_DOWN,
        -1,
        -1,
        -1,
        -1,
        inventoryScrollerRedrawTargetInventory,
        &targetScrollerContext,
        true,
    };
    InventoryScroller<BarterDialog> tradeBartererTableScroller {
        { INVENTORY_TRADE_INNER_RIGHT_SCROLLER_TRACKING_X, INVENTORY_TRADE_INNER_RIGHT_SCROLLER_TRACKING_Y, INVENTORY_TRADE_INNER_RIGHT_SCROLLER_TRACKING_MAX_X, INVENTORY_SLOT_HEIGHT * visibleSlots + INVENTORY_TRADE_INNER_RIGHT_SCROLLER_TRACKING_Y },
        &bartererTableOffset,
        1,
        visibleSlots,
        bartererTable->data.inventory.length,
        KEY_CTRL_PAGE_UP,
        KEY_CTRL_PAGE_DOWN,
        -1,
        -1,
        -1,
        -1,
        inventoryScrollerRedrawBarterTables,
        this,
        false,
    };
    if (keyCode == KEY_CTRL_Q || keyCode == KEY_CTRL_X || keyCode == KEY_F10) {
        showQuitConfirmationDialog();
    }

    if (_game_user_wants_to_quit != GAME_QUIT_REQUEST_NONE) {
        return false;
    }

    finalModifier = barterMod + barterReactionModifier;

    if (keyCode == KEY_LOWERCASE_T || barterReactionModifier <= -30) {
        // T == return to talk
        itemMoveAll(bartererTable, barterer);
        itemMoveAll(playerTable, gDude);
        gameDialogEndBarter();
        return false;
    } else if (keyCode == KEY_LOWERCASE_M) {
        // M == attempt offer
        if (playerTable->data.inventory.length != 0 || bartererTable->data.inventory.length != 0) {
            // TODO: inven_dude can potentially be a container (bag) which was opened during trade, but code inside attemptTransaction assumes it's a critter; maybe remove this arg and access gDude always?
            if (attemptTransaction(_inven_dude, playerTable, barterer, bartererTable) == 0) {
                renderPanes();
                displayTables(playerTable, bartererTable, -1);

                // Ok, that's a good trade.
                MessageListItem messageListItem;
                messageListItem.num = 27;
                if (!gGameDialogSpeakerIsPartyMember) {
                    if (messageListGetItem(&gInventoryMessageList, &messageListItem)) {
                        gameDialogRenderSupplementaryMessage(messageListItem.text);
                    }
                }
            }
        }
    } else if (keyCode == KEY_ARROW_LEFT) {
        if (partyNavigator.canCycle()) {
            setLeftPaneCritter(partyNavigator.cycle(-1), barterer, INVENTORY_WINDOW_TYPE_TRADE);
        }
    } else if (keyCode == KEY_ARROW_RIGHT) {
        if (partyNavigator.canCycle()) {
            setLeftPaneCritter(partyNavigator.cycle(1), barterer, INVENTORY_WINDOW_TYPE_TRADE);
        }
    } else if (keyCode >= 2500 && keyCode <= 2501) {
        exitContainer(keyCode);
    } else {
        tradeInventoryScroller.handleInput(keyCode, mouseEvent);
        tradePlayerTableScroller.handleInput(keyCode, mouseEvent);
        tradeTargetScroller.handleInput(keyCode, mouseEvent);
        tradeBartererTableScroller.handleInput(keyCode, mouseEvent);

        if ((mouseEvent & MouseButtonEvent::RightButtonDown) != MouseButtonEvent::None) {
            if (gInventoryCursor == INVENTORY_WINDOW_CURSOR_HAND) {
                inventorySetCursor(INVENTORY_WINDOW_CURSOR_ARROW);
            } else {
                inventorySetCursor(INVENTORY_WINDOW_CURSOR_HAND);
            }
        } else if ((mouseEvent & MouseButtonEvent::LeftButtonDown) != MouseButtonEvent::None) {
            if (keyCode >= 1000 && keyCode <= 1000 + visibleSlots) {
                if (gInventoryCursor == INVENTORY_WINDOW_CURSOR_ARROW) {
                    openContextMenu(keyCode, INVENTORY_WINDOW_TYPE_TRADE);
                    displayTables(playerTable, nullptr, -1);
                } else {
                    // player inventory
                    int slotIndex = keyCode - 1000;
                    InventoryItem* inventoryItem = gLeftInventoryPath.slot(slotIndex);
                    if (inventoryItem != nullptr) {
                        int offset = gLeftInventoryPath.offset();
                        moveToTable(inventoryItem->item, inventoryItem->quantity, slotIndex, offset, barterer, playerTable, true);
                        renderPanes();
                        displayTables(playerTable, nullptr, -1);
                    }
                }

                keyCode = -1;
            } else if (keyCode >= 2000 && keyCode <= 2000 + visibleSlots) {
                // merchant inventory
                if (gInventoryCursor == INVENTORY_WINDOW_CURSOR_ARROW) {
                    openContextMenu(keyCode, INVENTORY_WINDOW_TYPE_TRADE);
                    displayTables(nullptr, bartererTable, -1);
                } else {
                    int slotIndex = keyCode - 2000;
                    InventoryItem* inventoryItem = gTargetInventoryPath.slot(slotIndex);
                    if (inventoryItem != nullptr) {
                        int stackOffset = gTargetInventoryPath.offset();
                        moveToTable(inventoryItem->item, inventoryItem->quantity, slotIndex, stackOffset, barterer, bartererTable, false);
                        renderPanes();
                        displayTables(nullptr, bartererTable, -1);
                    }
                }

                keyCode = -1;
            } else if (keyCode >= 2300 && keyCode <= 2300 + visibleSlots) {
                // player table (offer)
                if (gInventoryCursor == INVENTORY_WINDOW_CURSOR_ARROW) {
                    openContextMenu(keyCode, INVENTORY_WINDOW_TYPE_TRADE);
                    displayTables(playerTable, nullptr, -1);
                } else {
                    int slotIndex = keyCode - 2300;
                    InventoryItem* inventoryItem = tableItem(true, slotIndex);
                    if (inventoryItem != nullptr) {
                        moveFromTable(inventoryItem->item, inventoryItem->quantity, slotIndex, barterer, playerTable, true);
                        renderPanes();
                        displayTables(playerTable, nullptr, -1);
                    }
                }

                keyCode = -1;
            } else if (keyCode >= 2400 && keyCode <= 2400 + visibleSlots) {
                // merchant table (offer)
                if (gInventoryCursor == INVENTORY_WINDOW_CURSOR_ARROW) {
                    openContextMenu(keyCode, INVENTORY_WINDOW_TYPE_TRADE);
                    displayTables(nullptr, bartererTable, -1);
                } else {
                    int slotIndex = keyCode - 2400;
                    InventoryItem* inventoryItem = tableItem(false, slotIndex);
                    if (inventoryItem != nullptr) {
                        moveFromTable(inventoryItem->item, inventoryItem->quantity, slotIndex, barterer, bartererTable, false);
                        renderPanes();
                        displayTables(nullptr, bartererTable, -1);
                    }
                }

                keyCode = -1;
            }
        }
    }

    return true;
}

void BarterDialog::close()
{
    itemMoveAll(hiddenBox, barterer);
    objectDestroy(hiddenBox, nullptr);

    restoreBartererItems();

    gInventoryWindowDudeFrmId = savedDudeFrmId;
    exitInventory();
    _inven_dude = playerObj;

    // NOTE: Uninline.
    inventoryCommonFree(uiWasDisabled);
}

void BarterDialog::restoreBartererItems()
{
    if (armor != nullptr) {
        armor->flags |= OBJECT_WORN;
        itemAdd(barterer, armor, 1);
    }

    if (item2 != nullptr) {
        item2->flags |= OBJECT_IN_RIGHT_HAND;
        itemAdd(barterer, item2, 1);
    }

    if (item1 != nullptr) {
        itemAdd(barterer, item1, 1);
    }
}

// 0x47620C
void InventoryDialogBase::enterContainer(int keyCode)
{
    if (keyCode >= 2000) {
        debugPrint("\nCannot enter target container in a single-pane dialog.");
        assert(false && "Should be unreachable");
        return;
    }

    InventoryItem* inventoryItem = gLeftInventoryPath.slot(keyCode - 1000);
    if (inventoryItem != nullptr && gLeftInventoryPath.depth() < 9) {
        Object* item = inventoryItem->item;
        if (itemGetType(item) == ITEM_TYPE_CONTAINER) {
            gLeftInventoryPath.enter(item);
            _inven_dude = gLeftInventoryPath.current();

            _adjust_fid();
            renderPortraits();
            renderInventory(gLeftInventoryPath.offset(), -1);
        }
    }
}

void TwoPaneInventoryDialog::enterContainer(int keyCode)
{
    if (keyCode >= 2000) {
        InventoryItem* inventoryItem = gTargetInventoryPath.slot(keyCode - 2000);
        if (inventoryItem != nullptr && gTargetInventoryPath.depth() < 9) {
            Object* item = inventoryItem->item;
            if (itemGetType(item) == ITEM_TYPE_CONTAINER) {
                gTargetInventoryPath.enter(item);

                renderPortraits(FrmId(item));
                renderTargetInventory(gTargetInventoryPath.offset(), -1, gTargetInventoryPath.inventory());
                windowRefresh(gInventoryWindow);
            }
        }
    } else {
        InventoryDialogBase::enterContainer(keyCode);
    }
}

// 0x476394
void InventoryDialogBase::exitContainer(int keyCode)
{
    if (keyCode == 2500) {
        if (gLeftInventoryPath.depth() > 0) {
            gLeftInventoryPath.leave();
            _inven_dude = gLeftInventoryPath.current();
            _adjust_fid();
            renderPortraits();
            renderInventory(gLeftInventoryPath.offset(), -1);
        }
    }
}

void TwoPaneInventoryDialog::exitContainer(int keyCode)
{
    if (keyCode == 2501) {
        if (gTargetInventoryPath.depth() > 0) {
            gTargetInventoryPath.leave();
            Object* target = gTargetInventoryPath.current();
            renderPortraits(FrmId(target));
            renderTargetInventory(gTargetInventoryPath.offset(), -1, gTargetInventoryPath.inventory());
            windowRefresh(gInventoryWindow);
        }
    } else {
        InventoryDialogBase::exitContainer(keyCode);
    }
}

// Drop item inside a container item (bag, backpack, etc.).
// 0x476464
static int _drop_into_container(Object* container, Object* item, int sourceIndex, Object** itemSlot, int quantity)
{
    if (!scriptHooks_InventoryMove(HOOK_INVENTORYMOVE_CONTAINER, item, container)) {
        return -1;
    }

    int quantityToMove;
    if (quantity > 1) {
        quantityToMove = inventoryQuantitySelect(INVENTORY_WINDOW_TYPE_MOVE_ITEMS, item, quantity);
    } else {
        quantityToMove = 1;
    }

    if (quantityToMove == -1) {
        return -1;
    }

    if (sourceIndex != -1) {
        if (itemRemoveWithReason(_inven_dude, item, quantityToMove, RemoveInventoryObjectHookReason::DropIntoContainer) == -1) {
            return -1;
        }
    }

    int rc = itemAttemptAdd(container, item, quantityToMove);
    if (rc != 0) {
        if (sourceIndex != -1) {
            // SFALL: Fix for items disappearing from inventory when you try to
            // drag them to bag/backpack in the inventory list and are
            // overloaded.
            itemAdd(_inven_dude, item, quantityToMove);
        }
    } else {
        if (itemSlot != nullptr) {
            if (itemSlot == &gInventoryArmor) {
                adjustCritterStatsOnArmorChange(gLeftInventoryPath.root(), gInventoryArmor, nullptr);
            }
            *itemSlot = nullptr;
        }
    }

    return rc;
}

static void inventoryUnloadWeaponToOwner(Object* owner, Object* weapon)
{
    Object* ammo;
    while ((ammo = weaponUnload(weapon)) != nullptr) {
        itemAdd(owner, ammo, 1);
    }
}

// 0x47650C drop ammo into weapon
static InventoryAmmoMoveResult _drop_ammo_into_weapon(Object* owner, Object* weapon, Object* ammo, Object** ammoItemSlot, int quantity, int keyCode)
{
    if (owner == nullptr) {
        return INVENTORY_AMMO_MOVE_RESULT_FAILED;
    }

    if (itemGetType(weapon) != ITEM_TYPE_WEAPON) {
        return INVENTORY_AMMO_MOVE_RESULT_FAILED;
    }

    if (itemGetType(ammo) != ITEM_TYPE_AMMO) {
        return INVENTORY_AMMO_MOVE_RESULT_FAILED;
    }

    if (ProtoId(weapon) == ItemProtoTypeId::SolarScorcher) {
        return INVENTORY_AMMO_MOVE_RESULT_FAILED;
    }

    bool replaceAmmo = false;
    if (!weaponCanBeReloadedWith(weapon, ammo)) {
        if (!settings.qol.fast_ammo_load
            || !weaponCanBeUnloaded(weapon)
            || !weaponCanBeReloadedWithReplacingAmmo(weapon, ammo)) {
            return INVENTORY_AMMO_MOVE_RESULT_FAILED;
        }
        replaceAmmo = true;
    }

    if (!replaceAmmo && ammoGetQuantity(weapon) >= ammoGetCapacity(weapon)) {
        return INVENTORY_AMMO_MOVE_RESULT_FAILED;
    }

    if (!scriptHooks_InventoryMove(HOOK_INVENTORYMOVE_WEAPON_RELOAD, ammo, weapon)) {
        return INVENTORY_AMMO_MOVE_RESULT_BLOCKED;
    }

    int quantityToMove;
    if (settings.qol.fast_ammo_load) {
        quantityToMove = quantity;
    } else if (quantity > 1) {
        quantityToMove = inventoryQuantitySelect(INVENTORY_WINDOW_TYPE_MOVE_ITEMS, ammo, quantity);
    } else {
        quantityToMove = 1;
    }

    if (quantityToMove == -1) {
        return INVENTORY_AMMO_MOVE_RESULT_FAILED;
    }

    Object* sourceItem = ammo;
    bool isReloaded = false;
    int rc = itemRemoveQuietly(owner, weapon, 1);
    std::vector<Object*> unloadedAmmo;
    if (replaceAmmo) {
        Object* oldAmmo;
        while ((oldAmmo = weaponUnload(weapon)) != nullptr) {
            unloadedAmmo.push_back(oldAmmo);
        }
    }

    for (int index = 0; index < quantityToMove; index++) {
        int rcReload = weaponReload(weapon, sourceItem);
        if (rcReload == 0) {
            if (ammoItemSlot != nullptr) {
                *ammoItemSlot = nullptr;
            } else {
                itemRemoveQuietly(owner, sourceItem, 1);
            }

            objectDestroy(sourceItem);

            isReloaded = true;
            InventorySlotSelection slot = activeInventoryDialog().resolveItemSlot(keyCode);
            sourceItem = slot.item;
            if (slot.quantity == 0) {
                break;
            }
        }
        if (rcReload != -1) {
            isReloaded = true;
        }
        if (rcReload != 0) {
            break;
        }
    }

    if (rc != -1) {
        itemAdd(owner, weapon, 1);
    }

    for (Object* oldAmmo : unloadedAmmo) {
        itemAdd(owner, oldAmmo, 1);
    }

    if (!isReloaded) {
        return INVENTORY_AMMO_MOVE_RESULT_FAILED;
    }

    const char* sfx = sfxBuildWeaponName(WeaponSoundEffect::Ready, weapon, HIT_MODE_RIGHT_WEAPON_PRIMARY, nullptr);
    soundPlayFile(sfx);

    return INVENTORY_AMMO_MOVE_RESULT_SUCCESS;
}

// 0x47664C draw_amount
static void _draw_amount(int value, int inventoryWindowType)
{
    FrmImage numbersFrmImage;
    if (!numbersFrmImage.lock(InterfaceFrameId::BigNum)) {
        return;
    }

    Rect rect;

    int windowWidth = windowGetWidth(_mt_wid);
    unsigned char* windowBuffer = windowGetBuffer(_mt_wid);

    if (inventoryWindowType == INVENTORY_WINDOW_TYPE_MOVE_ITEMS) {
        rect.left = 125;
        rect.top = 45;
        rect.right = 195;
        rect.bottom = 69;

        int ranks[5];
        ranks[4] = value % 10;
        ranks[3] = value / 10 % 10;
        ranks[2] = value / 100 % 10;
        ranks[1] = value / 1000 % 10;
        ranks[0] = value / 10000 % 10;

        windowBuffer += rect.top * windowWidth + rect.left;

        for (int index = 0; index < 5; index++) {
            unsigned char* src = numbersFrmImage.getData() + 14 * ranks[index];
            blitBufferToBuffer(src, 14, 24, 336, windowBuffer, windowWidth);
            windowBuffer += 14;
        }
    } else {
        rect.left = 133;
        rect.top = 64;
        rect.right = 189;
        rect.bottom = 88;

        windowBuffer += windowWidth * rect.top + rect.left;
        blitBufferToBuffer(numbersFrmImage.getData() + 14 * (value / 60), 14, 24, 336, windowBuffer, windowWidth);
        blitBufferToBuffer(numbersFrmImage.getData() + 14 * (value % 60 / 10), 14, 24, 336, windowBuffer + 14 * 2, windowWidth);
        blitBufferToBuffer(numbersFrmImage.getData() + 14 * (value % 10), 14, 24, 336, windowBuffer + 14 * 3, windowWidth);
    }

    windowRefreshRect(_mt_wid, &rect);
}

// 0x47688C do_move_timer
static int inventoryQuantitySelect(int inventoryWindowType, Object* item, int max, int defaultValue)
{
    ScopedGameMode gm(GameMode::kCounter);

    inventoryQuantityWindowInit(inventoryWindowType, item);

    int value;
    int min;
    if (inventoryWindowType == INVENTORY_WINDOW_TYPE_MOVE_ITEMS) {
        if (max > 99999) {
            max = 99999;
        }
        min = 1;
        value = std::clamp(defaultValue, min, max);
    } else {
        value = 60;
        min = 10;
    }

    _draw_amount(value, inventoryWindowType);

    bool isTyping = false;
    for (;;) {
        sharedFpsLimiter.mark();

        int keyCode = inputGetInput();
        if (keyCode == KEY_ESCAPE) {
            inventoryQuantityWindowFree(inventoryWindowType);
            return -1;
        }

        if (keyCode == KEY_RETURN || keyCode == 500) {
            if (value >= min && value <= max) {
                if (inventoryWindowType != INVENTORY_WINDOW_TYPE_SET_TIMER || value % 10 == 0) {
                    if (keyCode != 500) {
                        soundPlayFile("ib1p1xx1");
                    }
                    break;
                }
            }

            soundPlayFile("iisxxxx1");

        } else if (keyCode == 5000 || keyCode == KEY_LOWERCASE_A) {
            if (keyCode == KEY_LOWERCASE_A) {
                soundPlayFile("ib1p1xx1");
            }
            isTyping = false;
            value = max;
            _draw_amount(value, inventoryWindowType);
        } else if (keyCode == 6000) {
            isTyping = false;
            if (value < max) {
                if (inventoryWindowType == INVENTORY_WINDOW_TYPE_MOVE_ITEMS) {
                    if ((mouseGetEvent() & MouseButtonEvent::LeftButtonRepeat) != MouseButtonEvent::None) {
                        getTicks();

                        unsigned int delay = 100;
                        while ((mouseGetEvent() & MouseButtonEvent::LeftButtonRepeat) != MouseButtonEvent::None) {
                            sharedFpsLimiter.mark();

                            if (value < max) {
                                value++;
                            }

                            _draw_amount(value, inventoryWindowType);
                            inputGetInput();

                            if (delay > 1) {
                                delay--;
                                inputPauseForTocks(delay);
                            }

                            renderPresent();
                            sharedFpsLimiter.throttle();
                        }
                    } else {
                        if (value < max) {
                            value++;
                        }
                    }
                } else {
                    value += 10;
                }

                _draw_amount(value, inventoryWindowType);
                continue;
            }
        } else if (keyCode == 7000) {
            isTyping = false;
            if (value > min) {
                if (inventoryWindowType == INVENTORY_WINDOW_TYPE_MOVE_ITEMS) {
                    if ((mouseGetEvent() & MouseButtonEvent::LeftButtonRepeat) != MouseButtonEvent::None) {
                        getTicks();

                        unsigned int delay = 100;
                        while ((mouseGetEvent() & MouseButtonEvent::LeftButtonRepeat) != MouseButtonEvent::None) {
                            sharedFpsLimiter.mark();

                            if (value > min) {
                                value--;
                            }

                            _draw_amount(value, inventoryWindowType);
                            inputGetInput();

                            if (delay > 1) {
                                delay--;
                                inputPauseForTocks(delay);
                            }

                            renderPresent();
                            sharedFpsLimiter.throttle();
                        }
                    } else {
                        if (value > min) {
                            value--;
                        }
                    }
                } else {
                    value -= 10;
                }

                _draw_amount(value, inventoryWindowType);
                continue;
            }
        }

        if (inventoryWindowType == INVENTORY_WINDOW_TYPE_MOVE_ITEMS) {
            if (keyCode >= KEY_0 && keyCode <= KEY_9) {
                int number = keyCode - KEY_0;
                if (!isTyping) {
                    value = 0;
                }

                value = 10 * value % 100000 + number;
                isTyping = true;

                _draw_amount(value, inventoryWindowType);
                continue;
            } else if (keyCode == KEY_BACKSPACE) {
                if (!isTyping) {
                    value = 0;
                }

                value /= 10;
                isTyping = true;

                _draw_amount(value, inventoryWindowType);
                continue;
            }
        }

        renderPresent();
        sharedFpsLimiter.throttle();
    }

    inventoryQuantityWindowFree(inventoryWindowType);

    return value;
}

// Creates move items/set timer interface.
//
// 0x476AB8 setup_move_timer_win
static int inventoryQuantityWindowInit(int inventoryWindowType, Object* item)
{
    const int oldFont = fontGetCurrent();
    fontSetCurrent(103);

    const InventoryWindowDescription* windowDescription = &(gInventoryWindowDescriptions[inventoryWindowType]);

    // Maintain original position in original resolution, otherwise center it.
    int quantityWindowX = screenGetWidth() != 640
        ? (screenGetWidth() - windowDescription->width) / 2
        : windowDescription->x;
    int quantityWindowY = screenGetHeight() != 480
        ? inventoryGetCenteredWindowY(windowDescription->height)
        : windowDescription->y;
    _mt_wid = windowCreate(quantityWindowX, quantityWindowY, windowDescription->width, windowDescription->height, static_cast<ColorWithFlags>(257), WINDOW_MODAL | WINDOW_MOVE_ON_TOP);
    unsigned char* windowBuffer = windowGetBuffer(_mt_wid);

    FrmImage backgroundFrmImage;
    const FrmId backgroundFrmId = FrmId(windowDescription->frmId);
    if (backgroundFrmImage.lock(backgroundFrmId)) {
        blitBufferToBuffer(backgroundFrmImage.getData(),
            windowDescription->width,
            windowDescription->height,
            windowDescription->width,
            windowBuffer,
            windowDescription->width);
    }

    MessageListItem messageListItem;
    if (inventoryWindowType == INVENTORY_WINDOW_TYPE_MOVE_ITEMS) {
        // MOVE ITEMS
        messageListItem.num = 21;
        if (messageListGetItem(&gInventoryMessageList, &messageListItem)) {
            int length = fontGetStringWidth(messageListItem.text);
            fontDrawText(windowBuffer + windowDescription->width * 9 + (windowDescription->width - length) / 2, messageListItem.text, 200, windowDescription->width, COLOR_YELLOW_2);
        }
    } else if (inventoryWindowType == INVENTORY_WINDOW_TYPE_SET_TIMER) {
        // SET TIMER
        messageListItem.num = 23;
        if (messageListGetItem(&gInventoryMessageList, &messageListItem)) {
            int length = fontGetStringWidth(messageListItem.text);
            fontDrawText(windowBuffer + windowDescription->width * 9 + (windowDescription->width - length) / 2, messageListItem.text, 200, windowDescription->width, COLOR_YELLOW_2);
        }

        // Timer overlay
        FrmImage overlayFrmImage;
        if (overlayFrmImage.lock(InterfaceFrameId::TimerOverlay)) {
            blitBufferToBuffer(overlayFrmImage.getData(),
                105, 81, 105,
                windowBuffer + 34 * windowDescription->width + 113, windowDescription->width);
        }
    }

    const FrmId inventoryFrmId = itemGetInventoryFrmId(item);
    artRender(inventoryFrmId, windowBuffer + windowDescription->width * 46 + 16, INVENTORY_LARGE_SLOT_WIDTH, INVENTORY_LARGE_SLOT_HEIGHT, windowDescription->width);

    int x = 194;
    int y = 64;
    if (inventoryWindowType == INVENTORY_WINDOW_TYPE_MOVE_ITEMS) {
        x = 200;
        y = 46;
    }

    // Plus button
    int btn = buttonCreateActionWithFrm(_mt_wid,
        x, y, 6000, -1, InterfaceFrameId::CharacterEditorSpecialPositiveOff, InterfaceFrameId::CharacterEditorSpecialPositiveOn);

    // Minus button
    btn = buttonCreateActionWithFrm(_mt_wid,
        x, y + 12, 7000, -1, InterfaceFrameId::CharacterEditorSpecialNegativeOff, InterfaceFrameId::CharacterEditorSpecialNegativeOn);

    // Done
    btn = buttonCreateActionWithFrm(_mt_wid,
        98, 128, -1, 500, InterfaceFrameId::LittleRedButtonUp, InterfaceFrameId::LittleRedButtonDown);

    // Cancel
    btn = buttonCreateActionWithFrm(_mt_wid,
        148, 128, -1, KEY_ESCAPE, InterfaceFrameId::LittleRedButtonUp, InterfaceFrameId::LittleRedButtonDown);

    if (inventoryWindowType == INVENTORY_WINDOW_TYPE_MOVE_ITEMS) {
        _moveFrmImages[6].lock(InterfaceFrameId::AllButtonPressed);
        _moveFrmImages[7].lock(InterfaceFrameId::AllButtonUnpressed);

        if (_moveFrmImages[6].isLocked() && _moveFrmImages[7].isLocked()) {
            // ALL
            messageListItem.num = 22;
            if (messageListGetItem(&gInventoryMessageList, &messageListItem)) {
                int length = fontGetStringWidth(messageListItem.text);

                // TODO: Where is y? Is it hardcoded in to 376?
                fontDrawText(_moveFrmImages[6].getData() + (94 - length) / 2 + 376, messageListItem.text, 200, 94, COLOR_YELLOW_2);
                fontDrawText(_moveFrmImages[7].getData() + (94 - length) / 2 + 470, messageListItem.text, 200, 94, COLOR_DARK_YELLOW_4);

                btn = buttonCreate(_mt_wid,
                    120, 80, 94, 33, -1, -1, -1, 5000,
                    _moveFrmImages[6].getData(),
                    _moveFrmImages[7].getData(),
                    nullptr,
                    BUTTON_FLAG_TRANSPARENT);
                if (btn != -1) {
                    buttonSetCallbacks(btn, _gsound_red_butt_press, _gsound_red_butt_release);
                }
            }
        }
    }

    windowRefresh(_mt_wid);
    inventorySetCursor(INVENTORY_WINDOW_CURSOR_ARROW);
    fontSetCurrent(oldFont);

    return 0;
}

// 0x477030 exit_move_timer_win
static int inventoryQuantityWindowFree(int inventoryWindowType)
{
    int count = inventoryWindowType == INVENTORY_WINDOW_TYPE_MOVE_ITEMS ? 8 : 6;

    for (int index = 0; index < count; index++) {
        _moveFrmImages[index].unlock();
    }

    windowDestroy(_mt_wid);

    return 0;
}

// 0x477074 inven_set_timer
int inventorySetTimer(Object* item)
{
    bool isInitialized = _inven_is_initialized;
    bool uiWasDisabled = false;

    if (!isInitialized) {
        if (inventoryCommonInit(uiWasDisabled) == -1) {
            return -1;
        }
    }

    int seconds = inventoryQuantitySelect(INVENTORY_WINDOW_TYPE_SET_TIMER, item, 180);

    if (!isInitialized) {
        // NOTE: Uninline.
        inventoryCommonFree(uiWasDisabled);
    }

    return seconds;
}

int inventoryGetWindow()
{
    return windowGetWindow(gInventoryWindow) != nullptr ? gInventoryWindow : -1;
}

void inventoryDisplayStats()
{
    if (windowGetWindow(gInventoryWindow) == nullptr) {
        return;
    }

    activeCharacterInventoryDialog().renderSummary();
    windowRefresh(gInventoryWindow);
}

void inventoryRedraw(int redrawSide)
{
    if (windowGetWindow(gInventoryWindow) == nullptr) {
        return;
    }

    InventoryWindowType inventoryWindowType;
    if (!inventoryGetCurrentWindowType(&inventoryWindowType)) {
        return;
    }

    if (redrawSide <= 0) {
        gLeftInventoryPath.offset() = 0;
        if (InventoryDialogBase* dialog = inventoryDialogForWindowType(inventoryWindowType)) {
            dialog->renderInventory(0, -1);
        }
    }

    if (redrawSide != 0
        && (inventoryWindowType == INVENTORY_WINDOW_TYPE_LOOT
            || inventoryWindowType == INVENTORY_WINDOW_TYPE_TRADE)) {
        gTargetInventoryPath.offset() = 0;
        if (TwoPaneInventoryDialog* dialog = inventoryTwoPaneDialogForWindowType(inventoryWindowType)) {
            dialog->renderTargetInventory(0, -1, gTargetInventoryPath.inventory());
        }
        windowRefresh(gInventoryWindow);
    }
}

Object* inventoryGetTargetObject()
{
    return gTargetInventoryPath.current();
}

int inventoryUnwieldSlot(Object* critter, InvenSlot slot)
{
    if (critter == nullptr) {
        return -1;
    }

    bool isDude = critter == gDude;
    InventoryWindowType inventoryWindowType;
    bool uiModeActive = inventoryGetCurrentWindowType(&inventoryWindowType);
    bool update = false;

    if (slot != InvenSlot::Armor && !uiModeActive) {
        int rc = inventoryUnequipFunc(critter, slot == InvenSlot::LeftHand ? HAND_LEFT : HAND_RIGHT, false);
        if (rc == 0) {
            update = isDude;
        }

        if (update) {
            interfaceUpdateItems(false, INTERFACE_ITEM_ACTION_DEFAULT, INTERFACE_ITEM_ACTION_DEFAULT);
        }
        return rc;
    }

    bool forceAdd = false;
    Object* item = nullptr;
    Object** itemSlot = nullptr;
    if (slot != InvenSlot::Armor) {
        if (!isDude || critter != _inven_dude) {
            return 0;
        }

        if (slot == InvenSlot::RightHand) {
            item = gInventoryRightHandItem;
            itemSlot = &gInventoryRightHandItem;
        } else {
            item = gInventoryLeftHandItem;
            itemSlot = &gInventoryLeftHandItem;
        }

        if (item != nullptr) {
            if (!scriptHooks_InvenWield(critter, item, slot, 0, 0, false)) {
                return -1;
            }

            int oldFlags = item->flags;
            bool clearBothHandSlots = gInventoryLeftHandItem == item && gInventoryRightHandItem == item;
            if (clearBothHandSlots) {
                gInventoryLeftHandItem = nullptr;
                gInventoryRightHandItem = nullptr;
            } else {
                *itemSlot = nullptr;
            }
            item->flags &= ~OBJECT_IN_ANY_HAND;

            if (itemAdd(critter, item, 1) != 0) {
                // item will be in an invalid state, but this can only happen on malloc failure
                return -1;
            }

            // CE: This branch bypasses inventoryUnequipFunc(), so restore light here too.
            if (ProtoId(item) == ItemProtoTypeId::LitFlare) {
                critterRestoreLightWithoutFlare(critter);
            }

            update = true;
        }
    } else {
        if (isDude && critter == _inven_dude) {
            item = gInventoryArmor;
        }

        if (item == nullptr) {
            item = critterGetArmor(critter);
        } else {
            gInventoryArmor = nullptr;
            forceAdd = true;
        }

        if (item != nullptr) {
            item->flags &= ~OBJECT_WORN;
            if (correctFidForRemovedItem(critter, item, OBJECT_WORN) != 0) {
                if (forceAdd) {
                    gInventoryArmor = item;
                    item->flags |= OBJECT_WORN;
                }
                return -1;
            }

            if (forceAdd && itemAdd(critter, item, 1) != 0) {
                // improper cleanup, but this can only happen on malloc failure
                return -1;
            }

            if (isDude) {
                interfaceRenderArmorClass(false);
            }
        }
    }

    if (!uiModeActive) {
        return 0;
    }

    if (inventoryWindowType == INVENTORY_WINDOW_TYPE_NORMAL) {
        activeCharacterInventoryDialog().renderSummary();
    }

    FrmId targetFrmId = FrmId::Empty();
    if (inventoryWindowType == INVENTORY_WINDOW_TYPE_LOOT
        || inventoryWindowType == INVENTORY_WINDOW_TYPE_TRADE) {
        targetFrmId = FrmId(gTargetInventoryPath.current()->fid);
        if (TwoPaneInventoryDialog* dialog = inventoryTwoPaneDialogForWindowType(inventoryWindowType)) {
            dialog->renderTargetInventory(gTargetInventoryPath.offset(), -1, gTargetInventoryPath.inventory());
        }
    }

    _adjust_fid();
    if (InventoryDialogBase* dialog = inventoryDialogForWindowType(inventoryWindowType)) {
        dialog->renderInventory(gLeftInventoryPath.offset(), -1);
    }
    if (inventoryWindowType == INVENTORY_WINDOW_TYPE_LOOT
        || inventoryWindowType == INVENTORY_WINDOW_TYPE_TRADE) {
        if (TwoPaneInventoryDialog* dialog = inventoryTwoPaneDialogForWindowType(inventoryWindowType)) {
            dialog->renderPortraits(targetFrmId);
        }
    } else {
        if (InventoryDialogBase* dialog = inventoryDialogForWindowType(inventoryWindowType)) {
            dialog->renderPortraits();
        }
    }
    if (inventoryWindowType == INVENTORY_WINDOW_TYPE_TRADE) {
        activeBarterDialog().redrawTables();
    }

    if (update) {
        interfaceUpdateItems(false, INTERFACE_ITEM_ACTION_DEFAULT, INTERFACE_ITEM_ACTION_DEFAULT);
    }

    return 0;
}

} // namespace fallout
