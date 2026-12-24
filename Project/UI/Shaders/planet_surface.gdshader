shader_type spatial;
render_mode cull_disabled, depth_draw_opaque;

// =============================================================================
// CAPITALIST 03 — PLANETARY SURFACE ELEVATION SHADER
// =============================================================================
// Bathymetric Ocean Depths + Topographic Continental Relief
// =============================================================================

// --- TERRAIN & ELEVATION INPUTS ---
uniform sampler2D bump_texture : hint_default_black, filter_linear, repeat_enable;
uniform float sea_level : hint_range(0.0, 1.0, 0.00001) = 0.559;

// Oceanic Bathymetry Palette
uniform vec4 color_ocean_deep : source_color    = vec4(0.035, 0.094, 0.200, 1.0); // Abyss Midnight Navy (#091833)
uniform vec4 color_ocean_mid : source_color     = vec4(0.090, 0.320, 0.550, 1.0); // Open Ocean Royal Blue (#17528c)
uniform vec4 color_ocean_shallow : source_color = vec4(0.250, 0.720, 0.850, 1.0); // Coastal Shelf Aqua Cyan (#40b8d9)

// Terrestrial Topography Palette
uniform vec4 color_land_beach : source_color     = vec4(0.820, 0.740, 0.440, 1.0); // Sandy Golden Shore (#d1bc70)
uniform vec4 color_land_coast : source_color     = vec4(0.380, 0.560, 0.200, 1.0); // Lowlands Green (#608e33)
uniform vec4 color_land_plains : source_color    = vec4(0.440, 0.620, 0.280, 1.0); // Prairie Farmland (#709e47)
uniform vec4 color_land_foothills : source_color = vec4(0.680, 0.580, 0.320, 1.0); // Foothills Tan (#ad9452)
uniform vec4 color_land_mountains : source_color = vec4(0.480, 0.320, 0.200, 1.0); // Mountain Brown (#7a5233)
uniform vec4 color_land_alpine : source_color    = vec4(0.380, 0.380, 0.420, 1.0); // Slate Crags (#61616b)
uniform vec4 color_land_snow : source_color      = vec4(0.950, 0.970, 1.000, 1.0); // Glacial Snow White (#f2f7ff)

// Surface Material Properties
uniform float ocean_roughness : hint_range(0.0, 1.0) = 0.12;
uniform float ocean_specular : hint_range(0.0, 1.0)  = 0.65;
uniform float land_roughness : hint_range(0.0, 1.0)  = 0.88;
uniform float land_specular : hint_range(0.0, 1.0)   = 0.05;

// Relief Shading Bump Strength
uniform float bump_normal_strength : hint_range(0.0, 5.0) = 0.5;

void fragment() {
	vec4 bump_sample = texture(bump_texture, UV);
	float h = (bump_sample.r + bump_sample.g + bump_sample.b) / 3.0;

	// -------------------------------------------------------------------------
	// 1. LANDSCAPE BATHYMETRY & TOPOGRAPHY
	// -------------------------------------------------------------------------
	vec3 landscape_color;
	float rough;
	float spec;

	if (h < sea_level) {
		// Ocean Water (Bathymetry)
		float depth_ratio = sea_level > 0.0001 ? clamp(h / sea_level, 0.0, 1.0) : 1.0;

		if (depth_ratio < 0.60) {
			float t = depth_ratio / 0.60;
			landscape_color = mix(color_ocean_deep.rgb, color_ocean_mid.rgb, t);
		} else {
			float t = (depth_ratio - 0.60) / 0.40;
			landscape_color = mix(color_ocean_mid.rgb, color_ocean_shallow.rgb, t);
		}

		rough = ocean_roughness;
		spec = ocean_specular;
	} else {
		// Continental Land (Topography)
		float elev_range = max(1.0 - sea_level, 0.0001);
		float elev_ratio = clamp((h - sea_level) / elev_range, 0.0, 1.0);

		if (elev_ratio < 0.0035) {
			float t = elev_ratio / 0.0035;
			landscape_color = mix(color_land_beach.rgb, color_land_coast.rgb, t);
		} else if (elev_ratio < 0.06) {
			float t = (elev_ratio - 0.0035) / (0.06 - 0.0035);
			landscape_color = mix(color_land_coast.rgb, color_land_plains.rgb, t);
		} else if (elev_ratio < 0.28) {
			float t = (elev_ratio - 0.06) / (0.28 - 0.06);
			landscape_color = mix(color_land_plains.rgb, color_land_foothills.rgb, t);
		} else if (elev_ratio < 0.55) {
			float t = (elev_ratio - 0.28) / (0.55 - 0.28);
			landscape_color = mix(color_land_foothills.rgb, color_land_mountains.rgb, t);
		} else if (elev_ratio < 0.82) {
			float t = (elev_ratio - 0.55) / (0.82 - 0.55);
			landscape_color = mix(color_land_mountains.rgb, color_land_alpine.rgb, t);
		} else {
			float t = (elev_ratio - 0.82) / (1.0 - 0.82);
			landscape_color = mix(color_land_alpine.rgb, color_land_snow.rgb, t);
		}

		rough = land_roughness;
		spec = land_specular;
	}

	ALBEDO = landscape_color;
	ROUGHNESS = rough;
	SPECULAR = spec;
}
