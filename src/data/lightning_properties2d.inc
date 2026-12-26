// LaserLightning2D's inspector, one row per property in inspector order (rows:
// core/property_table_declarations2d.inc). Every row's field is
// LightningSettings2D's of the same name.

ROW_GROUP("Colors")
ROW_OWN(PropertyInfo(Variant::COLOR, "color"), color)
ROW_OWN(PropertyInfo(Variant::COLOR, "core_color"), core_color)
ROW_REAL(brightness, "0,4,0.01,or_greater", v >= 0.0, "must be a finite number >= 0")
ROW_ENUM(blend, Blend, BLEND_MIX, "Add:0,Mix:1", false)

ROW_GROUP("Texture")
ROW_ENUM(texture_style, TextureStyle, TEXTURE_FRAYED, "Glow:0,Sharp:1,Plasma:2,Filaments:3,Pulses:4,Frayed:5", false)
ROW_OWN(PropertyInfo(Variant::OBJECT, "custom_texture", PROPERTY_HINT_RESOURCE_TYPE, "Texture2D"), custom_texture)
ROW_REAL(texture_length, "8,1000,1,or_greater,suffix:px", v >= 1.0, "must be a finite number >= 1")
ROW_REAL(texture_scroll_speed, "-2000,2000,1,or_less,or_greater,suffix:px/s", true, "must be a finite number")
ROW_OWN(PropertyInfo(Variant::OBJECT, "material", PROPERTY_HINT_RESOURCE_TYPE, "CanvasItemMaterial,ShaderMaterial"), material)

ROW_GROUP("Arc")
ROW_REAL(jaggedness, "0,100,0.5,or_greater,suffix:px", v >= 0.0, "must be a finite number >= 0")
ROW_REAL(bend_length, "4,200,0.5,or_greater,suffix:px", v >= 1.0, "must be a finite number >= 1")
ROW_REAL(sway, "0,200,0.5,or_greater,suffix:px", v >= 0.0, "must be a finite number >= 0")
ROW_REAL(sway_length, "10,1000,1,or_greater,suffix:px", v >= 1.0, "must be a finite number >= 1")
ROW_INT(strands, "1,16,1", v >= 1 && v <= 16, "must be between 1 and 16")
ROW_REAL(arc_width_scale, "0,8,0.01,or_greater", v >= 0.0, "must be a finite number >= 0")
ROW_REAL(core_width_scale, "0,4,0.01,or_greater", v >= 0.0, "must be a finite number >= 0")
ROW_REAL(halo_width_scale, "0,20,0.01,or_greater", v >= 0.0, "must be a finite number >= 0")
ROW_REAL(halo_strength, "0,2,0.01,or_greater", v >= 0.0, "must be a finite number >= 0")
ROW_REAL(flare_scale, "0,20,0.01,or_greater", v >= 0.0, "must be a finite number >= 0")
ROW_BOOL(keep_body, false)

ROW_GROUP("Forks")
ROW_REAL(fork_chance, "0,1,0.01", v >= 0.0 && v <= 1.0, "must be between 0 and 1")
ROW_REAL(fork_length, "0,500,1,or_greater,suffix:px", v >= 0.0, "must be a finite number >= 0")
ROW_REAL(fork_angle_degrees, "0,90,0.5,suffix:deg", v >= 0.0 && v <= 90.0, "must be between 0 and 90")
ROW_REAL(fork_width_scale, "0,1,0.01,or_greater", v >= 0.0, "must be a finite number >= 0")

ROW_GROUP("Flicker")
ROW_REAL(flicker_rate, "0,60,0.1,or_greater,suffix:/s", v >= 0.0, "must be a finite number >= 0 (0 = the arc stands still)")
ROW_REAL(flicker_dimming, "0,1,0.01", v >= 0.0 && v <= 1.0, "must be between 0 and 1")
ROW_BOOL(flowing, false)
