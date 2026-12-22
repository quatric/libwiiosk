/*-------------------------------------------------------------
tests.c -- wiiosk self-test cases: drive OSK_Update() with scripted
input and check the resulting text. Built for the Wii (main.c) and
for the desktop (tools/preview).
-------------------------------------------------------------*/
#include <stdio.h>
#include <string.h>
#include <wiiosk.h>

#include "tests.h"

int passed, failed;
char first_failure[96];
static int rejects;

static void check(bool ok, const char *what)
{
    if (ok) {
        passed++;
        return;
    }
    failed++;
    printf("FAIL: %s\n", what);
    if (!first_failure[0]) snprintf(first_failure, sizeof(first_failure), "%s", what);
}

/* OSK_DefaultConfig() turns word prediction on; most cases want it off */
static void default_config(osk_config *cfg)
{
    OSK_DefaultConfig(cfg);
    cfg->dictionary = NULL;
    cfg->dictionaries = NULL;
    cfg->dictionary_count = 0;
    cfg->flags |= OSK_FLAG_NO_DICTIONARY;
}

static void on_event(osk_keyboard *osk, osk_event ev, void *user)
{
    if (ev == OSK_EVENT_REJECT) rejects++;
}

static osk_status step(osk_keyboard *osk, u32 down, u32 held)
{
    osk_input in;
    memset(&in, 0, sizeof(in));
    in.down = down;
    in.held = held | down;
    return OSK_Update(osk, &in);
}

static void type(osk_keyboard *osk, const char *utf8)
{
    osk_input in;
    uint32_t cp;
    size_t n;

    memset(&in, 0, sizeof(in));
    while ((n = OSK_UTF8Decode(utf8, &cp)) != 0 && in.text_count < OSK_INPUT_MAX_TEXT) {
        in.text[in.text_count++] = cp;
        utf8 += n;
    }
    OSK_Update(osk, &in);
}

static osk_status point(osk_keyboard *osk, float x, float y, u32 down)
{
    osk_input in;
    memset(&in, 0, sizeof(in));
    in.pointer_valid = true;
    in.pointer_x = x;
    in.pointer_y = y;
    in.down = down;
    in.held = down;
    return OSK_Update(osk, &in);
}

/* move the pointer onto (x, y) and press A there */
static osk_status click(osk_keyboard *osk, float x, float y)
{
    point(osk, x, y, 0);
    return point(osk, x, y, OSK_BTN_SELECT);
}

static bool digits_only(uint32_t cp, void *user)
{
    return cp >= '0' && cp <= '9';
}

static bool candidate_is(osk_keyboard *osk, unsigned i, const char *want)
{
    char buf[64];
    OSK_CopyCandidate(osk, i, buf, sizeof(buf));
    return !strcmp(buf, want);
}

static bool has_candidate(osk_keyboard *osk, const char *want)
{
    unsigned i;
    for (i = 0; i < OSK_GetCandidateCount(osk); i++)
        if (candidate_is(osk, i, want)) return true;
    return false;
}

static osk_sound sounds[16];
static unsigned nsounds;

static void on_sound(osk_keyboard *osk, osk_sound snd, void *user)
{
    if (nsounds < 16) sounds[nsounds] = snd;
    nsounds++;
}

/* the sounds since the last call, as a string of their numbers + 'a' */
static bool heard(const char *want)
{
    char got[17];
    unsigned i;

    for (i = 0; i < nsounds && i < 16; i++)
        got[i] = 'a' + sounds[i];
    got[i] = 0;
    nsounds = 0;
    return !strcmp(got, want);
}

#define S(x) ((char)('a' + OSK_SOUND_##x))

static void sound_tests(void)
{
    osk_config cfg;
    osk_keyboard *osk;
    osk_sound_data d;
    char want[8];
    unsigned i, total = 0;
    bool ok = true;

    default_config(&cfg);
    cfg.on_sound = on_sound;
    cfg.max_chars = 2;
    nsounds = 0;
    osk = OSK_Create(&cfg);
    check(heard((char[]){S(OPEN), 0}), "sound open");
    type(osk, "abc");
    check(heard((char[]){S(INPUT), S(INPUT), S(ERROR), 0}), "sound input");
    step(osk, OSK_BTN_BACKSPACE, 0);
    step(osk, OSK_BTN_CARET_LEFT, 0);
    check(heard((char[]){S(DELETE), S(CARET), 0}), "sound delete, caret");
    step(osk, OSK_BTN_BACKSPACE, 0);
    check(heard((char[]){S(ERROR), 0}), "sound backspace refused");
    step(osk, OSK_BTN_SHIFT, 0);
    step(osk, 0, 0); /* let go */
    step(osk, OSK_BTN_SHIFT, 0);
    step(osk, 0, 0);
    step(osk, OSK_BTN_ALT, 0);
    step(osk, OSK_BTN_ALT, 0);
    want[0] = S(KEYTOP);
    want[1] = S(KEYTOP);
    want[2] = S(MORE);
    want[3] = S(CANDIDATE);
    want[4] = 0;
    check(heard(want), "sound shift, more");
    step(osk, OSK_BTN_RIGHT, 0);
    click(osk, 352, 424); /* numpad tab */
    want[0] = S(FOCUS);
    want[1] = S(FOCUS);
    want[2] = S(NUMPAD);
    want[3] = 0;
    check(heard(want), "sound focus, tab");
    step(osk, OSK_BTN_CONFIRM, 0);
    check(heard((char[]){S(OK), 0}), "sound ok");
    OSK_Destroy(osk);

    for (i = 0; i < OSK_SOUND_COUNT; i++) {
        if (!OSK_GetSound(i, &d) || !d.samples || d.rate < 8000)
            ok = false;
        else
            total += d.samples * 1000 / d.rate;
    }
    check(ok && total > 4000 && !OSK_GetSound(OSK_SOUND_COUNT, &d), "sound data");
}

/* internal (osk_syslang.c): CONF language, area, region -> language */
osk_language osk_conf_language(int lang, int area, int region);

static void language_tests(void)
{
    static const struct {
        int lang, area, region;
        osk_language want;
    } cases[] = {
        {1, 1, 1, OSK_LANG_EN_US},                              /* English, USA */
        {1, 2, 2, OSK_LANG_EN_GB},                              /* English, Europe */
        {1, 3, 2, OSK_LANG_EN_GB},                              /* English, Australia */
        {2, 2, 2, OSK_LANG_DE},     {3, 1, 1, OSK_LANG_FR_CA},  /* French, USA */
        {3, 2, 2, OSK_LANG_FR},     {4, 10, 1, OSK_LANG_ES_LA}, /* Spanish, Latin America */
        {4, 4, 1, OSK_LANG_ES_LA},                              /* Spanish, Brazil */
        {4, 2, 2, OSK_LANG_ES},     {5, 2, 2, OSK_LANG_IT},
        {6, 2, 2, OSK_LANG_NL},     {1, -1, 1, OSK_LANG_EN_US}, /* no area: the region decides */
        {1, -1, 2, OSK_LANG_EN_GB}, {0, 0, 0, OSK_LANG_NONE},   /* Japanese */
        {9, 7, 4, OSK_LANG_NONE},                               /* Korean */
    };
    unsigned i;
    bool ok = true;

    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
        if (osk_conf_language(cases[i].lang, cases[i].area, cases[i].region) != cases[i].want) ok = false;
    check(ok, "system language");
    check(OSK_LanguageLayout(OSK_LANG_EN_US) == OSK_LAYOUT_QWERTY &&
              OSK_LanguageLayout(OSK_LANG_EN_GB) == OSK_LAYOUT_QWERTY_UK &&
              OSK_LanguageLayout(OSK_LANG_DE) == OSK_LAYOUT_QWERTZ &&
              OSK_LanguageLayout(OSK_LANG_FR_CA) == OSK_LAYOUT_AZERTY &&
              OSK_LanguageLayout(OSK_LANG_ES_LA) == OSK_LAYOUT_QWERTY_ES &&
              OSK_LanguageLayout(OSK_LANG_IT) == OSK_LAYOUT_QWERTY_IT &&
              OSK_LanguageLayout(OSK_LANG_NL) == OSK_LAYOUT_QWERTY_NL &&
              OSK_LanguageLayout(OSK_LANG_NONE) == OSK_LAYOUT_QWERTY,
          "language layout");
    check(OSK_LanguageDictionary(OSK_LANG_EN_GB) == &osk_dict_en_gb &&
              OSK_LanguageDictionary(OSK_LANG_NL) == &osk_dict_nl && !OSK_LanguageDictionary(OSK_LANG_NONE),
          "language dictionary");
#ifdef GEKKO
    check(OSK_SystemDictionary() == OSK_LanguageDictionary(OSK_SystemLanguage()), "system dictionary");
    {
        osk_config c;
        default_config(&c);
        OSK_UseSystemLanguage(&c);
        check(c.layout == OSK_SystemLayout() && c.dictionary == OSK_SystemDictionary(), "use system language");
        c.layout = OSK_LAYOUT_NUMPAD;
        OSK_UseSystemLanguage(&c);
        check(c.layout == OSK_LAYOUT_NUMPAD, "system language keeps the numpad");
    }
#endif
}

/* charset c a t r d o g; graph c(->d) a t r, d o g */
static const u8 mini_zsd[] = {
    0, 0,   0, 0,   0, 0, 34, 0, 0, 34, 0, 0,    0, 0,  0,    0,    0,    0,    0,    0,    0, 0,   0,   0,
    0, 0,   0, 0,   0, 0, 1,  0, 0, 68, 0, 0,    0, 21, 0,    'c',  0,    'a',  0,    't',  0, 'r', 0,   'd',
    0, 'o', 0, 'g', 0, 0, 0,  0, 0, 0,  0, 0x70, 0, 6,  0x11, 0x32, 0x03, 0x14, 0x15, 0x06, 3, 'c', 'a', 'r',
};

static void prediction_tests(void)
{
    static u8 junk[4096];
    osk_config cfg;
    osk_keyboard *osk;
    osk_dictionary dict;
    unsigned i, seed = 1;

    default_config(&cfg);
    cfg.dictionary = &osk_dict_en_us;
    cfg.on_event = on_event;
    osk = OSK_Create(&cfg);
    check(OSK_GetPrediction(osk) && OSK_GetCandidateCount(osk) == 0, "prediction idle");

    type(osk, "Hello wh");
    check(OSK_GetCandidateCount(osk) > 4 && candidate_is(osk, 0, "why"), "candidates");
    click(osk, 50, 152); /* first candidate */
    check(!strcmp(OSK_GetText(osk), "Hello why "), "pick candidate");
    check(OSK_GetCandidateCount(osk) == 0, "no word after space");

    OSK_SetText(osk, "Th");
    check(candidate_is(osk, 0, "Th") && has_candidate(osk, "The"), "capitalised");
    OSK_SetText(osk, "HEL");
    check(has_candidate(osk, "HELLO"), "all caps");
    OSK_SetText(osk, "resume");
    check(candidate_is(osk, 0, "resume") && has_candidate(osk, "r\xC3\xA9sum\xC3\xA9"), "accent folding");
    OSK_SetText(osk, "wi");
    check(has_candidate(osk, "wii"), "extra words");
    OSK_SetText(osk, "thx");
    step(osk, OSK_BTN_CARET_LEFT, 0);
    check(OSK_GetCandidateCount(osk) == 0, "caret inside a word");

    /* D-pad: up twice from 'q' reaches the bar, right moves along it */
    OSK_SetText(osk, "wh");
    step(osk, OSK_BTN_UP, 0);
    step(osk, OSK_BTN_UP, 0);
    step(osk, OSK_BTN_SELECT, 0);
    check(!strncmp(OSK_GetText(osk), "wh", 2) && OSK_GetLength(osk) > 3 &&
              OSK_GetText(osk)[OSK_GetLength(osk) - 1] == ' ',
          "d-pad candidate");

    /* the prediction key */
    OSK_SetText(osk, "wh");
    click(osk, 133, 370);
    check(!OSK_GetPrediction(osk) && OSK_GetCandidateCount(osk) == 0, "prediction off");
    click(osk, 133, 370);
    check(OSK_GetPrediction(osk) && OSK_GetCandidateCount(osk) > 0, "prediction on");

    /* scrolling */
    OSK_SetText(osk, "a");
    rejects = 0;
    click(osk, 458, 152); /* left: already at the start */
    check(rejects == 1, "scroll left rejected");
    click(osk, 500, 152);
    click(osk, 50, 152);
    check(OSK_GetLength(osk) > 2 && !candidate_is(osk, 0, "a"), "scroll right");
    OSK_Destroy(osk);

    /* full buffer: only words that fit are offered */
    cfg.max_chars = 8;
    osk = OSK_Create(&cfg);
    type(osk, "abcde th");
    for (i = 0; i < OSK_GetCandidateCount(osk); i++) {
        char buf[64];
        if (OSK_CopyCandidate(osk, i, buf, sizeof(buf)) > 2) break;
    }
    check(OSK_GetCandidateCount(osk) > 0 && i == OSK_GetCandidateCount(osk), "candidates fit");
    OSK_ChooseCandidate(osk, 0);
    check(OSK_GetLength(osk) == 8, "no room for the space");
    OSK_Destroy(osk);

    /* no prediction for passwords or on the numpad */
    cfg.max_chars = 0;
    cfg.flags = OSK_FLAG_PASSWORD;
    cfg.initial = "wh";
    osk = OSK_Create(&cfg);
    check(!OSK_GetPrediction(osk) && OSK_GetCandidateCount(osk) == 0, "password");
    OSK_Destroy(osk);
    cfg.flags = 0;
    cfg.layout = OSK_LAYOUT_NUMPAD;
    osk = OSK_Create(&cfg);
    check(OSK_GetCandidateCount(osk) == 0, "numpad");
    OSK_Destroy(osk);
    cfg.layout = OSK_LAYOUT_QWERTY;

    /* German, unpacked again after OSK_FreeDictionaries() */
    cfg.dictionary = &osk_dict_de;
    cfg.initial = "uber";
    osk = OSK_Create(&cfg);
    check(candidate_is(osk, 0,
                       "\xC3\xBC"
                       "ber"),
          "german");
    OSK_Destroy(osk);
    OSK_FreeDictionaries();
    osk = OSK_Create(&cfg);
    check(candidate_is(osk, 0,
                       "\xC3\xBC"
                       "ber"),
          "dictionary unpacked again");
    OSK_Destroy(osk);

    /* a hand made .zsd: cat, car, dog, with "car" blocked */
    check(!OSK_DictionaryFromMemory(&dict, "x", junk, 10, NULL, 0), "reject tiny zsd");
    check(!OSK_DictionaryFromMemory(&dict, "x", mini_zsd, 50, NULL, 0), "reject truncated zsd");
    check(OSK_DictionaryFromMemory(&dict, "Mini", mini_zsd, sizeof(mini_zsd), NULL, 0), "zsd from memory");
    cfg.dictionary = &dict;
    cfg.initial = "ca";
    osk = OSK_Create(&cfg);
    check(OSK_GetCandidateCount(osk) == 1 && candidate_is(osk, 0, "cat"), "mini dictionary, blocklist");
    OSK_SetText(osk, "Do");
    check(OSK_GetCandidateCount(osk) == 1 && candidate_is(osk, 0, "Dog"), "mini dictionary");
    OSK_Destroy(osk);

    /* random graph behind a valid header */
    memcpy(junk, mini_zsd, 40);
    for (i = 40; i < sizeof(junk); i++) {
        seed = seed * 1103515245 + 12345;
        junk[i] = seed >> 16;
    }
    junk[4] = 0;
    junk[5] = (sizeof(junk) - 34) >> 8;
    junk[6] = (sizeof(junk) - 34) & 0xFF;
    check(OSK_DictionaryFromMemory(&dict, "x", junk, sizeof(junk), junk, sizeof(junk)), "junk zsd");
    cfg.initial = "a";
    osk = OSK_Create(&cfg);
    type(osk, "bcdefg");
    OSK_SetText(osk, "e");
    OSK_SetText(osk, "t");
    check(osk != NULL, "damaged dictionary survives");
    OSK_Destroy(osk);
}

/* cellphone keypad: grid key centers, slots in reading order */
#define PX(s) (211 + 116 * ((s) % 3))
#define PY(s) (199 + 53 * ((s) / 3))

static void tap(osk_keyboard *osk, int slot)
{
    click(osk, PX(slot), PY(slot));
}

static bool text_is(osk_keyboard *osk, const char *want)
{
    return !strcmp(OSK_GetText(osk), want);
}

/* T9 on the keypad while prediction is on */
static void t9_tests(void)
{
    static const int hello[] = {3, 2, 4, 4, 5}; /* 4 3 5 5 6 */
    static const int home[] = {3, 5, 5, 2};     /* 4 6 6 3 */
    osk_config cfg;
    osk_keyboard *osk;
    unsigned i;

    default_config(&cfg);
    cfg.dictionary = &osk_dict_en_us;
    cfg.on_event = on_event;
    osk = OSK_Create(&cfg);
    click(osk, 352, 424); /* cellphone tab */
    for (i = 0; i < 5; i++)
        tap(osk, hello[i]);
    check(text_is(osk, "Hello") && has_candidate(osk, "Hello"), "t9 word");
    tap(osk, 10);
    check(text_is(osk, "Hello ") && OSK_GetCandidateCount(osk) == 0, "t9 space");
    for (i = 0; i < 4; i++)
        tap(osk, home[i]);
    check(OSK_GetLength(osk) == 10 && has_candidate(osk, "home") && has_candidate(osk, "good"), "t9 candidates");
    for (i = 0; i < OSK_GetCandidateCount(osk) && !candidate_is(osk, i, "home"); i++)
        ;
    OSK_ChooseCandidate(osk, i);
    check(text_is(osk, "Hello home "), "t9 choose");
    tap(osk, 1);
    tap(osk, 1);
    step(osk, OSK_BTN_BACKSPACE, 0);
    check(OSK_GetLength(osk) == 12 && OSK_GetCandidateCount(osk) > 0, "t9 backspace a key");
    step(osk, OSK_BTN_BACKSPACE, 0);
    check(text_is(osk, "Hello home "), "t9 backspace the word");
    /* the 1 key spells apostrophes */
    tap(osk, 2); /* 3 6 6 1 8: don't */
    tap(osk, 5);
    tap(osk, 5);
    tap(osk, 0);
    tap(osk, 7);
    check(has_candidate(osk, "don't"), "t9 punctuation key");
    OSK_Destroy(osk);
}

static void phone_tests(void)
{
    osk_config cfg;
    osk_keyboard *osk;
    int i;

    default_config(&cfg);
    cfg.on_event = on_event;
    osk = OSK_Create(&cfg);
    click(osk, 352, 424); /* cellphone tab */

    /* Abc: a capital to start with, small letters after it */
    tap(osk, 1);
    tap(osk, 1);
    check(text_is(osk, "B"), "multi-tap cycles");
    tap(osk, 2); /* another key confirms */
    check(text_is(osk, "Bd"), "multi-tap confirm, then small letters");
    tap(osk, 2);
    tap(osk, 2);
    tap(osk, 2);
    tap(osk, 2); /* d e f 3, then d again */
    check(text_is(osk, "Bd"), "multi-tap wraps");
    for (i = 0; i < 90; i++)
        point(osk, PX(2), PY(2), 0);
    tap(osk, 2);
    check(text_is(osk, "Bdd"), "multi-tap timeout");
    step(osk, OSK_BTN_BACKSPACE, 0);
    check(text_is(osk, "Bd"), "backspace removes the pending letter");

    /* B on a key steps backwards: '9' first, and no erasing */
    point(osk, PX(8), PY(8), 0);
    point(osk, PX(8), PY(8), OSK_BTN_BACKSPACE | OSK_BTN_REVERSE);
    check(text_is(osk, "Bd9"), "reverse tap");
    point(osk, PX(8), PY(8), OSK_BTN_BACKSPACE | OSK_BTN_REVERSE);
    check(text_is(osk, "Bdz"), "reverse cycle");

    /* space key: space, then 0; a sentence end brings the capital back */
    tap(osk, 0); /* '.' */
    tap(osk, 10);
    tap(osk, 4);
    check(text_is(osk, "Bdz. J"), "capital after a sentence");
    tap(osk, 10);
    tap(osk, 10);
    check(text_is(osk, "Bdz. J0"), "space key cycles to 0");

    /* ABC, abc and 123 tags */
    click(osk, 40, 305); /* ABC */
    tap(osk, 3);
    tap(osk, 5);
    click(osk, 40, 252); /* abc */
    tap(osk, 3);
    click(osk, 40, 358); /* 123 */
    tap(osk, 3);
    tap(osk, 3);
    tap(osk, 10);
    check(text_is(osk, "Bdz. J0GMg440"), "mode tags");
    OSK_Destroy(osk);

    /* the German keypad, OK confirms a pending letter */
    cfg.layout = OSK_LAYOUT_QWERTZ;
    osk = OSK_Create(&cfg);
    click(osk, 352, 424);
    click(osk, 40, 252); /* abc */
    for (i = 0; i < 5; i++)
        tap(osk, 6); /* p q r s sharp s */
    check(step(osk, OSK_BTN_CONFIRM, 0) == OSK_STATUS_DONE && text_is(osk, "\xC3\x9F"), "german keypad");
    OSK_Destroy(osk);

    /* a filter leaves one character on the key: typed directly; a key
       with none is refused */
    cfg.layout = OSK_LAYOUT_QWERTY;
    cfg.filter = digits_only;
    osk = OSK_Create(&cfg);
    click(osk, 352, 424);
    tap(osk, 1);
    tap(osk, 1);
    rejects = 0;
    tap(osk, 10);
    check(text_is(osk, "220") && !rejects, "filtered keypad");
    cfg.filter = NULL;
    OSK_Destroy(osk);

    /* the full buffer refuses a new letter but lets the pending one cycle */
    cfg.max_chars = 1;
    osk = OSK_Create(&cfg);
    click(osk, 352, 424);
    tap(osk, 1);
    tap(osk, 1);
    rejects = 0;
    tap(osk, 2);
    check(text_is(osk, "B") && rejects == 1, "keypad max length");
    cfg.max_chars = 0;
    OSK_Destroy(osk);

    /* symbol window: a symbol of the first and the second page, then
       close; HOME closes it instead of cancelling */
    osk = OSK_Create(&cfg);
    click(osk, 352, 424);
    click(osk, 443, 358); /* More */
    click(osk, 105, 197); /* '.' */
    click(osk, 213, 408); /* next page */
    click(osk, 105, 197); /* '[' */
    click(osk, 480, 408); /* Close */
    tap(osk, 1);
    check(text_is(osk, ".[a"), "symbol window");
    step(osk, OSK_BTN_ALT, 0);
    check(step(osk, OSK_BTN_CANCEL, 0) == OSK_STATUS_EDITING, "home closes the symbol window");
    tap(osk, 1); /* the keypad again */
    check(text_is(osk, ".[aa"), "symbol window closed");
    OSK_Destroy(osk);

    /* a locked numpad holds numbers only */
    cfg.layout = OSK_LAYOUT_NUMPAD;
    cfg.flags = OSK_FLAG_LOCK_LAYOUT;
    osk = OSK_Create(&cfg);
    tap(osk, 0);
    tap(osk, 9);
    tap(osk, 11);
    click(osk, 584, 305); /* ',' */
    tap(osk, 10);
    click(osk, 40, 358); /* no tags */
    check(text_is(osk, "1-.,0"), "numbers only");
    OSK_Destroy(osk);
}

/* the language window: several dictionaries to choose from */
static void language_select_tests(void)
{
    static const osk_dictionary *const dicts[] = {&osk_dict_en_us, &osk_dict_de, &osk_dict_fr};
    osk_config cfg;
    osk_keyboard *osk;

    OSK_DefaultConfig(&cfg);
    check(cfg.dictionary && cfg.dictionaries && cfg.dictionary_count >= 3, "prediction is on by default");
    osk = OSK_Create(&cfg);
    check(OSK_GetPrediction(osk), "default keyboard predicts");
    OSK_Destroy(osk);
    default_config(&cfg);
    cfg.dictionaries = dicts;
    cfg.dictionary_count = 3;
    osk = OSK_Create(&cfg);
    check(OSK_GetPrediction(osk), "first dictionary is the default");
    type(osk, "th");
    check(OSK_GetCandidateCount(osk) > 0, "english candidates");

    click(osk, 133, 370); /* prediction key: opens the window */
    check(OSK_GetPrediction(osk), "window leaves prediction on");
    click(osk, 320, 303); /* German */
    check(OSK_GetPrediction(osk), "german chosen");
    OSK_SetText(osk, "uber");
    step(osk, 0, 0);
    {
        char buf[64];

        OSK_CopyCandidate(osk, 0, buf, sizeof(buf));
        check(!strcmp(buf, "\xC3\xBC"
                           "ber"),
              "german candidates after choosing");
    }

    click(osk, 133, 370);
    click(osk, 320, 303); /* German again: prediction off */
    check(!OSK_GetPrediction(osk), "current language turns prediction off");

    click(osk, 133, 370);
    click(osk, 499, 303); /* French */
    check(OSK_GetPrediction(osk), "french turns prediction on");

    click(osk, 133, 370);
    check(step(osk, OSK_BTN_CANCEL, 0) == OSK_STATUS_EDITING, "B closes the window");
    click(osk, 133, 370);
    click(osk, 20, 460); /* outside */
    check(OSK_GetStatus(osk) == OSK_STATUS_EDITING, "click outside closes the window");
    OSK_Destroy(osk);

    /* a single dictionary keeps the plain toggle */
    default_config(&cfg);
    cfg.dictionary = &osk_dict_en_us;
    osk = OSK_Create(&cfg);
    click(osk, 133, 370);
    check(!OSK_GetPrediction(osk), "one dictionary: key toggles");
    OSK_Destroy(osk);
}

/* the system keyboard's numeric keypads */
static void numeric_tests(void)
{
    osk_config cfg;
    osk_keyboard *osk;

    default_config(&cfg);
    cfg.layout = OSK_LAYOUT_NUMERIC;
    osk = OSK_Create(&cfg);
    type(osk, "12a.,3-");
    check(!strcmp(OSK_GetText(osk), "123"), "numeric: digits only");
    click(osk, 327, 358); /* 0 */
    click(osk, 211, 358); /* where ',' would be: no key */
    click(osk, 443, 358); /* where '.' would be: no key */
    check(!strcmp(OSK_GetText(osk), "1230"), "numeric: no extra keys");
    click(osk, 584, 252); /* where Enter would be */
    check(OSK_GetStatus(osk) == OSK_STATUS_EDITING, "numeric: no Enter");
    OSK_Destroy(osk);

    cfg.layout = OSK_LAYOUT_NUMERIC_DOT;
    osk = OSK_Create(&cfg);
    type(osk, "1.2,3");
    check(!strcmp(OSK_GetText(osk), "1.23"), "numeric dot");
    click(osk, 443, 358);
    check(!strcmp(OSK_GetText(osk), "1.23."), "numeric dot key");
    OSK_Destroy(osk);

    /* configNumericWithSeparator: digits only, the separator is the text
       box's bars */
    cfg.layout = OSK_LAYOUT_NUMERIC_SEPARATOR;
    osk = OSK_Create(&cfg);
    type(osk, "1,2.3x");
    check(!strcmp(OSK_GetText(osk), "123"), "numeric separator");
    click(osk, 211, 358);
    click(osk, 443, 358);
    check(!strcmp(OSK_GetText(osk), "123"), "numeric separator: no extra keys");
    click(osk, 211, 199); /* 1 */
    check(!strcmp(OSK_GetText(osk), "1231"), "numeric separator: 1 key");
    OSK_Destroy(osk);

    /* OSK_NumericConfig */
    OSK_NumericConfig(&cfg, OSK_LAYOUT_QWERTY);
    check(cfg.layout == OSK_LAYOUT_NUMERIC, "numeric config: plain keypad");
    check(cfg.max_chars == OSK_NUMERIC_DEFAULT_CHARS, "numeric config: 16 digits");
    check(!cfg.dictionary && !cfg.dictionaries, "numeric config: no dictionary");
    OSK_NumericConfig(&cfg, OSK_LAYOUT_NUMERIC_BIGTEXT_DOT);
    check(cfg.layout == OSK_LAYOUT_NUMERIC_DOT, "numeric config: big text dot");
    cfg.max_chars = 4;
    osk = OSK_Create(&cfg);
    type(osk, "123456");
    check(!strcmp(OSK_GetText(osk), "1234"), "numeric config: max_chars");
    /* the big text box: a click on its left end puts the caret first */
    click(osk, 90, 111);
    type(osk, "9");
    check(!strcmp(OSK_GetText(osk), "1234"), "numeric config: full");
    OSK_SetText(osk, "56");
    click(osk, 90, 111);
    type(osk, "7");
    check(!strcmp(OSK_GetText(osk), "756"), "numeric config: big text box click");
    OSK_Destroy(osk);
}

void run_tests(void)
{
    osk_config cfg;
    osk_keyboard *osk;
    char buf[8];
    int i;

    /* --- text editing --- */
    default_config(&cfg);
    cfg.max_chars = 8;
    cfg.on_event = on_event;
    osk = OSK_Create(&cfg);
    check(osk != NULL, "create");

    type(osk, "Hello");
    check(!strcmp(OSK_GetText(osk), "Hello"), "type text");
    step(osk, OSK_BTN_BACKSPACE, 0);
    check(!strcmp(OSK_GetText(osk), "Hell"), "backspace");
    step(osk, OSK_BTN_CARET_HOME, 0);
    type(osk, "X");
    check(!strcmp(OSK_GetText(osk), "XHell"), "insert at caret");
    step(osk, OSK_BTN_DELETE, 0);
    check(!strcmp(OSK_GetText(osk), "Xell"), "delete");
    rejects = 0;
    type(osk, "ABCDEF");
    check(OSK_GetLength(osk) == 8 && rejects == 2, "max length");
    check(!strcmp(OSK_GetText(osk), "XABCDell"), "insert order");

    /* UTF-8 round trip and truncation */
    OSK_SetText(osk, "\xC3\xA9t\xC3\xA9");
    check(OSK_GetLength(osk) == 3, "utf8 decode");
    check(OSK_CopyText(osk, buf, 4) == 3 && !strcmp(buf, "\xC3\xA9t"), "copy truncates on char boundary");

    /* --- key navigation, shift, More page --- */
    OSK_SetText(osk, "");
    step(osk, OSK_BTN_SELECT, 0); /* default focus: 'q' */
    step(osk, OSK_BTN_RIGHT, 0);
    step(osk, OSK_BTN_SELECT, 0); /* 'w' */
    step(osk, OSK_BTN_SHIFT, 0);
    step(osk, OSK_BTN_SELECT, 0); /* 'W', shift released */
    step(osk, OSK_BTN_SELECT, 0); /* 'w' */
    check(!strcmp(OSK_GetText(osk), "qwWw"), "navigate + shift");
    step(osk, OSK_BTN_ALT, 0);    /* More opens the symbol window */
    step(osk, OSK_BTN_SELECT, 0); /* its first symbol, the window stays open */
    check(!strcmp(OSK_GetText(osk), "qwWw."), "more opens the symbol window");
    step(osk, OSK_BTN_ALT, 0); /* ...and closes it again */
    click(osk, 153, 260);
    check(!strcmp(OSK_GetText(osk), "qwWw.a"), "letters again after the window");

    /* a config that names no dictionary gets the console's, unless told not to */
    {
        osk_config bare;
        osk_keyboard *o;

        memset(&bare, 0, sizeof(bare));
        bare.max_chars = 8;
        o = OSK_Create(&bare);
        check(OSK_GetPrediction(o), "bare config: prediction on by default");
        OSK_Destroy(o);
        bare.flags = OSK_FLAG_NO_DICTIONARY;
        o = OSK_Create(&bare);
        check(!OSK_GetPrediction(o), "no dictionary flag");
        OSK_Destroy(o);
    }

    /* --- auto repeat: 1 press + repeats after the delay --- */
    OSK_SetText(osk, "abcdefgh");
    step(osk, OSK_BTN_BACKSPACE, 0);
    for (i = 0; i < 30 + 9 * 2; i++)
        step(osk, 0, OSK_BTN_BACKSPACE);
    check(OSK_GetLength(osk) == 4, "backspace repeat");

    /* A held on the space bar: the press, then every 9th frame from the 30th */
    OSK_SetText(osk, "");
    click(osk, 341, 330);
    for (i = 0; i < 45; i++) {
        osk_input in;
        memset(&in, 0, sizeof(in));
        in.pointer_valid = true;
        in.pointer_x = 341;
        in.pointer_y = 330;
        in.held = OSK_BTN_SELECT;
        OSK_Update(osk, &in);
    }
    check(OSK_GetLength(osk) == 3, "space repeat");

    /* --- pointer: the 'a' key is centered at design (153, 260) --- */
    OSK_SetText(osk, "");
    click(osk, 153, 260);
    check(!strcmp(OSK_GetText(osk), "a"), "pointer 4:3");

    /* pointer in the text box moves the caret: just after the 'a' */
    OSK_SetText(osk, "abc");
    click(osk, 51 + 17, 58);
    type(osk, "Z");
    check(!strcmp(OSK_GetText(osk), "aZbc"), "pointer caret");

    /* Caps applies to letters only, Shift to everything */
    OSK_SetText(osk, "");
    click(osk, 88, 260);  /* Caps */
    click(osk, 153, 260); /* 'A' */
    click(osk, 67, 190);  /* '1' */
    click(osk, 93, 295);  /* Shift */
    click(osk, 153, 260); /* Shift released Caps: 'A' */
    click(osk, 153, 260); /* Shift was for one character: 'a' */
    check(!strcmp(OSK_GetText(osk), "A1Aa"), "caps");

    /* a held Shift button lasts until it is let go */
    OSK_SetText(osk, "");
    step(osk, OSK_BTN_SHIFT, OSK_BTN_SHIFT);
    for (i = 0; i < 2; i++) {
        osk_input in;
        memset(&in, 0, sizeof(in));
        in.pointer_valid = true;
        in.pointer_x = 153;
        in.pointer_y = 260;
        in.down = OSK_BTN_SELECT;
        in.held = OSK_BTN_SHIFT;
        OSK_Update(osk, &in);
    }
    step(osk, 0, 0);
    click(osk, 153, 260);
    check(!strcmp(OSK_GetText(osk), "AAa"), "held shift");

    /* --- confirm --- */
    check(step(osk, OSK_BTN_CONFIRM, 0) == OSK_STATUS_DONE, "confirm");
    OSK_Destroy(osk);

    /* --- widescreen pointer mapping --- */
    cfg.flags = OSK_FLAG_WIDESCREEN;
    osk = OSK_Create(&cfg);
    {
        /* the keys spread about the center by 4/3, then the 640 wide design area sits centered */
        float sx = (320 + (153 - 320) * 4.0f / 3.0f + (640 * 4.0f / 3.0f - 640) / 2) * 640 / (640 * 4.0f / 3.0f);
        point(osk, sx, 260, 0);
        point(osk, sx, 260, OSK_BTN_SELECT);
    }
    check(!strcmp(OSK_GetText(osk), "a"), "pointer 16:9");
    {
        /* Quit keeps its 172 wide hit box about its spread center, x = 60 */
        float sy = 425, k = 640 / (640 * 4.0f / 3.0f), ox = (640 * 4.0f / 3.0f - 640) / 2;
        point(osk, (160 + ox) * k, sy, 0);
        check(point(osk, (160 + ox) * k, sy, OSK_BTN_SELECT) != OSK_STATUS_CANCELLED, "no wide quit 16:9");
        point(osk, (140 + ox) * k, sy, 0);
        check(point(osk, (140 + ox) * k, sy, OSK_BTN_SELECT) == OSK_STATUS_CANCELLED, "quit 16:9");
    }
    OSK_Destroy(osk);

    cfg.flags = OSK_FLAG_WIDESCREEN;
    osk = OSK_Create(&cfg);
    check(step(osk, OSK_BTN_CANCEL, 0) == OSK_STATUS_CANCELLED, "cancel");
    OSK_Destroy(osk);

    /* --- Enter, line breaks, Quit --- */
    default_config(&cfg);
    osk = OSK_Create(&cfg);
    OSK_SetText(osk, "a\nb");
    check(!strcmp(OSK_GetText(osk), "a b"), "no line breaks by default");
    check(click(osk, 545, 225) == OSK_STATUS_DONE, "enter confirms");
    OSK_Destroy(osk);

    cfg.flags = OSK_FLAG_MULTILINE;
    osk = OSK_Create(&cfg);
    type(osk, "ab\ncd");
    click(osk, 545, 225);
    check(!strcmp(OSK_GetText(osk), "ab\ncd\n"), "multiline enter");
    check(click(osk, 125, 425) == OSK_STATUS_CANCELLED, "quit button");
    OSK_Destroy(osk);

    cfg.flags = OSK_FLAG_NO_ENTER;
    osk = OSK_Create(&cfg);
    check(click(osk, 545, 225) == OSK_STATUS_EDITING && OSK_GetLength(osk) == 0, "no enter key");
    check(click(osk, 518, 425) == OSK_STATUS_DONE, "ok button");
    OSK_Destroy(osk);

    /* --- layout tabs --- */
    default_config(&cfg);
    osk = OSK_Create(&cfg);
    click(osk, 352, 424); /* cellphone tab */
    click(osk, 40, 358);  /* 123 */
    click(osk, 327, 252); /* '5' */
    click(osk, 287, 424); /* letters tab */
    click(osk, 153, 260); /* 'a' */
    check(!strcmp(OSK_GetText(osk), "5a"), "layout tabs");
    OSK_Destroy(osk);

    phone_tests();
    t9_tests();

    cfg.flags = OSK_FLAG_LOCK_LAYOUT;
    osk = OSK_Create(&cfg);
    click(osk, 352, 424); /* no tab here */
    click(osk, 146, 358); /* numpad '-', nothing on the letter page */
    check(OSK_GetLength(osk) == 0, "locked layout");
    OSK_Destroy(osk);

    /* --- German and French tables --- */
    cfg.flags = 0;
    cfg.layout = OSK_LAYOUT_QWERTZ;
    osk = OSK_Create(&cfg);
    click(osk, 67, 330);  /* extra key left of the space bar */
    click(osk, 303, 225); /* 'z' */
    check(!strcmp(OSK_GetText(osk), "[z"), "qwertz");
    OSK_Destroy(osk);

    /* UK, Italian, Spanish, Dutch: the key left of Enter's row end and the
       first extra key of the bottom row */
    {
        static const struct {
            osk_layout l;
            const char *want;
        } extra[] = {
            {OSK_LAYOUT_QWERTY_UK, ";\xC2\xA3"}, /* ';', Shift+'3' */
            {OSK_LAYOUT_QWERTY_IT, "+\xC2\xA3"},
            {OSK_LAYOUT_QWERTY_ES, "\xC3\xB1$"}, /* n tilde, Shift+'3' */
            {OSK_LAYOUT_QWERTY_NL, ":#"},
        };
        unsigned k;
        bool ok = true;

        for (k = 0; k < 4; k++) {
            cfg.layout = extra[k].l;
            osk = OSK_Create(&cfg);
            click(osk, 540, 260); /* last key of row 2 */
            click(osk, 93, 295);  /* Shift */
            click(osk, 153, 190); /* '3' */
            if (strcmp(OSK_GetText(osk), extra[k].want)) ok = false;
            OSK_Destroy(osk);
        }
        check(ok, "uk, it, es, nl layouts");
    }

    cfg.layout = OSK_LAYOUT_AZERTY;
    osk = OSK_Create(&cfg);
    click(osk, 67, 190); /* '&' */
    click(osk, 88, 260); /* Caps */
    click(osk, 67, 190); /* '1' */
    click(osk, 67, 330); /* OE ligature */
    check(!strcmp(OSK_GetText(osk), "&1\xC5\x92"), "azerty");
    OSK_Destroy(osk);

    /* --- numpad, filter, REQUIRE_TEXT, NO_CANCEL --- */
    default_config(&cfg);
    cfg.layout = OSK_LAYOUT_NUMPAD;
    cfg.filter = digits_only;
    cfg.flags = OSK_FLAG_REQUIRE_TEXT | OSK_FLAG_NO_CANCEL;
    cfg.on_event = on_event;
    osk = OSK_Create(&cfg);
    rejects = 0;
    check(step(osk, OSK_BTN_CONFIRM, 0) == OSK_STATUS_EDITING && rejects == 1, "require text");
    check(step(osk, OSK_BTN_CANCEL, 0) == OSK_STATUS_EDITING, "no cancel");
    type(osk, "12a3");
    check(!strcmp(OSK_GetText(osk), "123"), "filter");
    step(osk, OSK_BTN_SELECT, 0); /* default focus '1' */
    check(!strcmp(OSK_GetText(osk), "1231"), "numpad key");
    check(step(osk, OSK_BTN_CONFIRM, 0) == OSK_STATUS_DONE, "numpad confirm");
    OSK_Resume(osk);
    check(OSK_GetStatus(osk) == OSK_STATUS_EDITING, "resume");
    OSK_Destroy(osk);

    /* --- font coverage --- */
    check(OSK_CanDisplay('A') && OSK_CanDisplay(0xE9) && OSK_CanDisplay(0xC0) && OSK_CanDisplay(0x20AC) &&
              OSK_CanDisplay(0xA9) && OSK_CanDisplay(0x153) && !OSK_CanDisplay(0x3042) && !OSK_CanDisplay('\n'),
          "font coverage");

    prediction_tests();
    language_tests();
    language_select_tests();
    numeric_tests();
    sound_tests();
}
