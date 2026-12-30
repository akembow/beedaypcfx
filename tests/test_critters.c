/* tests/test_critters.c - white-box host test for the v3 critters.
 *
 * Drives the real game modules with scripted buttons plus direct state writes
 * to place the bee next to each critter. Build & run: python tools/build.py test
 */
#include <stdio.h>
#include <string.h>

#include "game_internal.h"

uint32_t p8_time_ms(void) { return 0; }
void p8s_plat_init(void) { }
void p8s_plat_voice(int ch, int on, int freq, int vol5, int wave)
{
    (void)ch; (void)on; (void)freq; (void)vol5; (void)wave;
}

static int checks, fails;

#define CHECK(cond, msg) do { \
    checks++; \
    if (cond) { printf("ok   %s\n", msg); } \
    else { printf("FAIL %s  (line %d)\n", msg, __LINE__); fails++; } \
} while (0)

static void step(void)
{
    game_update();
    game_draw();
}

static void tick(uint32_t mask, int frames)
{
    game_set_buttons(mask);
    while (frames-- > 0) step();
}

static void start_play(void)
{
    tick(0, 3);
    game_set_buttons(P8_BTN_X);
    step();
    tick(0, 2);
}

/* Finish the current level through the (opened) exit and advance twice. */
static void clear_level(void)
{
    tick(0, 2);
    exit_open = 1;
    p.x = p8_int(exit_tx * 8 + 4);
    p.y = p8_int(112);
    p.dx = 0; p.dy = 0; p.xr = 0; p.yr = 0; p.stun = 0;
    tick(0, 1);
    tick(0, 2);
    game_set_buttons(P8_BTN_X); step();
    tick(0, 2);
    game_set_buttons(P8_BTN_X); step();
    tick(0, 2);
}

static void park(void)   /* put the bee somewhere quiet on the ground */
{
    p.x = p8_int(100);
    p.y = p8_int(112);
    p.dx = 0; p.dy = 0; p.xr = 0; p.yr = 0;
    p.kx = 0; p.stun = 0; p.nectar = 0; p.nsrc = -1;
}

static int new_follower_slot(int *new_count)
{
    int i;
    for (i = 0; i < MAX_FOLLOWERS; i++)
        if (i >= nfollowers || followers[i].dead) break;
    if (i >= MAX_FOLLOWERS) return -1;
    memset(&followers[i], 0, sizeof(Follower));
    followers[i].src = -1;
    followers[i].col = -1;
    if (i >= nfollowers) nfollowers = i + 1;
    *new_count = 1;
    return i;
}

static int carried_alive(void)
{
    int i, n = 0;
    for (i = 0; i < nfollowers; i++)
        if (!followers[i].dead && !followers[i].loose) n++;
    return n;
}

static void fresh(void)
{
    p8_init();
    p8_srand(0x0bee0001u);
    game_init(1);
    start_play();
}

int main(void)
{
    GameDebug d;
    int i, fi;

    /* ================= enemies ================= */
    fresh();
    game_debug(&d);
    CHECK(d.nenemies == 4, "day 1 starts with e0 = 4 enemies");
    CHECK(enemies[2].x == P8_F(760) + 2 * enemies[2].dx && enemies[2].y0 == P8_F(49) && enemies[0].y0 == P8_F(60),
          "enemy 2 started at (760,49) from edat and moved 2 ticks along dx");
    CHECK(enemies[0].dx == P8_F(0.5), "enemy 0 dx = 0.5 * dk (dk = 1.0)");
    CHECK(enemies[0].amp == P8_F(14) && enemies[0].rate == P8_F(0.33) && enemies[0].phase == 0,
          "enemy 0 amp/rate/phase from edat");
    CHECK(enemies[3].x == P8_F(920) + 2 * enemies[3].dx && enemies[3].y0 == P8_F(66),
          "enemy 3 started at (920,66)");
    CHECK(d.nfrogs == 0 && d.ncocoons == 0 && d.hum_on == 0, "level 1 has no frogs/cocoons/hummingbird");

    /* escalate after escalate_first (90 s on day 1) */
    park();
    time_fx = escalate_first;
    tick(0, 1);
    game_debug(&d);
    CHECK(d.nenemies == 5, "escalate adds one enemy once time >= escalate_first");
    CHECK(enemies[4].x == P8_F(100 + 512) + enemies[4].dx,
          "escalated enemy spawns half a map ahead of the bee (then moves one tick)");
    CHECK(d.spawn_flash > 0, "escalate raises spawn_flash for the swarm message");
    CHECK(enemies[4].y0 == P8_F(47), "escalated enemy uses edat[5] row (y=47)");

    /* enemy movement + bobbing */
    {
        p8fix y0 = enemies[1].y;
        p8fix x0 = enemies[1].x;
        park();
        tick(0, 10);
        CHECK(enemies[1].x == fmod_floor_(x0 + 10 * enemies[1].dx, P8_F(1024)),
              "enemy x advances by dx modulo map_w");
        CHECK(enemies[1].y != y0, "enemy y bobs by sin(time * rate + phase) * amp");
    }

    /* hurry escalates faster and spawns just behind the bee */
    fresh();
    park();
    time_fx = P8_F(100);
    tick(0, 1);                       /* puts the enemy field in a known state */
    park();
    hurry = 1;
    hurry_at = time_fx;
    time_fx = P8_F(200);              /* +2 + flr(100) -> capped at 10 */
    tick(0, 1);
    game_debug(&d);
    CHECK(d.nenemies == 10, "hurry escalation is capped at enemy_cap (10)");
    {
        int behind = 0;
        for (i = 5; i < nenemies; i++) {
            p8fix born = fmod_floor_(enemies[i].x - enemies[i].dx, P8_F(1024));
            if (born == P8_F((100 - 128 + 1024) % 1024)
                || born == P8_F((100 + 128) % 1024)) behind++;
        }
        CHECK(behind > 0, "hurry enemies spawn 128 px behind the bee (p.x - sgn(dx)*128)");
    }

    /* hitting an enemy with no pollen ends the run */
    fresh();
    enemies[0].dx = 0; enemies[0].amp = 0;
    enemies[0].x = p.x; enemies[0].y = p.y;
    tick(0, 1);
    game_debug(&d);
    CHECK(d.game_over == 1, "enemy contact with no carried pollen = game over");

    /* hitting an enemy while carrying scatters the pollen */
    fresh();
    fi = new_follower_slot(&i);
    followers[fi].x = p.x; followers[fi].y = p.y;      /* carried */
    enemies[0].dx = 0; enemies[0].amp = 0;
    enemies[0].x = p.x; enemies[0].y = p.y;
    {
        /* keep the other enemies away from the scatter zone */
        for (i = 1; i < nenemies; i++) { enemies[i].amp = 0; enemies[i].x = p8_int(900); enemies[i].y = p8_int(10); }
    }
    tick(0, 1);
    game_debug(&d);
    CHECK(d.game_over == 0, "enemy contact while carrying does not end the run");
    CHECK(followers[fi].loose == 1 && followers[fi].floating == 1, "scatter turns carried grains loose+floating");
    CHECK(followers[fi].pickup_delay == 20, "scatter sets pickup_delay 20");
    CHECK(hit_cd == 30, "scatter sets hit_cd 30");
    tick(0, 1);
    CHECK(hit_cd == 29, "hit_cd counts down once per tick");

    /* ================= butterflies (level 2) ================= */
    fresh();
    clear_level();
    game_debug(&d);
    CHECK(d.lvl == 2 && d.mode == MODE_PLAY, "advanced to level 2");
    CHECK(d.ncocoons == 2, "level 2 has 2 cocoons");
    CHECK(cocoons[0].x == P8_F(156) && cocoons[0].y == P8_F(48), "cocoon 0 decoded from 12327 -> (156,48)");
    CHECK(cocoons[1].x == P8_F(564) && cocoons[1].y == P8_F(48), "cocoon 1 decoded from 12429 -> (564,48)");

    /* opening: bee within od < 11 */
    p.x = p8_int(156); p.y = p8_int(48); p.dx = 0; p.dy = 0; p.xr = 0; p.yr = 0; p.stun = 0;
    tick(0, 1);
    game_debug(&d);
    CHECK(d.nopen == 1, "cocoon opens when the bee comes within od < 11");
    CHECK(p.stun == 0, "opening tick does not run the butterfly flight logic");
    tick(0, 1);
    game_debug(&d);
    CHECK(p.stun > 0, "body bump on an empty, unladen butterfly stuns the bee (grudge)");
    CHECK(p.stun == grudge, "stun lasts grudge frames (15 on day 1)");
    CHECK(cocoons[0].flee == P8_F(45), "after the bump the butterfly flees (flee = 45)");

    /* looting: a loose follower within 8 px gets marked thief and held */
    {
        int c0 = 0;
        Cocoon *c = &cocoons[c0];
        int f0;
        park();
        p.y = p8_int(112);
        nfollowers = 0;
        f0 = new_follower_slot(&i);
        followers[f0].x = c->x + P8_F(3);
        followers[f0].y = c->y + P8_F(2);
        followers[f0].loose = 1;
        followers[f0].floating = 1;
        c->flee = 0; c->grace = 0; c->run = 0; c->nheld = 0;
        p.stun = 0;
        tick(0, 1);
        CHECK(followers[f0].thief == 1, "loose grain within 8 px becomes a thief");
        CHECK(c->nheld == 1 && c->held[0] == f0, "butterfly holds the stolen grain");
        CHECK(followers[f0].pickup_delay == 2, "held grain gets pickup_delay 2");
        CHECK(followers[f0].x == c->x - P8_F(4) && followers[f0].y == c->y + P8_F(3),
              "held grain is positioned at (c.x-4, c.y+3*i)");

        /* recovery: bee within 6 px of the held grain, od(p,c) >= 10 */
        p.x = followers[f0].x - P8_F(5);
        p.y = followers[f0].y + P8_F(5);
        p.dx = 0; p.dy = 0; p.xr = 0; p.yr = 0; p.stun = 0;
        c->flee = 0; c->grace = 0; c->run = 0;
        tick(0, 1);
        CHECK(c->nheld == 0, "bee touching the held grain frees it");
        CHECK(carried_alive() == 1, "freed grain becomes carried again");
        CHECK(c->grace == grudge, "butterfly gets a grace period after losing its loot");
    }

    /* stealing from the bee: carried grain right next to the butterfly */
    {
        fresh();
        clear_level();                /* level 2 again */
        {
            Cocoon *c = &cocoons[0];
            int f0;
            /* Bee 36 px to the left of the cocoon; the carried grain trails
             * behind and lands within 9 px of the butterfly after the
             * follower step (update_followers runs before update_butterflies). */
            p.x = c->x - P8_F(36); p.y = c->y; p.dx = 0; p.dy = 0; p.xr = 0; p.yr = 0; p.stun = 0;
            p.nectar = 0;
            nfollowers = 0;
            f0 = new_follower_slot(&i);
            followers[f0].x = c->x + P8_F(2);
            followers[f0].y = c->y + P8_F(1);   /* carried (loose=0), od = 3 < 9 */
            c->open = 1; c->flee = 0; c->grace = 0; c->run = 0; c->nheld = 0;
            tick(0, 1);
            CHECK(followers[f0].loose == 1 && followers[f0].thief == 1, "butterfly steals the back carried grain");
            CHECK(c->nheld == 1 && c->held[0] == f0, "stolen grain is held by the butterfly");
            CHECK(p.stun == grudge, "steal stuns the bee for grudge frames");
            CHECK(c->run == grudge, "steal makes the butterfly run for grudge frames");
        }
    }

    /* ================= hummingbird (level 3) ================= */
    fresh();
    clear_level();
    clear_level();
    game_debug(&d);
    CHECK(d.lvl == 3 && d.hum_on == 1, "level 3 has the hummingbird");
    CHECK(hum.px == P8_F(740) && hum.py == P8_F(22), "hummingbird patrol origin is (740, 22)");
    CHECK(hum.x < P8_F(740), "hummingbird chases the bee after spawn");
    CHECK(d.ncocoons == 4, "level 3 has 4 cocoons");

    /* touching the hummingbird while not hauling = robbery stun + shove */
    p.x = hum.x; p.y = hum.y; p.dx = 0; p.dy = 0; p.xr = 0; p.yr = 0; p.stun = 0; p.nectar = 0;
    hum.cd = 0; hum.touch = 0;
    tick(0, 1);
    CHECK(p.stun == grudge, "hummingbird contact stuns the bee (grudge)");
    CHECK(p.kx == P8_F(4), "hummingbird shoves the bee away (p.x !< h.x -> +4)");
    CHECK(hum.cd == hum_cd - P8_ONE, "hummingbird rests for hum_cd after contact");

    /* nectar knock-back: contact while hauling drops the nectar on the flower */
    fresh();
    clear_level();
    clear_level();
    {
        int before = nfollowers;
        for (i = 0; i < nflowers && flowers[i].filled == 0; i++) ;
        fi = 0;                                    /* first flower */
        flowers[fi].filled = 3;
        flowers[fi].state = FLOWER_READY;
        p.nectar = 1;
        p.nsrc = fi;
        p.stun = 0;
        hum.x = p.x; hum.y = p.y;
        hum.cd = 0; hum.touch = 0;
        tick(0, 1);
        CHECK(p.nectar == 0, "hummingbird knocks the nectar out of the bee");
        CHECK(flowers[fi].state == FLOWER_READY && flowers[fi].filled == NECTAR_COST,
              "source flower is ready again with a full 10/10");
        CHECK(nfollowers >= before + 3, "hum_drop spawns f.filled loose grains below the flower");
        {
            int dropped_ok = 1, added = 0;
            for (i = 0; i < nfollowers; i++) {
                if (followers[i].dead) continue;
                if (followers[i].loose && followers[i].floating && followers[i].col == (int8_t)flowers[fi].col
                    && followers[i].pickup_delay == 15 && followers[i].src == -1) added++;
            }
            if (added < 3) dropped_ok = 0;
            CHECK(dropped_ok, "dropped grains are loose, floating, species-coloured, untagged, delay 15");
        }
        CHECK(hum.cd == hum_cd, "hummingbird settles into hum_cd after the knock-back");
    }

    /* ================= frogs (level 4) ================= */
    fresh();
    clear_level();
    clear_level();
    clear_level();
    game_debug(&d);
    CHECK(d.lvl == 4 && d.nfrogs == 4, "level 4 has e0 = 4 frogs");
    CHECK(frogs[0].x == P8_F(164) && frogs[1].x == P8_F(444) && frogs[3].x == P8_F(972),
          "frogs placed at frog_x (164, 444, ..., 972)");

    /* tongue: stand on the ground 40 px right of frog 0, wait out the wind-up */
    p.x = p8_int(164 + 8 - 4 + 40);   /* bx - mx = 40 */
    p.y = p8_int(112);
    p.dx = 0; p.dy = 0; p.xr = 0; p.yr = 0; p.stun = 0; p.nectar = 0;
    hit_cd = 0;
    tick(0, 1);
    CHECK(frogs[0].st == 1, "frog winds up when the bee is within 96 px and low");
    CHECK(frogs[0].t == frog_wind, "wind-up lasts frog_wind (54 frames on day 1)");
    tick(0, 54);
    CHECK(frogs[0].st == 2, "tongue fires after the wind-up");
    {
        int frames = 0;
        while (!game_over && frames < 12) { tick(0, 1); frames++; }
        game_debug(&d);
        CHECK(frogs[0].l > 0, "tongue extends (g.l > 0)");
        CHECK(d.game_over == 1, "tongue hit with no pollen ends the run");
    }

    printf("\n%d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
