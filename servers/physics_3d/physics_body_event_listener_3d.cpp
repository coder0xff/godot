/**************************************************************************/
/*  physics_body_event_listener_3d.cpp                                    */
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

#include "physics_body_event_listener_3d.h"

#include "core/object/class_db.h"

void PhysicsBodyEventListener3D::_bind_methods() {
	GDVIRTUAL_BIND(_crumbled, "body", "positions", "masses", "emptied");
	GDVIRTUAL_BIND(_split_piece, "body", "piece", "mass_share");
	GDVIRTUAL_BIND(_split_shape, "piece", "shape_idx", "shape", "from_shape_idx");
	GDVIRTUAL_BIND(_split_mesh, "piece", "mesh_idx", "mesh", "from_mesh_idx");
	GDVIRTUAL_BIND(_split_ended, "body");
	GDVIRTUAL_BIND(_mesh_changed, "body", "mesh_idx", "mesh");
	GDVIRTUAL_BIND(_shape_changed, "body", "shape_idx");

	ClassDB::bind_method(D_METHOD("crumbled", "body", "positions", "masses", "emptied"), &PhysicsBodyEventListener3D::crumbled);
	ClassDB::bind_method(D_METHOD("split_piece", "body", "piece", "mass_share"), &PhysicsBodyEventListener3D::split_piece);
	ClassDB::bind_method(D_METHOD("split_shape", "piece", "shape_idx", "shape", "from_shape_idx"), &PhysicsBodyEventListener3D::split_shape);
	ClassDB::bind_method(D_METHOD("split_mesh", "piece", "mesh_idx", "mesh", "from_mesh_idx"), &PhysicsBodyEventListener3D::split_mesh);
	ClassDB::bind_method(D_METHOD("split_ended", "body"), &PhysicsBodyEventListener3D::split_ended);
	ClassDB::bind_method(D_METHOD("mesh_changed", "body", "mesh_idx", "mesh"), &PhysicsBodyEventListener3D::mesh_changed);
	ClassDB::bind_method(D_METHOD("shape_changed", "body", "shape_idx"), &PhysicsBodyEventListener3D::shape_changed);
}

void PhysicsBodyEventListener3D::crumbled(RID p_body, const PackedVector3Array &p_positions, const PackedFloat32Array &p_masses, bool p_emptied) {
	GDVIRTUAL_CALL(_crumbled, p_body, p_positions, p_masses, p_emptied);
}

void PhysicsBodyEventListener3D::split_piece(RID p_body, RID p_piece, double p_mass_share) {
	GDVIRTUAL_CALL(_split_piece, p_body, p_piece, p_mass_share);
}

void PhysicsBodyEventListener3D::split_shape(RID p_piece, int p_shape_idx, RID p_shape, int p_from_shape_idx) {
	GDVIRTUAL_CALL(_split_shape, p_piece, p_shape_idx, p_shape, p_from_shape_idx);
}

void PhysicsBodyEventListener3D::split_mesh(RID p_piece, int p_mesh_idx, RID p_mesh, int p_from_mesh_idx) {
	GDVIRTUAL_CALL(_split_mesh, p_piece, p_mesh_idx, p_mesh, p_from_mesh_idx);
}

void PhysicsBodyEventListener3D::split_ended(RID p_body) {
	GDVIRTUAL_CALL(_split_ended, p_body);
}

void PhysicsBodyEventListener3D::mesh_changed(RID p_body, int p_mesh_idx, RID p_mesh) {
	GDVIRTUAL_CALL(_mesh_changed, p_body, p_mesh_idx, p_mesh);
}

void PhysicsBodyEventListener3D::shape_changed(RID p_body, int p_shape_idx) {
	GDVIRTUAL_CALL(_shape_changed, p_body, p_shape_idx);
}
