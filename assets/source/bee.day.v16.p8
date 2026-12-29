pico-8 cartridge // http://www.pico-8.com
version 43
__lua__
-- bee day v16
-- by akb
-- z or x = hop and hover (same button, either thumb), down = dive
map_w = 128*8
function rows(s)
local t = {}
for r in all(split(s, "|")) do add(t, split(r)) end
return t
end
gravity, fall_gravity, move_speed, ground_boost, max_fall, dive_gravity, dive_max, hop_grace_max, jetpack_power, jetpack_max_up, jump_impulse = unpack(split"0.06,0.14,2.0,1.4,2.5,0.08,3.4,12,-0.35,-1.5,-2.0")
edat = rows("200,60,0.5,14,0.33,0|500,80,-0.4,12,0.24,0.5|760,49,0.45,14,0.28,0.25|920,66,-0.35,12,0.2,0.75|0,47,0.4,12,0.31,0.1|0,72,-0.5,14,0.22,0.6|0,58,0.55,16,0.26,0.35|0,84,-0.3,8,0.3,0.85|0,50,0.6,14,0.19,0.45|0,66,-0.45,10,0.35,0.15")
function mk_enemy(i)
local t = edat[i]
return {x=t[1], y=t[2], y0=t[2], dx=t[3]*dk, amp=t[4]*rk, rate=t[5], phase=t[6]}
end
function make_enemies()
local e = {}
for i=1,e0 do
local m = mk_enemy(i)
if i > 4 then m.x = 128 * i - 384 end
add(e, m)
end
return e
end
function add_score(v)
score += v
while score >= 10000 do
score -= 10000
score_hi += 1
end
end
function fmt_score(hi, lo)
if hi == 0 then return tostr(lo) end
local s = tostr(lo)
while #s < 4 do s = "0"..s end
return hi..s
end
function score_str()
return fmt_score(score_hi, score)
end
follow_strength = 0.25
clouds = {}
for i=1,12 do
add(clouds, {
x = rnd(map_w),
y = 8 + rnd(32),
r = 3 + rnd(4)
})
end
hill_par = 0.125
hill_period = 128
hills = {}
for i=0,5 do
add(hills, {
x = i*21 + rnd(8), 
r = 38 + rnd(24) 
})
end
landmark_x, landmark_r = 168, 0
for h in all(hills) do
if h.x > 79 and h.x < 100 and h.r > landmark_r then
landmark_x, landmark_r = h.x + 128, h.r
end
end
landmark_y = 150 - landmark_r
lv_sky = rows("14,-32191,254,23130,254,32190,254,0,15,-32191,239,23130,239,32190,239,1,15,0,97,8192,0,2,0|12,-32736,252,-32191,252,32190,204,0,12,-32191,204,23130,204,32190,204,11,15,72,64,10240,0,0,2|1,-32191,209,23130,209,32190,209,0,13,-32191,237,23130,237,32190,237,2,13,0,84,4096,740,15,0|0,-32191,96,1056,96,32190,16,0,1,-32191,33,23130,33,32190,33,0,1,80,108,6144,0,12,0")
sky_y = split"88,96,103,108,112,115,118,120"
lv_coc = {{},{12327,12429},{10791,23111,12933,17099},{10791,15009}}
lv_name = split"dawn daisies,tulip noon,lily dusk,night bloom"
frog_x = split"164,444,708,972,304,576,760,380,640,236"
pollen_per_flower, carry_limit, hum_scare, nectar_cost, nectar_value, nectar_credit, nectar_drag, pay_base = unpack(split"8,8,12,10,10000,5,0.7,10")

medals = rows("30,7,75,platinum|60,10,30,gold|100,12,18,silver|140,4,9,bronze")
function award_k(k)
while k > 0 do
local step = min(k, 20)
add_score(step * 1000)
k -= step
end
end
medal_none, completion_bonus, every_drop_bonus = unpack(split"5,15000,10000")
function loose_tiles()
local n = 0
for tx=0,127 do
for ty=0,15 do
if fget(mget(tx, ty), 1) then n += 1 end
end
end
return n
end
function count_pollen()
return #flowers * pollen_per_flower + loose_tiles()
end
function nothing_left()
if p.nectar then return false end 
if #followers > 0 then return false end 
for f in all(flowers) do
if f.state ~= "spent" or f.filled > 0 then return false end
end
if loose_tiles() > 0 then return false end
return true
end
function medal_at(t)
for m in all(medals) do
if t < m[1] then return m end
end
end
function medal_col(t)
local m = medal_at(t)
return m and m[2] or medal_none
end
quota, exit_ty, snd_exit, snd_mercy, snd_swarm, snd_hurry, snd_blip, tally_gap = unpack(split"40,12,13,14,15,16,17,10")
music_on = true
function play_music(n)
if music_on then music(n, 0, 7) end
end
function stop_music(fade)
music(-1, fade or 0)
end
function toggle_music()
music_on = not music_on
if music_on then
play_music((mode == "play" and hurry) and hurry_pattern or music_theme)
else
stop_music()
end
menuitem(1, "music: "..(music_on and "on" or "off"), toggle_music)
end
medal_sfx = {bronze=18, silver=19, gold=20, platinum=21}
fanfare_chan, music_theme, hurry_pattern, sfx_chan = unpack(split"0,0,4,3")
function update_sound()
if hurry_sting > 0 then
hurry_sting -= 1
if hurry_sting == 0 then sfx(snd_hurry, sfx_chan) end
end
end
enemy_cap = 10
function target_enemy_count()
local n = e0
if time >= escalate_first then
n = e0 + 1 + flr((time - escalate_first) / escalate_every)
end
if hurry then n += 2 + flr(time - hurry_at) end
return min(enemy_cap, n)
end
function escalate()
local want = target_enemy_count()
while #enemies < want do
local e = mk_enemy(#enemies + 1)
local ax = p.x + map_w/2
if hurry then ax = p.x - sgn(e.dx) * 128 end
e.x = ax % map_w
add(enemies, e)
spawn_flash = 60
if not hurry then sfx(snd_swarm, sfx_chan) end
end
end
fill_px = split"3,4,2,5"
function build_flowers()
flowers, flower_ix = {}, {}
for tx=0,127 do
for ty=0,15 do
if fget(mget(tx,ty), 3) then
local f = {tx=tx, ty=ty, state="fresh", filled=0, col=mget(tx,ty)}
add(flowers, f)
flower_ix[tx + ty*128] = f
end
end
end
end
function carried_count()
local n = 0
for f in all(followers) do
if not f.loose then n += 1 end
end
return n
end
function apply_day()
local d = min(day, 7)
dk, rk, e0 = (4 + d) / 5, (9 + d) / 10, 3 + d
escalate_first, escalate_every, frog_wind, grudge, bfly_spd, hum_spd, hum_cd, hum_sipt = 90 / dk, 45 / dk, 54 / dk, 15 * dk, min(1.35 * rk, 1.9), min(1.5 * rk, 1.9), 150 / dk, 18 / rk
end
function new_run()
score, score_hi, day_nectars, day_max = 0, 0, 0, 0
lvl, day, idle_t = 1, 1, 0
start_stage()
end
function next_stage()
lvl += 1
if lvl > 4 then
lvl, mode, day_t = 1, "day", 0
local t = day_tier()
day_name, day_mul = t[3], t[2]
day_k = day_nectars * day_mul
award_k(day_k)
return
end
start_stage()
end
function _init()
new_run()
title_sky()
end
-- the title wears a random time of day: dawn, noon, dusk or night. only the
-- sky, hills and clouds -- new_run() puts lvl back to 1 when play starts
function title_sky()
lvl = 1 + flr(rnd(4))
local s = lv_sky[lvl]
hill_col, cloud_col = s[16], s[17]
end
function start_stage()
apply_day()
local s = lv_sky[lvl]
reload(0x2000, s[20], 0x800)
exit_tx = s[19]
hill_col, cloud_col, wing_col = s[16], s[17], s[22]
card = 90
cocoons = {}
for v in all(lv_coc[lvl]) do add(cocoons, {x=v%256*4, y=v\256}) end
frogs = {}
for i=1,lvl\4*e0 do add(frogs, {x=frog_x[i], st=0, t=0, l=0}) end
hum = s[21] > 0 and {x=s[21], y=22, px=s[21], py=22, cd=0, sip=0}
p = {x=32, y=56, dx=0, dy=0, kx=0, xr=0, yr=0, moved=0, w=8, h=8, facing_left=true, stun=0, nectar=false}
followers = {}
enemies = make_enemies()
cam_x = 0
pay_pop = {v=0, t=0, x=0, y=0}
banked, exit_open, exit_flash = 0, false, 0
hop_grace, jet_held, spawn_flash = 0, false, 0
hurry, hurry_at = false, 0
hive_haul = 0
medal_name, medal_bonus = nil, 0
got_completion, every_drop, nectars_done = false, false, 0
time, final_time = 0, 0
level_complete, game_over = false, false
flash_timer, hit_cd = 0, 0
tally_shown, tally_total = 0, 0
wing_frame, wing_timer, run_frame, run_timer = 0, 0, 0, 0
build_flowers()
total_pollen = count_pollen()
local per = {}
for f in all(flowers) do
per[f.col] = (per[f.col] or 0) + pollen_per_flower
end
max_nectars = 0
for _, n in pairs(per) do max_nectars += flr(n / nectar_cost) end
while max_nectars > 0
and max_nectars * nectar_credit
+ (total_pollen - max_nectars * nectar_cost) < quota do
max_nectars -= 1
end
hurry_sting = 0
sfx(-1, fanfare_chan)
play_music(music_theme)
menuitem(1, "music: "..(music_on and "on" or "off"), toggle_music)
end
function is_grounded()
local tx = flr((p.x + 4) / 8)
local ty = flr((p.y + p.h) / 8)
return fget(mget(tx, ty), 0)
end
function each_corner(fn)
local tx1, ty1 = flr((p.x + 1) / 8), flr((p.y + 1) / 8)
local tx2, ty2 = flr((p.x + p.w - 2) / 8), flr((p.y + p.h - 2) / 8)
fn(tx1, ty1) fn(tx2, ty1) fn(tx1, ty2) fn(tx2, ty2)
end
function mark_flower(tx, ty)
local f = flower_ix[tx + ty*128]
if f then hit[f] = true end
end
function check_flower_bump()
hit = {}
each_corner(mark_flower)
for f in all(flowers) do
if hit[f] then
if not f.touching then
f.touching = true
bump_flower(f)
end
else
f.touching = false
end
end
end
function quota_progress()
return banked + nectars_done * nectar_credit
end
function bankable_left()
local n = #followers 
for f in all(flowers) do
if f.state == "fresh" then n += pollen_per_flower end
end
return n + loose_tiles()
end
function best_progress_left()
local free = bankable_left()
local cost = {}
for f in all(flowers) do
if f.state == "spent" and f.filled > 0 then
local need = nectar_cost - f.filled
if need < nectar_credit then add(cost, need) end
end
end
for i = 1, #cost do 
for j = i+1, #cost do
if cost[j] < cost[i] then cost[i], cost[j] = cost[j], cost[i] end
end
end
local gain = 0
for c in all(cost) do
if free >= c then free -= c gain += nectar_credit end
end
return gain + free 
end
function check_unreachable()
if not exit_open and quota_progress() + best_progress_left() < quota then
exit_open = true
exit_flash = 120
hurry, hurry_at = true, time
sfx(snd_mercy, sfx_chan)
play_music(hurry_pattern)
hurry_sting = 14
end
end
function bump_flower(f)
local key = f.tx + f.ty*128
if f.state == "fresh" then
f.state = "spent"
mset(f.tx, f.ty, f.col+1)
sfx(5, sfx_chan)
spawn_pollen_burst(f.tx*8+4, f.ty*8+4, key, f.col)
elseif f.state == "ready" then
if not p.nectar and carried_count() == 0 then
p.nectar = true
p.nsrc = f
f.state = "spent"
f.filled = 0
sfx(8, sfx_chan)
else
f.deny = 12
end
else
local room = nectar_cost - f.filled
local n, blocked = 0, false
for fl in all(followers) do
if n >= room then break end
if not fl.loose then
if fl.src == key or (fl.col and fl.col ~= f.col) then
blocked = true
else
del(followers, fl)
n += 1
end
end
end
if n > 0 then
f.filled += n
pay_pop = {t = 45, x = f.tx*8, y = f.ty*8 - 6, s = f.filled.."/"..nectar_cost, c = 10}
if f.filled >= nectar_cost then
f.state = "ready"
sfx(10, sfx_chan)
else
sfx(9, sfx_chan)
end
check_unreachable()
elseif blocked then
f.deny = 12
end
end
end
function update_frogs()
for g in all(frogs) do
local mx = g.x + 8
local bx, by = p.x + 4, p.y + 4
if abs(bx - mx) < 9 and by > 101 then hurt() end
if g.st == 0 then
if g.t > 0 then
g.t -= 1
elseif abs(bx - mx) < 96 and p.y > 99 and p.stun <= 0 then
g.st = 1
g.t = frog_wind
sfx(6, sfx_chan)
end
elseif g.st == 1 then
if p.stun > 0 then
g.st = 0
g.t = 60
else
g.t -= 1
if g.t <= 0 then
local dx = mid(bx - mx, -96, 96)
local dy = max(by, 103) - 113
g.len = max(sqrt(dx * dx + dy * dy), 1)
g.ux = dx / g.len
g.uy = dy / g.len
g.st = 2
g.t = 35
g.l = 0
end
end
else
g.t -= 1
if g.t > 21 then
g.l = min(g.l + 8, g.len)
elseif g.t < 13 then
g.l = max(g.l - 8, 0)
end
if g.t <= 0 then
g.st = 0
g.t = 60
g.l = 0
end
local px, py = bx - mx, by - 113
if g.l > 0 and abs(px) < 108 then
local u = mid(px * g.ux + py * g.uy, 0, g.l)
local qx, qy = px - u * g.ux, py - u * g.uy
if qx * qx + qy * qy < 20 then hurt() end
end
end
end
end
function draw_frogs()
for g in all(frogs) do
local fx = (g.x - cam_x + 16) % map_w - 16
if g.st == 2 and g.l > 0 then
local tx = fx + 8 + g.ux * g.l
local ty = 113 + g.uy * g.l
line(fx + 8, 113, tx, ty, 8)
line(fx + 8, 114, 2)
circfill(tx, ty, 2, 8)
end
spr(g.st > 0 and 86 or (time % 4 < 0.15 and 84 or 82), fx, 104, 2, 2)
end
end
function update_butterflies()
for c in all(cocoons) do
if not c.open then
if od(p, c) < 11 then
c.open, c.flee, c.grace, c.run, c.held = time, 0, 0, 0, {}
sfx(6, sfx_chan)
end
else
local tx, ty = p.x, p.y
local s = c.flee > 0 and 1.1 or bfly_spd
if c.flee > 0 then
c.flee -= 1
tx = c.x
ty = 24
elseif c.grace > 0 then
c.grace -= 1
tx = c.x
ty = c.y
elseif c.run > 0 then
-- getaway: while the bee is stunned the thief breaks straight away,
-- so a steal buys real separation, not a same-tick re-touch
c.run -= 1
tx = c.x + sgn(c.x - p.x)*32
ty = 24
else
local back, bd = nil, 1000
for f in all(followers) do
if not f.loose then
back = f
elseif not f.thief and #c.held < carry_limit then
-- one law for the whole world: nothing carries more than
-- carry_limit (8). full = sated, stops hunting. pluck one grain
-- off it (7 < 8) and it is a thief again -- that cycle is the design
local d = od(f, c)
if d < bd then bd = d tx = f.x ty = f.y end
if d < 8 then
f.thief = true
add(c.held, f)
end
end
end
if #c.held >= carry_limit then
-- sated: drift away from the bee, a flying prize to pluck or tackle
tx = c.x + sgn(c.x - p.x)*32
ty = 24
end
if od(p, c) < 10 then
-- body bump wins over a same-frame grain touch. laden = the bust,
-- never punished; the pure empty-vs-empty bump = the robbery stun
if #c.held == 0 and not back and not p.nectar and p.stun<=0 then
p.stun=grudge
sfx(6, sfx_chan)
end
for f in all(c.held) do
f.thief = nil
f.pickup_delay = 15
end
c.held = {}
c.flee = 45
else
if back and #c.held < carry_limit and p.stun <= 0 and od(back, c) < 9 then
-- the steal: take the back carried grain outright, stun the bee for
-- grudge frames and run for the same count. p.stun <= 0 caps it at
-- one steal per contact event -- nobody re-steals from a frozen bee.
-- a full thief steals nothing and stuns nothing (nothing was lost)
back.loose = true
back.float = true
back.thief = true
add(c.held, back)
p.stun = grudge
c.run = grudge
sfx(6, sfx_chan)
end
local n = carried_count()
if c.run <= 0 and n < carry_limit and not p.nectar then
for f in all(c.held) do
if near(p, f, 6) then
del(c.held, f)
del(followers, f)
add(followers, f)
f.thief = nil
f.loose = false
f.float = false
f.dx = 0
f.dy = 0
sfx(min(n, 4), sfx_chan)
if #c.held == 0 then c.grace = grudge end
break
end
end
end
end
end
c.x += mid(tx - c.x, -s, s)
c.y = mid(18, c.y + mid(ty - c.y, 0.2 - s, s - 0.2) + sin(time), 100)
for i, f in pairs(c.held) do
f.x = c.x - 4
f.y = c.y + i*3
f.pickup_delay = 2
end
end
end
end
function draw_butterflies()
pal(12, wing_col)
for c in all(cocoons) do
local x = (c.x - cam_x + 8) % map_w - 8
if c.open then
spr(33 + flr(time*8) % 2, x - 4, c.y - 4)
else
line(x, c.y - 10, x, c.y - 5, 6)
spr(32, x - 4, c.y - 4)
end
end
pal()
end
function hum_drop(f, n)
-- displaced, never destroyed: drained grains fall loose below the
-- flower, species colour, no src tag (invested pollen, so refilling
-- this same flower with it is legal -- the take-two recovery)
for i=1,n do
add(followers, {
x = f.tx*8 + 1 + rnd(6),
y = f.ty*8 + 9 + rnd(5),
loose = true,
float = true,
col = f.col,
pickup_delay = 15,
dx = rnd(0.8) - 0.4,
dy = 0.1
})
end
end
function update_hummingbird()
if not hum then return end
-- knobs: hum_scare 12 at the top; hum_spd, hum_cd, hum_sipt ride the day ramp in apply_day
local h = hum
-- contact while not hauling = the robbery stun. h.touch latch: one
-- stun per contact event; the chase hit never double-punishes
local touching = od(p, h) < 7
if touching and not h.touch and not p.nectar and p.stun<=0 then
p.stun=grudge
p.kx = p.x < h.x and -4 or 4
h.cd = hum_cd
sfx(6, sfx_chan)
end
h.touch = touching
local tx, ty = h.px, h.py
if h.cd > 0 then
h.cd -= 1
h.tgt = nil
elseif p.nectar and p.nsrc then
-- chase the hauling bee: faster than laden (1.4), slower than unladen (2.0)
tx, ty = p.x, p.y
if od(p, h) < 7 then
-- contact: nectar knocks back to its source flower, ready again (take two)
local f = p.nsrc
hum_drop(f, f.filled)
f.state = "ready"
f.filled = nectar_cost
p.nectar = false
sfx(6, sfx_chan)
h.cd = hum_cd
end
else
local f = h.tgt
if not f or f.filled <= 0 then
f = nil
local bd = 9999
for g in all(flowers) do
if g.filled > 0 then
local d = abs(g.tx*8 + 4 - h.x) + abs(g.ty*8 - h.y)
if d < bd then bd = d f = g end
end
end
h.tgt = f
end
if f then
tx, ty = f.tx*8, f.ty*8 - 2
if od(p, h) < hum_scare then
-- the bee scares it off the sip: standing at a flower defends it
h.tgt = nil
h.cd = hum_cd
elseif abs(tx - h.x) + abs(ty - h.y) < 3 then
-- sip: any flower holding pollen is a drink, partial fills too; the first
-- drained grain flips ready->spent (no partial nectar grabs). the nearest
-- one to HIM wins, so a few grains in a far flower are bait
h.sip += 1
if h.sip >= hum_sipt then
h.sip = 0
f.state = "spent"
f.filled -= 1
hum_drop(f, 1)
if f.filled <= 0 then
h.tgt = nil
h.cd = hum_cd
end
end
end
else
-- nothing to drink: he comes for the bee. contact is the stun plus a
-- shove (p.kx), then he rests hum_cd -- feed him and he leaves you alone
tx, ty = p.x, p.y
end
end
if tx > h.x + 1 then h.fr = true elseif tx < h.x - 1 then h.fr = false end
h.x += mid(tx - h.x, -hum_spd, hum_spd)
h.y = mid(10, h.y + mid(ty - h.y, -hum_spd, hum_spd) + sin(time*2)*0.4, 110)
end
function draw_hummingbird()
if not hum then return end
local h = hum
local x = (h.x - cam_x + 16) % map_w - 16
spr(48 + flr(time*30) % 2 * 2, x - 8, h.y - 8, 2, 2, h.fr)
end
function spawn_pollen_burst(x, y, src, col)
for i=1,pollen_per_flower do
add(followers, {
x = x,
y = y,
loose = true,
float = true,
src = src, 
col = col, 
pickup_delay = 15, 
dx = cos(i*0.9) * (0.4 + rnd(0.6)),
dy = sin(i*0.9) * (0.4 + rnd(0.6))
})
end
end
function _update()
idle_t = btn0() > 0 and 0 or min(idle_t + 1, 32000)
if mode == "title" then update_title() return end
if mode == "entry" then update_entry() return end
if not atr and idle_t > atr_gone then abandon() return end
if mode == "day" then update_day() return end
if atr then
if btn0() > 0 then end_attract() mode = "play" new_run() return end
if atr_c > 0 then
atr_c -= 1
if atr_c == 0 then poke(0x5f2c, 0) end
return
end
atr_i += 1
if atr_i > #atr_tape or game_over or level_complete then
end_attract() return
end
atr = ord(atr_tape, atr_i) - 48
end
if game_over or level_complete then
flash_timer = min(flash_timer + 1, 32000)
if level_complete then
if tally_shown < tally_total and flash_timer % tally_gap == 0 then
tally_shown += 1
sfx(snd_blip, sfx_chan)
end
elseif flash_timer > atr_over then
abandon()
return
end
if advance() then
if tally_shown < tally_total then
tally_shown = tally_total
elseif level_complete then
next_stage()
else
abandon()
end
end
return
end
if time < 9999 then time += 1/30 end
if card > 0 then card -= 1 end
escalate()
update_sound()
if hit_cd > 0 then
hit_cd -= 1
end
if is_grounded() then
hop_grace = hop_grace_max
elseif hop_grace > 0 then
hop_grace -= 1
end
local boost = 1 + (ground_boost - 1) * (hop_grace / hop_grace_max)
local current_speed = move_speed * boost * (p.nectar and nectar_drag or 1)
p.dx = 0
if btn(0) then p.dx = -current_speed p.facing_left = true end
if btn(1) then p.dx = current_speed p.facing_left = false end
local grounded = is_grounded()
local fly = zx()
if fly then
if grounded and not jet_held then
p.dy = jump_impulse
elseif p.dy >= jetpack_max_up then
p.dy = max(p.dy + jetpack_power, jetpack_max_up)
else
p.dy += fall_gravity
end
else
p.dy += fall_gravity
end
jet_held = fly
local diving = btn(3) and not grounded
if diving then p.dy += dive_gravity end
p.dy = mid(-max_fall, p.dy, diving and dive_max or max_fall)
if p.stun > 0 then
-- stunned (robbed, or v3: bumped a thief empty-handed): grudge frames
-- of dead input and a slow sink (0.25/frame, far below real gravity)
p.stun -= 1
p.dx = 0
p.dy = 0.25
end
local x_before = p.x
move_x(p.dx + p.kx)
p.kx *= 0.9
move_y(p.dy)
p.moved = abs(p.x - x_before)
if p.y < 8 then
p.y = 8
if p.dy < 0 then p.dy = 0 p.yr = 0 end
end
p.x %= map_w
cam_x = (p.x - 64) % map_w
check_flower_bump()
check_pollen_pickup()
collect_loose_pollen()
update_followers()
update_enemies()
check_enemy_hit()
enemy_hits_pollen()
check_hive_dropoff()
update_butterflies()
update_frogs()
update_hummingbird()
if not is_grounded() then
wing_timer += 1
if wing_timer > 5 then
wing_timer = 0
wing_frame = 1 - wing_frame
end
else
wing_frame = 0
end
if is_grounded() and p.moved > 0 then
run_timer += p.moved
if run_timer >= 8 then
run_timer = 0
run_frame = 1 - run_frame
end
else
run_timer = 0
run_frame = 0
end
check_exit()
end
function check_exit()
if not level_complete and not game_over and exit_open then
local dx = (p.x - exit_tx*8 + 511) % map_w - 511
if dx > -3 and dx < 12
and p.y + p.h > exit_ty*8 + 16
and p.y < exit_ty*8 + 24 then
level_complete = true
flash_timer = 0
final_time = time
for i = 1, nectars_done do add_score(nectar_value) end
day_nectars += nectars_done
day_max += max_nectars
local m = medal_at(final_time)
medal_name = m and m[4]
medal_bonus = m and m[3] or 0
if medal_bonus > 0 then award_k(medal_bonus) end
got_completion = nothing_left()
if got_completion then add_score(completion_bonus) end
every_drop = got_completion and nectars_done >= max_nectars
if every_drop then add_score(every_drop_bonus) end
stop_music(0)
if medal_name then sfx(medal_sfx[medal_name], fanfare_chan) end
tally_shown, tally_total = 0, #result_lines()
end
end
end
function move_x(amount)
p.xr += amount
local n = flr(abs(p.xr))
local step = sgn(p.xr)
p.xr -= step * n
for i=1, n do
local probe = step > 0 and (p.x + p.w - 1 + step) or (p.x + step)
if not solid_at(probe, p.y + 1)
and not solid_at(probe, p.y + p.h - 2) then
p.x += step
else
p.xr = 0
break
end
end
end
function move_y(amount)
p.yr += amount
local n = flr(abs(p.yr))
local step = sgn(p.yr)
p.yr -= step * n
for i=1, n do
local probe = step > 0 and (p.y + p.h - 1 + step) or (p.y + step)
if not solid_at(p.x + 1, probe)
and not solid_at(p.x + p.w - 2, probe) then
p.y += step
else
p.dy = 0
p.yr = 0
break
end
end
end
function solid_at(x, y)
local tx = flr((x % map_w)/8)
local ty = flr(y/8)
return fget(mget(tx, ty), 0)
end
function spr3(n, x, y, f)
spr(n, (x + 8) % map_w - 8, y, 1, 1, f)
end
function wx(x)
return (x - cam_x + 24) % map_w - 24
end
function od(a, b)
return abs(a.x - b.x) + abs(a.y - b.y)
end
function near(a, b, r)
return abs(a.x - b.x) < r and abs(a.y - b.y) < r
end
function sgn(x)
return x > 0 and 1 or x < 0 and -1 or 0
end
function check_pollen_pickup()
each_corner(try_pickup)
end
function try_pickup(tx, ty)
local tile = mget(tx, ty)
if fget(tile, 1) then
local count = carried_count()
if count < carry_limit and not p.nectar then
sfx(min(count, 4), sfx_chan)
mset(tx, ty, 0)
add(followers, {
x = tx*8,
y = ty*8,
loose = false,
dx = 0,
dy = 0
})
end
end
end
function collect_loose_pollen()
local count = carried_count()
for f in all(followers) do
if f.loose and f.float then
if f.pickup_delay > 0 then
f.pickup_delay -= 1
else
if count < carry_limit and not p.nectar then
if near(p, f, 6) then
sfx(min(count, 4), sfx_chan)
f.loose = false
f.float = false
f.dx = 0
f.dy = 0
count += 1
end
end
end
end
end
end
function update_followers()
local lead_x = p.x
local lead_y = p.y
for f in all(followers) do
if not f.loose then
f.x += (lead_x - f.x) * follow_strength
f.y += (lead_y - f.y) * follow_strength
lead_x = f.x
lead_y = f.y
else
f.x += f.dx
f.y += f.dy
if f.float then
f.dx *= 0.97
f.dy *= 0.97
f.dx += (rnd(0.1) - 0.05)
f.dy += (rnd(0.1) - 0.05)
f.y += sin(time*2)*0.1
f.dy = mid(-0.1, f.dy, 0.1)
else
f.dy += 0.1
end
f.x %= map_w
if f.y > 128 or f.y < -8 then del(followers, f) end
end
end
end
function update_enemies()
for e in all(enemies) do
e.x += e.dx
e.x %= map_w
if e.amp then
e.y = e.y0 + sin(time * e.rate + e.phase) * e.amp
end
end
end
function check_enemy_hit()
for e in all(enemies) do
if near(p, e, 6) then hurt() end
end
end
function hurt()
if hit_cd > 0 or game_over then return end
if carried_count() == 0 then
game_over = true
p.nectar = false
stop_music(300)
sfx(12, sfx_chan)
else
scatter_pollen()
end
end
function scatter_pollen()
if hit_cd > 0 then return end
hit_cd = 30
sfx(6, sfx_chan)
for f in all(followers) do
if not f.loose then
f.loose = true
f.float = true 
f.pickup_delay = 20 
f.dx = rnd(2) - 1
f.dy = -rnd(1)
end
end
end
function enemy_hits_pollen()
for e in all(enemies) do
for f in all(followers) do
if f.loose and near(f, e, 6) then
f.dx = rnd(2) - 1
f.dy = -rnd(1)
end
end
end
end
function check_hive_dropoff()
each_corner(try_hive)
end
function show_payout(v)
pay_pop = {v = v, t = 45, x = p.x, y = p.y - 12}
end
function try_hive(tx, ty)
if fget(mget(tx, ty), 2) then
deliver_pollen()
end
end
function deliver_pollen()
local delivered = carried_count()
if delivered > 0 then
sfx(7, sfx_chan)
hive_haul = 90 
end
if p.nectar then
p.nectar = false
nectars_done += 1
sfx(11, sfx_chan)
hive_haul = 90
pay_pop = {t = 45, x = p.x, y = p.y - 12, s = "nectar!", c = 9}
end
if delivered > 0 then
local pay, step = 0, pay_base
for i=1,delivered do
pay += step
step *= 2
end
add_score(pay)
show_payout(pay)
end
banked += delivered
if not exit_open and quota_progress() >= quota then
exit_open = true
exit_flash = 120
sfx(snd_exit, sfx_chan)
end
local new_list = {}
for f in all(followers) do
if f.loose then add(new_list, f) end
end
followers = new_list
end
function draw_hive_life()
if hive_haul > 0 then hive_haul -= 1 end
local bx = wx(-8)
if bx < 140 then
for i=0,3 do
local t = (time*0.10 + i*0.25) % 1
pset(bx + 4 + sin(t*2+i)*3, 114 - t*88, 10)
pset(bx + 12 + sin(t*2+i+0.5)*3, 114 - t*88, 10)
end
if hive_haul > 0 then
for i=0,5 do
local t = (time*0.45 + i*0.17) % 1
local hx = bx + 8 + sin(t*3+i)*5
local hy = 112 - t*86
pset(hx, hy, 10)
pset(hx, hy+2, 9)
end
end
end
end
function draw_exit()
local x = wx(exit_tx*8)
if x < 152 then
local y = exit_ty*8
local body = exit_open and 9 or 5
local cell = exit_open and 10 or 6
rectfill(x+5, y, x+10, y+1, body)
rectfill(x+3, y+2, x+12, y+7, body)
rectfill(x, y+8, x+15, y+23, body)
if cell ~= 10 then pal(10, cell) end
spr(30, x+4, y) 
spr(6, x, y+8) spr(6, x+8, y+8)
spr(6, x, y+16) spr(6, x+8, y+16)
pal()
local ex, ey = x+4, y+16
local mouth = exit_open and 4 or 0
rectfill(ex, ey+2, ex+7, ey+7, mouth)
circfill(ex+3, ey+3, 3, mouth)
if exit_open then
local g = 9 + (flr(time*3) % 2)
circfill(ex+3, ey+4, 2, g)
rectfill(ex+2, ey+5, ex+5, ey+7, g)
for i=0,2 do
local t = (time*0.4 + i*0.34) % 1
pset(ex+3 + sin(t)*6, ey - 10 + t*12, 10)
end
end
end
end
function draw_stars()
for i=0,26 do
pset(i*73%127, i*i*11%78+2, (i+time*2)%9<8 and 6 or 5)
end
end
function draw_sky()
local s = lv_sky[lvl]
rectfill(0, 0, 127, 87, s[1])
if lvl == 4 then draw_stars() end
for i=1,7 do
fillp(s[i*2])
rectfill(0, sky_y[i], 127, sky_y[i+1]-1, s[i*2+1])
end
fillp()
draw_hills()
if s[18] > 0 then
spr(s[18] + flr(time*1.6) % 4 * s[23], landmark_x - (cam_x * hill_par) % hill_period - 8, landmark_y - 21, 2, 3)
end
rectfill(0,120, 127, 127, 4)
end
function draw_hills()
local off = (cam_x * hill_par) % hill_period
for h in all(hills) do
local base = h.x - off
for k = -1, 1 do
local sx = base + k*hill_period
if sx > -64 and sx < 192 then
circfill(sx, 150, h.r, hill_col)
end
end
end
end
function draw_clouds()
for c in all(clouds) do
local sx = (c.x - cam_x*0.3) % map_w
if sx > 132 then sx -= map_w end
if sx > -14 and sx < 142 then
circfill(sx, c.y, c.r, cloud_col)
circfill(sx + c.r, c.y + 1, c.r * 0.75, cloud_col)
circfill(sx - c.r, c.y + 1, c.r * 0.6, cloud_col)
end
end
end
function draw_flowers()
for f in all(flowers) do
local deny = f.deny or 0
if deny > 0 then f.deny = deny - 1 end
if f.state ~= "fresh" or deny > 0 then
local x = wx(f.tx*8)
if x < 128 then
local y = f.ty*8
if deny > 0 and deny % 6 < 3 then
rect(x, y, x+7, y+7, 7)
end
if f.state == "ready" then
circfill(x+3, y+3, 2, 9)
pset(x+3, y+2, 10)
line(x+3, y+7, x+3, y+9, 9)
pset(x+3, y+10, 9)
elseif f.state ~= "fresh" then
for i=1, min(f.filled, 16) do
pset(x + fill_px[(i-1)%4+1], y + 5 - (i-1)\4, 9)
end
end
end
end
end
end
function pc(s, y, c)
print(s, 64 - #s*2, y, c)
end
-- one line per finished day (7 = and every day after). no commas inside a line
day_lines = split"the hive hums a little louder,the queen sends her thanks,the honey runs thick tonight,the hive is half full of honey,the old bees tell your story,the flowers know your name,the hive is full. fly on"
day_tiers = rows("36,5,perfect day|27,4,golden day|18,3,sweet day|9,2,good day|1,1,first taste|0,0,no nectar")
function day_tier()
for t in all(day_tiers) do
if day_nectars >= t[1] then return t end
end
end
function update_day()
day_t = min(day_t + 1, 999)
if advance() then
day += 1
day_nectars, day_max = 0, 0
mode, adv_lock = "play", true
start_stage()
end
end
function draw_day()
cls()
pc("day "..day.." complete", 6, 7)
pc(day_lines[min(day, 7)], 16, 6)
if day_t > 250 then
pc(day_nectars.."/"..day_max.." nectar", 28, 9)
pc("x1."..day_mul.." "..day_name, 38, 10)
if day_k > 0 then pc("+"..day_k.."000", 46, 10) end
pc("score "..score_str(), 56, 7)
if day_t % 30 < 20 then pc("press button", 121, 6) end
end
local t = day_t - 40
local bx = min(t, 40) - mid(0, t - 158, 40)
local g = mid(0, (t - 40) \ 19, 4)
local lf = t >= 158
local nx = bx + 51 - mid(0, (t - 142) * 3, 48)
rectfill(0, 112, 127, 119, 4)
for i=0,4 do spr(6, 0, 80+i*8) end
spr(12, 88, 104)
spr(8, 88, 80) spr(9, 80, 88) spr(10, 96, 88) spr(7, 88, 96)
spr(37, 88, 88)
rectfill(89, 95 - (nectar_cost - 4 + g) * 6 \ nectar_cost, 94, 94, 9)
for i=2, 4-g do spr(4, bx - i*8, 93) end
spr(lf and 25 or 24, bx, 88)
spr((lf and 18 or 16) + day_t\3%2, bx, 82)
if g < 4 then
local u = max(t - 40, 0) % 19
spr(4, bx - 8 + u*3, 93 - u*u\70)
end
if t >= 118 and t < 142 then
circfill(91, 91, mid(0, (t-118)\4, 3), 9)
if t < 134 then circ(91, 91, (t-118)\2, 10) end
end
if t >= 124 and t < 202 then
line(nx, 94, nx, 97, 9)
circfill(nx, 98, 2, 9)
pset(nx, 97, 10)
end
if t >= 202 then print("+"..nectar_value, 6, 70, 10) end
end
function rainbow_color(i)
return 8 + i % 7
end
function _draw()
if mode == "title" then draw_title() return end
if mode == "entry" then draw_entry() return end
if mode == "day" then draw_day() return end
draw_sky()
draw_clouds()
map(0,0, -cam_x, 0, 128, 16)
map(0,0, -cam_x + map_w, 0, 128, 16)
draw_flowers()
draw_hive_life()
draw_exit()
if card > 0 then
pc(lv_name[lvl], 44, 7)
end
draw_butterflies()
draw_frogs()
draw_hummingbird()
for f in all(followers) do
pal(10, f.col and fget(f.col)\16 or 7)
spr3(4, f.x - cam_x, f.y)
pal()
end
for e in all(enemies) do
local fr = 28 + flr(time*8 + (e.phase or 0)*7) % 2
local fx = e.dx < 0
spr3(fr, e.x - cam_x, e.y, fx)
end
local bee_sprite = (p.facing_left and 21 or 20) + (is_grounded() and (p.dx ~= 0 and run_frame*2 or 0) or 4)
spr3(bee_sprite, p.x - cam_x, p.y)
local wing_sprite = (p.facing_left and 18 or 16) + wing_frame
spr3(wing_sprite, p.x - cam_x, p.y - 6)
if p.nectar then
local grounded = is_grounded()
local nx, ny
if grounded then
nx = p.x + (p.facing_left and 7 or -3)
ny = p.y + 3
else
nx = p.x + 2 - p.dx 
ny = p.y + 8 + sin(time*1.5) 
end
local x = wx(nx)
if x < 136 then
if not grounded then
line(x+2, p.y + 6, x+2, ny + 1, 9)
end
circfill(x+2, ny + 2, 2, 9)
pset(x+2, ny + 1, 10)
end
end
print("score: "..score_str(), 2, 2, 7)
print("time: "..flr(time), 2, 10, medal_col(time))
local prog = quota_progress()
local ptxt = prog.."/"..quota
print(ptxt, 2, 18, exit_open and 11 or 10)
for i = 1, nectars_done do
circfill(2 + #ptxt*4 + 2 + (i-1)*4, 20, 1, 9)
end
if spawn_flash > 0 then
spawn_flash -= 1
if spawn_flash % 8 < 5 then print("swarm incoming", 36, 40, 8) end
end
if exit_open then
if exit_flash > 0 then
exit_flash -= 1
if exit_flash % 8 < 5 then print("exit open!", 44, 30, 11) end
end
local dx = (exit_tx*8 - p.x + 511) % map_w - 511
if abs(dx) > 64 then
local ax = dx > 0 and 124 or 3
local d = dx > 0 and 1 or -1
for i=0,3 do
line(ax - d*i, 62-i, ax - d*i, 62+i, 11)
end
end
end
if pay_pop.t > 0 then
pay_pop.t -= 1
pay_pop.y -= 0.3
local px = (pay_pop.x - cam_x) % map_w
print(pay_pop.s or "+"..pay_pop.v, px - 6, pay_pop.y, pay_pop.c or (pay_pop.v >= 1000 and 10 or 7))
end
if game_over then
rectfill(24, 48, 104, 80, 0)
rect(24, 48, 104, 80, 8)
print("whoops!", 47, 55, 8)
print("score "..score_str(), 45, 64, 7)
print("z/x to go on", 36, 72, 6)
elseif level_complete then
local msg = "level complete!"
for i=1,#msg do
print(sub(msg,i,i), 40+(i-1)*4, 60, rainbow_color(flash_timer+i))
end
local y = 70
local lines = result_lines()
for i = 1, min(tally_shown, #lines) do
print(lines[i][1], lines[i][2], y, lines[i][3])
y += 8
end
end
if atr and atr_c > 0 then draw_bd() end
end
function result_lines()
local L = {}
add(L, {"time: "..flr(final_time), 48, medal_col(final_time)})
if nectars_done > 0 then
local nn = nectars_done.." nectar"..(nectars_done > 1 and "s" or "")
.." +"..nectars_done.."0000"
add(L, {nn, 64 - #nn*2, 9})
end
if medal_name then
local mm = medal_name.." +"..medal_bonus.."000"
add(L, {mm, 64 - #mm*2, medal_col(final_time)})
end
if got_completion then
local cm = "nothing left behind +"..completion_bonus
add(L, {cm, 64 - #cm*2, 11})
end
if every_drop then
local em = "every drop +"..every_drop_bonus
add(L, {em, 64 - #em*2, 10})
end
add(L, {banked.." pollen banked", 30, 10})
add(L, {"day "..day.." level "..lvl, 46, 6})
add(L, {"score "..score_str(), 44, 7})
return L
end
mode = "title"
title_t, idle_t = 0, 0
poke(0x5f2d,1)
function zx()
return btn(4) or btn(5) or (not atr) and stat(34)&1>0
end
adv_lock = true
function advance()
local d = zx()
if adv_lock then
if not d then adv_lock = false end
elseif d then
adv_lock = true
return true
end
end
cartdata("akb_firstgame_beeday_v16")
function hs_get(i)
local b = (i-1)*5
return dget(b), dget(b+1), dget(b+2), dget(b+3), dget(b+4)
end
function hs_better(hi, lo, hi2, lo2)
return hi > hi2 or (hi == hi2 and lo > lo2)
end
function hs_rank(hi, lo)
for i=1,5 do
local ehi, elo = hs_get(i)
if hs_better(hi, lo, ehi, elo) then return i end
end
end
function hs_insert(rank, hi, lo, a, b, c)
for i=5, rank+1, -1 do
local prev = {hs_get(i-1)}
for j=0,4 do dset((i-1)*5+j, prev[j+1]) end
end
local base = (rank-1)*5
dset(base, hi) dset(base+1, lo)
dset(base+2, a) dset(base+3, b) dset(base+4, c)
end
atr_idle = 6 
atr_hs = 5 
atr_seed = 1
atr_card = 50
atr_over = 180
atr_ent = 900
atr_cue = 180
atr_gone = 900
atr_n = 0
atr_tapes = {"AAAAAAAAAAAAAAAAAAAA99999999999999999999880000@@@@@@@@@@@@B221111111BBBBBBBBBBBBBBBBBBBBBAAAAAAAAAAAAAAAAAAAAAA11111111111111111AAAAAAAAA1111111111111111AAAAAAAAA111111111111111199999999A91111AAAAAA@@@@@@AAAAAAAAAAAAAAAAAAAAAAAAAA111111111111111111AAAAAAAAA1111111111111111AAAAAAA999999999999999999110@@@@@@@@@@@BA2222BBBBBBBBBBBBBBBBB22222222222222222BBBBBBBBB2222222222222222BBBBBBBBB2222222222222222BBBBBBBBB2222222222222222BBBBBBBBB2222222222222222BBBBBBBBB2222222222222222BBBBB::::::::::::::::AAAAAA:A::9:9::9:::2222@@@@@@@@@@@@@@@@000000000000000000AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA111111111199999999999999991AAAAAAAAA@@A@@@@@999999888888:880AAAAAAAAAA111111BBBBBBBBBBBBBBBBBBBBB222222222222222222BBBBBBBBB2222222222222222BBBBBBBBB222222222222222::::::::::::::::::::0A@@@@@@@@@@@@@@@@@@00000999999999991110022BBBBBBBBBBBBB@@@@00000001111111111111A22BBBBBBBB22220000000000000000BBBBBBBBBBBBBBBBBBBBB@@@@@@@@@@@@@@@@@@@@@@A9999999999999999999988888888888@@@@@@@@@@@@@@@@@@@@@@@@@@BBBBBBBBBBBBBBBBBBBBBBBBB2:::888888888800000@@@@@@@@@@@@@@000000000000000", "@@@@@@@@@@@@@@@@@@@@@@@@@@0000B222::::::::::::::::::::88888888880000@@@@@@@@@@@@BBB1111111111010001AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA1000888888888000000@@@@@@@@@@@000000BBBBBBBBB2222222222222222BBBBBBBBB::::::::::::::::::::88888888888000@@@@@@@@@@@B22111111AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA11111AAA988888888888880000@@@@@@@@@@@@BBBBBBBBBBBBBBBBB2222222222222222BBBBBBBBB222222222222::::::::222BBBBBBBBB@@@@@@00000000008888880000B11AAAABBBBBB22222222222222200AAAAAAAAAAAAAAAAAA11111111111111111AAAAAAAAA1111111111111111AAAAAAAAA1AAA1111AAAAA1111AAA988888888888880000@@@@@@@@@@@@BBBBBBBBBBBBBBBBB2222222222222222BBBBBBBBB2222222222222222BBBBBBBBB2222222222222222BBBBBBBBB2222222222222222BB::::::::::::222BBBBB@@@@@@@@@@@2188888988888810AAA11BBBBBB222222222AAAAAAAAAAAAAAAAAAAAAAAAAA1111999999999999999999998801111111A11111999BB9BB9B9BB9BB9999999999999BBBBBBB999A@A010101010:::::::::::::::::::22222B@BBBB@@@@@@@000888888111111AAAAAAA1110000000011111111AAAAAAAA11111111111111111AAAAAAAAAAAAA1111AAAAA9888888888880000@@@@@@@@@@@@@@@@@000000000000000"}
atr_lvs = "12"
btn0 = btn
function btn(i)
if atr and i then return atr>>i&1>0 end
return btn0(i)
end
function start_attract()
srand(atr_seed)
atr_n = atr_n % #atr_tapes + 1
atr_tape = atr_tapes[atr_n]
mode, atr, atr_i, atr_c = "play", 0, 0, atr_card
poke(0x5f2c, 3)
new_run()
lvl = ord(atr_lvs, atr_n) - 48
start_stage()
end
function end_attract()
atr = nil
poke(0x5f2c, 0)
mode, title_t, adv_lock, hs_show = "title", 0, true, true
play_music(music_theme)
srand(t())
title_sky()
end
function abandon()
if hs_rank(score_hi, score) then start_entry() else end_attract() end
end
function draw_bd()
draw_sky()
draw_clouds()
rectfill(0, 34, 63, 50, 0)
sspr(flr(atr_c/4)%2*8, 8, 8, 8, 22, -3, 20, 20)
sspr(32, 8, 8, 8, 22, 12, 20, 20)
print("\^w\^tbee day", 4, 38, 10)
end
function update_title()
title_t += 1/30
if advance() then
mode = "play"
new_run()
elseif title_t > (hs_show and atr_hs or atr_idle) then
if hs_show then
hs_show = nil
elseif btn0() == 0 then
start_attract()
end
title_t = 0
end
end
function outp(s, x, y, c)
print(s, x-1, y, 0)
print(s, x+1, y, 0)
print(s, x, y-1, 0)
print(s, x, y+1, 0)
print(s, x, y, c)
end
function draw_title()
draw_sky()
draw_clouds()
if title_t % 1 > 0.25 then
print("press button to start", 23, 103, 0)
print("press button to start", 22, 102, 7)
end
if hs_show then
outp("\^w\^tv16 high scores", 20, 17, 10)
for i=1,min(5,1+title_t*3) do
local hi, lo, a, b, c = hs_get(i)
local s = i.." "..((hi > 0 or lo > 0) and chr(96+a)..chr(96+b)..chr(96+c)
.." "..fmt_score(hi, lo) or "--- 0")
local x = 64 - #s*2
print(s, x+1, 42+i*11, 0)
print(s, x, 41+i*11, i==1 and 10 or 7)
end
return
end
local bob = sin(title_t*0.4)*2
local wf = flr(title_t*8) % 2
sspr(32, 8, 8, 8, 48, 54+bob, 32, 32)
sspr(wf*8, 8, 8, 8, 48, 30+bob, 32, 32)
for i=1,7 do
local g = "\^w\^t"..sub("bee day", i, i)
outp(g, 28+i*8, 10+sin(title_t*0.35+i*0.06)*2, 10)
end
end
entry = nil
function start_entry()
entry = {
rank = hs_rank(score_hi, score),
slot = 1,
ch = {1, 1, 1},
hi = score_hi,
lo = score,
t = 0
}
mode = "entry"
idle_t = min(idle_t, atr_ent - atr_cue)
end
function update_entry()
local e = entry
e.t = (e.t + 1) % 16
if btnp(2) then e.ch[e.slot] = e.ch[e.slot] % 26 + 1 end
if btnp(3) then e.ch[e.slot] = (e.ch[e.slot] + 24) % 26 + 1 end
if btnp(0) then e.slot = max(1, e.slot - 1) end
if btnp(1) then e.slot = min(3, e.slot + 1) end
local a = advance()
if a and e.slot < 3 then
e.slot += 1
elseif a or idle_t > atr_ent then
hs_insert(e.rank, e.hi, e.lo, e.ch[1], e.ch[2], e.ch[3])
entry = nil
mode, title_t, hs_show = "title", 0, true
title_sky()
sfx(-1, fanfare_chan)
play_music(music_theme)
end
end
function draw_entry()
local e = entry
draw_sky()
draw_clouds()
rectfill(14, 28, 113, 97, 0)
rect(14, 28, 113, 97, 10)
local h = e.rank == 1 and "new top score!" or "you made the board!"
pc(h, 34, 10)
pc("score "..fmt_score(e.hi, e.lo), 44, 7)
print("rank "..e.rank, 52, 52, 6)
for i=1,3 do
local x = 46 + (i-1)*14
local col = i == e.slot and 7 or 6
print("\^w\^t"..chr(96 + e.ch[i]), x, 62, col)
if i == e.slot and e.t % 16 < 10 then
line(x, 75, x+6, 75, 10)
end
end
print("arrows pick the letters", 18, 84, 5)
print("z or x confirm", 36, 91, 5)
end

__gfx__
0000000000aaaa000b0b0b0b777777770000000000000000000aa0000007700000777700007700000000770030033003000bb000000330000005500000000000
00000000000000000b0b0b0b77777770000000000000000000a00a000077770007777770077777000077777033033033000bb000000330000055550000000000
007007000aaaaaa0444444447777770000aaaaa0007777700a0000a0077777707777777777777770077777773303303300bbb000000330000005500000000000
000770000000000044444444777770000aaaaaaa07777777a000000a07777770777777777777777777777777033333300b0bb00000033000057777a0057777a0
000770000aaaaaa044444444777700000aaaaaa007777770a000000a7777777707777770777777777777777700333300000bb000000330000577777a0577777a
007007000000000044444444777000000aaaaa00077777000a0000a07777777707777770777777700777777700333300000bbb00000330000077770000777700
0000000000c00c00444444447700000000aaa0000077700000a00a000777777000777700077777000077777000033000000bb0b0000330000000000000055000
000000000008800044444444770000000000000000000000000aa0000077770000077000007700000000770000033000000bb000000330000000000000555500
0000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000b30000000660000660000000aa00000000000
0000000000000000000000000000000000a5a500005a5a0000a5a500005a5a0000a5a500005a5a0000000000000b3000000077000077000000aaaa0000000000
000000000000000000000000000000000a5a5c5cc5c5a5a00a5a5c5cc5c5a5a00a5a5c5cc5c5a5a0000000000bbb300000007700007700000aaaaaa000b00b00
000000000000000000000000000000005a5a55555555a5a55a5a55555555a5a55a5a55555555a5a500bbbb00000b30000000998800009988aaaaaaaa0b3bb3b0
000000000000000000000000000000000a5a55555555a5a00a5a55555555a5a00a5a55555555a5a00b3333b0000b30004999998849999988aaaaaaaa0b3333b0
7777700000000000000777770000000000a5a550055a5a0000a5a550055a5a0000a5a550055a5a00b333333b000b33b000770000000077000aaaaaa000b33b00
070007000777770000700070007777700050050000500500000500500500500000000000000000000bb33bb0000b3000007700000000770000aaaa00000bb000
0070070000700700007007000070070000550550055055000005505555055000000000000000000000000000000b30000066000000006600000aa00000000000
00004000cc0000cc00c00c00000b300000aaaa0000bbbb000088880000bbbb0000cccc0000bbbb00a00aa00aa000000a8008800880000008e00ee00ee000000e
000f4400ccc00ccc00cc0cc000b300000aaaaaa00baaaab0088888800b8888b00cccccc00bccccb0a0aaaa0a0a0000a08088880808000080e0eeee0e0e0000e0
00f445400cc88cc000cccc000bb30000aaaaaaaabaaaaaab88888888b888888bccccccccbccccccbaaaaaaaa0aa11aa08888888808811880eeeeeeee0ee11ee0
0f4445400cc88cc000c88c00000b3000aaaaaaaabaaaaaab88888888b888888bccccccccbccccccbaaaaaaaa0a1111a08888888808111180eeeeeeee0e1111e0
0f44455000c88c00000880000000b300aaaaaaaabaaaaaab88888888b888888bccccccccbccccccbaaaaaaaa0a1111a08888888808111180eeeeeeee0e1111e0
0044450000088000000880000000b33baaaaaaaabaaaaaab88888888b888888bccccccccbccccccb0aaaaaa00a1111a008888880081111800eeeeee00e1111e0
000450000000000000000000000b30000aaaaaa00baaaab0088888800b8888b00cccccc00bccccb000aaaa0000aaaa00008888000088880000eeee0000eeee00
000000000000000000000000000b300000aaaa0000bbbb000088880000bbbb0000cccc0000bbbb00000220000001100000011000000110000005500000011000
00000000000000000000000060606000a004400a00000000800440080000000060044006000000000a0aa0a0000000000e0ee0e0000000000606606000000000
00000000bb3000000000000606060600aa0440aa0a0000a0880440880800008066044066060000600aaaaaa0000aa0000eeeeee0000ee0000666666000066000
0000000bbb3000000000000060606000aaaaaaaa00a11a0088888888008118006666666600611600aaaaaaaa00a11a00eeeeeeee00e11e006666666600611600
0000000bbb3000000000000606060000aaaaaaaa0a1111a088888888081111806666666606111160aaa11aaa0a1111a0eee11eee0e1111e06661166606111160
000000bbb300000000000000606000000aaaaaa00a1111a008888880081111800666666006111160aaa11aaa0a1111a0eee11eee0e1111e06661166606111160
0000bbbb330000000000bbbb0000000000aaaa000a1111a000888800081111800066660006111160aaaaaaaa0a1111a0eeeeeeee0e1111e06666666606111160
0000b1bbb30000000000b1bbb0000000000aa00000a11a00000880000081180000066000006116000aaaaaa000a11a000eeeeee000e11e000666666000611600
6666bbbbbbbb00006666bbbbbbbb0000000aa000000aa00000088000000880000006600000066000000aa000000aa000000ee000000ee0000006600000066000
000088bbbbbbb300000088bbbbbbb300030000300300003000000000000000000000000000000000000000000000000000000000000000000000000000000000
0000886bbbbb33300000886bbbbb33303a3003a33333333303000030000000000000000000000000000000000000000000000000000000000000000000000000
0000066bbbb333300000066bbbb3333033333333333333333a3003a3000000000000000010000000000010000000000000000000000000000000000000010000
0000006bbb3333000000006bbb333300333333333333333333333333000000000000000010000000000001000000000000000000000000000000000000010000
00000066b333000000000066b33300003bbbbbb33bbbbbb338888883000000000000000010000000000001000000000000100000000001000000000000100000
000000000000000000000006060600003bbbbbb33bbbbbb338888883000000000000000010000000000000100000000000010000000010000000000000100000
0000000000000000000000006060600033bbbb3333bbbb3333333333000000000000000010000000000000100000000100001000000100001000000000100000
00000000000000000000000000000000330330333303303333033033000000000000000010000000000000010000011000000100000100000110000001000000
00000000000000000000000000000000000000000000000003333330033333300000000111000000000000011101100000000011111000000001100111000000
00000000000000000333333003333330033333300333333003777730037777300000001111100000000000111110000000000011111000000000011111100000
00000000000000000377773003777730033333300333333003711730037117301111111111111111000000111110000000000011111000000000001111100000
00000000000000000371173003711730033333300333333003711730037117300000001111100000000001111110000000000011111000000000001111110000
00000000000000000371173003711730031111300311113003777730037777300000000111000000001110011100000000000111111000000000000111001100
00000000000000000377773003777730033333300333333000333333333333000000000111000000110000011100000000001001110100000000001111000011
00000000000000000033333333333300003333333333330003333333333333300000000111000000000000011110000000010001110010000000001111000000
00000000000000000333333333333330033333333333333003222222222222300000000111000000000000011110000000100001110001000000010111000000
00000000000000000311111111111130031111111111113003888888888888300000000111000000000000011101000000000001110000000000010111000000
00000000000000000333333333333330033333333333333038888888888888830000000111000000000000011101000000000001110000000000100111000000
00000000000000003333bbbbbbbb33333333bbbbbbbb333338888888888888830000001111100000000000111110000000000011111000000000001111100000
0000000000000000333bbbbbbbbbb333333bbbbbbbbbb33303888888888888300000001111100000000000111110000000000011111000000000001111100000
000000099900000033bbbbbbbbbbbb3333bbbbbbbbbbbb3303222222222222300000001111100000000000111110000000000011111000000000001111100000
000000099900000033bbbbbbbbbbbb3333bbbbbbbbbbbb33033bbbbbbbbbb3300000001111100000000000111110000000000011111000000000001111100000
00000044444000003333bbbbbbbb33333333bbbbbbbb333333bbbbbbbbbbbb330000000000000000000000000000000000000000000000000000000000000000
00000044444000000330003333000330033000333300033003300033330003300000000000000000000000000000000000000000000000000000000000000000
00000999999900000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000999999900000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00004444444440000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00004444444440000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00099990a09999000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00099990009999000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
e1000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000e1
e1000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000e1
e1000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000e1
60000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000060
60000000000000500000000000000000000000830000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000060
60000000000000000000000000000000000000b10000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00008300000000000000000000000000000000000000000000004300000000000000000000000000000000000000000000000000000000000000000000000060
60000000000000000000000000000000000000b10000000000000000000000000000000000000000000000000000000000004300000000000000000000000000
0000b10000005000000000000000000000000000000000000000b100000000000000000000000000000000000000000000000000000000000000000000000060
60000000000000000000000000000000000000b1000000000000000000000000000000000000000000000000000000000000b100000000000000000000000000
0000b10000000000000000000000000000000000000000000000b100000000000000000000630000000000000000000000000000000000000000000000000060
60000000000000000000000000000000000000b1000000000000000000000000000000000000000000000000000000000000b100000063000000000000000000
0000b10000000000000000000000000000000000000000000000b100000000000000000000b10000000000000000000000000000000000000000000000000060
60000000000000000000000063000000000000b1000000000000000000000000000000000000000000000000000000000000b1000000b1000000000000000000
0000b10000000000000000000000000000000000000000000000b100000000000000000020202000000000000000000000000000000000000000000000000060
600000000000000000000000b1000000000000b1000000000000000043000000000000630000000000000000000000000000b1000000b1000000000000000000
0000b10000000000000000000000000000000000000000000000b100000000000000000000000000000000000000000000000000000000000000000000000060
600000000000000043000000b1000000000000b10000000000000000b1000050000000b10000000000000000000000830000b1000000b1000000000000000000
0000b10000000000000000000000000000000000000000000000b100000000000000000000000000000000000000500000000000830000000000000000000060
6000000000000000b1000000b1000000000000b1000000000000002020200000000020202000000000000000000000b10000b1000000b1000000000000000000
0000b10000000000000000000000000000000000000000000000b100000000000000000000000000000000000000000000000000b10000000000000000000060
6000000000000000b1000000b1000000000000b1000000000000000000000000000000000000000000000000000000b10000b1000000b1000000000000000000
0000b10000000000000000000000000000000000000000000000b100000000000000000000000000002020000000000000000000b10000000000000000000060
60202000000000a1b1a100a1b1a100002000a1b1a10000002000a100000000a10000000000a10000200000000000a1b1a1202020202020200000a10000000000
00a1b1a100000000202020000000a100000000000000000000a1b1a100002020200000000000000000202000000000a1000000a1b1a100002000000000202060
20202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020
20202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020
e1000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000e1
e1000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000e1
e1000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000e1
60000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000060
60000000000000500000000000000000000000e30000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
0000000000000000000000000000000000000000000000000000000000a300000000000000000000000000000000000000000000000000000000000000000060
6000000000000000000000000000000000000032000000000000000000000000000000000000000000000000000000e300000000000000000000000000000000
00000000000000000000000000000000000000000000000000000000003200000000000000000000000000000000000000000000000000000000000000000060
60000000000000000000000000000000000000320000000000000000000000000000000000000000005000000000003200000000000000000000000000000000
00000000000000000000000000000000e30000000000000000000000003200000000000000000000000000000000000000000000000000000000000000000060
600000000000000000000000000000000000003200000000000000000000a3000000000000000000000000000000003200000000000000000000000000000000
00005000000000000000000000000000320000000000000000000000003200000000000000000000000000000000000000000000000000000000000000000060
6000000000000000000000000000000000000032000000000000000000f132f10000000000000000000000000000003200000000000000000000a30000000000
000000000000000000000000000000f132f100000000000000000000003200000000000000000000c30000000000000000000000000000000000000000000060
600000000000000000000000c3000000000000320000000000000000002020200000000000000000000000000000003200000000000000000000320000000000
000000000000000000000000000000202020000000000000000000000032000000000000000000f132f100000000500000000000000000000000000000000060
6000000000000000000000003200000000000032000000000000000000000000000000000000c3000000002020200032000000000000000000f132f100000000
202020000000c3000000000000000000000000000000000000000000003200000000000000000020202000000000000000000000000000000000000000000060
6000000000000000a300000032000000000000320000000020202000000000000000000000003200000000000000003200000000000000000020202000000000
00000000000032000000000000000000000000000000202020000000003200000000000000000000000000000000000000000000e30000000000000000000060
60000000000000003200000032000000000000320000000000000000000000000000202020003200000000000000003200000000202020000000000000000000
00000000000032002020200000000000000000000000000000000000003220202000000000000000000000000000002020200000320000000000000000000060
60000000000000003200000032000000000000320000000000000000000000000000000000003200000000000000003200000000000000000000000000202000
00000000000032000000000000000000000000000000000000000000003200000000000000000000000000000000000000000000320000000000000000000060
60202000000000f132f100f132f100002000f132f100000000000000000000000000000000f132f1000000002020f132f1000000000000000000000000202000
0000000000f132f10000002020000000000000000000000000000000f132f10000000020200000000000000000000000000000f132f100000000000000202060
20202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020
20202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020
__label__
11111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111
11111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111
11177117711771777177711111111177711111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111
11711171117171717171111711111171711111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111
11777171117171771177111111111171711111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111
11117171117171717171111711111171711111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111
11771117717711717177711111111177711111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111
11111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111
11111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111
11111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111
11aaa1aaa1aaa1aaa111111111aa1111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111
111a111a11aaa1a1111a1111111a1111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111
111a111a11a1a1aa11111111111a1111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111
111a111a11a1a1a1111a1111111a1111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111
111a11aaa1a1a1aaa111111111aaa111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111
11111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111
11111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111
11111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111
11b1b1bbb111b1b1b1bbb11111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111
11b1b1b1b11b11b1b1b1b11111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111
11bbb1b1b11b11bbb1b1b11111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111
1111b1b1b11b1111b1b1b11111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111
1111b1bbb1b11111b1bbb11111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111
11111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111
11111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111
11111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111
11111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111
11111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111
11111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111
11111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111
11111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111
11111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111
11111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111
11111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111
11111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111
11111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111
11111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111
11111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111
11111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111
11111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111
111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111eeee1111111111111111
11111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111eeeeee111111111111111
1111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111eeeeeeee11111111111111
1111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111eeeeeeee11111111111111
11111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111eeeeee111111111111111
11111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111eeeeee111111111111111
111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111eeee1111111111111111
1111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111ee11111111111111111
1111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111ee111111cccc111111ee11111111
111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111eeeee111cccccc111eeeee1111111
11111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111eeeeeee1cccccccc1eeeeeee111111
11111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111eeeeeeeecccccccceeeeeeee111111
11111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111eeeeeeeecccccccceeeeeeee111111
11111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111eeeeeee1cccccccc1eeeeeee111111
111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111eeeee111cccccc111eeeee1111111
1111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111ee111111cccc111111ee11111111
1111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111ee11111111111111111
111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111eeee1111111111111111
11111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111115511111111111eeeeee111111111111111
11111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111155551111111111eeeeee111111111111111
1111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111551111111111eeeeeeee11111111111111
1111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111157777a11111111eeeeeeee11111111111111
11111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111577777a11111111eeeeee111111111111111
111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111111777711111111111eeee1111111111111111
111111111111111111111111111111111111111111111111111111111111eeee111111111111111111111111111111111111111111111bb11111111111111111
11111111111111111111111111111111111111111111111111111111111eeeeee11111111111111111111111111111111111111111111bb11111111111111111
1111111111111111111111111111111111111111111111111111111111eeeeeeee111111111111111111111111111111111111111111bbb11111111111111111
1111111111111111111111111111111111111111111111111111111111eeeeeeee11111111111111111111111111111111111111111b1bb11111111111111111
11111111111111111111111111111111111111111111111111111111111eeeeee11111111111111111111111111111111111111111111bb11111111111111111
11111111111111111111111111111111111111111111111111111111111eeeeee11111111111111111111111111111111111111111111bbb1111111111111111
111111111111111111111111111111111111111111111111111111111111eeee111111111111111111111111111111111111111111111bb1b111111111111111
1111111111111111111111111111111111111111111111111111111111111ee1111111111111111111111111111111111111111111111bb11111111111111111
1111111111111111111111111111111111111111111111111111ee1111118888111111ee1111111111111111111111111111111111111bb11111111111111111
111111111111111111111111111111111111111111111111111eeeee1118888877777eeee111111111111111111111111111111111111bb11111111111111111
11111111111111111111111111111111111111111111111111eeeeeee1888888871ee7eeee1111111111111111111111111111111111bbb11111111111111111
1111111111111111111111111111111111111111118888811aaaaaeeee8888888875a7eeee111111111111111111111111111111111b1bb11111111111111111
111111111111111111111111111111111111111118888888aaaaaaaeee8888888a5a5c5cee11111111111111111111111111111111111bb11111111111111111
11111111111111ccccc11111111111111111111118888881aaaaaaeee18888885a5a5555ee11111111111111111111111111111111111bbb1111111111111111
1111111111111ccccccc1111111111111111111118888811aaaaaeee111888888a5a5555e111111111111111111111111111111111111bb1b111111111111111
1111111111111cccccc1111111111111111ccccc118881111aaaee111111888811a5a55e1111111111111111111111111111111111111bb11111111111111111
1111111111111ccccc1111111111111111ccccccc11111111111111111111ee1111111111111111111111111111111111111111111111bb11111111111111111
11111111111111ccc11118888811111111cccccc11111111111111111111eeee111111111111111111111111111111111111111111111bb11111111111111111
1111111111111111111188888881aaaaa1ccccc11111111111111111111eeeeee1111111111111111111111111111111111111111111bbb11111111111111111
111111111111111111118888881aaaaaaa1ccc111111111111111111111eeeeee111111111111111111111111111111111111111111b1bb11111111111111111
111111111111111111118888811aaaaaa1111111111111111111111111eeeeeeee1111111111111111111111111111111111111111111bb11111111111111111
111111111111111111111888111aaaaa11111111111111111111111111eeeeeeee1111111111111111111111111111111111111111111bbb1111111111111111
1111111111111111111111111111aaa1111111111111111111111111111eeeeee11111111111111111111111111111111111111111111bb1b111111111111111
111111111111111111111111111111111111111111111111111111111111eeee111111111111111111111111111111111111111111111bb11111111111111111
d111d111d111d111d111d111d111d111d111d111d111d111d111d111d111dbb1d111d111d111d111d111d111d111d111d111d111d111dbb1d111d111d111d111
11d111d111d111d111d111d111d111d111d111d111d111d111d111d111d11bb111d111d111d111d111d111d111d111d111d111d111d11bb111d111d111d111d1
1d111d111d111d111d111d111d111d111d111d111d111d111d111d111d11bbb11d111d111d111d111d111d111d111d111d111d111d11bbb11d111d111d111d11
111d111d111d111d111d111d111d111d111d111d111d111d111d111d111b1bbd111d111d111d111d111d111d111d111d111d111d111b1bbd111d111d111d111d
d111d111d111d111d111d111d111d111d111d111d111d111d111d111d111dbb1d111d111d111d111d111d111d111d111d111d111d111dbb1d111d111d111d111
11d111d111d111d1222222222222222111d111d111d111d111d111d111d11bbb11d111d111d111d111d111d111d111d111d111d111d11bbb11d111d111d111d1
1d111d111d122222222222222222222222221d111d111d111d111d111d111bb1bd111d111d111d111d111d111d111d111d111d111d111bb1bd111d111d111d11
111d111222222222222222222222222222222222111d111d111d111d111d1bbd111d111d111d111d111d111d111d111d111d111d111d1bbd111d111d111d111d
1d1d222222222222222222222222222222222222222d1d1d1d1d1d1d1d1d1bbd1d1d1d1d1d1d1d1d1d1d1d1d1d1d1d199aa99d1d1d1d1bbd1d1d1d1d1d1d1d1d
2222222222222222222222222222222222222222222222d1d1d1d1d1d1d1dbb1d1d1d1d1d1d1d1d1d1d1d1d1d1d1d1d9aaaa91d1d1d1dbb1d1d1d1d1d1d12222
2222222222222222222222222222222222222222222222221d1d1d1d1d1dbbbd1d1d1d1d1d1d1d1d1d1d1d1d1d1d199aaaaaa99d1d1dbbbd1d1d1d1222222222
22222222222222222222222222222222222222222222222222d1d1d1d1dbdbb1d1d1d1d1d1d1d1d1d1d1d1d1d1d1d9aaaaaaaa91d1dbdbb1d1d2222222222222
22222222222222222222222222222222222222222222222222221d1d1d1d1bbd1d1d1d1d1d1d1d1d1d1d1d1d1d1d19aaaaaaaa9d1d1d1bbd1222222222222222
222222222222222222222222222222222222222222222222222221d1d1d1dbbbd1d1d1d1d1d1d1d1d1d1d1d1d1d1d99aaaaaa991d1d1dbbb2222222222222222
2222222222222222222222222222222222222222222222222222222d1d1d1bbdbd1d1d1d1d1d1d1d1d1d1d1d1d1d1999aaaa999d1d1d2bb2b222222222222222
22222222222222222222222222222222222222222222222222222222ddd1dbb1ddd1ddd1ddd1ddd1ddd1ddd1ddd1d9999aa99991dd222bb22222222222222222
2222222222222222222222222222222222222222222b2b2b2b2b2b2b2bdb1bdb1bdb1bdb1bdb1bdb1bdd1ddd1d9a9aa999999aa999222bb22222222222222222
2222222222222222222222222222222222222222222b2b2b2b2b2b2b2b2b2b2b2b2b2b1bdb1bdb1bdb1ddd1ddd99a99a9999a99a99222bb22222222222222222
2222222222222222222222222222222222222222224444444444444444444444444444444444444444ddd1ddd19a9999a99a9999a922bbb22222222222222222
2222222222222222222222222222222222222222224444444444444444444444444444444444444444d1ddd1dda999999aa999999a2b2bb22222222222222222
2222222222222222222222222222222222222222224444444444444444444444444444444444444444dddddddda999999aa999999a222bb22222222222222222
22222222222222222222222222222222222222222244444444444444444444444444444444444444442ddddddd9a9999a99a9999a9222bbb2222222222222222
22222222222222222222222222222222222222222244444444444444444444444444444444444444442222222299a99a9999a99a99222bb2b222222222222222
222222222222222222222222222222222222222222444444444444444444444444444444444444444422222222999aa999999aa999222bb22222222222222222
222222222222222222222222222b2b2b2b2b2b2b2b2b2b2b2b2222222222222222222222222222222222222222999aa944499aa999222bb22222222222222222
222222222222222222222222222b2b2b2b2b2b2b2b2b2b2b2b222222222222222222222222222222222222222299a9944444a99a99222bb22222222222222222
2222222222222222222222222244444444444444444444444422222222222222222222222222222222222222229a9944aaa44499a922bbb22222222222222222
222222222222222222222222224444444444444444444444442222222222222222222222222222222222222222a9994aaaaa44999a2b2bb22222222222222222
222222222222222222222222224444444444444444444444442222222222222222222222222222222222222222a9994aaaaa44999a222bb22222222222222222
2222222222222222222222222244444444444444444444444422222222222222222222222222222222222222229a994aaaaa4499a9222bbb2222222222222222
22222222222222222222222222444444444444444444444444222222222222222222222222222222222222222299a944aaaa449a99222bb2b222222222222222
222222222222222222222222224444444444444444444444442222222222222222222222222222222222222222999a44aaaa44a999222bb22222222222222222
4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b
4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b4b
44444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444
44444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444
44444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444
44444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444
44444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444
44444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444444
__gff__
000001000202040000000000000000000000000000000000000000000000040000000000a8008800c800a8008800e80000000000a80088006800a800e800680000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
0000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
__map__
1e0000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000001e
1e0000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000001e
1e0000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000001e
0600000000000000000000000000000000000000000000000000000008000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000008000000000000000000000000000000000000000000000000000000000000000000000000000000000000000006
06000000000000000002020202020202000000000000000000000009240a00000000000000000000000000000000000000000008000000000000000000000000000000000000000000000008000000000009240a0000000000000000000000000000000000000000000000000000000000000000000000000000000000000006
060000000000000000000000000000000000000000000000000000000700000000000000000000000500000000000000000009280a00000000000000000000000000000000000000000009280a000000000007000000000000000000000000000000000800000000000000000000000000000000000000000000000000000006
060202020202020200000000000000000000000000000000000000000c00000000000000000000000000000000000000000000070000000000000000000000000000000000000000000000070000000000000c00000000000000000000000000000009280a000000000000000800000000000000000000000000000000000006
060000000000000000000000000000000000000202020000000000000c000000000000000000000000000000000000000000000c00000000000000000000000000000000080000000000000c0000000000000c00000005000000000000000000000000070000000000000009240a000000000800000000000000000000000006
0600000000000000000202020202020202020202000202020202020202020202020202020202020202020200000700000000000c00000000080000000000000000000009260a00000000000c0000000000000c000000000000000000000800000000000c0000000000000000070000000009260a000000000000000000000006
060202020202000000000000000000000000000000000000000000000000000000000000000000000000000009260a000000000c00000009240a00000000000000000000070000000000000c0000000000000c00000000000000000009260a000000000c00000000000000000c00000000000700000000000000080000000006
0600000000000000000000000000000000000000000500000000000000000000000000000000000000000000000800000000000c000000000700000000000000000000000c0000000000000c0000000000000c000000000000000000000700000000000c00000000000000000c00000000000c00000000000009280a00000006
0600000000000000000000000000000000000000000000000000000000000000000000000000000000000000000c00000000000c000000000c00000000000000000000000c0000000000000c0000000000000c000000000000000000000c00000000000c00000000000202020202020200000c00000000000000070000000006
0602020202020200000002020202020200000000000000000000000000000000000000000000000000000000000c00000000000c000000000c0000000000000000000202020202000000000c0000000000000c000000000000000000000c00000000000c00000000000000000000000000000c000000000000000c0000000006
0603000000000000000000000000000000000000000000000000000000000000000000000000000000000000000c00000000000c000000000c0000000000000000000000000000000000000c0000000000000c000000000000000002020202020000000c00000000000000000000000000000c000005000000000c0000000006
0602020000000000000000000000000002020200000000000000000000000002020200000000000000000000000c02020200000c000000000c0000000002020200000000000000000000000c0202020000000c000000000000020202000000000000000c000000020202000000000000000202020000000000000c0000000006
0202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202
1e0000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000001e
1e0000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000001e
1e0000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000001e
0600000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000006
060000000000000500000000000000000000002a00000000000000000000000000000000000000000000000000000000000000000000000500000000000000000000000000002e000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000006
060000000000000000000000000000000000000d00000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000d00000000002a0000000000000000000000000000000000000000000000002e0000000000000000000000000000000000000000000000000006
060000000000000000000000000000000000000b000000000000000000000000002c0000000000000000000000000000000000000000000000000000000000000000000000000d00000000000d0000000000000000000000000000000000000000000000000d00000000000000000000000000002c0000000000000000000006
0600000000000000000000000000000000020202020202000000000000000000000d0000000000000000000000000000000000000000000000000000000000000000000000000d00000000000b0000000000000000000000000000000000000000000000000b00000000000000000000000000000d0000000000000000000006
0600000000000000000000000000000000000000000000000000000000000000000b00000000000000000000000000000000000000000000000000002c0000000000000000000d000000020202020200000000000000000000002c000000000000000002020202020000000000000000000000000b0000000000000000000006
06000202020202000000000000002e00000000000000000000000000000000020202020200000000000000000000000000002a0000000000000000000d0000000000000000000d000000000000000000000000000500000000000d00000000000000000000000000000000000000000000000202020202000000000000000006
060000000000000000002a0000000d00000000000000000000000000000000000000000000000000000000000000000000000d0000000000000000000b0000000000000000000d000000000000000000000000000000000000000b00000000000000000000000000000000000000000000000000000000000000000000000006
060000000000000000000d0000000d00000000000000000000000000000000000000000000000000000000002e00000000000d000000000000000202020202000000000000000d000000000000000000000000000000000002020202020000000000000000000000000000000000000000000000000000000000000000000006
060000000000000000000d0000000d00000000000000000000000000000000000000000000000000000000000d00000000000d000000000000000000000000000000000000000d000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000005000000000006
060300000000000000000d0000000d00000000000000000000000000000000000000000000000000000000000d00000000000d000000000000000000000000000000000000000d000000000000000000000000000000000000000000000000000202000000000000000000000000000000000000000000000000000000000006
060202000000000000000b0000000b00000000000b000000020202000b00000000000000000b0000000000000b00020200000b000000000000000000000000000000000b00000b000b000000000000000202020000000b00000000000000000202020200000000000b000000020202000b00000000000000000000000b000006
0202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202020202
__sfx__
000800001855000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
000800001a55000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
000800001c55000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
000800001f55000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
000800002455000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00060000206601a6501464024446284462c4360000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
000800001c26016260102500a25300000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
000700000c55010550135501855018540185300000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
000700001c55020550245602454000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
000900001403000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00060000185501c550205502456028560285400000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
0006000024560285602c5603056030540305200000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
000a000018360123600c3500635003343000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
000900001e65013550185601c5601f5602457024560284662b4450000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
000b00001e650245601f5601b550185501655016540124460f4330000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
00070000286142d624105341354116541165351651500000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
000a0000346702c65528472284722847222472224722247226472264722647220472204722047223472234721d4721d4721c47316463102621026210252102451023510225000000000000000000000000000000
000400002f43023410000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
000a00001c5501c550235502354028540285350000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
000a00001c5501f550235502655028560285622855228545000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
000c000023460284602b4602e4602f4702f4702f47200000325703457034572345723456234555345450000000000000000000000000000000000000000000000000000000000000000000000000000000000000
000a000010756167561c756227561c76622766287662e766285662b5662f566345662b5762f576345763757634570345723457234562167621675210752107423456034555345453452500000000000000000000
001000001013000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
001000001013000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
001000001016010160101650000000000000000000010160000000000000000131601316013165151501615010160101601016500000000000000010160000001a1601a165000000000017150000001614017150
001000001016010160101650000000000000001016000000000000000000000131601316013165151501615010160101601016500000000000000010160000001316013165000000000010150000001315015150
0010000015160151601516500000000000000000000151600000000000000001816018160181651a1501b1501516015160151650000000000000001516000000131601316500000000001a150000001614017150
001000001016010160101650000000000000000000010160000000000000000131601316013165151501615010160101601016500000000000000010160000001a1601a165000000000000000000001715017150
001000001c26023260000001c25000000000001c2600000000000000001f260262600000000000212502225028360283650000000000000000000000000263502836028360283550000000000000002234023340
001000001c26023260000001c2500000000000000001c260000000000021260282600000000000212502225028360283650000000000000000000000000233502136021360213550000000000000001f34021340
0010000021260282600000021250000000000021260000000000000000242602b260000000000026250272502d3602d36500000000000000000000000002b3502d366343662d3662835600000000002234023340
001000001c26023260000001c25000000000001c2600000000000000001f260262600000000000212502225028360283650000000000000000000000000263500000000000000000000000000000000000000000
0010000014073000002e6200000024650000002e6201407300000000002e6201406324650000002e6200000014073000002e620000002465000000140630000014073000002e6200000024650000002e62000000
0010000014073000002e620000002465000000140732e62000000000002e6201406324650000002e6200000014073000002e620000002465000000140630000014073000002e6200000024650000002e6402e630
0010000014073000002e6200000024650000002e6201407300000000002e6201406324650000002e6200000014073000002e620000002465000000140630000014073000002e6200000024650000002e62000000
0010000014073000002e6200000024650000002e6201407300000000002e6201406324650000002e6200000014073000002e620000002465000000140630000028650266302465022630206501e6301c6501a640
000c00001016500000101650000010165000001016500000101650000013165000001316500000151651616010165000001016500000101650000010165000001a165000001a1650000017165000001616017160
000c00001016010150171601715010160101501716017150101601015013160131501a1601a150171601616010160101501716017150101601015017160171501516015150161601615017160171501616017160
000c00001c260232601c250000001c260232601c250000001f260262601f2500000021260282602226023260284602846028452000001c4601c460234602646028460284602f4602f4622b460000002246023460
000c00001c260232601c250000001c260232601f26026260212602826021250000002226029260232602a2602f4602f4602f4622f4522d4602b46028460264602846028460214602146023460000002246023460
000c0000140732e6202e6200000024650000002e6201407314073000002e6201406324650000002e6201406314073000002e620000002465000000140631406314073000002e6200000024650000002e62024630
000c000014073000002e6200000024650000002e62014073140732e6202e6201406324650000002e62014063140732e6202e6202e620246502e620140632e620140732e620246502e62024650246302465024630


__music__
01 181c2040
00 191d2140
00 1a1e2240
02 1b1f2340
01 24262840
02 25272940
