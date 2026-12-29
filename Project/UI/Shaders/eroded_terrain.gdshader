shader_type spatial;
render_mode blend_mix, depth_draw_opaque, cull_back, diffuse_burley, specular_schlick_ggx;

// World-space RGB normal map baked from the underlying eroded heightfield (LINEAR data, NEVER source_color!)
uniform sampler2D normal_tex : filter_linear_mipmap, repeat_disable;
// RGBA8 erosion & terrain mask: R = sediment deposition, G = drainage/flow, B = slope (0..1.2+), A = land/river
uniform sampler2D erosion_tex : filter_linear_mipmap, repeat_disable;
// Crisp 10m cell river mask (L8: 0=land, 1/255..3/255 = tier 1..3), sampled NEAREST for clean voxel-like rivers
uniform sampler2D river_cell_tex : filter_nearest, repeat_disable;

uniform bool use_normal_map = true;
uniform bool use_erosion_shading = true;
uniform bool use_river_cell_tex = false;
uniform bool show_city_rivers = true;
uniform float sea_level = 0.559;
uniform float strata_scale_m = 45.0;
uniform float erosion_tint_strength = 1.0;
uniform float river_tint_mode = 0.0; // 0.0 = Region (A is land mask), 1.0 = City (A is river tier * 85)

varying vec3 v_world_pos;
varying vec4 v_vert_color;

// Subtle deterministic 2D hash for fine micro-grain & rock speckle
float hash21(vec2 p) {
	p = fract(p * vec2(123.34, 456.21));
	p += dot(p, p + 45.32);
	return fract(p.x * p.y);
}

// Smooth 2D value noise with analytic derivatives (returns vec3(value, d/dp.x, d/dp.y))
vec3 vnoise2_grad(vec2 p) {
	vec2 i = floor(p);
	vec2 f = fract(p);
	vec2 u = f * f * (3.0 - 2.0 * f);
	vec2 du = 6.0 * f * (1.0 - f);
	float a = hash21(i);
	float b = hash21(i + vec2(1.0, 0.0));
	float c = hash21(i + vec2(0.0, 1.0));
	float d = hash21(i + vec2(1.0, 1.0));
	float k1 = b - a;
	float k2 = c - a;
	float k3 = a - b - c + d;
	float val = a + k1 * u.x + k2 * u.y + k3 * u.x * u.y;
	vec2 grad = du * vec2(k1 + k3 * u.y, k2 + k3 * u.x);
	return vec3(val, grad);
}

const mat2 WATER_ROT = mat2(vec2(0.7986, -0.6018), vec2(0.6018, 0.7986)); // 37 deg rotation

// Rotated octave fBm with analytic derivatives (16 hashes/px vs 48 hashes/px finite-difference!)
// Returns vec3(height, dh/dp.x, dh/dp.y) where p = xz * freq_scale.
vec3 water_wave_height_grad(vec2 xz, float freq_scale) {
	vec2 p = xz * freq_scale;
	// Gentle prevailing wind-swell + domain-warped fBm wavelets rotated across octaves
	vec3 wn = vnoise2_grad(p * 0.18 + vec2(3.1, -1.7));
	float warp = wn.x * 1.4;
	float phase = p.x * 0.72 + p.y * 0.34 + warp;
	float swell = sin(phase) * 0.34;
	vec2 grad_p = (cos(phase) * 0.34) * (vec2(0.72, 0.34) + wn.yz * 0.252);

	vec2 q = p * 0.65;
	vec3 n1 = vnoise2_grad(q + vec2(1.2, 4.7));
	float f = (n1.x * 2.0 - 1.0) * 0.38;
	grad_p += n1.yz * (0.76 * 0.65);

	q = WATER_ROT * q * 1.95 + vec2(7.3, -2.9);
	vec3 n2 = vnoise2_grad(q);
	f += (n2.x * 2.0 - 1.0) * 0.22;
	grad_p += (n2.yz * WATER_ROT) * (0.44 * 1.95 * 0.65);

	q = WATER_ROT * q * 2.05 + vec2(-5.1, 8.4);
	vec3 n3 = vnoise2_grad(q);
	f += (n3.x * 2.0 - 1.0) * 0.12;
	grad_p += ((n3.yz * WATER_ROT) * WATER_ROT) * (0.24 * 2.05 * 1.95 * 0.65);

	return vec3(swell + f, grad_p);
}

void vertex() {
	v_world_pos = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
	v_vert_color = COLOR;
}

void fragment() {
	vec3 base_albedo = v_vert_color.rgb;
	float roughness_out = 0.84;
	float spec_out = 0.24;
	bool is_ocean_out = false;
	vec3 override_view_n = vec3(0.0, 0.0, 1.0);
	bool use_override_n = false;

	if (use_erosion_shading) {
		vec4 em = texture(erosion_tex, UV);
		float dep = em.r;
		float flw = em.g;
		float slp = em.b; // normalized 0..1 (1 ~= 1.2..1.5 rise/run)
		float alpha_ch = em.a;

		bool is_ocean = (river_tint_mode < 0.5)
			? (alpha_ch < 0.5)
			: (v_vert_color.b > v_vert_color.g + 0.08 && v_vert_color.r < 0.35);

		float river_cell_val = 0.0;
		if (river_tint_mode > 0.5 && show_city_rivers && use_river_cell_tex) {
			river_cell_val = texture(river_cell_tex, UV).r * 255.0;
		}
		bool is_city_river_water = (river_tint_mode > 0.5 && show_city_rivers) &&
			(river_cell_val >= 0.5 || (!use_river_cell_tex && alpha_ch > 0.25));

		if (is_ocean || is_city_river_water) {
			is_ocean_out = true;
			// Silky glossy flat water with soft Fresnel sky sheen (zero seabed triangles or dark spots!)
			roughness_out = is_city_river_water ? 0.22 : 0.28;
			spec_out = is_city_river_water ? 0.55 : 0.48;

			// Scale static wind-swell & wavelets cleanly for Region (~100km) vs City (~10km)
			float freq_scale = (river_tint_mode < 0.5) ? 0.0028 : 0.032;
			float eps = (river_tint_mode < 0.5) ? 65.0 : 8.0;
			vec3 hg = water_wave_height_grad(v_world_pos.xz, freq_scale);
			float h0 = hg.x;

			vec3 water_col = base_albedo;
			if (is_city_river_water) {
				// Natural cerulean-teal river water harmonizing smoothly with the ocean
				float tier_t = clamp((river_cell_val - 1.0) * 0.5, 0.0, 1.0);
				water_col = mix(vec3(0.14, 0.48, 0.72), vec3(0.09, 0.36, 0.62), tier_t);
			} else {
				// Gentle shift from overly-bright vertex cyan toward rich, natural clear sea blue
				water_col = mix(water_col, vec3(0.12, 0.44, 0.68), 0.28);
			}

			// Very soft swell tint (no dark polka-dots!)
			float crest = smoothstep(-0.65, 0.75, h0);
			vec3 trough_col = mix(water_col, water_col * vec3(0.86, 0.92, 0.98), 0.45);
			vec3 crest_col = mix(water_col, vec3(0.42, 0.76, 0.88), 0.14);
			base_albedo = mix(trough_col, crest_col, crest);

			// Delicate soft foam shimmer right along the shoreline (Region View)
			if (is_ocean && river_tint_mode < 0.5) {
				float shore_band = smoothstep(0.06, 0.47, alpha_ch);
				float shore_foam = shore_band * (0.45 + 0.55 * crest);
				base_albedo = mix(base_albedo, vec3(0.80, 0.92, 0.96), shore_foam * 0.50);
			}

			// Flat horizontal water normal + silky micro-wave perturbation (analytic gradient, single VIEW_MATRIX transform)
			float ripple_amp = (river_tint_mode < 0.5) ? 0.028 : 0.036;
			vec2 g_xz = hg.yz * (freq_scale * eps * ripple_amp);
			vec3 world_water_n = normalize(vec3(-g_xz.x, 1.0, -g_xz.y));
			override_view_n = normalize((VIEW_MATRIX * vec4(world_water_n, 0.0)).xyz);
			use_override_n = true;

			// Subtle grazing-angle Fresnel sky reflection for natural liquid richness
			float fresnel = pow(1.0 - clamp(dot(override_view_n, VIEW), 0.0, 1.0), 3.6);
			base_albedo = mix(base_albedo, vec3(0.42, 0.68, 0.86), fresnel * 0.30);
		} else {
			// Fine geological rock/soil grain (world-space so it never stretches on steep slopes)
			float grain = hash21(floor(v_world_pos.xz * 0.12)) * 2.0 - 1.0;
			float strata = sin(v_world_pos.y / max(6.0, strata_scale_m) * 6.2831853 +
			                   sin(v_world_pos.x * 0.002 + v_world_pos.z * 0.002) * 1.6);

			// 1. Alluvial sediment deposition: richer dark-olive/warm-loam fertile valleys & fans
			vec3 loam_color = vec3(0.24, 0.36, 0.15);
			float dep_mask = smoothstep(0.22, 0.80, dep) * erosion_tint_strength * (1.0 - smoothstep(0.22, 0.55, slp));
			base_albedo = mix(base_albedo, mix(base_albedo, loam_color, 0.45), dep_mask * 0.55);

			// 2. Drainage / hydraulic gullies: only visibly tint real carved channels/ravines (avoid flat-plain streaks!)
			vec3 gully_color = vec3(0.16, 0.26, 0.15);
			float relief_mask = smoothstep(0.03, 0.16, slp);
			float flw_mask = smoothstep(0.45, 0.92, flw) * erosion_tint_strength * relief_mask;
			base_albedo = mix(base_albedo, mix(base_albedo, gully_color, 0.50), flw_mask * 0.42);
			roughness_out = mix(roughness_out, 0.60, flw_mask * 0.55);

			// 3. Exposed stratified rock on steep slopes & carved canyon walls
			vec3 rock_dark = vec3(0.23, 0.21, 0.20);
			vec3 rock_warm = vec3(0.44, 0.36, 0.28);
			vec3 cliff_color = mix(rock_dark, rock_warm, strata * 0.38 + 0.52) + vec3(grain * 0.025);
			float cliff_mask = smoothstep(0.14, 0.52, slp) * erosion_tint_strength;
			base_albedo = mix(base_albedo, cliff_color, cliff_mask * 0.90);
			roughness_out = mix(roughness_out, 0.94, cliff_mask * 0.78);

			// 4. Scoured rock highlight along high-elevation eroded crests (where dep is low)
			float ridge_scour = (1.0 - smoothstep(0.05, 0.42, dep)) * smoothstep(0.10, 0.36, slp) * erosion_tint_strength;
			base_albedo = mix(base_albedo, base_albedo * 1.15 + vec3(0.035), ridge_scour * 0.32);

			// 5. Damp riparian mud/grass right along carved City View riverbeds
			if (river_tint_mode > 0.5 && alpha_ch > 0.15) {
				vec3 damp_bank = vec3(0.18, 0.30, 0.16);
				base_albedo = mix(base_albedo, damp_bank, 0.45);
				roughness_out = 0.68;
			}
		}
	}

	if (use_override_n && is_ocean_out) {
		NORMAL = override_view_n;
	} else if (use_normal_map) {
		vec3 wn = texture(normal_tex, UV).rgb * 2.0 - 1.0;
		float wl = length(wn);
		if (wl > 0.001) {
			wn /= wl;
			// Transform baked world-space normal into view-space NORMAL expected by Godot 4
			vec3 vn = normalize((VIEW_MATRIX * vec4(wn, 0.0)).xyz);
			NORMAL = vn;
		}
	}

	ALBEDO = base_albedo;
	ROUGHNESS = roughness_out;
	SPECULAR = spec_out;
}
