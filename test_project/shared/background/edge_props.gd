extends Node2D
## The craters and sandbags in the outer margins: the middle stays free for the fight.
## They scroll with the floor and come back at the other end of the screen.

## How far outside of the screen a prop turns around.
const PAD := 180.0
## The screen the props are placed for, and how far above it they begin.
const SCENE_HEIGHT := 648.0
const ABOVE := 160.0


## A taller screen: the props spread over all of it.
func spread(view: Vector2) -> void:
	var stretch := (maxf(view.y, SCENE_HEIGHT) + 2.0 * ABOVE) / (SCENE_HEIGHT + 2.0 * ABOVE)
	for prop: Node2D in get_children():
		prop.hold_to_edge(view.x)
		prop.position.y = (prop.position.y + ABOVE) * stretch - ABOVE


func scroll(step_y: float, view: Vector2) -> void:
	var span := view.y + PAD * 2.0
	for prop: Node2D in get_children():
		prop.hold_to_edge(view.x)
		prop.position.y += step_y
		if step_y > 0.0 and prop.position.y > view.y + PAD:
			prop.position.y -= span
		elif step_y < 0.0 and prop.position.y < -PAD:
			prop.position.y += span
