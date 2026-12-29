/**************************************************************************/
/*  test_physics_server_3d.cpp                                             */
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

TEST_FORCE_LINK(test_physics_server_3d)

#ifndef PHYSICS_3D_DISABLED

#include "core/object/class_db.h"
#include "servers/physics_3d/physics_server_3d_dummy.h"
#include "servers/physics_3d/physics_server_3d_wrap_mt.h"

namespace TestPhysicsServer3D {

class SpaceParameterRecorder : public PhysicsServer3DDummy {
public:
	RID space;
	PS3DE::SpaceParameter parameter = PS3DE::SPACE_PARAM_CONTACT_RECYCLE_RADIUS;
	real_t value = 0.0;
	int writes = 0;
	Thread::ID writer = Thread::UNASSIGNED_ID;

	void space_set_param(RID p_space, PS3DE::SpaceParameter p_parameter, real_t p_value) override {
		space = p_space;
		parameter = p_parameter;
		value = p_value;
		writes++;
		writer = Thread::get_caller_id();
	}

	real_t space_get_param(RID p_space, PS3DE::SpaceParameter p_parameter) const override {
		return space == p_space && parameter == p_parameter ? value : 0.0;
	}
};

static void check_space_loss(bool p_threaded) {
	bool bound = false;
	const int64_t parameter = ClassDB::get_integer_constant("PhysicsServer3D", "SPACE_PARAM_LOSS", &bound);
	REQUIRE(bound);
	REQUIRE(parameter == PS3DE::SPACE_PARAM_LOSS);

	SpaceParameterRecorder *recorded = memnew(SpaceParameterRecorder);
	PhysicsServer3DWrapMT server(recorded, p_threaded);
	server.init();
	const RID space = RID::from_uint64(42);
	const real_t loss = 0.375;
	server.space_set_param(space, PS3DE::SpaceParameter(parameter), loss);
	CHECK(server.space_get_param(space, PS3DE::SPACE_PARAM_LOSS) == loss);
	server.finish();

	CHECK(recorded->writes == 1);
	CHECK(recorded->space == space);
	CHECK(recorded->parameter == PS3DE::SPACE_PARAM_LOSS);
	CHECK(recorded->value == loss);
	CHECK((recorded->writer != Thread::get_caller_id()) == p_threaded);
}

TEST_CASE("[PhysicsServer3D] Space loss reaches the server") {
	SUBCASE("On the calling thread") {
		check_space_loss(false);
	}
#ifdef THREADS_ENABLED
	SUBCASE("On the server thread") {
		check_space_loss(true);
	}
#endif
}

} // namespace TestPhysicsServer3D

#endif // PHYSICS_3D_DISABLED
