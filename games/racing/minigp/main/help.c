// Mini GP in-game Help booklet: controls, drifting, power-ups, terrains, and 2P Bluetooth.
#include "help.h"

const help_page_t HELP[HELP_PAGES] = {
    {
        .title = "GYRO STEERING",
        .line = {
            "GAS IS AUTOMATIC!",
            "TWIST WATCH LIKE A",
            "STEERING WHEEL!",
            "TAP SCREEN: ITEM",
            "HOLD SCREEN: DRIFT",
            "SET: TILT OR TOUCH",
        },
        .say = "Gas is automatic. Twist the watch like a steering wheel, tap screen for items, hold to drift.",
    },
    {
        .title = "DRIFT TURBO",
        .line = {
            "HOLD BOOT IN TURNS",
            "TO SLIDE & CHARGE!",
            "BLUE SPARKS: MINI",
            "GOLD SPARKS: SUPER!",
            "HOLD AT 1-GO FOR",
            "A ROCKET START!",
        },
        .say = "Hold boot while turning to charge blue or gold drift sparks, then release for a turbo boost.",
    },
    {
        .title = "POWER-UPS",
        .line = {
            "HIT ? ITEM BOXES:",
            "TURBO: FLAME BURST",
            "ROCKET: HOMING HIT",
            "OIL: DROP BEHIND",
            "STAR: INVINCIBLE!",
            "ZAP: SLOWS LEADERS",
        },
        .say = "Smash question boxes for turbo, homing rockets, oil slicks, invincible stars, and lightning zaps.",
    },
    {
        .title = "KARTS & TRACKS",
        .line = {
            "5 KARTS, 4 TERRAINS",
            "DUNE BUG: OFF-ROAD",
            "APEX GT: TOP SPEED",
            "DRIFT X: MEGA DRIFT",
            "TANKER: HEAVY RAM",
            "CUT CORNERS W/BOOST",
        },
        .say = "Pick from five unique karts and four terrain tracks including grass, desert, ice, and neon harbor.",
    },
    {
        .title = "2P BLUETOOTH",
        .line = {
            "AUTO LINKS 2 WATCH",
            "OR 1:HOST & 2:JOIN",
            "RACE 1V1 OR W/NPCS",
            "ITEMS & BUMPS SYNC!",
            "PLAY SINGLE RACE OR",
            "4-TRACK GRAND PRIX!",
        },
        .say = "Bring two watches close to auto link over Bluetooth for two player races and cups.",
    },
};
