// BulletTurret2D's inspector, one row per property in inspector order (rows:
// core/property_table_declarations2d.inc). Every row's field is
// TurretSettings2D's of the same name.

ROW_GROUP("Turret")
ROW_BOOL(enabled, true)

#include "targets/target_properties2d.inc"
ROW_GROUP("Turning")
ROW_REAL(turn_speed_degrees, "0,1440,1,or_greater,suffix:deg/s", v >= 0.0, "must be a finite number >= 0 (0 = at once)")
ROW_REAL(arc_degrees, "0,360,1,suffix:deg", v >= 0.0 && v <= 360.0, "must be between 0 and 360 (360 = all around)")
ROW_BOOL(lead_target, true)
ROW_REAL(lead_speed, "0,3000,1,or_greater,suffix:px/s", v >= 0.0, "must be a finite number >= 0 (0 = as fast as the first gun shoots)")
ROW_BOOL(return_to_rest, false)

ROW_GROUP("Guns")
ROW_BOOL(guns_need_target, true)
ROW_REAL(fire_angle_degrees, "0,180,0.5,suffix:deg", v >= 0.0 && v <= 180.0, "must be between 0 and 180")
