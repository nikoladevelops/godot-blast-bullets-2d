class_name BenchmarkUI
extends CanvasLayer
## The sidebar of the test lab. Every panel is a scene in ui/panels/ whose script does what its controls
## say; this one hands them what they act on and shows one view at a time.

## What the controls act on (set in the test lab scene).
@export var factory: BulletFactory2D
@export var player: Player
@export var enemy_spawners: Array[EnemySpawner] = []

@onready var player_health_bar: HealthBarComponent = $Sidebar/List/ShootingPanel.health_bar
@onready var _view_tabs: Choices = $Sidebar/List/ViewTabs
@onready var _views: VBoxContainer = $Sidebar/List/Scroll/Views


func _ready() -> void:
	$DebuggerColor.set_color(factory.debugger_color)
	$Sidebar/List/ShootingPanel.set_up(player)
	$Sidebar/List/Scroll/Views/BulletPanel.set_up(factory, player, enemy_spawners)
	$Sidebar/List/Scroll/Views/PoolPanel.set_up(factory, player.player_data_node)
	$Sidebar/List/Scroll/Views/MorePanel.set_up(factory, player.player_data_node)


## A tab was pressed: its value is the name of the panel.
func _on_view_chosen(view_name: String) -> void:
	$DebuggerColor.close()
	for view: Control in _views.get_children():
		view.visible = view.name == view_name


## The settings are the plugin's: with plain Area2D bullets there is nothing to set.
func _on_bullet_type_chosen(type: PlayerData.BulletType) -> void:
	var is_plugin := type == PlayerData.BulletType.BULLET_VOLLEY
	$DebuggerColor.close()
	_view_tabs.visible = is_plugin
	_views.visible = is_plugin
	$GodotArea2DBulletsView.visible = not is_plugin
