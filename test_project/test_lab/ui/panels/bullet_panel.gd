extends VBoxContainer
## The bullet settings: what they write is used by the player's next shot.

## The colored button was pressed: somebody shows a color picker (debugger_color.tscn).
signal debugger_color_requested

var _factory: BulletFactory2D
var _player: Player
var _enemy_spawners: Array[EnemySpawner] = []
var _data: PlayerData
var _bullets: BulletVolleyData2D
@onready var _color_button: Button = $DebuggerColor/Lines/Options/ShowDebuggerColorPickerBtn


func set_up(factory: BulletFactory2D, player: Player, enemy_spawners: Array[EnemySpawner]) -> void:
	_factory = factory
	_player = player
	_enemy_spawners = enemy_spawners
	_data = player.player_data_node
	_bullets = _data.volley_data
	$EnableDebuggerCheckBox.set_pressed_no_signal(factory.is_debugger_enabled)
	set_debugger_color(factory.debugger_color)


func _on_z_index_chosen(new_z_index: int) -> void:
	_bullets.z_index = new_z_index
	get_tree().call_group(&"lab_attachments", &"set_bullet_z_index", new_z_index)


# ------------------------------------------------------------------ the collision debugger
func _on_debugger_color_pressed() -> void:
	debugger_color_requested.emit()


func set_debugger_color(color: Color) -> void:
	_factory.debugger_color = color
	(_color_button.get_theme_stylebox(&"normal") as StyleBoxFlat).bg_color = color


## While the color picker is open its button is off.
func set_color_button_locked(locked: bool) -> void:
	_color_button.disabled = locked


func _on_debugger_toggled(on: bool) -> void:
	_factory.is_debugger_enabled = on


# ------------------------------------------------------------------ switches
func _on_rotate_shapes_toggled(on: bool) -> void:
	_bullets.rotate_only_textures = not on


func _on_adjust_direction_toggled(on: bool) -> void:
	_bullets.adjust_direction_based_on_rotation = on


func _on_stop_rotation_toggled(on: bool) -> void:
	_bullets.stop_rotation_when_max_reached = on


func _on_monitorable_toggled(on: bool) -> void:
	_bullets.monitorable = on


func _on_permanent_rotation_toggled(on: bool) -> void:
	_bullets.is_texture_rotation_permanent = on


func _on_material_switched(_text: String, index: int) -> void:
	_bullets.material = _data.materials[index]


func _on_texture_switched(_text: String, index: int) -> void:
	_data.use_look(index)


func _on_attachment_switched(_text: String, index: int) -> void:
	_bullets.shared_bullet_attachment = _data.attachment_scenes[index]


func _on_speed_switched(_text: String, index: int) -> void:
	_data.use_speed(index)


func _on_rotation_switched(_text: String, index: int) -> void:
	_data.use_rotation(index)


# ------------------------------------------------------------------ the factory
func _on_factory_switched(_text: String, index: int) -> void:
	_factory.is_factory_processing_bullets = index == 0


func _on_reset_factory_pressed() -> void:
	_factory.reset()


func _on_free_active_bullets_pressed() -> void:
	_factory.free_active_bullets()
	for bullet in _player.area2d_bullets_container.get_children():
		bullet.queue_free()


# ------------------------------------------------------------------ choices
func _on_bullet_collision_chosen(choice: CollisionChoice) -> void:
	_bullets.set_collision_mask_from_array(choice.player_bullet_mask)
	_bullets.monitorable = choice.player_bullets_monitorable
	$EnableMonitorableCheckBox.set_pressed_no_signal(choice.player_bullets_monitorable)
	for spawner in _enemy_spawners:
		spawner.set_enemy_default_bullet_collision_mask(choice.enemy_bullet_mask)


func _on_damage_chosen(damage: int) -> void:
	_data.damage_data().base_damage = damage


func _on_shape_size_chosen(shape_size: Vector2) -> void:
	_data.set_collision_shape_size(shape_size)


func _on_shape_offset_chosen(offset: Vector2) -> void:
	_bullets.collision_shape_offset = offset


func _on_attachment_offset_chosen(offset: Vector2) -> void:
	_bullets.shared_bullet_attachment_offset = offset


func _on_texture_rotation_chosen(degrees: float) -> void:
	_bullets.texture_rotation_radians = deg_to_rad(degrees)


## 0 is forever.
func _on_lifetime_chosen(seconds: float) -> void:
	_bullets.is_life_time_infinite = seconds <= 0.0
	_bullets.max_life_time = seconds


func _on_texture_size_chosen(texture_size: Vector2) -> void:
	_bullets.texture_size = texture_size
