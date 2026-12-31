extends Node2D
## The proof of frame_watch.py (--self-test): good things that must stay quiet and one of
## each fault that must be found. Everything happens at a fixed time.

const SPEED := 240.0

var _time := 0.0
var _drawn := 0
var _made: Array[Node] = []
var _still: Sprite2D
var _gone: Sprite2D
var _jumper: Sprite2D
var _stutter: Sprite2D
var _late: Sprite2D
var _green: Texture2D
var _nothing := ImageTexture.create_from_image(Image.create(24, 24, false, Image.FORMAT_RGBA8))
var _cover: ColorRect
var _planted := true


func _ready() -> void:
	_planted = "clean" not in OS.get_cmdline_user_args()
	var back := ColorRect.new()
	back.color = Color(0.2, 0.3, 0.25)
	back.size = Vector2(4000, 3000)
	add_child(back)
	_still = _thing("Still", 60, Color.ORANGE)
	_gone = _thing("GoneOneFrame", 120, Color.RED)
	_jumper = _thing("Jumper", 200, Color.YELLOW)
	_stutter = _thing("Stutterer", 280, Color.CYAN)
	_late = _thing("OnceUnseen", 360, Color.GREEN)
	_green = _late.texture
	for i in 3:
		_thing("Good", 430 + 60 * i, Color.WHITE_SMOKE)
	_cover = ColorRect.new()
	_cover.hide()
	var label := Label.new()
	label.name = "CutText"
	label.text = "This text is far too long for the small box it lives in"
	label.position = Vector2(700, 20)
	label.clip_text = _planted
	add_child(label)
	label.set_size.call_deferred(Vector2(120, 30))
	add_child(_cover)


func _thing(title: String, y: float, color: Color) -> Sprite2D:
	var image := Image.create(24, 24, false, Image.FORMAT_RGBA8)
	image.fill(color)
	var s := Sprite2D.new()
	s.name = title
	s.texture = ImageTexture.create_from_image(image)
	s.position = Vector2(40, y)
	add_child(s)
	return s


func _process(delta: float) -> void:
	_drawn += 1
	_time += delta
	for child in get_children():
		if child is Sprite2D and child != _still:
			child.position.x = 40.0 + fmod(_time * SPEED, 1e9)
	if not _planted:
		return
	var rate := int(roundf(1.0 / delta)) if OS.get_cmdline_user_args().has("mode=look") else 60
	_gone.visible = _drawn != rate # the node is hidden
	_late.texture = _nothing if _drawn == rate + 20 else _green # the node is there, the picture is not
	if _drawn == rate + 40:
		_jumper.position.x += 300.0
	if _drawn == rate + 60:
		_stutter.position.x -= SPEED * delta
	_cover.visible = _drawn in [rate + 80, rate + 100, rate + 120]
	_cover.size = {rate + 80: Vector2(4000, 3000), rate + 100: Vector2(500, 3000)}.get(_drawn, Vector2(200, 100)) # all, a part, a corner
	_cover.position.x = 0.0 if _drawn == rate + 80 else 770.0
	_cover.color = {rate + 80: Color.WHITE, rate + 100: Color.BLACK}.get(_drawn, Color.MAGENTA)
	if "mode=time" in OS.get_cmdline_user_args():
		if _drawn == 120:
			for i in 50:
				add_child(Marker2D.new())
			OS.delay_msec(60)
		for i in 3:
			_made.append(Node.new()) # orphans, forever


func _exit_tree() -> void:
	for node in _made:
		node.free()
