// Retro Game Cartridge Library renderer — authentic pixel-art cartridges on 155x155 circular AMOLED!
#include "lib_int.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static struct {
    bool blink;
} D;

void draw_prepare(void)
{
    D.blink = ((int)(L.t * 3.0f) & 1) != 0;
}

/* Color pair per retro cartridge plastic shell (main + shade) */
static void shell_colors(uint8_t idx, uint8_t *hi, uint8_t *dk)
{
    static const uint8_t HI[8] = {P_RED,    P_GOLD,    P_BLUE,    P_GREEN,    P_ORANGE,    P_PURPLE,    P_TEAL,    P_CYAN};
    static const uint8_t DK[8] = {P_RED_DK, P_GOLD_DK, P_BLUE_DK, P_GREEN_DK, P_ORANGE_DK, P_PURPLE_DK, P_TEAL_DK, P_CYAN_DK};
    *hi = HI[idx & 7];
    *dk = DK[idx & 7];
}

/* Blit a crisp 16x16 ASCII-encoded pixel-art cartridge icon */
static void blit_icon16(const band_t *B, int ox, int oy, const char *const rows[16])
{
    for (int y = 0; y < 16; y++) {
        int py = oy + y;
        if (py < B->y0 || py >= B->y1) continue;
        const char *row = rows[y];
        for (int x = 0; x < 16; x++) {
            uint8_t col;
            switch (row[x]) {
            case 'K': col = P_INK;       break;
            case 'W': col = P_WHITE;     break;
            case 'C': col = P_CREAM;     break;
            case 'S': col = P_GREY;      break;
            case 'D': col = P_DGREY;     break;
            case 'Y': col = P_GOLD;      break;
            case 'y': col = P_GOLD_DK;   break;
            case 'G': col = P_GREEN;     break;
            case 'g': col = P_GREEN_DK;  break;
            case 'c': col = P_CYAN;      break;
            case 'd': col = P_CYAN_DK;   break;
            case 'R': col = P_RED;       break;
            case 'r': col = P_RED_DK;    break;
            case 'B': col = P_BLUE;      break;
            case 'b': col = P_BLUE_DK;   break;
            case 'O': col = P_ORANGE;    break;
            case 'o': col = P_ORANGE_DK; break;
            default:  continue;
            }
            fill_rect(B, ox + x, py, 1, 1, col);
        }
    }
}

/* Crisp 16x16 retro pixel-art icons drawn inside each cartridge sticker label */
static void draw_cart_icon(const band_t *B, uint8_t icon, int ox, int oy)
{
    if (oy >= B->y1 || oy + 16 <= B->y0) return;
    switch (icon % 21) {
    case 0: { /* MONSTER VALE: 2D-HD JRPG Pyrokit Fire Fox on Emerald Meadow */
        static const char *const MV_ICON[16] = {
            "..KK.....KK.....",
            ".KRYK...KYRK....",
            ".KOYOKKKOYOK..K.",
            ".KOOOYOYOOOK.KYK",
            ".KOOOOOOOOOKKWYK",
            ".KOWKOOOWKOKKOYK",
            ".KCKKOCOKKCKKOYK",
            ".KoCCCKCCCoKROYK",
            "..KKCWWWCKKROOYK",
            "..KoCWWWCoKROOK.",
            "..KOoCCCoOOROK..",
            "..KOOoCoOOOKK...",
            ".GKooKGKooKGG...",
            "GGGKKGGGKKGGGg..",
            ".gGGGgGGGGgGGg..",
            "..gggggggggggg..",
        };
        blit_icon16(B, ox, oy, MV_ICON);
        break;
    }
    case 1: /* MINI GP: top-down formula kart + checkered flag accent */
        fill_rect(B, ox + 2, oy + 3, 3, 4, P_INK);
        fill_rect(B, ox + 11, oy + 3, 3, 4, P_INK);
        fill_rect(B, ox + 2, oy + 10, 3, 4, P_INK);
        fill_rect(B, ox + 11, oy + 10, 3, 4, P_INK);
        fill_rect(B, ox + 5, oy + 2, 6, 12, P_RED);
        fill_rect(B, ox + 6, oy + 1, 4, 2, P_GOLD);
        fill_rect(B, ox + 6, oy + 6, 4, 4, P_WHITE);
        fill_rect(B, ox + 7, oy + 7, 2, 2, P_CYAN);
        fill_rect(B, ox + 4, oy + 13, 8, 2, P_GOLD);
        break;
    case 2: /* RING ROAD: retro sports coupe + headlights */
        fill_rect(B, ox + 2, oy + 5, 12, 7, P_BLUE);
        fill_rect(B, ox + 4, oy + 3, 8, 4, P_CYAN);
        fill_rect(B, ox + 3, oy + 12, 3, 3, P_INK);
        fill_rect(B, ox + 10, oy + 12, 3, 3, P_INK);
        fill_rect(B, ox + 1, oy + 7, 2, 2, P_GOLD);
        fill_rect(B, ox + 13, oy + 7, 2, 2, P_RED);
        fill_rect(B, ox + 1, oy + 15, 14, 1, P_DGREY);
        break;
    case 3: /* LAMPLIGHT: glowing golden lantern */
        fill_rect(B, ox + 6, oy + 1, 4, 2, P_GOLD_DK);
        fill_rect(B, ox + 4, oy + 3, 8, 2, P_INK);
        fill_rect(B, ox + 4, oy + 5, 8, 7, P_GOLD);
        fill_rect(B, ox + 6, oy + 6, 4, 5, P_WHITE);
        fill_rect(B, ox + 3, oy + 12, 10, 2, P_INK);
        fill_rect(B, ox + 5, oy + 14, 6, 1, P_GOLD_DK);
        break;
    case 4: /* CHOMP: happy round jar pet */
        fill_rect(B, ox + 3, oy + 4, 10, 9, P_ORANGE);
        fill_rect(B, ox + 5, oy + 2, 6, 3, P_ORANGE);
        fill_rect(B, ox + 5, oy + 6, 2, 2, P_INK);
        fill_rect(B, ox + 9, oy + 6, 2, 2, P_INK);
        fill_rect(B, ox + 6, oy + 9, 4, 2, P_RED_DK);
        fill_rect(B, ox + 7, oy + 9, 2, 1, P_WHITE);
        fill_rect(B, ox + 4, oy + 13, 3, 2, P_ORANGE_DK);
        fill_rect(B, ox + 9, oy + 13, 3, 2, P_ORANGE_DK);
        break;
    case 5: /* GIGAWATT: Neon Lightning GPU Chip */
        /* Gold IC pins along all 4 sides */
        fill_rect(B, ox + 4, oy + 1, 2, 2, P_GOLD);
        fill_rect(B, ox + 7, oy + 1, 2, 2, P_GOLD);
        fill_rect(B, ox + 10, oy + 1, 2, 2, P_GOLD);
        fill_rect(B, ox + 4, oy + 13, 2, 2, P_GOLD);
        fill_rect(B, ox + 7, oy + 13, 2, 2, P_GOLD);
        fill_rect(B, ox + 10, oy + 13, 2, 2, P_GOLD);
        fill_rect(B, ox + 1, oy + 4, 2, 2, P_GOLD);
        fill_rect(B, ox + 1, oy + 7, 2, 2, P_GOLD);
        fill_rect(B, ox + 1, oy + 10, 2, 2, P_GOLD);
        fill_rect(B, ox + 13, oy + 4, 2, 2, P_GOLD);
        fill_rect(B, ox + 13, oy + 7, 2, 2, P_GOLD);
        fill_rect(B, ox + 13, oy + 10, 2, 2, P_GOLD);
        /* Silicon GPU package + green PCB trim */
        fill_rect(B, ox + 3, oy + 3, 10, 10, P_GREEN_DK);
        fill_rect(B, ox + 4, oy + 4, 8, 8, P_INK);
        /* Glowing high-voltage lightning bolt across GPU die */
        fill_rect(B, ox + 8, oy + 4, 3, 2, P_GOLD);
        fill_rect(B, ox + 6, oy + 6, 4, 2, P_GOLD);
        fill_rect(B, ox + 7, oy + 7, 4, 2, P_WHITE);
        fill_rect(B, ox + 6, oy + 9, 3, 2, P_GOLD);
        fill_rect(B, ox + 5, oy + 11, 2, 1, P_CYAN);
        break;
    case 6: /* CRYPT RUSH: Dungeon Crest Shield + Glowing Rune Sword */
        /* Crossed silver sword pommel & blade peeking behind shield */
        fill_rect(B, ox + 1, oy + 1, 3, 3, P_GOLD);
        fill_rect(B, ox + 3, oy + 3, 2, 2, P_WHITE);
        fill_rect(B, ox + 12, oy + 1, 3, 3, P_GOLD);
        fill_rect(B, ox + 11, oy + 3, 2, 2, P_WHITE);
        fill_rect(B, ox + 2, oy + 12, 2, 3, P_WHITE);
        fill_rect(B, ox + 12, oy + 12, 2, 3, P_WHITE);
        /* Iron heater shield body */
        fill_rect(B, ox + 3, oy + 3, 10, 7, P_TEAL);
        fill_rect(B, ox + 4, oy + 10, 8, 3, P_TEAL);
        fill_rect(B, ox + 6, oy + 13, 4, 2, P_TEAL_DK);
        fill_rect(B, ox + 4, oy + 4, 8, 6, P_INK);
        /* Golden glowing dungeon emblem + cyan gem center */
        fill_rect(B, ox + 7, oy + 4, 2, 7, P_GOLD);
        fill_rect(B, ox + 5, oy + 6, 6, 2, P_GOLD);
        fill_rect(B, ox + 7, oy + 6, 2, 2, P_CYAN);
        break;
    case 7: { /* WARP DRIFT: Retro Vanguard Star Cruiser + Ringed Planet in Deep Space */
        static const char *const WD_ICON[16] = {
            "KKKKKKKKKKKKKKKK",
            "KWKKKKKKKKKKcBYK",
            "KKKKKKWKKKKBBYBK",
            "KKKKKSWSKKKYBBbK",
            "KKKcKSWSKcKYbbKK",
            "KKKSKWcWKSKKKKKK",
            "KKKDKScSKDKKKKWK",
            "KKDRSWBWSRDKKKKK",
            "KSRSWWSWWSRSKKYK",
            "KYDDSWDWSDDYKKKK",
            "KDKKDSKSDKKDKKKK",
            "KKKKOWKWOKKKcKKK",
            "KKKKRYKYRKKKKKKK",
            "KKWKKOKOKKKKKKWK",
            "KKKKKRKRKKKKKKKK",
            "KKKKKKKKKKKKKKKK",
        };
        blit_icon16(B, ox, oy, WD_ICON);
        break;
    }
    case 8: { /* NIGHT HEIST: Masked Midnight Burglar + Sparkling Crown Diamond */
        static const char *const NH_ICON[16] = {
            "bbbbbbbbbbbbbbbb",
            "bbKKKKKKbbbbWbbb",
            "bKDDDDDDKbbWcWbb",
            "bKDDDDDDKbcWWWcb",
            "bKCCCCCCKbcWcWcb",
            "bKWKKKKWKbbcccbb",
            "bKCCCCCCKbbbcbbb",
            "bbKCCCCKbbbbbbbb",
            "bKKKKKKKKbbYYbbb",
            "KDSWWWWSDKbYYbbb",
            "KDDDDDDDDKbyybbb",
            "KDSWWWWSDKbbbbbb",
            "KDDDDDDDDKbbbbbb",
            "bKKKKKKKKbbbbbbb",
            "bbbbbbbbbbbbbbbb",
            "bbbbbbbbbbbbbbbb",
        };
        blit_icon16(B, ox, oy, NH_ICON);
        break;
    }
    case 9: { /* HERO STORY: Pixel-Art Anime Hero + Crimson Dragon */
        static const char *const HS_ICON[16] = {
            "ccccccccYccYcccc",
            "cccccccKRYKYKccc",
            "ccccccKRRRRRRKcc",
            "cccccKRRRYWRRRKc",
            "cccccKRRRRRRRRRK",
            "cKbKccKKOORRRrRK",
            "KbbbKccKWWKRRrRK",
            "KCCCbKccKKKRRrrK",
            "KCCKCKcYccKRYYRK",
            "KCCCCKYYccKRYyRK",
            "cKKKKKYWccKRRRRK",
            "KRKBBKYKcccKRRKc",
            "KRKBBKKccccKRRKc",
            "cKKbbKccccccKKcc",
            "GGKKKKGGGGGGGGGG",
            "gGGGGgGGGGGGGGGg",
        };
        blit_icon16(B, ox, oy, HS_ICON);
        break;
    }
    case 10: { /* NOVA WING: High-Def 3D Swept-Delta Starfighter over Valkyrie Ocean */
        static const char *const NW_ICON[16] = {
            "bbbbbbbKKbbbbYYb",
            "bbbbbbKWWKbbYYYb",
            "bbGbbbKWWKbbbYYb",
            "bbGbbKWWWWKbbGbb",
            "bbGbbKWccWKbbGbb",
            "bbbbbKWccWKbbbbb",
            "bbbbKKWSSWKKbbbb",
            "bbbKBBWWWWBBKbbb",
            "bbKBBBWWWWBBBKbb",
            "bKWWBBWWWWBBWWKb",
            "KWWWBBWSSWBBWWWK",
            "KSSKKBWKKWBKKSSK",
            "KKKKKKYOOYKKKKKK",
            "BBBBbKKOYKKbBBBB",
            "BBcBBBKYYKBBcBBB",
            "bbbbBBBBBBBBbbbb",
        };
        blit_icon16(B, ox, oy, NW_ICON);
        break;
    }
    case 11: { /* BOTANICA 3D: Lush Sunlit Potted Plant in Terracotta Planter + Water Drop */
        static const char *const BT_ICON[16] = {
            "cccccccccccYYccc",
            "ccKKKcccccYYYYcc",
            "cKGGGKccKKcYYccc",
            "cKGgGGKKGGKccccc",
            "ccKGGgKGGgKccKcc",
            "cccKggKGgKccKcKc",
            "ccKKKggKKccKWcKc",
            ".KGGgKggKKccKKcc",
            ".KGGgKgKGGKccccc",
            "..KKKgKgGGKccccc",
            "..KOOOOOOOOOK...",
            "..KOOOoOOOOOK...",
            "...KOOoOOOOK....",
            "...KOOoOOOOK....",
            "....KOOOOOK.....",
            "...KKKKKKKKK....",
        };
        blit_icon16(B, ox, oy, BT_ICON);
        break;
    }
    case 12: { /* DISCO DROP: Sparkling 3D Chrome Disco Ball + Neon Circular Tetris Arcs */
        static const char *const DD_ICON[16] = {
            "KKKKKccccccKKKKK",
            "KKKccKKKKKKYYKKK",
            "KKcKKWKKKKKKYYKK",
            "KcKKKWWKSSKKKYYK",
            "KcKKKSWSWWSKKKYK",
            "KKKKKWSWSWSKKKKK",
            "KRKKKSWSSWSKKGKK",
            "KRKKKWSWWWSKKGKK",
            "KRKKKSSWSWSKKGKK",
            "KRKKKKSSDSKKKGKK",
            "KKKKKKKSSKKKKGKK",
            "KOKKKKKKKKKKKGKK",
            "KOOKKKWKKKWKKOKK",
            "KKOOKKKKKKKOOKKK",
            "KKKOOOKKKOOOKKKK",
            "KKKKKRRRRRKKKKKK",
        };
        blit_icon16(B, ox, oy, DD_ICON);
        break;
    }
    case 13: { /* PING PONG: Retro Arcade Table Tennis Paddle, Dashed Net & Glowing Ball */
        static const char *const PP_ICON[16] = {
            "KKKKKKKKKKKKKKKK",
            "KggggggKgggggggK",
            "KggggKKKKKgggggK",
            "KgggKRRRRRKggWWK",
            "KggKRRRRRRRKWWWK",
            "KggKRRRRRRRKWWKK",
            "KggKRRRRRRRKgggK",
            "KWWKRRRRRRKWWWWK",
            "KgggKRRRRKgggggK",
            "KggggKKKKggggggK",
            "KgggggKOOKgggggK",
            "KggggggKOOKggggK",
            "KgggggggKOOKgggK",
            "KggBBBBBBKKggggK",
            "KggggggKgggggggK",
            "KKKKKKKKKKKKKKKK",
        };
        blit_icon16(B, ox, oy, PP_ICON);
        break;
    }
    case 14: { /* HAMSTER SKIES: Cute Hamster-Ball Pilot & Bluejay Bird in Starry Sky */
        static const char *const HS2_ICON[16] = {
            "bbbbbbbbbbbbbbbb",
            "bWbbbccccbbbbbWb",
            "bbbbccKKccbbbbbb",
            "bbbKcObbOcKbbBbb",
            "bbKcOOOOOOcKBBBb",
            "bbKcORWOROcKBYBb",
            "bbKcOCCCCCcKBBbb",
            "bbKcOCCCCOcKbBbb",
            "bbbKcOOOOcKbbbbb",
            "bROObbccbbbbbWbb",
            "RYObbbbbbbbbbbbb",
            "bbbWbbbbYYYYbbbb",
            "bbbbbbbYYYYYYbbb",
            "bbbbbbYYKYYOYYbb",
            "bbbbbbbYYYYYYbbb",
            "bbbbbbbbbbbbbbbb",
        };
        blit_icon16(B, ox, oy, HS2_ICON);
        break;
    }
    case 15: { /* VENT BUDDY: Smiling Pac-Man Emotional Support Buddy + Voice Waves + Heart */
        static const char *const VB_ICON[16] = {
            "bbbbbbRbbRbbbbbb",
            "bbbbbRRRRRRbbbbb",
            "bbbbbbRRRRbbbbbb",
            "bbbbbbbRRbbbbbbb",
            "bbbbbKKKKKKbbbbb",
            "bcbdKYYYYYYKdbcb",
            "cbKKYYYYYYYYKKbc",
            "cbKYKWKYYKWKYKbc",
            "cbKYKKKYYKKKYKbc",
            "cbKRYKYYYYKYRKbc",
            "cbKYYYKYYKYYYKbc",
            "bcbdKYYKKYYKdbcb",
            "bbbbKYYYYYYyKbbb",
            "bbbbbKYYYYyKbbbb",
            "bbbbbbKKKKKbbbbb",
            "bbbbbbbbbbbbbbbb",
        };
        blit_icon16(B, ox, oy, VB_ICON);
        break;
    }
    case 16: { /* PAW POUNCE: Top-Down Cat-Play Mouse with Pink Ears & Curling Tail */
        static const char *const PP_ICON[16] = {
            "CCCCCCCCCCCCCCCC",
            "CCCCCCKKKKCCCCCC",
            "CCCCCCKRRKCCCCCC",
            "CCCCKSKSSKSKCCCC",
            "CCKKKSSSSSSKKKCC",
            "CKRRKSSWWSSKRRKC",
            "CKRRKSSWWSSKRRKC",
            "CCKKKSSSSSSKKKCC",
            "CCCCKSSWWSSKCCCC",
            "CCCCKSSSSDSKCCCC",
            "CCCCCKSDDDKCCCCC",
            "CCCCCCKKKKCCCCCC",
            "CCCCCCCKRRKCCCCC",
            "CCCCCCCCKRRKCCCC",
            "CCCCCCCKRRKCCCCC",
            "CCCCCCKRRKCCCCCC",
        };
        blit_icon16(B, ox, oy, PP_ICON);
        break;
    }
    case 17: { /* GAME DEMO: Photorealistic 3D Chrome Orb & 24K Gold Ring over Marble Checker */
        static const char *const GD_ICON[16] = {
            "bbbbbbbbbbbbbbbb",
            "bbbbBBccBBBBbbbb",
            "bbBBcKKKKcBBYbbb",
            "bbBcKWWWWKcBYybb",
            "bbBKWWccWWKBybbb",
            "bbBKWccccWKbbbbb",
            "bbBKcBBBBcKbbbbb",
            "bYYKBBddBBKbbbbb",
            "YyyKBBBBbBKYYbbb",
            "bbYKKddddKKyyYbb",
            "bbbYYKKKKYYYbbbb",
            "bDDbbYYYYbbDDbbb",
            "WWDWWDDWWDDWWDWW",
            "DDWDDWWDDWWDDWDD",
            "WWDWWccWWDDWWDWW",
            "DDWDDccDDWWDDWDD",
        };
        blit_icon16(B, ox, oy, GD_ICON);
        break;
    }
    case 18: { /* POCKET WATCH: 24K Gold Grand Complication Pocket Watch w/ Crown, Bow, Moonphase & Blued Hands */
        static const char *const PW_ICON[16] = {
            "KKKKKYYYYYYKKKKK",
            "KKKKYKKKKKKYKKKK",
            "KKKKYKYYYYKYKKKK",
            "KKKKKYYYYYYKKKKK",
            "KKKYYYYYYYYYYKKK",
            "KKYYKKbYYbKKYYKK",
            "KYYKOYKbbKYSKYYK",
            "KYKOOYKKKKYSWKYK",
            "KYKKBKKRRKKBKKYK",
            "KYKSWKBKKBKYOKYK",
            "KYYKSKYYYYKOYKYY",
            "KKYYKKYKKYKKYYKK",
            "KKKYYYYYYYYYYKKK",
            "KKKKyyyyyyyyKKKK",
            "KKKKKKKKKKKKKKKK",
            "KKKKKKKKKKKKKKKK",
        };
        blit_icon16(B, ox, oy, PW_ICON);
        break;
    }
    case 19: { /* BOMB BLITZ: Retro Chibi Bomber, Sizzling Cartoon Bomb & Blazing Cross Flame */
        static const char *const BB_ICON[16] = {
            "ggggggggggYggYgg",
            "gGGGGGGGGGgWYggG",
            "gGggKKggggYOWYgG",
            "gGgKWWKgggYOKggG",
            "gGKWWWWKggKKKggG",
            "gGKCKCKKgKDDDKgG",
            "gGgKKKKgKDWWDDKg",
            "gGgcWWcgKDWDDDKg",
            "gGgKKKKgKDDDDDKg",
            "gGgROORgKDDDDDKg",
            "gGROYYORKDDDDDKg",
            "gGRYWYORKKDDDKgG",
            "gGROYYORggKKKggG",
            "gGgROORggggggggG",
            "gGGGGGGGGGGGGGGG",
            "gggggggggggggggg",
        };
        blit_icon16(B, ox, oy, BB_ICON);
        break;
    }
    case 20: { /* ACE COURT: 2D-HD Emerald Tennis Court, Classic Strung Racket & Glowing Tennis Ball */
        static const char *const AC_ICON[16] = {
            "gggggggggggggggg",
            "gGWWGGGGGGKKKGGg",
            "gGWGGKKKGGKYWYKg",
            "gGWGKRCRKGYWWYYK",
            "gGWKRWCWRKYYYYYK",
            "gGWKRCWCRKKYYYKg",
            "gGWKRWCWRKGKKKgg",
            "gWWWKRRRKWWSWSWg",
            "gGWGGKRKGGSWSWSg",
            "gGWGGGKoKGGGGGGg",
            "gGWGGGGKoOKGGGGg",
            "gGWGGGGGKoOKGGGg",
            "gGWGGGGGGKoOKGGg",
            "gGWGGGGGGGKKGGGg",
            "gGWWWWWWWWWWWWGg",
            "gggggggggggggggg",
        };
        blit_icon16(B, ox, oy, AC_ICON);
        break;
    }
    default: /* GENERIC RETRO GAME STAR */
        fill_rect(B, ox + 6, oy + 2, 4, 12, P_GOLD);
        fill_rect(B, ox + 2, oy + 6, 12, 4, P_GOLD);
        fill_rect(B, ox + 4, oy + 4, 8, 8, P_CYAN);
        fill_rect(B, ox + 6, oy + 6, 4, 4, P_WHITE);
        break;
    }
}

/* Draw an authentic chunky 16-bit Retro Game Cartridge centered at (cx, y0) */
static void draw_cartridge(const band_t *B, const lib_game_t *g, int cx, int y0, bool show_pins)
{
    const int cw = 64, ch = 58;
    int x0 = cx - cw / 2;
    if (y0 >= B->y1 || y0 + ch + 8 <= B->y0) return;

    uint8_t hi, dk;
    shell_colors(g->shell, &hi, &dk);

    /* Drop shadow */
    fill_rect(B, x0 + 3, y0 + 4, cw, ch, P_INK);

    /* Outer molded plastic cartridge shell (notched upper-right corner like classic Game Boy!) */
    fill_rect(B, x0 + 2, y0, cw - 8, 2, hi);
    fill_rect(B, x0, y0 + 2, cw - 4, 4, hi);
    fill_rect(B, x0, y0 + 6, cw, ch - 6, hi);

    /* Darker bevel on right and bottom edges for 3D plastic feel */
    fill_rect(B, x0 + cw - 3, y0 + 6, 3, ch - 6, dk);
    fill_rect(B, x0, y0 + ch - 3, cw, 3, dk);
    fill_rect(B, x0, y0 + 2, 2, ch - 2, P_WHITE); /* subtle specular highlight */

    /* Top grip ribs (3 horizontal grooves like classic retro carts) */
    for (int r = 0; r < 3; r++) {
        int ry = y0 + 3 + r * 3;
        fill_rect(B, x0 + 5, ry, cw - 14, 1, dk);
        fill_rect(B, x0 + 5, ry + 1, cw - 14, 1, P_INK);
    }

    /* Recessed cream/white sticker label area */
    int lx = x0 + 7, ly = y0 + 14, lw = cw - 15, lh = 33;
    draw_box(B, lx, ly, lw, lh, P_LABEL_BG, P_INK);
    fill_rect(B, lx + 1, ly + 1, lw - 2, 4, dk); /* colored label header stripe */

    /* Pixel-art game icon centered inside sticker */
    draw_cart_icon(B, g->icon, cx - 9, ly + 7);

    /* Version sticker line at bottom of cartridge label */
    char vtag[16];
    snprintf(vtag, sizeof(vtag), "V%.12s", g->ver);
    int vw = text_width(vtag, 1);
    draw_text(B, vtag, cx - vw / 2 - 1, ly + lh - 8, P_INK, 1);

    /* Molded downward insert-direction triangle near bottom of shell */
    fill_rect(B, cx - 5, y0 + ch - 8, 10, 1, dk);
    fill_rect(B, cx - 3, y0 + ch - 7, 6, 1, dk);
    fill_rect(B, cx - 1, y0 + ch - 6, 2, 1, dk);

    /* Metallic gold edge connector pins peeking out the bottom */
    if (show_pins) {
        fill_rect(B, x0 + 8, y0 + ch, cw - 16, 5, P_INK);
        for (int px = x0 + 10; px < x0 + cw - 11; px += 4) {
            fill_rect(B, px, y0 + ch + 1, 2, 3, P_PIN_GOLD);
            fill_rect(B, px + 2, y0 + ch + 1, 1, 3, P_PIN_DK);
        }
    }
}

/* --- 1. Main Retro Cartridge Shelf (MODE_SHELF) --- */
static void draw_shelf(const band_t *B)
{
    fill_rect(B, 0, 0, LW, LH, P_BG);

    /* Minimal top status: Wi-Fi dot + clean index */
    uint8_t wcol = (L.net.wifi == WIFI_CONNECTED) ? P_GREEN
                 : (L.net.wifi == WIFI_CONNECTING) ? (D.blink ? P_GOLD : P_DGREY)
                 : (L.net.wifi == WIFI_AP_MODE) ? P_CYAN : P_RED;
    /* Compact tappable top WIFI pill (y=11..23, strictly inside top circular chord) */
    char hdr[32];
    if (L.net.wifi == WIFI_CONNECTING) snprintf(hdr, sizeof(hdr), "JOIN...");
    else if (L.ngames > 0) snprintf(hdr, sizeof(hdr), "WIFI %d/%d", L.cur + 1, L.ngames);
    else if (L.net.syncing) snprintf(hdr, sizeof(hdr), "SYNC");
    else snprintf(hdr, sizeof(hdr), "WIFI");
    int hw = text_width(hdr, 1);
    int pw = hw + 14;
    if (pw > 76) pw = 76;
    int px = LC - pw / 2;
    draw_box(B, px, 11, pw, 13, P_PANEL, (L.net.wifi == WIFI_CONNECTED) ? P_PANEL_EDGE : P_GOLD);
    fill_rect(B, px + 4, 15, 4, 5, wcol);
    draw_text(B, hdr, px + 10, 14, (L.net.wifi == WIFI_CONNECTED) ? P_CREAM : P_GOLD, 1);

    if (L.ngames > 0) {
        /* Pure, uncluttered scrollable retro cartridge carousel — ZERO bottom buttons!
         * Installed cartridge is highlighted; tapping centered cart opens Install/Save prompt. */
        const int pitch = 74;
        for (int i = 0; i < L.ngames; i++) {
            int cx = LC + (int)floorf(((float)i - L.scroll) * (float)pitch + 0.5f);
            if (cx < -38 || cx > LW + 38) continue;
            int dist = cx - LC;
            if (dist < 0) dist = -dist;
            int yoff = dist > 20 ? 4 : 0;
            bool i_inst = lib_is_installed(&L.games[i]);
            bool i_upd  = lib_has_update(&L.games[i]);

            /* Glowing highlight frame around currently installed cartridge */
            if (i_inst) {
                uint8_t hcol = i_upd ? (D.blink ? P_GOLD : P_RED) : P_GREEN;
                draw_box(B, cx - 35, 31 + yoff, 70, 64, P_BG2, hcol);
                draw_box(B, cx - 34, 32 + yoff, 68, 62, P_BG2, hcol);
            }

            draw_cartridge(B, &L.games[i], cx, 34 + yoff, dist < 32);

            if (i_upd) {
                draw_btn(B, cx - 25, 27 + yoff, 50, 11, D.blink ? P_RED : P_GOLD_DK, P_GOLD, "UPDATE!", P_WHITE);
            } else if (i_inst) {
                draw_btn(B, cx - 29, 27 + yoff, 58, 11, P_GREEN_DK, P_GREEN, "INSTALLED", P_WHITE);
            }
        }

        const lib_game_t *g = &L.games[L.cur];
        bool inst  = lib_is_installed(g);
        bool upd   = lib_has_update(g);
        bool saved = lib_has_save(L.cur);

        /* Clean Game Title */
        draw_label(B, g->name, 105, upd ? P_GOLD : (inst ? P_GREEN : P_WHITE), 1);

        /* Subtle scroll dots (green = installed, gold = focused) */
        if (L.ngames > 1) {
            int dw = L.ngames * 8 - 4;
            int dx0 = LC - dw / 2;
            for (int i = 0; i < L.ngames; i++) {
                uint8_t dc = (i == L.cur) ? P_GOLD
                           : (lib_is_installed(&L.games[i]) ? P_GREEN : P_DGREY);
                fill_rect(B, dx0 + i * 8, 117, (i == L.cur) ? 5 : 4, 3, dc);
            }
        }
        if (saved && L.sto.valid) {
            uint32_t f_mb10 = (uint32_t)(((uint64_t)L.sto.slot_free * 10ULL + 524288ULL) / 1048576ULL);
            uint32_t t_mb10 = (uint32_t)(((uint64_t)L.sto.slot_total * 10ULL + 524288ULL) / 1048576ULL);
            char stxt[28];
            snprintf(stxt, sizeof(stxt), "SAVE * %u.%u/%u.%uM FREE",
                     (unsigned)(f_mb10 / 10), (unsigned)(f_mb10 % 10),
                     (unsigned)(t_mb10 / 10), (unsigned)(t_mb10 % 10));
            int sw = tiny_text_width(stxt);
            draw_tiny_text(B, stxt, LC - sw / 2, 125, P_CYAN);
        } else if (saved) {
            draw_label(B, "SAVED DATA", 124, P_CYAN, 1);
        } else if (L.sto.valid) {
            uint32_t f_mb10 = (uint32_t)(((uint64_t)L.sto.slot_free * 10ULL + 524288ULL) / 1048576ULL);
            uint32_t t_mb10 = (uint32_t)(((uint64_t)L.sto.slot_total * 10ULL + 524288ULL) / 1048576ULL);
            char stxt[28];
            snprintf(stxt, sizeof(stxt), "FREE %u.%u / %u.%uMB",
                     (unsigned)(f_mb10 / 10), (unsigned)(f_mb10 % 10),
                     (unsigned)(t_mb10 / 10), (unsigned)(t_mb10 % 10));
            int sw = tiny_text_width(stxt);
            draw_tiny_text(B, stxt, LC - sw / 2, 125, (L.sto.slot_total >= 4u * 1048576u) ? P_GREEN : P_CYAN);
        }
    } else {
        draw_label(B, "RETRO LIBRARY", 48, P_CYAN, 1);
        if (L.net.wifi == WIFI_CONNECTING || L.net.syncing) {
            draw_label(B, "CONNECTING...", 66, P_GOLD, 1);
            draw_label(B, L.net.ssid[0] ? L.net.ssid : "AUTO", 78, P_GREY, 1);
        } else {
            draw_label(B, "TAP WIFI ABOVE", 66, P_WHITE, 1);
            draw_label(B, "FOR WIFI SETUP", 78, P_CYAN, 1);
        }
    }

    /* Compact bottom footer: smaller 3x5 OS version + live pixel battery indicator */
    {
        const int fy = 135; /* battery icon y=135..141 (h=7), 3x5 text y=136..140 (h=5) */
        char osv[20];
        snprintf(osv, sizeof(osv), "V%.10s", plat_os_version());
        int vw = tiny_text_width(osv);

        bool show_bat = L.bat.valid && (L.bat.present || L.bat.usb);
        char btxt[16] = "";
        int bw_icon = show_bat ? 13 : 0;
        int bw_txt = 0;
        if (show_bat) {
            if (L.bat.present && L.bat.percent >= 0) {
                int pct = L.bat.percent > 100 ? 100 : L.bat.percent;
                snprintf(btxt, sizeof(btxt), "%d%%", pct);
            } else {
                snprintf(btxt, sizeof(btxt), "USB");
            }
            bw_txt = tiny_text_width(btxt);
        }

        int total_w = vw + (show_bat ? (6 + bw_icon + 2 + bw_txt) : 0);
        int x0 = LC - total_w / 2;

        /* Smaller crisp 3x5 OS version on left */
        draw_tiny_text(B, osv, x0, fy + 1, P_GREY);

        if (show_bat) {
            /* Subtle vertical dot divider */
            fill_rect(B, x0 + vw + 2, fy + 2, 1, 3, P_DGREY);

            int bx = x0 + vw + 6;
            bool low = L.bat.present && L.bat.percent >= 0 && L.bat.percent <= 20 && !L.bat.charging;
            uint8_t edge = L.bat.charging ? P_GOLD
                         : low ? (D.blink ? P_RED : P_GREY)
                         : (!L.bat.present && L.bat.usb) ? P_CYAN : P_GREY;

            /* 11x7 battery shell + 2x3 positive terminal nub on right */
            draw_box(B, bx, fy, 11, 7, P_INK, edge);
            fill_rect(B, bx + 11, fy + 2, 2, 3, edge);

            if (L.bat.present && L.bat.percent >= 0) {
                int cols = (L.bat.percent * 7 + 50) / 100;
                if (L.bat.percent > 0 && cols == 0) cols = 1;
                if (cols > 7) cols = 7;
                uint8_t fill_c = L.bat.charging ? P_GREEN
                               : (L.bat.percent > 50) ? P_GREEN
                               : (L.bat.percent > 20) ? P_GOLD : P_RED;
                if (cols > 0) fill_rect(B, bx + 2, fy + 2, cols, 3, fill_c);

                /* Crisp 3x5 golden lightning bolt overlaid when actively charging */
                if (L.bat.charging) {
                    uint8_t bolt_c = D.blink ? P_WHITE : P_GOLD;
                    fill_rect(B, bx + 5, fy + 1, 1, 1, bolt_c);
                    fill_rect(B, bx + 4, fy + 2, 2, 1, bolt_c);
                    fill_rect(B, bx + 4, fy + 3, 3, 1, bolt_c);
                    fill_rect(B, bx + 5, fy + 4, 2, 1, bolt_c);
                    fill_rect(B, bx + 5, fy + 5, 1, 1, bolt_c);
                }
            } else if (L.bat.usb) {
                /* USB power with no battery: cyan plug bar */
                fill_rect(B, bx + 2, fy + 2, 7, 3, P_CYAN);
            }

            uint8_t tcol = L.bat.charging ? P_GOLD
                         : low ? P_RED
                         : (!L.bat.present && L.bat.usb) ? P_CYAN : P_CREAM;
            draw_tiny_text(B, btxt, bx + bw_icon + 2, fy + 1, tcol);
        }
    }
}

/* --- 1b. Install / Overwrite & Persistent Save Data Prompt (MODE_CONFIRM) --- */
static void draw_confirm(const band_t *B)
{
    fill_rect(B, 0, 0, LW, LH, P_BG);
    if (L.ngames <= 0) return;
    const lib_game_t *g = &L.games[L.cur];
    bool inst  = lib_is_installed(g);
    bool upd   = lib_has_update(g);
    bool saved = lib_has_save(L.cur);

    draw_label(B, g->name, 13, P_GOLD, 1);

    char sub1[32] = "";
    char sub2[32] = "";
    if (inst && !upd) {
        snprintf(sub1, sizeof(sub1), saved ? "SAVED DATA FOUND!" : "INSTALLED V%.8s", g->ver);
        snprintf(sub2, sizeof(sub2), saved ? "KEEP OR DEL SAVE?" : "READY TO PLAY");
    } else if (upd) {
        snprintf(sub1, sizeof(sub1), "V%.6s -> V%.6s!", L.slot.ver, g->ver);
        snprintf(sub2, sizeof(sub2), saved ? "KEEP OR DEL SAVE?" : "OVERWRITES OLD VER");
    } else {
        if (L.slot.valid) {
            char up[16];
            snprintf(up, sizeof(up), "%.9s", L.slot.id);
            for (int i = 0; up[i]; i++)
                if (up[i] >= 'a' && up[i] <= 'z') up[i] = (char)(up[i] - 32);
            snprintf(sub1, sizeof(sub1), "REPLACE %.9s?", up);
        } else {
            snprintf(sub1, sizeof(sub1), "INSTALL V%.8s?", g->ver);
        }
        snprintf(sub2, sizeof(sub2), saved ? "HAS SAVED DATA!" : "DOWNLOAD OVER WIFI");
    }
    draw_label(B, sub1, 24, upd ? P_GOLD : (inst ? P_GREEN : P_CYAN), 1);
    draw_label(B, sub2, 34, saved ? P_GOLD : P_GREY, 1);

    if (saved) {
        const char *keep_lbl = (inst && !upd) ? "CONTINUE SAVE"
                             : (upd ? "UPD + KEEP SAVE" : "INST + KEEP SAVE");
        const char *del_lbl  = (inst && !upd) ? "NEW (DEL SAVE)"
                             : (upd ? "UPD + DEL SAVE" : "INST + DEL SAVE");
        draw_btn(B, 22, 46, 111, 17, P_GREEN_DK,  P_GREEN,      keep_lbl,     P_WHITE);
        draw_btn(B, 22, 66, 111, 17, P_RED_DK,    P_GOLD,       del_lbl,      P_WHITE);
        draw_btn(B, 28, 86, 99,  16, P_PURPLE_DK, P_PURPLE,     "WHAT'S NEW", P_GOLD);
        draw_btn(B, 42, 106, 71, 16, P_PANEL,     P_PANEL_EDGE, (inst && !upd) ? "BACK" : "CANCEL", P_WHITE);
    } else {
        const char *go_lbl = (inst && !upd) ? "PLAY GAME"
                           : (upd ? "UPDATE NOW" : "INSTALL NOW");
        uint8_t go_bg = (inst && !upd) ? P_GREEN_DK : (upd ? P_ORANGE_DK : P_BLUE_DK);
        uint8_t go_ed = (inst && !upd) ? P_GREEN    : (upd ? P_GOLD      : P_CYAN);
        draw_btn(B, 22, 52, 111, 19, go_bg,       go_ed,        go_lbl,       P_WHITE);
        draw_btn(B, 26, 76, 103, 18, P_PURPLE_DK, P_PURPLE,     "WHAT'S NEW", P_GOLD);
        draw_btn(B, 40, 100, 75, 18, P_PANEL,     P_PANEL_EDGE, (inst && !upd) ? "BACK" : "CANCEL", P_WHITE);
    }
}

/* --- 2. Cartridge Details & "What's New" Changelog (MODE_INFO) --- */
static void draw_info(const band_t *B)
{
    fill_rect(B, 0, 0, LW, LH, P_BG);
    if (L.ngames <= 0) return;
    const lib_game_t *g = &L.games[L.cur];
    bool inst = lib_is_installed(g);
    bool upd  = lib_has_update(g);

    draw_label(B, g->name, 13, P_GOLD, 1);

    char meta[32];
    bool too_big = (L.sto.valid && g->size > 0 && g->size > L.sto.slot_total);
    if (too_big) {
        uint32_t s_mb10 = (uint32_t)(((uint64_t)g->size * 10ULL + 524288ULL) / 1048576ULL);
        snprintf(meta, sizeof(meta), "TOO BIG (%u.%uMB)!", (unsigned)(s_mb10 / 10), (unsigned)(s_mb10 % 10));
        draw_label(B, meta, 24, P_RED, 1);
    } else if (upd) {
        snprintf(meta, sizeof(meta), "V%.7s -> V%.7s!", L.slot.ver, g->ver);
        draw_label(B, meta, 24, P_GREEN, 1);
    } else if (g->size > 0) {
        if (L.sto.valid) {
            uint32_t t_mb10 = (uint32_t)(((uint64_t)L.sto.slot_total * 10ULL + 524288ULL) / 1048576ULL);
            snprintf(meta, sizeof(meta), "V%.6s %uKB/%u.%uM", g->ver,
                     (unsigned)((g->size + 1023) / 1024),
                     (unsigned)(t_mb10 / 10), (unsigned)(t_mb10 % 10));
        } else {
            snprintf(meta, sizeof(meta), "V%.8s  %uKB", g->ver, (unsigned)((g->size + 1023) / 1024));
        }
        draw_label(B, meta, 24, P_CYAN, 1);
    } else {
        snprintf(meta, sizeof(meta), "V%.8s  IN SLOT", g->ver);
        draw_label(B, meta, 24, P_GREEN, 1);
    }

    draw_label(B, g->genre, 34, P_GREY, 1);

    /* "WHAT'S NEW" Update Notes Card */
    draw_box(B, 14, 45, 127, 64, P_PANEL, upd ? P_GOLD : P_PANEL_EDGE);
    draw_text(B, "WHAT'S NEW:", 20, 49, P_GOLD, 1);

    int start = L.note_page * 4;
    if (start >= g->note_n) start = 0;
    for (int i = 0; i < 4 && (start + i) < g->note_n; i++) {
        char line[30];
        snprintf(line, sizeof(line), "*%.22s", g->notes[start + i]);
        draw_text(B, line, 18, 60 + i * 11, P_WHITE, 1);
    }
    if (g->note_n == 0) {
        draw_text(B, "READY TO PLAY!", 24, 68, P_CREAM, 1);
    }

    /* Bottom buttons: PLAY / UPD! / INSTALL | BACK */
    const char *act = (inst && !upd) ? "PLAY" : (upd ? "UPDATE!" : "INSTALL");
    uint8_t act_bg  = (inst && !upd) ? P_GREEN_DK : (upd ? P_ORANGE_DK : P_BLUE_DK);
    uint8_t act_ed  = (inst && !upd) ? P_GREEN    : (upd ? P_GOLD      : P_CYAN);
    draw_btn(B, 27, 114, 53, 16, act_bg, act_ed, act, P_WHITE);
    draw_btn(B, 83, 114, 45, 16, P_PANEL, P_PANEL_EDGE, "BACK", P_WHITE);
}

/* --- 3. Live Wi-Fi OTA Cartridge Download & Flash (MODE_INSTALL) --- */
static void draw_install(const band_t *B)
{
    fill_rect(B, 0, 0, LW, LH, P_BG);
    const lib_game_t *g = (L.ngames > 0) ? &L.games[L.cur] : NULL;

    draw_label(B, L.net.inst_st == INST_ERROR ? "FAILED" : "INSTALLING", 13,
               L.net.inst_st == INST_ERROR ? P_RED : P_GOLD, 1);

    if (g) {
        /* Cartridge gently bobbing down into the console slot while flashing */
        int bob = (L.net.inst_st == INST_DOWNLOAD || L.net.inst_st == INST_VERIFY)
                ? (int)(sinf(L.t * 6.0f) * 2.5f) : 0;
        draw_cartridge(B, g, LC, 25 + bob, true);
    }

    int pct = 0;
    if (L.net.inst_total > 0) {
        pct = (int)((uint64_t)L.net.inst_done * 100ULL / (uint64_t)L.net.inst_total);
        if (pct > 100) pct = 100;
    }

    /* Progress Bar */
    draw_box(B, 22, 93, 111, 12, P_INK, P_PANEL_EDGE);
    int fw = (107 * pct) / 100;
    if (fw > 0) {
        uint8_t fc = (L.net.inst_st == INST_ERROR) ? P_RED
                   : (L.net.inst_st == INST_DONE)  ? P_GREEN : P_CYAN;
        fill_rect(B, 24, 95, fw, 8, fc);
    }

    char prog[40];
    if (L.net.inst_st == INST_ERROR) {
        snprintf(prog, sizeof(prog), "%.22s", L.net.inst_msg[0] ? L.net.inst_msg : "NET ERROR");
        draw_label(B, prog, 108, P_RED, 1);
        draw_btn(B, 28, 120, 46, 15, P_BLUE_DK, P_CYAN, "RETRY", P_WHITE);
        draw_btn(B, 80, 120, 46, 15, P_PANEL, P_PANEL_EDGE, "BACK", P_WHITE);
    } else {
        snprintf(prog, sizeof(prog), "%d%% %u/%uKB", pct,
                 (unsigned)(L.net.inst_done / 1024),
                 (unsigned)((L.net.inst_total + 1023) / 1024));
        draw_label(B, prog, 109, P_WHITE, 1);
        draw_label(B, L.net.inst_msg[0] ? L.net.inst_msg : "FLASHING...", 121, P_GOLD, 1);
    }
}

/* --- 4. Wi-Fi & Server Screen (MODE_WIFI) --- */
static void draw_wifi(const band_t *B)
{
    fill_rect(B, 0, 0, LW, LH, P_BG);
    draw_label(B, "WIFI & IP", 13, P_CYAN, 1);

    char line1[28], line2[28];
    if (L.net.wifi == WIFI_CONNECTED) {
        snprintf(line1, sizeof(line1), "%.16s", L.net.ssid[0] ? L.net.ssid : L.net.ip);
        draw_label(B, line1, 24, P_GREEN, 1);
    } else if (L.net.wifi == WIFI_CONNECTING) {
        snprintf(line1, sizeof(line1), "JOIN %.11s", L.net.ssid);
        draw_label(B, line1, 24, P_GOLD, 1);
    } else {
        draw_label(B, L.net.err[0] ? L.net.err : "NO WIFI SET", 24, P_RED, 1);
    }

    const char *srv = L.net.server_url;
    if (!strncmp(srv, "https://", 8)) srv += 8;
    else if (!strncmp(srv, "http://", 7)) srv += 7;
    snprintf(line2, sizeof(line2), "%.20s", srv[0] ? srv : "VERCEL DEFAULT");
    draw_label(B, line2, 34, P_GREY, 1);

    bool is_def = plat_net_is_default_server(L.net.server_url);
    draw_btn(B, 22, 46, 111, 17, P_GREEN_DK,  P_GOLD,       "PICK WIFI NET",  P_WHITE);
    draw_btn(B, 22, 66, 111, 17, P_PURPLE_DK, P_CYAN,       "PHONE SETUP AP", P_GOLD);
    draw_btn(B, 22, 86, 53,  17, P_BLUE_DK,   P_CYAN,       "SYNC",           P_WHITE);
    draw_btn(B, 79, 86, 54,  17, is_def ? P_PANEL : P_GREEN_DK,
             is_def ? P_CYAN : P_GREEN,
             is_def ? "LAN IP" : "VERCEL", P_WHITE);
    draw_btn(B, 42, 108, 71, 17, P_PANEL,     P_PANEL_EDGE, "BACK",           P_WHITE);
    if (L.sto.valid) {
        uint32_t f_mb10 = (uint32_t)(((uint64_t)L.sto.slot_free * 10ULL + 524288ULL) / 1048576ULL);
        uint32_t t_mb10 = (uint32_t)(((uint64_t)L.sto.slot_total * 10ULL + 524288ULL) / 1048576ULL);
        char stxt[32];
        snprintf(stxt, sizeof(stxt), "SLOT %u.%u/%u.%uMB FREE",
                 (unsigned)(f_mb10 / 10), (unsigned)(f_mb10 % 10),
                 (unsigned)(t_mb10 / 10), (unsigned)(t_mb10 % 10));
        int sw = tiny_text_width(stxt);
        draw_tiny_text(B, stxt, LC - sw / 2, 130, (L.sto.slot_total >= 4u * 1048576u) ? P_GREEN : P_CYAN);
    }
}

/* --- 4b. On-Device Nearby 2.4 GHz Wi-Fi Network Picker (MODE_WIFI_SCAN) --- */
static void draw_wifi_scan(const band_t *B)
{
    fill_rect(B, 0, 0, LW, LH, P_BG);
    draw_label(B, "PICK WIFI", 13, P_GOLD, 1);

    if (L.scanning) {
        draw_label(B, "SCANNING 2.4GHZ", 56, P_CYAN, 1);
        draw_label(B, "PLEASE WAIT...", 70, P_GREY, 1);
    } else if (L.scan_n <= 0) {
        draw_label(B, "NO WIFI FOUND", 56, P_RED, 1);
        draw_label(B, "TAP SCAN AGAIN", 70, P_GREY, 1);
    } else {
        int pages = (L.scan_n + 3) / 4;
        char sub[36];
        snprintf(sub, sizeof(sub), "TAP NET (%d/%d)", L.scan_page + 1, pages > 0 ? pages : 1);
        draw_label(B, sub, 24, P_CYAN, 1);

        for (int row = 0; row < 4; row++) {
            int idx = L.scan_page * 4 + row;
            if (idx >= L.scan_n) break;
            const lib_wifi_ap_t *ap = &L.scan_aps[idx];
            int ry = 36 + row * 19;
            bool is_cur = (L.net.wifi == WIFI_CONNECTED && !strcmp(L.net.ssid, ap->ssid));
            uint8_t bg = is_cur ? P_GREEN_DK : P_PANEL;
            uint8_t ed = is_cur ? P_GREEN : (ap->saved ? P_CYAN : P_PANEL_EDGE);
            draw_box(B, 17, ry, 121, 16, bg, ed);

            char lbl[16];
            snprintf(lbl, sizeof(lbl), "%.14s", ap->ssid);
            draw_text(B, lbl, 21, ry + 5, is_cur ? P_WHITE : P_CREAM, 1);

            /* Saved (*) / Locked (#) / Open indicator */
            if (ap->saved) draw_text(B, "*", 110, ry + 5, P_GOLD, 1);
            else if (ap->locked) draw_text(B, "L", 110, ry + 5, P_GREY, 1);

            /* 3-bar RSSI signal meter at x=121..133 */
            int bars = (ap->rssi > -58) ? 3 : ((ap->rssi > -72) ? 2 : 1);
            for (int b = 0; b < 3; b++) {
                int bh = 3 + b * 3;
                uint8_t bc = (b < bars) ? (bars >= 2 ? P_GREEN : P_GOLD) : P_DGREY;
                fill_rect(B, 121 + b * 4, ry + 13 - bh, 3, bh, bc);
            }
        }
    }

    draw_btn(B, 28, 114, 31, 16, P_PANEL,   P_PANEL_EDGE, "NEXT", P_WHITE);
    draw_btn(B, 62, 114, 31, 16, P_BLUE_DK, P_CYAN,       "SCAN", P_WHITE);
    draw_btn(B, 96, 114, 31, 16, P_PANEL,   P_PANEL_EDGE, "BACK", P_WHITE);
}

/* --- 4c. On-Device Circular Touch Keyboard for Wi-Fi Password (MODE_KEYB) --- */
static void draw_keyb(const band_t *B)
{
    fill_rect(B, 0, 0, LW, LH, P_BG);

    char title[16];
    snprintf(title, sizeof(title), "%.12s", L.kb_ssid);
    draw_label(B, title, 13, P_GOLD, 1);

    uint8_t page = (uint8_t)(L.kb_page % LIB_KB_PAGES);
    static const uint8_t KCOL[LIB_KB_PAGES] = {P_CYAN, P_GOLD, P_WHITE, P_GREEN};
    static const uint8_t KED[LIB_KB_PAGES]  = {P_PANEL_EDGE, P_GOLD, P_PANEL_EDGE, P_GREEN};
    static const uint8_t BEDGE[LIB_KB_PAGES]= {P_CYAN, P_GOLD, P_CYAN, P_GREEN};
    uint8_t kcol = KCOL[page];
    uint8_t ked  = KED[page];

    /* Password text input box (cyan = lowercase, gold = UPPERCASE, white = digits/symbols) */
    draw_box(B, 20, 24, 115, 16, P_INK, BEDGE[page]);
    const char *vis = L.kb_pass;
    int vlen = L.kb_len;
    if (vlen > 16) { vis = L.kb_pass + (vlen - 16); vlen = 16; }
    for (int i = 0; i < vlen; i++) {
        char cs[2] = {vis[i], '\0'};
        uint8_t cc = (vis[i] >= 'a' && vis[i] <= 'z') ? P_CYAN
                   : (vis[i] >= 'A' && vis[i] <= 'Z') ? P_GOLD : P_WHITE;
        if (vis[i] == ' ') {
            /* Visible faint space marker inside password preview box */
            fill_rect(B, 24 + i * 6 + 1, 35, 3, 1, P_DGREY);
        } else {
            draw_text(B, cs, 24 + i * 6, 29, cc, 1);
        }
    }
    if (D.blink) draw_text(B, "_", 24 + vlen * 6, 29, P_WHITE, 1);

    /* 4 rows x 7 cols of large tappable keys cleanly inside circle (x=15..140) */
    const char *map = LIB_KB_KEYS[page];
    for (int row = 0; row < 4; row++) {
        for (int col = 0; col < 7; col++) {
            int kx = 15 + col * 18;
            int ky = 44 + row * 16;
            char ch = map[row * 7 + col];
            bool is_del = (ch == '\b');
            bool is_spc = (ch == ' ');
            draw_box(B, kx, ky, 17, 15,
                     is_del ? P_RED_DK : (is_spc ? P_BLUE_DK : P_PANEL),
                     is_del ? P_GOLD : (is_spc ? P_CYAN : ked));
            if (is_del) {
                /* Unmistakable left-arrow backspace icon (never confused with '<' symbol!) */
                fill_rect(B, kx + 4, ky + 7, 9, 1, P_GOLD);
                fill_rect(B, kx + 5, ky + 6, 2, 3, P_GOLD);
                fill_rect(B, kx + 6, ky + 5, 1, 5, P_GOLD);
            } else if (is_spc) {
                /* Clear spacebar cup icon |_ _| */
                fill_rect(B, kx + 4, ky + 9, 9, 2, P_WHITE);
                fill_rect(B, kx + 4, ky + 7, 2, 2, P_WHITE);
                fill_rect(B, kx + 11, ky + 7, 2, 2, P_WHITE);
            } else {
                char ks[2] = {ch, '\0'};
                draw_text(B, ks, kx + 6, ky + 4, kcol, 1);
            }
        }
    }

    static const char *const MLBL[LIB_KB_PAGES] = {"LOW", "CAP", "123", "SYM"};
    draw_btn(B, 28, 112, 30, 16, P_PURPLE_DK, BEDGE[page], MLBL[page], kcol);
    draw_btn(B, 61, 112, 34, 16, P_GREEN_DK,  P_GREEN,     "JOIN",     P_WHITE);
    draw_btn(B, 98, 112, 29, 16, P_PANEL,     P_PANEL_EDGE,"BACK",     P_WHITE);
}

/* --- 5. SoftAP Setup Portal Active Screen (MODE_AP_SETUP) --- */
static void draw_ap_setup(const band_t *B)
{
    fill_rect(B, 0, 0, LW, LH, P_BG);
    draw_label(B, "WIFI SETUP", 14, P_GOLD, 1);
    draw_label(B, "1. JOIN WIFI:", 32, P_GREY, 1);
    draw_label(B, "RETROCART-SETUP", 44, P_CYAN, 1);
    draw_label(B, "2. OPEN BROWSER:", 62, P_GREY, 1);
    draw_label(B, "192.168.4.1", 74, P_GREEN, 1);
    draw_label(B, "PICK WIFI + IP", 92, P_WHITE, 1);
    draw_btn(B, 40, 112, 75, 17, P_RED_DK, P_GOLD, "CANCEL", P_WHITE);
}

void draw_band(const band_t *B)
{
    if (L.mode == MODE_DARK) {
        fill_rect(B, 0, 0, LW, LH, P_BLACK);
        return;
    }

    switch (L.mode) {
    case MODE_SHELF:     draw_shelf(B); break;
    case MODE_CONFIRM:   draw_confirm(B); break;
    case MODE_INFO:      draw_info(B); break;
    case MODE_INSTALL:   draw_install(B); break;
    case MODE_WIFI:      draw_wifi(B); break;
    case MODE_WIFI_SCAN: draw_wifi_scan(B); break;
    case MODE_KEYB:      draw_keyb(B); break;
    case MODE_AP_SETUP:  draw_ap_setup(B); break;
    default:             fill_rect(B, 0, 0, LW, LH, P_BLACK); break;
    }

    if (L.banner_t > 0) {
        int bh = L.banner_b[0] ? 28 : 18;
        int by = LC - bh / 2;
        uint8_t bed = P_GOLD;
        if (!strncmp(L.banner_a, "WIFI ONLINE", 11) || !strncmp(L.banner_a, "WIFI READY", 10) ||
            !strcmp(L.banner_a, "SYNCED!")) {
            bed = P_GREEN;
        } else if (!strncmp(L.banner_a, "WIFI FAILED", 11)) {
            bed = P_RED;
        }
        draw_box(B, 18, by, LW - 36, bh, P_INK, bed);
        draw_label(B, L.banner_a, by + 5, bed, 1);
        if (L.banner_b[0]) draw_label(B, L.banner_b, by + 16, P_WHITE, 1);
    }

    /* Circular AMOLED bezel mask */
    int y0 = B->y0, y1 = B->y1;
    for (int y = y0; y < y1; y++) {
        int dy = y - LC;
        int r2 = VIEW_R * VIEW_R - dy * dy;
        uint8_t *row = B->px + (y - y0) * LWP;
        if (r2 <= 0) {
            memset(row, P_BLACK, LW);
        } else {
            int dx = (int)sqrtf((float)r2);
            int l = LC - dx, r = LC + dx + 1;
            if (l > 0) memset(row, P_BLACK, (size_t)l);
            if (r < LW) memset(row + r, P_BLACK, (size_t)(LW - r));
        }
    }
}
