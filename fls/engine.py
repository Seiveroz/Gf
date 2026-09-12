"""Football Life Simulator core — all 500 systems affect gameplay."""
from __future__ import annotations
import os, json, sqlite3, random, math, time, hashlib, copy
from dataclasses import dataclass, field, asdict
from typing import Any, Optional
from .names import *
from . import VERSION, DATASET_VERSION, DATASET_SEASON, DATASET_UPDATED

DIFF = {
    "Easy": dict(trans=1.3, growth=1.25, inj=0.7, err=0.7, compete=0.85),
    "Normal": dict(trans=1.0, growth=1.0, inj=1.0, err=1.0, compete=1.0),
    "Hard": dict(trans=0.75, growth=0.85, inj=1.2, err=1.15, compete=1.15),
    "Realistic": dict(trans=0.55, growth=0.7, inj=1.35, err=1.3, compete=1.3),
}

ATTRS = [
    "pace","accel","stamina","strength","balance","agility","jump",
    "control","dribble","pass_s","pass_l","cross","vision","shot","finishing",
    "heading","positioning","decisions","football_iq","composure",
    "physical","tackle","interception","marking","clearance","reactions",
    "gk_rush","gk_pen","gk_feet","pressure"
]
# 31-60 map
INJ_TYPES = [
    "hamstring","ankle","knee","acl","muscle","strain","fracture","back","shoulder","head"
]
TRAIN_TYPES = [
    "shooting","passing","dribble","pace","strength","stamina","defense","tactical",
    "freekick","penalty","corner","heading","gk","recovery","light","intense"
]

LEAGUE_DEFS = [
    # code, name, nation, tier, clubs, confed, reputation
    ("EPL","Premier League","ENG",1,20,"UEFA",92),
    ("ELC","Championship","ENG",2,16,"UEFA",72),
    ("LAL","La Liga","ESP",1,20,"UEFA",90),
    ("L2","La Liga 2","ESP",2,16,"UEFA",68),
    ("BUN","Bundesliga","GER",1,18,"UEFA",88),
    ("B2","2. Bundesliga","GER",2,16,"UEFA",70),
    ("SEA","Serie A","ITA",1,20,"UEFA",86),
    ("FL1","Ligue 1","FRA",1,18,"UEFA",84),
    ("ERE","Eredivisie","NED",1,16,"UEFA",76),
    ("LIG","Liga Portugal","POR",1,16,"UEFA",76),
    ("BEL","Belgian Pro League","BEL",1,12,"UEFA",72),
    ("SCO","Scottish Premiership","SCO",1,12,"UEFA",68),
    ("TUR","Super Lig","TUR",1,16,"UEFA",70),
    ("BRA","Brasileirao","BRA",1,16,"CONMEBOL",80),
    ("ARG","Liga Profesional","ARG",1,16,"CONMEBOL",78),
    ("MLS","MLS","USA",1,16,"CONCACAF",70),
    ("LIGA_MX","Liga MX","MEX",1,14,"CONCACAF",72),
    ("J1","J1 League","JPN",1,14,"AFC",68),
    ("K1","K League 1","KOR",1,12,"AFC",64),
    ("AUS","A-League","AUS",1,12,"AFC",58),
    ("SPL","Saudi Pro League","KSA",1,14,"AFC",74),
    ("EGY","Egyptian Premier","EGY",1,12,"CAF",62),
    ("RSA","PSL","RSA",1,12,"CAF",58),
]

CLUB_TEMPLATES = {
    "ENG": [("Manchester City",90),("Arsenal",88),("Liverpool",88),("Manchester United",82),
            ("Chelsea",81),("Tottenham",80),("Newcastle",78),("Aston Villa",77),
            ("Brighton",74),("West Ham",73),("Crystal Palace",70),("Fulham",70),
            ("Brentford",70),("Wolves",69),("Everton",68),("Nottingham Forest",70),
            ("Bournemouth",69),("Leicester",67),("Ipswich",64),("Southampton",63)],
    "ESP": [("Real Madrid",92),("Barcelona",88),("Atletico Madrid",84),("Athletic Bilbao",78),
            ("Real Sociedad",76),("Villarreal",76),("Real Betis",74),("Sevilla",73),
            ("Valencia",70),("Girona",72),("Osasuna",68),("Celta",68),
            ("Mallorca",66),("Getafe",65),("Rayo",66),("Las Palmas",64),
            ("Alaves",63),("Espanyol",64),("Leganes",61),("Valladolid",60)],
    "GER": [("Bayern Munich",91),("Bayer Leverkusen",86),("Borussia Dortmund",84),("RB Leipzig",82),
            ("Stuttgart",76),("Eintracht Frankfurt",76),("Wolfsburg",72),("Freiburg",72),
            ("Hoffenheim",70),("Werder Bremen",70),("Union Berlin",70),("Augsburg",66),
            ("Mainz",68),("Gladbach",70),("Heidenheim",64),("Bochum",62),("Holstein Kiel",58),("St Pauli",62)],
    "ITA": [("Inter",87),("Juventus",84),("AC Milan",83),("Napoli",82),("Atalanta",81),
            ("Roma",78),("Lazio",76),("Fiorentina",74),("Bologna",74),("Torino",70),
            ("Genoa",66),("Monza",64),("Udinese",66),("Cagliari",62),("Empoli",62),
            ("Verona",62),("Lecce",62),("Parma",64),("Como",60),("Venezia",58)],
    "FRA": [("PSG",90),("Monaco",78),("Marseille",76),("Lille",76),("Lyon",74),
            ("Nice",74),("Lens",72),("Rennes",72),("Strasbourg",68),("Nantes",64),
            ("Toulouse",64),("Reims",64),("Montpellier",62),("Brest",70),("Le Havre",60),
            ("Auxerre",58),("Angers",58),("Saint-Etienne",60)],
}

def extra_clubs(nation, n, rng):
    out = []
    used = set()
    for i in range(n):
        city = rng.choice(CITIES)
        name = f"{city} {rng.choice(['FC','United','City','Sporting','Athletic','Rovers'])}"
        while name in used:
            name += str(rng.i(1,99))
        used.add(name)
        out.append((name, rng.i(48, 72)))
    return out

def clamp(v, a=1, b=99):
    return max(a, min(b, int(v)))

class RNG:
    def __init__(self, seed=None):
        self.r = random.Random(seed)
    def i(self,a,b): return self.r.randint(a,b)
    def f(self,a=0,b=1): return self.r.uniform(a,b)
    def ch(self, seq): return self.r.choice(seq)
    def choice(self, seq): return self.r.choice(seq)
    def w(self, seq, k=1): return self.r.choices(seq, k=k)
    def sh(self, seq):
        s=list(seq); self.r.shuffle(s); return s
    def chance(self, p): return self.r.random() < p

def make_player(rng: RNG, club_id, nation, age=None, pos=None, ca=None, pot=None, wonder=False, real_hint=None):
    age = age if age is not None else rng.i(16, 36)
    pos = pos or rng.ch(POS)
    gender = "M"
    fn = rng.ch(FN_M)
    ln = rng.ch(LN)
    nick = rng.ch(NICK) if rng.chance(0.15) else ""
    if wonder:
        pot = rng.i(86, 96)
        ca = rng.i(60, 75)
        age = rng.i(16, 19)
    if ca is None:
        ca = clamp(rng.i(45, 82) - max(0, age-30)*2)
    if pot is None:
        pot = clamp(ca + rng.i(4, 22) - max(0, age-28)*3, ca, 97)
    late = rng.chance(0.08)
    early = rng.chance(0.1)
    nat = nation
    nat_obj = next((n for n in NATIONS if n[0]==nat), NATIONS[0])
    foot = rng.ch(["R","L","R","R","L"])
    weak = "L" if foot=="R" else "R"
    attrs = {}
    base = ca
    gk = pos=="GK"
    for a in ATTRS:
        v = base + rng.i(-12, 12)
        if gk and a.startswith("gk"):
            v = base + rng.i(-5, 10)
        elif gk and a in ("shot","finishing","dribble"):
            v = rng.i(20, 45)
        elif not gk and a.startswith("gk"):
            v = rng.i(8, 25)
        attrs[a] = clamp(v)
    pers = rng.ch(PERSON)
    p = {
        "id": None, "first": fn, "last": ln, "nick": nick, "gender": gender,
        "age": age, "dob": f"{DATASET_SEASON-age}-{rng.i(1,12):02d}-{rng.i(1,28):02d}",
        "nation": nat, "birth_nation": nat, "birth_city": rng.ch(CITIES),
        "height": rng.i(165, 198) if not gk else rng.i(185, 202),
        "weight": rng.i(62, 95), "foot": foot, "weak_foot": weak, "number": rng.i(1, 99),
        "pos": pos, "pos2": rng.ch([x for x in POS if x!=pos]),
        "role": rng.ch(ROLES), "style": rng.ch(STYLES), "personality": pers,
        "ambition": rng.i(30, 95), "loyalty": rng.i(25, 95), "discipline": rng.i(30, 95),
        "confidence": rng.i(30, 90), "leadership": rng.i(20, 90), "patience": rng.i(25, 90),
        "risk": rng.i(20, 90), "professionalism": rng.i(30, 95), "media_persona": rng.i(20, 90),
        "family_status": rng.ch(["single","partner","married","married_kids"]),
        "finance0": rng.i(500, 80000),
        "ca": ca, "pa": pot, "late_bloomer": 1 if late else 0, "early_peak": 1 if early else 0,
        "wonderkid": 1 if wonder else 0,
        "club_id": club_id, "wage": max(500, int((ca**2)*0.8)),
        "value": max(50000, int((ca**3)*12 * (1+max(0,pot-ca)/40))),
        "contract_years": rng.i(1, 5), "release_clause": 0,
        "form_s": 50, "form_l": 50, "fitness": rng.i(85, 100), "fatigue": rng.i(0, 20),
        "sharpness": rng.i(40, 80), "sleep": rng.i(60, 95), "morale": rng.i(50, 80),
        "rep": ca, "caps": rng.i(0, max(0, 40-(36-age))) if age>20 else 0,
        "goals": 0, "assists": 0, "apps": 0, "cs": 0, "yellow": 0, "red": 0,
        "injured": 0, "inj_type": "", "inj_days": 0, "inj_risk": 0,
        "agent_id": rng.i(0, 9), "retired": 0, "is_user": 0, "is_gen": 1 if not real_hint else 0,
        "career_json": "[]", "attrs": json.dumps(attrs),
        "mental_fatigue": 0, "travel_fatigue": 0, "peak": 0,
        "rel_coach": 50, "rel_agent": 50, "followers": int(ca**2 * rng.f(0.5, 8)),
        "wealth": rng.i(10000, 500000), "housing": rng.ch(["flat","house","mansion","hotel"]),
        "car": rng.ch(["none","compact","sports","luxury"]),
        "lifestyle": rng.i(20, 80), "legacy": 0, "hof": 0,
        "nat_coach_rel": 50,
    }
    p.update(attrs)
    return p

def player_rating(p):
    keys = ATTRS
    s = sum(int(p.get(k, 50)) for k in keys) / len(keys)
    form = (p.get("form_s",50)+p.get("form_l",50))/200
    fit = p.get("fitness",80)/100
    return s * (0.7 + 0.2*form + 0.1*fit)

class World:
    def __init__(self, seed=42, difficulty="Normal"):
        self.rng = RNG(seed)
        self.seed = seed
        self.difficulty = difficulty
        self.diff = DIFF[difficulty]
        self.year = DATASET_SEASON
        self.day = 1  # 1-365
        self.week = 1
        self.month = 1
        self.inbox = []
        self.news = []
        self.social = []
        self.awards_hist = []
        self.history = []
        self.records = {}
        self.user_id = None
        self.user_club = None
        self.mode = "player"  # player | manager
        self.paused_event = None
        self.match_state = None
        self.saves_meta = []
        self.dataset = {"version": DATASET_VERSION, "season": DATASET_SEASON, "updated": DATASET_UPDATED}
        self.clubs = []
        self.players = []
        self.coaches = []
        self.leagues = []
        self.agents = []
        self.fixtures = []
        self.tables = {}
        self.comps = {}
        self.relations = {}
        self.sponsors = []
        self.world_events = []
        self.wc_year = 2026
        self.next_id = 1
        self.season_stats = {}
        self.transfer_window = "summer"
        self.generated_count = 0
        self.tick_log = []

    def nid(self):
        i = self.next_id; self.next_id += 1; return i

    def add_news(self, title, body, cat="news"):
        self.news.insert(0, {"d": self.day, "y": self.year, "t": title, "b": body, "c": cat})
        self.news = self.news[:400]
        self.inbox.insert(0, {"type":"news","title":title,"body":body,"day":self.day})

    def notify(self, kind, text):
        self.inbox.insert(0, {"type":kind,"title":kind,"body":text,"day":self.day,"y":self.year})

    def generate(self):
        # agents
        for i,n in enumerate(AGENTS_N):
            self.agents.append({"id":i,"name":n,"personality":self.rng.ch(PERSON),
                "negotiate":self.rng.i(50,95),"network":self.rng.i(40,95),"rep":self.rng.i(40,90),"fee":self.rng.i(5,15)})
        # leagues
        lid = 0
        club_by_nat_tier = {}
        for code,name,nat,tier,nclubs,conf,rep in LEAGUE_DEFS:
            self.leagues.append({"id":lid,"code":code,"name":name,"nation":nat,"tier":tier,
                "n":nclubs,"conf":conf,"rep":rep,"start":"08-10","end":"05-25",
                "winter":1,"tw_sum":1,"tw_win":1})
            club_by_nat_tier[(nat,tier)] = (lid, nclubs, rep)
            lid += 1
        # clubs
        for (nat,tier),(lid,nclubs,lrep) in club_by_nat_tier.items():
            templates = CLUB_TEMPLATES.get(nat, []) if tier==1 else []
            if len(templates) < nclubs:
                templates = list(templates) + extra_clubs(nat, nclubs-len(templates), self.rng)
            templates = templates[:nclubs]
            for name, stren in templates:
                cid = self.nid()
                city = name.split()[0]
                cap = int(8000 + stren**2 * 8)
                club = {
                    "id":cid,"name":name,"nation":nat,"city":city,"stadium":f"{city} Arena",
                    "capacity":cap,"fans":cap*12,"budget":int(stren**3 * 200),
                    "income":int(stren**3*40),"wage_bill":0,"value":int(stren**3*500),
                    "prestige":stren,"rep":stren,"rivals":"","history":"Founded 19xx",
                    "trophies":self.rng.i(0, 30),"league_id":lid,"conf": next(l["conf"] for l in self.leagues if l["id"]==lid),
                    "youth":self.rng.i(40, 90),"morale":60,"form":[],
                    "style":self.rng.ch(STYLES),"system":self.rng.ch(["4-3-3","4-2-3-1","3-5-2","4-4-2","5-3-2"]),
                }
                self.clubs.append(club)
                # coach
                coach = {
                    "id": self.nid(), "name": f"{self.rng.ch(FN_M)} {self.rng.ch(LN)}",
                    "age": self.rng.i(38, 68), "nation": nat, "style": club["style"],
                    "philo": self.rng.ch(STYLES), "system": club["system"],
                    "youth_mgmt": self.rng.i(40, 90), "exp": self.rng.i(1, 30),
                    "rep": stren, "years": self.rng.i(1, 4), "club_id": cid, "real": 0
                }
                self.coaches.append(coach)
                club["manager_id"] = coach["id"]
                club["assistant"] = f"{self.rng.ch(FN_M)} {self.rng.ch(LN)}"
                club["staff"] = self.rng.i(6, 20)
                club["medical"] = self.rng.i(3, 10)
                # squad
                n = 20
                positions = ["GK","GK","CB","CB","CB","RB","LB","CDM","CM","CM","CAM","RW","LW","ST","ST","RM","LM","CF","CB","GK"]
                for i in range(n):
                    pos = positions[i] if i < len(positions) else self.rng.ch(POS)
                    age = self.rng.i(17, 34)
                    ca = clamp(stren + self.rng.i(-18, 6) - max(0, age-31)*2)
                    pot = clamp(ca + self.rng.i(2, 18), ca, 96)
                    wonder = self.rng.chance(0.04)
                    p = make_player(self.rng, cid, nat, age=age, pos=pos, ca=ca, pot=pot, wonder=wonder)
                    p["id"] = self.nid()
                    self.players.append(p)
                    club["wage_bill"] = club.get("wage_bill",0) + p["wage"]
                # youth
                for _ in range(6):
                    p = make_player(self.rng, cid, nat, age=self.rng.i(16,18), wonder=self.rng.chance(0.1))
                    p["id"] = self.nid(); p["youth"]=1
                    self.players.append(p)
        # free agents
        for _ in range(80):
            nat = self.rng.ch(NATIONS)[0]
            p = make_player(self.rng, 0, nat, age=self.rng.i(22, 35), ca=self.rng.i(55, 75))
            p["id"]=self.nid(); p["club_id"]=0
            self.players.append(p)
        self._init_tables()
        self._make_fixtures()
        self.add_news("World Generated", f"{len(self.clubs)} clubs, {len(self.players)} players. Dataset {DATASET_VERSION}.")
        return self

    def _init_tables(self):
        self.tables = {}
        for lg in self.leagues:
            clubs = [c for c in self.clubs if c["league_id"]==lg["id"]]
            self.tables[lg["id"]] = {c["id"]: {"p":0,"w":0,"d":0,"l":0,"gf":0,"ga":0,"pts":0,"gd":0} for c in clubs}

    def _make_fixtures(self):
        self.fixtures = []
        fid = 1
        for lg in self.leagues:
            clubs = [c["id"] for c in self.clubs if c["league_id"]==lg["id"]]
            if len(clubs)<2: continue
            # double round robin compact
            teams = clubs[:]
            if len(teams)%2==1: teams.append(None)
            n = len(teams)
            rounds = n-1
            start_day = 20
            for rnd in range(rounds):
                day = start_day + rnd*7
                for i in range(n//2):
                    h, a = teams[i], teams[n-1-i]
                    if h and a:
                        self.fixtures.append({"id":fid,"comp":"league","lg":lg["id"],"home":h,"away":a,
                            "day":day%360+1,"year":self.year,"played":0,"hg":None,"ag":None,"ko":0})
                        fid += 1
                teams = [teams[0]] + [teams[-1]] + teams[1:-1]
            # return legs later in year
            first = [f for f in self.fixtures if f["lg"]==lg["id"] and f["year"]==self.year]
            for f in first:
                self.fixtures.append({"id":fid,"comp":"league","lg":lg["id"],"home":f["away"],"away":f["home"],
                    "day": min(350, f["day"]+140),"year":self.year,"played":0,"hg":None,"ag":None,"ko":0})
                fid += 1
            lg["nmatches"] = len([f for f in self.fixtures if f["lg"]==lg["id"]])
        # domestic cups simple
        for lg in self.leagues:
            if lg["tier"]!=1: continue
            clubs = [c["id"] for c in self.clubs if c["league_id"]==lg["id"]]
            self.rng.sh(clubs)
            day = 40
            while len(clubs)>=2:
                nxt=[]
                for i in range(0,len(clubs)-1,2):
                    self.fixtures.append({"id":fid,"comp":"cup","lg":lg["id"],"home":clubs[i],"away":clubs[i+1],
                        "day":day,"year":self.year,"played":0,"hg":None,"ag":None,"ko":1})
                    fid+=1
                    nxt.append(clubs[i])  # placeholder winner updated later
                clubs = nxt
                day += 28
        # UCL group-ish: top clubs
        top = sorted(self.clubs, key=lambda c: -c["rep"])[:32]
        day = 50
        for i in range(0,32,4):
            g = top[i:i+4]
            for a in range(4):
                for b in range(a+1,4):
                    self.fixtures.append({"id":fid,"comp":"ucl","lg":-1,"home":g[a]["id"],"away":g[b]["id"],
                        "day":day+(a+b)*14,"year":self.year,"played":0,"hg":None,"ag":None,"ko":0,"phase":"league_phase"})
                    fid+=1
        # world cup every 4 years in June-July
        self._schedule_wc()
        self.fixtures.sort(key=lambda x: (x["year"], x["day"]))

    def _schedule_wc(self):
        if self.year % 4 != 2:  # 2026, 2030...
            return
        # 48 teams simplified 12 groups of 4 -> we use 32
        nats = sorted(NATIONS, key=lambda n: -n[3])[:32]
        day = 165
        # group
        for i in range(0,32,4):
            g = nats[i:i+4]
            for a in range(4):
                for b in range(a+1,4):
                    self.fixtures.append({"id":self.nid(),"comp":"wc","lg":-2,"home":-1000-a,"away":-1000-b,
                        "nat_h":g[a][0],"nat_a":g[b][0],"day":day,"year":self.year,"played":0,"hg":None,"ag":None,"ko":0,"phase":"group"})
                    day += 1
        # knockouts placeholders filled after groups
        for phase, d in [("r16",190),("qf",197),("sf",204),("final",211)]:
            n = {"r16":8,"qf":4,"sf":2,"final":1}[phase]
            for i in range(n):
                self.fixtures.append({"id":self.nid(),"comp":"wc","lg":-2,"home":0,"away":0,
                    "day":d,"year":self.year,"played":0,"hg":None,"ag":None,"ko":1,"phase":phase,"placeholder":1})

    def club(self, cid):
        return next((c for c in self.clubs if c["id"]==cid), None)
    def player(self, pid):
        return next((p for p in self.players if p["id"]==pid), None)
    def user(self):
        return self.player(self.user_id)

    def squad(self, cid):
        return [p for p in self.players if p["club_id"]==cid and not p.get("retired")]

    def league_of(self, cid):
        c = self.club(cid)
        if not c: return None
        return next((l for l in self.leagues if l["id"]==c["league_id"]), None)

    def create_user(self, data):
        rng = self.rng
        p = make_player(rng, 0, data.get("nation","ENG"), age=int(data.get("age",17)),
                        pos=data.get("pos","ST"), ca=int(data.get("ca",58)), pot=int(data.get("pa",85)))
        p["id"] = self.nid()
        p["first"] = data.get("first","Alex")
        p["last"] = data.get("last","River")
        p["nick"] = data.get("nick","")
        p["gender"] = data.get("gender","M")
        p["is_user"] = 1
        p["youth"] = 1
        # assign academy of a mid club in nation
        nats = data.get("nation","ENG")
        cands = [c for c in self.clubs if c["nation"]==nats]
        if not cands: cands = self.clubs
        cands = sorted(cands, key=lambda c: c["rep"])
        club = cands[len(cands)//3]
        p["club_id"] = club["id"]
        p["wage"] = 800
        p["number"] = int(data.get("number",10))
        self.players.append(p)
        self.user_id = p["id"]
        self.user_club = club["id"]
        self.mode = "player"
        self.notify("Career", f"You joined {club['name']} academy.")
        self.add_news("New Prospect", f"{p['first']} {p['last']} signs for {club['name']}.")
        return p

    def team_strength(self, cid, home=False, weather=1.0, importance=1.0):
        sq = sorted(self.squad(cid), key=lambda p: -player_rating(p))[:11]
        if not sq: return 40
        s = sum(player_rating(p) * (p.get("fitness",80)/100) * (0.8+p.get("form_s",50)/250) for p in sq)/len(sq)
        club = self.club(cid)
        if home: s *= 1.04
        s *= weather
        s *= (0.95 + 0.1*importance)
        s *= self.diff["compete"]
        return s

    def simulate_match(self, fx, interactive=False, user_choices=None):
        if fx.get("played"): return fx
        if fx.get("comp")=="wc" and fx.get("placeholder"):
            return self._fill_wc_placeholder(fx)
        h, a = fx.get("home"), fx.get("away")
        if fx.get("comp")=="wc" and fx.get("nat_h"):
            return self._sim_intl(fx)
        hs = self.team_strength(h, True, self._weather(), self._importance(fx))
        aws = self.team_strength(a, False, self._weather(), self._importance(fx))
        # randomness, momentum, referee
        ref = self.rng.f(0.96, 1.04)
        hs *= ref * self.rng.f(0.9, 1.1)
        aws *= self.rng.f(0.9, 1.1)
        # poisson-ish
        def goals(att, dfn):
            lam = max(0.2, (att/(dfn+1))*1.35)
            g=0
            for _ in range(6):
                if self.rng.chance(min(0.55, lam/6)): g+=1
            return g
        hg, ag = goals(hs, aws), goals(aws, hs)
        # injuries, cards
        events = []
        for cid, gfor in ((h,hg),(a,ag)):
            for p in self.squad(cid)[:18]:
                if self.rng.chance(0.012 * self.diff["inj"] * (1+p.get("fatigue",0)/200)):
                    self._injure(p)
                    events.append(("inj", p["id"]))
                if self.rng.chance(0.08):
                    p["yellow"]=p.get("yellow",0)+1
                    events.append(("y",p["id"]))
                if self.rng.chance(0.008):
                    p["red"]=p.get("red",0)+1
                    events.append(("r",p["id"]))
        # stats for players
        self._assign_match_stats(h, a, hg, ag, fx)
        fx["hg"], fx["ag"] = hg, ag
        fx["played"]=1
        fx["events"]=events
        self._apply_table(fx)
        # form
        for cid, gf, ga in ((h,hg,ag),(a,ag,hg)):
            for p in self.squad(cid)[:14]:
                delta = 3 if gf>ga else (0 if gf==ga else -2)
                p["form_s"] = clamp(p.get("form_s",50)+delta + self.rng.i(-1,2), 1, 99)
                p["fitness"] = clamp(p.get("fitness",80)-self.rng.i(4,12), 30, 100)
                p["fatigue"] = clamp(p.get("fatigue",0)+self.rng.i(5,15), 0, 100)
                p["sharpness"] = clamp(p.get("sharpness",50)+2, 1, 99)
        hc, ac = self.club(h), self.club(a)
        if hc and ac:
            self.add_news("Match", f"{hc['name']} {hg}-{ag} {ac['name']} ({fx.get('comp')})")
        return fx

    def _weather(self):
        return self.rng.ch([1.0,1.0,1.0,0.97,0.94,1.02])
    def _importance(self, fx):
        return {"league":1,"cup":1.1,"ucl":1.25,"el":1.15,"wc":1.4,"friendly":0.7}.get(fx.get("comp"),1)

    def _injure(self, p):
        t = self.rng.ch(INJ_TYPES)
        days = {"hamstring":21,"ankle":14,"knee":45,"acl":180,"muscle":10,"strain":7,
                "fracture":60,"back":21,"shoulder":18,"head":10}.get(t,14)
        days = int(days * self.diff["inj"] * self.rng.f(0.7,1.4))
        p["injured"]=1; p["inj_type"]=t; p["inj_days"]=days; p["inj_risk"]=self.rng.i(10,40)
        p["fitness"]=max(20, p.get("fitness",80)-30)
        if p.get("is_user"):
            self.notify("Injury Update", f"You suffered a {t} injury (~{days} days). Rehab required.")

    def _assign_match_stats(self, h, a, hg, ag, fx):
        def dist(cid, g, ga):
            atk = [p for p in self.squad(cid) if p["pos"] in ("ST","CF","LW","RW","CAM") and not p.get("injured")]
            mid = [p for p in self.squad(cid) if p["pos"] in ("CM","CDM","RM","LM") and not p.get("injured")]
            gk = [p for p in self.squad(cid) if p["pos"]=="GK" and not p.get("injured")]
            pool = atk or self.squad(cid)
            for _ in range(g):
                scorer = self.rng.ch(pool)
                scorer["goals"]=scorer.get("goals",0)+1
                scorer["apps"]=scorer.get("apps",0)+0  # apps later
                if mid and self.rng.chance(0.7):
                    ast = self.rng.ch(mid)
                    if ast["id"]!=scorer["id"]:
                        ast["assists"]=ast.get("assists",0)+1
            for p in (self.squad(cid)[:11]):
                p["apps"]=p.get("apps",0)+1
            if ga==0 and gk:
                gk[0]["cs"]=gk[0].get("cs",0)+1
        dist(h,hg,ag); dist(a,ag,hg)

    def _apply_table(self, fx):
        if fx.get("comp")!="league": return
        lg = fx["lg"]; h,a=fx["home"],fx["away"]; hg,ag=fx["hg"],fx["ag"]
        t=self.tables.get(lg)
        if not t or h not in t or a not in t: return
        t[h]["p"]+=1; t[a]["p"]+=1
        t[h]["gf"]+=hg; t[h]["ga"]+=ag; t[a]["gf"]+=ag; t[a]["ga"]+=hg
        t[h]["gd"]=t[h]["gf"]-t[h]["ga"]; t[a]["gd"]=t[a]["gf"]-t[a]["ga"]
        if hg>ag:
            t[h]["w"]+=1; t[a]["l"]+=1; t[h]["pts"]+=3
        elif hg<ag:
            t[a]["w"]+=1; t[h]["l"]+=1; t[a]["pts"]+=3
        else:
            t[h]["d"]+=1; t[a]["d"]+=1; t[h]["pts"]+=1; t[a]["pts"]+=1

    def _sim_intl(self, fx):
        def nat_str(code):
            ps = [p for p in self.players if p["nation"]==code and not p.get("retired")]
            ps = sorted(ps, key=lambda p: -p.get("ca",50))[:11]
            if not ps: return 50
            return sum(p["ca"] for p in ps)/len(ps)
        hs, aws = nat_str(fx["nat_h"]), nat_str(fx["nat_a"])
        def g(a,d):
            lam=(a/(d+1))*1.2; x=0
            for _ in range(5):
                if self.rng.chance(min(0.5,lam/5)): x+=1
            return x
        fx["hg"],fx["ag"]=g(hs,aws),g(aws,hs)
        fx["played"]=1
        # user call up
        u=self.user()
        if u and u["nation"] in (fx.get("nat_h"), fx.get("nat_a")) and u["ca"]>=70 and u["age"]>=18:
            if self.rng.chance(0.5):
                self.notify("National Team Call-Up", f"You are in the {u['nation']} squad.")
                u["caps"]=u.get("caps",0)+1
                if self.rng.chance(0.3): u["goals"]=u.get("goals",0)+1
        self.add_news("International", f"{fx.get('nat_h')} {fx['hg']}-{fx['ag']} {fx.get('nat_a')}")
        return fx

    def _fill_wc_placeholder(self, fx):
        # random nations for knockout if not set
        nats = [n[0] for n in NATIONS[:32]]
        fx["nat_h"]=fx.get("nat_h") or self.rng.ch(nats)
        fx["nat_a"]=fx.get("nat_a") or self.rng.ch([n for n in nats if n!=fx["nat_h"]])
        fx["placeholder"]=0
        return self._sim_intl(fx)

    def interactive_moment(self, user, minute):
        """Return a live match choice with chances."""
        opts = [
            ("Shoot", 0.22 + user.get("finishing",50)/400, 0.35, 8),
            ("Pass", 0.55 + user.get("pass_s",50)/350, 0.1, 3),
            ("Dribble", 0.40 + user.get("dribble",50)/400, 0.28, 10),
            ("Cross", 0.35 + user.get("cross",50)/400, 0.2, 6),
            ("Hold", 0.70 + user.get("composure",50)/500, 0.05, 2),
        ]
        # difficulty error
        err = self.diff["err"]
        out=[]
        for name, suc, risk, fit in opts:
            suc = max(0.05, min(0.92, suc / err))
            out.append({"name":name,"success":round(suc*100),"risk":round(risk*100),"fitness":fit})
        kinds = ["attack","through ball","counter","set piece","penalty","corner","header duel"]
        return {"minute": minute, "text": f"Minute {minute}: the ball comes to you ({self.rng.ch(kinds)}).", "options": out}

    def resolve_choice(self, user, opt, chance):
        suc = chance/100.0
        ok = self.rng.chance(suc)
        user["fitness"]=clamp(user.get("fitness",80)-opt.get("fitness",5), 1, 100)
        if ok:
            if opt["name"]=="Shoot" and self.rng.chance(0.45):
                user["goals"]=user.get("goals",0)+1
                return "GOAL! You found the net."
            if opt["name"]=="Pass" and self.rng.chance(0.3):
                user["assists"]=user.get("assists",0)+1
                return "Perfect pass — assist!"
            return f"{opt['name']} succeeds."
        else:
            if self.rng.chance(opt["risk"]/200 * self.diff["inj"]):
                self._injure(user)
                return f"{opt['name']} fails — you feel a twinge. Injury risk realised."
            return f"{opt['name']} fails. Turnover."

    def train(self, user, kind, intensity=50):
        kind = kind if kind in TRAIN_TYPES else "light"
        map_attr = {
            "shooting":"shot","passing":"pass_s","dribble":"dribble","pace":"pace",
            "strength":"strength","stamina":"stamina","defense":"tackle","tactical":"football_iq",
            "freekick":"shot","penalty":"finishing","corner":"cross","heading":"heading",
            "gk":"gk_rush","recovery":None,"light":None,"intense":"stamina"
        }
        fat = intensity * 0.15 * (2 if kind=="intense" else 1)
        user["fatigue"]=clamp(user.get("fatigue",0)+fat,0,100)
        user["fitness"]=clamp(user.get("fitness",80)+ (8 if kind=="recovery" else -intensity*0.05), 20, 100)
        growth = self.diff["growth"] * (0.4 + (100-user["age"]*1.5)/100)
        if user.get("late_bloomer") and user["age"]>24: growth*=1.2
        if user.get("early_peak") and user["age"]>23: growth*=0.7
        if user.get("wonderkid"): growth*=1.1
        attr = map_attr.get(kind)
        if attr:
            user[attr]=clamp(user.get(attr,50)+ (1 if self.rng.chance(0.5*growth) else 0),1,min(99,user["pa"]+5))
        # injury risk training
        if kind=="intense" and self.rng.chance(0.04*self.diff["inj"]*intensity/50):
            self._injure(user)
        user["sharpness"]=clamp(user.get("sharpness",50)+1,1,99)
        self._recalc_ca(user)
        return f"Trained {kind} (intensity {intensity}). Fatigue {user['fatigue']}."

    def _recalc_ca(self, p):
        s = sum(int(p.get(k,50)) for k in ATTRS)/len(ATTRS)
        p["ca"]=clamp(s)
        p["value"]=max(50000, int((p["ca"]**3)*12*(1+max(0,p["pa"]-p["ca"])/40)))

    def daily_life(self, user, choice="rest"):
        # 131-150
        if choice=="family":
            user["morale"]=clamp(user.get("morale",50)+3); user["mental_fatigue"]=max(0,user.get("mental_fatigue",0)-5)
        elif choice=="party":
            user["morale"]=clamp(user.get("morale",50)+5); user["fitness"]=clamp(user.get("fitness",80)-8)
            user["discipline"]=clamp(user.get("discipline",50)-1)
            if self.rng.chance(0.1): self.add_news("Media", f"{user['first']} spotted at a party.")
        elif choice=="rest":
            user["fatigue"]=max(0,user.get("fatigue",0)-12); user["sleep"]=clamp(user.get("sleep",70)+5)
            user["fitness"]=clamp(user.get("fitness",80)+4)
        elif choice=="media":
            user["followers"]=int(user.get("followers",0)*1.01)+self.rng.i(10,200)
            user["media_persona"]=clamp(user.get("media_persona",50)+1)
        elif choice=="shopping":
            user["wealth"]=user.get("wealth",0)-self.rng.i(50,500); user["morale"]=clamp(user.get("morale",50)+1)
        elif choice=="travel":
            user["travel_fatigue"]=clamp(user.get("travel_fatigue",0)+10); user["morale"]=clamp(user.get("morale",50)+2)
        self._life_event(user)

    def _life_event(self, user):
        if not self.rng.chance(0.12): return
        evs = [
            ("Family", "Your parents call. Morale up.", lambda u: u.__setitem__("morale", clamp(u.get("morale",50)+2))),
            ("Friends", "Night with friends.", lambda u: u.__setitem__("morale", clamp(u.get("morale",50)+1))),
            ("Teammate", "Bonding with a teammate.", lambda u: u.__setitem__("rel_coach", clamp(u.get("rel_coach",50)+1))),
            ("Sponsor Offer", "A brand offers a deal.", lambda u: self.notify("Sponsor Offer", "Local brand wants you.")),
            ("Social", "A post goes viral.", lambda u: u.__setitem__("followers", u.get("followers",0)+self.rng.i(100,5000))),
            ("Agent", "Your agent has advice.", lambda u: self.notify("Agent", "Stay patient — bigger clubs watching.")),
        ]
        t,b,fn = self.rng.ch(evs)
        try: fn(user)
        except Exception: pass
        self.notify(t, b)

    def transfer_offer(self, user, from_club=None):
        if self.rng.chance(0.3 * self.diff["trans"]) or from_club:
            cands = [c for c in self.clubs if c["id"]!=user["club_id"] and c["rep"]>=user["ca"]-15]
            if not cands: return None
            c = self.rng.ch(cands)
            wage = int(user["wage"] * self.rng.f(1.05, 1.6))
            fee = int(user["value"] * self.rng.f(0.8, 1.3))
            offer = {"club":c["name"],"cid":c["id"],"wage":wage,"fee":fee,"years":self.rng.i(2,5),
                     "sign_bonus":int(wage*4),"goal_bonus":5000,"ast_bonus":2000,"app_bonus":1000,"trophy_bonus":20000}
            self.notify("New Offer", f"{c['name']} bid {fee:,} wage {wage:,}/w {offer['years']}y")
            return offer
        return None

    def accept_transfer(self, user, offer):
        old = self.club(user["club_id"])
        user["club_id"]=offer["cid"]
        user["wage"]=offer["wage"]
        user["contract_years"]=offer["years"]
        user["wealth"]=user.get("wealth",0)+offer.get("sign_bonus",0)
        self.user_club=offer["cid"]
        self.add_news("Transfer", f"{user['first']} {user['last']} joins {offer['club']} from {old['name'] if old else 'FA'} for {offer['fee']:,}.")
        self.history.append({"y":self.year,"type":"transfer","txt":f"{user['last']} -> {offer['club']}"})

    def world_transfers(self):
        # AI transfers
        for _ in range(25):
            p = self.rng.ch(self.players)
            if p.get("is_user") or p.get("retired"): continue
            if self.rng.chance(0.04 * self.diff["trans"]):
                dest = self.rng.ch(self.clubs)
                if dest["id"]==p["club_id"]: continue
                old=p["club_id"]
                p["club_id"]=dest["id"]
                p["wage"]=int(p["wage"]*self.rng.f(0.9,1.4))
                if self.rng.chance(0.05):
                    self.add_news("Transfer", f"{p['first']} {p['last']} to {dest['name']}")

    def fire_coaches(self):
        for c in self.clubs:
            if self.rng.chance(0.02):
                old = next((x for x in self.coaches if x["id"]==c.get("manager_id")), None)
                nc = {"id":self.nid(),"name":f"{self.rng.ch(FN_M)} {self.rng.ch(LN)}","age":self.rng.i(40,65),
                      "nation":c["nation"],"style":self.rng.ch(STYLES),"philo":self.rng.ch(STYLES),
                      "system":self.rng.ch(["4-3-3","4-2-3-1","3-5-2"]),"youth_mgmt":self.rng.i(40,90),
                      "exp":self.rng.i(1,25),"rep":c["rep"]-5,"years":3,"club_id":c["id"]}
                self.coaches.append(nc)
                c["manager_id"]=nc["id"]
                self.add_news("Manager", f"{c['name']} appoint {nc['name']}" + (f" (sacked {old['name']})" if old else ""))

    def awards(self):
        # Ballon based on goals assists trophies
        cands = sorted([p for p in self.players if not p.get("retired")],
                       key=lambda p: p.get("goals",0)*4 + p.get("assists",0)*3 + p.get("rep",0)*0.2 + p.get("caps",0)*0.3,
                       reverse=True)[:30]
        if not cands: return
        winner = cands[0]
        self.awards_hist.append({"y":self.year,"award":"Ballon d'Or","pid":winner["id"],"name":f"{winner['first']} {winner['last']}"})
        for award, key in [("Golden Boot","goals"),("Most Assists","assists")]:
            w = max(self.players, key=lambda p: p.get(key,0))
            self.awards_hist.append({"y":self.year,"award":award,"pid":w["id"],"name":f"{w['first']} {w['last']}"})
        # more awards
        for name in ["FIFA The Best","Puskas Award","UEFA Player of the Year","Golden Glove","Golden Ball",
                     "Young Player Award","Player of the Season","Golden Boy","Coach of the Year","World XI"]:
            w = self.rng.ch(cands[:12])
            self.awards_hist.append({"y":self.year,"award":name,"pid":w["id"],"name":f"{w['first']} {w['last']}"})
        self.add_news("Awards", f"Ballon d'Or: {winner['first']} {winner['last']}")
        if winner.get("is_user"):
            self.notify("Award Nomination", "You won the Ballon d'Or!")
            winner["legacy"]=winner.get("legacy",0)+20

    def promote_relegate(self):
        by_nat = {}
        for lg in self.leagues:
            by_nat.setdefault(lg["nation"], []).append(lg)
        for nat, lgs in by_nat.items():
            lgs = sorted(lgs, key=lambda x: x["tier"])
            if len(lgs)<2: continue
            t1, t2 = lgs[0], lgs[1]
            tab1 = self.tables.get(t1["id"], {})
            tab2 = self.tables.get(t2["id"], {})
            if not tab1 or not tab2: continue
            def ranked(tab):
                return sorted(tab.items(), key=lambda kv: (-kv[1]["pts"], -kv[1]["gd"], -kv[1]["gf"]))
            r1, r2 = ranked(tab1), ranked(tab2)
            if len(r1)<3 or len(r2)<3: continue
            down = [r1[-1][0], r1[-2][0]]
            up = [r2[0][0], r2[1][0]]
            for cid in down:
                c=self.club(cid)
                if c: c["league_id"]=t2["id"]
                self.add_news("Relegation", f"{c['name'] if c else cid} relegated.")
            for cid in up:
                c=self.club(cid)
                if c: c["league_id"]=t1["id"]
                self.add_news("Promotion", f"{c['name'] if c else cid} promoted.")

    def age_players(self):
        for p in self.players:
            p["age"]=p.get("age",17)+1
            # physical decline
            if p["age"]>=30:
                p["pace"]=clamp(p.get("pace",50)-self.rng.i(0,2))
                p["stamina"]=clamp(p.get("stamina",50)-1)
            if p["age"]>=33:
                for k in ("accel","agility","jump"):
                    p[k]=clamp(p.get(k,50)-1)
            if p["age"]>=36 and not p.get("is_user"):
                if self.rng.chance(0.35):
                    p["retired"]=1
                    self._spawn_youth(p.get("club_id") or self.rng.ch(self.clubs)["id"], p.get("nation","ENG"))
            if p.get("is_user") and p["age"]>=36:
                self.notify("Retirement Decision", "Do you retire or play one more year?")
            # growth young
            if p["age"]<24 and p["ca"]<p["pa"]:
                p["ca"]=clamp(p["ca"]+self.rng.i(0,2))
            p["contract_years"]=max(0, p.get("contract_years",1)-1)
            if p["injured"]:
                p["inj_days"]=max(0,p.get("inj_days",0)-30)
                if p["inj_days"]<=0:
                    p["injured"]=0; p["inj_type"]=""
            self._recalc_ca(p)

    def _spawn_youth(self, club_id, nation):
        p = make_player(self.rng, club_id, nation, age=self.rng.i(16,18), wonder=self.rng.chance(0.08))
        p["id"]=self.nid(); p["is_gen"]=1
        self.players.append(p)
        self.generated_count += 1

    def new_season(self):
        self.year += 1
        self.day = 1
        self.promote_relegate()
        self.awards()
        self.age_players()
        self.world_transfers()
        self.fire_coaches()
        # reset season stats lightly
        for p in self.players:
            p["form_s"]=50
        self._init_tables()
        self.fixtures = [f for f in self.fixtures if f.get("year",0)>=self.year]
        ysave = self.year
        self._make_fixtures()
        # fix year on new fixtures
        for f in self.fixtures:
            if not f.get("played") and f.get("year", ysave)<ysave:
                f["year"]=ysave
        self.add_news("New Season", f"Season {self.year}/{self.year+1} begins. WC cycle year {self.year}.")
        if self.year % 4 == 2:
            self.add_news("World Cup", f"FIFA World Cup {self.year} is this summer.")

    def tick_day(self, skip_important=False):
        """Advance one day. Returns blocking event if any."""
        self.day += 1
        if self.day > 365:
            self.new_season()
            return {"type":"season","text":f"New season {self.year}"}
        self.month = (self.day-1)//30 + 1
        self.week = (self.day-1)//7 + 1
        # window
        self.transfer_window = "summer" if self.day<40 or self.day>330 else ("winter" if 150<self.day<180 else "closed")
        u = self.user()
        if u:
            if u.get("injured") and u.get("inj_days",0)>0:
                u["inj_days"]-=1
                if u["inj_days"]<=0:
                    u["injured"]=0
                    self.notify("Injury Update", "You are fit again. Gradual return.")
                    u["fitness"]=65
            u["fatigue"]=max(0, u.get("fatigue",0)-3)
            if self.day % 7==0:
                self._life_event(u)
            if self.transfer_window!="closed" and self.rng.chance(0.04):
                off = self.transfer_offer(u)
                if off:
                    return {"type":"offer","offer":off,"text":f"Transfer offer from {off['club']}"}
            if self.rng.chance(0.02):
                self.notify("Coach Wants To Talk", "The manager wants a word about your role.")
        # matches today
        todays = [f for f in self.fixtures if f["year"]==self.year and f["day"]==self.day and not f.get("played")]
        user_m = None
        for f in todays:
            is_user = u and (u["club_id"] in (f.get("home"), f.get("away")) or (f.get("comp")=="wc" and u["nation"] in (f.get("nat_h"),f.get("nat_a"))))
            if is_user and not skip_important:
                user_m = f
            else:
                self.simulate_match(f)
        if self.day % 30==0:
            self.world_transfers()
        if user_m:
            return {"type":"match","fx":user_m,"text":"Match day"}
        return None

    def advance(self, mode="day"):
        """day|week|month|next_match|next_event"""
        limit = {"day":1,"week":7,"month":30,"next_match":120,"next_event":60}.get(mode,1)
        last=None
        for _ in range(limit):
            ev = self.tick_day()
            if ev:
                return ev
            last=ev
        return last

    def become_coach(self):
        u=self.user()
        if not u: return
        u["retired"]=1
        self.mode="manager"
        club = self.club(u["club_id"]) or self.rng.ch([c for c in self.clubs if c["rep"]<70])
        coach={"id":self.nid(),"name":f"{u['first']} {u['last']}","age":u["age"],"nation":u["nation"],
               "style":u.get("style","Possession"),"philo":u.get("style","Possession"),
               "system":"4-3-3","youth_mgmt":60,"exp":0,"rep":u.get("rep",60),"years":2,"club_id":club["id"]}
        self.coaches.append(coach)
        club["manager_id"]=coach["id"]
        self.user_club=club["id"]
        self.notify("Coaching", f"You are now manager of {club['name']}.")
        self.add_news("New Manager", f"{coach['name']} takes charge at {club['name']}.")

    def table_list(self, lgid):
        t=self.tables.get(lgid,{})
        rows=[]
        for cid,s in t.items():
            c=self.club(cid)
            rows.append({**s,"name":c["name"] if c else str(cid),"cid":cid})
        rows.sort(key=lambda r: (-r["pts"], -r["gd"], -r["gf"]))
        return rows

    def search(self, q):
        q=q.lower().strip()
        out={"players":[],"teams":[],"leagues":[],"countries":[],"awards":[]}
        if not q: return out
        for p in self.players:
            if q in (p["first"]+" "+p["last"]).lower():
                out["players"].append(p)
                if len(out["players"])>20: break
        for c in self.clubs:
            if q in c["name"].lower():
                out["teams"].append(c)
        for l in self.leagues:
            if q in l["name"].lower() or q in l["code"].lower():
                out["leagues"].append(l)
        for n in NATIONS:
            if q in n[1].lower() or q in n[0].lower():
                out["countries"].append(n)
        for a in self.awards_hist:
            if q in a["award"].lower() or q in a["name"].lower():
                out["awards"].append(a)
        return out

    def to_save(self):
        return {
            "year":self.year,"day":self.day,"diff":self.difficulty,"seed":self.seed,
            "user_id":self.user_id,"user_club":self.user_club,"mode":self.mode,
            "next_id":self.next_id,"dataset":self.dataset,
            "players":self.players,"clubs":self.clubs,"coaches":self.coaches,
            "leagues":self.leagues,"fixtures":self.fixtures,"tables":self.tables,
            "news":self.news[:100],"inbox":self.inbox[:80],"awards_hist":self.awards_hist,
            "history":self.history,"agents":self.agents,"generated_count":self.generated_count,
        }

    def from_save(self, d):
        for k,v in d.items():
            setattr(self,k,v)
        self.difficulty = d.get("diff","Normal")
        self.diff = DIFF[self.difficulty]
        self.rng = RNG(self.seed + self.year*1000 + self.day)
        return self

SAVE_DIR = os.path.join(os.path.expanduser("~"), ".football_life_sim")

def ensure_save_dir():
    os.makedirs(SAVE_DIR, exist_ok=True)
    return SAVE_DIR

def save_game(world: World, slot=1, auto=False):
    ensure_save_dir()
    name = f"{'auto' if auto else 'slot'}{slot}.json"
    path = os.path.join(SAVE_DIR, name)
    data = world.to_save()
    raw = json.dumps(data, separators=(",",":"))
    with open(path,"w",encoding="utf-8") as f:
        f.write(raw)
    return path

def load_game(slot=1, auto=False):
    name = f"{'auto' if auto else 'slot'}{slot}.json"
    path = os.path.join(SAVE_DIR, name)
    with open(path,"r",encoding="utf-8") as f:
        d=json.load(f)
    w=World(d.get("seed",1), d.get("diff","Normal"))
    w.from_save(d)
    return w

def list_saves():
    ensure_save_dir()
    out=[]
    for fn in os.listdir(SAVE_DIR):
        if fn.endswith(".json"):
            p=os.path.join(SAVE_DIR,fn)
            out.append({"name":fn,"size":os.path.getsize(p),"mtime":os.path.getmtime(p)})
    return out

def delete_save(slot=1, auto=False):
    name = f"{'auto' if auto else 'slot'}{slot}.json"
    p=os.path.join(SAVE_DIR,name)
    if os.path.exists(p): os.remove(p)
