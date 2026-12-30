extends VBoxContainer
## The object pools: fill and free them by hand, and what is in them now.

const SHAPE_NAMES := {
	PhysicsServer2D.SHAPE_CIRCLE: "circles",
	PhysicsServer2D.SHAPE_RECTANGLE: "rectangles",
	PhysicsServer2D.SHAPE_CAPSULE: "capsules",
}

var _factory: BulletFactory2D
var _data: PlayerData
@onready var _volley_amount: Choices = $VolleyAmount/Lines/Options
@onready var _attachment_amount: Choices = $AttachmentAmount/Lines/Options
@onready var _attachment_id: SwitchButton = $AttachmentId/Lines/Options/SwitchBulletAttachmentIdBtn


func set_up(factory: BulletFactory2D, data: PlayerData) -> void:
	_factory = factory
	_data = data


## The bucket the player's next shot uses: the chosen bullet amount and the kind of shape.
func _pool_key() -> VolleyPoolKey2D:
	var shape := _data.volley_data.collision_shape
	var type := PhysicsServer2D.SHAPE_CIRCLE
	if shape is RectangleShape2D:
		type = PhysicsServer2D.SHAPE_RECTANGLE
	elif shape is CapsuleShape2D:
		type = PhysicsServer2D.SHAPE_CAPSULE
	return VolleyPoolKey2D.make(_data.bullets_amount, type)


func _on_free_volley_pool_pressed() -> void:
	_factory.free_bullets_pool(_pool_key())


func _on_free_all_bullet_pools_pressed() -> void:
	_factory.free_bullets_pool()


func _on_populate_volley_pool_pressed() -> void:
	# The data still has the size of the last shot: a copy gets the chosen one.
	var data: BulletVolleyData2D = _data.volley_data.duplicate()
	var transforms: Array[Transform2D] = []
	transforms.resize(_data.bullets_amount)
	transforms.fill(Transform2D())
	data.transforms = transforms
	_factory.populate_bullets_pool(_pool_key(), data, _volley_amount.value())


## The switch starts at the first attachment, the player's list with "none".
func _attachment_scene() -> PackedScene:
	return _data.attachment_scenes[_attachment_id.current_selected_option_index + 1]


func _on_populate_attachments_pool_pressed() -> void:
	_factory.populate_attachments_pool(_attachment_scene(), _attachment_amount.value())


func _on_free_attachment_pool_pressed() -> void:
	_factory.free_attachments_pool_for_scene(_attachment_scene())


func _on_free_all_attachment_pools_pressed() -> void:
	_factory.free_attachments_pool()


## The Refresh timer.
func _on_refresh_timeout() -> void:
	if not is_visible_in_tree():
		return
	$ActiveVolleys.update_value(str(_factory.debug_get_active_volleys_amount()))
	$ActiveBulletAttachments.update_value(str(_factory.debug_get_active_attachments_amount()))
	$PooledVolleys.update_value(str(_factory.debug_get_bullets_pool_amount()))
	$PooledBulletAttachments.update_value(str(_factory.debug_get_attachments_pool_amount()))
	$VolleyPoolInfo.update_value(_volley_pools())
	$AttachmentsPoolInfo.update_value(_attachment_pools())


## "2 x 500 circles": two pooled volleys of 500 bullets each.
func _volley_pools() -> String:
	var lines := PackedStringArray()
	var pools := _factory.debug_get_bullets_pool_info()
	for key: VolleyPoolKey2D in pools:
		var shape: String = SHAPE_NAMES.get(key.shape_type, "others")
		lines.append("%d x %d %s" % [pools[key], key.amount_bullets, shape])
	return "\n".join(lines) if not lines.is_empty() else "-"


func _attachment_pools() -> String:
	var lines := PackedStringArray()
	var pools := _factory.debug_get_attachments_pool_info()
	for scene in pools:
		lines.append("%d x %s" % [pools[scene], str(scene).get_file().get_basename()])
	return "\n".join(lines) if not lines.is_empty() else "-"
