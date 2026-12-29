/**************************************************************************/
/*  computed_mesh_3d.cpp                                                  */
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

#include "computed_mesh_3d.h"

#include "core/object/class_db.h"
#include "servers/physics_3d/physics_server_3d.h"

void ComputedMesh3D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("get_authored_mesh"), &ComputedMesh3D::get_authored_mesh);
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "authored_mesh", PROPERTY_HINT_RESOURCE_TYPE, "Mesh"), "", "get_authored_mesh");
}

Error ComputedMesh3D::draw_claimed_mesh() {
	ERR_FAIL_COND_V(claimed_mesh.is_null(), ERR_INVALID_PARAMETER);
	if (instance_bound) {
		return OK;
	}
	PhysicsServer3D *server = PhysicsServer3D::get_singleton();
	ERR_FAIL_NULL_V(server, ERR_UNAVAILABLE);
	const Error result = server->mesh_set_instance(claimed_mesh, get_instance());
	instance_bound = result == OK;
	return result;
}

void ComputedMesh3D::_release_mesh() {
	if (claimed_mesh.is_null()) {
		return;
	}
	PhysicsServer3D *server = PhysicsServer3D::get_singleton();
	ERR_FAIL_NULL(server);
	const RID mesh = claimed_mesh;
	claimed_mesh = RID();
	if (instance_bound) {
		instance_bound = false;
		if (server->mesh_set_instance(mesh, RID()) != OK) {
			ERR_PRINT("Could not clear the instance of a computed physics mesh before freeing it.");
		}
	}
	server->free_rid(mesh);
}

ComputedMesh3D::ComputedMesh3D(const Ref<Mesh> &p_authored_mesh, RID p_claimed_mesh) :
		authored_mesh(p_authored_mesh),
		claimed_mesh(p_claimed_mesh) {
}

ComputedMesh3D::~ComputedMesh3D() {
	_release_mesh();
}
