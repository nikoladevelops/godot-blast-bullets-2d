extends HBoxContainer
## A key and what it does. Without a key only the words stand there.


func setup(key: String, action: String) -> void:
	$Key.text = key
	$Key.visible = key != ""
	$Action.text = action
