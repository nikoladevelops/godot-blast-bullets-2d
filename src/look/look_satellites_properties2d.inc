// LookSatellites2D's inspector (rows: core/property_table_declarations2d.inc).

ROW_INT(count, "1,64,1", v >= 1 && v <= 64, "must be between 1 and 64")

ROW_GROUP("Picture")
ROW_ENUM(picture, Picture, LAST_PICTURE, LOOK_PICTURE_HINT, true)
ROW_OWN(PropertyInfo(Variant::OBJECT, "texture", PROPERTY_HINT_RESOURCE_TYPE, "Texture2D"), texture)
ROW_REAL(size, "0,8,0.01,or_greater,suffix:x", v >= 0.0, "must be a finite number >= 0")
ROW_REAL(size_random, "0,1,0.01", v >= 0.0 && v <= 1.0, "must be between 0 and 1")
ROW_REAL(stretch, "0.1,8,0.01,or_greater,suffix:x", v > 0.0, "must be a finite number > 0")
ROW_ENUM(facing, Facing, FACING_ALONG_ORBIT, "Random:0,Flight:1,Outward:2,Along Orbit:3", false)
ROW_REAL(spin_degrees, "-1440,1440,0.1,or_less,or_greater,suffix:deg/s", true, "must be a finite number")
ROW_REAL(animation_speed, "0,8,0.01,or_greater,suffix:/s", v >= 0.0, "must be a finite number >= 0")

ROW_GROUP("Orbit")
ROW_REAL(radius, "0,8,0.01,or_greater,suffix:x", v >= 0.0, "must be a finite number >= 0")
ROW_REAL(radius_random, "0,1,0.01", v >= 0.0 && v <= 1.0, "must be between 0 and 1")
ROW_REAL(orbit_degrees, "-1440,1440,0.1,or_less,or_greater,suffix:deg/s", true, "must be a finite number")
ROW_REAL(tilt_degrees, "0,90,0.1,suffix:deg", v >= 0.0 && v <= 90.0, "must be between 0 (a circle) and 90 (a line)")
ROW_REAL(breathing, "0,1,0.01", v >= 0.0 && v <= 1.0, "must be between 0 and 1")
ROW_REAL(breathing_speed, "0,20,0.01,or_greater,suffix:/s", v >= 0.0, "must be a finite number >= 0")
