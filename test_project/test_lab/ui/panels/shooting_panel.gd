extends VBoxContainer
## The part of the sidebar that always shows: the player's health, how often and how much it fires.

signal bullet_type_chosen(type: PlayerData.BulletType)

@export var player_health := 100.0

var _player: Player
@onready var health_bar: HealthBarComponent = $HealthRow/HealthBar


func set_up(player: Player) -> void:
	_player = player
	health_bar.set_up(player_health)
	player.damaged.connect(health_bar.take_damage)


func _on_heal_pressed() -> void:
	health_bar.health = health_bar.max_value


func _on_fire_time_chosen(seconds: float) -> void:
	_player.change_fire_timer_cooldown(seconds)


func _on_bullet_amount_chosen(amount: int) -> void:
	_player.player_data_node.set_bullets_amount(amount)


func _on_bullet_type_chosen(type: PlayerData.BulletType) -> void:
	_player.player_data_node.bullet_type = type
	bullet_type_chosen.emit(type)
