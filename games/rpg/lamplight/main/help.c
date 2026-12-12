// How to play, in eight short pages: what the menu's HELP button shows and the narrator reads out.
// Lines are at most 19 characters and titles 14, so they fit the round screen.
#include "help.h"

#include <stddef.h>

const help_page_t HELP[HELP_PAGES] = {
    {"THE STORY",
     {"THE HOLLOW KING PUT", "OUT THE 3 LAMPS.", "LIGHT THEM AGAIN IN", "MOSS GROTTO, TIDE", "CAVES AND CINDER", "PEAK. THEN CLIMB", "THE HOLLOW SPIRE."},
     "Relight the three great lamps in Moss Grotto, the Tide Caves and Cinder Peak. Then climb the Hollow Spire."},
    {"WALKING",
     {"HOLD A FINGER WHERE", "YOU WANT TO GO: UP,", "DOWN, LEFT, RIGHT.", "HOLD BOOT TOO: RUN.", "THE GOLD MARK ON", "THE RIM POINTS TO", "YOUR NEXT GOAL."},
     "Hold a finger toward where to go. Hold boot as well to run. The gold mark on the rim points to your next goal."},
    {"FIGHTS",
     {"EACH HERO'S BAR", "FILLS. WHEN IT IS", "FULL, PICK A MOVE.", "THEN TAP A FOE OR A", "FRIEND. BOOT TAP:", "A QUICK ATTACK.", "BOOT HOLD: AUTO."},
     "Each hero's bar fills, then pick a move and tap a target. Tap boot for a quick attack. Hold it for auto."},
    {"MAGIC",
     {"FIRE, ICE, BOLT AND", "HOLY. A FOE WEAK TO", "ONE TAKES MORE; ONE", "THAT RESISTS TAKES", "LESS. WREN HEALS", "AND SABLE BLASTS.", NULL},
     "Fire, ice, bolt and holy. Foes take more from what they are weak to. Wren heals, Sable blasts."},
    {"TOWNS",
     {"WALK INTO A TOWN.", "INN: HEALS ALL AND", "SAVES. SHOP: BETTER", "GEAR, WORN AT ONCE,", "AND TONICS. TALK:", "HINTS ABOUT WHERE", "TO GO NEXT."},
     "In a town, the inn heals everyone and saves. The shop sells better gear and tonics. Talk for hints."},
    {"DUNGEONS",
     {"FIND STAIRS DOWN,", "OPEN CHESTS BY", "WALKING INTO THEM.", "THE LAST FLOOR HAS", "A SPRING THAT HEALS", "AND SAVES. THEN THE", "COLD LAMP'S KEEPER."},
     "Find the stairs down and walk into chests to open them. The last floor has a spring that heals and saves, then the cold lamp and its keeper."},
    {"FALLING",
     {"IF ALL THREE FALL,", "YOU WAKE AT THE", "LAST INN WITH HALF", "YOUR GOLD. NOTHING", "ELSE IS LOST. AN", "EMBER FEATHER LIFTS", "ONE WHO FELL."},
     "If all three fall, you wake at the last inn with half your gold. An ember feather lifts one who fell."},
    {"BUTTONS",
     {"PWR TAP: THIS MENU.", "PWR HOLD: SAVE AND", "SLEEP. TOUCH WAKES.", "SETTINGS: SOUND,", "WAIT OR ACTIVE", "FIGHTS, AND FEWER", "RANDOM FIGHTS."},
     "Tap power for this menu. Hold it to save and sleep. Settings has sound, wait or active fights, and fewer fights."},
    {"BLUETOOTH",
     {"AUTO LINK IS ON!", "BRING 2 BOARDS NEAR", "TO LINK. SEE P2 ON", "THE MAP AND RIM.", "FIGHTS SEND CO-OP", "STRIKES. MENU CAN", "WARP OR SEND TONIC."},
     "Auto Bluetooth is on. Bring two boards near to link. See player two on the map, warp together, send tonics, and share co-op battle strikes."},
};
