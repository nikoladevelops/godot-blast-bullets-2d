// BulletExplosion2D's inspector (rows: core/property_table_declarations2d.inc).

ROW_REAL(radius, "1,1000,1,or_greater,suffix:px", v > 0.0, "must be a finite number > 0")
ROW_OWN(PropertyInfo(Variant::ARRAY, "bursts", PROPERTY_HINT_ARRAY_TYPE, vformat("%d/%d:LookBurst2D", (int64_t)Variant::OBJECT, (int64_t)PROPERTY_HINT_RESOURCE_TYPE)), bursts)
ROW_BOOL(recolor, true)
ROW_COLOR(color)
ROW_BOOL(random_rotation, false)
ROW_INT(z_index, "-4096,4096,1", v >= RenderingServer::CANVAS_ITEM_Z_MIN && v <= RenderingServer::CANVAS_ITEM_Z_MAX, "must be between -4096 and 4096")

ROW_GROUP("Damage")
ROW_REAL(damage, "0,100,0.1,or_greater", v >= 0.0, "must be a finite number >= 0")
ROW_REAL(damage_radius, "0,1000,1,or_greater,suffix:px", v >= 0.0, "must be a finite number >= 0 (0 = the radius)")
ROW_REAL(damage_falloff, "0,1,0.01", v >= 0.0 && v <= 1.0, "must be between 0 (the same everywhere) and 1 (nothing at the edge)")
ROW_REAL(damage_delay_sec, "0,3,0.01,or_greater,suffix:s", v >= 0.0, "must be a finite number >= 0")
ROW_OWN(PropertyInfo(Variant::INT, "collision_mask", PROPERTY_HINT_LAYERS_2D_PHYSICS), collision_mask)
ROW_OWN(PropertyInfo(Variant::ARRAY, "statuses", PROPERTY_HINT_ARRAY_TYPE, vformat("%d/%d:BulletStatus2D", (int64_t)Variant::OBJECT, (int64_t)PROPERTY_HINT_RESOURCE_TYPE)), statuses)

ROW_GROUP("Bullets")
ROW_ENUM(bullet_response, BulletResponse, BULLETS_GET_STATUSES, "Nothing:0,Clear:1,Push Away:2,Give Statuses:3", true)
ROW_OWN(PropertyInfo(Variant::INT, "bullet_mask", PROPERTY_HINT_LAYERS_2D_PHYSICS), bullet_mask)
ROW_REAL(push_speed, "0,2000,1,or_greater,suffix:px/s", v >= 0.0, "must be a finite number >= 0")
ROW_OWN(PropertyInfo(Variant::OBJECT, "fragments", PROPERTY_HINT_RESOURCE_TYPE, "BulletVolleyData2D"), fragments)
ROW_INT(fragment_count, "1,64,1,or_greater", v >= 1, "must be at least 1")

ROW_GROUP("Feel")
ROW_OWN(PropertyInfo(Variant::OBJECT, "sound", PROPERTY_HINT_RESOURCE_TYPE, "BulletSoundData2D"), sound)
ROW_REAL(shake_px, "0,40,0.1,or_greater,suffix:px", v >= 0.0, "must be a finite number >= 0")
ROW_REAL(shake_sec, "0,2,0.01,or_greater,suffix:s", v >= 0.0, "must be a finite number >= 0")
ROW_REAL(hit_stop_sec, "0,0.5,0.005,or_greater,suffix:s", v >= 0.0, "must be a finite number >= 0")
