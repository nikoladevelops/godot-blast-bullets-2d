	// A node by id, or a place.
	struct Mark {
		bool found = false;
		uint64_t id = 0; // 0: a place
		Vector2 at;
	};
	struct Candidate {
		uint64_t id = 0;
		Vector2 at;
		double score = 0.0;
	};
	// Everybody in a group as of this frame: turrets that search in one frame
	// share the walk over it.
	struct RollCall {
		StringName group;
		StringName filter;
		const World2D *world = nullptr;
		TargetList2D<Candidate> members;
	};
	static TargetList2D<RollCall> roll_calls;
	static uint64_t roll_call_frame;
	static int searchers_in_tree;

	TARGET_SETTINGS settings;
	Mark target;
	Mark focused;
	// Where it aims now; `found` = there is a target.
	Mark aim;
	bool on_target = false;
	double search_left = 0.0;

	TargetList2D<Candidate> in_reach; // scratch
	Ref<PhysicsRayQueryParameters2D> ray_query;
	bool track_target(double delta);
	BulletFactory2D *sight_factory() const;
	double target_random();
	// False: a script's getter freed the owner.
	bool search();
	bool read_values(TargetList2D<Candidate> &r_list);
	const TargetList2D<Candidate> &call_roll(const World2D *world) const;
	bool find(Mark &r_mark) const;
	bool in_range(const Vector2 &at) const;
	bool sees(const Mark &mark);
	bool is_own(Node2D &node);
	void take(const Mark &mark);
	void drop();
