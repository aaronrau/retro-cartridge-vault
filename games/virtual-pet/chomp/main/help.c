// The help pages: the menu's "?" (or saying "help") opens them; a tap turns the page and
// Chomp reads each one aloud. Drawn by draw_help() in draw.c.
//
// Line markup, on a card 17 characters wide (110 px; the round glass allows no more):
//   "LEFT|RIGHT"  two columns: the input (up to 9 characters) and what he does (up to 8)
//   "@X"          an icon, two characters wide: F food, D dice, S sound, B book, P party,
//                 H heart, M moon, ? help
//   "%1" "%2" "%3" his tummy, fun and zip bars, live, four characters wide
// Spoken text must stay under 200 characters (audio.c's queue item).
#include "game_int.h"

static const help_page_t PAGES[] = {
    {"HI. I AM CHOMP",
     {"I LIVE IN THIS", "JAR. LOOK AFTER", "ME: FEED ME, PLAY", "WITH ME, PUT ME", "TO BED. I GROW", "IN MY SLEEP."},
     "Hi. I am Chomp. I live in this jar. Feed me. Play with me. Put me to bed. I grow in my sleep. Tap for more.",
     false},
    {"MY THREE BARS",
     {"@F TUMMY %1", "FILL IT WITH FOOD", "@H FUN %2", "GAMES AND WISHES", "@M ZIP %3", "SLEEP FILLS IT"},
     "Three bars. Tummy: feed me. Fun: games and wishes. Zip: sleep. When one gets low, I ask.", false},
    {"MY MENU",
     {"SWIPE IN FROM THE", "EDGE OF THE GLASS", "SOUND: TAP OFF", "@F FOOD  @D GAME", "@S SOUND @B BOOK", "@P PARTY @? HELP"},
     "Swipe in from the edge for my menu. Food. Games. Sound: choose off, quiet, or loud. My book. Party. And this help. I remember your sound setting.", false},
    {"FEEDING",
     {"MENU, THEN FOOD.", "DRAG IT TO MY", "MOUTH, OR TILT", "AND IT ROLLS IN.", "DOTS ARE FREE.", "WIN PRIZE FOODS."},
     "Open the food tray. Drag the food to my mouth, or tilt so it rolls in. Dots are free. Win prize foods in games.",
     false},
    {"TOUCH ME",
     {"TAP|BOOP", "STROKE|LOVE", "SCRIBBLE|TICKLE", "FLICK|PINBALL", "DRAG ME|STRETCH", "RUB|CLEAN UP"},
     "Tap me. Stroke me slowly. Scribble on me to tickle. Flick me. Drag me and I stretch. Rub away crumbs.", false},
    {"TILT AND SHAKE",
     {"TILT|I ROLL", "SHAKE|GENTLY!", "JIGGLE|SURPRISE", "FLIP|MY BACK", "SPIN FLAT|ZOOMIES", "ROCK ME|SLEEPY"},
     "Tilt the jar and I roll. Shake me gently. Jiggle for a surprise. Flip me over and back. Spin me flat on the "
     "table. Rock me and I get sleepy.",
     false},
    {"TALK TO ME",
     {"HOLD BOOT, TALK,", "THEN LET GO. TRY:", "HAVE A SNACK", "TELL ME A JOKE", "PLAY A GAME", "SING A SONG"},
     "Hold the boot button and talk. Let go when you are done. Try: tell me a joke.", false},
    {"BUTTONS",
     {"BOOT TAP|I HOP", "BOOT HOLD|I LISTEN", "PWR TAP|LIGHTS", "PWR HOLD|OFF", "", "FACE DOWN: PAUSE"},
     "Tap boot and I hop. Hold it and I listen. Tap power for the lights. Hold it to switch me off. Face down, I "
     "pause.",
     false},
    {"BEDTIME",
     {"WHEN I YAWN, PUT", "ME TO BED:", "PWR: LIGHTS OFF", "OR ROCK ME SLOWLY", "OR SAY GOOD NIGHT", "TOUCH ME TO WAKE."},
     "When I yawn, put me to bed. Turn the lights off. Or rock me slowly. Or say good night. Touch me to wake me up.",
     false},
    {"GROWING UP",
     {"FEED ME, PLAY,", "WEAR ME OUT, THEN", "BED: I GROW.", "BABY>KID>TEEN>", "GROWN. HOW YOU", "PLAY PICKS MY HAT"},
     "Look after me until I am tired. Then bed, and I grow in my sleep. The ring shows how close I am. How you play "
     "picks my hat.",
     true},
    {"GAMES AND WISHES",
     {"@D IN THE MENU OR", "SAY PLAY A GAME.", "WIN PRIZE FOODS.", "A THOUGHT BUBBLE", "IS A WISH. GRANT", "IT FOR A PRIZE."},
     "Play games to win prize food. The thought bubble is my wish. Grant it, and you get a prize.", false},
    {"VISITORS",
     {"THINGS DROP IN!", "CLOUD|BLOW/JIG", "GHOST|TAP/BLOW", "DUCK,BUG|TAP IT", "BOTTLE|TAP IT", "SHINIES GO IN @B"},
     "Now and then, things drop in. Snails, moths, clouds, bubbles, ducks, ghosts, planes, spiders. Blow clouds or "
     "ghosts. Tap the rest. Shinies go in my book.",
     false},
    {"MORE TO TRY",
     {"BOOT FAST|HOP HIGH", "PWR TWICE|MORNING", "STROKE ON|I MELT", "SLOW DRAG|POUNCE", "JUST WAIT|SHOWTIME",
      "KEVIN HID|FIND HIM"},
     "Boop me fast. Lights off and straight back on. Keep stroking. Drag a slow finger on the glass. Or just wait "
     "and watch.",
     false},
    {"PRIZE FOODS",
     {"BROCCOLI|TICKLE!", "CHILI|BLOW/JIG", "ICE|STROKE", "SODA|TAP BURP", "GUM|TAP BOOT", "PANCAKE|JIGGLE"},
     "Prize food tips. Broccoli: tickle me first, or tip it out. Chili: blow or jiggle. Ice: stroke warm. Soda: tap "
     "to burp. Gum: tap boot. Pancake: jiggle or flick.",
     false},
    {"EVEN MORE FUN",
     {"THOUGHT|TAP CLUE", "SWIRL ME|BATH!", "TAP GLASS|DRUMBEAT", "PULL UP|PEEK OUT", "USB STRAW|TUG IT",
      "CLAP LOUD|EEK!"},
     "More tricks. Tap my thought bubble for a clue. Swirl me for a bath. Tap glass for a beat. Pull me up to peek. "
     "Tug my straw. Clap loud. That is all. Go on then.",
     false},
};

int help_count(void) { return (int)(sizeof(PAGES) / sizeof(PAGES[0])); }

const help_page_t *help_page(int i)
{
    if (i < 0) i = 0;
    if (i >= help_count()) i = help_count() - 1;
    return &PAGES[i];
}
