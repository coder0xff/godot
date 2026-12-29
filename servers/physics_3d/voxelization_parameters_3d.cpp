/**************************************************************************/
/*  voxelization_parameters_3d.cpp                                        */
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

#include "voxelization_parameters_3d.h"

#include "core/object/class_db.h"

void VoxelizationParameters3D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_pitch_mode", "pitch_mode"), &VoxelizationParameters3D::set_pitch_mode);
	ClassDB::bind_method(D_METHOD("get_pitch_mode"), &VoxelizationParameters3D::get_pitch_mode);

	ClassDB::bind_method(D_METHOD("set_pitch", "pitch"), &VoxelizationParameters3D::set_pitch);
	ClassDB::bind_method(D_METHOD("get_pitch"), &VoxelizationParameters3D::get_pitch);

	ClassDB::bind_method(D_METHOD("set_orientation_mode", "orientation_mode"), &VoxelizationParameters3D::set_orientation_mode);
	ClassDB::bind_method(D_METHOD("get_orientation_mode"), &VoxelizationParameters3D::get_orientation_mode);

	ClassDB::bind_method(D_METHOD("set_rotation", "rotation"), &VoxelizationParameters3D::set_rotation);
	ClassDB::bind_method(D_METHOD("get_rotation"), &VoxelizationParameters3D::get_rotation);

	ClassDB::bind_method(D_METHOD("set_rotation_order", "rotation_order"), &VoxelizationParameters3D::set_rotation_order);
	ClassDB::bind_method(D_METHOD("get_rotation_order"), &VoxelizationParameters3D::get_rotation_order);

	ClassDB::bind_method(D_METHOD("set_rotation_fixed_x", "rotation_fixed_x"), &VoxelizationParameters3D::set_rotation_fixed_x);
	ClassDB::bind_method(D_METHOD("is_rotation_fixed_x"), &VoxelizationParameters3D::is_rotation_fixed_x);

	ClassDB::bind_method(D_METHOD("set_rotation_fixed_y", "rotation_fixed_y"), &VoxelizationParameters3D::set_rotation_fixed_y);
	ClassDB::bind_method(D_METHOD("is_rotation_fixed_y"), &VoxelizationParameters3D::is_rotation_fixed_y);

	ClassDB::bind_method(D_METHOD("set_rotation_fixed_z", "rotation_fixed_z"), &VoxelizationParameters3D::set_rotation_fixed_z);
	ClassDB::bind_method(D_METHOD("is_rotation_fixed_z"), &VoxelizationParameters3D::is_rotation_fixed_z);

	ClassDB::bind_method(D_METHOD("set_face_direction", "face_direction"), &VoxelizationParameters3D::set_face_direction);
	ClassDB::bind_method(D_METHOD("get_face_direction"), &VoxelizationParameters3D::get_face_direction);

	ClassDB::bind_method(D_METHOD("set_quaternion", "quaternion"), &VoxelizationParameters3D::set_quaternion);
	ClassDB::bind_method(D_METHOD("get_quaternion"), &VoxelizationParameters3D::get_quaternion);

	ClassDB::bind_method(D_METHOD("set_position_mode", "position_mode"), &VoxelizationParameters3D::set_position_mode);
	ClassDB::bind_method(D_METHOD("get_position_mode"), &VoxelizationParameters3D::get_position_mode);

	ClassDB::bind_method(D_METHOD("set_position", "position"), &VoxelizationParameters3D::set_position);
	ClassDB::bind_method(D_METHOD("get_position"), &VoxelizationParameters3D::get_position);

	ClassDB::bind_method(D_METHOD("set_position_fixed_x", "position_fixed_x"), &VoxelizationParameters3D::set_position_fixed_x);
	ClassDB::bind_method(D_METHOD("is_position_fixed_x"), &VoxelizationParameters3D::is_position_fixed_x);

	ClassDB::bind_method(D_METHOD("set_position_fixed_y", "position_fixed_y"), &VoxelizationParameters3D::set_position_fixed_y);
	ClassDB::bind_method(D_METHOD("is_position_fixed_y"), &VoxelizationParameters3D::is_position_fixed_y);

	ClassDB::bind_method(D_METHOD("set_position_fixed_z", "position_fixed_z"), &VoxelizationParameters3D::set_position_fixed_z);
	ClassDB::bind_method(D_METHOD("is_position_fixed_z"), &VoxelizationParameters3D::is_position_fixed_z);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "pitch_mode", PROPERTY_HINT_ENUM, "Unspecified,Exact,Maximum"), "set_pitch_mode", "get_pitch_mode");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "pitch", PROPERTY_HINT_RANGE, "0,1,0.001,or_greater,suffix:m"), "set_pitch", "get_pitch");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "orientation_mode", PROPERTY_HINT_ENUM, "Unspecified,Euler,Face Direction,Quaternion"), "set_orientation_mode", "get_orientation_mode");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "rotation", PROPERTY_HINT_RANGE, "-360,360,0.1,or_less,or_greater,radians_as_degrees"), "set_rotation", "get_rotation");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "rotation_order", PROPERTY_HINT_ENUM, "XYZ,XZY,YXZ,YZX,ZXY,ZYX"), "set_rotation_order", "get_rotation_order");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "rotation_fixed_x"), "set_rotation_fixed_x", "is_rotation_fixed_x");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "rotation_fixed_y"), "set_rotation_fixed_y", "is_rotation_fixed_y");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "rotation_fixed_z"), "set_rotation_fixed_z", "is_rotation_fixed_z");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "face_direction"), "set_face_direction", "get_face_direction");
	ADD_PROPERTY(PropertyInfo(Variant::QUATERNION, "quaternion"), "set_quaternion", "get_quaternion");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "position_mode", PROPERTY_HINT_ENUM, "Unspecified,Cell Corner,Cell Center"), "set_position_mode", "get_position_mode");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "position", PROPERTY_HINT_RANGE, "-1,1,0.001,or_less,or_greater,suffix:m"), "set_position", "get_position");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "position_fixed_x"), "set_position_fixed_x", "is_position_fixed_x");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "position_fixed_y"), "set_position_fixed_y", "is_position_fixed_y");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "position_fixed_z"), "set_position_fixed_z", "is_position_fixed_z");

	BIND_ENUM_CONSTANT(PITCH_UNSPECIFIED);
	BIND_ENUM_CONSTANT(PITCH_EXACT);
	BIND_ENUM_CONSTANT(PITCH_MAXIMUM);
	BIND_ENUM_CONSTANT(ORIENTATION_UNSPECIFIED);
	BIND_ENUM_CONSTANT(ORIENTATION_EULER);
	BIND_ENUM_CONSTANT(ORIENTATION_FACE_DIRECTION);
	BIND_ENUM_CONSTANT(ORIENTATION_QUATERNION);
	BIND_ENUM_CONSTANT(POSITION_UNSPECIFIED);
	BIND_ENUM_CONSTANT(POSITION_CELL_CORNER);
	BIND_ENUM_CONSTANT(POSITION_CELL_CENTER);
}

void VoxelizationParameters3D::_validate_property(PropertyInfo &p_property) const {
	const StringName &property_name = p_property.name;
	if ((property_name == "pitch" && parameters.pitch_mode == PITCH_UNSPECIFIED) ||
			((property_name == "rotation" || property_name == "rotation_order" || property_name == "rotation_fixed_x" || property_name == "rotation_fixed_y" || property_name == "rotation_fixed_z") && parameters.orientation_mode != ORIENTATION_EULER) ||
			(property_name == "face_direction" && parameters.orientation_mode != ORIENTATION_FACE_DIRECTION) ||
			(property_name == "quaternion" && parameters.orientation_mode != ORIENTATION_QUATERNION) ||
			((property_name == "position" || property_name == "position_fixed_x" || property_name == "position_fixed_y" || property_name == "position_fixed_z") && parameters.position_mode == POSITION_UNSPECIFIED)) {
		p_property.usage &= ~PROPERTY_USAGE_EDITOR;
	}
}

bool VoxelizationParameters3D::is_unspecified() const {
	return parameters.pitch_mode == PITCH_UNSPECIFIED && parameters.orientation_mode == ORIENTATION_UNSPECIFIED && parameters.position_mode == POSITION_UNSPECIFIED;
}

Error VoxelizationParameters3D::validate() const {
	ERR_FAIL_COND_V_MSG(parameters.pitch_mode < PITCH_UNSPECIFIED || parameters.pitch_mode > PITCH_MAXIMUM, ERR_INVALID_PARAMETER, "Invalid voxelization pitch_mode.");
	ERR_FAIL_COND_V_MSG(parameters.orientation_mode < ORIENTATION_UNSPECIFIED || parameters.orientation_mode > ORIENTATION_QUATERNION, ERR_INVALID_PARAMETER, "Invalid voxelization orientation_mode.");
	ERR_FAIL_COND_V_MSG(parameters.position_mode < POSITION_UNSPECIFIED || parameters.position_mode > POSITION_CELL_CENTER, ERR_INVALID_PARAMETER, "Invalid voxelization position_mode.");
	if (parameters.pitch_mode != PITCH_UNSPECIFIED) {
		ERR_FAIL_COND_V_MSG(!Math::is_finite(parameters.pitch) || parameters.pitch <= 0.0, ERR_INVALID_PARAMETER, "Voxelization pitch must be finite and positive.");
	}
	switch (parameters.orientation_mode) {
		case ORIENTATION_UNSPECIFIED:
			break;
		case ORIENTATION_EULER:
			ERR_FAIL_COND_V_MSG(parameters.rotation_order < EulerOrder::XYZ || parameters.rotation_order > EulerOrder::ZYX, ERR_INVALID_PARAMETER, "Invalid voxelization rotation_order.");
			ERR_FAIL_COND_V_MSG((parameters.rotation_fixed_x && !Math::is_finite(parameters.rotation.x)) ||
							(parameters.rotation_fixed_y && !Math::is_finite(parameters.rotation.y)) ||
							(parameters.rotation_fixed_z && !Math::is_finite(parameters.rotation.z)),
					ERR_INVALID_PARAMETER, "Fixed voxelization rotation components must be finite.");
			break;
		case ORIENTATION_FACE_DIRECTION:
			ERR_FAIL_COND_V_MSG(!parameters.face_direction.is_finite() || parameters.face_direction == Vector3(), ERR_INVALID_PARAMETER, "Voxelization face_direction must be finite and nonzero.");
			break;
		case ORIENTATION_QUATERNION:
			ERR_FAIL_COND_V_MSG(!parameters.quaternion.is_finite() || parameters.quaternion == Quaternion(0, 0, 0, 0), ERR_INVALID_PARAMETER, "Voxelization quaternion must be finite and nonzero.");
			break;
	}
	if (parameters.position_mode != POSITION_UNSPECIFIED) {
		ERR_FAIL_COND_V_MSG((parameters.position_fixed_x && !Math::is_finite(parameters.position.x)) ||
						(parameters.position_fixed_y && !Math::is_finite(parameters.position.y)) ||
						(parameters.position_fixed_z && !Math::is_finite(parameters.position.z)),
				ERR_INVALID_PARAMETER, "Fixed voxelization position components must be finite.");
	}
	return OK;
}

Ref<VoxelizationParameters3D> VoxelizationParameters3D::copy() const {
	Ref<VoxelizationParameters3D> result;
	result.instantiate();
	result->parameters = parameters;
	return result;
}
