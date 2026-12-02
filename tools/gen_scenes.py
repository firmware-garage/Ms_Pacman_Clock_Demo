#!/usr/bin/env python3
"""Ms. Pac-Man gag cutscenes -> animated frame lists for the 64x32 screen test.

Sprites, palette and key-frame layouts are copied from pacman_clock_mockup/gags.py
(the approved mockups). This script animates each of the 14 gags on a 50 ms tick,
merges identical consecutive frames into one frame with a longer hold, and writes:

  src/scenes_data.h      palette, scene table, frame table, RLE pixel stream (flash)
  test/host/expected.h   CRC32 of every decoded frame, for the host decode test
  previews/*.gif         one animated preview per scene (scale 6, corner clock drawn)
  previews/contact.png   one late key frame of each scene, for a quick look

Run from the project root:  python3 tools/gen_scenes.py
"""
import math, os, random, sys, zlib
from PIL import Image, ImageDraw

W, H = 64, 32
TICK = 50  # ms per animation tick (20 fps). Holds are multiples of this.
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# ---------------------------------------------------------------- fonts (3x5)
SM = {
 '0':["###","#.#","#.#","#.#","###"],'1':[".#.","##.",".#.",".#.","###"],'2':["###","..#","###","#..","###"],
 '3':["###","..#",".##","..#","###"],'4':["#.#","#.#","###","..#","..#"],'5':["###","#..","###","..#","###"],
 '6':["###","#..","###","#.#","###"],'7':["###","..#",".#.",".#.",".#."],'8':["###","#.#","###","#.#","###"],
 '9':["###","#.#","###","..#","###"],'W':["#.#","#.#","#.#","###","#.#"],'E':["###","#..","##.","#..","###"],
 'D':["##.","#.#","#.#","#.#","##."],'N':["##.","#.#","#.#","#.#","#.#"],'O':["###","#.#","#.#","#.#","###"],
 'V':["#.#","#.#","#.#","#.#",".#."],'A':[".#.","#.#","###","#.#","#.#"],'M':["#.#","###","###","#.#","#.#"],
 'P':["##.","#.#","##.","#..","#.."],'F':["###","#..","##.","#..","#.."],' ':["...","...","...","...","..."],
 'R':["##.","#.#","##.","#.#","#.#"],'K':["#.#","#.#","##.","#.#","#.#"],'B':["##.","#.#","##.","#.#","##."],
 'L':["#..","#..","#..","#..","###"],'I':["###",".#.",".#.",".#.","###"],'Y':["#.#","#.#",".#.",".#.",".#."],
 'C':["###","#..","#..","#..","###"],'G':["###","#..","#.#","#.#","###"],'S':["###","#..","###","..#","###"],
 'T':["###",".#.",".#.",".#.",".#."],'U':["#.#","#.#","#.#","#.#","###"],'H':["#.#","#.#","###","#.#","#.#"],
 'J':["..#","..#","..#","#.#","###"],':':["...",".#.","...",".#.","..."],
 '.':["...","...","...","...",".#."],
 'Q':[".#.","#.#","#.#","##.",".##"],'X':["#.#","#.#",".#.","#.#","#.#"],'Z':["###","..#",".#.","#..","###"],'-':["...","...","###","...","..."],'!':[".#.",".#.",".#.","...",".#."],
}

# ---------------------------------------------------------------- palette (from gags.py)
PAL = {'Y':(255,214,0),'R':(255,30,30),'P':(255,150,200),'C':(0,230,255),'O':(255,160,40),'W':(235,235,255),
'B':(40,60,255),'b':(140,190,255),'G':(130,130,140),'L':(200,200,210),'g':(40,200,60),'H':(255,40,90),
'N':(150,90,30),'K':(70,70,80),'F':(30,40,255),'f':(255,180,160),'D':(255,190,160)}
VAN = (220,40,40); BATT = (120,120,130); CORNER = (190,160,0); HDIM = (120,20,45)

# ---------------------------------------------------------------- sprites (from gags.py, plus animation poses)
MSPAC   =["R.R.....",".R.YYY..","R.RYYYY.",".YYYR...",".YYY....",".YYYR...","..YYYYY.","...YYY.."]
MSPAC_C =["R.R.....",".R.YYY..","R.RYYYY.",".YYYYYY.",".YYYYYY.",".YYYYYY.","..YYYYY.","...YYY.."]
MSPAC_NB=["........","...YYY..","..YYYYY.",".YYYR...",".YYY....",".YYYR...","..YYYYY.","...YYY.."]
MSPAC_NBC=["........","...YYY..","..YYYYY.",".YYYYYY.",".YYYYYY.",".YYYYYY.","..YYYYY.","...YYY.."]
PAC  =["..YYY..",".YYYYY.","YYYY...","YYY....","YYYY...",".YYYYY.","..YYY.."]
PAC_C=["..YYY..",".YYYYY.","YYYYYYY","YYYYYYY","YYYYYYY",".YYYYY.","..YYY.."]
SMALLBOW=["R.R",".R.","R.R"]
HEART=[".HH.HH.","HHHHHHH","HHHHHHH",".HHHHH.","..HHH..","...H..."]
HEART_S=["H.H","HHH",".H."]
BIGBOW=["RR.......RR","RRRR...RRRR","RRRRRRRRRRR","RRRR...RRRR","RR.......RR"]
CHERRY=["...g.","..g.g",".g..g","RR.RR","RR.RR"]
PRETZEL=[".NN.NN.","N..N..N","N.N.N.N",".N...N."]
JR   =["BB.RR","..R..",".YYY.","YYY..","YYY..",".YYY."]
JR_C =["BB.RR","..R..",".YYY.","YYYY.","YYYY.",".YYY."]
JR_P2=[".BBRR","..R..",".YYY.","YYY..","YYY..",".YYY."]   # propeller turned
JRBOW   =["..BB.RR","....R..","R.R.YYY.",".RYYY...","R.RYY...","....YYY."]
JRBOW_P2=["...BBRR","....R..","R.R.YYY.",".RYYY...","R.RYY...","....YYY."]
JRBOW_P3=[".BB..RR","....R..","R.R.YYY.",".RYYY...","R.RYY...","....YYY."]
DRONE  =["LLL.....LLL",".G.......G.",".GGGGGGGGG.","....GRG...."]
DRONE_2=[".L.......L.",".G.......G.",".GGGGGGGGG.","....GRG...."]
STORK   =["......WW...",".....WWWOOO","WW..WWW....","WWWWWWW....",".KWWWWW....","...WWW.....","...O.O.....","...O.O....."]
STORK_UP=["WW....WW...",".W...WWWOOO","..WWWWW....","..WWWWW....","..WWWWW....","...WWW.....","...O.O.....","...O.O....."]
BUNDLE=[".WWW.","WWWWW","WYYYW",".WWW."]
CAR  =["....gggg....","...g.YY.g...","gggggggggggg","gggggggggggg",".KK......KK."]
CAR_2=["....gggg....","...g.YY.g...","gggggggggggg","gggggggggggg","K..K....K..K"]
CONE=[".O.",".O.","OOO"]
CONE_DOWN=["OO.","OOO"]
CUP=["NNN.","WWWW","WWW.","WWW."]
PELLET=[".D.","DDD",".D."]
BOOK_SHUT=["WW","WW"]; BOOK_OPEN=["W.W","WWW"]

GHOST_STYLES = {
 "eyes":  ["..XXX..",".XXXXX.","XWBXWBX","XXXXXXX","XXXXXXX","XXXXXXX"],
 "shades":["..XXX..",".XXXXX.","KKKKKKK","XKKXKKX","XXXXXXX","XXXXXXX"],
 "sleepy":["..XXX..",".XXXXX.","XXXXXXX","XWWXWWX","XXXXXXX","XXXXXXX"],
 "shut":  ["..XXX..",".XXXXX.","XXXXXXX","XXXXXXX","XWWXWWX","XXXXXXX"],
 "scared":["..XXX..",".XXXXX.","XXXXXXX","XfXXfXX","XXXXXXX","XfXfXfX"],
}
SKIRT = ["X.X.X.X", ".X.X.X."]

# ---------------------------------------------------------------- drawing
def blank(): return [[None]*W for _ in range(H)]
def spr(fb, rows, x, y, fx=False, fy=False, recolor=None):
    x = int(round(x)); y = int(round(y)); rows = list(rows)
    if fy: rows = rows[::-1]
    for r, row in enumerate(rows):
        if fx: row = row[::-1]
        for q, ch in enumerate(row):
            if ch == '.': continue
            if not (0 <= x+q < W and 0 <= y+r < H): continue
            if ch == 'k': fb[y+r][x+q] = None; continue
            c = recolor[ch] if recolor and ch in recolor else PAL[ch]
            fb[y+r][x+q] = c
def ghost(fb, x, y, col, style="eyes", fx=False, skirt=0):
    rows = GHOST_STYLES[style] + [SKIRT[skirt % 2]]
    spr(fb, rows, x, y, fx=fx, recolor={'X': col})
def px(fb, x, y, c):
    x = int(round(x)); y = int(round(y))
    if 0 <= x < W and 0 <= y < H: fb[y][x] = c
def text(fb, s, x, y, c):
    x = int(round(x))
    for ch in s:
        g = SM[ch]
        for r in range(5):
            for q in range(3):
                if g[r][q] == '#': px(fb, x+q, y+r, c)
        x += 4
def text_w(s): return len(s)*4-1
def ctext(fb, s, y, c): text(fb, s, (W-text_w(s))//2, y, c)
def lerp(a, b, t0, t1, t):
    if t <= t0: return a
    if t >= t1: return b
    return a + (b-a)*(t-t0)/(t1-t0)
def chomp(t, period=3): return (t // period) % 2 == 0
def mspac(fb, x, y, t, fx=False, fy=False, bow=True, moving=True):
    if bow: s = MSPAC if (not moving or chomp(t)) else MSPAC_C
    else:   s = MSPAC_NB if (not moving or chomp(t)) else MSPAC_NBC
    spr(fb, s, x, y, fx=fx, fy=fy)
def pac(fb, x, y, t, fx=False, fy=False, moving=True):
    spr(fb, PAC if (not moving or chomp(t)) else PAC_C, x, y, fx=fx, fy=fy)

CORNER_TEXT, CORNER_X, CORNER_Y = "10:30", 44, 1   # firmware draws this live, same place
def corner(fb): text(fb, CORNER_TEXT, CORNER_X, CORNER_Y, CORNER)

# ---------------------------------------------------------------- scene builder
class Scene:
    # kind: 0 gag cutscene (5-8 s), 1 boot 7:45 (about 10 s), 2 finale 4:00 (about 12 s), 3 static font pages
    def __init__(self, key, title, corner=True, kind=0):
        self.key, self.title, self.corner, self.kind = key, title, corner, kind
        self.frames = []   # [fb, ms, level]; level 0-255 scales the whole frame (fades, brightness ramp)
    def add(self, fb, ms=TICK, level=255):
        if self.frames and self.frames[-1][0] == fb and self.frames[-1][2] == level and self.frames[-1][1] + ms <= 65000:
            self.frames[-1][1] += ms
        else:
            self.frames.append([[row[:] for row in fb], ms, level])
    @property
    def ms(self): return sum(f[1] for f in self.frames)

SCENES = []
def scene(key, title, corner=True, kind=0):
    def deco(fn):
        s = Scene(key, title, corner, kind); fn(s); SCENES.append(s); return fn
    return deco

# ================================================================ the 14 scenes
# --- Part 1: They Meet and Junior remixes ------------------------------------
@scene("two_bows", "They Meet: two bows")
def _(s):
    for t in range(150):
        f = blank()
        ax = lerp(-8, 14, 0, 40, t); bx = lerp(64, 42, 0, 40, t); moving = t < 40
        if t < 60:   # each wears her own bow
            mspac(f, ax, 20, t, moving=moving); mspac(f, bx, 20, t, fx=True, moving=moving)
        else:        # bows lift off and fly to the middle, then merge
            mspac(f, ax, 20, t, bow=False, moving=False); mspac(f, bx, 20, t, fx=True, bow=False, moving=False)
            if t < 95:
                spr(f, SMALLBOW, lerp(14, 28, 60, 95, t), lerp(20, 3, 60, 95, t))
                spr(f, SMALLBOW, lerp(47, 33, 60, 95, t), lerp(20, 3, 60, 95, t))
            else:
                spr(f, BIGBOW, 26, 2)
        if t >= 42:  # heart pops: small, then full, then a slow pulse
            if t < 48: spr(f, HEART_S, 30, 12)
            else:      spr(f, HEART, 28, 10, recolor={'H': HDIM} if (t >= 100 and (t//8) % 2) else None)
        s.add(f)

@scene("cherry_pretzel", "They Meet: cherry meets pretzel")
def _(s):
    dots = list(range(24, 38, 3))
    for t in range(160):
        f = blank()
        if t < 40:
            lx = lerp(-16, 10, 0, 40, t); rx = lerp(64+9, 47, 0, 40, t)
            pac(f, lx, 20, t); pac(f, rx, 20, t, fx=True)
            spr(f, CHERRY, lx+9, 21); spr(f, PRETZEL, rx-9, 22)
        elif t < 75:       # offer, then each pops their snack straight up and away
            pac(f, 10, 20, t, moving=False); pac(f, 47, 20, t, fx=True, moving=False)
            up = lerp(0, -24, 55, 75, t)
            spr(f, CHERRY, 19, 21+up); spr(f, PRETZEL, 38, 22+up)
        else:              # compromise: eat the dot row from both ends
            lx = lerp(10, 23, 75, 115, t); rx = lerp(47, 34, 75, 115, t); mv = t < 115
            pac(f, lx, 20, t, moving=mv); pac(f, rx, 20, t, fx=True, moving=mv)
            dots = [d for d in dots if not (d <= lx+5 or d >= rx+1)] if mv else []
        for d in dots:
            px(f, d, 23, PAL["D"])
        if t >= 115:
            spr(f, HEART, 28, lerp(10, 4, 115, 130, t), recolor={'H': HDIM} if (t//8) % 2 else None)
        s.add(f)

@scene("ghost_wedding", "They Meet: ghost wedding")
def _(s):
    rnd = random.Random(11)
    dots = [[x, 18.0, rnd.uniform(0.15, 0.35), rnd.uniform(0, 6.28)] for x in range(2, 16, 3)]
    for t in range(160):
        f = blank()
        ghost(f, 28, 7, PAL['C'], skirt=t//6)
        spr(f, BOOK_OPEN if (t//10) % 2 else BOOK_SHUT, 36, 11)
        ghost(f, lerp(-8, 14, 0, 40, t), 22, PAL['R'], skirt=t//4 if t < 40 else 0)
        ghost(f, lerp(64, 43, 0, 40, t), 22, PAL['O'], fx=True, skirt=t//4 if t < 40 else 0)
        if t >= 48: spr(f, HEART if t >= 52 else HEART_S, 28 if t >= 52 else 30, 23 if t >= 52 else 25,
                        recolor={'H': HDIM} if (t >= 90 and (t//8) % 2) else None)
        ghost(f, 3, 9, PAL['P'], style="shut" if t >= 30 else "eyes", skirt=t//6)
        if t >= 30:   # tears stream down both sides, alternating
            k = (t//3) % 3
            px(f, 4, 13+k, PAL['b']); px(f, 8, 15-k, PAL['b']); px(f, 4, 15-k, PAL['b']); px(f, 8, 13+k, PAL['b'])
        for d in dots:   # the dot row floats away on the flood
            if t >= 34: d[1] -= d[2]
            px(f, d[0] + math.sin(t/5 + d[3]), d[1], PAL['D'])
        s.add(f)

@scene("drone", "Junior: drone delivery", corner=False)
def _(s):
    msg = "OUT FOR DELIVERY"
    for t in range(160):
        f = blank()
        bob = round(math.sin(t/3)) if t < 80 else 0
        dx = lerp(-12, 26, 0, 45, t) + (round(math.sin(t/2)) if t < 45 else 0)
        dy = 1 + bob if t < 92 else lerp(1, -8, 92, 104, t)
        spr(f, DRONE if (t//2) % 2 else DRONE_2, dx, dy)
        bx = lerp(64, 28, 10, 50, t)
        ghost(f, bx, 18, PAL['R'], skirt=t//4 if t < 50 else 0)
        if t < 84:   # hanging on the tether
            for yy in range(4, 8): px(f, dx+5, dy+yy, PAL['L'])
            spr(f, JR, dx+3, dy+8)
        else:        # dropped, lands on Blinky's head
            spr(f, JR, 29, lerp(9, 12, 84, 89, t))
        if t < 110: text(f, msg, lerp(64, 0, 20, 84, t), 27, PAL['O'])
        if 112 <= t < 114:   # camera flash (bright: watch supply current here)
            f = [[PAL['L']]*W for _ in range(H)]
        elif t >= 114:
            ctext(f, "DELIVERED", 27, PAL['g'])
        s.add(f)

@scene("triplets", "Junior: triplets")
def _(s):
    landed = []
    drops = [(0, 22), (45, 29), (90, 36)]   # (start tick, Junior x)
    for t in range(160):
        f = blank()
        out = t >= 140
        mspac(f, 2, 20, t, fy=out, moving=False); pac(f, 12, 21, t, fy=out, moving=False)
        for t0, jx in drops:
            lt = t - t0
            if 0 <= lt < 45:
                tired = t0 == 90
                sx = lerp(64, jx-8, 0, 18, lt) if lt < 22 else lerp(jx-8, 64, 22, 40, lt)
                sy = 8 + (round(math.sin(lt*1.3)*1.5) if tired else 0)
                spr(f, STORK if (lt//3) % 2 else STORK_UP, sx, sy)
                if tired:  # sweat
                    k = (lt//2) % 2
                    px(f, sx-1, sy+k, PAL['b']); px(f, sx-2, sy+2+k, PAL['b']); px(f, sx+1, sy-1+k, PAL['b'])
                if lt < 18: spr(f, BUNDLE, sx+8, sy+8)
                elif lt < 26: spr(f, BUNDLE, jx, lerp(16, 26, 18, 26, lt))
                elif jx not in landed: landed.append(jx)
        for jx in landed: spr(f, JR, jx, 24)
        s.add(f)

@scene("backordered", "Junior: backordered")
def _(s):
    msg = "BACKORDERED"; cx = (W-text_w(msg))//2
    for t in range(155):
        f = blank()
        mspac(f, 4, 24, t, moving=False); pac(f, 13, 25, t, moving=False)
        flap = STORK if (t//3) % 2 else STORK_UP
        if t < 25:    spr(f, flap, lerp(64, 28, 0, 25, t), 8, fx=True)
        elif t < 100: spr(f, STORK, 28, 8, fx=True)
        else:         spr(f, flap, lerp(28, 66, 100, 125, t), 8)   # turns round and leaves
        if t >= 25: text(f, msg, lerp(64, cx, 25, 70, t), 19, PAL['O'])
        s.add(f)

@scene("gender_reveal", "Junior: gender reveal")
def _(s):
    rnd = random.Random(3)
    parts = []
    starts = [(6, PAL['R'], False), (16, PAL['C'], False), (41, PAL['P'], True), (51, PAL['O'], True)]
    after = [PAL['P'], PAL['b'], PAL['P'], PAL['b']]
    for t in range(160):
        f = blank()
        pose = [JRBOW, JRBOW_P2, JRBOW_P3][t % 3]
        spr(f, pose, 28, lerp(-6, 13, 0, 40, t))
        if t == 50:
            for _ in range(44):
                a = rnd.uniform(math.pi*1.05, math.pi*1.95); v = rnd.uniform(0.6, 1.6)
                parts.append([31.5, 12.0, v*math.cos(a), v*math.sin(a), rnd.choice([PAL['P'], PAL['b']])])
        for p in parts:
            p[0] += p[2]; p[1] += p[3]; p[3] = min(p[3] + 0.06, 0.5); p[2] *= 0.97
            if 7 <= p[1] < 19 and not (26 <= p[0] <= 37 and p[1] >= 12): px(f, p[0], p[1], p[4])
        for i, (x, c, fx) in enumerate(starts):
            ghost(f, x, 20, after[i] if t >= 62 + i*4 else c, fx=fx, skirt=t//6)
        s.add(f)

# --- Part 2: family life and shop in-jokes -------------------------------------
def van(f, x, t):
    x = int(round(x))
    for y in range(14, 24):
        for xx in range(x, x+24):
            if y == 14 and (xx < x+3 or xx > x+20): continue
            px(f, xx, y, VAN)
    for xx in range(x+3, x+23):
        for y in (16, 17, 18): px(f, xx, y, None)
    spr(f, ["R.R", "YYY", "YYY"], x+19, 16)            # Ms. Pac-Man driving
    for i, jx in enumerate((x+5, x+10, x+15)):           # three Juniors bouncing
        spr(f, ["Y.", "YY"], jx, 17 - ((t//4 + i) % 2))
    w = [".KK.", ".KK."] if (t//2) % 2 else ["K..K", "K..K"]
    spr(f, w, x+2, 23); spr(f, w, x+17, 23)
    if (t//4) % 2: spr(f, ["LLL", "LLL"], x-3, 26)       # exhaust puff
    else:          spr(f, ["L.L", ".L."], x-4, 25)

@scene("pac_van", "Family: Pac-van")
def _(s):
    for t in range(150):
        f = blank()
        vx = lerp(-26, 68, 0, 140, t)
        van(f, vx, t)
        for i, (gx, gy) in enumerate([(33, 16), (43, 13), (53, 17)]):
            x = gx - 30 + t*0.72 + (2 if i == 2 else 0)
            flash = t > 90 and (t//4) % 2   # end of fright: blue/white flash
            ghost(f, x, gy + ((t//5 + i) % 2), PAL['W'] if flash else PAL['F'], "scared", skirt=t//3)
        s.add(f)

@scene("student_driver", "Family: student driver")
def _(s):
    cones = {x: 0 for x in (16, 26, 36, 46, 56)}   # 0 up, 1 down
    x = -12.0
    for t in range(160):
        f = blank()
        text(f, "STUDENT", 2, 8, PAL['W']); text(f, "DRIVER", 2, 14, PAL['W'])
        # jerky student speed: lurch, stop, lurch
        v = 0.9 if (t//12) % 3 != 2 else 0.0
        if t < 140: x += v
        for cx in cones:
            if cones[cx] == 0 and x + 11 >= cx: cones[cx] = 1
        for cx, st in cones.items():
            if st == 0: spr(f, CONE, cx, 22)
            else:       spr(f, CONE_DOWN, cx+2, 23)
        spr(f, CAR if (t//2) % 2 or v == 0 else CAR_2, x, 20)
        s.add(f)

@scene("power_pellet", "Family: first power pellet")
def _(s):
    gpos = [(40, 14), (50, 20), (42, 24)]; gcol = [PAL['R'], PAL['P'], PAL['C']]
    for t in range(160):
        f = blank()
        if t < 30:   # Junior heads for the pellet
            jx = lerp(18, 28, 0, 30, t); spr(f, JR if chomp(t) else JR_C, jx, 20); spr(f, PELLET, 34, 21)
            mspac(f, 3, 18, t, moving=False)
            scared = False
        elif t < 80:  # ate it: every ghost turns blue and runs; Mom comes over
            jx = 30; spr(f, JR, jx, 20)
            mspac(f, lerp(3, 20, 34, 60, t), 18, t, moving=34 <= t < 60)
            scared = True
        else:         # Mom takes it away: pellet back beside her, ghosts back to normal
            spr(f, JR, 30, 20); mspac(f, lerp(20, 8, 80, 100, t), 18, t, moving=t < 100, fx=t < 100)
            spr(f, PELLET, lerp(30, 17, 80, 100, t), 20)
            scared = False
        for i, (gx, gy) in enumerate(gpos):
            if scared:
                ghost(f, gx + (t-30)*0.12, gy, PAL['F'], "scared", skirt=t//3)
            else:
                ghost(f, gx + (6 if t >= 80 else 0), gy, gcol[i], fx=True, skirt=t//6)
        if t >= 100 and (t >= 130 or (t//5) % 2 == 0): text(f, "GROUNDED", 2, 2, PAL['R'])
        s.add(f)

@scene("empty_nest", "Family: empty nest")
def _(s):
    for t in range(160):
        f = blank()
        mspac(f, 3, 22, t, moving=False); pac(f, 13, 23, t, moving=False)
        wave = (t//4) % 2
        px(f, 12, 21 - wave, PAL['Y']); px(f, 12, 20 - wave, PAL['Y'])   # Pac-Man waves
        px(f, 11, 21 + wave, PAL['Y'])                                    # Ms. Pac-Man waves too
        cx = lerp(26, 66, 15, 125, t)
        spr(f, ["NNNNNN", "NNNNNN"], cx+2, 16); spr(f, CAR if (t//2) % 2 else CAR_2, cx, 18)
        if t >= 30: text(f, "BYE JR", 14, 8, PAL['W'])
        s.add(f)

@scene("no_click", "Shop: no start, no click")
def _(s):
    for t in range(160):
        f = blank()
        text(f, "NO CLICK", 2, 2, PAL['W'])
        for y in range(19, 27):
            for x in range(40, 54): px(f, x, y, BATT)
        spr(f, ["RR", "RR"], 42, 17); spr(f, ["WW", "WW"], 50, 17)
        spr(f, [".R.", "RRR", ".R."], 42, 21); spr(f, ["kkk"], 50, 22)
        found = t >= 95
        spr(f, SMALLBOW, 41, 14, recolor={'R': PAL['W']} if (found and (t//4) % 2) else None)
        spr(f, MSPAC_NB, 24, 20)                      # she won't move
        ghost(f, lerp(-8, 6, 0, 25, t), 20, PAL['C'], skirt=t//4 if t < 25 else 0)
        if 30 <= t < 95:   # Inky scopes her: marching dots along the probe lead
            reach = int(lerp(13, 23, 30, 45, t))
            for x in range(13, reach+1):
                if (x + t//2) % 2: px(f, x, 22, PAL['Y'])
        if t >= 70:        # then the lead goes up and over to the + post
            reach = int(lerp(13, 41, 70, 95, t))
            for x in range(13, reach+1):
                if (x + t//2) % 2: px(f, x, 12, PAL['Y'])
            for y in range(13, 22):
                if (y + t//2) % 2: px(f, 13, y, PAL['Y'])
            if t >= 95: px(f, 41, 13, PAL['Y'])
        s.add(f)

@scene("monday", "Shop: Monday")
def _(s):
    ghosts = [(4, PAL['R']), (19, PAL['P']), (34, PAL['C']), (49, PAL['O'])]
    for t in range(160):
        f = blank()
        text(f, "MONDAY", 2, 2, PAL['W'])
        for i, (x0, c) in enumerate(ghosts):
            x = x0 - 12 + t*0.12; y = 18 + ((t//20 + i) % 2)
            blink = ((t + i*37) % 70) < 6
            ghost(f, x, y, c, "shut" if blink else "sleepy", skirt=t//10)
            spr(f, CUP, x+8, y+3)
            k = ((t//6) + i) % 4                   # steam
            px(f, x+9 + (k % 2), y+2 - k, PAL['G'])
        s.add(f)

@scene("friday", "Shop: Friday")
def _(s):
    ghosts = [(4, PAL['R']), (19, PAL['P']), (34, PAL['C']), (49, PAL['O'])]
    for t in range(160):
        f = blank()
        text(f, "FRIDAY", 2, 2, PAL['W'])
        beat = (t//8) % 2
        for i, (x, c) in enumerate(ghosts):
            y = 16 + (i % 2)*4 + (beat if i % 2 == 0 else 1-beat)
            sway = round(math.sin(t/8 + i)*1.5)
            ghost(f, x + sway, y, c, "shades", skirt=t//4)
            g = (t + i*10) % 40                     # glint slides across the lenses
            if g < 7: px(f, x + sway + g, y+2, PAL['W'])
        s.add(f)

# ================================================================ clock screens (15-17)
# The 7:45 boot sequence and the 4:00 kill screen finale follow the requirements
# note and the two key-frame mockups (pacman_clock_mockup/sequences.py). Every
# sprite, the junk pattern and both fonts are this project's own pixel art.

# Time font: 5x8 glyphs drawn at 2x -> 10x16 with 2-px strokes (from mockup.py).
BIG = {
'0':[".###.","#...#","#...#","#...#","#...#","#...#","#...#",".###."],
'1':["..#..",".##..","#.#..","..#..","..#..","..#..","..#..","#####"],
'2':[".###.","#...#","....#","...#.","..#..",".#...","#....","#####"],
'3':[".###.","#...#","....#","..##.","....#","....#","#...#",".###."],
'4':["...#.","..##.",".#.#.","#..#.","#####","...#.","...#.","...#."],
'5':["#####","#....","####.","....#","....#","....#","#...#",".###."],
'6':["..##.",".#...","#....","####.","#...#","#...#","#...#",".###."],
'7':["#####","....#","...#.","..#..",".#...",".#...",".#...",".#..."],
'8':[".###.","#...#","#...#",".###.","#...#","#...#","#...#",".###."],
'9':[".###.","#...#","#...#","#...#",".####","....#","...#.",".##.."]}

def big_w(s): return sum(4 if ch == ':' else 12 for ch in s) - 2
def big_text(fb, s, x, y, c):
    """Time font at 2x. Colon = two 2x2 dots at glyph rows 5 and 10. Clipped."""
    x = int(round(x)); y = int(round(y))
    for ch in s:
        if ch == ':':
            for yy in (y+5, y+10):
                for dy in (0, 1):
                    for dx in (0, 1): px(fb, x+dx, yy+dy, c)
            x += 4; continue
        for r, row in enumerate(BIG[ch]):
            for q, b in enumerate(row):
                if b == '#':
                    for dy in (0, 1):
                        for dx in (0, 1): px(fb, x+q*2+dx, y+r*2+dy, c)
        x += 12
def day_clock(fb, t, date, y=1):
    """The normal clock face: centred time, date at row 18, blue maze line at row 23."""
    big_text(fb, t, (W-big_w(t))//2, y, PAL['Y'])
    if date: ctext(fb, date, 18, PAL['C'])
    for x in range(W): fb[23][x] = PAL['B']

BOOT_DATE, KILL_DATE = "MON NOV 16", "FRI NOV 13"   # baked sample dates, as on the mockups
NOISE_COLS = [PAL[k] for k in "WRBPCYO"]

@scene("boot_745", "Clock: 7:45 boot sequence", corner=False, kind=1)
def _(s):
    roll = [("BLINKY", PAL['R']), ("PINKY", PAL['P']), ("INKY", PAL['C']), ("SUE", PAL['O'])]
    ramp = [77, 112, 148, 184, 219, 255]           # 30% -> 100%, one step per 200 ms
    for t in range(200):                            # 10.0 s
        f = blank(); level = 255
        if t < 10:                                  # 1. power-on garbage, new junk every 100 ms
            r = random.Random(7 + t//2)
            for y in range(H):
                for x in range(W):
                    if r.random() < 0.45: f[y][x] = r.choice(NOISE_COLS)
        elif t < 40:                                # 2. self-test, typed one line at a time
            line1 = "RAM"[:max(0, t-10+1)] + (" OK" if t >= 18 else "")
            text(f, line1, 8, 8, PAL['W'])
            if t >= 24:
                text(f, "ROM"[:t-24+1] + (" OK" if t >= 32 else ""), 8, 18, PAL['W'])
        elif t < 60:                                # 3. crosshatch test grid
            for y in range(H):
                for x in range(W):
                    if x % 8 == 0 or y % 8 == 0 or x == W-1 or y == H-1: f[y][x] = PAL['W']
        elif t < 108:                               # 4. roll call, one ghost every 600 ms
            for i, (name, c) in enumerate(roll):
                t0 = 60 + 12*i
                if t < t0: break
                ghost(f, lerp(-8, 6, t0, t0+6, t), i*8, c, skirt=t//4)
                if t >= t0+6: text(f, name, 18, i*8+1, c)
        elif t < 132:                               # 5. STARRING MS PAC-MAN
            ctext(f, "STARRING", 4, PAL['W'])
            if t >= 112:
                ctext(f, "MS PAC-MAN", 12, PAL['Y'])
                mspac(f, lerp(-8, 28, 112, 128, t), 21, t, moving=t < 128)
        elif t < 160:                               # 6. READY!
            for x in range(W): f[0][x] = f[31][x] = PAL['B']
            for y in range(H): f[y][0] = f[y][63] = PAL['B']
            for x in range(4, 61, 4): f[5][x] = f[26][x] = PAL['D']
            ctext(f, "READY!", 12, PAL['Y'])
            mspac(f, 28, 18, t, moving=False)
        else:                                       # 7. time drops in, brightness ramps to day
            big_text(f, "7:45", (W-big_w("7:45"))//2, lerp(-16, 1, 160, 168, t), PAL['Y'])
            if t >= 168:
                ctext(f, BOOT_DATE, 18, PAL['C'])
                for x in range(W): f[23][x] = PAL['B']
                mx = lerp(-8, 6, 168, 180, t)
                mspac(f, mx, 24, t, moving=t < 180)
                for x in range(18, 64, 4): px(f, x, 28, PAL['D'])
            level = ramp[min(len(ramp)-1, max(0, (t-168)//4 + 1))] if t >= 168 else ramp[0]
        s.add(f, level=level)

def kill_junk(seed=256):
    """The level-256 junk for the right half: one cell per 4x6 block, each a 3x5
    glyph from this project's font, sometimes upside down, in a wrong colour,
    sometimes with a stray coloured underline. Fixed seed: identical every day."""
    rnd = random.Random(seed); keys = sorted(SM); cols = [PAL[k] for k in "WPCOBRYD"]; cells = []
    for y in range(0, H, 6):
        for x in range(32, 64, 4):
            g = SM[rnd.choice(keys)]; c = rnd.choice(cols)
            if rnd.random() < 0.25: g = [r[::-1] for r in g[::-1]]
            under = [rnd.choice(cols) for _ in range(4)] if rnd.random() < 0.3 else None
            cells.append((x, y, g, c, under))
    return cells
JUNK = kill_junk()
def draw_junk(fb, xlim=64):
    for x, y, g, c, under in JUNK:
        if x >= xlim: continue
        for r in range(5):           # the whole cell is written, so junk erases what was under it
            for q in range(4):
                if y+r < H: fb[y+r][x+q] = c if (q < 3 and g[r][q] == '#') else None
        if under and y+5 < H:
            for q in range(4): fb[y+5][x+q] = under[q]

@scene("kill_400", "Clock: 4:00 level 256 kill screen", corner=False, kind=2)
def _(s):
    wander = [  # colour, start, spot in the junk (mockup frame 4)
        (PAL['R'], (36, 33), (36, 25)), (PAL['P'], (-8, 17), (46, 17)),
        (PAL['C'], (-8, 8), (54, 8)),   (PAL['O'], (-8, 1), (40, 1))]
    dots = list(range(41, 62, 4))
    for t in range(240):                            # 12.0 s
        f = blank(); level = 255
        if t < 40:                                  # 1. last dots of level 255
            day_clock(f, "3:59", KILL_DATE); text(f, "255", 1, 26, PAL['W'])
            mx = lerp(33, 55, 0, 38, t)
            dots = [d for d in dots if d > mx + 6]
            for d in dots: px(f, d, 28, PAL['D'])
            mspac(f, mx, 24, t, moving=t < 38)
            ghost(f, mx - 21, 25, PAL['R'], skirt=t//4)
        elif t < 140:                               # 2-4. rollover, junk fills, ghosts wander in
            day_clock(f, "4:00", KILL_DATE)
            if t < 80: text(f, "256", 1, 26, PAL['W'])   # counter clears when the ghosts arrive (mockup frame 4)
            draw_junk(f, 32 + 4*min(8, (t-40)//5 + 1))   # one 4-px column every 250 ms
            if t >= 46:
                mspac(f, lerp(12, 21, 46, 64, t), 24, t, moving=t < 64)
            if t >= 80:
                for i, (c, a, b) in enumerate(wander):
                    gx = lerp(a[0], b[0], 80 + 4*i, 110, t); gy = lerp(a[1], b[1], 80 + 4*i, 110, t)
                    if t >= 110:                    # lost in the junk: small random drift
                        r = random.Random(1000*i + t//4)
                        gx += r.choice((-1, 0, 1)); gy += r.choice((-1, 0, 0, 1))
                    ghost(f, gx, gy, c, skirt=t//4 + i)
        elif t < 200:                               # 5. GAME OVER
            draw_junk(f)
            for x in range(4, 61, 4): f[3][x] = PAL['D']
            for y in range(10, 21):
                for x in range(W): f[y][x] = None
            ctext(f, "GAME OVER", 13, PAL['R'])
        elif t < 216:                               # 6a. fade out
            draw_junk(f)
            for x in range(4, 61, 4): f[3][x] = PAL['D']
            for y in range(10, 21):
                for x in range(W): f[y][x] = None
            ctext(f, "GAME OVER", 13, PAL['R'])
            level = [192, 128, 64, 0][(t-200)//4]
            if level == 0: f = blank(); level = 255
        else:                                       # 6b. dim evening clock fades in and holds
            day_clock(f, "4:00", KILL_DATE)
            level = [24, 48, 71][min(2, (t-216)//4)]   # 71 = 28%, as on the mockup
        s.add(f, level=level)

FONT_PAGE_MS = 2000
@scene("font_sheet", "Clock: font check (4 static pages)", corner=False, kind=3)
def _(s):
    # Page 1: the reference layout from the font mockup: 10:47, date, maze line, sprite row
    f = blank(); day_clock(f, "10:47", "WED NOV 11")
    ghost(f, 6, 25, PAL['R']); mspac(f, 27, 24, 0, moving=False)
    for x in range(38, 57, 6): f[28][x] = PAL['D']
    for y in (27, 28):
        for x in (60, 61): f[y][x] = PAL['D']          # power pellet
    s.add(f, FONT_PAGE_MS)
    # Page 2: time digits 0-3 and the colon, all ten 3x5 digits, punctuation
    f = blank(); day_clock(f, "01:23", "0123456789")
    ctext(f, "- . : !", 25, PAL['W'])
    s.add(f, FONT_PAGE_MS)
    # Page 3: time digits 4-7, the whole 3x5 alphabet
    f = blank(); day_clock(f, "45:67", "ABCDEFGHIJKLM")
    ctext(f, "NOPQRSTUVWXYZ", 25, PAL['C'])
    s.add(f, FONT_PAGE_MS)
    # Page 4: time digits 8 and 9, and one 3x5 "8" in each text colour the screens use
    f = blank(); day_clock(f, "89", None)
    for i, c in enumerate([PAL['W'], PAL['Y'], CORNER, PAL['R'], PAL['P'], PAL['C'], PAL['O'], PAL['D']]):
        text(f, "8", 3 + i*8, 18, c)
    s.add(f, FONT_PAGE_MS)

# ================================================================ encode
def build():
    assert len(SCENES) == 17, len(SCENES)
    colors = [(0, 0, 0), CORNER]   # index 1 is fixed: the firmware's corner clock colour
    def idx(c):
        if c is None: return 0
        if c not in colors: colors.append(c)
        return colors.index(c)
    stream = bytearray(); frames = []; crcs = []
    for sc in SCENES:
        sc.first = len(frames)
        for fb, ms, level in sc.frames:
            flat = bytes(idx(c) for row in fb for c in row)
            assert len(flat) == W*H
            crcs.append(zlib.crc32(flat) & 0xffffffff)
            off = len(stream); i = 0
            while i < len(flat):          # RLE: (run 1..255, palette index)
                j = i
                while j < len(flat) and flat[j] == flat[i] and j-i < 255: j += 1
                stream += bytes((j-i, flat[i])); i = j
            frames.append((off, len(stream)-off, ms, level))
    assert len(colors) <= 255
    return colors, stream, frames, crcs

def corner_hits(sc):
    hits = 0
    for fb, _, _ in sc.frames:
        for y in range(CORNER_Y-1, CORNER_Y+6):
            for x in range(CORNER_X-1, CORNER_X+20):
                if 0 <= x < W and 0 <= y < H and fb[y][x] is not None: hits += 1; break
    return hits

def write_header(colors, stream, frames):
    o = []
    o.append("// GENERATED by tools/gen_scenes.py from the approved gag mockups. Do not edit by hand.")
    o.append("#pragma once\n#include <stdint.h>\n#include \"scene_types.h\"\n")
    o.append(f"#define SCENE_COUNT {len(SCENES)}\n#define SCENE_FRAME_COUNT {len(frames)}\n#define SCENE_PALETTE_SIZE {len(colors)}\n#define SCENE_RLE_BYTES {len(stream)}\n#define SCENE_TICK_MS {TICK}\n")
    o.append("static const uint8_t SCENE_PALETTE[SCENE_PALETTE_SIZE][3] = {")
    o.append(",\n".join(f"  {{{r},{g},{b}}}" for r, g, b in colors) + "};\n")
    o.append("#define CORNER_COLOR_INDEX 1")
    o.append(f"#define CORNER_X {CORNER_X}\n#define CORNER_Y {CORNER_Y}\n")
    o.append("// 3x5 font: 5 rows, bit 2 = left column. Same glyphs as the mockups.")
    o.append("static const Glyph3x5 FONT_3X5[] = {")
    gl = []
    for ch in sorted(SM):
        bits = [int(r.replace('#','1').replace('.','0'), 2) for r in SM[ch]]
        esc = "\\'" if ch == "'" else ch
        gl.append(f"  {{'{esc}', {{{','.join(str(b) for b in bits)}}}}}")
    o.append(",\n".join(gl) + "};")
    o.append(f"#define FONT_3X5_COUNT {len(SM)}\n")
    o.append("static const SceneFrame SCENE_FRAMES[SCENE_FRAME_COUNT] = {")
    o.append(",\n".join(f"  {{{a},{n},{ms},{lv}}}" for a, n, ms, lv in frames) + "};\n")
    o.append("static const SceneInfo SCENE_INFO[SCENE_COUNT] = {")
    rows = []
    for sc in SCENES:
        rows.append(f'  {{"{sc.key}", "{sc.title}", {sc.first}, {len(sc.frames)}, {sc.ms}, {1 if sc.corner else 0}, {sc.kind}}}')
    o.append(",\n".join(rows) + "};\n")
    o.append("static const uint8_t SCENE_RLE[SCENE_RLE_BYTES] = {")
    for i in range(0, len(stream), 24):
        o.append("  " + ",".join(str(b) for b in stream[i:i+24]) + ",")
    o.append("};")
    with open(os.path.join(ROOT, "src", "scenes_data.h"), "w") as fh: fh.write("\n".join(o) + "\n")

def write_expected(crcs):
    p = os.path.join(ROOT, "test", "host", "expected.h")
    with open(p, "w") as fh:
        fh.write("// GENERATED by tools/gen_scenes.py: CRC32 of each decoded frame (palette indices, row-major).\n#pragma once\n#include <stdint.h>\n")
        fh.write("static const uint32_t EXPECTED_CRC[] = {\n")
        for i in range(0, len(crcs), 8): fh.write("  " + ",".join(f"0x{c:08x}u" for c in crcs[i:i+8]) + ",\n")
        fh.write("};\n")

def render(fb, S=6, level=255):
    img = Image.new('RGB', (W*S, H*S), (10, 10, 12)); d = ImageDraw.Draw(img); p = max(1, S//6)
    for y in range(H):
        for x in range(W):
            c = fb[y][x]
            c = tuple((v*level + 127)//255 for v in c) if c else (26, 26, 30)
            d.ellipse((x*S+p, y*S+p, (x+1)*S-p, (y+1)*S-p), fill=c)
    return img

def with_corner(sc, fb):
    if not sc.corner: return fb
    g = [row[:] for row in fb]; corner(g); return g

def previews():
    d = os.path.join(ROOT, "previews"); os.makedirs(d, exist_ok=True)
    for i, sc in enumerate(SCENES):
        imgs = [render(with_corner(sc, fb), 5, lv) for fb, _, lv in sc.frames]
        if sc.kind == 3:   # static font pages: one PNG with the pages stacked
            sheet = Image.new('RGB', (W*5, len(imgs)*(H*5+6)), (18, 18, 22))
            for k, im in enumerate(imgs): sheet.paste(im, (0, k*(H*5+6)))
            sheet.save(os.path.join(d, f"{i+1:02d}_{sc.key}.png")); continue
        imgs[0].save(os.path.join(d, f"{i+1:02d}_{sc.key}.gif"), save_all=True, append_images=imgs[1:],
                     duration=[ms for _, ms, _ in sc.frames], loop=0)
    S = 4; cw, ch = W*S, H*S; pad = 10; rows = (len(SCENES) + 3)//4
    sheet = Image.new('RGB', (pad + 4*(cw+pad), pad + rows*(ch+22+pad)), (18, 18, 22)); dr = ImageDraw.Draw(sheet)
    for i, sc in enumerate(SCENES):
        # gags: the frame on screen at 80% of the scene (the payoff); clock screens: their key moment
        target = sc.ms*{0: 0.8, 1: 0.95, 2: 0.55, 3: 0.0}[sc.kind]; acc = 0
        for fb, ms, lv in sc.frames:
            acc += ms
            if acc > target: break
        x = pad + (i % 4)*(cw+pad); y = pad + (i//4)*(ch+22+pad)
        dr.text((x, y), f"{i+1}. {sc.title[:38]} ({sc.ms/1000:.1f} s)", fill=(220, 220, 220))
        sheet.paste(render(with_corner(sc, fb), S, lv), (x, y+16))
    sheet.save(os.path.join(d, "contact.png"))

if __name__ == "__main__":
    colors, stream, frames, crcs = build()
    write_header(colors, stream, frames); write_expected(crcs)
    if "--no-previews" not in sys.argv: previews()
    print(f"{len(SCENES)} scenes, {len(frames)} stored frames, {len(colors)} colours, RLE {len(stream)} bytes")
    for i, sc in enumerate(SCENES):
        h = corner_hits(sc) if sc.corner else 0
        print(f"{i+1:2d} {sc.key:15s} {sc.ms/1000:5.2f} s  {len(sc.frames):3d} frames" + (f"  corner overlap in {h} frames" if h else ""))
