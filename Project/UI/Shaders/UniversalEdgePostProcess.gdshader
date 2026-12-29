shader_type canvas_item;

// The rendered 3D viewport texture
uniform sampler2D screen_texture : hint_screen_texture, repeat_disable, filter_linear;

// --- Appearance Controls ---
uniform vec4 selection_color : source_color = vec4(1.0, 1.0, 1.0, 1.0); // Pure white selection
uniform float line_thickness_px : hint_range(1.0, 8.0, 0.5) = 4.0;       // Thickness in screen pixels
uniform float glow_intensity : hint_range(0.0, 4.0, 0.1) = 2.0;          // Glow strength
uniform float glow_radius_px : hint_range(1.0, 16.0, 0.5) = 7.0;         // Glow spread

// --- Edge Detection Parameters ---
uniform float min_brightness : hint_range(0.5, 3.0, 0.05) = 0.65;        // Minimum brightness to count as line
uniform float max_saturation : hint_range(0.0, 1.0, 0.05) = 0.22;        // Low saturation = pure white
uniform float hdr_threshold : hint_range(0.8, 4.0, 0.1) = 1.05;          // Or HDR threshold > 1.0

// --- Pulse Animation (Period: 2.0 seconds) ---
uniform bool pulse_enabled = true;
uniform float pulse_period_sec : hint_range(0.5, 10.0, 0.1) = 2.0;       // Once every 2 seconds
uniform float pulse_min_factor : hint_range(0.2, 1.0, 0.05) = 0.65;
uniform float pulse_max_factor : hint_range(1.0, 3.0, 0.05) = 1.45;

float is_selection_edge(vec4 col) {
	float max_c = max(max(col.r, col.g), col.b);
	float min_c = min(min(col.r, col.g), col.b);
	float sat = (max_c - min_c) / max(max_c, 0.0001);

	// Check 1: HDR luminance > threshold
	if (max_c >= hdr_threshold) {
		return clamp((max_c - 1.0) * 2.0, 1.0, 4.0);
	}
	// Check 2: High brightness + low saturation (pure white line)
	if (max_c >= min_brightness && sat <= max_saturation) {
		return 1.0;
	}
	return 0.0;
}

void fragment() {
	vec2 ps = SCREEN_PIXEL_SIZE;
	vec4 base_color = texture(screen_texture, SCREEN_UV);

	// Compute pulse (sine wave over pulse_period_sec seconds)
	float pulse = 1.0;
	if (pulse_enabled) {
		float phase = (TIME / pulse_period_sec) * 6.28318530718;
		float wave = 0.5 + 0.5 * sin(phase - 1.57079632679);
		pulse = mix(pulse_min_factor, pulse_max_factor, wave);
	}

	float half_thick = line_thickness_px * 0.5;
	float closest_line_dist = 999.0;
	float glow_accum = 0.0;

	// Dilation search disk (squared-distance early reject before sqrt & texture fetch)
	int i_thick = int(ceil(half_thick));
	float max_dist = half_thick + 0.5;
	float max_dist_sq = max_dist * max_dist;
	for (int y = -i_thick; y <= i_thick; y++) {
		float fy = float(y);
		float y2 = fy * fy;
		for (int x = -i_thick; x <= i_thick; x++) {
			float fx = float(x);
			float dist_sq = fx * fx + y2;
			if (dist_sq <= max_dist_sq) {
				vec2 sample_uv = SCREEN_UV + vec2(fx, fy) * ps;
				vec4 s = texture(screen_texture, sample_uv);
				float edge_val = is_selection_edge(s);
				if (edge_val > 0.0) {
					closest_line_dist = min(closest_line_dist, sqrt(dist_sq));
				}
			}
		}
	}

	// Soft outer glow sampling (hoist trig direction and Gaussian denominator outside inner loop)
	if (glow_intensity > 0.0) {
		const int GLOW_SAMPLES = 12;
		const float ANGLE_STEP = 6.28318530718 / float(GLOW_SAMPLES);
		float sigma = glow_radius_px * 0.45;
		float inv_2sigma2 = 1.0 / (2.0 * sigma * sigma);
		for (int i = 0; i < GLOW_SAMPLES; i++) {
			float angle = float(i) * ANGLE_STEP;
			vec2 dir_ps = vec2(cos(angle), sin(angle)) * ps;
			for (float r = 2.0; r <= glow_radius_px; r += 2.0) {
				vec4 s = texture(screen_texture, SCREEN_UV + dir_ps * r);
				float edge_val = is_selection_edge(s);
				if (edge_val > 0.0) {
					float atten = exp(-(r * r) * inv_2sigma2);
					glow_accum += atten * edge_val;
				}
			}
		}
	}

	// Calculate anti-aliased line alpha
	float line_alpha = 0.0;
	if (closest_line_dist < 900.0) {
		line_alpha = 1.0 - smoothstep(half_thick - 0.75, half_thick + 0.5, closest_line_dist);
	}

	// Calculate glow alpha
	float glow_alpha = clamp(glow_accum * 0.22 * glow_intensity * pulse, 0.0, 1.0);

	// Core line color with pulse
	vec4 core_col = selection_color * pulse;

	// Composite over base 3D scene
	vec4 final_color = base_color;
	final_color.rgb = mix(final_color.rgb, max(final_color.rgb, core_col.rgb), glow_alpha);
	final_color.rgb = mix(final_color.rgb, core_col.rgb, line_alpha);

	COLOR = final_color;
}
