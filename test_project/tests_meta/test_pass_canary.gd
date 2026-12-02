extends BlastTest
## Runner self-test only: MUST pass. Proves the harness can report green at
## all: a GUT that fails to load (a Godot version it does not support) turns
## every canary red, which the failure canaries alone would mistake for
## "detection works" (it did on Godot 4.5 with GUT 9.7).

func test_passes() -> void:
	assert_eq(1 + 1, 2)
