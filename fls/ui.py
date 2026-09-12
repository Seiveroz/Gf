"""Pygame Windows-style career UI."""
from __future__ import annotations
import sys, os, random, pygame
from .engine import *
from .names import NATIONS, POS, PERSON

W, H = 1280, 720
NAV = ["HOME","WORLD","CAREER","MATCH","CALENDAR","TRAINING","TEAM","TRANSFERS",
       "CONTRACT","AGENT","MEDIA","SOCIAL","RANKINGS","AWARDS","STATS","TROPHIES","HISTORY","SETTINGS"]
BG = (12, 18, 28)
PANEL = (20, 30, 46)
ACC = (46, 204, 113)
TXT = (230, 236, 245)
DIM = (140, 155, 175)
RED = (231, 76, 60)
YEL = (241, 196, 15)
BLU = (52, 152, 219)

class GameApp:
    def __init__(self):
        pygame.init()
        pygame.display.set_caption("Football Life Simulator")
        self.screen = pygame.display.set_mode((W, H))
        self.clock = pygame.time.Clock()
        self.font = pygame.font.SysFont("segoeui,arial,dejavusans", 16)
        self.fontb = pygame.font.SysFont("segoeui,arial,dejavusans", 18, bold=True)
        self.fontt = pygame.font.SysFont("segoeui,arial,dejavusans", 26, bold=True)
        self.fonts = pygame.font.SysFont("segoeui,arial,dejavusans", 13)
        self.page = "MENU"
        self.nav_i = 0
        self.world = None
        self.scroll = 0
        self.search_q = ""
        self.msg = ""
        self.create = {"first":"Alex","last":"River","nick":"","gender":"M","age":"17",
                       "nation":"ENG","pos":"ST","number":"10","ca":"58","pa":"86","diff":"Normal"}
        self.field_i = 0
        self.offer = None
        self.match_fx = None
        self.moment = None
        self.inbox_i = 0
        self.slot = 1
        self.log = []

    def text(self, s, x, y, col=TXT, b=False, small=False, title=False):
        f = self.fontt if title else (self.fontb if b else (self.fonts if small else self.font))
        img = f.render(str(s)[:120], True, col)
        self.screen.blit(img, (x,y))
        return img.get_height()

    def btn(self, r, label, hot=False):
        pygame.draw.rect(self.screen, ACC if hot else (36, 52, 78), r, border_radius=6)
        pygame.draw.rect(self.screen, (70, 100, 140), r, 1, border_radius=6)
        self.text(label, r.x+10, r.y+8, (10,20,16) if hot else TXT, b=True)
        return r

    def run(self):
        while True:
            dt = self.clock.tick(60)
            for e in pygame.event.get():
                if e.type == pygame.QUIT:
                    pygame.quit(); sys.exit(0)
                self.handle(e)
            self.draw()
            pygame.display.flip()

    def handle(self, e):
        if e.type == pygame.KEYDOWN:
            if e.key == pygame.K_ESCAPE:
                if self.page not in ("MENU","CREATE"): self.page="HOME"
                else: pygame.quit(); sys.exit(0)
            if self.page=="MENU":
                if e.key in (pygame.K_n, pygame.K_RETURN): self.page="CREATE"
                if e.key==pygame.K_l: self.try_load()
                if e.key==pygame.K_q: pygame.quit(); sys.exit(0)
            elif self.page=="CREATE":
                self.handle_create(e)
            elif self.world:
                self.handle_game(e)

    def handle_create(self, e):
        keys = list(self.create.keys())
        if e.key==pygame.K_UP: self.field_i=(self.field_i-1)%len(keys)
        if e.key==pygame.K_DOWN: self.field_i=(self.field_i+1)%len(keys)
        k = keys[self.field_i]
        if e.key==pygame.K_BACKSPACE:
            self.create[k]=str(self.create[k])[:-1]
        elif e.key==pygame.K_RETURN:
            self.start_career()
        elif e.key==pygame.K_TAB:
            if k=="nation":
                ids=[n[0] for n in NATIONS]
                self.create[k]=ids[(ids.index(self.create[k])+1)%len(ids)] if self.create[k] in ids else "ENG"
            elif k=="pos":
                self.create[k]=POS[(POS.index(self.create[k])+1)%len(POS)] if self.create[k] in POS else "ST"
            elif k=="diff":
                ds=["Easy","Normal","Hard","Realistic"]
                self.create[k]=ds[(ds.index(self.create[k])+1)%4]
            elif k=="gender":
                self.create[k]="F" if self.create[k]=="M" else "M"
        elif e.unicode and e.unicode.isprintable() and k not in ("nation","pos","diff","gender"):
            self.create[k]=str(self.create[k])+e.unicode

    def start_career(self):
        self.msg="Generating world..."
        self.draw(); pygame.display.flip()
        self.world = World(seed=random.randint(1,99999), difficulty=self.create.get("diff","Normal"))
        self.world.generate()
        self.world.create_user(self.create)
        save_game(self.world, 1, auto=True)
        self.page="HOME"
        self.msg="Career started. Auto-saved."

    def try_load(self):
        try:
            self.world = load_game(1, auto=True)
            self.page="HOME"
            self.msg="Loaded autosave."
        except Exception as ex:
            self.msg=f"Load failed: {ex}"

    def handle_game(self, e):
        if e.key==pygame.K_LEFT:
            self.nav_i=(self.nav_i-1)%len(NAV); self.page=NAV[self.nav_i]; self.scroll=0
        if e.key==pygame.K_RIGHT:
            self.nav_i=(self.nav_i+1)%len(NAV); self.page=NAV[self.nav_i]; self.scroll=0
        if e.key==pygame.K_PAGEDOWN: self.scroll+=80
        if e.key==pygame.K_PAGEUP: self.scroll=max(0,self.scroll-80)
        if e.key==pygame.K_s and pygame.key.get_mods() & pygame.KMOD_CTRL:
            save_game(self.world, self.slot); self.msg="Saved."
        if self.moment and e.key in (pygame.K_1,pygame.K_2,pygame.K_3,pygame.K_4,pygame.K_5):
            i = e.key-pygame.K_1
            self.pick_moment(i)
            return
        if self.offer and e.key==pygame.K_y:
            self.world.accept_transfer(self.world.user(), self.offer); self.offer=None; self.msg="Transfer accepted."
        if self.offer and e.key==pygame.K_n:
            self.offer=None; self.msg="Offer rejected."
        # training 1-8
        if self.page=="TRAINING" and e.unicode in "1234567890":
            kinds = TRAIN_TYPES
            idx=int(e.unicode) if e.unicode!="0" else 9
            if 0<=idx-1<len(kinds):
                self.msg=self.world.train(self.world.user(), kinds[idx-1], 60)
        if self.page=="HOME":
            if e.key==pygame.K_SPACE: self.do_advance("day")
            if e.key==pygame.K_w: self.do_advance("week")
            if e.key==pygame.K_m: self.do_advance("month")
            if e.key==pygame.K_n: self.do_advance("next_match")
            if e.key==pygame.K_e: self.do_advance("next_event")
            if e.key==pygame.K_r: self.world.daily_life(self.world.user(),"rest")
            if e.key==pygame.K_f: self.world.daily_life(self.world.user(),"family")
            if e.key==pygame.K_p: self.world.daily_life(self.world.user(),"party")
        if self.page=="MATCH" and e.key==pygame.K_RETURN and self.match_fx:
            self.play_user_match()
        if self.page=="SETTINGS":
            if e.key==pygame.K_F5: save_game(self.world,self.slot); self.msg="Manual save."
            if e.key==pygame.K_F9:
                try: self.world=load_game(self.slot); self.msg="Loaded slot."
                except Exception as ex: self.msg=str(ex)
            if e.key==pygame.K_DELETE: delete_save(self.slot); self.msg="Deleted slot."
            if e.key in (pygame.K_1,pygame.K_2,pygame.K_3,pygame.K_4,pygame.K_5):
                self.slot=e.key-pygame.K_0
            if e.key==pygame.K_b:
                self.world.become_coach(); self.msg="You became a coach."
        if e.key==pygame.K_SLASH:
            self.search_q=""
            self.page="SEARCH"

    def do_advance(self, mode):
        ev = self.world.advance(mode)
        save_game(self.world,1,auto=True)
        if not ev:
            self.msg=f"Advanced ({mode}). {self.world.year} day {self.world.day}"
            return
        if ev["type"]=="match":
            self.match_fx=ev["fx"]; self.page="MATCH"; self.nav_i=NAV.index("MATCH")
            self.msg="Match day — press Enter to play."
        elif ev["type"]=="offer":
            self.offer=ev["offer"]; self.msg=ev["text"]+"  Y accept / N reject"
        else:
            self.msg=ev.get("text","Event")

    def play_user_match(self):
        fx=self.match_fx
        u=self.world.user()
        # 3 interactive moments then sim rest
        minutes=[12, 38, 63, 78]
        self.moment_queue=minutes
        self.match_log=[]
        self.pending_fx=fx
        self.ask_moment()

    def ask_moment(self):
        if not getattr(self,"moment_queue",None):
            fx=self.world.simulate_match(self.pending_fx)
            self.match_fx=fx
            self.moment=None
            self.msg=f"FT {fx.get('hg')}-{fx.get('ag')}"
            return
        m=self.moment_queue.pop(0)
        self.moment=self.world.interactive_moment(self.world.user(), m)

    def pick_moment(self, i):
        if not self.moment: return
        opts=self.moment["options"]
        if i>=len(opts): return
        res=self.world.resolve_choice(self.world.user(), opts[i], opts[i]["success"])
        self.match_log.append(f"Min {self.moment['minute']}: {opts[i]['name']} — {res}")
        self.ask_moment()

    def draw(self):
        self.screen.fill(BG)
        if self.page=="MENU":
            self.text("FOOTBALL LIFE SIMULATOR", 80, 160, ACC, title=True)
            self.text("Career • World • Interactive Matches • Awards • Coaching", 80, 210, DIM)
            self.text("N / Enter  New Career     L  Load Autosave     Q  Quit", 80, 320)
            self.text(self.msg, 80, 380, YEL)
            self.text(f"Dataset {DATASET_VERSION}  Season {DATASET_SEASON}  v{VERSION}", 80, 660, DIM, small=True)
            return
        if self.page=="CREATE":
            self.text("CREATE PLAYER", 40, 30, ACC, title=True)
            y=90
            keys=list(self.create.keys())
            for i,k in enumerate(keys):
                col=ACC if i==self.field_i else TXT
                self.text(f"{k:10}  {self.create[k]}", 60, y, col, b=i==self.field_i)
                y+=28
            self.text("Up/Down field  |  type  |  Tab cycles nation/pos/diff/gender  |  Enter start", 40, 680, DIM, small=True)
            self.text(self.msg, 40, 640, YEL)
            return
        # nav
        pygame.draw.rect(self.screen, (8,12,20), (0,0,W,52))
        x=8
        for i,n in enumerate(NAV):
            col=ACC if n==self.page else DIM
            self.text(n, x, 16, col, b=n==self.page, small=True)
            x+=70
        u=self.world.user() if self.world else None
        if u:
            cl=self.world.club(u["club_id"])
            self.text(f"{u['first']} {u['last']}  {u['age']}  {u['pos']}  CA {u['ca']}  {cl['name'] if cl else ''}  {self.world.year} D{self.world.day}  {self.world.difficulty}  {self.world.mode}", 12, 56, DIM, small=True)
        pygame.draw.rect(self.screen, PANEL, (12, 80, W-24, H-120), border_radius=10)
        getattr(self, "draw_"+self.page.lower(), self.draw_home)()
        pygame.draw.rect(self.screen, (8,12,20), (0,H-32,W,32))
        self.text(self.msg[:140], 12, H-26, YEL, small=True)
        if self.moment:
            self.draw_moment()

    def draw_home(self):
        u=self.world.user(); y=100
        self.text("DASHBOARD", 28, y, ACC, b=True); y+=30
        nxt=[f for f in self.world.fixtures if not f.get("played") and u and u["club_id"] in (f.get("home"),f.get("away"))]
        if nxt:
            f=nxt[0]; hc=self.world.club(f["home"]); ac=self.world.club(f["away"])
            self.text(f"Next Match: {hc['name'] if hc else '?'} vs {ac['name'] if ac else '?'}  Day {f['day']} ({f.get('comp')})", 28, y); y+=24
        self.text(f"Form {u.get('form_s')}  Fitness {u.get('fitness')}  Fatigue {u.get('fatigue')}  Morale {u.get('morale')}  Rep {u.get('rep')}  Sharp {u.get('sharpness')}", 28, y); y+=24
        self.text(f"Goals {u.get('goals')}  Assists {u.get('assists')}  Apps {u.get('apps')}  Caps {u.get('caps')}  Wealth {u.get('wealth'):,}", 28, y); y+=28
        self.text("INBOX", 28, y, ACC, b=True); y+=24
        for n in self.world.inbox[:8]:
            self.text(f"[{n.get('type')}] {n.get('title')} — {n.get('body','')[:80]}", 28, y, small=True); y+=18
        y+=8
        self.text("LATEST NEWS", 28, y, ACC, b=True); y+=22
        for n in self.world.news[:6]:
            self.text(f"{n['y']}d{n['d']}  {n['t']}: {n['b'][:90]}", 28, y, small=True); y+=18
        self.text("SPACE day  W week  M month  N next match  E next event  R rest  F family  P party", 28, 640, DIM, small=True)

    def draw_world(self):
        y=100-self.scroll
        self.text("WORLD — leagues & clubs", 28, y, ACC, b=True); y+=28
        for lg in self.world.leagues:
            clubs=[c for c in self.world.clubs if c["league_id"]==lg["id"]]
            self.text(f"{lg['name']} ({lg['nation']} T{lg['tier']})  {len(clubs)} clubs  {lg['conf']}", 28, y); y+=20
            if y>620: break

    def draw_career(self):
        u=self.world.user(); y=100
        self.text("CAREER PATH", 28, y, ACC, b=True); y+=30
        lines=[
            f"{u['first']} {u['last']} '{u.get('nick','')}'  {u['gender']}  DOB {u['dob']}",
            f"Nation {u['nation']}  Born {u['birth_city']}, {u['birth_nation']}  {u['height']}cm {u['weight']}kg",
            f"Foot {u['foot']} weak {u['weak_foot']}  #{u['number']}  {u['pos']}/{u['pos2']}  Role {u['role']}  Style {u['style']}",
            f"Personality {u['personality']} Amb {u['ambition']} Loy {u['loyalty']} Disc {u['discipline']} Conf {u['confidence']}",
            f"Lead {u['leadership']} Pat {u['patience']} Risk {u['risk']} Pro {u['professionalism']} Media {u['media_persona']}",
            f"Family {u['family_status']}  Housing {u['housing']} Car {u['car']} Lifestyle {u['lifestyle']}",
            f"CA {u['ca']} PA {u['pa']} Wonderkid {u['wonderkid']} LateBloomer {u['late_bloomer']} EarlyPeak {u['early_peak']}",
            f"Injured {u['injured']} {u.get('inj_type','')} {u.get('inj_days',0)}d  Rel coach {u.get('rel_coach')} agent {u.get('rel_agent')}",
        ]
        for L in lines:
            self.text(L, 28, y, small=False); y+=22
        self.text("Technical", 28, y, ACC, b=True); y+=22
        row=""
        for i,a in enumerate(ATTRS):
            row += f"{a}:{u.get(a,'?'):2}  "
            if (i+1)%6==0:
                self.text(row, 28, y, small=True); y+=18; row=""
        if row: self.text(row,28,y,small=True)

    def draw_match(self):
        y=100
        self.text("MATCH CENTRE", 28, y, ACC, b=True); y+=28
        if self.match_fx:
            f=self.match_fx
            hc=self.world.club(f.get("home") or 0); ac=self.world.club(f.get("away") or 0)
            self.text(f"{hc['name'] if hc else f.get('nat_h')}  {f.get('hg','-')} - {f.get('ag','-')}  {ac['name'] if ac else f.get('nat_a')}", 28, y); y+=24
            self.text(f"Comp {f.get('comp')} phase {f.get('phase','')} day {f['day']}", 28, y); y+=24
            for L in getattr(self,"match_log",[])[-8:]:
                self.text(L, 28, y, small=True); y+=18
            if not f.get("played"):
                self.text("Press ENTER to play interactive match (4 in-game choices).", 28, y+10, YEL)
        else:
            self.text("No live match. Advance time until match day.", 28, y)

    def draw_moment(self):
        pygame.draw.rect(self.screen, (10, 24, 18), (200, 160, 880, 400), border_radius=12)
        pygame.draw.rect(self.screen, ACC, (200, 160, 880, 400), 2, border_radius=12)
        m=self.moment
        self.text(m["text"], 230, 180, ACC, b=True)
        y=230
        for i,o in enumerate(m["options"]):
            self.text(f"{i+1}. {o['name']:10}  Success {o['success']}%   Risk {o['risk']}%   Fitness -{o['fitness']}", 240, y)
            y+=36
        self.text("Success is never guaranteed.", 230, 500, DIM, small=True)

    def draw_calendar(self):
        y=100
        self.text("CALENDAR", 28, y, ACC, b=True); y+=26
        u=self.world.user()
        fx=[f for f in self.world.fixtures if f["year"]==self.world.year and not f.get("played")]
        if u: fx=[f for f in fx if u["club_id"] in (f.get("home"),f.get("away")) or f.get("comp") in ("wc","ucl")]
        for f in fx[:18]:
            hc=self.world.club(f.get("home") or 0); ac=self.world.club(f.get("away") or 0)
            self.text(f"D{f['day']:3} {f.get('comp'):6} {hc['name'] if hc else f.get('nat_h','?')} vs {ac['name'] if ac else f.get('nat_a','?')}", 28, y, small=True); y+=18

    def draw_training(self):
        y=100
        self.text("TRAINING  (press 1-0)", 28, y, ACC, b=True); y+=28
        for i,t in enumerate(TRAIN_TYPES):
            self.text(f"{(i+1)%10}. {t}", 28, y); y+=22
        u=self.world.user()
        self.text(f"Fatigue {u['fatigue']} Fitness {u['fitness']} Injury risk on intense sessions.", 28, 600, DIM)

    def draw_team(self):
        y=92
        self.text("SQUAD", 28, y, ACC, b=True); y+=24
        u=self.world.user()
        for p in sorted(self.world.squad(u["club_id"]), key=lambda x: -x["ca"])[:22]:
            mark=">" if p.get("is_user") else " "
            self.text(f"{mark} #{p['number']:2} {p['pos']:3} {p['first']} {p['last']:14} CA{p['ca']:2} {p['age']:2}y Fit{p.get('fitness'):3} G{p.get('goals',0)} A{p.get('assists',0)}", 28, y, small=True); y+=17

    def draw_transfers(self):
        y=100
        self.text("TRANSFERS  window: "+self.world.transfer_window, 28, y, ACC, b=True); y+=28
        if self.offer:
            o=self.offer
            self.text(f"{o['club']}  fee {o['fee']:,}  wage {o['wage']:,}  {o['years']}y  signing {o['sign_bonus']:,}", 28, y); y+=24
            self.text("Y accept  N reject / counter later", 28, y, YEL)
        else:
            self.text("No live offer. Advance time during a window. Agent working.", 28, y)
        y+=40
        self.text("Recent world moves:", 28, y, DIM); y+=20
        for n in [x for x in self.world.news if x["c"]=="news" and "Transfer" in x["t"]][:10]:
            self.text(n["b"][:100], 28, y, small=True); y+=18

    def draw_contract(self):
        u=self.world.user(); y=100
        self.text("CONTRACT", 28, y, ACC, b=True); y+=30
        self.text(f"Wage {u['wage']:,}/w  Years {u.get('contract_years')}  Value {u['value']:,}  Release {u.get('release_clause')}", 28, y)

    def draw_agent(self):
        u=self.world.user(); y=100
        ag=self.world.agents[u.get("agent_id",0)%len(self.world.agents)]
        self.text("AGENT", 28, y, ACC, b=True); y+=28
        self.text(f"{ag['name']}  Neg {ag['negotiate']} Net {ag['network']} Rep {ag['rep']} Fee {ag['fee']}%  {ag['personality']}", 28, y); y+=24
        self.text(f"Your relationship {u.get('rel_agent')}", 28, y)

    def draw_media(self):
        y=100
        self.text("MEDIA", 28, y, ACC, b=True); y+=28
        for n in self.world.news[:16]:
            self.text(f"{n['t']}: {n['b'][:100]}", 28, y, small=True); y+=18

    def draw_social(self):
        u=self.world.user(); y=100
        self.text("SOCIAL", 28, y, ACC, b=True); y+=28
        self.text(f"Followers {u.get('followers'):,}  Media persona {u.get('media_persona')}", 28, y)

    def draw_rankings(self):
        y=100
        self.text("RANKINGS / TABLE", 28, y, ACC, b=True); y+=24
        u=self.world.user(); lg=self.world.league_of(u["club_id"])
        if not lg: return
        for i,r in enumerate(self.world.table_list(lg["id"])[:20],1):
            self.text(f"{i:2}. {r['name'][:22]:22}  P{r['p']:2} W{r['w']:2} D{r['d']:2} L{r['l']:2}  GD{r['gd']:3}  Pts {r['pts']:3}", 28, y, small=True); y+=17

    def draw_awards(self):
        y=100
        self.text("AWARDS", 28, y, ACC, b=True); y+=24
        if not self.world.awards_hist:
            self.text("Awards are simulated at season end from real stats.", 28, y)
        for a in self.world.awards_hist[-20:][::-1]:
            self.text(f"{a['y']}  {a['award']}: {a['name']}", 28, y, small=True); y+=17

    def draw_stats(self):
        u=self.world.user(); y=100
        self.text("STATS & RECORDS", 28, y, ACC, b=True); y+=28
        tops=sorted(self.world.players, key=lambda p:-p.get("goals",0))[:12]
        self.text("Top scorers (career sim)", 28, y); y+=20
        for p in tops:
            self.text(f"{p['first']} {p['last']}  G{p.get('goals',0)} A{p.get('assists',0)} Apps{p.get('apps',0)}", 28, y, small=True); y+=17

    def draw_trophies(self):
        y=100
        self.text("TROPHIES", 28, y, ACC, b=True); y+=24
        u=self.world.user(); c=self.world.club(u["club_id"])
        if c: self.text(f"{c['name']} historic trophies: {c.get('trophies')}", 28, y)

    def draw_history(self):
        y=100
        self.text("HISTORY", 28, y, ACC, b=True); y+=24
        for h in self.world.history[-15:][::-1]:
            self.text(f"{h.get('y')} {h.get('type')} {h.get('txt')}", 28, y, small=True); y+=18
        if not self.world.history:
            self.text("Career history fills as you transfer, win, retire.", 28, y)

    def draw_settings(self):
        y=100
        self.text("SETTINGS / SAVE", 28, y, ACC, b=True); y+=28
        self.text(f"Slot {self.slot} (keys 1-5)  F5 save  F9 load  Del delete  B become coach", 28, y); y+=24
        self.text(f"Dataset {self.world.dataset}  Generated youths {self.world.generated_count}", 28, y); y+=24
        self.text("Difficulty affects transfers, growth, injuries, errors, competition.", 28, y); y+=24
        self.text("Left/Right switch menus. Ctrl+S save.", 28, y)

    def draw_search(self):
        y=100
        self.text("SEARCH  (type not wired in this view — use names in WORLD/TEAM)", 28, y)

# alias
def draw_dispatch():
    pass
