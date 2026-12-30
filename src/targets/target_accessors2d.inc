	StringName get_target_group() const { return settings.target_group; }
	void set_target_group(const StringName &value);
	StringName get_filter_group() const { return settings.filter_group; }
	void set_filter_group(const StringName &value);
	NodePath get_target_path() const { return settings.target_path; }
	void set_target_path(const NodePath &value);
	String get_pick_property() const { return settings.pick_property; }
	void set_pick_property(const String &value);
	int64_t get_wall_mask() const { return settings.wall_mask; }
	void set_wall_mask(int64_t value);
