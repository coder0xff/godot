/**************************************************************************/
/*  test_rigid_body_3d.cpp                                                */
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

TEST_FORCE_LINK(test_rigid_body_3d)

#ifndef PHYSICS_3D_DISABLED

#include "core/config/engine.h"
#include "core/io/file_access.h"
#include "core/io/resource_saver.h"
#include "scene/3d/physics/rigid_body_3d.h"
#include "scene/resources/packed_scene.h"
#include "servers/physics_3d/physics_server_3d_dummy.h"
#include "servers/physics_3d/physics_server_3d_extension.h"
#include "tests/test_utils.h"

namespace TestRigidBody3D {

class MassServer : public PhysicsServer3DDummy {
public:
	int mass_writes = 0;
	int mode_writes = 0;
	real_t authored_mass = 1.0;
	real_t computed_mass = 24.5;
	PS3DE::BodyMassMode mode = PS3DE::BODY_MASS_MODE_CUSTOM;
	bool supports_automatic_mass = true;

	RID body_create() override { return RID::from_uint64(1); }

	Error body_set_mass_mode(RID p_body, PS3DE::BodyMassMode p_mode) override {
		mode_writes++;
		if (!supports_automatic_mass) {
			return ERR_UNAVAILABLE;
		}
		mode = p_mode;
		return OK;
	}

	PS3DE::BodyMassMode body_get_mass_mode(RID p_body) const override {
		return mode;
	}

	void body_set_param(RID p_body, PS3DE::BodyParameter p_parameter, const Variant &p_value) override {
		if (p_parameter == PS3DE::BODY_PARAM_MASS) {
			mass_writes++;
			mode = PS3DE::BODY_MASS_MODE_CUSTOM;
			authored_mass = p_value;
		}
	}

	Variant body_get_param(RID p_body, PS3DE::BodyParameter p_parameter) const override {
		if (p_parameter == PS3DE::BODY_PARAM_MASS) {
			return mode == PS3DE::BODY_MASS_MODE_AUTO ? computed_mass : authored_mass;
		}
		return Variant();
	}
};

TEST_CASE("[RigidBody3D] Automatic mass comes from the server and is omitted when saving in a game") {
	REQUIRE_FALSE(Engine::get_singleton()->is_editor_hint());
	MassServer server;
	RigidBody3D *body = memnew(RigidBody3D);
	body->set_name("AutomaticMass");
	CHECK(body->get_mass_mode() == RigidBody3D::MASS_MODE_CUSTOM);
	CHECK(body->get_mass() == 1.0);
	CHECK(server.mode_writes == 0);
	CHECK(server.mass_writes == 0);

	body->set_mass(7.0);
	CHECK(server.mass_writes == 1);
	body->set_mass_mode(RigidBody3D::MASS_MODE_AUTO);
	body->set_mass_mode(RigidBody3D::MASS_MODE_AUTO);
	CHECK(server.mode_writes == 1);
	CHECK(server.mass_writes == 1);
	CHECK(server.body_get_mass_mode(body->get_rid()) == PS3DE::BODY_MASS_MODE_AUTO);
	CHECK(body->get_mass() == 24.5);
	CHECK(body->get_inverse_mass() == real_t(1.0 / 24.5));

	Ref<PackedScene> scene;
	scene.instantiate();
	const Error packed = scene->pack(body);
	body->set("mass", 5.0);
	CHECK(body->get_mass_mode() == RigidBody3D::MASS_MODE_CUSTOM);
	CHECK(server.mode == PS3DE::BODY_MASS_MODE_CUSTOM);
	CHECK(server.mass_writes == 2);
	CHECK(body->get_mass() == 5.0);
	memdelete(body);

	REQUIRE(packed == OK);
	const String path = TestUtils::get_temp_path("automatic_mass.tscn");
	REQUIRE(ResourceSaver::save(scene, path) == OK);
	const String saved = FileAccess::get_file_as_string(path);
	CHECK(saved.contains("\nmass_mode = 1"));
	CHECK_FALSE(saved.contains("\nmass = "));
}

TEST_CASE("[RigidBody3D] An unsupported server preserves the saved automatic mass mode and warns once") {
	MassServer server;
	server.supports_automatic_mass = false;
	RigidBody3D *body = memnew(RigidBody3D);
	body->set_name("FallbackMass");
	body->set_mass(8.0);

	struct Warnings {
		int count = 0;
		String text;
	} warnings;
	ErrorHandlerList handler;
	handler.userdata = &warnings;
	handler.errfunc = [](void *p_user, const char *, const char *, int, const char *p_error, const char *, bool, ErrorHandlerType p_type) {
		if (p_type == ERR_HANDLER_WARNING) {
			Warnings &found = *static_cast<Warnings *>(p_user);
			found.count++;
			found.text = String::utf8(p_error);
		}
	};
	add_error_handler(&handler);
	body->set_mass_mode(RigidBody3D::MASS_MODE_AUTO);
	CHECK(body->get_mass_mode() == RigidBody3D::MASS_MODE_AUTO);
	CHECK(body->get_mass() == 8.0);
	body->set_mass_mode(RigidBody3D::MASS_MODE_CUSTOM);
	body->set_mass_mode(RigidBody3D::MASS_MODE_AUTO);
	remove_error_handler(&handler);

	CHECK(warnings.count == 1);
	CHECK(warnings.text.contains("FallbackMass"));
	CHECK(warnings.text.contains("mass already set on the server"));
	CHECK(body->get_mass_mode() == RigidBody3D::MASS_MODE_AUTO);
	CHECK(server.mode == PS3DE::BODY_MASS_MODE_CUSTOM);
	server.authored_mass = 6.5;
	CHECK(body->get_mass() == 6.5);
	CHECK(server.mass_writes == 2);
	CHECK(server.mode_writes == 2);

	Ref<PackedScene> scene;
	scene.instantiate();
	const Error packed = scene->pack(body);
	memdelete(body);
	REQUIRE(packed == OK);
	const String path = TestUtils::get_temp_path("automatic_mass_fallback.tscn");
	REQUIRE(ResourceSaver::save(scene, path) == OK);
	const String saved = FileAccess::get_file_as_string(path);
	CHECK(saved.contains("\nmass_mode = 1"));
	CHECK_FALSE(saved.contains("\nmass = "));
}

TEST_CASE("[RigidBody3D] Extension servers can leave both mass-mode methods unimplemented") {
	PhysicsServer3DExtension server;
	CHECK(server.body_set_mass_mode(RID(), PS3DE::BODY_MASS_MODE_AUTO) == ERR_UNAVAILABLE);
	CHECK(server.body_get_mass_mode(RID()) == PS3DE::BODY_MASS_MODE_CUSTOM);
}

} // namespace TestRigidBody3D

#endif // PHYSICS_3D_DISABLED
