#!/bin/sh
# Lists every GDScript warning of the test project's own scripts (examples,
# games, launcher, shared, test lab). Godot only reports warnings to an
# attached debugger, so this turns every warning that is on by default into an
# error through a temporary res://override.cfg and loads each script.
#   tools/showcase/gdscript_warnings.sh        (prints nothing but the count when clean)
here=$(cd "$(dirname "$0")" && pwd)
project="$here/../../test_project"
cd "$project" || exit 1
[ -e override.cfg ] && { echo "test_project/override.cfg exists: remove it first"; exit 2; }
trap 'rm -f "$project/override.cfg"' EXIT
{
	printf '[debug]\n\n'
	for w in unassigned_variable unassigned_variable_op_assign unused_variable unused_local_constant unused_private_class_variable unused_parameter unused_signal \
		shadowed_variable shadowed_variable_base_class shadowed_global_identifier unreachable_code unreachable_pattern standalone_expression \
		standalone_ternary incompatible_ternary property_used_as_function constant_used_as_function function_used_as_property integer_division \
		narrowing_conversion int_as_enum_without_cast int_as_enum_without_match enum_variable_without_default empty_file deprecated_keyword \
		confusable_identifier confusable_local_declaration confusable_local_usage confusable_capture_reassignment inference_on_variant \
		native_method_override get_node_default_without_onready onready_with_export redundant_static_unload redundant_await assert_always_true \
		assert_always_false missing_tool static_called_on_instance missing_await; do
		printf 'gdscript/warnings/%s=2\n' "$w"
	done
} > override.cfg
files=$(find examples launcher shared benchmark_scene stress -name '*.gd' | sort | sed 's#^#res://#')
count=$(timeout 300 "${GODOT_BIN:-godot}" --headless --path . --script "$here/load_scripts.gd" -- $files 2>&1 \
	| awk '/Parse Error:/ { msg = $0; sub(/.*Parse Error: /, "", msg); getline; loc = $0; sub(/.*reload \(/, "", loc); sub(/\).*/, "", loc); print loc ": " msg }' \
	| sort -u | tee /dev/stderr | wc -l)
echo "$count GDScript warning(s)"
[ "$count" -eq 0 ] # CI: any warning fails the step
