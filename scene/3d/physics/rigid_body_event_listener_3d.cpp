/**************************************************************************/
/*  rigid_body_event_listener_3d.cpp                                      */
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

#include "core/object/callable_mp.h"
#include "core/templates/hash_set.h"
#include "core/templates/list.h"
#include "core/templates/local_vector.h"
#include "scene/3d/mesh_instance_3d.h"
#include "scene/3d/physics/collision_polygon_3d.h"
#include "scene/3d/physics/collision_shape_3d.h"
#include "scene/3d/physics/computed_collision_shape_3d.h"
#include "scene/3d/physics/computed_mesh_3d.h"
#include "scene/3d/physics/rigid_body_3d.h"

#include <memory>

namespace RigidBody3DEventListenerHelpers {

struct OldSplitShape {
	uint32_t owner = 0;
	ObjectID node;
	RID rid;
	Ref<Shape3D> authored;
	bool disabled = false;
};

struct SplitShapeNotice {
	int index = -1;
	int from = -1;
	RID rid;
	bool claimed = false;
};

struct SplitMeshNotice {
	RID rid;
	int from = -1;
	bool claimed = false;
};

struct OldSplitMesh {
	ObjectID node;
	Ref<Mesh> authored;
	Ref<Material> material_override;
	Ref<Material> material_overlay;
	bool visible = true;
	uint32_t layers = 1;
	GeometryInstance3D::ShadowCastingSetting cast_shadow = GeometryInstance3D::SHADOW_CASTING_SETTING_ON;
	GeometryInstance3D::GIMode gi_mode = GeometryInstance3D::GI_MODE_STATIC;
	float transparency = 0.0f;
	float visibility_range_begin = 0.0f;
	float visibility_range_end = 0.0f;
	float visibility_range_begin_margin = 0.0f;
	float visibility_range_end_margin = 0.0f;
	GeometryInstance3D::VisibilityRangeFadeMode visibility_range_fade_mode = GeometryInstance3D::VISIBILITY_RANGE_FADE_DISABLED;
	float sorting_offset = 0.0f;
	float extra_cull_margin = 0.0f;

	OldSplitMesh() = default;
	OldSplitMesh(const GeometryInstance3D &p_source, const Ref<Mesh> &p_authored, const Ref<Material> &p_material_override) :
			node(p_source.get_instance_id()),
			authored(p_authored),
			material_override(p_material_override),
			material_overlay(p_source.get_material_overlay()),
			visible(p_source.is_visible()),
			layers(p_source.get_layer_mask()),
			cast_shadow(p_source.get_cast_shadows_setting()),
			gi_mode(p_source.get_gi_mode()),
			transparency(p_source.get_transparency()),
			visibility_range_begin(p_source.get_visibility_range_begin()),
			visibility_range_end(p_source.get_visibility_range_end()),
			visibility_range_begin_margin(p_source.get_visibility_range_begin_margin()),
			visibility_range_end_margin(p_source.get_visibility_range_end_margin()),
			visibility_range_fade_mode(p_source.get_visibility_range_fade_mode()),
			sorting_offset(p_source.get_sorting_offset()),
			extra_cull_margin(p_source.get_extra_cull_margin()) {}

	void apply_look(GeometryInstance3D &p_target) const {
		p_target.set_visible(visible);
		p_target.set_layer_mask(layers);
		p_target.set_cast_shadows_setting(cast_shadow);
		p_target.set_gi_mode(gi_mode);
		p_target.set_transparency(transparency);
		p_target.set_visibility_range_begin(visibility_range_begin);
		p_target.set_visibility_range_end(visibility_range_end);
		p_target.set_visibility_range_begin_margin(visibility_range_begin_margin);
		p_target.set_visibility_range_end_margin(visibility_range_end_margin);
		p_target.set_visibility_range_fade_mode(visibility_range_fade_mode);
		p_target.set_sorting_offset(sorting_offset);
		p_target.set_extra_cull_margin(extra_cull_margin);
		p_target.set_material_overlay(material_overlay);
		if (material_override.is_valid()) {
			p_target.set_material_override(material_override);
		}
	}
};

struct SplitPieceNotice {
	RID rid;
	bool claimed = false;
	bool usable = true;
	LocalVector<SplitShapeNotice> shapes;
	LocalVector<SplitMeshNotice> meshes;
};

struct SplitFactoryResult {
	ObjectID node;
	bool declined = false;
};

struct ScriptCalls {
	Vector<Callable> calls;
	Callable after_release;
	bool ready = false;
	uint64_t deferred_split = 0;
	ObjectID claim_server;
	TypedArray<RID> unassigned_claims;
};

inline void release_split_claims(ObjectID p_server_id, const TypedArray<RID> &p_rids) {
	for (int i = 0; i < p_rids.size(); i++) {
		PhysicsServer3D *server = ObjectDB::get_instance<PhysicsServer3D>(p_server_id);
		if (!server) {
			return;
		}
		server->free_rid(p_rids[i]);
	}
}

struct SplitNotices {
	ObjectID server_id;
	LocalVector<SplitPieceNotice> pieces;
	Vector<OldSplitShape> old_shapes;
	Vector<OldSplitMesh> old_meshes;
	Vector<Callable> script_calls;

	TypedArray<RID> take_unassigned_claims() {
		TypedArray<RID> remaining;
		for (SplitPieceNotice &piece : pieces) {
			for (SplitMeshNotice &mesh : piece.meshes) {
				if (mesh.claimed) {
					remaining.push_back(mesh.rid);
					mesh.claimed = false;
				}
			}
			for (SplitShapeNotice &shape : piece.shapes) {
				if (shape.claimed) {
					remaining.push_back(shape.rid);
					shape.claimed = false;
				}
			}
			if (piece.claimed) {
				remaining.push_back(piece.rid);
				piece.claimed = false;
			}
		}
		return remaining;
	}

	~SplitNotices() {
		release_split_claims(server_id, take_unassigned_claims());
	}
};

} // namespace RigidBody3DEventListenerHelpers

class RigidBody3DEventListener : public PhysicsBodyEventListener3D {
	GDSOFTCLASS(RigidBody3DEventListener, PhysicsBodyEventListener3D);

	using OldSplitMesh = RigidBody3DEventListenerHelpers::OldSplitMesh;
	using OldSplitShape = RigidBody3DEventListenerHelpers::OldSplitShape;
	using ScriptCalls = RigidBody3DEventListenerHelpers::ScriptCalls;
	using SplitFactoryResult = RigidBody3DEventListenerHelpers::SplitFactoryResult;
	using SplitMeshNotice = RigidBody3DEventListenerHelpers::SplitMeshNotice;
	using SplitNotices = RigidBody3DEventListenerHelpers::SplitNotices;
	using SplitPieceNotice = RigidBody3DEventListenerHelpers::SplitPieceNotice;
	using SplitShapeNotice = RigidBody3DEventListenerHelpers::SplitShapeNotice;

	ObjectID body_id;
	ObjectID intended_parent_id;
	std::unique_ptr<SplitNotices> pending;
	List<ScriptCalls> pending_script_calls;
	uint64_t next_deferred_split = 0;
	bool dispatching_script_calls = false;
	bool waiting_for_attachment = false;

	static Vector<OldSplitMesh> _collect_meshes(const RigidBody3D &p_body);
	static Vector<OldSplitShape> _collect_shapes(const RigidBody3D &p_body);
	static void _forget_owner(Node *p_shape);
	static void _reconcile_keeper(RigidBody3D &p_body, const SplitNotices &p_split, LocalVector<ObjectID> &r_departing_nodes);
	static bool _check_factory_node(RigidBody3D *p_node, const HashSet<ObjectID> &p_used_nodes, int p_index);
	static void _delete_orphan(ObjectID p_node_id);
	static void _replace_child(ObjectID p_body_id, ObjectID p_old_id, ObjectID p_new_id);
	static void _draw_meshes(ObjectID p_body_id);
	static void _flush_piece_calls(const Array &p_listeners);
	static void _finish_additions(const Ref<PhysicsBodyEventListener3D> &p_listener, ObjectID p_parent_id, const Array &p_deferred, uint64_t p_split_id);
	static void _add_shape(ObjectID p_piece_id, const OldSplitShape &p_old, SplitShapeNotice &r_shape);
	static void _add_mesh(ObjectID p_piece_id, const OldSplitMesh &p_old, SplitMeshNotice &r_mesh, bool p_replace);

	SplitPieceNotice *_find_pending_piece(RID p_piece);
	void _replace_changed_shape(RigidBody3D &p_body, int p_shape_idx);
	RigidBody3D *_get_script_body() const;
	void _flush_script_calls();
	void _publish_split(const Array &p_pieces, const Array &p_listeners);
	void _publish_crumble(const PackedVector3Array &p_positions, const PackedFloat32Array &p_masses, bool p_emptied);
	void _call_mesh_changed(int p_mesh_idx, RID p_mesh);
	void _call_shape_changed(int p_shape_idx);
	void _call_split_ended();
	void _call_split_mesh(RID p_piece, int p_mesh_idx, RID p_mesh, int p_from_mesh_idx);
	void _call_split_piece(RID p_piece, double p_mass_share);
	void _call_split_shape(RID p_piece, int p_shape_idx, RID p_shape, int p_from_shape_idx);

public:
	void crumbled(RID p_body, const PackedVector3Array &p_positions, const PackedFloat32Array &p_masses, bool p_emptied) override;
	void split_piece(RID p_body, RID p_piece, double p_mass_share) override;
	void split_shape(RID p_piece, int p_shape_idx, RID p_shape, int p_from_shape_idx) override;
	void split_mesh(RID p_piece, int p_mesh_idx, RID p_mesh, int p_from_mesh_idx) override;
	void split_ended(RID p_body) override;
	void mesh_changed(RID p_body, int p_mesh_idx, RID p_mesh) override;
	void shape_changed(RID p_body, int p_shape_idx) override;

	explicit RigidBody3DEventListener(ObjectID p_body_id, ObjectID p_parent_id = ObjectID()) :
			body_id(p_body_id),
			intended_parent_id(p_parent_id),
			waiting_for_attachment(p_parent_id.is_valid()) {}
	~RigidBody3DEventListener();
};

Ref<PhysicsBodyEventListener3D> RigidBody3D::_create_body_event_listener(ObjectID p_body) {
	return Ref<PhysicsBodyEventListener3D>(memnew(RigidBody3DEventListener(p_body)));
}

Vector<RigidBody3DEventListener::OldSplitShape> RigidBody3DEventListener::_collect_shapes(const RigidBody3D &p_body) {
	Vector<OldSplitShape> result;
	for (const KeyValue<uint32_t, CollisionObject3D::ShapeData> &entry : p_body.shapes) {
		for (const CollisionObject3D::ShapeData::ShapeBase &slot : entry.value.shapes) {
			if (slot.index >= result.size()) {
				result.resize(slot.index + 1);
			}
			OldSplitShape &source = result.write[slot.index];
			source.owner = entry.key;
			source.node = entry.value.owner_id;
			source.authored = slot.shape;
			source.disabled = entry.value.disabled;
			if (const ComputedCollisionShape3D *computed = ObjectDB::get_instance<ComputedCollisionShape3D>(source.node)) {
				source.authored = computed->get_authored_shape();
				source.rid = computed->claimed_shape;
			}
			if (source.rid.is_null() && source.authored.is_valid()) {
				source.rid = source.authored->get_rid();
			}
		}
	}
	return result;
}

Vector<RigidBody3DEventListener::OldSplitMesh> RigidBody3DEventListener::_collect_meshes(const RigidBody3D &p_body) {
	Vector<OldSplitMesh> result;
	for (int i = 0; i < p_body.get_child_count(); i++) {
		Node *child = p_body.get_child(i);
		if (const ComputedMesh3D *computed = Object::cast_to<ComputedMesh3D>(child)) {
			result.push_back(OldSplitMesh(*computed, computed->get_authored_mesh(), computed->get_material_override()));
		} else if (const MeshInstance3D *mesh = Object::cast_to<MeshInstance3D>(child)) {
			const Ref<Mesh> authored = mesh->get_mesh();
			if (authored.is_valid()) {
				Ref<Material> material = mesh->get_material_override();
				if (material.is_null() && authored->get_surface_count() > 0) {
					material = mesh->get_active_material(0);
				}
				result.push_back(OldSplitMesh(*mesh, authored, material));
			}
		}
	}
	return result;
}

void RigidBody3DEventListener::_forget_owner(Node *p_shape) {
	if (CollisionShape3D *authored = Object::cast_to<CollisionShape3D>(p_shape)) {
		authored->collision_object = nullptr;
		authored->owner_id = 0;
	} else if (ComputedCollisionShape3D *computed = Object::cast_to<ComputedCollisionShape3D>(p_shape)) {
		computed->body_id = ObjectID();
	}
}

void RigidBody3DEventListener::_reconcile_keeper(RigidBody3D &p_body, const SplitNotices &p_split, LocalVector<ObjectID> &r_departing_nodes) {
	HashMap<int, int> kept;
	for (const SplitShapeNotice &shape : p_split.pieces[0].shapes) {
		if (shape.from >= 0) {
			kept.insert(shape.from, shape.index);
		}
	}

	HashSet<int> removed;
	for (uint32_t i = 1; i < p_split.pieces.size(); i++) {
		for (const SplitShapeNotice &shape : p_split.pieces[i].shapes) {
			if (shape.from >= 0 && !kept.has(shape.from)) {
				removed.insert(shape.from);
			}
		}
	}
	Vector<int> removed_indices;
	for (int index : removed) {
		removed_indices.push_back(index);
	}
	removed_indices.sort();

	for (int index : removed_indices) {
		if (index >= p_split.old_shapes.size()) {
			continue;
		}
		const OldSplitShape &old = p_split.old_shapes[index];
		RBMap<uint32_t, CollisionObject3D::ShapeData>::Element *entry = p_body.shapes.find(old.owner);
		if (!entry) {
			continue;
		}
		CollisionObject3D::ShapeData *owner = &entry->value();
		for (int slot = 0; slot < owner->shapes.size(); slot++) {
			if (owner->shapes[slot].index == index) {
				p_body._forget_shape_owner_slot(old.owner, slot);
				if (owner->shapes.is_empty()) {
					_forget_owner(ObjectDB::get_instance<Node>(old.node));
					p_body.shapes.erase(old.owner);
					if (old.node.is_valid()) {
						r_departing_nodes.push_back(old.node);
					}
				}
				break;
			}
		}
	}
	for (KeyValue<uint32_t, CollisionObject3D::ShapeData> &entry : p_body.shapes) {
		for (int slot = 0; slot < entry.value.shapes.size(); slot++) {
			CollisionObject3D::ShapeData::ShapeBase &shape = entry.value.shapes.write[slot];
			const int *index = kept.getptr(shape.index);
			shape.index = index ? *index : shape.index - removed_indices.bsearch(shape.index, true);
		}
	}
}

RigidBody3DEventListener::SplitPieceNotice *RigidBody3DEventListener::_find_pending_piece(RID p_piece) {
	if (pending) {
		for (SplitPieceNotice &piece : pending->pieces) {
			if (piece.rid == p_piece) {
				return &piece;
			}
		}
	}
	return nullptr;
}

void RigidBody3DEventListener::split_piece(RID p_body, RID p_piece, double p_mass_share) {
	RigidBody3D *body = ObjectDB::get_instance<RigidBody3D>(body_id);
	if (!body || body->get_rid() != p_body) {
		return;
	}
	PhysicsServer3D *server = PhysicsServer3D::get_singleton();
	if (p_piece == p_body) {
		pending = std::make_unique<SplitNotices>();
		pending->server_id = server->get_instance_id();
		pending->old_shapes = _collect_shapes(*body);
		pending->old_meshes = _collect_meshes(*body);
	}
	ERR_FAIL_NULL(pending.get());
	pending->script_calls.push_back(callable_mp(this, &RigidBody3DEventListener::_call_split_piece).bind(p_piece, p_mass_share));
	SplitPieceNotice piece;
	piece.rid = p_piece;
	if (p_piece != p_body) {
		piece.claimed = server->body_claim(p_piece) == OK;
		piece.usable = piece.claimed;
		if (!piece.claimed) {
			ERR_PRINT("Could not claim a split body's piece.");
		}
	}
	pending->pieces.push_back(std::move(piece));
}

void RigidBody3DEventListener::split_shape(RID p_piece, int p_shape_idx, RID p_shape, int p_from_shape_idx) {
	SplitPieceNotice *piece = _find_pending_piece(p_piece);
	ERR_FAIL_NULL(piece);
	pending->script_calls.push_back(callable_mp(this, &RigidBody3DEventListener::_call_split_shape).bind(p_piece, p_shape_idx, p_shape, p_from_shape_idx));
	SplitShapeNotice shape = { p_shape_idx, p_from_shape_idx, p_shape, false };
	if (p_piece == pending->pieces[0].rid) {
		piece->shapes.push_back(shape);
		return;
	}
	const Error claim = PhysicsServer3D::get_singleton()->shape_claim(p_shape);
	shape.claimed = claim == OK;
	if (!shape.claimed && claim != ERR_INVALID_PARAMETER) {
		piece->usable = false;
		ERR_PRINT("Could not claim a split body's shape.");
	}
	piece->shapes.push_back(shape);
}

void RigidBody3DEventListener::split_mesh(RID p_piece, int p_mesh_idx, RID p_mesh, int p_from_mesh_idx) {
	SplitPieceNotice *piece = _find_pending_piece(p_piece);
	ERR_FAIL_NULL(piece);
	pending->script_calls.push_back(callable_mp(this, &RigidBody3DEventListener::_call_split_mesh).bind(p_piece, p_mesh_idx, p_mesh, p_from_mesh_idx));
	const Error claim = PhysicsServer3D::get_singleton()->mesh_claim(p_mesh);
	SplitMeshNotice mesh = { p_mesh, p_from_mesh_idx, claim == OK };
	if (!mesh.claimed && claim != ERR_INVALID_PARAMETER) {
		piece->usable = false;
		ERR_PRINT("Could not claim a split body's mesh.");
	}
	piece->meshes.push_back(mesh);
}

void RigidBody3DEventListener::_delete_orphan(ObjectID p_node_id) {
	Node *node = ObjectDB::get_instance<Node>(p_node_id);
	if (node && node->get_parent() == nullptr) {
		memdelete(node);
	}
}

void RigidBody3DEventListener::_replace_child(ObjectID p_body_id, ObjectID p_old_id, ObjectID p_new_id) {
	struct Child {
		ObjectID node;
		ObjectID owner;
		Transform3D transform;
		bool adjust_transform = false;
	};

	RigidBody3D *body = ObjectDB::get_instance<RigidBody3D>(p_body_id);
	Node *old = ObjectDB::get_instance<Node>(p_old_id);
	Node *node = ObjectDB::get_instance<Node>(p_new_id);
	ERR_FAIL_NULL(node);
	StringName name;
	ObjectID owner_id;
	int index = -1;
	LocalVector<Child> children;
	if (body && old && old->get_parent() == body) {
		name = old->get_name();
		index = old->get_index();
		if (const Node *owner = old->get_owner()) {
			owner_id = owner->get_instance_id();
		}
		const Node3D *old_mesh = Object::cast_to<ComputedMesh3D>(node) ? Object::cast_to<Node3D>(old) : nullptr;
		Transform3D mesh_transform;
		if (old_mesh) {
			mesh_transform = old_mesh->get_transform();
			if (old_mesh->is_inside_tree() && old_mesh->is_set_as_top_level()) {
				mesh_transform = body->get_global_transform().affine_inverse() * old_mesh->get_global_transform();
			}
		}
		for (int i = 0; i < old->get_child_count(); i++) {
			Node *child = old->get_child(i);
			Child saved;
			saved.node = child->get_instance_id();
			if (const Node *owner = child->get_owner()) {
				saved.owner = owner == old ? p_new_id : owner->get_instance_id();
			}
			if (const Node3D *spatial = Object::cast_to<Node3D>(child); old_mesh && spatial && !spatial->is_set_as_top_level()) {
				saved.transform = mesh_transform * spatial->get_transform();
				saved.adjust_transform = true;
			}
			children.push_back(saved);
		}
		body->remove_child(old);
		old = ObjectDB::get_instance<Node>(p_old_id);
		if (old && old->get_parent() && old->get_parent()->get_instance_id() == p_body_id) {
			_delete_orphan(p_new_id);
			return;
		}
		node = ObjectDB::get_instance<Node>(p_new_id);
		if (node) {
			node->set_name(name);
		}
	}

	for (const Child &saved : children) {
		old = ObjectDB::get_instance<Node>(p_old_id);
		node = ObjectDB::get_instance<Node>(p_new_id);
		Node *child = ObjectDB::get_instance<Node>(saved.node);
		if (!node || !old || old->get_parent() || !child || child->get_parent() != old) {
			continue;
		}
		old->remove_child(child);
		child = ObjectDB::get_instance<Node>(saved.node);
		if (saved.adjust_transform && child && !child->get_parent()) {
			Object::cast_to<Node3D>(child)->set_transform(saved.transform);
		}
		child = ObjectDB::get_instance<Node>(saved.node);
		node = ObjectDB::get_instance<Node>(p_new_id);
		if (child && !child->get_parent() && node) {
			node->add_child(child);
		}
		_delete_orphan(saved.node);
	}
	if (index >= 0) {
		_delete_orphan(p_old_id);
	}

	body = ObjectDB::get_instance<RigidBody3D>(p_body_id);
	node = ObjectDB::get_instance<Node>(p_new_id);
	if (!body || !node) {
		_delete_orphan(p_new_id);
		return;
	}
	body->add_child(node);
	body = ObjectDB::get_instance<RigidBody3D>(p_body_id);
	node = ObjectDB::get_instance<Node>(p_new_id);
	if (body && node && node->get_parent() == body && index >= 0 && index < body->get_child_count()) {
		body->move_child(node, index);
	}

	node = ObjectDB::get_instance<Node>(p_new_id);
	Node *owner = ObjectDB::get_instance<Node>(owner_id);
	if (node && owner && owner->is_ancestor_of(node)) {
		node->set_owner(owner);
	}
	for (const Child &saved : children) {
		Node *child = ObjectDB::get_instance<Node>(saved.node);
		owner = ObjectDB::get_instance<Node>(saved.owner);
		if (child && owner && owner->is_ancestor_of(child)) {
			child->set_owner(owner);
		}
	}
	_delete_orphan(p_new_id);
}

void RigidBody3DEventListener::_add_shape(ObjectID p_piece_id, const OldSplitShape &p_old, SplitShapeNotice &r_shape) {
	RigidBody3D *piece = ObjectDB::get_instance<RigidBody3D>(p_piece_id);
	if (!piece) {
		return;
	}
	if (!r_shape.claimed && p_old.rid == r_shape.rid) {
		Node *old = ObjectDB::get_instance<Node>(p_old.node);
		CollisionShape3D *authored = Object::cast_to<CollisionShape3D>(old);
		ComputedCollisionShape3D *computed = Object::cast_to<ComputedCollisionShape3D>(old);
		if ((!authored && !computed) || (authored && authored->collision_object) || (computed && computed->body_id.is_valid())) {
			return;
		}
		if (Node *parent = old->get_parent()) {
			parent->remove_child(old);
		}
		piece = ObjectDB::get_instance<RigidBody3D>(p_piece_id);
		old = ObjectDB::get_instance<Node>(p_old.node);
		if (!piece || !old || old->get_parent()) {
			_delete_orphan(p_old.node);
			return;
		}
		if (authored) {
			authored = Object::cast_to<CollisionShape3D>(old);
			const Transform3D pose = PhysicsServer3D::get_singleton()->body_get_shape_transform(piece->get_rid(), r_shape.index);
			authored->adopting_split_slot = true;
			const bool notify_local = authored->is_local_transform_notification_enabled();
			authored->set_notify_local_transform(false);
			authored->set_transform(pose);
			authored->set_notify_local_transform(notify_local);
			authored->owner_id = piece->_add_shape_owner_at(authored, r_shape.index, authored->shape, pose, authored->disabled);
			authored->collision_object = piece;
		} else if (computed) {
			computed = Object::cast_to<ComputedCollisionShape3D>(old);
			if (computed->adopt_body_shape(*piece, r_shape.index, p_old.disabled) != OK) {
				_delete_orphan(p_old.node);
				return;
			}
		} else {
			_delete_orphan(p_old.node);
			return;
		}
		piece->add_child(ObjectDB::get_instance<Node>(p_old.node));
		_delete_orphan(p_old.node);
	} else if (r_shape.claimed) {
		ComputedCollisionShape3D *computed = memnew(ComputedCollisionShape3D(p_old.authored, r_shape.rid));
		r_shape.claimed = false;
		const ObjectID computed_id = computed->get_instance_id();
		if (computed->adopt_body_shape(*piece, r_shape.index, false) == OK) {
			piece->add_child(computed);
		}
		_delete_orphan(computed_id);
	}
}

void RigidBody3DEventListener::_add_mesh(ObjectID p_piece_id, const OldSplitMesh &p_old, SplitMeshNotice &r_mesh, bool p_replace) {
	if (!r_mesh.claimed || !ObjectDB::get_instance<RigidBody3D>(p_piece_id)) {
		return;
	}
	ComputedMesh3D *mesh = memnew(ComputedMesh3D(p_old.authored, r_mesh.rid));
	r_mesh.claimed = false;
	if (p_old.node.is_valid()) {
		p_old.apply_look(*mesh);
	}
	const ObjectID mesh_id = mesh->get_instance_id();
	_replace_child(p_piece_id, p_replace ? p_old.node : ObjectID(), mesh_id);
	mesh = ObjectDB::get_instance<ComputedMesh3D>(mesh_id);
	if (mesh && mesh->is_inside_tree()) {
		ERR_FAIL_COND_MSG(mesh->draw_claimed_mesh() != OK, "Could not bind a computed physics mesh to its instance.");
	}
}

void RigidBody3DEventListener::_draw_meshes(ObjectID p_body_id) {
	const RigidBody3D *body = ObjectDB::get_instance<RigidBody3D>(p_body_id);
	if (!body || !body->is_inside_tree()) {
		return;
	}
	Vector<ObjectID> meshes;
	for (int i = 0; i < body->get_child_count(); i++) {
		const ComputedMesh3D *mesh = Object::cast_to<ComputedMesh3D>(body->get_child(i));
		if (mesh) {
			meshes.push_back(mesh->get_instance_id());
		}
	}
	for (ObjectID id : meshes) {
		ComputedMesh3D *mesh = ObjectDB::get_instance<ComputedMesh3D>(id);
		if (mesh && mesh->is_inside_tree() && mesh->draw_claimed_mesh() != OK) {
			ERR_PRINT("Could not bind a computed physics mesh to its instance.");
		}
	}
}

bool RigidBody3DEventListener::_check_factory_node(RigidBody3D *p_node, const HashSet<ObjectID> &p_used_nodes, int p_index) {
	const String prefix = vformat("_create_pieces result %d ", p_index);
	ERR_FAIL_COND_V_MSG(p_node == nullptr, false, prefix + "is not a RigidBody3D.");
	ERR_FAIL_COND_V_MSG(p_node->get_parent() || p_node->is_inside_tree(), false, prefix + "already has a parent or belongs to the scene tree.");
	ERR_FAIL_COND_V_MSG(p_node->_has_adopted_body(), false, prefix + "already owns a claimed piece.");
	ERR_FAIL_COND_V_MSG(p_used_nodes.has(p_node->get_instance_id()), false, prefix + "duplicates an earlier node.");
	for (int child = 0; child < p_node->get_child_count(true); child++) {
		Node *existing = p_node->get_child(child, true);
		ERR_FAIL_COND_V_MSG(Object::cast_to<CollisionShape3D>(existing) || Object::cast_to<CollisionPolygon3D>(existing), false, prefix + "already has a collision shape child.");
	}
	return true;
}

void RigidBody3DEventListener::_publish_split(const Array &p_pieces, const Array &p_listeners) {
	RigidBody3D *body = ObjectDB::get_instance<RigidBody3D>(body_id);
	if (body && body->is_inside_tree() && !body->is_queued_for_deletion()) {
		TypedArray<RigidBody3D> nodes;
		nodes.push_back(body);
		for (int i = 0; i < p_pieces.size(); i++) {
			const ObjectID piece_id = p_pieces[i];
			RigidBody3D *piece = ObjectDB::get_instance<RigidBody3D>(piece_id);
			if (piece && piece->is_inside_tree() && !piece->is_queued_for_deletion()) {
				nodes.push_back(piece);
			}
		}
		body->emit_signal(SNAME("split"), nodes);
	}
	_flush_piece_calls(p_listeners);
}

void RigidBody3DEventListener::_flush_piece_calls(const Array &p_listeners) {
	for (int i = 0; i < p_listeners.size(); i++) {
		const Ref<PhysicsBodyEventListener3D> listener = p_listeners[i];
		RigidBody3DEventListener *piece = Object::cast_to<RigidBody3DEventListener>(listener.ptr());
		if (piece) {
			piece->waiting_for_attachment = false;
			piece->_flush_script_calls();
		}
	}
}

void RigidBody3DEventListener::_finish_additions(const Ref<PhysicsBodyEventListener3D> &p_listener, ObjectID p_parent_id, const Array &p_deferred, uint64_t p_split_id) {
	RigidBody3DEventListener *listener = Object::cast_to<RigidBody3DEventListener>(p_listener.ptr());
	ERR_FAIL_NULL(listener);
	for (int i = 0; i < p_deferred.size(); i++) {
		const ObjectID node_id = p_deferred[i];
		RigidBody3D *node = ObjectDB::get_instance<RigidBody3D>(node_id);
		Node *parent = ObjectDB::get_instance<Node>(p_parent_id);
		const RigidBody3D *source = ObjectDB::get_instance<RigidBody3D>(listener->body_id);
		if (node && !node->get_parent() && !node->is_queued_for_deletion() && parent && source && !source->is_queued_for_deletion()) {
			parent->add_child(node);
		}
		_delete_orphan(node_id);
		_draw_meshes(node_id);
	}
	for (ScriptCalls &batch : listener->pending_script_calls) {
		if (batch.deferred_split == p_split_id) {
			batch.ready = true;
			break;
		}
	}
	listener->_flush_script_calls();
}

void RigidBody3DEventListener::split_ended(RID p_body) {
	const Ref<PhysicsBodyEventListener3D> keep_alive(this);
	std::unique_ptr<SplitNotices> split = std::move(pending);
	ERR_FAIL_COND(!split || split->pieces.is_empty() || split->pieces[0].rid != p_body);
	RigidBody3D *original = ObjectDB::get_instance<RigidBody3D>(body_id);
	if (!original || original->is_queued_for_deletion()) {
		return;
	}
	// Reserve the split's place before the factory or tree notifications can report more events.
	ScriptCalls &batch = pending_script_calls.push_back(ScriptCalls())->get();
	batch.calls = std::move(split->script_calls);
	const ObjectID original_id = body_id;
	Node *parent = original->get_parent();
	const ObjectID parent_id = parent ? parent->get_instance_id() : intended_parent_id;
	LocalVector<ObjectID> departing_nodes;
	_reconcile_keeper(*original, *split, departing_nodes);

	TypedArray<RID> piece_rids;
	for (uint32_t i = 1; i < split->pieces.size(); i++) {
		piece_rids.push_back(split->pieces[i].rid);
	}
	TypedArray<RigidBody3D> returned;
	const bool scripted = !piece_rids.is_empty() && GDVIRTUAL_CALL_PTR(original, _create_pieces, piece_rids, returned);
	if (scripted && returned.size() != piece_rids.size()) {
		ERR_PRINT("_create_pieces must return one node or null for each piece.");
	}

	HashSet<ObjectID> used_nodes;
	Vector<SplitFactoryResult> factory;
	factory.resize(piece_rids.size());
	if (scripted) {
		// Validate before adding the first sibling. Entering a tree can run script.
		for (int i = 0; i < returned.size() && i < piece_rids.size(); i++) {
			bool freed = false;
			Object *object = returned[i].get_validated_object_with_check(freed);
			SplitFactoryResult &result = factory.write[i];
			if (!object) {
				result.declined = true;
				continue;
			}
			RigidBody3D *node = Object::cast_to<RigidBody3D>(object);
			if (_check_factory_node(node, used_nodes, i)) {
				result.node = node->get_instance_id();
				used_nodes.insert(result.node);
			}
		}
	}

	Array deferred;
	Array attached;
	Array piece_listeners;
	for (uint32_t i = 1; i < split->pieces.size(); i++) {
		SplitPieceNotice &piece = split->pieces[i];
		original = ObjectDB::get_instance<RigidBody3D>(original_id);
		parent = ObjectDB::get_instance<Node>(parent_id);
		SplitFactoryResult &choice = factory.write[i - 1];
		if (!piece.usable || choice.declined || !original || original->is_queued_for_deletion() || !parent) {
			continue;
		}

		RigidBody3D *node = ObjectDB::get_instance<RigidBody3D>(choice.node);
		if (choice.node.is_valid() && (!node || node->is_queued_for_deletion())) {
			continue;
		}
		if (!node) {
			node = memnew(RigidBody3D(RigidBody3D::WithoutBody{}));
		} else if (!_check_factory_node(node, HashSet<ObjectID>(), i - 1)) {
			node = memnew(RigidBody3D(RigidBody3D::WithoutBody{}));
		}
		choice.node = ObjectID();
		const ObjectID node_id = node->get_instance_id();
		Ref<PhysicsBodyEventListener3D> listener = memnew(RigidBody3DEventListener(node_id, parent_id));
		if (node->adopt_claimed_body(piece.rid, *original, listener, Object::cast_to<Node3D>(parent)) != OK) {
			_delete_orphan(node_id);
			continue;
		}
		piece.claimed = false;
		for (SplitShapeNotice &shape : piece.shapes) {
			const OldSplitShape old = shape.from >= 0 && shape.from < split->old_shapes.size() ? split->old_shapes[shape.from] : OldSplitShape();
			_add_shape(node_id, old, shape);
		}
		for (SplitMeshNotice &mesh : piece.meshes) {
			const OldSplitMesh old = mesh.from >= 0 && mesh.from < split->old_meshes.size() ? split->old_meshes[mesh.from] : OldSplitMesh();
			_add_mesh(node_id, old, mesh, false);
		}

		node = ObjectDB::get_instance<RigidBody3D>(node_id);
		parent = ObjectDB::get_instance<Node>(parent_id);
		original = ObjectDB::get_instance<RigidBody3D>(original_id);
		if (!node || !parent || !original || original->is_queued_for_deletion()) {
			_delete_orphan(node_id);
			continue;
		}
		parent->add_child(node);
		node = ObjectDB::get_instance<RigidBody3D>(node_id);
		if (node && !node->get_parent()) {
			deferred.push_back(node_id);
		} else {
			_draw_meshes(node_id);
		}
		attached.push_back(node_id);
		piece_listeners.push_back(listener);
	}

	for (const SplitFactoryResult &choice : factory) {
		_delete_orphan(choice.node);
	}
	for (ObjectID id : departing_nodes) {
		Node *node = ObjectDB::get_instance<Node>(id);
		if (node && (!node->get_parent() || node->get_parent()->get_instance_id() == original_id)) {
			memdelete(node);
		}
	}
	for (SplitMeshNotice &mesh : split->pieces[0].meshes) {
		const OldSplitMesh old = mesh.from >= 0 && mesh.from < split->old_meshes.size() ? split->old_meshes[mesh.from] : OldSplitMesh();
		_add_mesh(original_id, old, mesh, true);
	}
	batch.calls.push_back(callable_mp(this, &RigidBody3DEventListener::_call_split_ended));
	batch.after_release = callable_mp(this, &RigidBody3DEventListener::_publish_split).bind(attached, piece_listeners);
	batch.claim_server = split->server_id;
	batch.unassigned_claims = split->take_unassigned_claims();
	if (!deferred.is_empty()) {
		batch.deferred_split = ++next_deferred_split;
		callable_mp_static(&RigidBody3DEventListener::_finish_additions).call_deferred(keep_alive, parent_id, deferred, batch.deferred_split);
	} else {
		batch.ready = true;
		_flush_script_calls();
	}
}

void RigidBody3DEventListener::shape_changed(RID p_body, int p_shape_idx) {
	const Ref<PhysicsBodyEventListener3D> keep_alive(this);
	RigidBody3D *body = ObjectDB::get_instance<RigidBody3D>(body_id);
	if (!body || body->get_rid() != p_body) {
		return;
	}
	ScriptCalls &batch = pending_script_calls.push_back(ScriptCalls())->get();
	batch.calls.push_back(callable_mp(this, &RigidBody3DEventListener::_call_shape_changed).bind(p_shape_idx));
	_replace_changed_shape(*body, p_shape_idx);
	batch.ready = true;
	_flush_script_calls();
}

void RigidBody3DEventListener::_replace_changed_shape(RigidBody3D &p_body, int p_shape_idx) {
	const Vector<OldSplitShape> old_shapes = _collect_shapes(p_body);
	if (p_shape_idx < 0 || p_shape_idx >= old_shapes.size()) {
		return;
	}
	const OldSplitShape &old = old_shapes[p_shape_idx];
	CollisionShape3D *authored = ObjectDB::get_instance<CollisionShape3D>(old.node);
	if (!authored || old.authored.is_null() || authored->get_parent() != &p_body) {
		return;
	}

	ComputedCollisionShape3D *computed = memnew(ComputedCollisionShape3D(old.authored, RID()));
	const ObjectID computed_id = computed->get_instance_id();
	if (computed->adopt_body_shape(p_body, p_shape_idx, old.disabled) != OK) {
		memdelete(computed);
		return;
	}
	p_body._forget_shape_owner_slot(old.owner, 0);
	p_body.shapes.erase(old.owner);
	_forget_owner(authored);
	_replace_child(body_id, old.node, computed_id);
}

void RigidBody3DEventListener::mesh_changed(RID p_body, int p_mesh_idx, RID p_mesh) {
	const Ref<PhysicsBodyEventListener3D> keep_alive(this);
	RigidBody3D *body = ObjectDB::get_instance<RigidBody3D>(body_id);
	if (!body || body->get_rid() != p_body) {
		return;
	}
	ScriptCalls &batch = pending_script_calls.push_back(ScriptCalls())->get();
	batch.calls.push_back(callable_mp(this, &RigidBody3DEventListener::_call_mesh_changed).bind(p_mesh_idx, p_mesh));
	const Vector<OldSplitMesh> meshes = _collect_meshes(*body);
	const OldSplitMesh old = p_mesh_idx >= 0 && p_mesh_idx < meshes.size() ? meshes[p_mesh_idx] : OldSplitMesh();
	PhysicsServer3D *server = PhysicsServer3D::get_singleton();
	batch.claim_server = server->get_instance_id();
	SplitMeshNotice mesh = { p_mesh, p_mesh_idx, server->mesh_claim(p_mesh) == OK };
	if (mesh.claimed) {
		_add_mesh(body_id, old, mesh, true);
		if (mesh.claimed) {
			batch.unassigned_claims.push_back(mesh.rid);
		}
	} else {
		ERR_PRINT("Could not claim a changed physics mesh.");
	}
	batch.ready = true;
	_flush_script_calls();
}

void RigidBody3DEventListener::crumbled(RID p_body, const PackedVector3Array &p_positions, const PackedFloat32Array &p_masses, bool p_emptied) {
	const RigidBody3D *body = ObjectDB::get_instance<RigidBody3D>(body_id);
	if (!body || body->get_rid() != p_body) {
		return;
	}
	ScriptCalls &batch = pending_script_calls.push_back(ScriptCalls())->get();
	batch.calls.push_back(callable_mp(this, &RigidBody3DEventListener::_publish_crumble).bind(p_positions, p_masses, p_emptied));
	batch.ready = true;
	_flush_script_calls();
}

void RigidBody3DEventListener::_publish_crumble(const PackedVector3Array &p_positions, const PackedFloat32Array &p_masses, bool p_emptied) {
	RigidBody3D *body = _get_script_body();
	if (!body) {
		return;
	}
	GDVIRTUAL_CALL_PTR(body, _crumbled, p_positions, p_masses, p_emptied);
	body = ObjectDB::get_instance<RigidBody3D>(body_id);
	if (!body) {
		return;
	}
	body->emit_signal(SNAME("crumbled"), p_positions, p_masses, p_emptied);
	body = ObjectDB::get_instance<RigidBody3D>(body_id);
	if (body && p_emptied) {
		body->queue_free();
	}
}

RigidBody3D *RigidBody3DEventListener::_get_script_body() const {
	RigidBody3D *body = ObjectDB::get_instance<RigidBody3D>(body_id);
	return body && !body->is_queued_for_deletion() ? body : nullptr;
}

void RigidBody3DEventListener::_flush_script_calls() {
	const RigidBody3D *body = _get_script_body();
	if (dispatching_script_calls || (body && intended_parent_id.is_valid() && (waiting_for_attachment || !body->is_inside_tree()))) {
		return;
	}
	const Ref<PhysicsBodyEventListener3D> keep_alive(this);
	dispatching_script_calls = true;
	while (!pending_script_calls.is_empty() && pending_script_calls.front()->get().ready) {
		ScriptCalls batch = std::move(pending_script_calls.front()->get());
		pending_script_calls.pop_front();
		for (const Callable &call : batch.calls) {
			call.call();
		}
		RigidBody3DEventListenerHelpers::release_split_claims(batch.claim_server, batch.unassigned_claims);
		if (batch.after_release.is_valid()) {
			batch.after_release.call();
		}
	}
	dispatching_script_calls = false;
}

void RigidBody3DEventListener::_call_mesh_changed(int p_mesh_idx, RID p_mesh) {
	if (RigidBody3D *body = _get_script_body()) {
		GDVIRTUAL_CALL_PTR(body, _mesh_changed, p_mesh_idx, p_mesh);
	}
}

void RigidBody3DEventListener::_call_shape_changed(int p_shape_idx) {
	if (RigidBody3D *body = _get_script_body()) {
		GDVIRTUAL_CALL_PTR(body, _shape_changed, p_shape_idx);
	}
}

void RigidBody3DEventListener::_call_split_ended() {
	if (RigidBody3D *body = _get_script_body()) {
		GDVIRTUAL_CALL_PTR(body, _split_ended);
	}
}

void RigidBody3DEventListener::_call_split_mesh(RID p_piece, int p_mesh_idx, RID p_mesh, int p_from_mesh_idx) {
	if (RigidBody3D *body = _get_script_body()) {
		GDVIRTUAL_CALL_PTR(body, _split_mesh, p_piece, p_mesh_idx, p_mesh, p_from_mesh_idx);
	}
}

void RigidBody3DEventListener::_call_split_piece(RID p_piece, double p_mass_share) {
	if (RigidBody3D *body = _get_script_body()) {
		GDVIRTUAL_CALL_PTR(body, _split_piece, p_piece, p_mass_share);
	}
}

void RigidBody3DEventListener::_call_split_shape(RID p_piece, int p_shape_idx, RID p_shape, int p_from_shape_idx) {
	if (RigidBody3D *body = _get_script_body()) {
		GDVIRTUAL_CALL_PTR(body, _split_shape, p_piece, p_shape_idx, p_shape, p_from_shape_idx);
	}
}

RigidBody3DEventListener::~RigidBody3DEventListener() {
	for (const ScriptCalls &batch : pending_script_calls) {
		if (!batch.unassigned_claims.is_empty()) {
			callable_mp_static(&RigidBody3DEventListenerHelpers::release_split_claims).call_deferred(batch.claim_server, batch.unassigned_claims);
		}
	}
	if (pending) {
		// A server can drop its listener during a call into the server itself.
		const TypedArray<RID> remaining = pending->take_unassigned_claims();
		if (!remaining.is_empty()) {
			callable_mp_static(&RigidBody3DEventListenerHelpers::release_split_claims).call_deferred(pending->server_id, remaining);
		}
	}
}
