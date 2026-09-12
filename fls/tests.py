"""Mandatory simulation tests."""
from .engine import *

def run_all(seasons=2):
    print("TEST generate")
    w = World(seed=7, difficulty="Realistic")
    w.generate()
    assert len(w.clubs)>50, len(w.clubs)
    assert len(w.players)>500, len(w.players)
    print(f"  clubs={len(w.clubs)} players={len(w.players)} fixtures={len(w.fixtures)}")

    print("TEST create player / career")
    u = w.create_user({"first":"Test","last":"Player","nation":"ENG","pos":"ST","age":17,"ca":60,"pa":88,"number":9})
    assert u["is_user"]==1
    print("TEST training")
    msg = w.train(u, "shooting", 70)
    print(" ", msg)
    print("TEST daily life")
    w.daily_life(u, "rest")
    print("TEST injury")
    w._injure(u)
    assert u["injured"]==1
    u["injured"]=0; u["inj_days"]=0; u["fitness"]=90

    print("TEST match interactive")
    mom = w.interactive_moment(u, 63)
    assert len(mom["options"])>=4
    res = w.resolve_choice(u, mom["options"][0], mom["options"][0]["success"])
    print(" ", res)

    print("TEST simulate league matches")
    n=0
    for f in w.fixtures:
        if f.get("comp")=="league" and not f.get("played"):
            w.simulate_match(f); n+=1
            if n>=40: break
    print(" ", n, "matches")

    print("TEST cup/ucl")
    for f in w.fixtures:
        if f.get("comp") in ("cup","ucl") and not f.get("played"):
            w.simulate_match(f)
            break

    print("TEST transfer")
    off = w.transfer_offer(u, True)
    if off:
        w.accept_transfer(u, off)
        print("  transferred to", off["club"])
    w.world_transfers()

    print("TEST advance days")
    for _ in range(20):
        w.tick_day(skip_important=True)

    print("TEST save/load")
    path = save_game(w, 9)
    w2 = load_game(9)
    assert w2.user()["last"]=="Player"
    delete_save(9)

    print("TEST seasons")
    for s in range(seasons):
        # fast-forward remaining fixtures this year
        for f in list(w.fixtures):
            if f["year"]==w.year and not f.get("played"):
                w.simulate_match(f)
        w.new_season()
        print(f"  season -> {w.year} players={len(w.players)} gen={w.generated_count} awards={len(w.awards_hist)}")
        assert w.tables
        # integrity
        assert all("id" in p for p in w.players)

    print("TEST world cup cycle year")
    # jump to wc year if needed
    while w.year % 4 != 2:
        w.new_season()
    wc = [f for f in w.fixtures if f.get("comp")=="wc"]
    print("  wc fixtures", len(wc), "year", w.year)
    for f in wc:
        if not f.get("played"):
            w.simulate_match(f)
    played = sum(1 for f in wc if f.get("played"))
    print("  wc played", played)

    print("TEST retirement / coach")
    u=w.user(); u["age"]=36
    w.become_coach()
    assert w.mode=="manager"
    w.new_season()
    print("  manager season ok", w.year)

    print("TEST generated players after aging")
    before=len(w.players)
    w.age_players()
    print("  players", before, "->", len(w.players), "generated", w.generated_count)

    print("TEST database-like integrity")
    ids=set()
    for p in w.players:
        assert p["id"] not in ids
        ids.add(p["id"])
        assert 1 <= p.get("ca",50) <= 99
    print("ALL TESTS PASSED")
    return True

if __name__=="__main__":
    run_all(3)
