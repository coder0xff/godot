/**************************************************************************/
/*  computed_collision_shape_3d.h                                         */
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

#pragma once

#include "scene/3d/node_3d.h"
#include "scene/resources/3d/shape_3d.h"

class PhysicsBody3D;

class ComputedCollisionShape3D : public Node3D {
	GDCLASS(ComputedCollisionShape3D, Node3D);

	Ref<Shape3D> authored_shape;
	RID claimed_shape;
	ObjectID body_id;
	uint32_t owner_id = 0;

	PhysicsBody3D *_get_body() const;
	void _detach_from_body();
	friend class RigidBody3DEventListener;

protected:
	static void _bind_methods();
	void _notification(int p_what);

public:
	Ref<Shape3D> get_authored_shape() const { return authored_shape; }
	int get_shape_index() const;
	Error adopt_body_shape(PhysicsBody3D &p_body, int p_index, bool p_disabled);

	ComputedCollisionShape3D() = default;
	// A valid claimed RID is transferred to this node. An authored RID is owned by its Shape3D.
	ComputedCollisionShape3D(const Ref<Shape3D> &p_authored_shape, RID p_claimed_shape);
	~ComputedCollisionShape3D();
};
