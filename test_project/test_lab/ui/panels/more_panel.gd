extends VBoxContainer
## The engine (physics rate, interpolation, VSync, FPS limit) and the grid the player's bullets start in.

var _factory: BulletFactory2D
var _data: PlayerData


func set_up(factory: BulletFactory2D, data: PlayerData) -> void:
	_factory = factory
	_data = data


func _on_physics_ticks_chosen(ticks_per_second: int) -> void:
	Engine.physics_ticks_per_second = ticks_per_second


func _on_physics_interpolation_toggled(on: bool) -> void:
	get_tree().physics_interpolation = on # Godot's own, for the nodes
	Engine.physics_jitter_fix = 0.0 if on else 0.5
	_factory.physics_interpolation = BulletFactory2D.INTERPOLATION_ON if on else BulletFactory2D.INTERPOLATION_OFF # for the bullets


func _on_v_sync_toggled(on: bool) -> void:
	DisplayServer.window_set_vsync_mode(DisplayServer.VSYNC_ENABLED if on else DisplayServer.VSYNC_DISABLED)


## 0 is no limit.
func _on_fps_limit_chosen(fps: int) -> void:
	Engine.max_fps = fps


func _on_rows_per_column_chosen(rows: int) -> void:
	_data.rows_per_column = rows


func _on_alignment_chosen(grid_alignment: BulletPatterns2D.Alignment) -> void:
	_data.grid_alignment = grid_alignment


func _on_column_offset_chosen(offset: float) -> void:
	_data.col_offset = offset


func _on_row_offset_chosen(offset: float) -> void:
	_data.row_offset = offset


func _on_rotate_grid_toggled(on: bool) -> void:
	_data.rotate_grid_with_marker = on


func _on_random_rotation_toggled(on: bool) -> void:
	_data.random_local_rotation = on
