extends Node3D

var unexpected_events: int = 0


func _ready() -> void:
	var body: RigidBody3D = $Body
	var rid := body.get_rid()
	if not rid.is_valid():
		_fail("The native server did not create a rigid body.")
		return

	var listener := PhysicsBodyEventListener3D.new()
	if PhysicsServer3D.body_set_event_listener(rid, listener) != ERR_UNAVAILABLE:
		_fail("The native server accepted a body event listener.")
		return
	if PhysicsServer3D.body_claim(rid) != ERR_UNAVAILABLE or PhysicsServer3D.shape_claim(RID()) != ERR_UNAVAILABLE or PhysicsServer3D.mesh_claim(RID()) != ERR_UNAVAILABLE:
		_fail("The native server accepted a claim.")
		return
	if PhysicsServer3D.mesh_set_instance(RID(), RID()) != ERR_UNAVAILABLE or not PhysicsServer3D.mesh_get_surface_sources(RID()).is_empty():
		_fail("The native server reported a computed physics mesh.")
		return

	# A unit box on a floor at y = 0 rests with its center at y = 0.5.
	# Give it 120 ticks to land and settle.
	for _tick in 120:
		await get_tree().physics_frame
	if body.position.y < 0.45 or body.position.y > 0.6 or body.linear_velocity.length() > 0.15:
		_fail("The body did not settle on the native floor.")
		return
	if unexpected_events != 0:
		_fail("The scene received an unexpected split or crumble signal.")
		return

	print("BODY_EVENTS_NO_FIELDS_PASS")
	get_tree().quit(0)


func _fail(message: String) -> void:
	push_error(message)
	get_tree().quit(1)


func _on_split(_pieces: Array[RigidBody3D]) -> void:
	unexpected_events += 1


func _on_crumbled(_positions: PackedVector3Array, _masses: PackedFloat32Array, _emptied: bool) -> void:
	unexpected_events += 1
