/**************************************************************************/
/*  physics_body_event_listener_3d.h                                      */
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

#include "core/object/gdvirtual.gen.h"
#include "core/object/ref_counted.h"
#include "core/variant/variant.h"

class PhysicsBodyEventListener3D : public RefCounted {
	GDCLASS(PhysicsBodyEventListener3D, RefCounted);

protected:
	static void _bind_methods();

	GDVIRTUAL4(_crumbled, RID, const PackedVector3Array &, const PackedFloat32Array &, bool)
	GDVIRTUAL3(_split_piece, RID, RID, double)
	GDVIRTUAL4(_split_shape, RID, int, RID, int)
	GDVIRTUAL4(_split_mesh, RID, int, RID, int)
	GDVIRTUAL1(_split_ended, RID)
	GDVIRTUAL3(_mesh_changed, RID, int, RID)
	GDVIRTUAL2(_shape_changed, RID, int)

public:
	virtual void crumbled(RID p_body, const PackedVector3Array &p_positions, const PackedFloat32Array &p_masses, bool p_emptied);
	virtual void split_piece(RID p_body, RID p_piece, double p_mass_share);
	virtual void split_shape(RID p_piece, int p_shape_idx, RID p_shape, int p_from_shape_idx);
	virtual void split_mesh(RID p_piece, int p_mesh_idx, RID p_mesh, int p_from_mesh_idx);
	virtual void split_ended(RID p_body);
	virtual void mesh_changed(RID p_body, int p_mesh_idx, RID p_mesh);
	virtual void shape_changed(RID p_body, int p_shape_idx);
};
