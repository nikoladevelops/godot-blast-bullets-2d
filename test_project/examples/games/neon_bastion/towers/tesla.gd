extends "res://examples/games/neon_bastion/towers/tower.gd"
## The Tesla tower: its idle sparks jump between the posts of the picture, and
## those stand further apart on every tier.

const POSTS: Array[float] = [57.0, 67.0, 77.0]


func on_tier_changed() -> void:
	$Head/IdleArc.reach = POSTS[tier - 1]
