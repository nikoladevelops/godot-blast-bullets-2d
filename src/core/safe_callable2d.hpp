#pragma once

#include <godot_cpp/core/object.hpp>
#include <godot_cpp/variant/callable.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>

#include <cstdint>
#include <cstring>

namespace BlastBullets2D {

// THE way the plugin makes a Callable of one of its own methods (signal
// connections, call_deferred, monitors, physics callbacks): callable_mp_safe.
//
// godot-cpp's callable_mp keeps only the raw instance pointer and reads the
// instance id THROUGH it (get_object(), so is_valid() too). A signal emission
// snapshots its slots first, so a handler that frees a plugin object before
// the plugin's own slot runs (a game handler on the same SceneTree frame
// signal, a shared resource's `changed`) makes Godot call is_valid() and then
// the method on freed memory (ASan: heap-use-after-free). This callable stores
// the instance id when it is made: validity never touches the pointer, and a
// call checks that the id still resolves to the same object first.
template <typename T, typename... P>
class SafeMethodCallable2D : public godot::CallableCustomMethodPointerBase {
	struct Data {
		T *instance;
		void (T::*method)(P...);
		uint64_t id;
	} data;
	static_assert(sizeof(Data) % 4 == 0);

public:
	godot::ObjectID get_object() const override { return godot::ObjectID(data.id); }

	int get_argument_count(bool &r_is_valid) const override {
		r_is_valid = true;
		return sizeof...(P);
	}

	void call(const godot::Variant **p_arguments, int p_argcount, godot::Variant &r_return_value, GDExtensionCallError &r_call_error) const override {
		if (godot::ObjectDB::get_instance(data.id) != static_cast<godot::Object *>(data.instance)) {
			r_call_error.error = GDEXTENSION_CALL_ERROR_INSTANCE_IS_NULL;
			return;
		}
		godot::call_with_variant_args(data.instance, data.method, p_arguments, p_argcount, r_call_error);
	}

	SafeMethodCallable2D(T *p_instance, void (T::*p_method)(P...)) {
		std::memset(&data, 0, sizeof(Data));
		data.instance = p_instance;
		data.method = p_method;
		data.id = p_instance->get_instance_id();
		_setup((uint32_t *)&data, sizeof(Data));
	}
};

template <typename T, typename R, typename... P>
class SafeMethodCallableRet2D : public godot::CallableCustomMethodPointerBase {
	struct Data {
		T *instance;
		R (T::*method)(P...);
		uint64_t id;
	} data;
	static_assert(sizeof(Data) % 4 == 0);

public:
	godot::ObjectID get_object() const override { return godot::ObjectID(data.id); }

	int get_argument_count(bool &r_is_valid) const override {
		r_is_valid = true;
		return sizeof...(P);
	}

	void call(const godot::Variant **p_arguments, int p_argcount, godot::Variant &r_return_value, GDExtensionCallError &r_call_error) const override {
		if (godot::ObjectDB::get_instance(data.id) != static_cast<godot::Object *>(data.instance)) {
			r_call_error.error = GDEXTENSION_CALL_ERROR_INSTANCE_IS_NULL;
			return;
		}
		godot::call_with_variant_args_ret(data.instance, data.method, p_arguments, p_argcount, r_return_value, r_call_error);
	}

	SafeMethodCallableRet2D(T *p_instance, R (T::*p_method)(P...)) {
		std::memset(&data, 0, sizeof(Data));
		data.instance = p_instance;
		data.method = p_method;
		data.id = p_instance->get_instance_id();
		_setup((uint32_t *)&data, sizeof(Data));
	}
};

template <typename T, typename... P>
godot::Callable callable_mp_safe(T *p_instance, void (T::*p_method)(P...)) {
	typedef SafeMethodCallable2D<T, P...> Custom;
	Custom *custom = memnew(Custom(p_instance, p_method));
	return godot::internal::create_callable_from_ccmp(custom);
}

template <typename T, typename R, typename... P>
godot::Callable callable_mp_safe(T *p_instance, R (T::*p_method)(P...)) {
	typedef SafeMethodCallableRet2D<T, R, P...> Custom;
	Custom *custom = memnew(Custom(p_instance, p_method));
	return godot::internal::create_callable_from_ccmp(custom);
}

} // namespace BlastBullets2D
