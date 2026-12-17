/*-------------------------------------------------------------
osk_text.c -- proportional text metrics and text box layout
-------------------------------------------------------------*/
#include <stdlib.h>

#include "osk_internal.h"

/* system font cell the sizes refer to */
#define CELL_W   30.0f
#define CELL_H   36.0f
#define CELL_CAP 23.0f

const osk_font_size osk_text_font = {32, 37, -1};

/* fs_VK_textBox_a: N_TextBox (-11, 204.67), the windows 556x100 and
   542x87 around (8, -45), T_2l_TextBox 488x76 at (-14, -43), 32x37 */
static const osk_textbox textbox_a = {39,  30.33f, 556, 100,          46, 36.83f, 542,          87,   51,  40.33f,
                                      488, 37,     2,   {32, 37, -1}, 52, 46.33f, {25, 30, -1}, true, true};

/* fs_VK_textBox_b (configNumeric*, CONFIG_BIGTEXT): N_TextBox (0, 176.67),
   the windows 504x96 and 488x80 around (0, -48), T_2l_TextBox 472x60 at
   (2, -50) in 47x57 with a line space of -6, T_title_text 472x72 at
   (2, 128) in 32x38; the scroll arrows stay hidden. The system font's
   digits advance 20 of its 32 units, 29.375 at 47: sixteen fill the line,
   four between each pair of separator bars. This font's digits are
   wider (31.4), so the character space takes them back to that pitch.
   In 16:9 it keeps its size, so the bars stay between the groups. */
static const osk_textbox textbox_b = {68, 63.33f,          504, 96, 76,           71.33f, 488,  80, 86, 83.33f, 472, 57,
                                      1,  {47, 57, -2.1f}, 86,  76, {32, 38, -2}, false,  false};

const osk_textbox *osk_textbox_of(const osk_keyboard *osk)
{
    return osk->bigtext ? &textbox_b : &textbox_a;
}

/* Unpack the glyph atlas (osk_font_atlas_w * osk_font_atlas_h / 2 bytes,
   free() it when done). */
u8 *osk_font_unpack(void)
{
    return osk_unpack(osk_font_atlas_packed, osk_font_atlas_packed_size, NULL);
}

const osk_glyph *osk_find_glyph(uint32_t cp)
{
    unsigned lo = 0, hi = osk_font_nglyphs;

    if (cp == 0xA0) cp = ' ';
    while (lo < hi) {
        unsigned mid = (lo + hi) / 2;
        if (osk_font_glyphs[mid].cp == cp) return &osk_font_glyphs[mid];
        if (osk_font_glyphs[mid].cp < cp)
            lo = mid + 1;
        else
            hi = mid;
    }
    return NULL;
}

bool OSK_CanDisplay(uint32_t cp)
{
    return cp >= 0x20 && osk_find_glyph(cp) != NULL;
}

uint32_t osk_lower(uint32_t c)
{
    if ((c >= 'A' && c <= 'Z') || (c >= 0xC0 && c <= 0xDE && c != 0xD7)) return c + 32;
    if (c == 0x152) return 0x153;
    return c;
}

uint32_t osk_upper(uint32_t c)
{
    if ((c >= 'a' && c <= 'z') || (c >= 0xE0 && c <= 0xFE && c != 0xF7)) return c - 32;
    if (c == 0x153) return 0x152;
    return c;
}

/* glyphs are scaled so their cap height matches the system font's */
float osk_glyph_scale_y(const osk_font_size *fs)
{
    return CELL_CAP * fs->sy / CELL_H / osk_font_cap;
}

static float scale_x(const osk_font_size *fs)
{
    return osk_glyph_scale_y(fs) * (fs->sx / CELL_W) / (fs->sy / CELL_H);
}

float osk_char_advance(uint32_t cp, const osk_font_size *fs)
{
    const osk_glyph *g = osk_find_glyph(cp);

    if (!g) g = osk_find_glyph('?');
    return g->adv16 / 16.0f * scale_x(fs) + fs->char_space;
}

float osk_text_width(const uint32_t *cps, unsigned n, const osk_font_size *fs)
{
    float w = 0;
    unsigned i;

    for (i = 0; i < n; i++)
        w += osk_char_advance(cps[i], fs);
    return n ? w - fs->char_space : 0;
}

float osk_utf8_width(const char *s, const osk_font_size *fs)
{
    uint32_t cp;
    size_t k;
    float w = 0;
    bool any = false;

    while ((k = OSK_UTF8Decode(s, &cp)) != 0) {
        w += osk_char_advance(cp, fs);
        s += k;
        any = true;
    }
    return any ? w - fs->char_space : 0;
}

uint32_t osk_display_char(const osk_keyboard *osk, unsigned index)
{
    uint32_t cp = osk->text[index];

    /* the pending multi-tap letter shows even in password mode, and a
       pending space as an open box */
    if (osk->tap_slot >= 0 && index + 1 == osk->caret) return cp == ' ' ? 0x2423 : cp;
    if ((osk->cfg.flags & OSK_FLAG_PASSWORD) && cp != '\n') return '*';
    return cp;
}

unsigned osk_wrap_text(const osk_keyboard *osk, unsigned start[OSK_MAX_CHARS + 2])
{
    const osk_font_size *fs = &osk_textbox_of(osk)->font;
    unsigned i, n = 0;
    float x = 0;

    start[0] = 0;
    for (i = 0; i < osk->len; i++) {
        uint32_t cp = osk_display_char(osk, i);
        float adv;

        if (cp == '\n') {
            start[++n] = i + 1;
            x = 0;
            continue;
        }
        adv = osk_char_advance(cp, fs);
        if (x > 0 && x + adv - fs->char_space > OSK_TEXT_WW(osk)) {
            start[++n] = i;
            x = 0;
        }
        x += adv;
    }
    start[++n] = osk->len;
    return n;
}

unsigned osk_line_of(const unsigned *start, unsigned nlines, unsigned index)
{
    unsigned line = 0;

    while (line + 1 < nlines && start[line + 1] <= index)
        line++;
    return line;
}

float osk_caret_x(const osk_keyboard *osk, const unsigned *start, unsigned line, unsigned index)
{
    float x = 0;
    unsigned i;

    for (i = start[line]; i < index; i++) {
        uint32_t cp = osk_display_char(osk, i);
        if (cp != '\n') x += osk_char_advance(cp, &osk_textbox_of(osk)->font);
    }
    return x;
}
