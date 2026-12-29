/**************************************************************************/
/*  test_voxelization_parameters_3d.cpp                                   */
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

TEST_FORCE_LINK(test_voxelization_parameters_3d)
#ifndef PHYSICS_3D_DISABLED

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/object/class_db.h"
#include "core/object/method_bind.h"
#include "core/object/script_instance.h"
#include "scene/3d/physics/collision_object_3d.h"
#include "scene/3d/physics/collision_shape_3d.h"
#include "scene/resources/3d/box_shape_3d.h"
#include "scene/resources/packed_scene.h"
#include "servers/physics_3d/physics_server_3d_extension.h"
#include "servers/physics_3d/physics_server_3d_manager.h"
#include "servers/physics_3d/physics_server_3d_wrap_mt.h"
#include "tests/test_utils.h"

#include <cstring>
#include <memory>

namespace TestVoxelizationParameters3D {

#ifndef DISABLE_DEPRECATED
// The legacy add binding hashes the default Transform3D at the build's real_t precision.
#ifdef REAL_T_IS_DOUBLE
static constexpr uint32_t OLD_ADD_SHAPE_HASH = 183938777;
#else
static constexpr uint32_t OLD_ADD_SHAPE_HASH = 3711419014;
#endif
static constexpr uint32_t OLD_SET_SHAPE_HASH = 2310537182;
#endif

template <typename T>
struct DeleteObject {
	void operator()(T *p_object) const { memdelete(p_object); }
};

template <typename T>
using OwnedObject = std::unique_ptr<T, DeleteObject<T>>;

struct ShapeCall {
	StringName method;
	RID body;
	RID shape;
	int index = -1;
	Transform3D transform;
	bool disabled = false;
	Ref<VoxelizationParameters3D> parameters;
};

// Records the existing required virtuals and the new optional virtuals through the extension dispatch.
class ShapeRecorder : public ScriptInstance {
public:
	Vector<ShapeCall> calls;
	bool add_voxelized = true;
	bool set_voxelized = true;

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

	bool has_method(const StringName &p_method) const override {
		if (p_method == "_body_add_shape_voxelized") {
			return add_voxelized;
		}
		if (p_method == "_body_set_shape_voxelized") {
			return set_voxelized;
		}
		return p_method == "_body_add_shape" || p_method == "_body_set_shape" || p_method == "_area_add_shape" ||
				p_method == "_box_shape_create" || p_method == "_shape_set_data" || p_method == "_free_rid" ||
				p_method == "_body_attach_object_instance_id" || p_method == "_area_attach_object_instance_id" ||
				p_method == "_body_set_shape_transform" || p_method == "_area_set_shape_transform" ||
				p_method == "_body_set_shape_disabled" || p_method == "_area_set_shape_disabled" ||
				p_method == "_body_remove_shape" || p_method == "_area_remove_shape" ||
				p_method == "_init" || p_method == "_finish";
	}

	Variant callp(const StringName &p_method, const Variant **p_args, int p_argcount, Callable::CallError &r_error) override {
		r_error.error = Callable::CallError::CALL_OK;
		if (!has_method(p_method)) {
			r_error.error = Callable::CallError::CALL_ERROR_INVALID_METHOD;
			return Variant();
		}
		if (p_method == "_box_shape_create") {
			return RID::from_uint64(1);
		}
		ShapeCall call;
		call.method = p_method;
		if (p_method == "_body_add_shape" || p_method == "_body_add_shape_voxelized" || p_method == "_area_add_shape") {
			call.body = *p_args[0];
			call.shape = *p_args[1];
			call.transform = *p_args[2];
			call.disabled = *p_args[3];
			if (p_argcount == 5) {
				call.parameters = *p_args[4];
			}
			calls.push_back(call);
		} else if (p_method == "_body_set_shape" || p_method == "_body_set_shape_voxelized") {
			call.body = *p_args[0];
			call.shape = *p_args[2];
			call.index = *p_args[1];
			if (p_argcount == 4) {
				call.parameters = *p_args[3];
			}
			calls.push_back(call);
		}
		return Variant();
	}
};

class BodyOrArea : public CollisionObject3D {
public:
	explicit BodyOrArea(bool p_area = false) :
			CollisionObject3D(RID::from_uint64(2), p_area) {}
};

struct VoxelizationWarnings {
	ErrorHandlerList handler;
	int count = 0;

	VoxelizationWarnings() {
		handler.userdata = this;
		handler.errfunc = [](void *p_data, const char *, const char *, int, const char *p_error, const char *, bool, ErrorHandlerType p_type) {
			if (p_type == ERR_HANDLER_WARNING && String(p_error).contains("does not support voxelization parameters")) {
				static_cast<VoxelizationWarnings *>(p_data)->count++;
			}
		};
		add_error_handler(&handler);
	}
	~VoxelizationWarnings() {
		remove_error_handler(&handler);
	}
};

static Ref<VoxelizationParameters3D> parameters() {
	Ref<VoxelizationParameters3D> cells;
	cells.instantiate();
	cells->set_pitch_mode(VoxelizationParameters3D::PITCH_MAXIMUM);
	cells->set_pitch(0.05);
	cells->set_orientation_mode(VoxelizationParameters3D::ORIENTATION_EULER);
	cells->set_rotation_order(EulerOrder::ZXY);
	cells->set_rotation(Vector3(0, 0.5, 0));
	cells->set_rotation_fixed_y(true);
	cells->set_position_mode(VoxelizationParameters3D::POSITION_CELL_CORNER);
	cells->set_position(Vector3(0, 0, 0.25));
	cells->set_position_fixed_z(true);
	return cells;
}

static void check_parameters(const Ref<VoxelizationParameters3D> &p_cells, double p_pitch) {
	REQUIRE(p_cells.is_valid());
	CHECK(p_cells->get_pitch_mode() == VoxelizationParameters3D::PITCH_MAXIMUM);
	CHECK(p_cells->get_pitch() == p_pitch);
	CHECK(p_cells->get_orientation_mode() == VoxelizationParameters3D::ORIENTATION_EULER);
	CHECK(p_cells->get_rotation_order() == EulerOrder::ZXY);
	CHECK(p_cells->get_rotation() == Vector3(0, 0.5, 0));
	CHECK_FALSE(p_cells->is_rotation_fixed_x());
	CHECK(p_cells->is_rotation_fixed_y());
	CHECK_FALSE(p_cells->is_rotation_fixed_z());
	CHECK(p_cells->get_position_mode() == VoxelizationParameters3D::POSITION_CELL_CORNER);
	CHECK(p_cells->get_position() == Vector3(0, 0, 0.25));
	CHECK_FALSE(p_cells->is_position_fixed_x());
	CHECK_FALSE(p_cells->is_position_fixed_y());
	CHECK(p_cells->is_position_fixed_z());
}

#ifndef DISABLE_DEPRECATED
template <typename... Args>
static void call_legacy_shape_method(PhysicsServer3D &p_server, const char *p_name, uint32_t p_hash, const Args &...p_args) {
	const MethodBind *method = ClassDB::get_method_with_compatibility("PhysicsServer3D", p_name, p_hash);
	REQUIRE(method != nullptr);
	if (method == nullptr) {
		return;
	}
	const Variant values[] = { p_args... };
	const Variant *arguments[sizeof...(p_args)];
	for (unsigned int i = 0; i < sizeof...(p_args); i++) {
		arguments[i] = &values[i];
	}
	Callable::CallError error;
	method->call(&p_server, arguments, sizeof...(p_args), error);
	CHECK(error.error == Callable::CallError::CALL_OK);
}
#endif // DISABLE_DEPRECATED

TEST_CASE("[PhysicsServer3D][Voxelization] Legacy hashes, optional virtuals and RID snapshots") {
	REQUIRE(PhysicsServer3D::get_singleton() == nullptr);
	OwnedObject<PhysicsServer3DExtension> server(memnew(PhysicsServer3DExtension));
	ShapeRecorder *recorder = memnew(ShapeRecorder);
	server->set_script_instance(recorder);
	const RID body = RID::from_uint64(3);
	const RID shape = RID::from_uint64(4);
	const Transform3D transform(Basis(), Vector3(1, 2, 3));
	Ref<VoxelizationParameters3D> cells = parameters();
	Ref<VoxelizationParameters3D> empty;
	empty.instantiate();

#ifndef DISABLE_DEPRECATED
	call_legacy_shape_method(*server, "body_add_shape", OLD_ADD_SHAPE_HASH, body, shape);
	call_legacy_shape_method(*server, "body_set_shape", OLD_SET_SHAPE_HASH, body, 0, shape);
	REQUIRE(recorder->calls.size() == 2);
	if (recorder->calls.size() == 2) {
		CHECK(recorder->calls[0].method == "_body_add_shape");
		CHECK(recorder->calls[0].transform == Transform3D());
		CHECK_FALSE(recorder->calls[0].disabled);
		CHECK(recorder->calls[1].method == "_body_set_shape");
	}
	recorder->calls.clear();
#endif

	server->call("body_add_shape", body, shape, transform, true, empty);
	server->call("body_set_shape", body, 0, shape);
	server->call("body_add_shape", body, shape, transform, true, cells);
	server->call("body_set_shape", body, 1, shape, cells);

	REQUIRE(recorder->calls.size() == 4);
	CHECK(recorder->calls[0].method == "_body_add_shape");
	CHECK(recorder->calls[0].transform == transform);
	CHECK(recorder->calls[0].disabled);
	CHECK(recorder->calls[1].method == "_body_set_shape");
	CHECK(recorder->calls[2].method == "_body_add_shape_voxelized");
	CHECK(recorder->calls[2].body == body);
	CHECK(recorder->calls[2].shape == shape);
	CHECK(recorder->calls[2].transform == transform);
	CHECK(recorder->calls[2].disabled);
	CHECK(recorder->calls[3].method == "_body_set_shape_voxelized");
	CHECK(recorder->calls[3].index == 1);
	CHECK(recorder->calls[2].parameters != cells);
	CHECK(recorder->calls[3].parameters != cells);
	cells->set_pitch(0.02);
	check_parameters(recorder->calls[2].parameters, 0.05);
	check_parameters(recorder->calls[3].parameters, 0.05);

	cells->set_pitch(-1.0);
	ERR_PRINT_OFF;
	CHECK(server->body_add_shape_with_parameters(body, shape, transform, false, cells) == ERR_INVALID_PARAMETER);
	CHECK(server->body_set_shape_with_parameters(body, 0, shape, cells) == ERR_INVALID_PARAMETER);
	ERR_PRINT_ON;
	CHECK(recorder->calls.size() == 4);
}

TEST_CASE("[PhysicsServer3D][Voxelization] Threaded wrapper forwards a snapshot") {
	REQUIRE(PhysicsServer3D::get_singleton() == nullptr);
	PhysicsServer3DExtension *backend = memnew(PhysicsServer3DExtension);
	ShapeRecorder *recorder = memnew(ShapeRecorder);
	backend->set_script_instance(recorder);
	OwnedObject<PhysicsServer3DWrapMT> server(memnew(PhysicsServer3DWrapMT(backend, true)));
	server->init();
	Ref<VoxelizationParameters3D> cells = parameters();
	const RID body = RID::from_uint64(3);
	const RID shape = RID::from_uint64(4);
	const Error add = server->body_add_shape_with_parameters(body, shape, Transform3D(), true, cells);
	cells->set_pitch(0.025);
	const Error replace = server->body_set_shape_with_parameters(body, 0, shape, cells);
	server->finish();

	CHECK(add == OK);
	CHECK(replace == OK);
	REQUIRE(recorder->calls.size() == 2);
	CHECK(recorder->calls[0].method == "_body_add_shape_voxelized");
	CHECK(recorder->calls[1].method == "_body_set_shape_voxelized");
	check_parameters(recorder->calls[0].parameters, 0.05);
	check_parameters(recorder->calls[1].parameters, 0.025);
}

TEST_CASE("[CollisionShape3D][Voxelization] Shared edits replace the same indices and areas ignore them") {
	REQUIRE(PhysicsServer3D::get_singleton() == nullptr);
	OwnedObject<PhysicsServer3DExtension> server(memnew(PhysicsServer3DExtension));
	ShapeRecorder *recorder = memnew(ShapeRecorder);
	server->set_script_instance(recorder);
	Ref<VoxelizationParameters3D> cells = parameters();
	Ref<BoxShape3D> box;
	box.instantiate();
	OwnedObject<BodyOrArea> body(memnew(BodyOrArea));
	OwnedObject<BodyOrArea> area(memnew(BodyOrArea(true)));

	for (int i = 0; i < 2; i++) {
		CollisionShape3D *child = memnew(CollisionShape3D);
		child->set_shape(box);
		child->set_voxelization(cells);
		body->add_child(child);
	}
	CollisionShape3D *area_child = memnew(CollisionShape3D);
	area_child->set_shape(box);
	area_child->set_voxelization(cells);
	area->add_child(area_child);

	REQUIRE(recorder->calls.size() == 3);
	CHECK(recorder->calls[0].method == "_body_add_shape_voxelized");
	CHECK(recorder->calls[1].method == "_body_add_shape_voxelized");
	CHECK(recorder->calls[2].method == "_area_add_shape");
	CHECK(recorder->calls[2].parameters.is_null());

	cells->set_pitch(0.03);
	REQUIRE(recorder->calls.size() == 5);
	bool seen[2] = { false, false };
	for (int i = 3; i < 5; i++) {
		const ShapeCall &call = recorder->calls[i];
		CHECK(call.method == "_body_set_shape_voxelized");
		CHECK(call.shape == box->get_rid());
		REQUIRE(call.index >= 0);
		REQUIRE(call.index < 2);
		seen[call.index] = true;
		check_parameters(call.parameters, 0.03);
	}
	CHECK(seen[0]);
	CHECK(seen[1]);
	check_parameters(recorder->calls[0].parameters, 0.05);
}

TEST_CASE("[CollisionShape3D][Voxelization] Unsupported backend warns once for a configured node") {
	REQUIRE(PhysicsServer3D::get_singleton() == nullptr);
	OwnedObject<PhysicsServer3DExtension> server(memnew(PhysicsServer3DExtension));
	ShapeRecorder *recorder = memnew(ShapeRecorder);
	// An extension implementing only one of the new hooks is still unsupported.
	recorder->set_voxelized = false;
	server->set_script_instance(recorder);
	VoxelizationWarnings warnings;

	Ref<BoxShape3D> box;
	box.instantiate();
	Ref<VoxelizationParameters3D> empty;
	empty.instantiate();
	Ref<VoxelizationParameters3D> cells = parameters();
	OwnedObject<BodyOrArea> body(memnew(BodyOrArea));
	CollisionShape3D *child = memnew(CollisionShape3D);
	child->set_shape(box);
	child->set_voxelization(empty);
	body->add_child(child);
	REQUIRE(recorder->calls.size() == 1);
	CHECK(recorder->calls[0].method == "_body_add_shape");
	CHECK(warnings.count == 0);

	child->set_voxelization(cells);
	cells->set_pitch(0.025);
	REQUIRE(recorder->calls.size() == 3);
	CHECK(recorder->calls[1].method == "_body_set_shape");
	CHECK(recorder->calls[2].method == "_body_set_shape");
	CHECK(warnings.count == 1);

	CollisionShape3D *second = memnew(CollisionShape3D);
	second->set_shape(box);
	second->set_voxelization(cells);
	body->add_child(second);
	REQUIRE(recorder->calls.size() == 4);
	CHECK(recorder->calls[3].method == "_body_add_shape");
	CHECK(warnings.count == 2);

	cells->set_pitch(0.03);
	REQUIRE(recorder->calls.size() == 6);
	CHECK(recorder->calls[4].method == "_body_set_shape");
	CHECK(recorder->calls[5].method == "_body_set_shape");
	CHECK(warnings.count == 2);
}

TEST_CASE("[CollisionShape3D][Voxelization] Scene serialization preserves only configured resources") {
	const String path = TestUtils::get_temp_path("voxelization_parameters_3d.tscn");
	OwnedObject<CollisionShape3D> node(memnew(CollisionShape3D));
	node->set_name("Shape");
	Ref<PackedScene> scene;
	scene.instantiate();
	REQUIRE(scene->pack(node.get()) == OK);
	REQUIRE(ResourceSaver::save(scene, path) == OK);
	const String baseline = FileAccess::get_file_as_string(path);
	REQUIRE_FALSE(baseline.is_empty());

	Ref<VoxelizationParameters3D> empty;
	empty.instantiate();
	node->set_voxelization(empty);
	REQUIRE(scene->pack(node.get()) == OK);
	REQUIRE(ResourceSaver::save(scene, path) == OK);
	CHECK(FileAccess::get_file_as_string(path) == baseline);
	CHECK_FALSE(baseline.contains("voxelization ="));

	node->set_voxelization(parameters());
	REQUIRE(scene->pack(node.get()) == OK);
	REQUIRE(ResourceSaver::save(scene, path) == OK);
	Ref<PackedScene> loaded = ResourceLoader::load(path, "PackedScene", ResourceFormatLoader::CACHE_MODE_IGNORE);
	REQUIRE(loaded.is_valid());
	OwnedObject<Node> instance(loaded->instantiate());
	CollisionShape3D *shape = Object::cast_to<CollisionShape3D>(instance.get());
	CHECK(shape != nullptr);
	if (shape) {
		check_parameters(shape->get_voxelization(), 0.05);
	}
	DirAccess::remove_absolute(path);
}

struct RunningServer {
	PhysicsServer3D *server;

	explicit RunningServer(PhysicsServer3D *p_server) :
			server(p_server) {
		server->init();
	}
	~RunningServer() {
		server->finish();
		memdelete(server);
	}
};

struct FallingBody {
	RID space;
	RID floor;
	RID body;
};

static FallingBody floor_and_body(PhysicsServer3D &p_server, RID p_floor_shape, RID p_box_shape, bool p_legacy) {
	FallingBody result{ p_server.space_create(), p_server.body_create(), p_server.body_create() };
	p_server.body_set_mode(result.floor, PS3DE::BODY_MODE_STATIC);
	p_server.body_set_state(result.floor, PS3DE::BODY_STATE_TRANSFORM, Transform3D(Basis(), Vector3(0, -0.5, 0)));
	p_server.body_set_state(result.body, PS3DE::BODY_STATE_TRANSFORM, Transform3D(Basis(), Vector3(0, 3, 0)));
	if (p_legacy) {
#ifndef DISABLE_DEPRECATED
		call_legacy_shape_method(p_server, "body_add_shape", OLD_ADD_SHAPE_HASH, result.floor, p_floor_shape);
		call_legacy_shape_method(p_server, "body_add_shape", OLD_ADD_SHAPE_HASH, result.body, p_box_shape);
		call_legacy_shape_method(p_server, "body_set_shape", OLD_SET_SHAPE_HASH, result.body, 0, p_box_shape);
#else
		p_server.body_add_shape(result.floor, p_floor_shape);
		p_server.body_add_shape(result.body, p_box_shape);
		p_server.body_set_shape(result.body, 0, p_box_shape);
#endif
	} else {
		p_server.call("body_add_shape", result.floor, p_floor_shape);
		p_server.call("body_add_shape", result.body, p_box_shape);
		p_server.call("body_set_shape", result.body, 0, p_box_shape);
	}
	p_server.body_set_space(result.floor, result.space);
	p_server.body_set_space(result.body, result.space);
	p_server.space_set_active(result.space, true);
	return result;
}

static bool same_transform_bits(const Transform3D &p_first, const Transform3D &p_second) {
	const auto same_vector_bits = [](const Vector3 &p_a, const Vector3 &p_b) {
		return std::memcmp(&p_a.x, &p_b.x, sizeof(real_t)) == 0 &&
				std::memcmp(&p_a.y, &p_b.y, sizeof(real_t)) == 0 &&
				std::memcmp(&p_a.z, &p_b.z, sizeof(real_t)) == 0;
	};
	for (int i = 0; i < 3; i++) {
		if (!same_vector_bits(p_first.basis[i], p_second.basis[i])) {
			return false;
		}
	}
	return same_vector_bits(p_first.origin, p_second.origin);
}

TEST_CASE("[PhysicsServer3D][Voxelization] The unset calls match the old bindings for 300 ticks") {
	REQUIRE(PhysicsServer3D::get_singleton() == nullptr);
	PhysicsServer3DManager *manager = PhysicsServer3DManager::get_singleton();
	for (const char *name : { PhysicsServer3DManager::GODOT_PHYSICS_3D_NAME, PhysicsServer3DManager::JOLT_PHYSICS_NAME }) {
		if (manager->find_server_id(name) < 0) {
			continue;
		}
		INFO(name);
		PhysicsServer3D *server = manager->new_server(name);
		REQUIRE(server != nullptr);
		RunningServer running(server);
		VoxelizationWarnings warnings;
		const RID floor_shape = server->box_shape_create();
		const RID box_shape = server->box_shape_create();
		server->shape_set_data(floor_shape, Vector3(5, 0.5, 5));
		server->shape_set_data(box_shape, Vector3(0.5, 0.5, 0.5));
		const FallingBody legacy = floor_and_body(*server, floor_shape, box_shape, true);
		const FallingBody current = floor_and_body(*server, floor_shape, box_shape, false);
		Transform3D pose;
		for (int tick = 0; tick < 300; tick++) {
			server->step(1.0 / 60.0);
			server->sync();
			pose = server->body_get_state(current.body, PS3DE::BODY_STATE_TRANSFORM);
			const Transform3D reference = server->body_get_state(legacy.body, PS3DE::BODY_STATE_TRANSFORM);
			CHECK(same_transform_bits(pose, reference));
			server->flush_queries();
			server->end_sync();
		}
		CHECK(pose.origin.y < 1.0);
		CHECK(pose.origin.y > 0.4);
		CHECK(warnings.count == 0);
		for (const FallingBody &arm : { legacy, current }) {
			server->free_rid(arm.body);
			server->free_rid(arm.floor);
			server->free_rid(arm.space);
		}
		server->free_rid(box_shape);
		server->free_rid(floor_shape);
	}
}

} // namespace TestVoxelizationParameters3D

#endif // PHYSICS_3D_DISABLED
