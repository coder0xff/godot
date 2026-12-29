/**************************************************************************/
/*  computed_collision_shape_3d.cpp                                       */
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

#include "computed_collision_shape_3d.h"

#include "core/object/class_db.h"
#include "scene/3d/physics/physics_body_3d.h"
#include "servers/physics_3d/physics_server_3d.h"

void ComputedCollisionShape3D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("get_authored_shape"), &ComputedCollisionShape3D::get_authored_shape);
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "authored_shape", PROPERTY_HINT_RESOURCE_TYPE, "Shape3D"), "", "get_authored_shape");
}

PhysicsBody3D *ComputedCollisionShape3D::_get_body() const {
	if (body_id.is_null()) {
		return nullptr;
	}
	PhysicsBody3D *body = Object::cast_to<PhysicsBody3D>(ObjectDB::get_instance(body_id));
	if (body && body->shapes.has(owner_id) && body->shape_owner_get_owner(owner_id) == this) {
		return body;
	}
	return nullptr;
}

int ComputedCollisionShape3D::get_shape_index() const {
	const PhysicsBody3D *body = _get_body();
	return body && body->shape_owner_get_shape_count(owner_id) == 1 ? body->shape_owner_get_shape_index(owner_id, 0) : -1;
}

Error ComputedCollisionShape3D::adopt_body_shape(PhysicsBody3D &p_body, int p_index, bool p_disabled) {
	ERR_FAIL_COND_V(body_id.is_valid(), ERR_ALREADY_IN_USE);
	ERR_FAIL_COND_V(get_parent() && get_parent() != &p_body, ERR_INVALID_PARAMETER);
	RID shape_rid = claimed_shape;
	if (shape_rid.is_null() && authored_shape.is_valid()) {
		shape_rid = authored_shape->get_rid();
	}
	ERR_FAIL_COND_V(shape_rid.is_null(), ERR_INVALID_PARAMETER);

	PhysicsServer3D *server = PhysicsServer3D::get_singleton();
	ERR_FAIL_NULL_V(server, ERR_UNAVAILABLE);
	const RID body_rid = p_body.get_rid();
	ERR_FAIL_INDEX_V(p_index, server->body_get_shape_count(body_rid), ERR_INVALID_PARAMETER);
	ERR_FAIL_COND_V(server->body_get_shape(body_rid, p_index) != shape_rid, ERR_INVALID_PARAMETER);

	const Transform3D transform = server->body_get_shape_transform(body_rid, p_index);
	set_notify_local_transform(false);
	set_transform(transform);
	owner_id = p_body._add_shape_owner_at(this, p_index, Ref<Shape3D>(), transform, p_disabled);
	body_id = p_body.get_instance_id();
	set_notify_local_transform(true);
	return OK;
}

void ComputedCollisionShape3D::_detach_from_body() {
	PhysicsBody3D *body = _get_body();
	body_id = ObjectID();
	if (body) {
		body->remove_shape_owner(owner_id);
	}
}

void ComputedCollisionShape3D::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_LOCAL_TRANSFORM_CHANGED: {
			PhysicsBody3D *body = _get_body();
			if (body) {
				body->shape_owner_set_transform(owner_id, get_transform());
			}
		} break;

		case NOTIFICATION_UNPARENTED: {
			_detach_from_body();
		} break;
	}
}

ComputedCollisionShape3D::ComputedCollisionShape3D(const Ref<Shape3D> &p_authored_shape, RID p_claimed_shape) :
		authored_shape(p_authored_shape),
		claimed_shape(p_claimed_shape) {
}

ComputedCollisionShape3D::~ComputedCollisionShape3D() {
	_detach_from_body();
	if (claimed_shape.is_valid()) {
		ERR_FAIL_NULL(PhysicsServer3D::get_singleton());
		PhysicsServer3D::get_singleton()->free_rid(claimed_shape);
	}
}
