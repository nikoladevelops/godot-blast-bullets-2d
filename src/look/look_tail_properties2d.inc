// LookTail2D's inspector (rows: core/property_table_declarations2d.inc).

ROW_REAL(length, "0,20,0.05,or_greater,suffix:x", v >= 0.0, "must be a finite number >= 0")
ROW_REAL(width, "0,4,0.01,or_greater,suffix:x", v >= 0.0, "must be a finite number >= 0")
ROW_REAL(end_width, "0,4,0.01,or_greater,suffix:x", v >= 0.0, "must be a finite number >= 0")
ROW_REAL(fraying, "0,2,0.01,or_greater", v >= 0.0, "must be a finite number >= 0 (0 = smooth edges)")
ROW_REAL(flow_speed, "0,8,0.01,or_greater,suffix:/s", v >= 0.0, "must be a finite number >= 0")
ROW_REAL(jaggedness, "0,2,0.01,or_greater,suffix:x", v >= 0.0, "must be a finite number >= 0 (0 = no lightning)")
ROW_REAL(wave, "0,4,0.01,or_greater,suffix:x", v >= 0.0, "must be a finite number >= 0 (0 = straight)")
ROW_REAL(wave_count, "0,8,0.01,or_greater", v >= 0.0, "must be a finite number >= 0")
ROW_REAL(wave_speed, "-8,8,0.01,or_less,or_greater,suffix:/s", true, "must be a finite number")
ROW_REAL(wave_phase_degrees, "-360,360,1,or_less,or_greater,suffix:deg", true, "must be a finite number")
ROW_INT(pieces, "1,64,1", v >= 1 && v <= 64, "must be between 1 and 64")
