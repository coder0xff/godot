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
#include "core/templates/hash_set.h"
#include "core/templates/vector.h"
#include "core/variant/array.h"
#include "scene/3d/mesh_instance_3d.h"
#include "scene/3d/physics/computed_collision_shape_3d.h"
#include "scene/3d/physics/computed_mesh_3d.h"
#include "scene/3d/physics/static_body_3d.h"
#include "scene/resources/3d/box_shape_3d.h"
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
	CHECK(p_server.mesh_set_instance(rid, RID()) == ERR_UNAVAILABLE);
	CHECK(p_server.mesh_get_surface_sources(rid).is_empty());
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
	const PackedStringArray sources = { "outside", "fresh" };
	recorder->returns.insert("_mesh_get_surface_sources", sources);

	PhysicsServer3DWrapMT server(backend, threaded);
	server.init();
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
	CHECK(server.mesh_get_surface_sources(mesh) == sources);
	CHECK(server.body_set_event_listener(body, Ref<PhysicsBodyEventListener3D>()) == OK);
	server.finish();

	CHECK(recorder->calls.size() == 9);
	check_call(*recorder, 1, "_body_set_event_listener", { body, listener }, !threaded);
	check_call(*recorder, 2, "_body_claim", { body }, !threaded);
	check_call(*recorder, 3, "_shape_claim", { shape }, !threaded);
	check_call(*recorder, 4, "_mesh_claim", { mesh }, !threaded);
	check_call(*recorder, 5, "_mesh_set_instance", { mesh, instance }, !threaded);
	check_call(*recorder, 6, "_mesh_get_surface_sources", { mesh }, !threaded);
	check_call(*recorder, 7, "_body_set_event_listener", { body, Ref<PhysicsBodyEventListener3D>() }, !threaded);
}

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
	PackedStringArray surface_sources;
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
	PackedStringArray mesh_get_surface_sources(RID p_mesh) const override {
		return p_mesh == mesh_rid && claimed.has(p_mesh) ? surface_sources : PackedStringArray();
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

TEST_CASE("[PhysicsServer3D][Body events] A computed mesh keeps its instance across content changes") {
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
	server.surface_sources = PackedStringArray{ "outside" };
	ComputedMesh3D *mesh = memnew(ComputedMesh3D(authored, server.mesh_rid));
	parent->add_child(mesh);
	CHECK(mesh->get_authored_mesh().ptr() == authored.ptr());
	CHECK(mesh->draw_claimed_mesh() == OK);
	const RID instance = mesh->get_instance();
	CHECK(instance.is_valid());
	CHECK(server.mesh_instance == instance);
	CHECK(server.mesh_get_surface_sources(server.mesh_rid).size() == 1);

	const PackedStringArray updated = { "outside", "fresh" };
	server.surface_sources = updated;
	CHECK(server.mesh_get_surface_sources(server.mesh_rid) == updated);
	CHECK(mesh->draw_claimed_mesh() == OK);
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

} // namespace TestPhysicsBodyEvents3D

#endif // PHYSICS_3D_DISABLED
