// BulletHurtbox2D's inspector (rows: core/property_table_declarations2d.inc).

ROW_GROUP("Health")
ROW_REAL(time_scale, "0,4,0.01,or_greater", v >= 0.0, "must be a finite number >= 0")
ROW_REAL(max_health, "1,1000,1,or_greater", v > 0.0, "must be a finite number > 0")
ROW_REAL(damage_taken_scale, "0,5,0.01,or_greater,suffix:x", v >= 0.0, "must be a finite number >= 0 (0 = nothing hurts it)")
ROW_REAL(invulnerable_sec, "0,5,0.01,or_greater,suffix:s", v >= 0.0, "must be a finite number >= 0")
ROW_REAL(regeneration_per_sec, "0,100,0.1,or_greater,suffix:/s", v >= 0.0, "must be a finite number >= 0")
ROW_REAL(regeneration_delay_sec, "0,30,0.1,or_greater,suffix:s", v >= 0.0, "must be a finite number >= 0")
ROW_REAL(hit_radius, "0,200,0.5,or_greater,suffix:px", v >= 0.0, "must be a finite number >= 0 (0 = only its CollisionShape2D children)")
ROW_OWN(PropertyInfo(Variant::NODE_PATH, "body_path", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "CanvasItem"), body_path)
ROW_COLOR(flash_color)
ROW_REAL(flash_sec, "0,1,0.01,or_greater,suffix:s", v >= 0.0, "must be a finite number >= 0 (0 = no flash)")

ROW_GROUP("Touch")
ROW_REAL(touch_damage, "0,100,0.1,or_greater", v >= 0.0, "must be a finite number >= 0 (0 = it hurts nobody)")
ROW_REAL(touch_interval_sec, "0.05,5,0.05,or_greater,suffix:s", v >= 0.01, "must be a finite number >= 0.01")
ROW_OWN(PropertyInfo(Variant::ARRAY, "touch_statuses", PROPERTY_HINT_ARRAY_TYPE, vformat("%d/%d:BulletStatus2D", (int64_t)Variant::OBJECT, (int64_t)PROPERTY_HINT_RESOURCE_TYPE)), touch_statuses)

ROW_GROUP("Statuses")
ROW_OWN(PropertyInfo(Variant::ARRAY, "start_statuses", PROPERTY_HINT_ARRAY_TYPE, vformat("%d/%d:BulletStatus2D", (int64_t)Variant::OBJECT, (int64_t)PROPERTY_HINT_RESOURCE_TYPE)), start_statuses)
ROW_OWN(PropertyInfo(Variant::PACKED_STRING_ARRAY, "immune_to"), immune_to)

ROW_GROUP("Death")
ROW_ENUM(on_death, OnDeath, DEATH_HIDE_BODY, "Nothing:0,Free the Body:1,Hide the Body:2", false)
ROW_OWN(PropertyInfo(Variant::OBJECT, "death_explosion", PROPERTY_HINT_RESOURCE_TYPE, "BulletExplosion2D"), death_explosion)

ROW_GROUP("Health Bar")
ROW_BOOL(health_bar_enabled, true)
ROW_BOOL(health_bar_when_full, false)
ROW_COLOR(health_bar_color)
ROW_COLOR(health_bar_back_color)
ROW_OWN(PropertyInfo(Variant::VECTOR2, "health_bar_size", PROPERTY_HINT_NONE, "suffix:px"), health_bar_size)
ROW_OWN(PropertyInfo(Variant::VECTOR2, "health_bar_offset", PROPERTY_HINT_NONE, "suffix:px"), health_bar_offset)
