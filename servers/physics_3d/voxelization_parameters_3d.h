/**************************************************************************/
/*  voxelization_parameters_3d.h                                            */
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

#include "core/io/resource.h"
#include "core/math/quaternion.h"

class VoxelizationParameters3D : public Resource {
	GDCLASS(VoxelizationParameters3D, Resource);

public:
	enum PitchMode {
		PITCH_UNSPECIFIED,
		PITCH_EXACT,
		PITCH_MAXIMUM,
	};

	enum OrientationMode {
		ORIENTATION_UNSPECIFIED,
		ORIENTATION_EULER,
		ORIENTATION_FACE_DIRECTION,
		ORIENTATION_QUATERNION,
	};

	enum PositionMode {
		POSITION_UNSPECIFIED,
		POSITION_CELL_CORNER,
		POSITION_CELL_CENTER,
	};

private:
	struct Parameters {
		PitchMode pitch_mode = PITCH_UNSPECIFIED;
		double pitch = 0.1;
		OrientationMode orientation_mode = ORIENTATION_UNSPECIFIED;
		Vector3 rotation;
		EulerOrder rotation_order = EulerOrder::YXZ;
		bool rotation_fixed_x = false;
		bool rotation_fixed_y = false;
		bool rotation_fixed_z = false;
		Vector3 face_direction = Vector3(0, 1, 0);
		Quaternion quaternion;
		PositionMode position_mode = POSITION_UNSPECIFIED;
		Vector3 position;
		bool position_fixed_x = false;
		bool position_fixed_y = false;
		bool position_fixed_z = false;
	} parameters;

	template <typename T>
	void _set_value(T &r_value, const T &p_value, bool p_changes_inspector = false) {
		if (r_value == p_value) {
			return;
		}
		r_value = p_value;
		if (p_changes_inspector) {
			notify_property_list_changed();
		}
		emit_changed();
	}

protected:
	static void _bind_methods();
	void _validate_property(PropertyInfo &p_property) const;

public:
	void set_pitch_mode(PitchMode p_value) {
		_set_value(parameters.pitch_mode, p_value, true);
	}
	PitchMode get_pitch_mode() const { return parameters.pitch_mode; }

	void set_pitch(double p_value) {
		_set_value(parameters.pitch, p_value);
	}
	double get_pitch() const { return parameters.pitch; }

	void set_orientation_mode(OrientationMode p_value) {
		_set_value(parameters.orientation_mode, p_value, true);
	}
	OrientationMode get_orientation_mode() const { return parameters.orientation_mode; }

	void set_rotation(const Vector3 &p_value) {
		_set_value(parameters.rotation, p_value);
	}
	Vector3 get_rotation() const { return parameters.rotation; }

	void set_rotation_order(EulerOrder p_value) {
		_set_value(parameters.rotation_order, p_value);
	}
	EulerOrder get_rotation_order() const { return parameters.rotation_order; }

	void set_rotation_fixed_x(bool p_value) {
		_set_value(parameters.rotation_fixed_x, p_value);
	}
	bool is_rotation_fixed_x() const { return parameters.rotation_fixed_x; }

	void set_rotation_fixed_y(bool p_value) {
		_set_value(parameters.rotation_fixed_y, p_value);
	}
	bool is_rotation_fixed_y() const { return parameters.rotation_fixed_y; }

	void set_rotation_fixed_z(bool p_value) {
		_set_value(parameters.rotation_fixed_z, p_value);
	}
	bool is_rotation_fixed_z() const { return parameters.rotation_fixed_z; }

	void set_face_direction(const Vector3 &p_value) {
		_set_value(parameters.face_direction, p_value);
	}
	Vector3 get_face_direction() const { return parameters.face_direction; }

	void set_quaternion(const Quaternion &p_value) {
		_set_value(parameters.quaternion, p_value);
	}
	Quaternion get_quaternion() const { return parameters.quaternion; }

	void set_position_mode(PositionMode p_value) {
		_set_value(parameters.position_mode, p_value, true);
	}
	PositionMode get_position_mode() const { return parameters.position_mode; }

	void set_position(const Vector3 &p_value) {
		_set_value(parameters.position, p_value);
	}
	Vector3 get_position() const { return parameters.position; }

	void set_position_fixed_x(bool p_value) {
		_set_value(parameters.position_fixed_x, p_value);
	}
	bool is_position_fixed_x() const { return parameters.position_fixed_x; }

	void set_position_fixed_y(bool p_value) {
		_set_value(parameters.position_fixed_y, p_value);
	}
	bool is_position_fixed_y() const { return parameters.position_fixed_y; }

	void set_position_fixed_z(bool p_value) {
		_set_value(parameters.position_fixed_z, p_value);
	}
	bool is_position_fixed_z() const { return parameters.position_fixed_z; }

	bool is_unspecified() const;
	Error validate() const;
	Ref<VoxelizationParameters3D> copy() const;
};

VARIANT_ENUM_CAST(VoxelizationParameters3D::PitchMode);
VARIANT_ENUM_CAST(VoxelizationParameters3D::OrientationMode);
VARIANT_ENUM_CAST(VoxelizationParameters3D::PositionMode);
