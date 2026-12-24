class_name Godot4_GPUEconomyRunner
extends RefCounted

# ==============================================================================
# CAPITALIST 03 — Godot 4 Vulkan Compute Shader Economy Runner (`RTX 4060`)
# ==============================================================================
# Companion GDScript driver for `economy_compute_godot4.glsl`.
# Uses Godot 4's `RenderingServer.create_local_rendering_device()` to run
# 2D Parallel Walrasian Price Grid market clearing on the NVIDIA GeForce RTX 4060
# using hardware Warp32 `subgroupAdd()` reductions + GPU-resident SoA buffers.
#
# Key Architectural Principle:
#   - Keep the N-agent planar SoA buffers (`cash_cents`, `inv`, `alpha`, `beta`,
#     `gamma`, `res_price`) RESIDENT in RTX 4060 VRAM / 32 MB L2 cache across ticks.
#   - Read back ONLY the 32-element `total_buy_fixed10` and `total_sell_fixed10`
#     arrays (256 bytes total over PCIe!) to pick the equilibrium price P*!
# ==============================================================================

const WORKGROUP_SIZE_X: int = 256
const NUM_TRIAL_PRICES: int = 32

var rd: RenderingDevice = null
var shader_rid: RID
var pipeline_rid: RID
var uniform_set_rid: RID

# GPU-Resident SoA Storage Buffer RIDs (Bindings 0..7)
var buf_cash_rid: RID
var buf_inv_rid: RID
var buf_alpha_rid: RID
var buf_beta_rid: RID
var buf_gamma_rid: RID
var buf_res_price_rid: RID
var buf_buy_grid_rid: RID
var buf_sell_grid_rid: RID

var num_agents: int = 0
var zero_grid_bytes: PackedByteArray

func init_gpu_economy(
	glsl_path: String,
	cash_cents_f32: PackedFloat32Array,
	inv_f32: PackedFloat32Array,
	alpha_f32: PackedFloat32Array,
	beta_f32: PackedFloat32Array,
	gamma_f32: PackedFloat32Array
) -> bool:
	num_agents = cash_cents_f32.size()
	assert(inv_f32.size() == num_agents)
	assert(alpha_f32.size() == num_agents)
	assert(beta_f32.size() == num_agents)
	assert(gamma_f32.size() == num_agents)

	rd = RenderingServer.create_local_rendering_device()
	if rd == null:
		push_error("Godot4_GPUEconomyRunner: Failed to create local RenderingDevice.")
		return false

	var shader_file: RDShaderFile = load(glsl_path)
	if shader_file == null:
		push_error("Godot4_GPUEconomyRunner: Could not load shader at " + glsl_path)
		return false

	var spirv: RDShaderSPIRV = shader_file.get_spirv()
	shader_rid = rd.shader_create_from_spirv(spirv)
	pipeline_rid = rd.compute_pipeline_create(shader_rid)

	# Upload planar SoA arrays once to RTX 4060 VRAM
	buf_cash_rid      = _create_float_storage_buffer(cash_cents_f32)
	buf_inv_rid       = _create_float_storage_buffer(inv_f32)
	buf_alpha_rid     = _create_float_storage_buffer(alpha_f32)
	buf_beta_rid      = _create_float_storage_buffer(beta_f32)
	buf_gamma_rid     = _create_float_storage_buffer(gamma_f32)

	var empty_res := PackedFloat32Array()
	empty_res.resize(num_agents)
	buf_res_price_rid = _create_float_storage_buffer(empty_res)

	var empty_grid := PackedInt32Array()
	empty_grid.resize(NUM_TRIAL_PRICES)
	empty_grid.fill(0)
	zero_grid_bytes = empty_grid.to_byte_array()

	buf_buy_grid_rid  = rd.storage_buffer_create(zero_grid_bytes.size(), zero_grid_bytes)
	buf_sell_grid_rid = rd.storage_buffer_create(zero_grid_bytes.size(), zero_grid_bytes)

	var uniforms: Array[RDUniform] = [
		_make_storage_uniform(0, buf_cash_rid),
		_make_storage_uniform(1, buf_inv_rid),
		_make_storage_uniform(2, buf_alpha_rid),
		_make_storage_uniform(3, buf_beta_rid),
		_make_storage_uniform(4, buf_gamma_rid),
		_make_storage_uniform(5, buf_res_price_rid),
		_make_storage_uniform(6, buf_buy_grid_rid),
		_make_storage_uniform(7, buf_sell_grid_rid),
	]
	uniform_set_rid = rd.uniform_set_create(uniforms, shader_rid, 0)
	return true

# Dispatches a single 2D compute grid (`groups_x = ceil(N / 256), groups_y = 32`)
# to evaluate all 32 candidate prices across all N agents in parallel.
# Returns Dictionary with `clearing_price_cents`, `matched_volume`, `demand_curve`, `supply_curve`.
func clear_market_2d_price_grid(
	good_index: int = 0,
	min_price_cents: float = 100.0,
	price_step_cents: float = 100.0
) -> Dictionary:
	# Reset the 32-element Buy & Sell accumulator grids (only 128 bytes each)
	rd.buffer_update(buf_buy_grid_rid, 0, zero_grid_bytes.size(), zero_grid_bytes)
	rd.buffer_update(buf_sell_grid_rid, 0, zero_grid_bytes.size(), zero_grid_bytes)

	# Pack 16-byte std430 PushConstants: { uint num_agents, uint good_index, float min_p, float step_p }
	var push_bytes := PackedByteArray()
	push_bytes.resize(16)
	push_bytes.encode_u32(0, num_agents)
	push_bytes.encode_u32(4, good_index)
	push_bytes.encode_float(8, min_price_cents)
	push_bytes.encode_float(12, price_step_cents)

	var groups_x: int = int(ceil(float(num_agents) / float(WORKGROUP_SIZE_X)))
	var groups_y: int = NUM_TRIAL_PRICES

	var compute_list := rd.compute_list_begin()
	rd.compute_list_bind_compute_pipeline(compute_list, pipeline_rid)
	rd.compute_list_bind_uniform_set(compute_list, uniform_set_rid, 0)
	rd.compute_list_set_push_constant(compute_list, push_bytes, push_bytes.size())
	rd.compute_list_dispatch(compute_list, groups_x, groups_y, 1)
	rd.compute_list_end()

	rd.submit()
	rd.sync()

	# Read back ONLY 256 bytes over PCIe (32 uint32 buy + 32 uint32 sell)!
	var buy_bytes: PackedByteArray  = rd.buffer_get_data(buf_buy_grid_rid)
	var sell_bytes: PackedByteArray = rd.buffer_get_data(buf_sell_grid_rid)

	var demand_curve := PackedFloat32Array()
	var supply_curve := PackedFloat32Array()
	demand_curve.resize(NUM_TRIAL_PRICES)
	supply_curve.resize(NUM_TRIAL_PRICES)

	var best_idx: int = 0
	var min_abs_excess: float = INF

	for p_idx in range(NUM_TRIAL_PRICES):
		var buy_vol: float  = float(buy_bytes.decode_u32(p_idx * 4)) / 10.0
		var sell_vol: float = float(sell_bytes.decode_u32(p_idx * 4)) / 10.0
		demand_curve[p_idx] = buy_vol
		supply_curve[p_idx] = sell_vol

		var gap: float = absf(buy_vol - sell_vol)
		if gap < min_abs_excess:
			min_abs_excess = gap
			best_idx = p_idx

	var eq_price_cents: int = int(round(min_price_cents + float(best_idx) * price_step_cents))
	var matched_vol: float  = minf(demand_curve[best_idx], supply_curve[best_idx])

	return {
		"clearing_price_cents": eq_price_cents,
		"best_price_index": best_idx,
		"matched_volume": matched_vol,
		"total_buy_demand": demand_curve[best_idx],
		"total_sell_supply": supply_curve[best_idx],
		"demand_curve": demand_curve,
		"supply_curve": supply_curve
	}

func _create_float_storage_buffer(arr: PackedFloat32Array) -> RID:
	var bytes: PackedByteArray = arr.to_byte_array()
	return rd.storage_buffer_create(bytes.size(), bytes)

func _make_storage_uniform(binding: int, buf_rid: RID) -> RDUniform:
	var u := RDUniform.new()
	u.uniform_type = RenderingDevice.UNIFORM_TYPE_STORAGE_BUFFER
	u.binding = binding
	u.add_id(buf_rid)
	return u

func cleanup() -> void:
	if rd == null:
		return
	for rid in [
		uniform_set_rid, pipeline_rid, shader_rid,
		buf_cash_rid, buf_inv_rid, buf_alpha_rid,
		buf_beta_rid, buf_gamma_rid, buf_res_price_rid,
		buf_buy_grid_rid, buf_sell_grid_rid
	]:
		if rid.is_valid():
			rd.free_rid(rid)
	rd.free()
	rd = null
