// BulletLook2D's inspector (rows: core/property_table_declarations2d.inc).

ROW_OWN(PropertyInfo(Variant::ARRAY, "layers", PROPERTY_HINT_ARRAY_TYPE, vformat("%d/%d:LookLayer2D", (int64_t)Variant::OBJECT, (int64_t)PROPERTY_HINT_RESOURCE_TYPE)), layers)
ROW_OWN(PropertyInfo(Variant::ARRAY, "bursts", PROPERTY_HINT_ARRAY_TYPE, vformat("%d/%d:LookBurst2D", (int64_t)Variant::OBJECT, (int64_t)PROPERTY_HINT_RESOURCE_TYPE)), bursts)
ROW_BOOL(afterglow, false)
ROW_REAL(size, "0,8,0.01,or_greater,suffix:x", v >= 0.0, "must be a finite number >= 0")

ROW_GROUP("Colors")
ROW_BOOL(recolor, true)
ROW_COLOR(color)
ROW_OWN(PropertyInfo(Variant::OBJECT, "gradient", PROPERTY_HINT_RESOURCE_TYPE, "Gradient"), gradient)
ROW_ENUM(gradient_mode, GradientMode, GRADIENT_OVER_TIME, "In Each Picture:0,Front To Back:1,Side To Side:2,Over Time:3", true)
ROW_REAL(gradient_length, "0.1,20,0.01,or_greater,suffix:x", v > 0.0, "must be a finite number > 0")
ROW_REAL(gradient_speed, "0,8,0.01,or_greater,suffix:/s", v >= 0.0, "must be a finite number >= 0")
ROW_REAL(gradient_random, "0,1,0.01", v >= 0.0 && v <= 1.0, "must be between 0 and 1")
ROW_REAL(hue_shift_degrees, "-360,360,1,or_less,or_greater,suffix:deg", true, "must be a finite number")
ROW_REAL(hue_random_degrees, "0,360,1,suffix:deg", v >= 0.0 && v <= 360.0, "must be between 0 and 360")
ROW_REAL(hue_cycle_degrees, "-720,720,1,or_less,or_greater,suffix:deg/s", true, "must be a finite number")
ROW_REAL(saturation, "0,2,0.01,or_greater", v >= 0.0, "must be a finite number >= 0 (0 = gray)")
ROW_REAL(brightness, "0,8,0.01,or_greater", v >= 0.0, "must be a finite number >= 0")

ROW_GROUP("Shader")
ROW_OWN(PropertyInfo(Variant::OBJECT, "shader", PROPERTY_HINT_RESOURCE_TYPE, "ShaderInclude"), shader)
ROW_OWN(PropertyInfo(Variant::DICTIONARY, "shader_parameters"), shader_parameters)
