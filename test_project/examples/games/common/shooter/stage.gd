extends Node2D
## One stage of a shooter's level: a title banner, then its waves (the
## children) in order. Later stages can make the ships tougher.

@export var title := "STAGE 1"
@export var title_color := Color(0.5, 1.0, 1.0)
## The pause before the title shows.
@export var delay_sec := 2.5
## Health of the ships that come in this stage x this (bosses keep theirs).
@export var enemy_health_scale := 1.0
