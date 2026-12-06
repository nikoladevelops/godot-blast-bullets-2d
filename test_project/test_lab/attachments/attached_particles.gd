extends BulletAttachment2D

@onready var CPUParticles = $CPUParticles2D

# The lab's Z Index control reaches every attachment through this group.
func _ready() -> void:
	add_to_group(&"lab_attachments")

func set_bullet_z_index(new_z_index: int) -> void:
	z_index = new_z_index
	
func on_bullet_spawn() -> void:
	pass
	
func on_spawn_in_pool() -> void:
	set_process(false)
	set_physics_process(false)
	visible = false

func on_bullet_disable() -> void:
	visible = false
	set_process(false)
	set_physics_process(false)

func on_bullet_enable() -> void:
	CPUParticles.one_shot = false
	
	CPUParticles.restart()
	
	set_process(true)
	set_physics_process(true)
	visible = true
