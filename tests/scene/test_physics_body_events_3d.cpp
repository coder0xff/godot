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

#include "core/input/input.h"
#include "core/input/input_map.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "core/object/message_queue.h"
#include "core/object/script_instance.h"
#include "core/os/thread.h"
#include "core/templates/hash_map.h"
#include "core/templates/hash_set.h"
#include "core/templates/vector.h"
#include "core/variant/array.h"
#include "scene/3d/mesh_instance_3d.h"
#include "scene/3d/physics/collision_polygon_3d.h"
#include "scene/3d/physics/collision_shape_3d.h"
#include "scene/3d/physics/computed_collision_shape_3d.h"
#include "scene/3d/physics/computed_mesh_3d.h"
#include "scene/3d/physics/rigid_body_3d.h"
#include "scene/3d/physics/static_body_3d.h"
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"
#include "scene/resources/3d/box_shape_3d.h"
#include "scene/resources/3d/primitive_meshes.h"
#include "scene/resources/3d/world_3d.h"
#include "scene/resources/packed_scene.h"
#include "scene/resources/physics_material.h"
#include "scene/theme/theme_db.h"
#include "servers/display/accessibility_server_dummy.h"
#include "servers/display/display_server_headless.h"
#include "servers/physics_3d/physics_server_3d_dummy.h"
#include "servers/physics_3d/physics_server_3d_extension.h"
#include "servers/physics_3d/physics_server_3d_wrap_mt.h"
#include "servers/rendering/renderer_scene_cull.h"
#include "servers/rendering/rendering_server.h"

#include "modules/modules_enabled.gen.h"

#ifdef MODULE_GDSCRIPT_ENABLED
#include "modules/gdscript/gdscript.h"
#endif
#ifdef MODULE_GODOT_PHYSICS_3D_ENABLED
#include "modules/godot_physics_3d/godot_physics_server_3d.h"
#endif
#ifndef NAVIGATION_2D_DISABLED
#include "servers/navigation_2d/navigation_server_2d.h"
#include "servers/navigation_2d/navigation_server_2d_manager.h"
#endif
#ifndef NAVIGATION_3D_DISABLED
#include "servers/navigation_3d/navigation_server_3d.h"
#include "servers/navigation_3d/navigation_server_3d_manager.h"
#endif
#ifndef PHYSICS_2D_DISABLED
#include "servers/physics_2d/physics_server_2d_dummy.h"
#endif

#include <cstring>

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
	bool record_unimplemented = false;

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
		if (result == nullptr && !record_unimplemented) {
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
		r_error.error = result ? Callable::CallError::CALL_OK : Callable::CallError::CALL_ERROR_INVALID_METHOD;
		return result ? *result : Variant();
	}
};

class ScriptedServer : public PhysicsServer3DExtension {
public:
	~ScriptedServer() override { set_script_instance(nullptr); }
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
	listener->call("split_mesh", piece, 5, mesh, -1);
	listener->call("split_ended", body);
	listener->call("mesh_changed", body, 2, mesh);
	listener->call("shape_changed", body, 5);
	listener->call("crumbled", body, positions, masses, true);

	CHECK(recorder->calls.size() == 7);
	check_call(*recorder, 0, "_split_piece", { body, piece, 0.75 });
	check_call(*recorder, 1, "_split_shape", { piece, 4, shape, 1 });
	check_call(*recorder, 2, "_split_mesh", { piece, 5, mesh, -1 });
	check_call(*recorder, 3, "_split_ended", { body });
	check_call(*recorder, 4, "_mesh_changed", { body, 2, mesh });
	check_call(*recorder, 5, "_shape_changed", { body, 5 });
	check_call(*recorder, 6, "_crumbled", { body, positions, masses, true });
}

#ifdef DEBUG_ENABLED
struct ExpectedVirtual {
	const char *name;
	Vector<String> arguments;
};

static void check_virtual_argument_names(const StringName &p_class, const Vector<ExpectedVirtual> &p_expected) {
	List<MethodInfo> methods;
	ClassDB::get_virtual_methods(p_class, &methods, true);
	REQUIRE(methods.size() == p_expected.size());
	for (const ExpectedVirtual &expected : p_expected) {
		INFO(p_class, " ", expected.name);
		const MethodInfo *match = nullptr;
		for (const MethodInfo &method : methods) {
			if (method.name == expected.name) {
				match = &method;
				break;
			}
		}
		REQUIRE(match != nullptr);
		Vector<String> arguments;
		for (const PropertyInfo &argument : match->arguments) {
			arguments.push_back(argument.name);
		}
		CHECK(arguments == expected.arguments);
	}
}

TEST_CASE("[PhysicsServer3D][Body events] ClassDB exposes the Spec argument names in order") {
	check_virtual_argument_names("PhysicsBodyEventListener3D", {
																	   { "_crumbled", { "body", "positions", "masses", "emptied" } },
																	   { "_mesh_changed", { "body", "mesh_idx", "mesh" } },
																	   { "_shape_changed", { "body", "shape_idx" } },
																	   { "_split_ended", { "body" } },
																	   { "_split_mesh", { "piece", "mesh_idx", "mesh", "from_mesh_idx" } },
																	   { "_split_piece", { "body", "piece", "mass_share" } },
																	   { "_split_shape", { "piece", "shape_idx", "shape", "from_shape_idx" } },
															   });
	check_virtual_argument_names("RigidBody3D", {
														{ "_create_pieces", { "pieces" } },
														{ "_crumbled", { "positions", "masses", "emptied" } },
														{ "_integrate_forces", { "state" } },
														{ "_mesh_changed", { "mesh_idx", "mesh" } },
														{ "_shape_changed", { "shape_idx" } },
														{ "_split_ended", {} },
														{ "_split_mesh", { "piece", "mesh_idx", "mesh", "from_mesh_idx" } },
														{ "_split_piece", { "piece", "mass_share" } },
														{ "_split_shape", { "piece", "shape_idx", "shape", "from_shape_idx" } },
												});
}
#endif // DEBUG_ENABLED

static void check_unavailable(PhysicsServer3D &p_server) {
	CHECK_FALSE(p_server.has_body_events());
	const RID rid = RID::from_uint64(1);
	CHECK(p_server.body_set_event_listener(rid, Ref<PhysicsBodyEventListener3D>()) == ERR_UNAVAILABLE);
	CHECK(p_server.body_claim(rid) == ERR_UNAVAILABLE);
	CHECK(p_server.shape_claim(rid) == ERR_UNAVAILABLE);
	CHECK(p_server.mesh_claim(rid) == ERR_UNAVAILABLE);
	CHECK(p_server.mesh_set_instance(rid, RID()) == ERR_UNAVAILABLE);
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
	recorder->returns.insert("_mesh_set_instance", int(OK));

	PhysicsServer3DWrapMT server(backend, threaded);
	server.init();
	CHECK(server.has_body_events());
	Ref<PhysicsBodyEventListener3D> listener;
	listener.instantiate();
	const RID body = RID::from_uint64(10);
	const RID shape = RID::from_uint64(20);
	const RID mesh = RID::from_uint64(30);
	const RID instance = RID::from_uint64(40);
	CHECK(server.body_set_event_listener(body, listener) == OK);
	CHECK(server.body_claim(body) == OK);
	CHECK(server.shape_claim(shape) == ERR_INVALID_PARAMETER);
	CHECK(server.mesh_claim(mesh) == OK);
	CHECK(server.mesh_set_instance(mesh, instance) == OK);
	CHECK(server.body_set_event_listener(body, Ref<PhysicsBodyEventListener3D>()) == OK);
	server.finish();

	CHECK(recorder->calls.size() == 8);
	check_call(*recorder, 1, "_body_set_event_listener", { body, listener }, !threaded);
	check_call(*recorder, 2, "_body_claim", { body }, !threaded);
	check_call(*recorder, 3, "_shape_claim", { shape }, !threaded);
	check_call(*recorder, 4, "_mesh_claim", { mesh }, !threaded);
	check_call(*recorder, 5, "_mesh_set_instance", { mesh, instance }, !threaded);
	check_call(*recorder, 6, "_body_set_event_listener", { body, Ref<PhysicsBodyEventListener3D>() }, !threaded);
}

#ifdef THREADS_ENABLED
class NoBodyEventsServer : public PhysicsServer3DDummy {
public:
	int listener_calls = 0;

	RID body_create() override { return RID::from_uint64(11); }

	Error body_set_event_listener(RID p_body, const Ref<PhysicsBodyEventListener3D> &p_listener) override {
		++listener_calls;
		return ERR_UNAVAILABLE;
	}
};

TEST_CASE("[PhysicsServer3D][Body events] A threaded backend without events receives no listener registration") {
	NoBodyEventsServer *backend = memnew(NoBodyEventsServer);
	PhysicsServer3DWrapMT server(backend, true);
	server.init();
	CHECK_FALSE(server.has_body_events());
	RigidBody3D *body = memnew(RigidBody3D);
	memdelete(body);
	server.finish();
	CHECK(backend->listener_calls == 0);
}
#endif // THREADS_ENABLED

class ComputedNodeServer : public PhysicsServer3DDummy {
public:
	const RID body_rid = RID::from_uint64(101);
	const RID authored_rid = RID::from_uint64(102);
	const RID shape_rid = RID::from_uint64(103);
	const RID mesh_rid = RID::from_uint64(104);
	const Transform3D shape_transform = Transform3D(Basis(), Vector3(1, 2, 3));
	Vector<RID> shape_slots;
	Vector<RID> freed;
	HashSet<RID> claimed;
	RID mesh_instance;
	Vector<RID> instance_changes;
	bool freed_while_bound = false;
	int added_shapes = 0;
	int removed_shapes = 0;
	int shape_writes = 0;
	int shape_claims = 0;
	int mesh_claims = 0;

	RID body_create() override { return body_rid; }
	RID box_shape_create() override { return authored_rid; }
	int body_get_shape_count(RID p_body) const override { return shape_slots.size(); }
	RID body_get_shape(RID p_body, int p_index) const override { return shape_slots[p_index]; }
	Transform3D body_get_shape_transform(RID p_body, int p_index) const override { return shape_transform; }
	void body_add_shape(RID p_body, RID p_shape, const Transform3D &p_transform, bool p_disabled) override { added_shapes++; }
	void body_remove_shape(RID p_body, int p_index) override {
		removed_shapes++;
		shape_slots.remove_at(p_index);
	}
	void body_set_shape_transform(RID p_body, int p_index, const Transform3D &p_transform) override { shape_writes++; }
	void body_set_shape_disabled(RID p_body, int p_index, bool p_disabled) override { shape_writes++; }

	Error shape_claim(RID p_shape) override {
		shape_claims++;
		if (p_shape != shape_rid || claimed.has(p_shape)) {
			return ERR_INVALID_PARAMETER;
		}
		claimed.insert(p_shape);
		return OK;
	}
	Error mesh_claim(RID p_mesh) override {
		mesh_claims++;
		if (p_mesh != mesh_rid || claimed.has(p_mesh)) {
			return ERR_INVALID_PARAMETER;
		}
		claimed.insert(p_mesh);
		return OK;
	}
	Error mesh_set_instance(RID p_mesh, RID p_instance) override {
		if (p_mesh != mesh_rid || !claimed.has(p_mesh)) {
			return ERR_INVALID_PARAMETER;
		}
		mesh_instance = p_instance;
		instance_changes.push_back(p_instance);
		return OK;
	}
	void free_rid(RID p_rid) override {
		if (p_rid == mesh_rid && mesh_instance.is_valid()) {
			freed_while_bound = true;
		}
		claimed.erase(p_rid);
		freed.push_back(p_rid);
	}
};

TEST_CASE("[PhysicsServer3D][Body events] A computed shape adopts its slot without replaying geometry") {
	bool parent_first = false;
	bool generated = true;
	SUBCASE("Claimed shape, parent first") {
		parent_first = true;
	}
	SUBCASE("Claimed shape, child first") {}
	SUBCASE("Authored shape keeps its resource RID") {
		generated = false;
	}

	ComputedNodeServer server;
	Ref<BoxShape3D> authored;
	authored.instantiate();
	StaticBody3D *body = memnew(StaticBody3D);
	const RID represented_shape = generated ? server.shape_rid : server.authored_rid;
	server.shape_slots.push_back(represented_shape);
	if (generated) {
		CHECK(server.shape_claim(represented_shape) == OK);
	}
	ComputedCollisionShape3D *node = memnew(ComputedCollisionShape3D(authored, generated ? represented_shape : RID()));
	CHECK(node->adopt_body_shape(*body, 0, !generated) == OK);
	body->add_child(node);

	CHECK(node->get_authored_shape().ptr() == authored.ptr());
	CHECK(node->get_shape_index() == 0);
	CHECK(node->get_transform() == server.shape_transform);
	const uint32_t owner = body->shape_find_owner(0);
	CHECK(body->shape_owner_get_owner(owner) == node);
	CHECK(body->shape_owner_get_shape(owner, 0).is_null());
	CHECK(body->is_shape_owner_disabled(owner) == !generated);
	CHECK(server.added_shapes == 0);
	CHECK(server.removed_shapes == 0);
	CHECK(server.shape_writes == 0);

	if (!parent_first) {
		memdelete(node);
		List<uint32_t> owners;
		body->get_shape_owners(&owners);
		CHECK(owners.is_empty());
		CHECK(server.shape_slots.is_empty());
	}
	memdelete(body);
	CHECK(server.removed_shapes == 1);
	CHECK(server.claimed.is_empty());
	CHECK(server.shape_claims == int(generated));
	Vector<RID> expected = generated ? Vector<RID>{ represented_shape, server.body_rid } : Vector<RID>{ server.body_rid };
	CHECK(server.freed == expected);
	authored.unref();
	expected.push_back(server.authored_rid);
	CHECK(server.freed == expected);
}

TEST_CASE("[PhysicsServer3D][Body events] Unparented computed nodes release their claims once") {
	ComputedNodeServer server;
	CHECK(server.shape_claim(server.shape_rid) == OK);
	CHECK(server.mesh_claim(server.mesh_rid) == OK);
	ComputedCollisionShape3D *shape = memnew(ComputedCollisionShape3D(Ref<Shape3D>(), server.shape_rid));
	ComputedMesh3D *mesh = memnew(ComputedMesh3D(Ref<Mesh>(), server.mesh_rid));
	memdelete(shape);
	memdelete(mesh);
	const Vector<RID> expected = { server.shape_rid, server.mesh_rid };
	CHECK(server.freed == expected);
	CHECK(server.claimed.is_empty());
	CHECK(server.instance_changes.is_empty());
	CHECK(server.removed_shapes == 0);
}

TEST_CASE("[PhysicsServer3D][Body events] A computed owner follows server slot compaction") {
	ComputedNodeServer server;
	Ref<BoxShape3D> authored;
	authored.instantiate();
	CHECK(server.shape_claim(server.shape_rid) == OK);
	server.shape_slots = { server.authored_rid, server.shape_rid };

	StaticBody3D *body = memnew(StaticBody3D);
	ComputedCollisionShape3D *first = memnew(ComputedCollisionShape3D(authored, RID()));
	ComputedCollisionShape3D *second = memnew(ComputedCollisionShape3D(authored, server.shape_rid));
	CHECK(first->adopt_body_shape(*body, 0, true) == OK);
	CHECK(second->adopt_body_shape(*body, 1, false) == OK);
	body->add_child(first);
	body->add_child(second);
	CHECK(second->get_shape_index() == 1);
	CHECK(server.added_shapes == 0);
	CHECK(server.removed_shapes == 0);
	CHECK(server.shape_writes == 0);

	body->remove_child(first);
	CHECK(first->get_shape_index() == -1);
	CHECK(second->get_shape_index() == 0);
	CHECK(server.shape_slots.size() == 1);
	memdelete(first);
	CHECK(server.freed.is_empty());
	memdelete(body);
	CHECK(server.removed_shapes == 2);
	CHECK(server.claimed.is_empty());
	CHECK(server.shape_claims == 1);
}

TEST_CASE("[PhysicsServer3D][Body events] A computed mesh releases its instance binding before freeing its RID") {
	bool parent_first = false;
	SUBCASE("Parent first") {
		parent_first = true;
	}
	SUBCASE("Child first") {}

	ComputedNodeServer server;
	Ref<ArrayMesh> authored;
	authored.instantiate();
	Node3D *parent = memnew(Node3D);
	MeshInstance3D *original = memnew(MeshInstance3D);
	original->set_mesh(authored);
	parent->add_child(original);
	memdelete(original);

	CHECK(server.mesh_claim(server.mesh_rid) == OK);
	ComputedMesh3D *mesh = memnew(ComputedMesh3D(authored, server.mesh_rid));
	parent->add_child(mesh);
	CHECK(mesh->get_authored_mesh().ptr() == authored.ptr());
	CHECK(mesh->draw_claimed_mesh() == OK);
	const RID instance = mesh->get_instance();
	CHECK(instance.is_valid());
	CHECK(server.mesh_instance == instance);
	CHECK(server.instance_changes.size() == 1);
	CHECK(server.mesh_claims == 1);

	if (!parent_first) {
		memdelete(mesh);
	}
	memdelete(parent);
	const Vector<RID> bindings = { instance, RID() };
	const Vector<RID> freed_meshes = { server.mesh_rid };
	CHECK(server.instance_changes == bindings);
	CHECK(server.freed == freed_meshes);
	CHECK_FALSE(server.freed_while_bound);
	CHECK(server.claimed.is_empty());
}

class AdoptionScene {
	Input input;
	InputMap input_map;
	DisplayServerHeadless display;
	AccessibilityServerDummy accessibility;
#ifndef PHYSICS_2D_DISABLED
	PhysicsServer2DDummy physics_2d;
#endif
#ifndef NAVIGATION_2D_DISABLED
	NavigationServer2D *navigation_2d = nullptr;
#endif
#ifndef NAVIGATION_3D_DISABLED
	NavigationServer3D *navigation_3d = nullptr;
#endif

public:
	SceneTree *tree = nullptr;

	AdoptionScene() {
#ifndef NAVIGATION_2D_DISABLED
		navigation_2d = NavigationServer2DManager::get_singleton()->new_default_server();
#endif
#ifndef NAVIGATION_3D_DISABLED
		navigation_3d = NavigationServer3DManager::get_singleton()->new_default_server();
#endif
		input_map.load_default();
		ThemeDB::get_singleton()->initialize_theme();
		tree = memnew(SceneTree);
		tree->initialize();
	}

	~AdoptionScene() {
		tree->finalize();
		memdelete(tree);
		ThemeDB::get_singleton()->finalize_theme();
#ifndef NAVIGATION_3D_DISABLED
		memdelete(navigation_3d);
#endif
#ifndef NAVIGATION_2D_DISABLED
		memdelete(navigation_2d);
#endif
	}
};

class AdoptionRecorder : public RecordingScript {
public:
	const RID piece = RID::from_uint64(800);
	const RID space = RID::from_uint64(801);
	const Transform3D pose = Transform3D(Basis(Vector3(0, 1, 0), 0.19), Vector3(3.125, 4.5, -2.75));
	const Vector3 velocity = Vector3(2, 3, 4);
	const Vector3 spin = Vector3(-1, 0, 1);
	HashMap<int, Variant> params;
	HashMap<int, Variant> state;

	AdoptionRecorder() {
		returns.insert("_body_create", RID::from_uint64(802));
		returns.insert("_space_create", space);
		for (const char *method : { "_free_rid", "_space_set_active", "_area_set_param", "_body_attach_object_instance_id", "_body_set_mode", "_body_set_state_sync_callback", "_body_set_state", "_body_set_space", "_body_set_ray_pickable" }) {
			returns.insert(method, Variant());
		}
		returns.insert("_body_claim", int(OK));
		returns.insert("_body_set_event_listener", int(OK));
		returns.insert("_body_set_material", int(OK));
		returns.insert("_body_set_param", Variant());
		returns.insert("_body_get_mode", int(PS3DE::BODY_MODE_RIGID));
		returns.insert("_body_get_param", Variant());
		returns.insert("_body_get_state", Variant());
		returns.insert("_body_get_space", space);
		returns.insert("_body_get_collision_layer", 8);
		returns.insert("_body_get_collision_mask", 11);
		returns.insert("_body_get_collision_priority", 2.5);
		returns.insert("_body_is_axis_locked", false);
		returns.insert("_body_get_max_contacts_reported", 6);
		returns.insert("_body_is_omitting_force_integration", true);
		returns.insert("_body_is_continuous_collision_detection_enabled", true);
		params.insert(PS3DE::BODY_PARAM_MASS, 12.5);
		params.insert(PS3DE::BODY_PARAM_INERTIA, Vector3(11, 12, 13));
		params.insert(PS3DE::BODY_PARAM_CENTER_OF_MASS, Vector3(0, 0.25, 0));
		params.insert(PS3DE::BODY_PARAM_GRAVITY_SCALE, 2.0);
		params.insert(PS3DE::BODY_PARAM_LINEAR_DAMP, 3.0);
		params.insert(PS3DE::BODY_PARAM_ANGULAR_DAMP, 4.0);
		params.insert(PS3DE::BODY_PARAM_LINEAR_DAMP_MODE, int(RigidBody3D::DAMP_MODE_REPLACE));
		params.insert(PS3DE::BODY_PARAM_ANGULAR_DAMP_MODE, int(RigidBody3D::DAMP_MODE_COMBINE));
		state.insert(PS3DE::BODY_STATE_TRANSFORM, pose);
		state.insert(PS3DE::BODY_STATE_LINEAR_VELOCITY, velocity);
		state.insert(PS3DE::BODY_STATE_ANGULAR_VELOCITY, spin);
		state.insert(PS3DE::BODY_STATE_SLEEPING, true);
		state.insert(PS3DE::BODY_STATE_CAN_SLEEP, false);
	}

	Variant callp(const StringName &p_method, const Variant **p_args, int p_argcount, Callable::CallError &r_error) override {
		const Variant result = RecordingScript::callp(p_method, p_args, p_argcount, r_error);
		if (p_argcount == 2) {
			if (p_method == "_body_get_param") {
				const Variant *value = params.getptr(int(*p_args[1]));
				return value ? *value : Variant();
			}
			if (p_method == "_body_get_state") {
				const Variant *value = state.getptr(int(*p_args[1]));
				return value ? *value : Variant();
			}
			if (p_method == "_body_is_axis_locked") {
				return int(*p_args[1]) == PS3DE::BODY_AXIS_ANGULAR_Y;
			}
		}
		return result;
	}
};

struct BareRigidBody {
	static RigidBody3D *create() {
		return memnew(RigidBody3D(RigidBody3D::WithoutBody{}));
	}
};

TEST_CASE("[PhysicsServer3D][Body events] Adoption reads the piece and only registers it") {
	bool with_scratch = false;
	bool move_in_ready = false;
	SUBCASE("Bare sibling") {}
	SUBCASE("Scripted node with a scratch body") {
		with_scratch = true;
	}
	SUBCASE("A ready callback moves the piece") {
		move_in_ready = true;
	}

	ScriptedServer server;
	AdoptionRecorder *recorder = memnew(AdoptionRecorder);
	server.set_script_instance(recorder);
	AdoptionScene scene;
	Node3D *parent = memnew(Node3D);
	parent->set_transform(Transform3D(Basis(Vector3(1, 0, 0), 0.37), Vector3(-1.125, 2.5, 0.625)));
	scene.tree->get_root()->add_child(parent);
	RigidBody3D *original = memnew(RigidBody3D);
	parent->add_child(original);
	original->set_ray_pickable(false);
	original->set_visible(false);
	original->set_disable_mode(CollisionObject3D::DISABLE_MODE_KEEP_ACTIVE);
	original->set_process_mode(Node::PROCESS_MODE_ALWAYS);
	Ref<PhysicsMaterial> material;
	material.instantiate();
	original->set_physics_material_override(material);
	scene.tree->flush_transform_notifications();

	const RID scratch = with_scratch ? RID::from_uint64(803) : RID();
	RigidBody3D *node = nullptr;
	if (with_scratch) {
		recorder->returns.insert("_body_create", scratch);
		node = memnew(RigidBody3D);
	} else {
		node = BareRigidBody::create();
	}
	recorder->calls.clear();
	recorder->record_unimplemented = true;
	CHECK(server.body_claim(recorder->piece) == OK);
	Ref<PhysicsBodyEventListener3D> listener;
	listener.instantiate();
	const Error adoption = node->adopt_claimed_body(recorder->piece, *original, listener);
	CHECK(adoption == OK);
	if (adoption != OK) {
		memdelete(node);
		return;
	}
	const Transform3D game_pose = Transform3D(Basis(), Vector3(5, 6, 7));
	if (move_in_ready) {
		node->connect("ready", callable_mp(static_cast<Node3D *>(node), &Node3D::set_global_transform).bind(game_pose), Object::CONNECT_ONE_SHOT);
	}
	parent->add_child(node);
	scene.tree->flush_transform_notifications();

	CHECK(node->get_rid() == recorder->piece);
	CHECK(node->get_global_transform().is_equal_approx(move_in_ready ? game_pose : recorder->pose));
	CHECK(node->get_linear_velocity() == recorder->velocity);
	CHECK(node->get_angular_velocity() == recorder->spin);
	CHECK(node->get_mass() == 12.5);
	CHECK(node->get_inertia() == Vector3(11, 12, 13));
	CHECK(node->get_center_of_mass() == Vector3(0, 0.25, 0));
	CHECK(node->get_gravity_scale() == 2.0);
	CHECK(node->get_linear_damp_mode() == RigidBody3D::DAMP_MODE_REPLACE);
	CHECK(node->get_angular_damp_mode() == RigidBody3D::DAMP_MODE_COMBINE);
	CHECK(node->get_linear_damp() == 3.0);
	CHECK(node->get_angular_damp() == 4.0);
	CHECK(node->get_collision_layer() == 8);
	CHECK(node->get_collision_mask() == 11);
	CHECK(node->get_collision_priority() == 2.5);
	CHECK(node->get_axis_lock(PS3DE::BODY_AXIS_ANGULAR_Y));
	CHECK_FALSE(node->get_axis_lock(PS3DE::BODY_AXIS_LINEAR_X));
	CHECK(node->get_max_contacts_reported() == 6);
	CHECK(node->is_sleeping());
	CHECK_FALSE(node->is_able_to_sleep());
	CHECK(node->is_using_custom_integrator());
	CHECK(node->is_using_continuous_collision_detection());
	CHECK_FALSE(node->is_ray_pickable());
	CHECK_FALSE(node->is_visible());
	CHECK(node->get_process_mode() == Node::PROCESS_MODE_ALWAYS);
	CHECK(node->get_disable_mode() == CollisionObject3D::DISABLE_MODE_KEEP_ACTIVE);
	CHECK(node->get_physics_material_override() == material);

	const Vector<StringName> reads = { "_body_get_state", "_body_get_mode", "_body_get_param", "_body_get_space", "_body_get_collision_layer", "_body_get_collision_mask", "_body_get_collision_priority", "_body_is_axis_locked", "_body_get_max_contacts_reported", "_body_is_omitting_force_integration", "_body_is_continuous_collision_detection_enabled" };
	const Vector<StringName> registrations = { "_body_claim", "_body_set_event_listener", "_body_attach_object_instance_id", "_body_set_state_sync_callback" };
	const Array scratch_free = { scratch };
	const Array authored_move = { recorder->piece, int(PS3DE::BODY_STATE_TRANSFORM), node->get_global_transform() };
	Vector<StringName> observed_registrations;
	int scratch_frees = 0;
	int pose_writes = 0;
	for (const RecordedCall &call : recorder->calls) {
		INFO(call.method);
		if (reads.has(call.method)) {
			continue;
		}
		if (call.method == "_free_rid" && with_scratch && call.arguments == scratch_free) {
			scratch_frees++;
			continue;
		}
		if (call.method == "_body_set_state" && move_in_ready) {
			pose_writes++;
			CHECK(call.arguments == authored_move);
			continue;
		}
		CHECK(registrations.has(call.method));
		observed_registrations.push_back(call.method);
		CHECK(call.arguments.size() >= 1);
		if (!call.arguments.is_empty()) {
			CHECK(RID(call.arguments[0]) == recorder->piece);
		}
	}
	CHECK(observed_registrations == registrations);
	CHECK(scratch_frees == int(with_scratch));
	CHECK(pose_writes == int(move_in_ready));
}

class SplitServerScript : public AdoptionRecorder {
	uint64_t next_rid = 900;

public:
	HashMap<RID, Ref<PhysicsBodyEventListener3D>> listeners;
	HashMap<RID, Vector<RID>> slots;
	HashMap<RID, uint64_t> object_ids;
	HashSet<RID> offered;
	HashSet<RID> outstanding;
	HashSet<RID> game_owned;
	HashSet<RID> claims_unavailable;
	Vector<RID> released;
	Vector<RID> shape_claims;
	Vector<RID> mesh_claims;
	Vector<RID> shape_claim_attempts;
	Vector<RID> mesh_claim_attempts;
	Ref<ArrayMesh> render_mesh;
	RID mesh_instance;

	SplitServerScript() {
		for (const char *method : { "_box_shape_create", "_shape_set_data", "_shape_set_custom_solver_bias", "_shape_get_custom_solver_bias", "_body_add_shape", "_body_remove_shape", "_body_set_shape_transform", "_body_set_shape_disabled", "_body_get_shape_count", "_body_get_shape", "_body_get_shape_transform", "_body_get_object_instance_id", "_shape_claim", "_mesh_claim", "_mesh_set_instance" }) {
			returns.insert(method, Variant());
		}
	}

	Variant callp(const StringName &p_method, const Variant **p_args, int p_argcount, Callable::CallError &r_error) override {
		const Variant result = AdoptionRecorder::callp(p_method, p_args, p_argcount, r_error);
		if (p_method == "_body_create" || p_method == "_box_shape_create") {
			return RID::from_uint64(next_rid++);
		}
		if (p_argcount == 0) {
			return result;
		}
		const RID rid = *p_args[0];
		if (p_method == "_body_set_event_listener") {
			const Ref<PhysicsBodyEventListener3D> listener = *p_args[1];
			if (listener.is_valid()) {
				listeners.insert(rid, listener);
			} else {
				listeners.erase(rid);
			}
		} else if (p_method == "_body_attach_object_instance_id") {
			object_ids.insert(rid, uint64_t(*p_args[1]));
		} else if (p_method == "_body_get_object_instance_id") {
			const uint64_t *id = object_ids.getptr(rid);
			return id ? *id : uint64_t(0);
		} else if (p_method == "_body_add_shape") {
			slots[rid].push_back(RID(*p_args[1]));
		} else if (p_method == "_body_remove_shape") {
			const int index = *p_args[1];
			Vector<RID> *shapes = slots.getptr(rid);
			CHECK((shapes && index >= 0 && index < shapes->size()));
			if (shapes && index >= 0 && index < shapes->size()) {
				shapes->remove_at(index);
			}
		} else if (p_method == "_body_get_shape_count") {
			const Vector<RID> *shapes = slots.getptr(rid);
			return shapes ? shapes->size() : 0;
		} else if (p_method == "_body_get_shape") {
			const int index = *p_args[1];
			const Vector<RID> *shapes = slots.getptr(rid);
			return shapes && index >= 0 && index < shapes->size() ? (*shapes)[index] : RID();
		} else if (p_method == "_body_get_shape_transform") {
			return Transform3D();
		} else if (p_method == "_body_claim" || p_method == "_shape_claim" || p_method == "_mesh_claim") {
			if (p_method == "_shape_claim") {
				shape_claim_attempts.push_back(rid);
			} else if (p_method == "_mesh_claim") {
				mesh_claim_attempts.push_back(rid);
			}
			if (game_owned.has(rid) || outstanding.has(rid)) {
				return int(ERR_INVALID_PARAMETER);
			}
			if (claims_unavailable.has(rid)) {
				return int(ERR_UNAVAILABLE);
			}
			const bool available = offered.has(rid);
			CHECK(available);
			if (!available) {
				return int(ERR_INVALID_PARAMETER);
			}
			offered.erase(rid);
			outstanding.insert(rid);
			if (p_method == "_shape_claim") {
				shape_claims.push_back(rid);
			} else if (p_method == "_mesh_claim") {
				mesh_claims.push_back(rid);
			}
			return int(OK);
		} else if (p_method == "_mesh_set_instance") {
			CHECK(outstanding.has(rid));
			if (render_mesh.is_valid()) {
				const RID instance = *p_args[1];
				if (instance.is_valid()) {
					RS::get_singleton()->instance_set_base(instance, render_mesh->get_rid());
				} else if (mesh_instance.is_valid()) {
					RS::get_singleton()->instance_set_base(mesh_instance, RID());
				}
				mesh_instance = instance;
			}
			return int(OK);
		} else if (p_method == "_free_rid") {
			listeners.erase(rid);
			slots.erase(rid);
			object_ids.erase(rid);
			if (outstanding.has(rid)) {
				outstanding.erase(rid);
				released.push_back(rid);
			}
		}
		return result;
	}
};

class FactoryScript : public RecordingScript {
public:
	TypedArray<RigidBody3D> result;
	Callable on_create;

	FactoryScript() { returns.insert("_create_pieces", result); }

	Variant callp(const StringName &p_method, const Variant **p_args, int p_argcount, Callable::CallError &r_error) override {
		const Variant value = RecordingScript::callp(p_method, p_args, p_argcount, r_error);
		if (p_method != "_create_pieces") {
			return value;
		}
		const TypedArray<RigidBody3D> nodes = result;
		const Callable callback = on_create;
		if (callback.is_valid()) {
			callback.call();
		}
		return nodes;
	}
};

static Node3D *make_split_parent(AdoptionScene &p_scene) {
	Node3D *parent = memnew(Node3D);
	p_scene.tree->get_root()->add_child(parent);
	return parent;
}

static RigidBody3D *make_split_source(Node3D &p_parent) {
	RigidBody3D *source = memnew(RigidBody3D);
	p_parent.add_child(source);
	return source;
}

static Ref<PhysicsBodyEventListener3D> start_split(SplitServerScript &p_server, RID p_source, RID p_piece) {
	Ref<PhysicsBodyEventListener3D> listener = p_server.listeners[p_source];
	p_server.offered.insert(p_piece);
	listener->call("split_piece", p_source, p_source, 0.6);
	return listener;
}

static void check_no_shape_replay(const SplitServerScript &p_server) {
	for (const RecordedCall &call : p_server.calls) {
		INFO(call.method);
		CHECK(call.method != "_body_add_shape");
		CHECK(call.method != "_body_remove_shape");
		CHECK(call.method != "_body_clear_shapes");
		CHECK(call.method != "_body_set_shape");
		CHECK(call.method != "_body_set_shape_transform");
		CHECK(call.method != "_body_set_shape_disabled");
	}
}

TEST_CASE("[PhysicsServer3D][Body events] A computed piece keeps its source mesh look as surfaces are added") {
	ScriptedServer server;
	SplitServerScript *recorder = memnew(SplitServerScript);
	server.set_script_instance(recorder);
	AdoptionScene scene;
	Node3D *parent = make_split_parent(scene);
	RigidBody3D *source = make_split_source(*parent);
	Ref<BoxMesh> authored;
	authored.instantiate();

	MeshInstance3D *first_mesh = memnew(MeshInstance3D);
	first_mesh->set_mesh(authored);
	source->add_child(first_mesh);

	Ref<StandardMaterial3D> material;
	material.instantiate();
	Ref<StandardMaterial3D> overlay;
	overlay.instantiate();
	MeshInstance3D *selected_mesh = memnew(MeshInstance3D);
	selected_mesh->set_mesh(authored);
	selected_mesh->set_surface_override_material(0, material);
	selected_mesh->set_material_overlay(overlay);
	selected_mesh->set_visible(false);
	selected_mesh->set_layer_mask(1 << 6);
	selected_mesh->set_cast_shadows_setting(GeometryInstance3D::SHADOW_CASTING_SETTING_OFF);
	selected_mesh->set_gi_mode(GeometryInstance3D::GI_MODE_DISABLED);
	selected_mesh->set_transparency(0.25f);
	selected_mesh->set_visibility_range_begin(4.0f);
	selected_mesh->set_visibility_range_end(12.0f);
	selected_mesh->set_visibility_range_begin_margin(1.0f);
	selected_mesh->set_visibility_range_end_margin(2.0f);
	selected_mesh->set_visibility_range_fade_mode(GeometryInstance3D::VISIBILITY_RANGE_FADE_SELF);
	selected_mesh->set_sorting_offset(2.0f);
	selected_mesh->set_extra_cull_margin(1.0f);
	source->add_child(selected_mesh);

	recorder->render_mesh.instantiate();
	const Array surface = authored->surface_get_arrays(0);
	recorder->render_mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, surface);

	const RID body = source->get_rid();
	const RID piece_rid = RID::from_uint64(1001);
	const RID mesh_rid = RID::from_uint64(1002);
	const Ref<PhysicsBodyEventListener3D> listener = start_split(*recorder, body, piece_rid);
	recorder->offered.insert(mesh_rid);
	listener->call("split_piece", body, piece_rid, 0.4);
	listener->call("split_mesh", piece_rid, 0, mesh_rid, 1);
	listener->call("split_ended", body);

	REQUIRE(parent->get_child_count() == 2);
	RigidBody3D *piece = Object::cast_to<RigidBody3D>(parent->get_child(1));
	REQUIRE(piece != nullptr);
	REQUIRE(piece->get_child_count() == 1);
	ComputedMesh3D *mesh = Object::cast_to<ComputedMesh3D>(piece->get_child(0));
	REQUIRE(mesh != nullptr);
	CHECK(source->get_child_count() == 2);
	CHECK(mesh->get_authored_mesh() == authored);
	CHECK_FALSE(mesh->is_visible());
	CHECK(mesh->get_layer_mask() == selected_mesh->get_layer_mask());
	CHECK(mesh->get_cast_shadows_setting() == selected_mesh->get_cast_shadows_setting());
	CHECK(mesh->get_gi_mode() == selected_mesh->get_gi_mode());
	CHECK(mesh->get_transparency() == selected_mesh->get_transparency());
	CHECK(mesh->get_visibility_range_begin() == selected_mesh->get_visibility_range_begin());
	CHECK(mesh->get_visibility_range_end() == selected_mesh->get_visibility_range_end());
	CHECK(mesh->get_visibility_range_begin_margin() == selected_mesh->get_visibility_range_begin_margin());
	CHECK(mesh->get_visibility_range_end_margin() == selected_mesh->get_visibility_range_end_margin());
	CHECK(mesh->get_visibility_range_fade_mode() == selected_mesh->get_visibility_range_fade_mode());
	CHECK(mesh->get_sorting_offset() == selected_mesh->get_sorting_offset());
	CHECK(mesh->get_extra_cull_margin() == selected_mesh->get_extra_cull_margin());
	CHECK(mesh->get_material_overlay() == overlay);
	CHECK(selected_mesh->get_material_override().is_null());
	CHECK(mesh->get_material_override() == material);

	const RID instance = mesh->get_instance();
	const RID render_mesh = recorder->render_mesh->get_rid();
	RS::get_singleton()->sync();
	const RendererSceneCull::Instance *render_instance = RendererSceneCull::singleton->instance_owner.get_or_null(instance);
	REQUIRE(render_instance != nullptr);
	CHECK(render_instance->base == render_mesh);
	CHECK(render_instance->material_override == material->get_rid());
	CHECK(RS::get_singleton()->mesh_get_surface_count(render_mesh) == 1);
	int bindings = 0;
	for (const RecordedCall &call : recorder->calls) {
		if (call.method == "_mesh_set_instance") {
			++bindings;
		}
	}
	CHECK(bindings == 1);

	recorder->calls.clear();
	recorder->render_mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, surface);
	RS::get_singleton()->sync();
	CHECK(RS::get_singleton()->mesh_get_surface_count(render_mesh) == 2);
	CHECK(render_instance->base == render_mesh);
	CHECK(render_instance->material_override == material->get_rid());
	CHECK(recorder->mesh_instance == instance);
	CHECK(recorder->mesh_claims == Vector<RID>{ mesh_rid });
	CHECK(recorder->calls.is_empty());
}

TEST_CASE("[PhysicsServer3D][Body events] A keeper retains an unfamiliar shape without claiming it") {
	ScriptedServer server;
	SplitServerScript *recorder = memnew(SplitServerScript);
	server.set_script_instance(recorder);
	AdoptionScene scene;
	RigidBody3D *source = make_split_source(*make_split_parent(scene));
	CollisionShape3D *kept = memnew(CollisionShape3D);
	Ref<BoxShape3D> authored;
	authored.instantiate();
	kept->set_shape(authored);
	source->add_child(kept);

	const RID body = source->get_rid();
	const RID unfamiliar = RID::from_uint64(1001);
	recorder->slots[body] = { unfamiliar };
	recorder->offered.insert(unfamiliar);
	recorder->calls.clear();

	const Ref<PhysicsBodyEventListener3D> listener = recorder->listeners[body];
	listener->call("split_piece", body, body, 1.0);
	listener->call("split_shape", body, 0, unfamiliar, 0);
	listener->call("split_ended", body);

	CHECK(recorder->shape_claims.is_empty());
	CHECK(recorder->released.is_empty());
	CHECK(recorder->offered.has(unfamiliar));
	CHECK(server.body_get_shape_count(body) == 1);
	CHECK(server.body_get_shape(body, 0) == unfamiliar);
	CHECK(source->shape_owner_get_owner(source->shape_find_owner(0)) == kept);
	check_no_shape_replay(*recorder);
}

TEST_CASE("[PhysicsServer3D][Body events] Game-owned split geometry stays on the piece without computed nodes") {
	ScriptedServer server;
	SplitServerScript *recorder = memnew(SplitServerScript);
	server.set_script_instance(recorder);
	AdoptionScene scene;
	Node3D *parent = make_split_parent(scene);
	RigidBody3D *source = make_split_source(*parent);
	Ref<BoxShape3D> authored_shape;
	authored_shape.instantiate();

	const RID body = source->get_rid();
	const RID piece = RID::from_uint64(1001);
	const RID shape = authored_shape->get_rid();
	const RID mesh = RID::from_uint64(1031);
	server.body_add_shape(body, shape, Transform3D(), false);
	recorder->slots[body].clear();
	recorder->slots[piece] = { shape };
	recorder->game_owned.insert(shape);
	recorder->game_owned.insert(mesh);
	recorder->calls.clear();

	const Ref<PhysicsBodyEventListener3D> listener = start_split(*recorder, body, piece);
	listener->call("split_piece", body, piece, 0.4);
	listener->call("split_shape", piece, 0, shape, 0);
	listener->call("split_mesh", piece, 0, mesh, -1);
	listener->call("split_ended", body);

	REQUIRE(parent->get_child_count() == 2);
	RigidBody3D *daughter = Object::cast_to<RigidBody3D>(parent->get_child(1));
	REQUIRE(daughter != nullptr);
	CHECK(daughter->get_rid() == piece);
	CHECK(daughter->get_child_count() == 0);
	CHECK(server.body_get_shape_count(piece) == 1);
	CHECK(server.body_get_shape(piece, 0) == shape);
	CHECK(recorder->shape_claim_attempts == Vector<RID>{ shape });
	CHECK(recorder->mesh_claim_attempts == Vector<RID>{ mesh });
	CHECK(recorder->shape_claims.is_empty());
	CHECK(recorder->mesh_claims.is_empty());
	CHECK(recorder->outstanding.has(piece));
	CHECK(recorder->released.is_empty());
	check_no_shape_replay(*recorder);

	memdelete(daughter);
	CHECK(recorder->released == Vector<RID>{ piece });
	for (const RecordedCall &call : recorder->calls) {
		CHECK(call.method != "_mesh_set_instance");
		if (call.method == "_free_rid") {
			CHECK(RID(call.arguments[0]) == piece);
		}
	}
}

TEST_CASE("[PhysicsServer3D][Body events] An unavailable split geometry claim discards the piece") {
	bool is_mesh = false;
	SUBCASE("Shape") {}
	SUBCASE("Mesh") {
		is_mesh = true;
	}

	ScriptedServer server;
	SplitServerScript *recorder = memnew(SplitServerScript);
	server.set_script_instance(recorder);
	AdoptionScene scene;
	Node3D *parent = make_split_parent(scene);
	RigidBody3D *source = make_split_source(*parent);
	const RID body = source->get_rid();
	const RID piece = RID::from_uint64(1001);
	const RID geometry = RID::from_uint64(1021);
	recorder->claims_unavailable.insert(geometry);

	const Ref<PhysicsBodyEventListener3D> listener = start_split(*recorder, body, piece);
	listener->call("split_piece", body, piece, 0.4);
	ERR_PRINT_OFF;
	if (is_mesh) {
		listener->call("split_mesh", piece, 0, geometry, -1);
	} else {
		listener->call("split_shape", piece, 0, geometry, -1);
	}
	ERR_PRINT_ON;
	listener->call("split_ended", body);

	CHECK(parent->get_child_count() == 1);
	const Vector<RID> &attempts = is_mesh ? recorder->mesh_claim_attempts : recorder->shape_claim_attempts;
	CHECK(attempts == Vector<RID>{ geometry });
	CHECK(recorder->outstanding.is_empty());
	CHECK(recorder->released == Vector<RID>{ piece });
}

TEST_CASE("[PhysicsServer3D][Body events] A whole authored shape moves with its node and server slot") {
	ScriptedServer server;
	SplitServerScript *recorder = memnew(SplitServerScript);
	server.set_script_instance(recorder);
	AdoptionScene scene;
	Node3D *parent = make_split_parent(scene);
	RigidBody3D *source = make_split_source(*parent);
	CollisionShape3D *kept = memnew(CollisionShape3D);
	CollisionShape3D *whole = memnew(CollisionShape3D);
	Ref<BoxShape3D> kept_resource;
	Ref<BoxShape3D> whole_resource;
	kept_resource.instantiate();
	whole_resource.instantiate();
	kept->set_shape(kept_resource);
	whole->set_shape(whole_resource);
	whole->set_name("WholeHull");
	whole->set_disabled(true);
	source->add_child(kept);
	source->add_child(whole);

	const RID source_rid = source->get_rid();
	const RID piece_rid = RID::from_uint64(1001);
	recorder->slots[source_rid] = { kept_resource->get_rid() };
	recorder->slots[piece_rid] = { whole_resource->get_rid() };
	recorder->game_owned.insert(whole_resource->get_rid());
	recorder->calls.clear();
	Ref<PhysicsBodyEventListener3D> listener = start_split(*recorder, source_rid, piece_rid);
	listener->call("split_shape", source_rid, 0, kept_resource->get_rid(), 0);
	listener->call("split_piece", source_rid, piece_rid, 0.4);
	listener->call("split_shape", piece_rid, 0, whole_resource->get_rid(), 1);
	listener->call("split_ended", source_rid);
	scene.tree->flush_transform_notifications();

	RigidBody3D *piece = Object::cast_to<RigidBody3D>(whole->get_parent());
	REQUIRE(piece != nullptr);
	if (!piece) {
		return;
	}
	CHECK(piece->get_parent() == parent);
	CHECK(piece->get_rid() == piece_rid);
	CHECK(whole->get_name() == StringName("WholeHull"));
	CHECK(whole->is_disabled());
	CHECK(piece->shape_owner_get_owner(piece->shape_find_owner(0)) == whole);
	CHECK(source->shape_owner_get_owner(source->shape_find_owner(0)) == kept);
	CHECK(recorder->outstanding.has(piece_rid));
	CHECK(recorder->shape_claim_attempts == Vector<RID>{ whole_resource->get_rid() });
	CHECK(recorder->shape_claims.is_empty());
	check_no_shape_replay(*recorder);
}

TEST_CASE("[PhysicsServer3D][Body events] A second split moves an already owned computed shape") {
	ScriptedServer server;
	SplitServerScript *recorder = memnew(SplitServerScript);
	server.set_script_instance(recorder);
	AdoptionScene scene;
	Node3D *parent = make_split_parent(scene);
	RigidBody3D *source = make_split_source(*parent);
	const RID first = RID::from_uint64(1001);
	const RID second = RID::from_uint64(1002);
	const RID shape = RID::from_uint64(1021);
	recorder->offered.insert(shape);
	recorder->slots[first] = { shape };
	Ref<PhysicsBodyEventListener3D> listener = start_split(*recorder, source->get_rid(), first);
	listener->call("split_piece", source->get_rid(), first, 0.4);
	listener->call("split_shape", first, 0, shape, -1);
	listener->call("split_ended", source->get_rid());
	REQUIRE(parent->get_child_count() == 2);
	if (parent->get_child_count() != 2) {
		return;
	}
	RigidBody3D *first_node = Object::cast_to<RigidBody3D>(parent->get_child(1));
	REQUIRE((first_node && first_node->get_child_count() == 1));
	if (!first_node || first_node->get_child_count() != 1) {
		return;
	}
	const ObjectID shape_node_id = first_node->get_child(0)->get_instance_id();

	recorder->slots[first].clear();
	recorder->slots[second] = { shape };
	recorder->calls.clear();
	listener = start_split(*recorder, first, second);
	listener->call("split_piece", first, second, 0.4);
	listener->call("split_shape", second, 0, shape, 0);
	listener->call("split_ended", first);
	scene.tree->flush_transform_notifications();
	ComputedCollisionShape3D *computed = ObjectDB::get_instance<ComputedCollisionShape3D>(shape_node_id);
	REQUIRE(computed != nullptr);
	if (!computed) {
		return;
	}
	RigidBody3D *second_node = Object::cast_to<RigidBody3D>(computed->get_parent());
	REQUIRE(second_node != nullptr);
	if (second_node) {
		CHECK(second_node->get_rid() == second);
	}
	CHECK(computed->get_shape_index() == 0);
	const Vector<RID> attempts = { shape, shape };
	CHECK(recorder->shape_claim_attempts == attempts);
	CHECK(recorder->shape_claims.size() == 1);
	CHECK(recorder->outstanding.has(shape));
	CHECK(recorder->released.is_empty());
	check_no_shape_replay(*recorder);
}

TEST_CASE("[PhysicsServer3D][Body events] Declined pieces release mesh, shape, and body claims in that order") {
	ScriptedServer server;
	SplitServerScript *recorder = memnew(SplitServerScript);
	server.set_script_instance(recorder);
	AdoptionScene scene;
	Node3D *parent = make_split_parent(scene);
	RigidBody3D *source = make_split_source(*parent);
	FactoryScript *factory = memnew(FactoryScript);
	factory->result.push_back(Variant());
	source->set_script_instance(factory);
	const RID body = source->get_rid();
	const RID piece = RID::from_uint64(1001);
	const RID shape = RID::from_uint64(1021);
	const RID mesh = RID::from_uint64(1031);
	recorder->offered.insert(shape);
	recorder->offered.insert(mesh);
	recorder->slots[piece] = { shape };
	Ref<PhysicsBodyEventListener3D> listener = start_split(*recorder, body, piece);
	listener->call("split_piece", body, piece, 0.4);
	listener->call("split_shape", piece, 0, shape, -1);
	listener->call("split_mesh", piece, 0, mesh, -1);
	listener->call("split_ended", body);

	const Vector<RID> expected = { mesh, shape, piece };
	CHECK(recorder->released == expected);
	CHECK(recorder->outstanding.is_empty());
	CHECK(parent->get_child_count() == 1);
	Array arguments;
	arguments.push_back(TypedArray<RID>{ piece });
	check_call(*factory, 0, "_create_pieces", arguments);
}

static void finish_test_split(const Ref<PhysicsBodyEventListener3D> &p_listener, RID p_source, RID p_piece) {
	p_listener->call("split_piece", p_source, p_piece, 0.4);
	p_listener->call("split_ended", p_source);
}

static void free_split_source(ObjectID p_id) {
	memdelete(ObjectDB::get_instance<RigidBody3D>(p_id));
}

static void queue_source_from_split_signal(const TypedArray<RigidBody3D> &p_pieces, ObjectID p_source) {
	CHECK(p_pieces.size() == 2);
	if (p_pieces.size() == 2) {
		const RigidBody3D *source = Object::cast_to<RigidBody3D>(p_pieces[0].get_validated_object());
		const RigidBody3D *piece = Object::cast_to<RigidBody3D>(p_pieces[1].get_validated_object());
		CHECK((source && source->get_instance_id() == p_source));
		CHECK((piece && piece->is_inside_tree()));
	}
	RigidBody3D *source = ObjectDB::get_instance<RigidBody3D>(p_source);
	REQUIRE(source != nullptr);
	source->queue_free();
}

TEST_CASE("[PhysicsServer3D][Body events] A split signal may queue the original for deletion after its pieces are in the tree") {
	ScriptedServer server;
	SplitServerScript *recorder = memnew(SplitServerScript);
	server.set_script_instance(recorder);
	AdoptionScene scene;
	Node3D *parent = make_split_parent(scene);
	RigidBody3D *source = make_split_source(*parent);
	const RID source_rid = source->get_rid();
	const ObjectID source_id = source->get_instance_id();
	CHECK(source->connect("split", callable_mp_static(&queue_source_from_split_signal).bind(source_id)) == OK);
	const RID piece = RID::from_uint64(1001);
	finish_test_split(start_split(*recorder, source_rid, piece), source_rid, piece);

	const RigidBody3D *queued_source = ObjectDB::get_instance<RigidBody3D>(source_id);
	REQUIRE(queued_source != nullptr);
	CHECK(queued_source->is_queued_for_deletion());
	scene.tree->process(0.0);

	CHECK(ObjectDB::get_instance(source_id) == nullptr);
	REQUIRE(parent->get_child_count() == 1);
	const RigidBody3D *sibling = Object::cast_to<RigidBody3D>(parent->get_child(0));
	REQUIRE(sibling != nullptr);
	CHECK(sibling->get_rid() == piece);
	CHECK_FALSE(recorder->listeners.has(source_rid));
	CHECK(recorder->listeners.has(piece));
	CHECK(recorder->outstanding.has(piece));
	CHECK(recorder->released.is_empty());
}

TEST_CASE("[PhysicsServer3D][Body events] A factory that frees the original leaves no claimed piece behind") {
	ScriptedServer server;
	SplitServerScript *recorder = memnew(SplitServerScript);
	server.set_script_instance(recorder);
	AdoptionScene scene;
	Node3D *parent = make_split_parent(scene);
	RigidBody3D *source = make_split_source(*parent);
	const RID source_rid = source->get_rid();
	const ObjectID source_id = source->get_instance_id();
	RigidBody3D *offer = memnew(RigidBody3D);
	const ObjectID offer_id = offer->get_instance_id();
	FactoryScript *factory = memnew(FactoryScript);
	factory->result.push_back(offer);
	factory->on_create = callable_mp_static(&free_split_source).bind(source_id);
	source->set_script_instance(factory);

	const RID piece = RID::from_uint64(1001);
	finish_test_split(start_split(*recorder, source_rid, piece), source_rid, piece);
	CHECK(ObjectDB::get_instance(source_id) == nullptr);
	CHECK(ObjectDB::get_instance(offer_id) == nullptr);
	CHECK(parent->get_child_count() == 0);
	CHECK(recorder->outstanding.is_empty());
	const Vector<RID> expected = { piece };
	CHECK(recorder->released == expected);
}

TEST_CASE("[PhysicsServer3D][Body events] Invalid factory entries fall back to bare piece nodes") {
	enum class BadOffer { PARENTED,
		IN_TREE,
		ADOPTED,
		DUPLICATE,
		SHAPE,
		POLYGON,
		TOO_FEW };
	BadOffer kind = BadOffer::PARENTED;
	SUBCASE("Already parented outside the tree") {}
	SUBCASE("Already in the tree") {
		kind = BadOffer::IN_TREE;
	}
	SUBCASE("Already adopted") {
		kind = BadOffer::ADOPTED;
	}
	SUBCASE("Same node twice") {
		kind = BadOffer::DUPLICATE;
	}
	SUBCASE("Has a CollisionShape3D") {
		kind = BadOffer::SHAPE;
	}
	SUBCASE("Has a CollisionPolygon3D") {
		kind = BadOffer::POLYGON;
	}
	SUBCASE("Returns too few entries") {
		kind = BadOffer::TOO_FEW;
	}

	ScriptedServer server;
	SplitServerScript *recorder = memnew(SplitServerScript);
	server.set_script_instance(recorder);
	AdoptionScene scene;
	Node3D *parent = make_split_parent(scene);
	RigidBody3D *source = make_split_source(*parent);
	const RID source_rid = source->get_rid();
	RigidBody3D *offer = memnew(RigidBody3D);
	const ObjectID offer_id = offer->get_instance_id();
	Node *off_tree_parent = nullptr;
	const RID previous = RID::from_uint64(1100);
	switch (kind) {
		case BadOffer::PARENTED:
			off_tree_parent = memnew(Node);
			off_tree_parent->add_child(offer);
			break;
		case BadOffer::IN_TREE:
			scene.tree->get_root()->add_child(offer);
			break;
		case BadOffer::ADOPTED: {
			recorder->offered.insert(previous);
			CHECK(server.body_claim(previous) == OK);
			Ref<PhysicsBodyEventListener3D> listener;
			listener.instantiate();
			CHECK(offer->adopt_claimed_body(previous, *source, listener) == OK);
		} break;
		case BadOffer::SHAPE:
			offer->add_child(memnew(CollisionShape3D));
			break;
		case BadOffer::POLYGON:
			offer->add_child(memnew(CollisionPolygon3D));
			break;
		case BadOffer::DUPLICATE:
		case BadOffer::TOO_FEW:
			break;
	}

	FactoryScript *factory = memnew(FactoryScript);
	if (kind != BadOffer::TOO_FEW) {
		factory->result.push_back(offer);
	}
	if (kind == BadOffer::DUPLICATE) {
		factory->result.push_back(offer);
	}
	source->set_script_instance(factory);
	const RID first = RID::from_uint64(1001);
	const RID second = RID::from_uint64(1002);
	Ref<PhysicsBodyEventListener3D> listener = start_split(*recorder, source_rid, first);
	listener->call("split_piece", source_rid, first, 0.4);
	if (kind == BadOffer::DUPLICATE) {
		recorder->offered.insert(second);
		listener->call("split_piece", source_rid, second, 0.1);
	}
	ERR_PRINT_OFF;
	listener->call("split_ended", source_rid);
	ERR_PRINT_ON;

	const int expected_count = kind == BadOffer::DUPLICATE ? 3 : 2;
	CHECK(parent->get_child_count() == expected_count);
	if (parent->get_child_count() >= 2) {
		RigidBody3D *first_node = Object::cast_to<RigidBody3D>(parent->get_child(1));
		REQUIRE(first_node != nullptr);
		if (first_node) {
			CHECK(first_node->get_rid() == first);
			CHECK((first_node->get_instance_id() == offer_id) == (kind == BadOffer::DUPLICATE));
		}
	}
	if (kind == BadOffer::DUPLICATE && parent->get_child_count() == 3) {
		RigidBody3D *second_node = Object::cast_to<RigidBody3D>(parent->get_child(2));
		REQUIRE(second_node != nullptr);
		if (second_node) {
			CHECK(second_node->get_rid() == second);
			CHECK(second_node->get_instance_id() != offer_id);
		}
	}
	offer = ObjectDB::get_instance<RigidBody3D>(offer_id);
	if (offer && !offer->get_parent()) {
		memdelete(offer);
	}
	memdelete(off_tree_parent);
}

TEST_CASE("[PhysicsServer3D][Body events] Mesh exchange keeps an authored child at its global position") {
	ScriptedServer server;
	SplitServerScript *recorder = memnew(SplitServerScript);
	server.set_script_instance(recorder);
	AdoptionScene scene;
	Node3D *parent = make_split_parent(scene);
	parent->set_position(Vector3(2, 3, 4));
	RigidBody3D *source = make_split_source(*parent);
	Ref<BoxMesh> authored_mesh;
	authored_mesh.instantiate();
	MeshInstance3D *authored = memnew(MeshInstance3D);
	authored->set_mesh(authored_mesh);
	authored->set_position(Vector3(1, 0, 0));
	source->add_child(authored);
	authored->set_owner(parent);
	Node3D *marker = memnew(Node3D);
	marker->set_position(Vector3(0, 2, 0));
	authored->add_child(marker);
	marker->set_owner(parent);
	const ObjectID marker_id = marker->get_instance_id();
	const ObjectID old_id = authored->get_instance_id();
	const Vector3 position = marker->get_global_position();

	const RID body = source->get_rid();
	const RID mesh_rid = RID::from_uint64(1001);
	recorder->offered.insert(mesh_rid);
	const Ref<PhysicsBodyEventListener3D> listener = recorder->listeners[body];
	listener->call("mesh_changed", body, 0, mesh_rid);

	CHECK(ObjectDB::get_instance(old_id) == nullptr);
	REQUIRE(source->get_child_count() == 1);
	ComputedMesh3D *computed = Object::cast_to<ComputedMesh3D>(source->get_child(0));
	REQUIRE(computed != nullptr);
	CHECK(computed->get_transform() == Transform3D());
	CHECK(computed->get_owner() == parent);
	marker = ObjectDB::get_instance<Node3D>(marker_id);
	REQUIRE(marker != nullptr);
	CHECK(marker->get_parent() == computed);
	CHECK(marker->get_owner() == parent);
	CHECK(marker->get_global_position().is_equal_approx(position));
}

TEST_CASE("[PhysicsServer3D][Body events] Shape change replaces the node while keeping the authored slot") {
	ScriptedServer server;
	SplitServerScript *recorder = memnew(SplitServerScript);
	server.set_script_instance(recorder);
	AdoptionScene scene;
	RigidBody3D *source = make_split_source(*make_split_parent(scene));
	CollisionShape3D *authored = memnew(CollisionShape3D);
	Ref<BoxShape3D> resource;
	resource.instantiate();
	authored->set_shape(resource);
	authored->set_name("OriginalShape");
	authored->set_disabled(true);
	source->add_child(authored);
	Node3D *marker = memnew(Node3D);
	const Transform3D marker_transform(Basis(), Vector3(1, 2, 3));
	marker->set_transform(marker_transform);
	authored->add_child(marker);
	const ObjectID marker_id = marker->get_instance_id();
	const ObjectID old_id = authored->get_instance_id();
	recorder->calls.clear();
	Ref<PhysicsBodyEventListener3D> listener = recorder->listeners[source->get_rid()];
	listener->call("shape_changed", source->get_rid(), 0);
	listener->call("shape_changed", source->get_rid(), 0);

	CHECK(ObjectDB::get_instance(old_id) == nullptr);
	REQUIRE(source->get_child_count() == 1);
	if (source->get_child_count() == 1) {
		ComputedCollisionShape3D *computed = Object::cast_to<ComputedCollisionShape3D>(source->get_child(0));
		REQUIRE(computed != nullptr);
		if (computed) {
			CHECK(computed->get_name() == StringName("OriginalShape"));
			CHECK(computed->get_shape_index() == 0);
			CHECK(computed->get_authored_shape().ptr() == resource.ptr());
			marker = ObjectDB::get_instance<Node3D>(marker_id);
			REQUIRE(marker != nullptr);
			CHECK(marker->get_parent() == computed);
			CHECK(marker->get_transform() == marker_transform);
		}
	}
	const uint32_t owner_id = source->shape_find_owner(0);
	CHECK(source->is_shape_owner_disabled(owner_id));
	CHECK(recorder->shape_claims.is_empty());
	check_no_shape_replay(*recorder);
}

#ifdef MODULE_GDSCRIPT_ENABLED
static Ref<GDScript> make_split_ready_script(bool p_free_source) {
	GDScriptLanguage::get_singleton()->init();
	Ref<GDScript> script = memnew(GDScript);
	if (p_free_source) {
		script->set_source_code(R"(
extends RigidBody3D

func _ready() -> void:
	var source: RigidBody3D = get_meta("source")
	source.free()
)");
	} else {
		script->set_source_code(R"(
extends RigidBody3D

func _ready() -> void:
	global_position = Vector3(8, 9, 10)
)");
	}
	const Error error = script->reload();
	CHECK(error == OK);
	return error == OK ? script : Ref<GDScript>();
}

TEST_CASE("[PhysicsServer3D][Body events] The returned node's GDScript ready runs on the claimed piece") {
	bool free_source = false;
	SUBCASE("Move the piece") {}
	SUBCASE("Free the original") {
		free_source = true;
	}

	ScriptedServer server;
	SplitServerScript *recorder = memnew(SplitServerScript);
	server.set_script_instance(recorder);
	AdoptionScene scene;
	Node3D *parent = make_split_parent(scene);
	RigidBody3D *source = make_split_source(*parent);
	const RID source_rid = source->get_rid();
	const ObjectID source_id = source->get_instance_id();
	const Ref<GDScript> script = make_split_ready_script(free_source);
	REQUIRE(script.is_valid());
	if (script.is_null()) {
		return;
	}
	RigidBody3D *offer = memnew(RigidBody3D);
	const ObjectID offer_id = offer->get_instance_id();
	offer->set_script(script);
	offer->set_meta("source", source);
	FactoryScript *factory = memnew(FactoryScript);
	factory->result.push_back(offer);
	source->set_script_instance(factory);
	scene.tree->flush_transform_notifications();
	recorder->calls.clear();

	const RID piece = RID::from_uint64(1001);
	finish_test_split(start_split(*recorder, source_rid, piece), source_rid, piece);
	scene.tree->flush_transform_notifications();
	offer = ObjectDB::get_instance<RigidBody3D>(offer_id);
	REQUIRE(offer != nullptr);
	if (!offer) {
		return;
	}
	CHECK(offer->get_parent() == parent);
	CHECK(offer->get_rid() == piece);
	CHECK(recorder->outstanding.has(piece));
	if (free_source) {
		CHECK(ObjectDB::get_instance(source_id) == nullptr);
		CHECK(parent->get_child_count() == 1);
	} else {
		CHECK(offer->get_global_position() == Vector3(8, 9, 10));
		int moves = 0;
		for (const RecordedCall &call : recorder->calls) {
			if (call.method == "_body_set_state" && call.arguments.size() == 3 && RID(call.arguments[0]) == piece) {
				CHECK(Transform3D(call.arguments[2]).origin == Vector3(8, 9, 10));
				moves++;
			}
		}
		CHECK(moves == 1);
	}
}

#ifdef TOOLS_ENABLED
TEST_CASE("[PhysicsServer3D][Body events] GDScript rejects the wrong crumbled override signature") {
	GDScriptLanguage::get_singleton()->init();
	Ref<GDScript> script = memnew(GDScript);
	script->set_source_code(R"(
extends RigidBody3D

func _crumbled(_positions: PackedVector3Array, _masses: PackedFloat64Array, _emptied: bool) -> void:
	pass
)");
	ERR_PRINT_OFF;
	const Error error = script->reload();
	ERR_PRINT_ON;
	CHECK(error == ERR_PARSE_ERROR);
}
#endif // TOOLS_ENABLED

TEST_CASE("[PhysicsServer3D][Body events] Persistent scene connections hear split and crumbled") {
	ScriptedServer server;
	SplitServerScript *recorder = memnew(SplitServerScript);
	server.set_script_instance(recorder);
	AdoptionScene scene;
	GDScriptLanguage::get_singleton()->init();
	Ref<GDScript> script = memnew(GDScript);
	script->set_source_code(R"(
extends RigidBody3D

var events: Array[String] = []
var pieces_stand := false
var received_crumbs := false

func on_split(pieces: Array[RigidBody3D]) -> void:
	events.append("split")
	pieces_stand = pieces.size() == 2 and pieces[0] == self and pieces[1].is_inside_tree()

func _crumbled(positions: PackedVector3Array, masses: PackedFloat32Array, emptied: bool) -> void:
	events.append("override")
	received_crumbs = positions == PackedVector3Array([Vector3(1, 2, 3)]) and masses == PackedFloat32Array([0.75]) and emptied

func on_crumbled(positions: PackedVector3Array, masses: PackedFloat32Array, emptied: bool) -> void:
	events.append("crumbled")
	received_crumbs = received_crumbs and positions == PackedVector3Array([Vector3(1, 2, 3)]) and masses == PackedFloat32Array([0.75]) and emptied
)");
	const Error parse = script->reload();
	REQUIRE(parse == OK);
	if (parse != OK) {
		return;
	}
	RigidBody3D *saved = memnew(RigidBody3D);
	saved->set_script(script);
	CHECK(saved->connect("split", Callable(saved, "on_split"), Object::CONNECT_PERSIST) == OK);
	CHECK(saved->connect("crumbled", Callable(saved, "on_crumbled"), Object::CONNECT_PERSIST) == OK);
	Ref<PackedScene> packed;
	packed.instantiate();
	const Error packed_result = packed->pack(saved);
	memdelete(saved);
	REQUIRE(packed_result == OK);
	if (packed_result != OK) {
		return;
	}
	Node *instance = packed->instantiate();
	RigidBody3D *source = Object::cast_to<RigidBody3D>(instance);
	if (!source) {
		memdelete(instance);
		FAIL("The stored scene did not instantiate its rigid body.");
		return;
	}
	Node3D *parent = make_split_parent(scene);
	parent->add_child(source);
	const RID source_rid = source->get_rid();
	const RID piece = RID::from_uint64(1001);
	Ref<PhysicsBodyEventListener3D> listener = start_split(*recorder, source_rid, piece);
	finish_test_split(listener, source_rid, piece);
	listener->call("crumbled", source_rid, PackedVector3Array{ Vector3(1, 2, 3) }, PackedFloat32Array{ 0.75f }, true);

	const TypedArray<String> expected = { "split", "override", "crumbled" };
	const Array events = source->get("events");
	CHECK(events == expected);
	CHECK(bool(source->get("pieces_stand")));
	CHECK(bool(source->get("received_crumbs")));
	CHECK(source->is_queued_for_deletion());
}
#endif // MODULE_GDSCRIPT_ENABLED

class SplitOnUnparent : public Node {
	GDSOFTCLASS(SplitOnUnparent, Node);

protected:
	void _notification(int p_what) {
		if (p_what == NOTIFICATION_UNPARENTED) {
			report_split.call();
		}
	}

public:
	Callable report_split;
};

class BodyEventOrderProbe : public Object {
	GDSOFTCLASS(BodyEventOrderProbe, Object);

public:
	Vector<StringName> events;
	void split(const TypedArray<RigidBody3D> &p_pieces) { events.push_back("split"); }
	void crumbled(const PackedVector3Array &p_positions, const PackedFloat32Array &p_masses, bool p_emptied) { events.push_back("crumbled"); }
};

TEST_CASE("[PhysicsServer3D][Body events] A busy parent defers only the sibling insertion") {
	ScriptedServer server;
	SplitServerScript *recorder = memnew(SplitServerScript);
	server.set_script_instance(recorder);
	AdoptionScene scene;
	Node3D *parent = make_split_parent(scene);
	RigidBody3D *source = make_split_source(*parent);
	const RID source_rid = source->get_rid();
	const RID piece = RID::from_uint64(1001);
	BodyEventOrderProbe probe;
	CHECK(source->connect("split", callable_mp(&probe, &BodyEventOrderProbe::split)) == OK);
	CHECK(source->connect("crumbled", callable_mp(&probe, &BodyEventOrderProbe::crumbled)) == OK);
	const Ref<PhysicsBodyEventListener3D> source_listener = start_split(*recorder, source_rid, piece);
	SplitOnUnparent *trigger = memnew(SplitOnUnparent);
	trigger->report_split = callable_mp_static(&finish_test_split).bind(source_listener, source_rid, piece);
	parent->add_child(trigger);
	// add_child reports that the parent is blocked during remove_child's notification.
	ERR_PRINT_OFF;
	parent->remove_child(trigger);
	ERR_PRINT_ON;
	memdelete(trigger);
	CHECK(parent->get_child_count() == 1);
	CHECK(recorder->outstanding.has(piece));
	CHECK(recorder->listeners.has(piece));
	source_listener->call("crumbled", source_rid, PackedVector3Array(), PackedFloat32Array(), false);
	CHECK(probe.events.is_empty());
	const RID mesh = RID::from_uint64(1031);
	recorder->offered.insert(mesh);
	if (const Ref<PhysicsBodyEventListener3D> *listener = recorder->listeners.getptr(piece)) {
		(*listener)->call("mesh_changed", piece, -1, mesh);
	}
	MessageQueue::get_singleton()->flush();
	CHECK(parent->get_child_count() == 2);
	CHECK(recorder->outstanding.has(piece));
	CHECK(recorder->outstanding.has(mesh));
	CHECK(recorder->released.is_empty());
	const Vector<StringName> order = { "split", "crumbled" };
	CHECK(probe.events == order);
}

#ifdef MODULE_GDSCRIPT_ENABLED
static void report_split_with_geometry(const Ref<PhysicsBodyEventListener3D> &p_listener, RID p_body, RID p_piece, RID p_keeper_shape, RID p_piece_shape, RID p_piece_mesh) {
	p_listener->call("split_shape", p_body, 0, p_keeper_shape, 0);
	p_listener->call("split_piece", p_body, p_piece, 0.4);
	p_listener->call("split_shape", p_piece, 0, p_piece_shape, 0);
	p_listener->call("split_mesh", p_piece, 0, p_piece_mesh, -1);
	p_listener->call("split_ended", p_body);
}

TEST_CASE("[PhysicsServer3D][Body events] GDScript sees a fully attached piece before the split signal") {
	bool deferred = false;
	bool free_piece = false;
	SUBCASE("Immediate attachment") {}
	SUBCASE("Busy parent") {
		deferred = true;
	}
	SUBCASE("The script frees the piece") {
		free_piece = true;
	}

	ScriptedServer server;
	SplitServerScript *recorder = memnew(SplitServerScript);
	server.set_script_instance(recorder);
	AdoptionScene scene;
	Node3D *parent = make_split_parent(scene);
	RigidBody3D *source = make_split_source(*parent);
	CollisionShape3D *keeper = memnew(CollisionShape3D);
	Ref<BoxShape3D> keeper_shape;
	keeper_shape.instantiate();
	keeper->set_shape(keeper_shape);
	source->add_child(keeper);

	GDScriptLanguage::get_singleton()->init();
	Ref<GDScript> script = memnew(GDScript);
	script->set_source_code(R"(
extends RigidBody3D

var event_server: PhysicsServer3D
var free_piece: bool
var calls: Array[String] = []
var piece_ready := false
var signal_count := 0
var mesh_indices := Vector2i(-1, -1)
var replacement_shape_ready := false
var replacement_mesh_ready := false

func _split_piece(piece: RID, _mass_share: float) -> void:
	if piece == get_rid():
		calls.append("keeper")
		return
	calls.append("piece")
	var piece_node := instance_from_id(event_server.body_get_object_instance_id(piece)) as RigidBody3D
	if piece_node == null or not piece_node.is_inside_tree():
		return
	piece_ready = (
		piece_node.get_rid() == piece
		and piece_node.get_child_count() == 2
		and piece_node.get_child(0) is ComputedCollisionShape3D
		and piece_node.get_child(1) is ComputedMesh3D
	)
	if free_piece:
		piece_node.free()

func _split_shape(piece: RID, _shape_idx: int, _shape: RID, _from_shape_idx: int) -> void:
	calls.append("keeper shape" if piece == get_rid() else "piece shape")

func _split_mesh(_piece: RID, mesh_idx: int, _mesh: RID, from_mesh_idx: int) -> void:
	calls.append("piece mesh")
	mesh_indices = Vector2i(mesh_idx, from_mesh_idx)

func _split_ended() -> void:
	calls.append("split ended")

func _shape_changed(shape_idx: int) -> void:
	calls.append("shape changed")
	replacement_shape_ready = shape_owner_get_owner(shape_find_owner(shape_idx)) is ComputedCollisionShape3D

func _mesh_changed(_mesh_idx: int, _mesh: RID) -> void:
	calls.append("mesh changed")
	replacement_mesh_ready = get_child(1) is ComputedMesh3D

func _crumbled(_positions: PackedVector3Array, _masses: PackedFloat32Array, _emptied: bool) -> void:
	calls.append("crumble override")

func on_split(pieces: Array[RigidBody3D]) -> void:
	calls.append("split signal")
	signal_count = pieces.size()

func on_crumbled(_positions: PackedVector3Array, _masses: PackedFloat32Array, _emptied: bool) -> void:
	calls.append("crumble signal")
)");
	REQUIRE(script->reload() == OK);
	source->set_script(script);
	source->set("event_server", &server);
	source->set("free_piece", free_piece);
	CHECK(source->connect("split", Callable(source, "on_split")) == OK);
	CHECK(source->connect("crumbled", Callable(source, "on_crumbled")) == OK);

	const RID body = source->get_rid();
	const RID piece = RID::from_uint64(1001);
	const RID shape = RID::from_uint64(1021);
	const RID mesh = RID::from_uint64(1031);
	const RID replacement_mesh = RID::from_uint64(1032);
	recorder->offered.insert(shape);
	recorder->offered.insert(mesh);
	recorder->offered.insert(replacement_mesh);
	recorder->slots[piece] = { shape };
	const Ref<PhysicsBodyEventListener3D> listener = start_split(*recorder, body, piece);
	const Array calls_before_split = source->get("calls");
	CHECK(calls_before_split.is_empty());

	const Callable report = callable_mp_static(&report_split_with_geometry).bind(listener, body, piece, keeper_shape->get_rid(), shape, mesh);
	if (deferred) {
		SplitOnUnparent *trigger = memnew(SplitOnUnparent);
		trigger->report_split = report;
		parent->add_child(trigger);
		ERR_PRINT_OFF;
		parent->remove_child(trigger);
		ERR_PRINT_ON;
		memdelete(trigger);
		CHECK(parent->get_child_count() == 1);
	} else {
		report.call();
		CHECK(bool(source->get("piece_ready")));
	}

	listener->call("shape_changed", body, 0);
	listener->call("mesh_changed", body, -1, replacement_mesh);
	listener->call("crumbled", body, PackedVector3Array(), PackedFloat32Array(), false);
	if (deferred) {
		const Array calls_before_attachment = source->get("calls");
		CHECK(calls_before_attachment.is_empty());
		MessageQueue::get_singleton()->flush();
	}
	const TypedArray<String> expected = { "keeper", "keeper shape", "piece", "piece shape", "piece mesh", "split ended", "split signal", "shape changed", "mesh changed", "crumble override", "crumble signal" };
	const Array calls = source->get("calls");
	CHECK(calls == expected);
	CHECK(bool(source->get("piece_ready")));
	CHECK(int(source->get("signal_count")) == (free_piece ? 1 : 2));
	const Vector2i mesh_indices = source->get("mesh_indices");
	CHECK(mesh_indices == Vector2i(0, -1));
	CHECK(bool(source->get("replacement_shape_ready")));
	CHECK(bool(source->get("replacement_mesh_ready")));
}
#endif // MODULE_GDSCRIPT_ENABLED

#ifdef MODULE_GODOT_PHYSICS_3D_ENABLED
class NativeSplitServer : public GodotPhysicsServer3D {
public:
	RID available_piece;
	HashMap<RID, Ref<PhysicsBodyEventListener3D>> listeners;

	NativeSplitServer() {
		init();
		set_active(true);
	}
	~NativeSplitServer() { finish(); }

	bool has_body_events() const override { return true; }

	Error body_claim(RID p_body) override {
		if (p_body.is_null() || p_body != available_piece) {
			return ERR_INVALID_PARAMETER;
		}
		available_piece = RID();
		return OK;
	}
	Error body_set_event_listener(RID p_body, const Ref<PhysicsBodyEventListener3D> &p_listener) override {
		listeners.insert(p_body, p_listener);
		return OK;
	}
	void free_rid(RID p_rid) override {
		listeners.erase(p_rid);
		GodotPhysicsServer3D::free_rid(p_rid);
	}
};

static bool same_vector_bits(const Vector3 &p_a, const Vector3 &p_b) {
	for (int i = 0; i < 3; i++) {
		if (std::memcmp(&p_a[i], &p_b[i], sizeof(real_t)) != 0) {
			return false;
		}
	}
	return true;
}

static bool same_transform_bits(const Transform3D &p_a, const Transform3D &p_b) {
	for (int i = 0; i < 3; i++) {
		if (!same_vector_bits(p_a.basis[i], p_b.basis[i])) {
			return false;
		}
	}
	return same_vector_bits(p_a.origin, p_b.origin);
}

TEST_CASE("[PhysicsServer3D][Body events] A scripted split preserves native motion for 300 ticks") {
	NativeSplitServer server;
	AdoptionScene scene;
	Node3D *parent = make_split_parent(scene);
	parent->set_transform(Transform3D(Basis(Vector3(0, 1, 0), 0.29), Vector3(-1.125, 0.25, 0.625)));
	RigidBody3D *source = make_split_source(*parent);
	const RID source_rid = source->get_rid();
	const RID node_space = source->get_world_3d()->get_space();
	const RID control_space = server.space_create();
	server.space_set_active(control_space, true);
	const PS3DE::AreaParameter params[] = { PS3DE::AREA_PARAM_GRAVITY, PS3DE::AREA_PARAM_GRAVITY_VECTOR, PS3DE::AREA_PARAM_LINEAR_DAMP, PS3DE::AREA_PARAM_ANGULAR_DAMP };
	for (PS3DE::AreaParameter param : params) {
		server.area_set_param(control_space, param, server.area_get_param(node_space, param));
	}

	const RID floor_shape = server.box_shape_create();
	server.shape_set_data(floor_shape, Vector3(8, 0.5, 8));
	const RID ball_shape = server.sphere_shape_create();
	server.shape_set_data(ball_shape, 0.4);
	const RID piece = server.body_create();
	const RID control = server.body_create();
	const RID node_floor = server.body_create();
	const RID control_floor = server.body_create();
	for (const RID floor : { node_floor, control_floor }) {
		server.body_set_mode(floor, PS3DE::BODY_MODE_STATIC);
		server.body_add_shape(floor, floor_shape);
		server.body_set_state(floor, PS3DE::BODY_STATE_TRANSFORM, Transform3D(Basis(), Vector3(0, -0.5, 0)));
		server.body_set_space(floor, floor == node_floor ? node_space : control_space);
	}
	const Transform3D start = Transform3D(Basis(Vector3(0, 1, 0), 0.14), Vector3(0.15, 3, 0.2));
	for (const RID ball : { piece, control }) {
		server.body_set_mode(ball, PS3DE::BODY_MODE_RIGID);
		server.body_add_shape(ball, ball_shape);
		server.body_set_state(ball, PS3DE::BODY_STATE_TRANSFORM, start);
		server.body_set_state(ball, PS3DE::BODY_STATE_LINEAR_VELOCITY, Vector3(0.2, 0, -0.15));
		server.body_set_state(ball, PS3DE::BODY_STATE_ANGULAR_VELOCITY, Vector3(0.1, 0.25, 0));
		server.body_set_space(ball, ball == piece ? node_space : control_space);
	}
	server.available_piece = piece;
	const Ref<PhysicsBodyEventListener3D> listener = server.listeners[source_rid];
	listener->call("split_piece", source_rid, source_rid, 0.6);
	finish_test_split(listener, source_rid, piece);
	scene.tree->flush_transform_notifications();
	CHECK(parent->get_child_count() == 2);
	CHECK(server.available_piece.is_null());

	for (int tick = 0; tick < 300; tick++) {
		INFO("tick ", tick + 1);
		server.step(real_t(1.0 / 60.0));
		server.sync();
		server.flush_queries();
		scene.tree->flush_transform_notifications();
		server.end_sync();
		CHECK(same_transform_bits(server.body_get_state(piece, PS3DE::BODY_STATE_TRANSFORM), server.body_get_state(control, PS3DE::BODY_STATE_TRANSFORM)));
		CHECK(same_vector_bits(server.body_get_state(piece, PS3DE::BODY_STATE_LINEAR_VELOCITY), server.body_get_state(control, PS3DE::BODY_STATE_LINEAR_VELOCITY)));
		CHECK(same_vector_bits(server.body_get_state(piece, PS3DE::BODY_STATE_ANGULAR_VELOCITY), server.body_get_state(control, PS3DE::BODY_STATE_ANGULAR_VELOCITY)));
	}
	const Transform3D end = server.body_get_state(control, PS3DE::BODY_STATE_TRANSFORM);
	CHECK(end.origin.y < 0.6);
	CHECK(end.origin.y > 0.3);

	memdelete(parent);
	if (server.available_piece.is_valid()) {
		server.free_rid(piece);
	}
	server.free_rid(control);
	server.free_rid(node_floor);
	server.free_rid(control_floor);
	server.free_rid(ball_shape);
	server.free_rid(floor_shape);
	server.free_rid(control_space);
}
#endif // MODULE_GODOT_PHYSICS_3D_ENABLED

} // namespace TestPhysicsBodyEvents3D

#endif // PHYSICS_3D_DISABLED
