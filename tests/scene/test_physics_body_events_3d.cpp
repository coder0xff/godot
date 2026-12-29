/**************************************************************************/
/*  test_physics_body_events_3d.cpp                                       */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             GODOT ENGINE                               */
/*                        https://godotengine.org                         */
/**************************************************************************/
/* Copyright (c) 2014-present Godot Engine contributors (see AUTHORS.md). */
/* Copyright (c) 2007-2014 Juan Linietsky, Ariel Manzur.                  */
/*                                                                        */
/* Permission is hereby granted, free of charge, to any person obtaining  */
/* a copy of this software and associated documentation files (the        */
/* "Software"), to deal in the Software without restriction, including    */
/* without limitation the rights to use, copy, modify, merge, publish,    */
/* distribute, sublicense, and/or sell copies of the Software, and to     */
/* permit persons to whom the Software is furnished to do so, subject to  */
/* the following conditions:                                              */
/*                                                                        */
/* The above copyright notice and this permission notice shall be         */
/* included in all copies or substantial portions of the Software.        */
/*                                                                        */
/* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,        */
/* EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF     */
/* MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. */
/* IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY   */
/* CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,   */
/* TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE      */
/* SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.                 */
/**************************************************************************/

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_physics_body_events_3d)

#ifndef PHYSICS_3D_DISABLED

#include "core/object/script_instance.h"
#include "core/os/thread.h"
#include "core/templates/hash_map.h"
#include "core/templates/vector.h"
#include "core/variant/array.h"
#include "servers/physics_3d/physics_server_3d_dummy.h"
#include "servers/physics_3d/physics_server_3d_extension.h"
#include "servers/physics_3d/physics_server_3d_wrap_mt.h"

namespace TestPhysicsBodyEvents3D {

struct RecordedCall {
	StringName method;
	Array arguments;
	bool on_main_thread = false;
};

class RecordingScript : public ScriptInstance {
public:
	HashMap<StringName, Variant> returns;
	Vector<RecordedCall> calls;

	bool set(const StringName &p_name, const Variant &p_value) override { return false; }
	bool get(const StringName &p_name, Variant &r_value) const override { return false; }
	void get_property_list(List<PropertyInfo> *r_properties) const override {}
	Variant::Type get_property_type(const StringName &p_name, bool *r_is_valid) const override {
		if (r_is_valid) {
			*r_is_valid = false;
		}
		return Variant::NIL;
	}
	void validate_property(PropertyInfo &p_property) const override {}
	bool property_can_revert(const StringName &p_name) const override { return false; }
	bool property_get_revert(const StringName &p_name, Variant &r_value) const override { return false; }
	void get_method_list(List<MethodInfo> *r_list) const override {}
	void notification(int p_notification, bool p_reversed) override {}
	Script *get_script() const override { return nullptr; }
	ScriptLanguage *get_language() override { return nullptr; }
	bool has_method(const StringName &p_method) const override { return returns.has(p_method); }

	Variant callp(const StringName &p_method, const Variant **p_args, int p_argcount, Callable::CallError &r_error) override {
		const Variant *result = returns.getptr(p_method);
		if (result == nullptr) {
			r_error.error = Callable::CallError::CALL_ERROR_INVALID_METHOD;
			return Variant();
		}

		RecordedCall call;
		call.method = p_method;
		for (int i = 0; i < p_argcount; i++) {
			call.arguments.push_back(*p_args[i]);
		}
		call.on_main_thread = Thread::is_main_thread();
		calls.push_back(call);
		r_error.error = Callable::CallError::CALL_OK;
		return *result;
	}
};

static void check_call(const RecordingScript &p_recorder, int p_index, const StringName &p_method, const Array &p_arguments, bool p_on_main_thread = true) {
	REQUIRE(p_index < p_recorder.calls.size());
	if (p_index >= p_recorder.calls.size()) {
		return;
	}
	const RecordedCall &call = p_recorder.calls[p_index];
	CHECK(call.method == p_method);
	CHECK(call.arguments == p_arguments);
	CHECK(call.on_main_thread == p_on_main_thread);
}

TEST_CASE("[PhysicsServer3D][Body events] All listener methods forward their typed arguments") {
	Ref<PhysicsBodyEventListener3D> listener;
	listener.instantiate();
	RecordingScript *recorder = memnew(RecordingScript);
	listener->set_script_instance(recorder);
	for (const char *method : { "_split_piece", "_split_shape", "_split_mesh", "_split_ended", "_crumbled", "_mesh_changed", "_shape_changed" }) {
		recorder->returns.insert(method, Variant());
	}

	const RID body = RID::from_uint64(10);
	const RID piece = RID::from_uint64(20);
	const RID shape = RID::from_uint64(30);
	const RID mesh = RID::from_uint64(40);
	const PackedVector3Array positions = { Vector3(1, -2, 3) };
	const PackedFloat32Array masses = { 0.75f };
	listener->call("split_piece", body, piece, 0.75);
	listener->call("split_shape", piece, 4, shape, 1);
	listener->call("split_mesh", piece, mesh, -1);
	listener->call("split_ended", body);
	listener->call("mesh_changed", body, mesh, 2);
	listener->call("shape_changed", body, 5);
	listener->call("crumbled", body, positions, masses, true);

	CHECK(recorder->calls.size() == 7);
	check_call(*recorder, 0, "_split_piece", { body, piece, 0.75 });
	check_call(*recorder, 1, "_split_shape", { piece, 4, shape, 1 });
	check_call(*recorder, 2, "_split_mesh", { piece, mesh, -1 });
	check_call(*recorder, 3, "_split_ended", { body });
	check_call(*recorder, 4, "_mesh_changed", { body, mesh, 2 });
	check_call(*recorder, 5, "_shape_changed", { body, 5 });
	check_call(*recorder, 6, "_crumbled", { body, positions, masses, true });
}

static void check_unavailable(PhysicsServer3D &p_server) {
	const RID rid = RID::from_uint64(1);
	CHECK(p_server.body_set_event_listener(rid, Ref<PhysicsBodyEventListener3D>()) == ERR_UNAVAILABLE);
	CHECK(p_server.body_claim(rid) == ERR_UNAVAILABLE);
	CHECK(p_server.shape_claim(rid) == ERR_UNAVAILABLE);
	CHECK(p_server.mesh_claim(rid) == ERR_UNAVAILABLE);
}

TEST_CASE("[PhysicsServer3D][Body events] Native and extension servers may omit the new calls") {
	{
		PhysicsServer3DDummy server;
		check_unavailable(server);
	}
	{
		PhysicsServer3DExtension server;
		check_unavailable(server);
	}
}

TEST_CASE("[PhysicsServer3D][Body events] Optional calls reach the extension with and without a server thread") {
	bool threaded = false;
#ifdef THREADS_ENABLED
	SUBCASE("Server thread") {
		threaded = true;
	}
#endif
	SUBCASE("Main thread") {
		threaded = false;
	}

	PhysicsServer3DExtension *backend = memnew(PhysicsServer3DExtension);
	RecordingScript *recorder = memnew(RecordingScript);
	backend->set_script_instance(recorder);
	recorder->returns.insert("_init", Variant());
	recorder->returns.insert("_finish", Variant());
	recorder->returns.insert("_body_set_event_listener", int(OK));
	recorder->returns.insert("_body_claim", int(OK));
	recorder->returns.insert("_shape_claim", int(ERR_INVALID_PARAMETER));
	recorder->returns.insert("_mesh_claim", int(OK));

	PhysicsServer3DWrapMT server(backend, threaded);
	server.init();
	Ref<PhysicsBodyEventListener3D> listener;
	listener.instantiate();
	const RID body = RID::from_uint64(10);
	const RID shape = RID::from_uint64(20);
	const RID mesh = RID::from_uint64(30);
	CHECK(server.body_set_event_listener(body, listener) == OK);
	CHECK(server.body_claim(body) == OK);
	CHECK(server.shape_claim(shape) == ERR_INVALID_PARAMETER);
	CHECK(server.mesh_claim(mesh) == OK);
	CHECK(server.body_set_event_listener(body, Ref<PhysicsBodyEventListener3D>()) == OK);
	server.finish();

	CHECK(recorder->calls.size() == 7);
	check_call(*recorder, 1, "_body_set_event_listener", { body, listener }, !threaded);
	check_call(*recorder, 2, "_body_claim", { body }, !threaded);
	check_call(*recorder, 3, "_shape_claim", { shape }, !threaded);
	check_call(*recorder, 4, "_mesh_claim", { mesh }, !threaded);
	check_call(*recorder, 5, "_body_set_event_listener", { body, Ref<PhysicsBodyEventListener3D>() }, !threaded);
}

} // namespace TestPhysicsBodyEvents3D

#endif // PHYSICS_3D_DISABLED
