// How to play, in eight short pages: what the menu's HELP button shows and the fixer reads out.
// Lines are at most 19 characters and titles 14, so they fit the round screen.
#include "help.h"

const help_page_t HELP[HELP_PAGES] = {
    {"THE GOAL",
     {"GET TO $50,000.", "BEACONS ON THE", "PAVEMENT GIVE JOBS.", "EVERY JOB DONE", "RAISES YOUR", "MULTIPLIER BY ONE,", "UP TO X5."},
     "Get to fifty thousand dollars. Beacons give jobs. Every job done raises your multiplier, up to five."},
    {"DRIVING",
     {"PUT A FINGER WHERE", "YOU WANT TO GO.", "FURTHER OUT: FASTER", "MIDDLE: BRAKE.", "BOOT TAP: GET IN", "OR OUT OF A CAR.", "BOOT HOLD: SLIDE."},
     "Put a finger where you want to go. Further out is faster. Tap boot to get in or out. Hold it to slide."},
    {"GYRO STEERING",
     {"TURN IT ON IN", "SETTINGS. THEN TURN", "THE BOARD LIKE A", "STEERING WHEEL.", "TOUCH THE TOP HALF", "FOR GAS, THE BOTTOM", "HALF TO BRAKE."},
     "Turn on gyro steering in settings. Turn the board like a wheel. Touch the top half for gas, the bottom to brake."},
    {"BEACONS",
     {"DRIVE ONTO A BEACON", "TO START ONE.", "GREEN: ANY TIME.", "YELLOW: AT X2.", "RED: AT X4.", "THE YELLOW MARK ON", "THE RIM: GO THERE."},
     "Drive onto a beacon. Green works any time, yellow from times two, red from times four. Follow the yellow mark."},
    {"KINDS OF JOB",
     {"COURIER: GET THERE.", "RACE: CHECKPOINTS.", "BOOST: BUMP IT TO A", "STOP, TAKE IT HOME.", "TAKEDOWN: WRECK IT.", "GETAWAY: THE BANK,", "THEN THE GARAGE."},
     "Courier, get there. Race, the checkpoints. Boost, bump it, take it home. Takedown, wreck it. Getaway, bank to garage."},
    {"HEAT",
     {"CRIMES BRING COPS.", "OUT OF SIGHT, LOW", "HEAT COOLS OFF.", "4 OR 5: PAINT SHOP,", "$250 PER LEVEL.", "STOPPED BY A COP:", "CAUGHT, X HALVED."},
     "Crimes bring cops. Hide and low heat cools off. High heat needs a paint shop. Stopped by a cop, you are caught."},
    {"THE RIM",
     {"YELLOW: YOUR TARGET", "GREEN, YELLOW, RED:", "THE NEAREST JOB.", "RED AND BLUE: COPS.", "PURPLE: PAINT SHOP.", "WHITE RING FILLS:", "ABOUT TO BE CAUGHT!"},
     "On the rim, yellow is your target, green, yellow or red a job, red and blue the cops, purple a paint shop."},
    {"BUTTONS",
     {"PWR TAP: THIS MENU.", "PWR HOLD: SAVE AND", "SLEEP. TOUCH WAKES.", "CAR STUCK? KEEP", "PUSHING: AFTER 3 S", "IT HOPS BACK ONTO", "THE NEAREST ROAD."},
     "Tap power for this menu. Hold it to save and sleep. If the car is stuck, keep pushing: it hops back onto the road."},
    {"BLUETOOTH",
     {"AUTO DETECT IS ON!", "BRING 2 BOARDS NEAR", "EACH OTHER TO LINK!", "MODES: ROAM, RACE,", "AND CROWN TAG.", "CYAN RIM: WHERE P2", "IS. MEET UP WARPS!"},
     "Auto Bluetooth is on. Bring two boards close together to link automatically. Play free roam, race, or crown tag."},
};
