extends BlastTest
## The sidebar of the test lab (test_examples_run presses every control; here is what they show).


func test_the_pool_counters_show_the_factory() -> void:
	H.audio_used = true
	var lab: Node = (load("res://test_lab/test_lab.tscn") as PackedScene).instantiate()
	add_in_own_world(lab)
	await idle(2)
	var lab_factory: BulletFactory2D = lab.get_node("BulletFactory2D")
	lab.find_child("ObjectPoolSettingsBtn", true, false).pressed.emit()
	lab.find_child("PopulateVolleyPoolBtn", true, false).pressed.emit()
	lab.find_child("PopulateAttachmentsPoolBtn", true, false).pressed.emit()
	await idle(30)
	assert_gt(lab_factory.debug_get_bullets_pool_amount(), 0, "volleys are pooled")
	var panel: Node = lab.find_child("PoolPanel", true, false)
	assert_eq(panel.get_node("PooledVolleys/ValueLabel").text, str(lab_factory.debug_get_bullets_pool_amount()), "pooled volleys")
	assert_eq(panel.get_node("PooledBulletAttachments/ValueLabel").text, str(lab_factory.debug_get_attachments_pool_amount()), "pooled attachments")
	assert_string_contains(panel.get_node("VolleyPoolInfo/ValueLabel").text, "1 x 1 circles", "what the volley pool holds")
	assert_string_contains(panel.get_node("AttachmentsPoolInfo/ValueLabel").text, "1 x attached_particles", "what the attachment pool holds")
	for label: Label in panel.find_children("ValueLabel", "Label", true, false):
		assert_ne(label.text, "ValueGoesHere", "%s has a value" % label.get_parent().name)
	expect_no_errors()
	lab.queue_free()
	await idle(3)
	get_tree().debug_collisions_hint = false
