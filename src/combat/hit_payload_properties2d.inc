// The Combat group of BulletVolleyData2D and LaserData2D (rows:
// core/property_table_declarations2d.inc). HIT_TRIGGER_HINT: their own events.

ROW_GROUP("Combat")
ROW_REAL(damage, "0,100,0.1,or_greater", v >= 0.0, "must be finite and >= 0")
ROW_OWN(PropertyInfo(Variant::ARRAY, "hit_statuses", PROPERTY_HINT_ARRAY_TYPE, "BulletStatus2D"), hit_statuses)
ROW_OWN(PropertyInfo(Variant::OBJECT, "explosion", PROPERTY_HINT_RESOURCE_TYPE, "BulletExplosion2D"), explosion)
ROW_OWN(PropertyInfo(Variant::INT, "explosion_triggers", PROPERTY_HINT_FLAGS, HIT_TRIGGER_HINT), explosion_triggers)
