/*-------------------------------------------------------------
osk_numeric.c -- configuration of the numeric keypads
-------------------------------------------------------------*/
#include <string.h>

#include "osk_internal.h"

/* Like Manager::configNumeric*: kept apart from OSK_DefaultConfig() so
   that no dictionary is linked. */
void OSK_NumericConfig(osk_config *cfg, osk_layout keypad)
{
    if (!cfg) return;
    memset(cfg, 0, sizeof(*cfg));
    if (keypad != OSK_LAYOUT_NUMERIC_DOT && keypad != OSK_LAYOUT_NUMERIC_SEPARATOR) keypad = OSK_LAYOUT_NUMERIC;
    cfg->layout = keypad;
    cfg->max_chars = OSK_NUMERIC_DEFAULT_CHARS;
    cfg->screen_width = 640;
    cfg->screen_height = 480;
    cfg->flags = OSK_FLAG_NO_DICTIONARY;
}
