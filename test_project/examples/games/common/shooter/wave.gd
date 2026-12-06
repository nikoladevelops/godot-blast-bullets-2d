extends Node2D
## One wave of a stage: its children (EnemySpawn markers, Formation paths)
## bring the enemies, each after its own Delay Sec.

## Wait for every enemy on screen to be gone first (before a boss, say).
@export var wait_until_clear := false
## The pause before the wave's first enemy (after the clear, if it waits).
@export var delay_sec := 2.0
