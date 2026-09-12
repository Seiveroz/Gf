#!/usr/bin/env python3
import os, sys, argparse
# allow running from source
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

def main():
    p = argparse.ArgumentParser(description="Football Life Simulator")
    p.add_argument("--test", action="store_true")
    p.add_argument("--headless-seasons", type=int, default=0)
    args = p.parse_args()
    if args.test or args.headless_seasons:
        from fls.tests import run_all
        run_all(seasons=args.headless_seasons or 2)
        return
    os.environ.setdefault("SDL_VIDEO_X11_NET_WM_BYPASS_COMPOSITOR", "0")
    from fls.ui import GameApp
    GameApp().run()

if __name__ == "__main__":
    main()
