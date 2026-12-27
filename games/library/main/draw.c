// HD-2D True-Color RGB565 (232x232 -> 464x464 2x AMOLED) Cartridge Shelf, Icons & System UI Renderer.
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

/* Color pair per retro cartridge plastic shell / ride awning (main + shade) */
void draw_shell_colors(uint8_t idx, uint8_t *hi, uint8_t *dk)
{
    static const uint8_t HI[8] = {P_RED,    P_GOLD,    P_BLUE,    P_GREEN,    P_ORANGE,    P_PURPLE,    P_TEAL,    P_CYAN};
    static const uint8_t DK[8] = {P_RED_DK, P_GOLD_DK, P_BLUE_DK, P_GREEN_DK, P_ORANGE_DK, P_PURPLE_DK, P_TEAL_DK, P_CYAN_DK};
    *hi = HI[idx & 7];
    *dk = DK[idx & 7];
}

static bool icon16_char_color(char ch, uint8_t *col_out)
{
    uint8_t col;
    switch (ch) {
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
    case 'P': col = P_PINK;      break;
    case 'p': col = P_PINK_DK;   break;
    case 'M': col = P_PURPLE;    break;
    case 'm': col = P_PURPLE_DK; break;
    case 'T': col = P_TEAL;      break;
    case 't': col = P_TEAL_DK;   break;
    default:  return false;
    }
    *col_out = col;
    return true;
}

/* Blit a crisp 16x16 ASCII-encoded pixel-art cartridge icon at integer scale (1x = 16x16, 2x = 32x32) */
static void blit_icon16_scaled(const band_t *B, int ox, int oy, int scale, const char *const rows[16])
{
    for (int y = 0; y < 16; y++) {
        int py = oy + y * scale;
        if (py >= B->y1 || py + scale <= B->y0) continue;
        const char *row = rows[y];
        for (int x = 0; x < 16; x++) {
            uint8_t col;
            if (!icon16_char_color(row[x], &col)) continue;
            fill_rect565(B, ox + x * scale, py, scale, scale, C(col));
        }
    }
}

/* Blit a flat 256-char server-sent 16x16 ASCII pixel-art icon (zero OS reflash custom art!) */
static void blit_icon16_flat_scaled(const band_t *B, int ox, int oy, int scale, const char *art256)
{
    for (int y = 0; y < 16; y++) {
        int py = oy + y * scale;
        if (py >= B->y1 || py + scale <= B->y0) continue;
        for (int x = 0; x < 16; x++) {
            uint8_t col;
            if (!icon16_char_color(art256[y * 16 + x], &col)) continue;
            fill_rect565(B, ox + x * scale, py, scale, scale, C(col));
        }
    }
}

/* Helper macro so procedural icons scale seamlessly to 1x (16x16) or 2x (32x32) */
#define IRECT(x, y, w, h, c) fill_rect565(B, ox + (x) * sc, oy + (y) * sc, (w) * sc, (h) * sc, C(c))

void draw_cart_icon_scaled(const band_t *B, uint8_t icon, int ox, int oy, int sc)
{
    if (sc < 1) sc = 1;
    if (oy >= B->y1 || oy + 16 * sc <= B->y0) return;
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
        blit_icon16_scaled(B, ox, oy, sc, MV_ICON);
        break;
    }
    case 1: { /* MINI GP: Top-Down Red/White Formula Kart on Curbed Asphalt Circuit */
        static const char *const MG_ICON[16] = {
            "RRDDDDKKKKDDDDRR", "WWDDDKYYYYKDDDWW", "RRDDKKRRRRKKDDRR", "WWKSSKRRRRKSSKWW",
            "RRKDDKRWWRKDDKRR", "WWKDDKRRRRKDDKWW", "RRDDDKRWWRKDDDRR", "WWDDKRWccWRKDDWW",
            "RRDDKRWccWRKDDRR", "WWDDKRRRRRRKDDWW", "RRKSSKRRRRKSSKRR", "WWKDDKRRRRKDDKWW",
            "RRKDDKrrrrKDDKRR", "WWDDKYYYYYYKDDWW", "RRDDDKyyyyKDDDRR", "WWDDDDKKKKDDDDWW",
        };
        blit_icon16_scaled(B, ox, oy, sc, MG_ICON);
        break;
    }
    case 2: { /* RING ROAD: Top-Down Teal Sports Car on Lit City Avenue */
        static const char *const RR_ICON[16] = {
            "ooYSDDDYYDDDSYoo", "oooSDDDDDDDDSooo", "ooYSDDDYYDDDSYoo", "oooSDDKYYKDDSooo",
            "ooYSDKTTTTKDSYoo", "oooSDKcTTcKDSooo", "ooYSDKccccKDSYoo", "oooSDKcWWcKDSooo",
            "ooYSDKTTTTKDSYoo", "oooSDKTTTTKDSooo", "ooYSDKtTTtKDSYoo", "oooSDKRttRKDSooo",
            "ooYSDDKKKKDDSYoo", "oooSDDDYYDDDSooo", "ooYSDDDYYDDDSYoo", "oooSDDDDDDDDSooo",
        };
        blit_icon16_scaled(B, ox, oy, sc, RR_ICON);
        break;
    }
    case 3: { /* LAMPLIGHT: Glowing Brass Dungeon Lantern over Emerald Meadow */
        static const char *const LL_ICON[16] = {
            "bbbbbbKKKKbbbbbb", "bbbbbKyYYyKbbbbb", "bbbbbbKyyKbbbbbb", "bbbbKKyyyyKKbbbb",
            "bbbKyyyyyyyyKbbb", "bbKKKYYYYYYKKKbb", "bbyKYWYYYYWYKybb", "bbYKYWWWWWYYKYbb",
            "bbYKYWWWWWYYKYbb", "bbyKYWYYYYWYKybb", "bbbKYYOYYOYYKbbb", "bbbKKyyyyyyKKbbb",
            "bbKyyyyyyyyyyKbb", "ggKKKKKKKKKKKKgg", "GGGGgGGGGGGgGGGG", "ggggGGGGGGGGgggg",
        };
        blit_icon16_scaled(B, ox, oy, sc, LL_ICON);
        break;
    }
    case 4: { /* CHOMP: Glossy Round Golden-Orange Virtual Pet w/ Anime Eyes & Blush */
        static const char *const CH_ICON[16] = {
            "bbbbbbbbbbbbbbbb", "bbbbbKKKKKKbbbbb", "bbbKKYYYYYYKKbbb", "bbKYYWYYYYYYYKbb",
            "bKYYWYYYYYYYOYKb", "bKYYYYYYYYYYOYKb", "bKYYWKYYYWKYOYKb", "bKYYKKYYYKKYOYKb",
            "bKYPYYYYYYPYOYKb", "bKYYYYKKKKYYOYKb", "bKYYYYKWWKYYOYKb", "bbKYYYOOOOYYOKbb",
            "bbbKOOYYYYOOKbbb", "bbbbKKOOOOOKbbbb", "bbbbbKKKKKKbbbbb", "bbbbbbbbbbbbbbbb",
        };
        blit_icon16_scaled(B, ox, oy, sc, CH_ICON);
        break;
    }
    case 5: { /* GIGAWATT: Neon Cyberpunk GPU Chip w/ Blazing Lightning Core */
        static const char *const GW_ICON[16] = {
            "bbbYbbYbbYbbYbbb", "bbbYbbYbbYbbYbbb", "bbKKKKKKKKKKKKbb", "YYKTTTTTTTTTTKYY",
            "bbKTKKKKKKKKTKbb", "YYKTKKKYYWKKTKYY", "bbKTKKYYWWKKTKbb", "YYKTKYYWWccKTKYY",
            "bbKTKcccWWYKTKbb", "YYKTKKKWWYYKTKYY", "bbKTKKcYYKKKTKbb", "YYKTKKKKKKKKTKYY",
            "bbKttttttttttKbb", "bbKKKKKKKKKKKKbb", "bbbYbbYbbYbbYbbb", "bbbYbbYbbYbbYbbb",
        };
        blit_icon16_scaled(B, ox, oy, sc, GW_ICON);
        break;
    }
    case 6: { /* CRYPT RUSH: Crossed Steel Blades & Gold-Rimmed Arcane Dungeon Shield */
        static const char *const CR_ICON[16] = {
            "ttKttttttttttKtt", "tKWWKttttttKWWKt", "ttKWWKttttKWWKtt", "tttKKKKKKKKKKttt",
            "ttKYYYYYYYYYYKtt", "ttKYMMMMMMMMYKtt", "ttKYMMcWWcMMYKtt", "ttKYMcWWWWcMYKtt",
            "ttKYMMcWWcMMYKtt", "ttKYMMMccMMMYKtt", "tttKYMMMMMMYKttt", "tttKYYMMMMYYKttt",
            "tKYYKYYMMYYKYYKt", "tKyyKtKYYKtKyyKt", "ttKKtttKKtttKKtt", "tttttttttttttttt",
        };
        blit_icon16_scaled(B, ox, oy, sc, CR_ICON);
        break;
    }
    case 7: { /* WARP DRIFT */
        static const char *const WD_ICON[16] = {
            "KKKKKKKKKKKKKKKK", "KWKKKKKKKKKKcBYK", "KKKKKKWKKKKBBYBK", "KKKKKSWSKKKYBBbK",
            "KKKcKSWSKcKYbbKK", "KKKSKWcWKSKKKKKK", "KKKDKScSKDKKKKWK", "KKDRSWBWSRDKKKKK",
            "KSRSWWSWWSRSKKYK", "KYDDSWDWSDDYKKKK", "KDKKDSKSDKKDKKKK", "KKKKOWKWOKKKcKKK",
            "KKKKRYKYRKKKKKKK", "KKWKKOKOKKKKKKWK", "KKKKKRKRKKKKKKKK", "KKKKKKKKKKKKKKKK",
        };
        blit_icon16_scaled(B, ox, oy, sc, WD_ICON);
        break;
    }
    case 8: { /* NIGHT HEIST */
        static const char *const NH_ICON[16] = {
            "bbbbbbbbbbbbbbbb", "bbKKKKKKbbbbWbbb", "bKDDDDDDKbbWcWbb", "bKDDDDDDKbcWWWcb",
            "bKCCCCCCKbcWcWcb", "bKWKKKKWKbbcccbb", "bKCCCCCCKbbbcbbb", "bbKCCCCKbbbbbbbb",
            "bKKKKKKKKbbYYbbb", "KDSWWWWSDKbYYbbb", "KDDDDDDDDKbyybbb", "KDSWWWWSDKbbbbbb",
            "KDDDDDDDDKbbbbbb", "bKKKKKKKKbbbbbbb", "bbbbbbbbbbbbbbbb", "bbbbbbbbbbbbbbbb",
        };
        blit_icon16_scaled(B, ox, oy, sc, NH_ICON);
        break;
    }
    case 9: { /* HERO STORY */
        static const char *const HS_ICON[16] = {
            "ccccccccYccYcccc", "cccccccKRYKYKccc", "ccccccKRRRRRRKcc", "cccccKRRRYWRRRKc",
            "cccccKRRRRRRRRRK", "cKbKccKKOORRRrRK", "KbbbKccKWWKRRrRK", "KCCCbKccKKKRRrrK",
            "KCCKCKcYccKRYYRK", "KCCCCKYYccKRYyRK", "cKKKKKYWccKRRRRK", "KRKBBKYKcccKRRKc",
            "KRKBBKKccccKRRKc", "cKKbbKccccccKKcc", "GGKKKKGGGGGGGGGG", "gGGGGgGGGGGGGGGg",
        };
        blit_icon16_scaled(B, ox, oy, sc, HS_ICON);
        break;
    }
    case 10: { /* NOVA WING */
        static const char *const NW_ICON[16] = {
            "bbbbbbbKKbbbbYYb", "bbbbbbKWWKbbYYYb", "bbGbbbKWWKbbbYYb", "bbGbbKWWWWKbbGbb",
            "bbGbbKWccWKbbGbb", "bbbbbKWccWKbbbbb", "bbbbKKWSSWKKbbbb", "bbbKBBWWWWBBKbbb",
            "bbKBBBWWWWBBBKbb", "bKWWBBWWWWBBWWKb", "KWWWBBWSSWBBWWWK", "KSSKKBWKKWBKKSSK",
            "KKKKKKYOOYKKKKKK", "BBBBbKKOYKKbBBBB", "BBcBBBKYYKBBcBBB", "bbbbBBBBBBBBbbbb",
        };
        blit_icon16_scaled(B, ox, oy, sc, NW_ICON);
        break;
    }
    case 11: { /* BOTANICA 3D */
        static const char *const BT_ICON[16] = {
            "cccccccccccYYccc", "ccKKKcccccYYYYcc", "cKGGGKccKKcYYccc", "cKGgGGKKGGKccccc",
            "ccKGGgKGGgKccKcc", "cccKggKGgKccKcKc", "ccKKKggKKccKWcKc", ".KGGgKggKKccKKcc",
            ".KGGgKgKGGKccccc", "..KKKgKgGGKccccc", "..KOOOOOOOOOK...", "..KOOOoOOOOOK...",
            "...KOOoOOOOK....", "...KOOoOOOOK....", "....KOOOOOK.....", "...KKKKKKKKK....",
        };
        blit_icon16_scaled(B, ox, oy, sc, BT_ICON);
        break;
    }
    case 12: { /* DISCO DROP: Centered Faceted Chrome Mirrorball + Neon Dance-Floor Arcs */
        static const char *const DD_ICON[16] = {
            "KKKKKKKSSKKKKKKK", "KKPPPKKSSKKcccKK", "KPPKKKSSSSKKKccK", "KPKKKSWWSSWSKKcK",
            "KKKKSWWScWSSWKKK", "KKKWSWSWWSWSWSKK", "KYKScWWSWWSWcKGK", "KYKWSWSWWSWSWKGK",
            "KYKSWSWScWWSWKGK", "KYKKDSWSWSSDKKGK", "KKKKKDDDDDDKKKKK", "KMKKKKWKKWKKKKOK",
            "KMMKKKKKKKKKKOOK", "KKMMMKKKKKKOOOKK", "KKKKKYYYYYYKKKKK", "KKKKKKKKKKKKKKKK",
        };
        blit_icon16_scaled(B, ox, oy, sc, DD_ICON);
        break;
    }
    case 13: { /* PING PONG: Glossy Red Table Tennis Paddle, White Net & Glowing Ball */
        static const char *const PP_ICON[16] = {
            "KKKKKKKKKKKKKKKK", "KggggggWgggggggK", "KggggKKKKKgggggK", "KgggKPRRRRKggWWK",
            "KggKPRRRRRRKWWYK", "KggKRRRRRRRKWWKK", "KggKRRRRRRRKgggK", "KWWKRRRRRRKWWWWK",
            "KgggKRRRRrKggggK", "KggggKKKKggggggK", "KgggggKOoKgggggK", "KggggggKOoKggggK",
            "KgggggggKOoKgggK", "KggBBBBBBKKggggK", "KggggggWgggggggK", "KKKKKKKKKKKKKKKK",
        };
        blit_icon16_scaled(B, ox, oy, sc, PP_ICON);
        break;
    }
    case 14: { /* HAMSTER SKIES: Cute Hamster-Bubble Pilot & Sky Bird */
        static const char *const HS2_ICON[16] = {
            "BBBBBBBBBBBBBBBB", "BWWBBcccccBBBWWB", "BBBBccKKKccBBBBB", "BBBcKOOOOOKcBBBB",
            "BBcKOOOWOOOKcBBB", "BBcKOKOOKOKKcBYB", "BBcKOPCCCPoKcBYY", "BBcKOCCCCCoKcBYB",
            "BBBcKOOOOOKcBBBB", "BROBBcccccBBBWWB", "RYOBBBBBBBBBWWWB", "BBBBBBBBBYYYYBBB",
            "BWWBBBBBYYYYYYBB", "BBBBBBBYYKYYOYBB", "BBBBBBBBYYYYYYBB", "BBBBBBBBBBBBBBBB",
        };
        blit_icon16_scaled(B, ox, oy, sc, HS2_ICON);
        break;
    }
    case 15: { /* VENT BUDDY: Warm Smiling Golden Voice Buddy w/ Rosy Cheeks & Sound Waves */
        static const char *const VB_ICON[16] = {
            "bbbbbbPbbPbbbbbb", "bbbbbPRRRRPbbbbb", "bbbbbbRRRRbbbbbb", "bbbbbbbRRbbbbbbb",
            "bbbbbKKKKKKbbbbb", "bYbbKYYWWYYKbbYb", "YbKKYYYYYYYYKKbY", "YbKYKKKYYKKKYKbY",
            "YbKYKYYKKYYKYKbY", "YbKPPYYYYYYPPKbY", "YbKYYYKYYKYYYKbY", "bYbbKYYKKYYKbbYb",
            "bbbbKYYYYYYyKbbb", "bbbbbKYYYYyKbbbb", "bbbbbbKKKKKbbbbb", "bbbbbbbbbbbbbbbb",
        };
        blit_icon16_scaled(B, ox, oy, sc, VB_ICON);
        break;
    }
    case 16: { /* PAW POUNCE: Top-Down Cat-Toy Grey Mouse w/ Cute Pink Ears, Nose & Tail */
        static const char *const PP2_ICON[16] = {
            "CCCCCCCCCCCCCCCC", "CCCCCCKKKKCCCCCC", "CCCCCCKPPKCCCCCC", "CCCCKSKSSKSKCCCC",
            "CCKKKSSSSSSKKKCC", "CKPPKSSWWSSKPPKC", "CKPpKSSWWSSKpPKC", "CCKKKSSSSSSKKKCC",
            "CCCCKSSWWSSKCCCC", "CCCCKSSSSDSKCCCC", "CCCCCKSDDDKCCCCC", "CCCCCCKKKKCCCCCC",
            "CCCCCCCKPPKCCCCC", "CCCCCCCCKPPKCCCC", "CCCCCCCKPpKCCCCC", "CCCCCCKPPKCCCCCC",
        };
        blit_icon16_scaled(B, ox, oy, sc, PP2_ICON);
        break;
    }
    case 17: { /* GAME DEMO (AURELIA 3D): 24K Gold Torus Knot, Cyan Crystal & Silver Orbital Ring */
        static const char *const GD_ICON[16] = {
            "bbbbbbbbbbbbbbbb", "bbbbbbKKKKbbbbbb", "bbbbKKYWWYKKbbbb", "bbbKYYWWWWYYKbbb",
            "bbKYYKbbbbKYYKbb", "bKYYKbbccbbKYYKb", "bKYKbKccccKbKYKb", "bKYKbKcWWcKbKYKb",
            "bKYKbKBBBBKbKYKb", "bKyyKbbBBbbKYYKb", "bbKyyKbbbbKyyKbb", "bbbKyyYYYYyyKbbb",
            "bbScKKyyyyKKcSbb", "bSccccKKKKccccSb", "bbbSSSSSSSSSSbbb", "bbbbbbbbbbbbbbbb",
        };
        blit_icon16_scaled(B, ox, oy, sc, GD_ICON);
        break;
    }
    case 18: { /* POCKET WATCH */
        static const char *const PW_ICON[16] = {
            "KKKKKYYYYYYKKKKK", "KKKKYKKKKKKYKKKK", "KKKKYKYYYYKYKKKK", "KKKKKYYYYYYKKKKK",
            "KKKYYYYYYYYYYKKK", "KKYYKKbYYbKKYYKK", "KYYKOYKbbKYSKYYK", "KYKOOYKKKKYSWKYK",
            "KYKKBKKRRKKBKKYK", "KYKSWKBKKBKYOKYK", "KYYKSKYYYYKOYKYY", "KKYYKKYKKYKKYYKK",
            "KKKYYYYYYYYYYKKK", "KKKKyyyyyyyyKKKK", "KKKKKKKKKKKKKKKK", "KKKKKKKKKKKKKKKK",
        };
        blit_icon16_scaled(B, ox, oy, sc, PW_ICON);
        break;
    }
    case 19: { /* BOMB BLITZ */
        static const char *const BB_ICON[16] = {
            "ggggggggggYggYgg", "gGGGGGGGGGgWYggG", "gGggKKggggYOWYgG", "gGgKWWKgggYOKggG",
            "gGKWWWWKggKKKggG", "gGKCKCKKgKDDDKgG", "gGgKKKKgKDWWDDKg", "gGgcWWcgKDWDDDKg",
            "gGgKKKKgKDDDDDKg", "gGgROORgKDDDDDKg", "gGROYYORKDDDDDKg", "gGRYWYORKKDDDKgG",
            "gGROYYORggKKKggG", "gGgROORggggggggG", "gGGGGGGGGGGGGGGG", "gggggggggggggggg",
        };
        blit_icon16_scaled(B, ox, oy, sc, BB_ICON);
        break;
    }
    case 20: { /* ACE COURT */
        static const char *const AC_ICON[16] = {
            "gggggggggggggggg", "gGWWGGGGGGKKKGGg", "gGWGGKKKGGKYWYKg", "gGWGKRCRKGYWWYYK",
            "gGWKRWCWRKYYYYYK", "gGWKRCWCRKKYYYKg", "gGWKRWCWRKGKKKgg", "gWWWKRRRKWWSWSWg",
            "gGWGGKRKGGSWSWSg", "gGWGGGKoKGGGGGGg", "gGWGGGGKoOKGGGGg", "gGWGGGGGKoOKGGGg",
            "gGWGGGGGGKoOKGGg", "gGWGGGGGGGKKGGGg", "gGWWWWWWWWWWWWGg", "gggggggggggggggg",
        };
        blit_icon16_scaled(B, ox, oy, sc, AC_ICON);
        break;
    }
    default:
        IRECT(6, 2,  4, 12, P_GOLD);
        IRECT(2, 6, 12,  4, P_GOLD);
        IRECT(4, 4,  8,  8, P_CYAN);
        IRECT(6, 6,  4,  4, P_WHITE);
        break;
    }
}
#undef IRECT

void draw_cart_icon(const band_t *B, uint8_t icon, int ox, int oy)
{
    draw_cart_icon_scaled(B, icon, ox, oy, 1);
}

/* Deterministic Procedural 16x16 Retro Arcade Pixel-Art Generator for brand-new unseen game IDs!
 * Produces a cohesive, symmetric, ink-outlined 3-tone arcade sprite (invader/ship/emblem/mascot)
 * tinted to the game's shell color + bright neon eyes/highlights so new games look great with zero OS reflash. */
static void draw_procedural_icon16_scaled(const band_t *B, const lib_game_t *g, int ox, int oy, int sc)
{
    uint32_t h = park_hash_str((g && g->id[0]) ? g->id : "arcade");
    uint8_t hi_i, dk_i;
    draw_shell_colors(g ? g->shell : (uint8_t)(h & 7u), &hi_i, &dk_i);
    uint16_t hi  = C(hi_i);
    uint16_t dk  = C(dk_i);
    uint16_t lit = lerp565(hi, C(P_WHITE), 110);
    uint16_t bg0 = lerp565(rgb565(12, 14, 34), dk, 46);
    uint16_t bg1 = rgb565(10, 12, 28);
    uint16_t acc = ((h >> 3) & 1) ? C(P_GOLD) : C(P_CYAN);
    uint16_t eye = ((h >> 4) & 1) ? C(P_WHITE) : C(P_GOLD);

    /* Crisp dark arcade CRT background + 4 deterministic star pixels */
    fill_grad_v565(B, ox, oy, 16 * sc, 16 * sc, bg0, bg1);
    for (int s = 0; s < 4; s++) {
        uint32_t sh = h ^ ((uint32_t)s * 2654435761u);
        int sx = 1 + (int)((sh >> 8) % 14);
        int sy = 1 + (int)((sh >> 16) % 14);
        fill_rect565(B, ox + sx * sc, oy + sy * sc, sc, sc, (s & 1) ? C(P_CYAN) : C(P_CREAM));
    }

    /* Build a symmetric 16x16 pixel grid (0=bg, 1=ink outline, 2=dk, 3=hi, 4=lit, 5=acc, 6=eye) */
    uint8_t grid[16][16];
    memset(grid, 0, sizeof(grid));
    uint32_t rng = h ^ 0xA53C9E21u;
    int mode = (int)((h >> 6) & 3u); /* 0=invader, 1=starship, 2=crest/gem, 3=mascot */

    for (int y = 2; y <= 13; y++) {
        for (int x = 2; x <= 7; x++) {
            rng = rng * 1664525u + 1013904223u;
            int dy = (y < 7) ? (7 - y) : (y - 8);
            int dx = 7 - x;
            bool on = false;
            if (mode == 0) {
                /* Classic Space Invader / Arcade Creature */
                on = (dx + dy <= 5) ? ((rng >> 24) > 72u) : (dx <= 4 && dy <= 4 && (rng >> 24) > 155u);
                if (x >= 5 && y >= 5 && y <= 10) on = true;
            } else if (mode == 1) {
                /* Sleek Starfighter / Racer */
                int max_w = (y - 1) / 2;
                if (max_w > 5) max_w = 5;
                if (y >= 12) max_w = 2;
                on = (dx <= max_w) && (dx <= 1 || ((rng >> 24) > 85u));
            } else if (mode == 2) {
                /* RPG Shield / Neon Crystal Relic */
                int rad = (y <= 8) ? 5 : (14 - y);
                on = (dx <= rad) && (dx <= 2 || dy <= 2 || ((rng >> 24) > 90u));
            } else {
                /* Cute Retro Monster / Arcade Bot */
                on = (dx * dx + dy * dy <= 20) && (dx <= 2 || ((rng >> 24) > 78u));
            }
            if (on) {
                uint8_t v = (y <= 5) ? 4 : ((y >= 11 || dx >= 4) ? 2 : 3);
                if (dx == 0 && (y == 6 || y == 7 || y == 8)) v = 5;
                grid[y][x] = v;
                grid[y][15 - x] = v;
            }
        }
    }

    /* Guarantee crisp glowing eyes or cockpit core */
    if (mode == 0 || mode == 3) {
        grid[6][5] = 6; grid[6][10] = 6;
        grid[7][5] = 1; grid[7][10] = 1;
    } else if (mode == 1) {
        grid[5][7] = 6; grid[5][8] = 6;
        grid[6][7] = 5; grid[6][8] = 5;
        grid[13][6] = 5; grid[13][9] = 5;
    } else {
        grid[7][7] = 6; grid[7][8] = 6;
        grid[8][7] = 5; grid[8][8] = 5;
    }

    /* Add crisp 1-px dark ink outline around silhouette */
    for (int y = 1; y <= 14; y++) {
        for (int x = 1; x <= 14; x++) {
            if (grid[y][x] != 0) continue;
            if (grid[y - 1][x] >= 2 || grid[y + 1][x] >= 2 ||
                grid[y][x - 1] >= 2 || grid[y][x + 1] >= 2) {
                grid[y][x] = 1;
            }
        }
    }

    for (int y = 0; y < 16; y++) {
        int py = oy + y * sc;
        if (py >= B->y1 || py + sc <= B->y0) continue;
        for (int x = 0; x < 16; x++) {
            uint8_t v = grid[y][x];
            if (!v) continue;
            uint16_t col = C(P_INK);
            if (v == 2) col = dk;
            else if (v == 3) col = hi;
            else if (v == 4) col = lit;
            else if (v == 5) col = acc;
            else if (v == 6) col = eye;
            fill_rect565(B, ox + x * sc, py, sc, sc, col);
        }
    }
}

void draw_game_icon_scaled(const band_t *B, const lib_game_t *g, int ox, int oy, int sc)
{
    if (sc < 1) sc = 1;
    if (oy >= B->y1 || oy + 16 * sc <= B->y0) return;
    if (g && g->icon16[0]) {
        blit_icon16_flat_scaled(B, ox, oy, sc, g->icon16);
    } else if (g && g->icon < 21) {
        draw_cart_icon_scaled(B, g->icon, ox, oy, sc);
    } else {
        draw_procedural_icon16_scaled(B, g, ox, oy, sc);
    }
}

/* --- Plush HD-2D 3D Molded Retro Game Cartridge (94x84 px + Gold Connector Pins) --- */
static void draw_cartridge(const band_t *B, const lib_game_t *g, int cx, int y0, bool show_pins)
{
    const int cw = 94, ch = 84;
    int x0 = cx - cw / 2;
    if (y0 >= B->y1 + 4 || y0 + ch + 14 <= B->y0) return;

    uint8_t hi_i, dk_i;
    draw_shell_colors(g->shell, &hi_i, &dk_i);
    uint16_t hi = C(hi_i), dk = C(dk_i);
    uint16_t lit = lerp565(hi, C(P_WHITE), 88);

    /* Soft ambient drop shadow */
    shade_rect565(B, x0 + 5, y0 + 5, cw, ch + (show_pins ? 6 : 0), 124);

    /* Outer molded 3D plastic cartridge shell (classic notched top-right corner!) */
    fill_grad_v565(B, x0 + 3, y0,     cw - 12, 4,  lit, hi);
    fill_grad_v565(B, x0,     y0 + 4, cw - 6,  6,  hi,  hi);
    fill_grad_v565(B, x0,     y0 + 10, cw, ch - 10, hi,  dk);

    /* Specular left bevel & deep right/bottom 3D plastic shading */
    fill_rect565(B, x0,          y0 + 4, 3, ch - 4, lit);
    fill_rect565(B, x0 + cw - 4, y0 + 10, 4, ch - 10, mul565(dk, 178));
    fill_rect565(B, x0,          y0 + ch - 4, cw, 4, mul565(dk, 178));
    /* Crisp outer ink rim */
    hspan565(B, y0,          x0 + 3, x0 + cw - 9, C(P_INK));
    hspan565(B, y0 + ch - 1, x0,     x0 + cw,     C(P_INK));
    fill_rect565(B, x0,          y0 + 4,  1, ch - 4,  C(P_INK));
    fill_rect565(B, x0 + cw - 1, y0 + 10, 1, ch - 10, C(P_INK));

    /* Classic tactile top grip ribs (3 grooves) */
    for (int r = 0; r < 3; r++) {
        int ry = y0 + 4 + r * 4;
        fill_rect565(B, x0 + 8, ry,     cw - 22, 1, dk);
        fill_rect565(B, x0 + 8, ry + 1, cw - 22, 1, C(P_INK));
        fill_rect565(B, x0 + 8, ry + 2, cw - 22, 1, lit);
    }

    /* Recessed cream glossy sticker label area */
    int lx = x0 + 10, ly = y0 + 19, lw = cw - 20, lh = 52;
    draw_pill565(B, lx, ly, lw, lh, C(P_LABEL_BG), C(P_INK), C(P_WHITE), false);
    fill_grad_v565(B, lx + 2, ly + 2, lw - 4, 6, hi, dk); /* colored label header stripe */

    /* HUGE crisp 2x (32x32 px) pixel-art game icon centered inside sticker! */
    draw_game_icon_scaled(B, g, cx - 16, ly + 9, 2);

    /* Version sticker line at bottom of cartridge label */
    char vtag[16];
    snprintf(vtag, sizeof(vtag), "V%.12s", g->ver);
    int vw = tiny_text_width(vtag);
    draw_tiny_text565(B, vtag, cx - vw / 2, ly + lh - 8, C(P_INK));

    /* Molded downward insert-direction triangle near bottom of shell */
    fill_rect565(B, cx - 7, y0 + ch - 10, 14, 1, mul565(dk, 160));
    fill_rect565(B, cx - 5, y0 + ch - 9,  10, 1, mul565(dk, 160));
    fill_rect565(B, cx - 3, y0 + ch - 8,   6, 1, mul565(dk, 160));
    fill_rect565(B, cx - 1, y0 + ch - 7,   2, 1, mul565(dk, 160));

    /* Gleaming 24K gold edge connector pins peeking out the bottom */
    if (show_pins) {
        fill_rect565(B, x0 + 12, y0 + ch, cw - 24, 7, C(P_INK));
        for (int px = x0 + 15; px < x0 + cw - 17; px += 6) {
            fill_grad_v565(B, px, y0 + ch + 1, 3, 5, C(P_GOLD), C(P_PIN_DK));
            fill_rect565(B, px + 3, y0 + ch + 1, 1, 5, C(P_PIN_DK));
        }
    }
}

/* --- 1. Classic HD-2D Retro Cartridge Library Shelf (MODE_SHELF — Original Uncluttered Design) --- */
static void draw_shelf(const band_t *B)
{
    draw_hd2d_backdrop(B);

    uint16_t wcol = (L.net.wifi == WIFI_CONNECTED) ? C(P_GREEN)
                  : (L.net.wifi == WIFI_CONNECTING) ? (D.blink ? C(P_GOLD) : C(P_DGREY))
                  : (L.net.wifi == WIFI_AP_MODE) ? C(P_CYAN) : C(P_RED);

    /* Compact top pills strictly inside top circular chord (y=19..35, x=58..174): [ROOM] | [o LIB 1/19] */
    char hdr[32];
    if (L.net.wifi == WIFI_CONNECTING) snprintf(hdr, sizeof(hdr), "JOIN...");
    else if (L.ngames > 0) snprintf(hdr, sizeof(hdr), "LIB %d/%d", L.cur + 1, L.ngames);
    else if (L.net.syncing) snprintf(hdr, sizeof(hdr), "SYNC");
    else snprintf(hdr, sizeof(hdr), "LIBRARY");

    int ptw = tiny_text_width("ROOM");
    draw_pill565(B, 58, 20, 34, 16, C(P_PURPLE_DK), C(P_PINK), lerp565(C(P_PURPLE_DK), C(P_WHITE), 90), true);
    draw_tiny_text565(B, "ROOM", 58 + (34 - ptw) / 2, 26, C(P_WHITE));

    if (lib_has_os_update()) {
        char ustr[20];
        snprintf(ustr, sizeof(ustr), "OS V%.8s!", L.os_upd.ver);
        uint16_t ubg = D.blink ? C(P_ORANGE_DK) : C(P_GREEN_DK);
        uint16_t ued = D.blink ? C(P_GOLD) : C(P_GREEN);
        draw_pill565(B, 96, 20, 78, 16, ubg, ued, lerp565(ubg, C(P_WHITE), 88), true);
        int utw = tiny_text_width(ustr);
        draw_tiny_text565(B, ustr, 135 - utw / 2, 26, C(P_WHITE));
    } else {
        int hw = tiny_text_width(hdr);
        int wpw = hw + 18;
        if (wpw < 54) wpw = 54;
        if (wpw > 78) wpw = 78;
        draw_glass565(B, 96, 20, wpw, 16, rgb565(24, 30, 64),
                      (L.net.wifi == WIFI_CONNECTED) ? C(P_CYAN) : C(P_GOLD), 218);
        fill_circle565(B, 103, 28, 3, wcol);
        draw_tiny_text565(B, hdr, 109, 26, (L.net.wifi == WIFI_CONNECTED) ? C(P_CREAM) : C(P_GOLD));
    }

    if (L.ngames > 0) {
        /* Scrollable retro cartridge carousel with AVATAR & WIFI controls neatly below */
        const int pitch = 108;
        for (int i = 0; i < L.ngames; i++) {
            int cx = LC + (int)floorf(((float)i - L.scroll) * (float)pitch + 0.5f);
            if (cx < -56 || cx > LW + 56) continue;
            int dist = cx - LC;
            if (dist < 0) dist = -dist;
            int yoff = dist > 28 ? 6 : 0;
            bool i_inst = lib_is_installed(&L.games[i]);
            bool i_upd  = lib_has_update(&L.games[i]);

            if (i_inst) {
                uint16_t hcol = i_upd ? (D.blink ? C(P_GOLD) : C(P_RED)) : C(P_GREEN);
                draw_glass565(B, cx - 51, 47 + yoff, 102, 94, rgb565(20, 32, 56), hcol, 130);
                add_glow565(B, cx, 92 + yoff, 48,
                            i_upd ? 88 : 26, i_upd ? 64 : 84, i_upd ? 22 : 44);
            }

            draw_cartridge(B, &L.games[i], cx, 50 + yoff, dist < 44);

            if (i_upd) {
                draw_btn565(B, cx - 34, 34 + yoff, 68, 14, D.blink ? C(P_RED) : C(P_GOLD_DK),
                            C(P_GOLD), "UPDATE!", C(P_WHITE));
            } else if (i_inst) {
                draw_btn565(B, cx - 39, 34 + yoff, 78, 14, C(P_GREEN_DK), C(P_GREEN), "INSTALLED", C(P_WHITE));
            }
        }

        /* Crisp swipe / edge-tap chevrons when multiple cartridges are in the Library */
        if (L.ngames > 1) {
            if (L.cur > 0) {
                draw_text_outline565(B, "<", 14, 92, C(P_GOLD), C(P_INK), 2);
            }
            if (L.cur + 1 < L.ngames) {
                draw_text_outline565(B, ">", 206, 92, C(P_GOLD), C(P_INK), 2);
            }
        }

        const lib_game_t *g = &L.games[L.cur];
        bool inst  = lib_is_installed(g);
        bool upd   = lib_has_update(g);

        /* Clean Game Title */
        draw_label_outline565(B, g->name, 147, upd ? C(P_GOLD) : (inst ? C(P_GREEN) : C(P_WHITE)), C(P_INK), 1);

        /* Classic pagination scroll dots (<=20 games) or sleek proportional scrollbar (21..64 games!) */
        if (L.ngames > 1 && L.ngames <= 20) {
            int step = (L.ngames > 15) ? 7 : 10;
            int dotw = (L.ngames > 15) ? 4 : 6;
            int dw = (L.ngames - 1) * step + dotw + 2;
            int dx0 = LC - dw / 2;
            for (int i = 0; i < L.ngames; i++) {
                uint16_t dc = (i == L.cur) ? C(P_GOLD)
                            : (lib_is_installed(&L.games[i]) ? C(P_GREEN) : C(P_DGREY));
                int w = (i == L.cur) ? (dotw + 2) : dotw;
                fill_rect565(B, dx0 + i * step, 159, w, 4, dc);
            }
        } else if (L.ngames > 20) {
            int trk_w = 116;
            int trk_x = LC - trk_w / 2;
            fill_rect565(B, trk_x, 160, trk_w, 2, C(P_DGREY));
            for (int i = 0; i < L.ngames; i++) {
                if (lib_is_installed(&L.games[i])) {
                    int gx = trk_x + (i * (trk_w - 4)) / (L.ngames - 1);
                    fill_rect565(B, gx, 159, 4, 4, C(P_GREEN));
                }
            }
            int thumb_w = 14;
            int tx = trk_x + (L.cur * (trk_w - thumb_w)) / (L.ngames - 1);
            fill_rect565(B, tx, 158, thumb_w, 5, C(P_GOLD));
            fill_rect565(B, tx + 1, 159, thumb_w - 2, 1, C(P_WHITE));
        } else if (L.ngames == 1 && L.net.wifi != WIFI_CONNECTED) {
            int hw2 = tiny_text_width("TAP WIFI FOR MORE GAMES");
            draw_tiny_text565(B, "TAP WIFI FOR MORE GAMES", LC - hw2 / 2, 158, C(P_CYAN));
        }
    } else {
        draw_label_outline565(B, "RETRO LIBRARY", 70, C(P_GOLD), C(P_INK), 1);
        if (L.net.wifi == WIFI_CONNECTING || L.net.syncing) {
            draw_label_outline565(B, "CONNECTING...", 96, C(P_GOLD), C(P_INK), 1);
            draw_label_outline565(B, L.net.ssid[0] ? L.net.ssid : "AUTO", 114, C(P_GREY), C(P_INK), 1);
        } else {
            draw_label_outline565(B, "TAP WIFI BELOW", 96, C(P_WHITE), C(P_INK), 1);
            draw_label_outline565(B, "TO LOAD GAMES", 114, C(P_CYAN), C(P_INK), 1);
        }
    }

    /* Bottom Action Row right below the Library Shelf (strictly inside r <= 108!):
     *   Left   (x=44..88,  y=167..196, 44x29): AVATAR Editor
     *   Center (x=91..141, y=167..196, 50x29): Master VOLUME Control (MUTE/LOW/MED/HI/MAX)
     *   Right  (x=144..188,y=167..196, 44x29): WIFI Settings */
    draw_pill565(B, 44, 167, 44, 29, rgb565(56, 36, 112), C(P_CYAN), rgb565(156, 134, 224), true);
    fill_rect565(B, 62, 171, 8, 8, C(P_INK));
    fill_rect565(B, 63, 172, 6, 3, cart_av_hair_tone_rgb565(L.avatar.hair_color, 1));
    fill_rect565(B, 63, 175, 6, 3, cart_av_skin_tone_rgb565(L.avatar.skin, 1));
    int avw = tiny_text_width("AVATAR");
    draw_tiny_text565(B, "AVATAR", 66 - avw / 2, 184, C(P_WHITE));

    /* Master Volume Button (tap cycles MAX -> HI -> MED -> LOW -> MUTE -> MAX!) */
    int vlv = (L.sound <= 4) ? (int)L.sound : 4;
    static const char *const VLBL[5] = {"MUTE", "LOW", "MED", "HI", "MAX"};
    uint16_t vbg = (vlv == 0) ? rgb565(76, 26, 38)
                 : (vlv == 4) ? rgb565(26, 98, 72)
                              : rgb565(26, 62, 112);
    uint16_t ved = (vlv == 0) ? C(P_RED) : (vlv == 4 ? C(P_GOLD) : C(P_CYAN));
    draw_pill565(B, 91, 167, 50, 29, vbg, ved, lerp565(vbg, C(P_WHITE), 88), true);
    /* Crisp pixel speaker icon + 4 live volume bars */
    fill_rect565(B, 100, 174, 3, 4, C(P_WHITE));
    fill_rect565(B, 103, 172, 3, 8, C(P_WHITE));
    if (vlv == 0) {
        /* Red mute X */
        for (int k = 0; k < 5; k++) {
            pset565(B, 111 + k, 173 + k, C(P_RED));
            pset565(B, 115 - k, 173 + k, C(P_RED));
        }
    } else {
        for (int b = 0; b < 4; b++) {
            int bh = 3 + b * 2;
            uint16_t bc = (b < vlv) ? (b == 3 ? C(P_GOLD) : C(P_GREEN)) : rgb565(42, 54, 78);
            fill_rect565(B, 110 + b * 5, 180 - bh, 3, bh, bc);
        }
    }
    int vtw = tiny_text_width(VLBL[vlv]);
    draw_tiny_text565(B, VLBL[vlv], 116 - vtw / 2, 185, (vlv == 4) ? C(P_GOLD) : C(P_WHITE));

    bool w_ok = (L.net.wifi == WIFI_CONNECTED);
    uint16_t wbg = w_ok ? rgb565(24, 96, 62) : rgb565(58, 34, 62);
    uint16_t wed = w_ok ? C(P_GREEN) : (L.net.wifi == WIFI_CONNECTING ? C(P_GOLD) : C(P_RED));
    draw_pill565(B, 144, 167, 44, 29, wbg, wed, lerp565(wbg, C(P_WHITE), 78), true);
    fill_circle565(B, 166, 175, 4, wed);
    pset565(B, 165, 174, C(P_WHITE));
    int wfw = tiny_text_width("WIFI");
    draw_tiny_text565(B, "WIFI", 166 - wfw / 2, 184, C(P_WHITE));

    draw_os_footer(B, 203);
}

void draw_os_footer(const band_t *B, int fy)
{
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

    draw_tiny_text565(B, osv, x0, fy + 1, C(P_GREY));

    if (show_bat) {
        fill_rect565(B, x0 + vw + 2, fy + 2, 1, 3, C(P_DGREY));

        int bx = x0 + vw + 6;
        bool low = L.bat.present && L.bat.percent >= 0 && L.bat.percent <= 20 && !L.bat.charging;
        uint16_t edge = L.bat.charging ? C(P_GOLD)
                      : low ? (D.blink ? C(P_RED) : C(P_GREY))
                      : (!L.bat.present && L.bat.usb) ? C(P_CYAN) : C(P_GREY);

        fill_rect565(B, bx, fy, 11, 7, edge);
        fill_rect565(B, bx + 1, fy + 1, 9, 5, C(P_INK));
        fill_rect565(B, bx + 11, fy + 2, 2, 3, edge);

        if (L.bat.present && L.bat.percent >= 0) {
            int cols = (L.bat.percent * 7 + 50) / 100;
            if (L.bat.percent > 0 && cols == 0) cols = 1;
            if (cols > 7) cols = 7;
            uint16_t fill_c = L.bat.charging ? C(P_GREEN)
                            : (L.bat.percent > 50) ? C(P_GREEN)
                            : (L.bat.percent > 20) ? C(P_GOLD) : C(P_RED);
            if (cols > 0) fill_rect565(B, bx + 2, fy + 2, cols, 3, fill_c);

            if (L.bat.charging) {
                uint16_t bolt_c = D.blink ? C(P_WHITE) : C(P_GOLD);
                pset565(B, bx + 5, fy + 1, bolt_c);
                fill_rect565(B, bx + 4, fy + 2, 2, 1, bolt_c);
                fill_rect565(B, bx + 4, fy + 3, 3, 1, bolt_c);
                fill_rect565(B, bx + 5, fy + 4, 2, 1, bolt_c);
                pset565(B, bx + 5, fy + 5, bolt_c);
            }
        } else if (L.bat.usb) {
            fill_rect565(B, bx + 2, fy + 2, 7, 3, C(P_CYAN));
        }

        uint16_t tcol = L.bat.charging ? C(P_GOLD)
                      : low ? C(P_RED)
                      : (!L.bat.present && L.bat.usb) ? C(P_CYAN) : C(P_CREAM);
        draw_tiny_text565(B, btxt, bx + bw_icon + 2, fy + 1, tcol);
    }
}

/* --- 1b. HD-2D Ride Boarding / Install / Save Data Prompt (MODE_CONFIRM) --- */
static void draw_confirm(const band_t *B)
{
    draw_hd2d_backdrop(B);
    if (L.ngames <= 0) return;
    const lib_game_t *g = &L.games[L.cur];
    bool inst  = lib_is_installed(g);
    bool upd   = lib_has_update(g);
    bool saved = lib_has_save(L.cur);

    draw_label_outline565(B, g->name, 19, C(P_GOLD), C(P_INK), 1);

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
    draw_label_outline565(B, sub1, 34, upd ? C(P_GOLD) : (inst ? C(P_GREEN) : C(P_CYAN)), C(P_INK), 1);
    draw_label_outline565(B, sub2, 47, saved ? C(P_GOLD) : C(P_GREY), C(P_INK), 1);

    if (saved) {
        const char *keep_lbl = (inst && !upd) ? "CONTINUE SAVE"
                             : (upd ? "UPD + KEEP SAVE" : "INST + KEEP SAVE");
        const char *del_lbl  = (inst && !upd) ? "NEW (DEL SAVE)"
                             : (upd ? "UPD + DEL SAVE" : "INST + DEL SAVE");
        draw_btn565(B, 32, 64,  168, 25, C(P_GREEN_DK),  C(P_GREEN),      keep_lbl,     C(P_WHITE));
        draw_btn565(B, 32, 95,  168, 25, C(P_RED_DK),    C(P_GOLD),       del_lbl,      C(P_WHITE));
        draw_btn565(B, 40, 126, 152, 25, C(P_PURPLE_DK), C(P_PURPLE),     "WHAT'S NEW", C(P_GOLD));
        draw_btn565(B, 58, 158, 116, 25, C(P_PANEL),     C(P_PANEL_EDGE), (inst && !upd) ? "BACK" : "CANCEL", C(P_WHITE));
    } else {
        const char *go_lbl = (inst && !upd) ? "PLAY GAME"
                           : (upd ? "UPDATE NOW" : "INSTALL NOW");
        uint16_t go_bg = (inst && !upd) ? C(P_GREEN_DK) : (upd ? C(P_ORANGE_DK) : C(P_BLUE_DK));
        uint16_t go_ed = (inst && !upd) ? C(P_GREEN)    : (upd ? C(P_GOLD)      : C(P_CYAN));
        draw_btn565(B, 32, 70,  168, 28, go_bg,          go_ed,           go_lbl,       C(P_WHITE));
        draw_btn565(B, 38, 106, 156, 28, C(P_PURPLE_DK), C(P_PURPLE),     "WHAT'S NEW", C(P_GOLD));
        draw_btn565(B, 56, 144, 120, 26, C(P_PANEL),     C(P_PANEL_EDGE), (inst && !upd) ? "BACK" : "CANCEL", C(P_WHITE));
    }
}

/* --- 2. HD-2D Ride Details & "What's New" Changelog (MODE_INFO) --- */
static void draw_info(const band_t *B)
{
    draw_hd2d_backdrop(B);
    if (L.ngames <= 0) return;
    const lib_game_t *g = &L.games[L.cur];
    bool inst = lib_is_installed(g);
    bool upd  = lib_has_update(g);

    draw_label_outline565(B, g->name, 18, C(P_GOLD), C(P_INK), 1);

    char meta[32];
    bool too_big = (L.sto.valid && g->size > 0 && g->size > L.sto.slot_total);
    if (too_big) {
        uint32_t s_mb10 = (uint32_t)(((uint64_t)g->size * 10ULL + 524288ULL) / 1048576ULL);
        snprintf(meta, sizeof(meta), "TOO BIG (%u.%uMB)!", (unsigned)(s_mb10 / 10), (unsigned)(s_mb10 % 10));
        draw_label_outline565(B, meta, 32, C(P_RED), C(P_INK), 1);
    } else if (upd) {
        snprintf(meta, sizeof(meta), "V%.7s -> V%.7s!", L.slot.ver, g->ver);
        draw_label_outline565(B, meta, 32, C(P_GREEN), C(P_INK), 1);
    } else if (g->size > 0) {
        if (L.sto.valid) {
            uint32_t t_mb10 = (uint32_t)(((uint64_t)L.sto.slot_total * 10ULL + 524288ULL) / 1048576ULL);
            snprintf(meta, sizeof(meta), "V%.6s %uKB/%u.%uM", g->ver,
                     (unsigned)((g->size + 1023) / 1024),
                     (unsigned)(t_mb10 / 10), (unsigned)(t_mb10 % 10));
        } else {
            snprintf(meta, sizeof(meta), "V%.8s  %uKB", g->ver, (unsigned)((g->size + 1023) / 1024));
        }
        draw_label_outline565(B, meta, 32, C(P_CYAN), C(P_INK), 1);
    } else {
        snprintf(meta, sizeof(meta), "V%.8s  IN SLOT", g->ver);
        draw_label_outline565(B, meta, 32, C(P_GREEN), C(P_INK), 1);
    }

    draw_label_outline565(B, g->genre, 44, C(P_GREY), C(P_INK), 1);

    /* "WHAT'S NEW" Glass Notes Card (x=26..206, y=58..162) */
    draw_glass565(B, 26, 58, 180, 104, rgb565(22, 28, 58), upd ? C(P_GOLD) : C(P_PANEL_EDGE), 210);
    draw_text_outline565(B, "WHAT'S NEW:", 34, 65, C(P_GOLD), C(P_INK), 1);

    int start = L.note_page * 4;
    if (start >= g->note_n) start = 0;
    for (int i = 0; i < 4 && (start + i) < g->note_n; i++) {
        char line[30];
        snprintf(line, sizeof(line), "*%.25s", g->notes[start + i]);
        draw_text_outline565(B, line, 32, 82 + i * 18, C(P_WHITE), C(P_INK), 1);
    }
    if (g->note_n == 0) {
        draw_text_outline565(B, "READY TO PLAY!", 48, 102, C(P_CREAM), C(P_INK), 1);
    }

    /* Bottom buttons (y=170..194, x=44..188) */
    const char *act = (inst && !upd) ? "PLAY" : (upd ? "UPDATE!" : "INSTALL");
    uint16_t act_bg = (inst && !upd) ? C(P_GREEN_DK) : (upd ? C(P_ORANGE_DK) : C(P_BLUE_DK));
    uint16_t act_ed = (inst && !upd) ? C(P_GREEN)    : (upd ? C(P_GOLD)      : C(P_CYAN));
    draw_btn565(B, 44,  170, 78, 24, act_bg, act_ed, act, C(P_WHITE));
    draw_btn565(B, 128, 170, 60, 24, C(P_PANEL), C(P_PANEL_EDGE), "BACK", C(P_WHITE));
}

/* --- 3. Live Wi-Fi OTA Cartridge / Arcade OS Download & Flash (MODE_INSTALL) --- */
static void draw_os_emblem(const band_t *B, int cx, int y0)
{
    const int ew = 92, eh = 82;
    int x0 = cx - ew / 2;
    if (y0 >= B->y1 + 4 || y0 + eh + 10 <= B->y0) return;

    shade_rect565(B, x0 + 5, y0 + 5, ew, eh, 128);
    draw_pill565(B, x0, y0, ew, eh, rgb565(34, 24, 78), C(P_GOLD), rgb565(132, 108, 224), true);
    /* Gleaming gold crown stripe + mini neon arcade cabinet badge */
    fill_grad_v565(B, x0 + 4, y0 + 4, ew - 8, 14, C(P_GOLD), C(P_ORANGE_DK));
    draw_label_outline565(B, "ARCADE OS", y0 + 7, C(P_WHITE), C(P_INK), 1);

    /* Crisp glowing CRT screen icon inside chip */
    draw_glass565(B, x0 + 16, y0 + 23, ew - 32, 34, rgb565(10, 26, 48), C(P_CYAN), 232);
    /* Mini arcade marquee & neon star */
    fill_rect565(B, cx - 14, y0 + 28, 28, 5, C(P_GOLD));
    fill_rect565(B, cx - 10, y0 + 36, 20, 12, C(P_BLUE_DK));
    fill_rect565(B, cx - 4,  y0 + 39, 8,  6, C(P_CYAN));
    fill_rect565(B, cx - 2,  y0 + 41, 4,  2, C(P_WHITE));
    fill_rect565(B, cx - 12, y0 + 50, 24, 3, C(P_PINK));

    char vtag[20];
    snprintf(vtag, sizeof(vtag), "V%.12s", L.os_upd.ver[0] ? L.os_upd.ver : plat_os_version());
    draw_label_outline565(B, vtag, y0 + 64, C(P_GOLD), C(P_INK), 1);
}

static void draw_install(const band_t *B)
{
    draw_hd2d_backdrop(B);
    const lib_game_t *g = (!L.installing_os && L.ngames > 0) ? &L.games[L.cur] : NULL;

    const char *title = (L.net.inst_st == INST_ERROR) ? "FAILED"
                      : (L.installing_os ? "UPDATING OS" : "INSTALLING");
    draw_label_outline565(B, title, 18,
                          L.net.inst_st == INST_ERROR ? C(P_RED) : C(P_GOLD), C(P_INK), 1);

    int bob = (L.net.inst_st == INST_DOWNLOAD || L.net.inst_st == INST_VERIFY)
            ? (int)(sinf(L.t * 6.0f) * 3.5f) : 0;
    if (L.installing_os) {
        add_glow565(B, LC, 82 + bob, 50, 88, 66, 24);
        draw_os_emblem(B, LC, 38 + bob);
    } else if (g) {
        add_glow565(B, LC, 82 + bob, 48, 36, 68, 92);
        draw_cartridge(B, g, LC, 36 + bob, true);
    }

    int pct = 0;
    if (L.net.inst_total > 0) {
        pct = (int)((uint64_t)L.net.inst_done * 100ULL / (uint64_t)L.net.inst_total);
        if (pct > 100) pct = 100;
    }

    /* Sleek Glowing Progress Bar (x=30..202, y=138..156) */
    draw_glass565(B, 30, 138, 172, 18, rgb565(12, 16, 36), C(P_PANEL_EDGE), 220);
    int fw = (166 * pct) / 100;
    if (fw > 0) {
        uint16_t fc = (L.net.inst_st == INST_ERROR) ? C(P_RED)
                    : (L.net.inst_st == INST_DONE)  ? C(P_GREEN)
                    : (L.installing_os ? C(P_GOLD) : C(P_CYAN));
        fill_grad_v565(B, 33, 141, fw, 12, lerp565(fc, C(P_WHITE), 60), fc);
    }

    char prog[40];
    if (L.net.inst_st == INST_ERROR) {
        snprintf(prog, sizeof(prog), "%.24s", L.net.inst_msg[0] ? L.net.inst_msg : "NET ERROR");
        draw_label_outline565(B, prog, 162, C(P_RED), C(P_INK), 1);
        draw_btn565(B, 44,  175, 68, 23, C(P_BLUE_DK), C(P_CYAN), "RETRY", C(P_WHITE));
        draw_btn565(B, 120, 175, 68, 23, C(P_PANEL), C(P_PANEL_EDGE), "BACK", C(P_WHITE));
    } else {
        if (L.net.inst_total > 1024) {
            snprintf(prog, sizeof(prog), "%d%% %u/%uKB", pct,
                     (unsigned)(L.net.inst_done / 1024),
                     (unsigned)((L.net.inst_total + 1023) / 1024));
        } else {
            snprintf(prog, sizeof(prog), "%d%%", pct);
        }
        draw_label_outline565(B, prog, 163, C(P_WHITE), C(P_INK), 1);
        draw_label_outline565(B, L.net.inst_msg[0] ? L.net.inst_msg : "FLASHING...", 178, C(P_GOLD), C(P_INK), 1);
    }
}

/* --- 3b. Arcade / Library OS Wi-Fi Update Confirmation (MODE_OS_UPDATE) --- */
static void draw_os_update(const band_t *B)
{
    draw_hd2d_backdrop(B);
    add_glow565(B, LC, 54, 62, 74, 52, 18);

    draw_label_outline565(B, "ARCADE OS UPDATE", 24, C(P_GOLD), C(P_INK), 1);

    char vline[32];
    snprintf(vline, sizeof(vline), "V%.8s -> V%.8s", plat_os_version(), L.os_upd.ver);
    draw_label_outline565(B, vline, 42, C(P_GREEN), C(P_INK), 1);

    char info[32];
    if (L.os_upd.size > 0) {
        snprintf(info, sizeof(info), "%uKB  SAVES KEPT", (unsigned)((L.os_upd.size + 1023u) / 1024u));
    } else {
        snprintf(info, sizeof(info), "SAVES & WIFI KEPT");
    }
    draw_label_outline565(B, info, 57, C(P_CYAN), C(P_INK), 1);
    draw_label_outline565(B, "AUTO REBOOTS TWICE", 70, C(P_GREY), C(P_INK), 1);

    draw_btn565(B, 32, 86,  168, 34, C(P_GREEN_DK), C(P_GOLD),       "UPDATE OS NOW", C(P_WHITE));
    draw_btn565(B, 56, 132, 120, 30, C(P_PANEL),    C(P_PANEL_EDGE), "LATER",         C(P_WHITE));
    draw_os_footer(B, 186);
}

/* --- 4. Wi-Fi & Server Screen (MODE_WIFI) --- */
static void draw_wifi(const band_t *B)
{
    draw_hd2d_backdrop(B);
    draw_label_outline565(B, "WIFI & IP", 18, C(P_CYAN), C(P_INK), 1);

    char line1[28], line2[28];
    if (L.net.wifi == WIFI_CONNECTED) {
        snprintf(line1, sizeof(line1), "%.18s", L.net.ssid[0] ? L.net.ssid : L.net.ip);
        draw_label_outline565(B, line1, 31, C(P_GREEN), C(P_INK), 1);
    } else if (L.net.wifi == WIFI_CONNECTING) {
        snprintf(line1, sizeof(line1), "JOIN %.13s", L.net.ssid);
        draw_label_outline565(B, line1, 31, C(P_GOLD), C(P_INK), 1);
    } else {
        draw_label_outline565(B, L.net.err[0] ? L.net.err : "NO WIFI SET", 31, C(P_RED), C(P_INK), 1);
    }

    const char *srv = L.net.server_url;
    if (!strncmp(srv, "https://", 8)) srv += 8;
    else if (!strncmp(srv, "http://", 7)) srv += 7;
    if (plat_net_is_default_server(L.net.server_url)) {
        snprintf(line2, sizeof(line2), "VERCEL CLOUD VAULT");
    } else {
        snprintf(line2, sizeof(line2), "%.24s", srv[0] ? srv : "VERCEL CLOUD VAULT");
    }
    draw_label_outline565(B, line2, 43, C(P_GREY), C(P_INK), 1);

    bool is_def = plat_net_is_default_server(L.net.server_url);
    draw_btn565(B, 32, 58,  168, 25, C(P_GREEN_DK),  C(P_GOLD),       "PICK WIFI NET",  C(P_WHITE));
    draw_btn565(B, 32, 88,  168, 25, C(P_PURPLE_DK), C(P_CYAN),       "PHONE SETUP AP", C(P_GOLD));
    draw_btn565(B, 32, 118,  81, 25, C(P_BLUE_DK),   C(P_CYAN),       "SYNC",           C(P_WHITE));
    draw_btn565(B, 119,118,  81, 25, is_def ? C(P_PANEL) : C(P_GREEN_DK),
                is_def ? C(P_CYAN) : C(P_GREEN),
                is_def ? "LAN IP" : "VERCEL", C(P_WHITE));
    if (lib_has_os_update()) {
        char ubtn[20];
        snprintf(ubtn, sizeof(ubtn), "OS V%.8s!", L.os_upd.ver);
        draw_btn565(B, 36,  148, 100, 25, D.blink ? C(P_ORANGE_DK) : C(P_GREEN_DK), C(P_GOLD), ubtn, C(P_WHITE));
        draw_btn565(B, 140, 148,  56, 25, C(P_PANEL), C(P_PANEL_EDGE), "BACK", C(P_WHITE));
    } else {
        draw_btn565(B, 58, 150, 116, 25, C(P_PANEL),     C(P_PANEL_EDGE), "BACK",           C(P_WHITE));
    }

    if (L.sto.valid) {
        uint32_t f_mb10 = (uint32_t)(((uint64_t)L.sto.slot_free * 10ULL + 524288ULL) / 1048576ULL);
        uint32_t t_mb10 = (uint32_t)(((uint64_t)L.sto.slot_total * 10ULL + 524288ULL) / 1048576ULL);
        char stxt[32];
        snprintf(stxt, sizeof(stxt), "SLOT %u.%u/%u.%uMB FREE",
                 (unsigned)(f_mb10 / 10), (unsigned)(f_mb10 % 10),
                 (unsigned)(t_mb10 / 10), (unsigned)(t_mb10 % 10));
        int sw = tiny_text_width(stxt);
        draw_tiny_text565(B, stxt, LC - sw / 2, 184, (L.sto.slot_total >= 4u * 1048576u) ? C(P_GREEN) : C(P_CYAN));
    }
}

/* --- 4b. On-Device Nearby 2.4 GHz Wi-Fi Network Picker (MODE_WIFI_SCAN) --- */
static void draw_wifi_scan(const band_t *B)
{
    draw_hd2d_backdrop(B);
    draw_label_outline565(B, "PICK WIFI", 18, C(P_GOLD), C(P_INK), 1);

    if (L.scanning) {
        draw_label_outline565(B, "SCANNING 2.4GHZ", 84, C(P_CYAN), C(P_INK), 1);
        draw_label_outline565(B, "PLEASE WAIT...", 104, C(P_GREY), C(P_INK), 1);
    } else if (L.scan_n <= 0) {
        draw_label_outline565(B, "NO WIFI FOUND", 84, C(P_RED), C(P_INK), 1);
        draw_label_outline565(B, "TAP SCAN AGAIN", 104, C(P_GREY), C(P_INK), 1);
    } else {
        int pages = (L.scan_n + 3) / 4;
        char sub[36];
        snprintf(sub, sizeof(sub), "TAP NET (%d/%d)", L.scan_page + 1, pages > 0 ? pages : 1);
        draw_label_outline565(B, sub, 32, C(P_CYAN), C(P_INK), 1);

        for (int row = 0; row < 4; row++) {
            int idx = L.scan_page * 4 + row;
            if (idx >= L.scan_n) break;
            const lib_wifi_ap_t *ap = &L.scan_aps[idx];
            int ry = 52 + row * 27;
            bool is_cur = (L.net.wifi == WIFI_CONNECTED && !strcmp(L.net.ssid, ap->ssid));
            uint16_t bg = is_cur ? C(P_GREEN_DK) : rgb565(30, 38, 72);
            uint16_t ed = is_cur ? C(P_GREEN) : (ap->saved ? C(P_CYAN) : C(P_PANEL_EDGE));
            draw_pill565(B, 30, ry, 172, 23, bg, ed, lerp565(bg, C(P_WHITE), 60), true);

            char lbl[18];
            snprintf(lbl, sizeof(lbl), "%.16s", ap->ssid);
            draw_text_outline565(B, lbl, 38, ry + 8, is_cur ? C(P_WHITE) : C(P_CREAM), C(P_INK), 1);

            if (ap->saved) draw_text_outline565(B, "*", 166, ry + 8, C(P_GOLD), C(P_INK), 1);
            else if (ap->locked) draw_text_outline565(B, "L", 166, ry + 8, C(P_GREY), C(P_INK), 1);

            int bars = (ap->rssi > -58) ? 3 : ((ap->rssi > -72) ? 2 : 1);
            for (int b = 0; b < 3; b++) {
                int bh = 4 + b * 4;
                uint16_t bc = (b < bars) ? (bars >= 2 ? C(P_GREEN) : C(P_GOLD)) : C(P_DGREY);
                fill_rect565(B, 179 + b * 6, ry + 18 - bh, 4, bh, bc);
            }
        }
    }

    draw_btn565(B, 44,  168, 44, 24, C(P_PANEL),   C(P_PANEL_EDGE), "NEXT", C(P_WHITE));
    draw_btn565(B, 92,  168, 48, 24, C(P_BLUE_DK), C(P_CYAN),       "SCAN", C(P_WHITE));
    draw_btn565(B, 144, 168, 44, 24, C(P_PANEL),   C(P_PANEL_EDGE), "BACK", C(P_WHITE));
}

/* True 5x7 lowercase pixel font (a..z) so Wi-Fi keyboard keys, tabs & password preview clearly
 * distinguish lowercase ('a'..'z') from uppercase ('A'..'Z') at a single glance! */
static const uint8_t s_lower5x7[26][7] = {
    {0x00, 0x00, 0x0E, 0x01, 0x0F, 0x11, 0x0F}, /* a */
    {0x10, 0x10, 0x16, 0x19, 0x11, 0x11, 0x1E}, /* b */
    {0x00, 0x00, 0x0E, 0x10, 0x10, 0x11, 0x0E}, /* c */
    {0x01, 0x01, 0x0D, 0x13, 0x11, 0x11, 0x0F}, /* d */
    {0x00, 0x00, 0x0E, 0x11, 0x1F, 0x10, 0x0E}, /* e */
    {0x06, 0x09, 0x08, 0x1C, 0x08, 0x08, 0x08}, /* f */
    {0x00, 0x00, 0x0F, 0x11, 0x0F, 0x01, 0x0E}, /* g */
    {0x10, 0x10, 0x16, 0x19, 0x11, 0x11, 0x11}, /* h */
    {0x04, 0x00, 0x0C, 0x04, 0x04, 0x04, 0x0E}, /* i */
    {0x02, 0x00, 0x06, 0x02, 0x02, 0x12, 0x0C}, /* j */
    {0x10, 0x10, 0x12, 0x14, 0x18, 0x14, 0x12}, /* k */
    {0x0C, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E}, /* l */
    {0x00, 0x00, 0x1A, 0x15, 0x15, 0x15, 0x15}, /* m */
    {0x00, 0x00, 0x16, 0x19, 0x11, 0x11, 0x11}, /* n */
    {0x00, 0x00, 0x0E, 0x11, 0x11, 0x11, 0x0E}, /* o */
    {0x00, 0x00, 0x1E, 0x11, 0x1E, 0x10, 0x10}, /* p */
    {0x00, 0x00, 0x0F, 0x11, 0x0F, 0x01, 0x01}, /* q */
    {0x00, 0x00, 0x16, 0x19, 0x10, 0x10, 0x10}, /* r */
    {0x00, 0x00, 0x0F, 0x10, 0x0E, 0x01, 0x1E}, /* s */
    {0x08, 0x08, 0x1C, 0x08, 0x08, 0x09, 0x06}, /* t */
    {0x00, 0x00, 0x11, 0x11, 0x11, 0x13, 0x0D}, /* u */
    {0x00, 0x00, 0x11, 0x11, 0x11, 0x0A, 0x04}, /* v */
    {0x00, 0x00, 0x11, 0x11, 0x15, 0x15, 0x0A}, /* w */
    {0x00, 0x00, 0x11, 0x0A, 0x04, 0x0A, 0x11}, /* x */
    {0x00, 0x00, 0x11, 0x11, 0x0F, 0x01, 0x0E}, /* y */
    {0x00, 0x00, 0x1F, 0x02, 0x04, 0x08, 0x1F}, /* z */
};

static void draw_lower_glyph565(const band_t *B, char ch, int x, int y, uint16_t col)
{
    if (ch < 'a' || ch > 'z') return;
    const uint8_t *g = s_lower5x7[ch - 'a'];
    for (int r = 0; r < 7; r++) {
        int py = y + r;
        if (py < B->y0 || py >= B->y1) continue;
        uint8_t bits = g[r];
        for (int c = 0; c < 5; c++) {
            if (bits & (0x10u >> c)) pset565(B, x + c, py, col);
        }
    }
}

static void draw_kb_char565(const band_t *B, char ch, int x, int y, uint16_t col, uint16_t rim)
{
    if (ch >= 'a' && ch <= 'z') {
        draw_lower_glyph565(B, ch, x - 1, y,     rim);
        draw_lower_glyph565(B, ch, x + 1, y,     rim);
        draw_lower_glyph565(B, ch, x,     y - 1, rim);
        draw_lower_glyph565(B, ch, x,     y + 1, rim);
        draw_lower_glyph565(B, ch, x,     y,     col);
    } else {
        char cs[2] = {ch, '\0'};
        draw_text_outline565(B, cs, x, y, col, rim, 1);
    }
}

static void draw_kb_str565(const band_t *B, const char *s, int x, int y, uint16_t col, uint16_t rim)
{
    for (; *s; s++, x += 6) draw_kb_char565(B, *s, x, y, col, rim);
}

/* --- 4c. On-Device Circular Touch Keyboard for Wi-Fi Password & Avatar Name (MODE_KEYB / MODE_NAME_KEYB) --- */
static void draw_keyb(const band_t *B)
{
    draw_hd2d_backdrop(B);

    bool is_name = (L.mode == MODE_NAME_KEYB);
    char title[18];
    if (is_name) snprintf(title, sizeof(title), "AVATAR NAME");
    else snprintf(title, sizeof(title), "%.14s", L.kb_ssid);
    draw_label_outline565(B, title, 14, C(P_GOLD), C(P_INK), 1);

    int npages = is_name ? 3 : LIB_KB_PAGES;
    uint8_t page = (uint8_t)(L.kb_page % npages);
    static const uint8_t KCOL[LIB_KB_PAGES]  = {P_CYAN, P_GOLD, P_WHITE, P_GREEN};
    static const uint8_t KED[LIB_KB_PAGES]   = {P_CYAN, P_GOLD, P_PANEL_EDGE, P_GREEN};
    static const uint8_t BEDGE[LIB_KB_PAGES] = {P_CYAN, P_GOLD, P_CYAN, P_GREEN};
    uint16_t kcol = C(KCOL[page]);
    uint16_t ked  = C(KED[page]);

    /* Glass password/name input box (x=46..186, y=26..48) with TRUE lower vs UPPER glyphs! */
    draw_glass565(B, 46, 26, 140, 22, rgb565(12, 16, 36), C(BEDGE[page]), 226);
    const char *vis = L.kb_pass;
    int vlen = L.kb_len;
    if (vlen > 20) { vis = L.kb_pass + (vlen - 20); vlen = 20; }
    for (int i = 0; i < vlen; i++) {
        uint16_t cc = (vis[i] >= 'a' && vis[i] <= 'z') ? C(P_CYAN)
                    : (vis[i] >= 'A' && vis[i] <= 'Z') ? C(P_GOLD)
                    : (vis[i] >= '0' && vis[i] <= '9') ? C(P_WHITE) : C(P_GREEN);
        if (vis[i] == ' ') {
            fill_rect565(B, 52 + i * 6 + 1, 40, 3, 1, C(P_DGREY));
        } else {
            draw_kb_char565(B, vis[i], 52 + i * 6, 33, cc, C(P_INK));
        }
    }
    if (D.blink) draw_text_outline565(B, "_", 52 + vlen * 6, 33, C(P_WHITE), C(P_INK), 1);

    /* Direct 1-tap Mode Tabs right above keys (y=51..69): [abc] [ABC] [123] [SYM] — always visible! */
    static const char *const MLBL[LIB_KB_PAGES] = {"abc", "ABC", "123", "SYM"};
    static const uint16_t TBG[LIB_KB_PAGES] = {
        /* abc */ (uint16_t)(((18u & 0xF8u) << 8) | ((92u & 0xFCu) << 3) | (124u >> 3)),
        /* ABC */ (uint16_t)(((138u & 0xF8u) << 8) | ((88u & 0xFCu) << 3) | (16u >> 3)),
        /* 123 */ (uint16_t)(((46u & 0xF8u) << 8) | ((72u & 0xFCu) << 3) | (156u >> 3)),
        /* SYM */ (uint16_t)(((22u & 0xF8u) << 8) | ((114u & 0xFCu) << 3) | (68u >> 3)),
    };
    for (int t = 0; t < npages; t++) {
        int tx = is_name ? (36 + t * 54) : (26 + t * 45);
        int tw = is_name ? 52 : 43;
        bool active = (t == page);
        uint16_t bg = active ? TBG[t] : rgb565(24, 30, 56);
        uint16_t ed = active ? C(KCOL[t]) : C(P_PANEL_EDGE);
        uint16_t tc = active ? C(P_WHITE) : C(KCOL[t]);
        draw_pill565(B, tx, 51, tw, 18, bg, ed, lerp565(bg, C(P_WHITE), active ? 95 : 40), active);
        int lw = text_width(MLBL[t], 1);
        draw_kb_str565(B, MLBL[t], tx + (tw - lw) / 2, 57, tc, C(P_INK));
    }

    /* 4 rows x 7 cols of crisp thumb-friendly 24x21 keys (x=26..206, y=73..163) */
    const char *map = LIB_KB_KEYS[page];
    for (int row = 0; row < 4; row++) {
        for (int col = 0; col < 7; col++) {
            int kx = 26 + col * 26;
            int ky = 73 + row * 23;
            char ch = map[row * 7 + col];
            bool is_del = (ch == '\b');
            bool is_spc = (ch == ' ');
            uint16_t bg = is_del ? C(P_RED_DK) : (is_spc ? C(P_BLUE_DK) : rgb565(34, 42, 78));
            uint16_t ed = is_del ? C(P_GOLD) : (is_spc ? C(P_CYAN) : ked);
            draw_pill565(B, kx, ky, 24, 21, bg, ed, lerp565(bg, C(P_WHITE), 72), false);
            if (is_del) {
                fill_rect565(B, kx + 6, ky + 10, 12, 2, C(P_GOLD));
                fill_rect565(B, kx + 8, ky + 8,   2, 6, C(P_GOLD));
                fill_rect565(B, kx + 10,ky + 6,   2, 10, C(P_GOLD));
            } else if (is_spc) {
                fill_rect565(B, kx + 6,  ky + 13, 12, 2, C(P_WHITE));
                fill_rect565(B, kx + 6,  ky + 10,  2, 3, C(P_WHITE));
                fill_rect565(B, kx + 16, ky + 10,  2, 3, C(P_WHITE));
            } else {
                draw_kb_char565(B, ch, kx + 10, ky + 7, kcol, C(P_INK));
            }
        }
    }

    draw_btn565(B, 44,  169, 78, 26, C(P_GREEN_DK), C(P_GREEN),
                is_name ? "OK" : "JOIN", C(P_WHITE));
    draw_btn565(B, 128, 169, 60, 26, C(P_PANEL),    C(P_PANEL_EDGE), "BACK", C(P_WHITE));
}

/* --- 5. SoftAP Setup Portal Active Screen (MODE_AP_SETUP) --- */
static void draw_ap_setup(const band_t *B)
{
    draw_hd2d_backdrop(B);
    draw_label_outline565(B, "WIFI SETUP", 22, C(P_GOLD), C(P_INK), 1);
    draw_label_outline565(B, "1. JOIN WIFI:", 50, C(P_GREY), C(P_INK), 1);
    draw_label_outline565(B, "RETROCART-SETUP", 68, C(P_CYAN), C(P_INK), 1);
    draw_label_outline565(B, "2. OPEN BROWSER:", 94, C(P_GREY), C(P_INK), 1);
    draw_label_outline565(B, "192.168.4.1", 112, C(P_GREEN), C(P_INK), 1);
    draw_label_outline565(B, "PICK WIFI + IP", 138, C(P_WHITE), C(P_INK), 1);
    draw_btn565(B, 56, 164, 120, 26, C(P_RED_DK), C(P_GOLD), "CANCEL", C(P_WHITE));
}

void draw_band(const band_t *B)
{
    if (L.mode == MODE_DARK) {
        fill_rect565(B, 0, 0, LW, LH, C(P_BLACK));
        return;
    }

    switch (L.mode) {
    case MODE_PARK:      draw_park(B); break;
    case MODE_SHELF:     draw_shelf(B); break;
    case MODE_AVATAR:    draw_avatar(B); break;
    case MODE_NAME_KEYB: draw_keyb(B); break;
    case MODE_PARTY:     draw_party(B); break;
    case MODE_CODE_KEYB: draw_code_keyb(B); break;
    case MODE_MAP:       draw_map(B); break;
    case MODE_CONFIRM:   draw_confirm(B); break;
    case MODE_INFO:      draw_info(B); break;
    case MODE_INSTALL:   draw_install(B); break;
    case MODE_WIFI:      draw_wifi(B); break;
    case MODE_WIFI_SCAN: draw_wifi_scan(B); break;
    case MODE_KEYB:      draw_keyb(B); break;
    case MODE_AP_SETUP:  draw_ap_setup(B); break;
    case MODE_MENU:       draw_menu(B); break;
    case MODE_VOICE_MENU: draw_voice_menu(B); break;
    case MODE_OS_UPDATE:  draw_os_update(B); break;
    default:             fill_rect565(B, 0, 0, LW, LH, C(P_BLACK)); break;
    }

    if (L.banner_t > 0) {
        int bh = L.banner_b[0] ? 42 : 28;
        int by = LC - bh / 2;
        uint16_t bed = C(P_GOLD);
        if (!strncmp(L.banner_a, "WIFI ONLINE", 11) || !strncmp(L.banner_a, "WIFI READY", 10) ||
            !strcmp(L.banner_a, "SYNCED!") || !strcmp(L.banner_a, "AVATAR SAVED!") ||
            !strcmp(L.banner_a, "NEW GAME!") || !strcmp(L.banner_a, "ARCADE OS UPDATE!")) {
            bed = C(P_GREEN);
        } else if (!strncmp(L.banner_a, "WIFI FAILED", 11) || !strncmp(L.banner_a, "BAD CODE", 8)) {
            bed = C(P_RED);
        }
        draw_glass565(B, 28, by, LW - 56, bh, rgb565(10, 14, 30), bed, 234);
        draw_label_outline565(B, L.banner_a, by + 8, bed, C(P_INK), 1);
        if (L.banner_b[0]) draw_label_outline565(B, L.banner_b, by + 23, C(P_WHITE), C(P_INK), 1);
    }

    /* Atmospheric circular edge vignette + razor-sharp AMOLED bezel mask */
    hd2d_vignette_and_bezel(B, L.mode == MODE_PARK || L.mode == MODE_AVATAR || L.mode == MODE_MENU || L.mode == MODE_VOICE_MENU);
}
