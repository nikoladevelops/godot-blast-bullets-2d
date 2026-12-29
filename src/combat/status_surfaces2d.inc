// BulletStatus2D.Surface, one row per picture a status paints over what it is
// on: STATUS_SURFACE(constant, id, name). The code of picture <id> is the
// function `st_surface_<id>` in combat/status_shader2d.cpp. Ids are serialized
// and have no gaps: append, never renumber.

STATUS_SURFACE(NONE, 0, "None")
STATUS_SURFACE(TINT, 1, "Tint")
STATUS_SURFACE(FIRE, 2, "Fire")
STATUS_SURFACE(ICE, 3, "Ice")
STATUS_SURFACE(POISON, 4, "Poison")
STATUS_SURFACE(LIGHTNING, 5, "Lightning")
STATUS_SURFACE(LAVA, 6, "Lava")
STATUS_SURFACE(STONE, 7, "Stone")
STATUS_SURFACE(WATER, 8, "Water")
STATUS_SURFACE(ACID, 9, "Acid")
STATUS_SURFACE(DARK, 10, "Dark")
STATUS_SURFACE(HOLY, 11, "Holy")
STATUS_SURFACE(BLOOD, 12, "Blood")
STATUS_SURFACE(RAGE, 13, "Rage")
STATUS_SURFACE(GHOST, 14, "Ghost")
STATUS_SURFACE(GLITCH, 15, "Glitch")
STATUS_SURFACE(SLIME, 16, "Slime")
STATUS_SURFACE(DISSOLVE, 17, "Dissolve")
STATUS_SURFACE(SAND, 18, "Sand")
STATUS_SURFACE(SHIELD, 19, "Shield")
STATUS_SURFACE(OWN_SHADER, 20, "Own Shader")
