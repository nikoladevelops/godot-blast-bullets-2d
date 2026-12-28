// LaserBodyLook2D's inspector, one row per property in inspector order (rows:
// core/property_table_declarations2d.inc). Every row's field is
// LaserBodySettings2D's of the same name.

ROW_GROUP("Colors")
ROW_COLOR(edge_color)
ROW_COLOR(color)
ROW_COLOR(core_color)
ROW_OWN(PropertyInfo(Variant::OBJECT, "gradient", PROPERTY_HINT_RESOURCE_TYPE, "Gradient"), gradient)
ROW_REAL(brightness, "0,8,0.01,or_greater", v >= 0.0, "must be a finite number >= 0")
ROW_ENUM(blend, Blend, BLEND_MIX, "Add:0,Mix:1", false)
ROW_REAL(hue_along_degrees, "-90,90,0.1,or_less,or_greater,suffix:deg", true, "must be a finite number")
ROW_REAL(hue_cycle_degrees, "-720,720,1,or_less,or_greater,suffix:deg/s", true, "must be a finite number")

ROW_GROUP("Shape")
ROW_REAL(width_scale, "0.1,8,0.01,or_greater", v >= 0.0, "must be a finite number >= 0")
ROW_REAL(core_size, "0,1,0.01", v >= 0.0 && v <= 1.0, "must be between 0 and 1")
ROW_REAL(softness, "0.1,6,0.01,or_greater", v >= 0.01, "must be a finite number >= 0.01")
ROW_REAL(wobble, "0,1,0.01,or_greater", v >= 0.0, "must be a finite number >= 0")
ROW_REAL(muzzle_width, "0,4,0.01,or_greater", v >= 0.0, "must be a finite number >= 0")
ROW_REAL(tip_width, "0,4,0.01,or_greater", v >= 0.0, "must be a finite number >= 0")
ROW_BOOL(round_ends, false)
ROW_REAL(muzzle_flare, "0,6,0.01,or_greater", v >= 0.0, "must be a finite number >= 0")
ROW_REAL(tip_flare, "0,6,0.01,or_greater", v >= 0.0, "must be a finite number >= 0")

ROW_GROUP("Pattern")
ROW_ENUM(pattern, Pattern, PATTERN_CLOUD, "Plain:0,Flames:1,Plasma:2,Liquid:3,Crystal:4,Rings:5,Helix:6,Bubbles:7,Dashes:8,Cloud:9", true)
ROW_REAL(pattern_strength, "0,1,0.01", v >= 0.0 && v <= 1.0, "must be between 0 and 1")
ROW_REAL(pattern_length, "0.25,32,0.01,or_greater", v >= 0.01, "must be a finite number >= 0.01")
ROW_REAL(pattern_speed, "-40,40,0.1,or_less,or_greater", true, "must be a finite number")
ROW_REAL(pulse_rate, "0,30,0.1,or_greater,suffix:/s", v >= 0.0, "must be a finite number >= 0")
ROW_REAL(pulse_strength, "0,1,0.01", v >= 0.0 && v <= 1.0, "must be between 0 and 1")
