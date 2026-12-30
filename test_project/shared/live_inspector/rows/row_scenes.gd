class_name InspectorRowScenes
## Which row scene edits which type of property.

const BOOL := preload("res://shared/live_inspector/rows/bool_row.tscn")
const NUMBER := preload("res://shared/live_inspector/rows/number_row.tscn")
const ENUM := preload("res://shared/live_inspector/rows/enum_row.tscn")
const VECTOR := preload("res://shared/live_inspector/rows/vector_row.tscn")
const COLOR := preload("res://shared/live_inspector/rows/color_row.tscn")
const TEXT := preload("res://shared/live_inspector/rows/text_row.tscn")
const RESOURCE := preload("res://shared/live_inspector/rows/resource_row.tscn")
const ARRAY := preload("res://shared/live_inspector/rows/array_row.tscn")
const READ_ONLY := preload("res://shared/live_inspector/rows/read_only_row.tscn")

const BY_TYPE: Dictionary[int, PackedScene] = {
	TYPE_BOOL: BOOL,
	TYPE_INT: NUMBER,
	TYPE_FLOAT: NUMBER,
	TYPE_VECTOR2: VECTOR,
	TYPE_VECTOR2I: VECTOR,
	TYPE_COLOR: COLOR,
	TYPE_STRING: TEXT,
	TYPE_STRING_NAME: TEXT,
	TYPE_NODE_PATH: TEXT,
	TYPE_OBJECT: RESOURCE,
	TYPE_ARRAY: ARRAY,
	TYPE_PACKED_VECTOR2_ARRAY: READ_ONLY,
	TYPE_PACKED_FLOAT32_ARRAY: READ_ONLY,
	TYPE_PACKED_FLOAT64_ARRAY: READ_ONLY,
	TYPE_PACKED_INT32_ARRAY: READ_ONLY,
	TYPE_PACKED_INT64_ARRAY: READ_ONLY,
	TYPE_PACKED_COLOR_ARRAY: READ_ONLY,
	TYPE_DICTIONARY: READ_ONLY,
	TYPE_TRANSFORM2D: READ_ONLY,
	TYPE_RECT2: READ_ONLY,
}


## Null: this type is not shown.
static func scene_for(property: Dictionary) -> PackedScene:
	if property.type == TYPE_INT and property.hint == PROPERTY_HINT_ENUM:
		return ENUM
	return BY_TYPE.get(property.type)
