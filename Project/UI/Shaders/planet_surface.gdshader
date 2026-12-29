shader_type spatial;
render_mode cull_disabled, depth_draw_opaque;

// =============================================================================
// CAPITALIST 03 — PLANETARY SURFACE ELEVATION SHADER
// =============================================================================
// Bathymetric Ocean Depths + Topographic Continental Relief
// =============================================================================

// --- TERRAIN & ELEVATION INPUTS ---
uniform sampler2D bump_texture : hint_default_black, filter_linear_mipmap, repeat_enable;
uniform float sea_level : hint_range(0.0, 1.0, 0.00001) = 0.5604;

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
	float h = dot(bump_sample.rgb, vec3(0.33333334));

	// Smooth shoreline transition eliminates binary 8-bit flicker near sea_level;
	// computing land_mask first lets GPU warps skip the unused ocean/land color ramp.
	float aa = max(fwidth(h) * 1.15, 0.0006);
	float land_mask = smoothstep(sea_level - aa, sea_level + aa, h);

	vec3 ocean_color = vec3(0.0);
	if (land_mask < 1.0) {
		float depth_ratio = sea_level > 0.0001 ? clamp(h / sea_level, 0.0, 1.0) : 1.0;
		if (depth_ratio < 0.60) {
			ocean_color = mix(color_ocean_deep.rgb, color_ocean_mid.rgb, depth_ratio * 1.6666667);
		} else {
			ocean_color = mix(color_ocean_mid.rgb, color_ocean_shallow.rgb, (depth_ratio - 0.60) * 2.5);
		}
	}

	vec3 land_color = vec3(0.0);
	if (land_mask > 0.0) {
		float elev_range = max(1.0 - sea_level, 0.0001);
		float elev_ratio = clamp((h - sea_level) / elev_range, 0.0, 1.0);
		if (elev_ratio < 0.0035) {
			land_color = mix(color_land_beach.rgb, color_land_coast.rgb, elev_ratio * 285.7143);
		} else if (elev_ratio < 0.06) {
			land_color = mix(color_land_coast.rgb, color_land_plains.rgb, (elev_ratio - 0.0035) * 17.699116);
		} else if (elev_ratio < 0.28) {
			land_color = mix(color_land_plains.rgb, color_land_foothills.rgb, (elev_ratio - 0.06) * 4.5454545);
		} else if (elev_ratio < 0.55) {
			land_color = mix(color_land_foothills.rgb, color_land_mountains.rgb, (elev_ratio - 0.28) * 3.7037037);
		} else if (elev_ratio < 0.82) {
			land_color = mix(color_land_mountains.rgb, color_land_alpine.rgb, (elev_ratio - 0.55) * 3.7037037);
		} else {
			land_color = mix(color_land_alpine.rgb, color_land_snow.rgb, (elev_ratio - 0.82) * 5.5555556);
		}
	}

	ALBEDO = mix(ocean_color, land_color, land_mask);
	ROUGHNESS = mix(ocean_roughness, land_roughness, land_mask);
	SPECULAR = mix(ocean_specular, land_specular, land_mask);
}
