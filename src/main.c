/* Bluffer Overflow: the game as every platform plays it. */
#ifndef _CMOC_VERSION_
#include <stdio.h>
#endif
#include <string.h>
#include "bluffer.h"

#define STRIP_ROW  20
#define TIMER_ROW  23
#define TIMER_COLS 36

#ifdef __C64__
#define POLL_SECS  3            /* its serial bus carries some 400 bytes a second */
#define TYPE_SECS  9
#define ASK_ROW    21           /* the line above is two rows high */
#else
#define ASK_ROW    20
#define POLL_SECS  2
#define TYPE_SECS  6            /* between polls while a lie is being typed */
#endif

#define SERVER_ROW 19

#if defined(_CMOC_VERSION_) || defined(__APPLE2__)
#define VALUE_COL  13           /* narrower columns */
#else
#define VALUE_COL  11
#endif
#define ADDRESS_LEN 26          /* of the server's address in the menu; all that fits on character screens */

static config cfg = { "", DEFAULT_SERVER };

PLACED char url[URL_SIZE];
static char *url_end;
static char *spare;             /* every reply arrives here */
static char *held;              /* the state g points into */
static const char *message;     /* to show before the next request */

static char room[5], token[7];
PLACED game g;
static uint8_t have_state;
PLACED char line[UI_COLS + 1];  /* to put a text together and show it; not during a request */

/* line = a b c; saves the Atari the size of sprintf */
static void join(const char *a, const char *b, const char *c)
{
    static uint8_t len;

    line[0] = 0;
    for (len = 0; len < 3; ++len) {
        strncat(line, a, UI_COLS - strlen(line));
        a = b;
        b = c;
    }
}

/* ---- requests ---- */

static void url_start(const char *path)
{
    strcpy(url, cfg.server);
    strcat(url, path);
    url_end = url + strlen(url);
}

static void url_param(char key, const char *value)
{
    static const char hex[] = "0123456789ABCDEF";
    char c;

    if (url_end > url + URL_SIZE - 8 - 3 * LIE_LEN)
        return;                 /* no request is that long */
    *url_end = '&';
    *++url_end = key;
    *++url_end = '=';
    ++url_end;
    while ((c = *value++) != 0) {
        if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
            c == '-' || c == '.') {
            *url_end++ = c;
        } else if (c == ' ') {
            *url_end++ = '+';
        } else {
            *url_end++ = '%';
            *url_end++ = hex[(uint8_t) c >> 4];
            *url_end++ = hex[c & 15];
        }
    }
    *url_end = 0;
}

#define REQ_OK      0
#define REQ_REFUSED 1           /* the server said no; message has why */
#define REQ_FAILED  2           /* no usable answer; message has why */

static const char not_bluffer[] = "THAT IS NOT A BLUFFER SERVER";

static uint8_t request(void)
{
    const char *err = net_get(url, spare, REPLY_SIZE);

    if (!err && !reply_complete(spare))
        err = not_bluffer;
    if (err) {
        message = err;
        return REQ_FAILED;
    }
    if (*spare == 'E') {
        split(spare + 1, &url_end, 1);
        message = url_end;
        return REQ_REFUSED;
    }
    return REQ_OK;
}

static void url_game(const char *path)
{
    url_start(path);
    url_param('r', room);
    url_param('t', token);
}

static uint8_t act(char kind, const char *arg)
{
    static char k[2];

    k[0] = kind;
    url_game("/a?");
    url_param('k', k);
    url_param('q', g.number);
    url_param('x', arg);
    return request();
}

static uint8_t act_index(char kind, uint8_t i)
{
    static char n[2];

    n[0] = '0' + i;
    return act(kind, n);
}

static uint8_t fetch_state(void)
{
    uint8_t res;
    char *t;

    url_game("/s?");
    if (have_state)
        url_param('v', g.version);
    res = request();
    if (res != REQ_OK)
        return res;
    switch (parse_state(spare, &g)) {     /* a bad reply leaves g alone */
    case PARSE_STATE:
        t = held;
        held = spare;
        spare = t;
        have_state = 2;
        break;
    case PARSE_UNCHANGED:
        break;
    default:
        message = not_bluffer;
        return REQ_FAILED;
    }
    return REQ_OK;
}

/* ---- drawing helpers ---- */

static uint8_t msg_row = 22;    /* under the title, on the screens that are full */

static void say(uint8_t style, const char *s)
{
    ui_fill(0, msg_row, UI_COLS, 1, ST_BACK);
    ui_center(msg_row, style | ST_SMALL, s);
}

static void complain(void)
{
    say(ST_BAD, message);
    ui_sound(SND_ERROR);
}

static void draw_question(void)
{
    ui_center(2, ST_BACK | ST_SMALL, g.category);
    ui_card(1, 3, 38, 6, ST_CARD);
    ui_paragraph(3, 3, 34, 6, ST_CARD, g.question);
}

static void title(uint8_t scene, const char *s)
{
    ui_clear(scene);
    ui_big(0, ST_TITLE, s);
}

static void title_number(uint8_t scene)
{
    join("QUESTION ", g.number, " OF ");
    strcat(line, g.total);
    title(scene, line);
}

static player_info *by_slot(uint8_t slot)
{
    uint8_t i;

    for (i = 0; i < g.players; ++i)
        if (g.player[i].slot == slot)
            return &g.player[i];
    return &g.player[0];
}

/* Everybody's faces, with a mark for who is ready */
static void draw_strip(void)
{
    uint8_t i, x;
    player_info *p;

    for (i = 0; i < g.players; ++i) {
        p = &g.player[i];
        x = (uint8_t) (5 + p->slot * 4);
        ui_face(x, STRIP_ROW, p->slot);
        ui_text(x, STRIP_ROW + 2, p->flags & PF_DONE ? ST_GOOD | ST_SMALL : ST_DIM | ST_SMALL,
                p->flags & PF_AWAY ? "ZZ" : p->flags & PF_DONE ? "OK" : "..");
    }
}

/* ---- the clock on the last row ---- */

static uint16_t secs, secs_total;
static uint16_t last_tick;
static uint8_t bar;             /* cells lit */

static void draw_timer(uint8_t all)
{
    uint8_t want, x;

    if (!secs_total)
        return;
    want = (uint8_t) ((secs * TIMER_COLS + secs_total - 1) / secs_total);
    if (want > TIMER_COLS)
        want = TIMER_COLS;
    if (all || want > bar) {
        ui_fill(2, TIMER_ROW, TIMER_COLS, 1, ST_INPUT);
        bar = 0;
    }
    x = want < 8 ? ST_BAD : ST_PICK;
    if (want > bar || (want < 8 && bar >= 8))
        ui_fill(2, TIMER_ROW, want, 1, x);
    if (want < bar)
        ui_fill((uint8_t) (2 + want), TIMER_ROW, (uint8_t) (bar - want), 1, ST_INPUT);
    bar = want;
}

/* 1 = a second has passed */
static uint8_t second_passed(void)
{
    if ((uint16_t) (ui_ticks() - last_tick) < ui_hz)
        return 0;
    last_tick += ui_hz;
    if ((uint16_t) (ui_ticks() - last_tick) >= ui_hz)
        last_tick = ui_ticks(); /* long away on the network */
    return 1;
}

/* ---- a line being typed ---- */

static char *ed_buf;
static uint8_t ed_x, ed_y, ed_max, ed_len, ed_style;

static void edit_draw(void)
{
    ui_edit(ed_x, ed_y, ed_max, ed_style, ed_buf);
}

static void edit_start(uint8_t x, uint8_t y, char *buf, uint8_t max, uint8_t style)
{
    ed_style = style;
    ed_x = x;
    ed_y = y;
    ed_buf = buf;
    ed_max = max;
    ed_len = (uint8_t) strlen(buf);
    edit_draw();
}

static void edit_key(uint8_t key)
{
    if (key == K_BACK) {
        if (!ed_len)
            return;
        ed_buf[--ed_len] = 0;
    } else if (key >= ' ' && key < 127 && key != '|' && ed_len < ed_max) {
        ed_buf[ed_len] = (char) key;
        ed_buf[++ed_len] = 0;
    } else {
        return;
    }
    edit_draw();
}

static uint8_t upper(uint8_t key)
{
    return key >= 'a' && key <= 'z' ? (uint8_t) (key - 32) : key;
}

static uint8_t wait_key(void)
{
    uint8_t key;

    while ((key = ui_key()) == 0)
        ui_idle();
    return key;
}

/* A line on its own card; 0 = given up. Keeps the old one in url. */
static uint8_t ask(uint8_t y, const char *label, char *buf, uint8_t max, uint8_t caps)
{
    uint8_t key, x;

    strcpy(url, buf);
    x = (uint8_t) ((UI_COLS - max - 1) / 2);
    if (max + 1 > UI_COLS - 2) {
        x = 0;
        max = UI_COLS - 1;
    }
    ui_fill(0, y, UI_COLS, (uint8_t) (UI_ROWS - y), ST_BACK);
    ui_center(y, ST_BACK | ST_HALF, label);
    edit_start(x, (uint8_t) (y + 2), buf, max, ST_INPUT | ST_TALL);
    while ((key = wait_key()) != K_ENTER) {
        if (key == K_ESC) {
            strcpy(buf, url);
            return 0;
        }
        edit_key(caps ? upper(key) : key);
    }
    return ed_len != 0;
}

/* ---- the game's screens ---- */

static uint8_t sel;             /* the line chosen */
PLACED char lie[LIE_LEN + 1];
static uint8_t can_type;        /* this player is writing now */

#define watching (g.me == MAX_PLAYERS)
static const char watcher_keys[] = "WATCHING    " NAME_ESC " LEAVE";

static uint8_t my_state(void)
{
    return watching ? 0 : by_slot(g.me)->flags;
}

static void draw_lobby_players(void)
{
    uint8_t i, x, y;
    player_info *p;

    ui_fill(0, 4, UI_COLS, 12, ST_BACK);
    for (i = 0; i < MAX_PLAYERS; ++i) {
        x = i & 1 ? 21 : 2;
        y = (uint8_t) (4 + (i >> 1) * 3);
        if (i >= g.players) {
            ui_text(x, y, ST_DIM | ST_HALF | ST_SMALL, "-- OPEN SEAT --");
            continue;
        }
        p = &g.player[i];
        ui_face(x, y, p->slot);
        ui_text((uint8_t) (x + 3), y, ST_BACK, p->name);
        ui_text((uint8_t) (x + 3), (uint8_t) (y + 1), ST_DIM | ST_SMALL,
                p->slot == g.me ? "THIS IS YOU" : p->flags & PF_HOST ? "HOST" : p->flags & PF_BOT ? "BOT" : "PLAYER");
    }
}

static void draw_lobby_keys(void)
{
    ui_card(1, 17, 38, 5, ST_CARD);
    if (my_state() & PF_HOST) {
        ui_center(18, ST_CARD | ST_TALL, "S  START THE GAME");
    } else {
        ui_center(18, ST_CARD | ST_TALL, "WAITING FOR THE HOST TO START");
    }
    ui_center(20, ST_CARD, watching ? watcher_keys : "B ADD BOT    K KICK BOT    " NAME_ESC " LEAVE");
}

static void draw_lobby(void)
{
    join("GAME ", g.code, "");
    title(SC_MENU, line);
    ui_center(2, ST_BACK, "OTHERS CAN JOIN WITH THIS CODE");
    draw_lobby_players();
    draw_lobby_keys();
}

static void draw_topic(uint8_t i)
{
    uint8_t y = (uint8_t) (5 + i * 4);

    ui_fill(5, y, 30, 3, i == sel ? ST_PICK : ST_CARD);
    line[0] = (char) ('1' + i);
    line[1] = ' ';
    strcpy(line + 2, g.option[i].text);
    ui_text(7, (uint8_t) (y + 1), (uint8_t) ((i == sel ? ST_PICK : ST_CARD) | ST_TALL | ST_WORDS), line);
}

static void draw_pick(void)
{
    uint8_t i;
    player_info *p = &g.player[0];

    if (my_state() & PF_PICKER) {
        title(SC_PICK, "PICK A TOPIC");
        ui_center(3, ST_BACK, "WHAT DO YOU KNOW NOTHING ABOUT?");
        for (i = 0; i < g.options; ++i) {
            ui_card(5, (uint8_t) (5 + i * 4), 30, 3, ST_CARD);
            draw_topic(i);
        }
        return;
    }
    for (i = 0; i < g.players; ++i)
        if (g.player[i].flags & PF_PICKER)
            p = &g.player[i];
    title(SC_PICK, "NEXT TOPIC");
    ui_face(8, 5, p->slot);
    ui_text(12, 5, ST_BACK, p->name);
    ui_text(12, 6, ST_DIM | ST_SMALL, "IS CHOOSING FROM");
    ui_card(6, 9, 28, 9, ST_CARD);
    for (i = 0; i < g.options; ++i)
        ui_center((uint8_t) (10 + i * 2), ST_CARD | ST_TALL | ST_WORDS, g.option[i].text);
}

static void draw_waiting(const char *label)
{
    ui_fill(0, 10, UI_COLS, 10, ST_BACK);
    ui_center(10, ST_BACK | ST_HALF, label);
    ui_card(4, 12, 32, 3, ST_GOOD);
    ui_center(13, ST_GOOD | ST_TALL | ST_WORDS, g.answer);
    ui_center(17, ST_DIM, "WAITING FOR THE OTHERS");
}

static void draw_write(void)
{
    title_number(SC_WRITE);
    draw_question();
    if (my_state() & PF_DONE) {
        draw_waiting("YOUR LIE");
        return;
    }
    if (watching) {
        ui_center(13, ST_BACK, "EVERYBODY IS MAKING UP A LIE");
        return;
    }
    join("TRUTH ", g.truth, "   EVERY FOOL ");
    strcat(line, g.fool);
    ui_center(10, ST_DIM, line);
    ui_center(11, ST_BACK | ST_HALF, "TYPE A LIE THEY WILL BELIEVE");
    ui_fill(4, 13, 32, 3, ST_INPUT);
    edit_start(5, 14, lie, LIE_LEN, ST_INPUT | ST_TALL | ST_WORDS);
    ui_center(17, ST_DIM, "RETURN SENDS IT   " NAME_TAB ": LIE FOR ME");
}

static void draw_option(uint8_t i)
{
    uint8_t style = i == sel ? ST_PICK : g.option[i].mine ? ST_DIM : ST_CARD;
    uint8_t y = i, fill = ST_SMALL;

    if (g.options <= 5) {
        y = (uint8_t) (i * 2);
        style |= fill = ST_TALL;
    } else if (g.options == 6) {
        y = (uint8_t) (i * 3 / 2);      /* a row and a half each */
        style |= i & 1 ? ST_HALF : 0;
        fill = ST_TALL | ST_SMALL;
    } else {
        style |= ST_SMALL;
    }
    y += 10;
    ui_fill(3, y, 34, 1, style | fill);
    line[0] = (char) ('1' + i);
    line[1] = ' ';
    strcpy(line + 2, g.option[i].text);
    ui_text(4, y, style | ST_WORDS, line);
    if (g.option[i].mine)
        ui_text(32, y, style, "YOU");
}

static void draw_vote(void)
{
    uint8_t i;

    title(SC_VOTE, "FIND THE TRUTH");
    draw_question();
    if (my_state() & PF_DONE) {
        draw_waiting("YOU BELIEVE");
        return;
    }
    for (i = 0; i < g.options; ++i)
        draw_option(i);
}

static uint8_t draw_people(uint8_t y, const char *slots)
{
    uint8_t col = 0;
    player_info *p;

    for (; *slots; ++slots) {
        p = by_slot((uint8_t) (*slots - '0'));
        ui_face((uint8_t) (1 + col * 13), y, p->slot);
        ui_text((uint8_t) (4 + col * 13), y, ST_BACK | ST_HALF, p->name);
        if (++col == 3) {
            col = 0;
            y += 2;
        }
    }
    return col ? (uint8_t) (y + 2) : y;
}

static void draw_reveal(void)
{
    uint8_t truth = g.kind == 'T';
    uint8_t style = truth ? ST_GOOD : ST_BAD;
    uint8_t y;

    title(SC_REVEAL, truth ? "THE TRUTH IS..." : "SOMEBODY BELIEVED...");
    draw_question();
    if (strlen(g.text) <= 18) {
        ui_big(10, style, g.text);
    } else {
        ui_fill(0, 10, UI_COLS, 2, style);
        ui_center(10, style | ST_TALL | ST_HALF, g.text);
    }
    y = strlen(g.pickers) > 6 ? 12 : 13;
    if (!truth) {
        if (*g.authors) {
            join("+", g.points, " FOR THIS LIE BY");
            ui_center(y, ST_BACK, line);
            y = (uint8_t) (draw_people((uint8_t) (y + 1), g.authors) + y - 12);
        } else {
            ui_center(y, ST_BACK, "A LIE FROM THE HOUSE");
            y += 2;
        }
        ui_center(y, ST_BACK, "IT FOOLED");
    } else if (*g.pickers) {
        join("+", g.points, " FOR KNOWING BETTER");
        ui_center(y, ST_BACK, line);
    } else {
        ui_center(y, ST_BACK, "AND NOBODY BELIEVED IT!");
    }
    draw_people((uint8_t) (y + 1), g.pickers);
    ui_sound(truth ? SND_TRUTH : SND_LIE);
}

static void draw_scores(void)
{
    uint8_t i, y;
    player_info *p;

    if (g.phase == 'F') {
        join(g.player[0].name, " WINS!", "");
        title(SC_SCORES, line);
    } else {
        title(SC_SCORES, g.phase == 'H' ? "HIGH SCORES" : "SCORES");
    }
    for (i = 0; i < g.players; ++i) {
        p = &g.player[i];
        y = (uint8_t) (4 + i * (g.players <= 5 ? 3 : 2));
        ui_face(4, y, p->slot);
        ui_text(8, y, p->slot == g.me ? ST_PICK | ST_HALF | ST_TALL : ST_BACK | ST_HALF | ST_TALL, p->name);
        ui_right(26, y, ST_BACK | ST_HALF | ST_TALL, p->score);
        if (*p->delta != '0') {
            join("+", p->delta, "");
            ui_text(29, y, ST_GOOD | ST_HALF | ST_TALL, line);
        }
    }
    if (g.phase == 'F')
        ui_center(22, ST_BACK, watching ? watcher_keys : "P PLAY AGAIN   " NAME_ESC " LEAVE");
}

static void draw_all(void)
{
    switch (g.phase) {
    case 'L': draw_lobby(); break;
    case 'C': draw_pick(); break;
    case 'W': draw_write(); break;
    case 'V': draw_vote(); break;
    case 'R': draw_reveal(); break;
    default:  draw_scores(); break;
    }
    msg_row = 22;
    if (g.phase == 'W' || g.phase == 'V') {
        msg_row = 2;
        draw_strip();
    }
    draw_timer(1);
}

/* Up, down and digits; 1 = this one it is */
static uint8_t choose(uint8_t key, uint8_t count, void (*draw)(uint8_t))
{
    uint8_t old = sel;

    if (key == K_ENTER)
        return 1;
#ifdef __APPLE2__
    if (key == K_BACK)          /* a II+ has only left and right */
        key = K_UP;
#endif
#ifdef __ATARI__
    if (key == '-')             /* its arrow keys, without Control */
        key = K_UP;
    if (key == '=')
        key = K_DOWN;
#endif
    if (key == K_UP)
        sel = sel ? (uint8_t) (sel - 1) : (uint8_t) (count - 1);
    else if (key == K_DOWN)
        sel = sel + 1 < count ? (uint8_t) (sel + 1) : 0;
    else if (key >= '1' && key < '1' + count)
        sel = (uint8_t) (key - '1');
    if (sel != old) {
        draw(old);
        draw(sel);
    }
    return 0;
}

static uint8_t confirm_leave(void)
{
    uint8_t key;

    say(ST_BAD, "LEAVE THIS GAME? Y/N");
    key = upper(wait_key());
    say(ST_BACK, "");
    return key == 'Y';
}

#define PLAY_ON   0
#define PLAY_POLL 1             /* something was sent: look again at once */
#define PLAY_QUIT 2

static uint8_t sent(uint8_t res)
{
    if (res == REQ_OK) {
        ui_sound(SND_OK);
        return PLAY_POLL;
    }
    complain();
    return PLAY_ON;
}

static uint8_t play_key(uint8_t key)
{
    if (key == K_ESC) {
        if (!confirm_leave())
            return PLAY_ON;
        if (!watching)
            act('Q', "");
        return PLAY_QUIT;
    }
    if (watching)
        return PLAY_ON;
    if (can_type) {
        if (key == K_ENTER) {
            if (!ed_len)
                return PLAY_ON;
            say(ST_BACK, "SENDING...");
            return sent(act('L', lie));
        }
        if (key == K_TAB) {
            say(ST_BACK, "THINKING...");
            if (act('H', "") != REQ_OK) {
                complain();
                return PLAY_ON;
            }
            split(spare + 1, &url_end, 1);
            strncpy(lie, url_end, LIE_LEN);
            edit_start(ed_x, ed_y, lie, LIE_LEN, ed_style);
            say(ST_BACK, "A STOCK LIE EARNS HALF POINTS");
            return PLAY_ON;
        }
        edit_key(upper(key));
        return PLAY_ON;
    }
    key = upper(key);
    switch (g.phase) {
    case 'L':
        if (key == 'S' || key == 'B' || key == 'K')
            return sent(act((char) key, ""));
        break;
    case 'C':
        if ((my_state() & PF_PICKER) && choose(key, g.options, draw_topic))
            return sent(act_index('C', sel));
        break;
    case 'V':
        if (!(my_state() & PF_DONE) && choose(key, g.options, draw_option))
            return sent(act_index('V', sel));
        break;
    case 'F':
        if (key == 'P')
            return sent(act('P', ""));
        break;
    }
    return PLAY_ON;
}

/* A new state: draw all of it, or only what others can have changed */
static void show_state(void)
{
    static char phase;
    static uint8_t number_seen;
    static uint8_t my_flags;
    uint8_t new_phase, mine, question;

    mine = my_state();
    question = (uint8_t) number(g.number);
    new_phase = have_state == 2 && (phase != g.phase || number_seen != question || g.phase == 'R');
    have_state = 1;
    secs = g.secs;
    if (new_phase) {
        lie[0] = 0;
        sel = watching ? 255 : 0;       /* nothing is chosen for them */
        secs_total = secs;
        if (g.phase == 'V' && !watching)
            while (sel + 1 < g.options && g.option[sel].mine)
                ++sel;
        phase = g.phase;
        number_seen = question;
    }
    can_type = g.phase == 'W' && !watching && !(mine & PF_DONE);
    if (new_phase || mine != my_flags) {
        my_flags = mine;
        draw_all();
        if (new_phase && g.phase != 'R')
            ui_sound(SND_PHASE);
        return;
    }
    if (g.phase == 'L')
        draw_lobby_players();
    else if (g.phase == 'W' || g.phase == 'V')
        draw_strip();
    draw_timer(0);
}

static void play(void)
{
    uint8_t wait = 0, quiet = 0, failures = 0, res, key;
    uint8_t was;

    have_state = 0;
    g.number = "0";
    secs_total = 0;
    ui_clear(SC_MENU);
    ui_center(11, ST_BACK, "JOINING...");
    last_tick = ui_ticks();
    for (;;) {
        if (!wait && !(can_type && have_state && quiet < 2 && secs > 1)) {
            res = fetch_state();
            if (res == REQ_REFUSED) {
                complain();     /* the game is over for this machine */
                wait_key();
                break;
            }
            if (res == REQ_FAILED) {
                if (++failures > 1)
                    complain();
                if (failures > 9) {
                    wait_key();
                    break;
                }
            } else {
                if (failures > 1)
                    say(ST_BACK, "");
                failures = 0;
                was = have_state;
                if (was == 2)
                    show_state();
                else
                    secs = g.secs;
            }
            wait = can_type ? TYPE_SECS : POLL_SECS;
            if (secs && secs < wait)
                wait = (uint8_t) secs;
        }
        key = ui_key();
        if (key && have_state) {
            quiet = 0;
            res = play_key(key);
            if (res == PLAY_QUIT)
                break;
            if (res == PLAY_POLL) {
                can_type = 0;
                wait = 0;
            }
            continue;
        }
        if (second_passed()) {
            if (wait)
                --wait;
            if (quiet < 255)
                ++quiet;
            if (secs)
                --secs;
            if (have_state)
                draw_timer(0);
        }
        ui_idle();
    }
    can_type = 0;
    msg_row = 22;
}

/* ---- finding a game ---- */

static const char calling[] = "CALLING THE SERVER...";
static const char no_games[] = "NO GAMES HERE YET";
static uint8_t rooms;
static uint8_t watch;           /* the list has the games to watch */
static uint8_t tops;            /* lines above the list */
PLACED char *room_field[MAX_PLAYERS][4];

static void draw_room(uint8_t i)
{
    uint8_t style = i == sel ? ST_PICK : ST_CARD;
    uint8_t y;
    char **f;

    if (i < tops) {
        y = (uint8_t) (4 + i * 2);
        ui_fill(3, y, 34, 1, style | ST_TALL);
        ui_text(5, y, style | ST_TALL, watch ? "WATCH WITH A CODE" : i == 0 ? "START A NEW GAME" :
                i == 1 ? "JOIN WITH A CODE" : "WATCH A GAME");
        return;
    }
    i -= tops;
    y = (uint8_t) (10 + i);
    f = room_field[i];
    ui_fill(3, y, 34, 1, style);
    join(f[0], "  ", f[3]);
    ui_text(5, y, style | ST_SMALL, line);
    join(f[1], " OF ", f[2]);
    ui_text(28, y, style | ST_SMALL, line);
}

static uint8_t list_rooms(void)
{
    char *s;
    uint8_t res;

    url_start(watch ? "/l?w=1" : "/l");
    res = request();
    rooms = 0;
    if (res != REQ_OK)
        return res;
    s = spare;
    while (*s == 'L' && rooms < MAX_PLAYERS)
        s = split(s + 1, room_field[rooms++], 4);
    return REQ_OK;
}

static uint8_t take_seat(void)
{
    static char *f[3];

    if (request() != REQ_OK || *spare != 'J')
        return 0;
    split(spare + 1, f, 3);
    strncpy(room, f[0], 4);
    strncpy(token, f[1], 6);
    return 1;
}

static void find_game(void)
{
    uint8_t key, i;

    watch = 0;
restart:
    tops = watch ? 1 : 3;
    title(SC_MENU, watch ? "WATCH A GAME" : "FIND A GAME");
    ui_center(11, ST_BACK, calling);
    if (list_rooms() != REQ_OK) {
        ui_fill(0, 11, UI_COLS, 1, ST_BACK);
        ui_card(1, 9, 38, 5, ST_BAD);
        ui_center(10, ST_BAD, message);
        ui_center(12, ST_BAD, cfg.server);
        ui_sound(SND_ERROR);
        ui_center(16, ST_BACK, "RETURN TRIES AGAIN   " NAME_ESC " GOES BACK");
        while ((key = wait_key()) != K_ENTER)
            if (key == K_ESC)
                return;
        goto restart;
    }
    if (sel >= rooms + tops)
        sel = 0;
    ui_fill(0, 11, UI_COLS, 1, ST_BACK);
    for (i = 0; i < rooms + tops; ++i)
        draw_room(i);
    if (!rooms)
        ui_center(11, ST_DIM, no_games);
    ui_center(18, ST_BACK, "R LOOKS AGAIN   " NAME_ESC " GOES BACK");
    for (;;) {
        key = upper(wait_key());
        if (key == K_ESC) {
            if (!watch)
                return;
            watch = 0;
            goto restart;
        }
        if (key == 'R')
            goto restart;
        if (!choose(key, (uint8_t) (rooms + tops), draw_room))
            continue;
        if (!watch && sel == 2) {
            watch = 1;
            sel = 0;
            goto restart;
        }
        if (!watch && sel == 0) {
            url_start("/n?");
        } else {
            if (sel < tops) {
                room[0] = 0;
                if (!ask(19, "THE CODE OF THE GAME", room, 4, 1)) {
                    ui_fill(0, 19, UI_COLS, UI_ROWS - 19, ST_BACK);
                    continue;
                }
                ui_fill(0, 19, UI_COLS, UI_ROWS - 19, ST_BACK);
            } else {
                strncpy(room, room_field[sel - tops][0], 4);
            }
            if (watch) {
                strcpy(token, "W");     /* no seat needed */
                play();
                return;
            }
            url_start("/j?");
            url_param('r', room);
        }
        url_param('n', cfg.name);
        say(ST_BACK, "TAKING A SEAT...");
        if (take_seat()) {
            play();
            return;
        }
        complain();
        rooms = 0;              /* its fields were in that reply */
        wait_key();
        goto restart;
    }
}

/* ---- the title screen ---- */

static void draw_menu_line(uint8_t i)
{
    uint8_t style = (uint8_t) ((i == sel ? ST_PICK : ST_CARD) | ST_TALL);
    uint8_t y = (uint8_t) (15 + i * 2);

    ui_fill(3, y, 34, 1, style);
    switch (i) {
    case 0:
        ui_text(4, y, style, "PLAY");
        break;
    case 1:
        ui_text(4, y, style, "NAME");
        ui_text(VALUE_COL, y, style, cfg.name);
        break;
    case 2:
        ui_text(4, y, style, "SERVER");
        strncpy(line, strncmp(cfg.server, "http://", 7) ? cfg.server : cfg.server + 7, ADDRESS_LEN);
        line[ADDRESS_LEN] = 0;
#ifdef _CMOC_VERSION_
        style &= (uint8_t) ~ST_TALL;    /* in smaller letters it fits */
#endif
        ui_text(VALUE_COL, y, style, line);
        break;
    default:
        ui_text(4, y, style, "QUIT");
        break;
    }
}

static uint8_t ask_name(void)
{
    if (!ask(ASK_ROW, "YOUR NAME", cfg.name, NAME_LEN, 1))
        return 0;
    cfg_save(&cfg);
    return 1;
}

/* http:// goes without saying; a slash at the end would double */
static void set_server(const char *s)
{
    uint8_t len;

    cfg.server[0] = 0;
    if (!strstr(s, "://"))
        strcpy(cfg.server, "http://");
    strncat(cfg.server, s, SERVER_LEN - strlen(cfg.server));
    len = (uint8_t) strlen(cfg.server);
    while (len && cfg.server[len - 1] == '/')
        cfg.server[--len] = 0;
}

static void ask_server(void)
{
    char *s = url + SERVER_LEN + 1;     /* behind what ask() keeps */

    strcpy(s, cfg.server);
    if (ask(ASK_ROW, "THE GAME SERVER", s, SERVER_LEN - 1, 0)) {
        set_server(s);
        cfg_save(&cfg);
    }
}

/* The server sends them as if they were a game's. */
static void high_scores(void)
{
    ui_clear(SC_SCORES);
    ui_center(11, ST_BACK, calling);
    url_start("/t?");
    url_param('n', cfg.name);
    if (request() != REQ_OK) {
        complain();
    } else {
        parse_state(spare, &g);
        draw_scores();
        if (!g.players)
            ui_center(11, ST_BACK, no_games);
    }
    wait_key();
}

static void menu(void)
{
    uint8_t i;

    for (;;) {
        ui_logo();
        sel = 0;
        for (i = 0; i < 4; ++i)
            draw_menu_line(i);
        join("V" VERSION " ", net_firmware, "    H HIGH SCORES");
        ui_center(TIMER_ROW, ST_DIM, line);
        do
            i = upper(wait_key());
        while (i != 'Q' && i != 'H' && !choose(i, 4, draw_menu_line));
        if (i == 'H') {
            high_scores();
            continue;
        }
        if (i == 'Q' || sel == 3)
            return;
        if (sel == 1) {
            ask_name();
        } else if (sel == 2) {
            ask_server();
        } else if (cfg.name[0] || ask_name()) {
            sel = 0;
            find_game();
        }
    }
}

#ifdef _CMOC_VERSION_           /* no command line; and a reset when it ends */
int main(void)
{
    cfg_load(&cfg);
    ui_open(0, 0);
#else
int main(int argc, char **argv)
{
    const char *err;
    int i;

    cfg_load(&cfg);
    for (i = 1; i < argc; ++i)
        if (argv[i][0] != '/' && argv[i][0] != '-')
            set_server(argv[i]);
    err = ui_open(argc, argv);
    if (err) {
        puts(err);
        return 20;
    }
#endif
    spare = ui_memory();
    held = spare + REPLY_SIZE;
    menu();
    net_close();
    ui_close();
    return 0;
}
