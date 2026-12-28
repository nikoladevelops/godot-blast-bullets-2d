// LookBody2D's inspector (rows: core/property_table_declarations2d.inc).

ROW_ENUM(picture, Picture, LAST_PICTURE, look_picture_hint2d(), true)
ROW_OWN(PropertyInfo(Variant::OBJECT, "texture", PROPERTY_HINT_RESOURCE_TYPE, "Texture2D"), texture)
ROW_OWN(PropertyInfo(Variant::OBJECT, "mesh", PROPERTY_HINT_RESOURCE_TYPE, "Mesh"), mesh)
ROW_REAL(size, "0,8,0.01,or_greater,suffix:x", v >= 0.0, "must be a finite number >= 0")
ROW_REAL(stretch, "0.1,8,0.01,or_greater,suffix:x", v > 0.0, "must be a finite number > 0")
ROW_OWN(PropertyInfo(Variant::VECTOR2, "offset", PROPERTY_HINT_NONE, "suffix:x"), offset)
ROW_REAL(rotation_degrees, "-360,360,0.1,or_less,or_greater,suffix:deg", true, "must be a finite number")
ROW_BOOL(upright, false)
ROW_REAL(spin_degrees, "-1440,1440,0.1,or_less,or_greater,suffix:deg/s", true, "must be a finite number")
ROW_REAL(animation_speed, "0,8,0.01,or_greater,suffix:/s", v >= 0.0, "must be a finite number >= 0")
ROW_REAL(pulse, "0,1,0.01", v >= 0.0 && v <= 1.0, "must be between 0 and 1")
ROW_REAL(pulse_speed, "0,20,0.01,or_greater,suffix:/s", v >= 0.0, "must be a finite number >= 0")
