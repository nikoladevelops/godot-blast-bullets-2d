"""Regenerates every image of the test project (shared/art). Sounds and music:
make_sounds.py, make_music.py.

    python3 test_project/shared/art_src/make_all.py
"""
import make_backgrounds
import make_bullets
import make_effects
import make_ships
import make_units

if __name__ == "__main__":
    for module in (make_bullets, make_ships, make_units, make_effects, make_backgrounds):
        module.main()
