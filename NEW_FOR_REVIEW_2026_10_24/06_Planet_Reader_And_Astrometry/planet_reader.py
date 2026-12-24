#!/usr/bin/env python3
"""
CAPITALIST Planet Reader & Astrometry Engine
Universal SpaceEngine (.sc) + Heightmap Ingestion Pipeline

Accepts a target planet folder containing:
  - An .sc file (Keplerian SpaceEngine catalog)
  - A single heightmap image (e.g. surface_bump.png, heightmap.png, etc.)

Evaluates:
  1. Celestial mechanics & Keplerian orbits (Year length, solar day, dual stars)
  2. Surface gravity & atmospheric flight penalties (g / rho)
  3. Topographic elevation, area-weighted ocean/land ratios from heightmap
  4. Fluid habitability scoring & climate latitude bands
  5. Logistics profile (Rail vs Maritime vs Aviation dominance)
  6. Exports planet_profile.json & C++17 PlanetProfile.h header
"""

import os
import sys
import re
import math
import json
import argparse
from pathlib import Path
from typing import Dict, List, Optional, Tuple, Any

import numpy as np
from PIL import Image

# Allow opening large SpaceEngine 8K/16K textures safely
Image.MAX_IMAGE_PIXELS = None

# Ensure clean UTF-8 output on Windows consoles
if sys.platform == 'win32':
    try:
        sys.stdout.reconfigure(encoding='utf-8', errors='replace')
        sys.stderr.reconfigure(encoding='utf-8', errors='replace')
    except Exception:
        pass

# Physical & Astronomical Constants
G_CONST = 6.67430e-11        # m^3 kg^-1 s^-2
M_EARTH = 5.9722e24          # kg
R_EARTH_KM = 6371.0          # km
G_EARTH = 9.80665            # m/s^2
AU_KM = 1.495978707e8        # km
L_SUN_WATTS = 3.828e26       # Watts
SOLAR_CONSTANT_EARTH = 1361.0 # W/m^2
RHO_AIR_EARTH = 1.225        # kg/m^3
STEFAN_BOLTZMANN = 5.670374419e-8 # W m^-2 K^-4


# ==============================================================================
# 1. ROBUST SPACEENGINE .SC FILE PARSER
# ==============================================================================

def strip_sc_comments(text: str) -> str:
    """Removes C/C++ style line and block comments from .sc text."""
    # Multiline /* ... */
    text = re.sub(r'/\*.*?\*/', '', text, flags=re.DOTALL)
    # Line // ...
    text = re.sub(r'//.*', '', text)
    return text


def tokenize_sc(text: str):
    """Tokenizes .sc syntax handling strings, vectors, braces, and identifiers."""
    cleaned = strip_sc_comments(text)
    token_spec = [
        ('STRING', r'"[^"\\]*(?:\\.[^"\\]*)*"'),
        ('VECTOR', r'\([^\)]*\)'),
        ('LBRACE', r'\{'),
        ('RBRACE', r'\}'),
        ('WORD',   r'[^\s\{\}\(\)\"]+'),
    ]
    tok_regex = '|'.join(f'(?P<{name}>{pattern})' for name, pattern in token_spec)
    for m in re.finditer(tok_regex, cleaned):
        kind = m.lastgroup
        val = m.group()
        if kind == 'STRING':
            val = val[1:-1]  # Strip enclosing quotes
        yield kind, val


class SCBlock:
    def __init__(self, block_type: str = "", name: str = ""):
        self.block_type = block_type
        self.name = name
        self.props: Dict[str, Any] = {}
        self.sub_blocks: Dict[str, 'SCBlock'] = {}
        self.raw_sub_blocks: List['SCBlock'] = []

    def get_num(self, key: str, default: float = 0.0) -> float:
        val = self.props.get(key, default)
        try:
            return float(val)
        except (ValueError, TypeError):
            return default

    def get_str(self, key: str, default: str = "") -> str:
        return str(self.props.get(key, default))

    def __repr__(self):
        return f"<{self.block_type} \"{self.name}\" props={len(self.props)} subs={len(self.raw_sub_blocks)}>"


def parse_sc_blocks(filepath: Path) -> List[SCBlock]:
    """Parses an entire .sc file into a hierarchical list of top-level blocks."""
    with open(filepath, 'r', encoding='utf-8', errors='ignore') as f:
        text = f.read()

    tokens = list(tokenize_sc(text))
    root_blocks: List[SCBlock] = []
    pos = 0
    n = len(tokens)

    def parse_body(block: SCBlock):
        nonlocal pos
        while pos < n:
            kind, val = tokens[pos]
            if kind == 'RBRACE':
                pos += 1
                return

            if kind in ('WORD', 'STRING'):
                next_kind, next_val = tokens[pos + 1] if pos + 1 < n else (None, None)
                
                # Check for sub-block without name: e.g. Atmosphere { ... }
                if next_kind == 'LBRACE':
                    sub = SCBlock(block_type=val, name="")
                    pos += 2
                    parse_body(sub)
                    block.sub_blocks[val] = sub
                    block.raw_sub_blocks.append(sub)
                    continue
                
                # Check for sub-block with name: e.g. Planet "Earth" { ... }
                elif next_kind in ('WORD', 'STRING'):
                    third_kind, _ = tokens[pos + 2] if pos + 2 < n else (None, None)
                    if third_kind == 'LBRACE':
                        sub = SCBlock(block_type=val, name=next_val)
                        pos += 3
                        parse_body(sub)
                        block.sub_blocks[next_val] = sub
                        block.raw_sub_blocks.append(sub)
                        continue

                # Property key-value pair
                key = val
                pos += 1
                if pos < n and tokens[pos][0] not in ('LBRACE', 'RBRACE'):
                    v_kind, v_val = tokens[pos]
                    try:
                        if '.' in v_val or 'e' in v_val.lower():
                            v_val = float(v_val)
                        else:
                            v_val = int(v_val)
                    except ValueError:
                        pass
                    block.props[key] = v_val
                    pos += 1
                else:
                    block.props[key] = True
            else:
                pos += 1

    while pos < n:
        kind, val = tokens[pos]
        if kind in ('WORD', 'STRING'):
            next_kind, next_val = tokens[pos + 1] if pos + 1 < n else (None, None)
            if next_kind in ('WORD', 'STRING'):
                third_kind, _ = tokens[pos + 2] if pos + 2 < n else (None, None)
                if third_kind == 'LBRACE':
                    top = SCBlock(block_type=val, name=next_val)
                    pos += 3
                    parse_body(top)
                    root_blocks.append(top)
                    continue
            elif next_kind == 'LBRACE':
                top = SCBlock(block_type=val, name="")
                pos += 2
                parse_body(top)
                root_blocks.append(top)
                continue
        pos += 1

    return root_blocks


# ==============================================================================
# 2. PLANET DISCOVERY & HIERARCHY RESOLUTION
# ==============================================================================

def select_target_planet(blocks: List[SCBlock], preferred_name: Optional[str] = None) -> Tuple[Optional[SCBlock], Dict[str, SCBlock]]:
    """
    Finds the target planet block and builds a dictionary of all bodies for parent resolution.
    If preferred_name is given, looks for that planet. Otherwise picks the primary Terra/Life planet.
    """
    body_map: Dict[str, SCBlock] = {}
    planets: List[SCBlock] = []

    for b in blocks:
        if b.name:
            body_map[b.name] = b
            # Also register without slash aliases (e.g. "Sun/Sol" -> "Sun", "Sol")
            if '/' in b.name:
                for alias in b.name.split('/'):
                    body_map[alias.strip()] = b
        if b.block_type in ('Planet', 'DwarfPlanet'):
            planets.append(b)

    target: Optional[SCBlock] = None

    if preferred_name:
        clean_pref = preferred_name.strip().lower()
        for p in planets:
            p_name = p.name.lower()
            if clean_pref == p_name or clean_pref in p_name:
                target = p
                break

    if target is None:
        # Heuristic 1: Look for planet with Life
        for p in planets:
            if 'Life' in p.sub_blocks:
                target = p
                break

    if target is None:
        # Heuristic 2: Look for Terra class
        for p in planets:
            if p.get_str('Class').lower() == 'terra':
                target = p
                break

    if target is None and planets:
        target = planets[0]

    return target, body_map


def resolve_star_system(planet: SCBlock, body_map: Dict[str, SCBlock]) -> Dict[str, Any]:
    """Traverses parent bodies up to find host star(s), barycenters, and binary companions."""
    curr = planet
    parent_chain: List[SCBlock] = []
    visited = set()

    while curr:
        p_name = curr.props.get('ParentBody')
        if not p_name or p_name in visited:
            break
        visited.add(p_name)
        parent_obj = body_map.get(p_name)
        if parent_obj:
            parent_chain.append(parent_obj)
            curr = parent_obj
        else:
            break

    # Identify host star(s)
    stars = [b for b in body_map.values() if b.block_type == 'Star']
    primary_star = None
    for p in parent_chain:
        if p.block_type == 'Star':
            primary_star = p
            break

    if not primary_star and stars:
        primary_star = stars[0]

    secondary_stars = [s for s in stars if s != primary_star]

    # Find primary heliocentric orbit (handles Barycenters like Earth-Moon)
    stellar_orbit_block = planet.sub_blocks.get('Orbit')
    for p in parent_chain:
        if p.block_type == 'Barycenter' and 'Orbit' in p.sub_blocks:
            b_orbit = p.sub_blocks['Orbit']
            if b_orbit.get_num('SemiMajorAxis', 0.0) > 0.01:
                stellar_orbit_block = b_orbit
                break

    return {
        'parent_chain': [b.name for b in parent_chain],
        'primary_star': primary_star,
        'secondary_stars': secondary_stars,
        'stellar_orbit_block': stellar_orbit_block,
    }


# ==============================================================================
# 3. HEIGHTMAP ELEVATION & TOPOGRAPHY ANALYZER
# ==============================================================================

def find_heightmap_file(folder: Path) -> Optional[Path]:
    """Finds the single heightmap image in the planet folder."""
    patterns = ['*bump*', '*height*', '*elevation*', '*topo*']
    extensions = {'.png', '.jpg', '.jpeg', '.tif', '.tiff', '.webp', '.bmp'}

    # Check for explicitly matching name patterns first
    for pat in patterns:
        for f in folder.glob(pat):
            if f.suffix.lower() in extensions:
                return f

    # Fallback: find any single image file in the directory
    candidates = [f for f in folder.iterdir() if f.is_file() and f.suffix.lower() in extensions]
    if len(candidates) == 1:
        return candidates[0]
    elif len(candidates) > 1:
        # Prefer 'bump' or largest file size
        bump_candidates = [c for c in candidates if 'bump' in c.name.lower()]
        if bump_candidates:
            return bump_candidates[0]
        return max(candidates, key=lambda c: c.stat().st_size)

    return None


def load_normalized_heightmap(image_path: Path, max_w: int = 2048, max_h: int = 1024) -> Tuple[np.ndarray, Tuple[int, int], str]:
    """Loads any heightmap (16-bit uint16, 8-bit uint8, RGB, or float) into a normalized [0.0, 1.0] float array."""
    with Image.open(image_path) as img:
        orig_w, orig_h = img.size
        orig_mode = img.mode

        if '16' in orig_mode or orig_mode == 'I':
            # True 16-bit grayscale (e.g. I;16)
            raw = np.array(img, dtype=np.float32)
            step_y = max(1, orig_h // max_h)
            step_x = max(1, orig_w // max_w)
            sampled = raw[::step_y, ::step_x]
            norm_arr = sampled / 65535.0
            bit_depth = "16-bit Grayscale"
        elif orig_mode in ('RGB', 'RGBA'):
            img_gray = img.convert('L')
            target_w = min(orig_w, max_w)
            target_h = min(orig_h, max_h)
            if (orig_w, orig_h) != (target_w, target_h):
                img_gray = img_gray.resize((target_w, target_h), Image.Resampling.BILINEAR)
            arr = np.array(img_gray, dtype=np.float32)
            norm_arr = arr / 255.0
            bit_depth = "8-bit RGB Grayscale"
        else:
            img_gray = img.convert('L')
            target_w = min(orig_w, max_w)
            target_h = min(orig_h, max_h)
            if (orig_w, orig_h) != (target_w, target_h):
                img_gray = img_gray.resize((target_w, target_h), Image.Resampling.BILINEAR)
            arr = np.array(img_gray, dtype=np.float32)
            norm_arr = arr / 255.0
            bit_depth = "8-bit Grayscale"

        return norm_arr, (orig_w, orig_h), bit_depth


def analyze_heightmap(image_path: Path, bump_height_km: float, bump_offset_km: float, 
                      sea_level_km_override: Optional[float] = None, 
                      sea_level_ratio_override: Optional[float] = None,
                      sc_sea_level_ratio: Optional[float] = None) -> Dict[str, Any]:
    """
    Analyzes the planetary heightmap with equirectangular area-weighting (cos(lat)).
    The amount of land is STRICTLY based on the sea level threshold.
    """
    try:
        norm_arr, (orig_w, orig_h), bit_depth = load_normalized_heightmap(image_path)
    except Exception as e:
        return {'error': f"Failed to load heightmap image: {e}"}

    H, W = norm_arr.shape
    latitudes = np.linspace(90.0, -90.0, H)
    lat_weights = np.cos(np.radians(latitudes))
    lat_weights = np.maximum(lat_weights, 1e-5)
    weight_grid = np.repeat(lat_weights[:, None], W, axis=1)
    total_area_weight = np.sum(weight_grid)

    # Convert normalized heightmap to physical elevation in km:
    # Elevation = norm * BumpHeight - BumpOffset
    elevations_km = norm_arr * bump_height_km - bump_offset_km
    min_elev_km = float(np.min(elevations_km))
    max_elev_km = float(np.max(elevations_km))

    # Resolve Sea Level strictly:
    # 1. Direct explicit sea_level_km_override
    # 2. Direct explicit sea_level_ratio_override
    # 3. sc_sea_level_ratio from .sc Surface { seaLevel ... }
    # 4. Standard 0.0 km sea level datum
    if sea_level_km_override is not None:
        effective_sea_level_km = sea_level_km_override
        effective_sea_level_ratio = (effective_sea_level_km + bump_offset_km) / bump_height_km if bump_height_km > 0 else 0.5
        sea_level_source = f"Explicit override: {effective_sea_level_km:+.3f} km"
    elif sea_level_ratio_override is not None:
        effective_sea_level_ratio = sea_level_ratio_override
        effective_sea_level_km = effective_sea_level_ratio * bump_height_km - bump_offset_km
        sea_level_source = f"Explicit ratio override: {effective_sea_level_ratio:.4f} ({effective_sea_level_km:+.3f} km)"
    elif sc_sea_level_ratio is not None and sc_sea_level_ratio > 0:
        effective_sea_level_ratio = sc_sea_level_ratio
        effective_sea_level_km = effective_sea_level_ratio * bump_height_km - bump_offset_km
        sea_level_source = f".sc Surface.seaLevel: {effective_sea_level_ratio:.4f} ({effective_sea_level_km:+.3f} km)"
    else:
        # Standard sea level datum (0.0 km above sea level)
        effective_sea_level_km = 0.0
        effective_sea_level_ratio = bump_offset_km / bump_height_km if bump_height_km > 0 else 0.5
        sea_level_source = f"Standard 0.0 km datum (BumpOffset/BumpHeight = {effective_sea_level_ratio:.4f})"

    # STRICT LAND EVALUATION:
    # Pixels > sea_level are LAND; pixels <= sea_level are WATER/OCEAN
    land_mask = elevations_km > effective_sea_level_km
    ocean_mask = ~land_mask

    ocean_weight = np.sum(weight_grid[ocean_mask])
    land_weight = total_area_weight - ocean_weight

    ocean_pct = (ocean_weight / total_area_weight) * 100.0
    land_pct = 100.0 - ocean_pct

    land_elevations = elevations_km[land_mask]
    if len(land_elevations) > 0:
        mean_land_elev_km = float(np.average(land_elevations, weights=weight_grid[land_mask]))
        p90_elev_km = float(np.percentile(land_elevations, 90))
    else:
        mean_land_elev_km = 0.0
        p90_elev_km = 0.0

    # Roughness / Mountainous index on land
    dy, dx = np.gradient(elevations_km)
    slope_km_per_px = np.sqrt(dx**2 + dy**2)
    land_slopes = slope_km_per_px[land_mask]
    mountain_threshold = 0.05
    mountain_pct = float(np.mean(land_slopes > mountain_threshold) * 100.0) if len(land_slopes) > 0 else 0.0

    # Latitude Band Distribution of Land
    lat_step = H // 6
    bands = {
        'North_Polar_60_90': float(np.sum(weight_grid[:lat_step][land_mask[:lat_step]]) / total_area_weight * 100.0),
        'North_Temperate_30_60': float(np.sum(weight_grid[lat_step:lat_step*2][land_mask[lat_step:lat_step*2]]) / total_area_weight * 100.0),
        'Equatorial_Tropic_m30_p30': float(np.sum(weight_grid[lat_step*2:lat_step*4][land_mask[lat_step*2:lat_step*4]]) / total_area_weight * 100.0),
        'South_Temperate_m60_m30': float(np.sum(weight_grid[lat_step*4:lat_step*5][land_mask[lat_step*4:lat_step*5]]) / total_area_weight * 100.0),
        'South_Polar_m90_m60': float(np.sum(weight_grid[lat_step*5:][land_mask[lat_step*5:]]) / total_area_weight * 100.0),
    }

    return {
        'resolution': f"{orig_w}x{orig_h}",
        'bit_depth': bit_depth,
        'bump_height_km': bump_height_km,
        'bump_offset_km': bump_offset_km,
        'sea_level_km': round(effective_sea_level_km, 3),
        'sea_level_ratio': round(effective_sea_level_ratio, 4),
        'sea_level_source': sea_level_source,
        'ocean_percentage': round(ocean_pct, 2),
        'land_percentage': round(land_pct, 2),
        'elevation_min_km': round(min_elev_km, 3),
        'elevation_max_km': round(max_elev_km, 3),
        'mean_land_elevation_km': round(mean_land_elev_km, 3),
        'peak_90th_percentile_km': round(p90_elev_km, 3),
        'mountain_terrain_percentage': round(mountain_pct, 1),
        'land_latitude_distribution': {k: round(v, 2) for k, v in bands.items()},
    }


# ==============================================================================
# 4. ASTROMETRY, PHYSICS & HABITABILITY EVALUATOR
# ==============================================================================

def evaluate_planet_physics(planet: SCBlock, star_info: Dict[str, Any], heightmap_data: Optional[Dict[str, Any]]) -> Dict[str, Any]:
    """Calculates all planetary, orbital, atmospheric, and economic logistics metrics."""
    
    # 1. Physics & Dimensions
    mass_earth = planet.get_num('Mass', 1.0)
    radius_km = planet.get_num('Radius', R_EARTH_KM)
    mass_kg = mass_earth * M_EARTH
    radius_m = radius_km * 1000.0
    surface_gravity_ms2 = (G_CONST * mass_kg) / (radius_m ** 2)
    surface_gravity_g = surface_gravity_ms2 / G_EARTH
    escape_vel_km_s = math.sqrt(2.0 * G_CONST * mass_kg / radius_m) / 1000.0
    surface_area_million_km2 = 4.0 * math.pi * (radius_km ** 2) / 1e6

    # 2. Keplerian Orbit & Solar System
    orbit = star_info.get('stellar_orbit_block') or planet.sub_blocks.get('Orbit')
    semi_major_axis_au = 1.0
    eccentricity = 0.0167
    orbital_period_years = 1.0
    inclination_deg = 0.0

    if orbit:
        semi_major_axis_au = orbit.get_num('SemiMajorAxis', 1.0)
        eccentricity = orbit.get_num('Eccentricity', 0.0167)
        orbital_period_years = orbit.get_num('Period', 1.0)
        inclination_deg = orbit.get_num('Inclination', 0.0)

    # 3. Rotation & Solar Day
    rotation_period_hours = planet.get_num('RotationPeriod', 23.9344694)
    obliquity_deg = planet.get_num('Obliquity', 23.44)
    tidal_locked = bool(planet.props.get('TidalLocked', False))

    year_earth_days = orbital_period_years * 365.25
    year_hours = year_earth_days * 24.0

    # Solar Day derivation from sidereal rotation:
    # 1/T_solar = 1/T_sidereal - 1/T_orbital
    if tidal_locked or rotation_period_hours >= year_hours:
        solar_day_hours = float('inf')
        local_days_per_year = 1.0
    else:
        inv_solar = (1.0 / rotation_period_hours) - (1.0 / year_hours)
        if inv_solar > 0:
            solar_day_hours = 1.0 / inv_solar
            local_days_per_year = year_hours / solar_day_hours
        else:
            solar_day_hours = rotation_period_hours
            local_days_per_year = year_hours / solar_day_hours

    # 4. Stellar Flux & Dual Stars
    primary_star = star_info['primary_star']
    star_lum = primary_star.get_num('Luminosity', 1.0) if primary_star else 1.0
    star_class = primary_star.get_str('Class', 'G2V') if primary_star else 'G2V'
    star_teff = primary_star.get_num('Temperature', primary_star.get_num('Teff', 5778)) if primary_star else 5778

    perihelion_au = semi_major_axis_au * (1.0 - eccentricity)
    aphelion_au = semi_major_axis_au * (1.0 + eccentricity)

    solar_flux_avg = SOLAR_CONSTANT_EARTH * (star_lum / (semi_major_axis_au ** 2))
    solar_flux_perihelion = SOLAR_CONSTANT_EARTH * (star_lum / (perihelion_au ** 2))
    solar_flux_aphelion = SOLAR_CONSTANT_EARTH * (star_lum / (aphelion_au ** 2))

    # Binary Star check
    secondary_stars = star_info['secondary_stars']
    secondary_info = []
    for s in secondary_stars:
        s_lum = s.get_num('Luminosity', 0.1)
        s_class = s.get_str('Class', 'K/M')
        # Approximate distance from binary orbit
        s_orbit = s.sub_blocks.get('Orbit')
        s_dist_au = s_orbit.get_num('SemiMajorAxis', 5.0) if s_orbit else 5.0
        s_flux = SOLAR_CONSTANT_EARTH * (s_lum / (s_dist_au ** 2))
        secondary_info.append({
            'name': s.name,
            'class': s_class,
            'luminosity': s_lum,
            'distance_au': round(s_dist_au, 2),
            'surface_flux_w_m2': round(s_flux, 2),
        })

    # 5. Atmosphere & Logistics
    atmo = planet.sub_blocks.get('Atmosphere')
    pressure_atm = atmo.get_num('Pressure', 1.0) if atmo else 1.0
    density_kg_m3 = atmo.get_num('Density', RHO_AIR_EARTH) if atmo else RHO_AIR_EARTH
    greenhouse_k = atmo.get_num('Greenhouse', 33.0) if atmo else 33.0
    albedo = planet.get_num('AlbedoBond', 0.306)

    # Equilibrium & Surface Temperature (Energy Balance Model)
    absorbed_flux = solar_flux_avg * (1.0 - albedo)
    t_equilibrium_k = (absorbed_flux / (4.0 * STEFAN_BOLTZMANN)) ** 0.25
    t_surface_avg_k = t_equilibrium_k + greenhouse_k
    t_surface_avg_c = t_surface_avg_k - 273.15

    # Aviation Lift Penalty: g / rho (relative to Earth standard 1.0)
    density_ratio = density_kg_m3 / RHO_AIR_EARTH
    aviation_penalty = surface_gravity_g / density_ratio if density_ratio > 0.05 else 999.0

    # Breathability
    o2_pct = 21.0
    co2_pct = 0.04
    if atmo and 'Composition' in atmo.sub_blocks:
        comp = atmo.sub_blocks['Composition'].props
        o2_pct = float(comp.get('O2', 21.0))
        co2_pct = float(comp.get('CO2', 0.04))

    pO2_atm = pressure_atm * (o2_pct / 100.0)
    pCO2_atm = pressure_atm * (co2_pct / 100.0)

    # 6. Ocean & Topography
    if heightmap_data and 'ocean_percentage' in heightmap_data:
        ocean_pct = heightmap_data['ocean_percentage']
        land_pct = heightmap_data['land_percentage']
    else:
        # Fallback to .sc ocean/surface settings
        surface = planet.sub_blocks.get('Surface')
        ocean_block = planet.sub_blocks.get('Ocean')
        if surface and 'seaLevel' in surface.props:
            sea_lvl = surface.get_num('seaLevel', 0.183)
            # Procedural heuristic: seaLevel 0.183 maps to ~25% ocean
            ocean_pct = round(sea_lvl * 135.0, 1)
            land_pct = 100.0 - ocean_pct
        elif ocean_block:
            ocean_pct = 71.0
            land_pct = 29.0
        else:
            ocean_pct = 0.0
            land_pct = 100.0

    total_land_area_million_km2 = surface_area_million_km2 * (land_pct / 100.0)

    # 7. Habitability Score (0 to 100 Fluid Index)
    # Evaluates gravity, temperature/flux, oxygen partial pressure, water availability
    habitability_factors = {}

    # Gravity Score (1.0g optimal; 0.5-1.5g good; >2.0g hard penalty)
    if 0.8 <= surface_gravity_g <= 1.2:
        g_score = 100.0
    elif 0.5 <= surface_gravity_g <= 1.8:
        g_score = 100.0 - abs(surface_gravity_g - 1.0) * 45.0
    else:
        g_score = max(0.0, 60.0 - abs(surface_gravity_g - 1.0) * 40.0)
    habitability_factors['gravity'] = round(g_score, 1)

    # Oxygen Score (0.16 to 0.28 atm optimal)
    if 0.16 <= pO2_atm <= 0.28:
        o2_score = 100.0
    elif 0.10 <= pO2_atm <= 0.40:
        o2_score = 80.0 - abs(pO2_atm - 0.21) * 200.0
    else:
        o2_score = max(0.0, 40.0 - abs(pO2_atm - 0.21) * 150.0)
    habitability_factors['breathability'] = round(o2_score, 1)

    # Thermal / Surface Temperature Score (Optimal: +10°C to +20°C)
    if 10.0 <= t_surface_avg_c <= 20.0:
        thermal_score = 100.0
    elif 0.0 <= t_surface_avg_c <= 30.0:
        thermal_score = 100.0 - abs(t_surface_avg_c - 15.0) * 2.5
    elif -20.0 <= t_surface_avg_c <= 45.0:
        thermal_score = max(0.0, 75.0 - abs(t_surface_avg_c - 15.0) * 2.5)
    else:
        thermal_score = max(0.0, 25.0 - abs(t_surface_avg_c - 15.0) * 1.0)
    habitability_factors['surface_temperature'] = round(thermal_score, 1)

    # Hydrology Score (20% to 75% ocean is optimal for continental life)
    if 25.0 <= ocean_pct <= 75.0:
        water_score = 100.0
    elif 5.0 <= ocean_pct < 25.0:
        water_score = 50.0 + (ocean_pct - 5.0) * 2.5  # Arid / Desert world
    elif ocean_pct > 75.0:
        water_score = 100.0 - (ocean_pct - 75.0) * 3.0  # Waterworld (land scarcity)
    else:
        water_score = 15.0  # Super-desert
    habitability_factors['hydrology'] = round(water_score, 1)

    overall_habitability = (
        0.25 * habitability_factors['gravity'] +
        0.30 * habitability_factors['breathability'] +
        0.25 * habitability_factors['surface_temperature'] +
        0.20 * habitability_factors['hydrology']
    )

    # 8. Logistics & Transport Dominance Profile
    logistics = {}
    if ocean_pct >= 50.0:
        logistics['maritime_transport'] = "Supreme (Global ocean freight champion, cheap bulk tonnage)"
    elif ocean_pct >= 15.0:
        logistics['maritime_transport'] = "Regional / Coastal (Inland lakes and isolated seas)"
    else:
        logistics['maritime_transport'] = "Negligible (Arid world, no intercontinental ocean lanes)"

    if land_pct >= 60.0 or surface_gravity_g > 1.3:
        logistics['railway_transport'] = "Dominant Planetary Backbone (High traction, vast continental distances)"
    else:
        logistics['railway_transport'] = "Standard Continental (Links ports to interior heartlands)"

    if aviation_penalty <= 1.15:
        logistics['aviation_transport'] = "Standard (Standard 2.5 km runways, cost-effective air cargo)"
    elif aviation_penalty <= 2.0:
        logistics['aviation_transport'] = "Expensive Luxury (Requires longer runways, higher fuel burn)"
    else:
        logistics['aviation_transport'] = f"Severe Penalty ({aviation_penalty:.2f}x lift difficulty, heavy freight impossible)"

    # 9. Climate Latitude Zones
    climate_zones = {
        'obliquity_tilt_deg': round(obliquity_deg, 2),
        'tropical_zone': f"0° to ±{obliquity_deg:.1f}° (Sun reaches zenith overhead)",
        'temperate_zone': f"±{obliquity_deg:.1f}° to ±{90.0 - obliquity_deg:.1f}° (4-season agricultural cycle)",
        'polar_circle': f"> ±{90.0 - obliquity_deg:.1f}° (Polar night and midnight sun)",
        'seasonal_intensity': "Extreme" if obliquity_deg > 40.0 else ("Moderate" if obliquity_deg > 15.0 else "Minimal"),
    }

    return {
        'planet_name': planet.name,
        'planet_class': planet.get_str('Class', 'Terra'),
        'host_star': {
            'name': primary_star.name if primary_star else 'Unknown',
            'spectral_type': star_class,
            'temperature_kelvin': star_teff,
            'luminosity_sol': star_lum,
        },
        'binary_companions': secondary_info,
        'physical_dimensions': {
            'mass_earth': round(mass_earth, 4),
            'radius_km': round(radius_km, 1),
            'surface_gravity_g': round(surface_gravity_g, 3),
            'surface_gravity_ms2': round(surface_gravity_ms2, 2),
            'escape_velocity_km_s': round(escape_vel_km_s, 2),
            'surface_area_total_million_km2': round(surface_area_million_km2, 1),
            'land_area_million_km2': round(total_land_area_million_km2, 1),
        },
        'celestial_calendar': {
            'semi_major_axis_au': round(semi_major_axis_au, 4),
            'eccentricity': round(eccentricity, 4),
            'orbital_period_years': round(orbital_period_years, 4),
            'year_earth_days': round(year_earth_days, 2),
            'sidereal_rotation_hours': round(rotation_period_hours, 4),
            'solar_day_hours': "Tidally Locked" if math.isinf(solar_day_hours) else round(solar_day_hours, 4),
            'local_days_per_year': "1.0 (Tidally Locked)" if math.isinf(solar_day_hours) else round(local_days_per_year, 2),
            'obliquity_deg': round(obliquity_deg, 2),
        },
        'solar_insolation': {
            'average_w_m2': round(solar_flux_avg, 1),
            'perihelion_w_m2': round(solar_flux_perihelion, 1),
            'aphelion_w_m2': round(solar_flux_aphelion, 1),
            'seasonal_flux_variation_pct': round((solar_flux_perihelion - solar_flux_aphelion) / solar_flux_avg * 100.0, 1),
        },
        'atmosphere_and_climate': {
            'surface_pressure_atm': round(pressure_atm, 3),
            'air_density_kg_m3': round(density_kg_m3, 4),
            'greenhouse_warming_k': round(greenhouse_k, 1),
            'surface_temp_avg_c': round(t_surface_avg_c, 1),
            'surface_temp_avg_k': round(t_surface_avg_k, 1),
            'o2_partial_pressure_atm': round(pO2_atm, 3),
            'co2_partial_pressure_atm': round(pCO2_atm, 5),
            'aviation_lift_penalty_factor': round(aviation_penalty, 2),
            'climate_zones': climate_zones,
        },
        'hydrology_and_land': {
            'ocean_percentage': round(ocean_pct, 1),
            'land_percentage': round(land_pct, 1),
            'ocean_composition': planet.sub_blocks.get('Ocean', SCBlock()).sub_blocks.get('Composition', SCBlock()).props if 'Ocean' in planet.sub_blocks else {'H2O': 100},
        },
        'habitability_evaluation': {
            'overall_index': round(overall_habitability, 1),
            'grade': 'S (Pristine)' if overall_habitability >= 90 else ('A (Comfortable)' if overall_habitability >= 75 else ('B (Challenging)' if overall_habitability >= 55 else 'C (Harsh Frontier)')),
            'factor_scores': habitability_factors,
        },
        'logistics_profile': logistics,
    }


# ==============================================================================
# 5. C++17 HEADER GENERATOR
# ==============================================================================

def generate_cpp_header(data: Dict[str, Any], output_path: Path):
    """Generates a clean C++17 PlanetProfile.h header for capitalist-03."""
    phys = data['physical_dimensions']
    cal = data['celestial_calendar']
    atmo = data['atmosphere_and_climate']
    hydro = data['hydrology_and_land']
    star = data['host_star']
    hab = data['habitability_evaluation']

    solar_day = cal['solar_day_hours'] if isinstance(cal['solar_day_hours'], (int, float)) else -1.0
    local_days = cal['local_days_per_year'] if isinstance(cal['local_days_per_year'], (int, float)) else 1.0

    header_content = f"""// Generated by CAPITALIST Planet Reader Engine
// Target Planet: {data['planet_name']} ({data['planet_class']})
#pragma once

#include <cstdint>
#include <string_view>

namespace Capitalist::Astrometry {{

struct PlanetProfile {{
    // Identification
    static constexpr std::string_view PlanetName = "{data['planet_name']}";
    static constexpr std::string_view PlanetClass = "{data['planet_class']}";
    static constexpr std::string_view HostStarName = "{star['name']}";
    static constexpr std::string_view HostStarClass = "{star['spectral_type']}";

    // Physical Dimensions
    static constexpr double MassEarth = {phys['mass_earth']};
    static constexpr double RadiusKm = {phys['radius_km']};
    static constexpr double SurfaceGravityG = {phys['surface_gravity_g']};
    static constexpr double SurfaceGravityMs2 = {phys['surface_gravity_ms2']};
    static constexpr double TotalSurfaceAreaMillionKm2 = {phys['surface_area_total_million_km2']};
    static constexpr double LandAreaMillionKm2 = {phys['land_area_million_km2']};

    // Celestial Calendar & Orbits
    static constexpr double SemiMajorAxisAU = {cal['semi_major_axis_au']};
    static constexpr double OrbitalEccentricity = {cal['eccentricity']};
    static constexpr double OrbitalPeriodYears = {cal['orbital_period_years']};
    static constexpr double YearEarthDays = {cal['year_earth_days']};
    static constexpr double SiderealRotationHours = {cal['sidereal_rotation_hours']};
    static constexpr double SolarDayHours = {solar_day}; // -1.0 = Tidally Locked
    static constexpr double LocalDaysPerYear = {local_days};
    static constexpr double ObliquityDegrees = {cal['obliquity_deg']};

    // Atmosphere & Fluid Dynamics
    static constexpr double SurfacePressureAtm = {atmo['surface_pressure_atm']};
    static constexpr double AirDensityKgM3 = {atmo['air_density_kg_m3']};
    static constexpr double AviationLiftPenalty = {atmo['aviation_lift_penalty_factor']};
    static constexpr double O2PartialPressureAtm = {atmo['o2_partial_pressure_atm']};

    // Hydrology & Geography
    static constexpr double OceanCoveragePct = {hydro['ocean_percentage']};
    static constexpr double LandCoveragePct = {hydro['land_percentage']};

    // Habitability Evaluation
    static constexpr double HabitabilityIndex = {hab['overall_index']};
    static constexpr std::string_view HabitabilityGrade = "{hab['grade']}";
}};

}} // namespace Capitalist::Astrometry
"""
    with open(output_path, 'w', encoding='utf-8') as f:
        f.write(header_content)


# ==============================================================================
# 6. MAIN WORKFLOW & CLI
# ==============================================================================

def process_planet_folder(folder_path: Path, preferred_planet: Optional[str] = None, 
                          output_dir: Optional[Path] = None,
                          sea_level_km: Optional[float] = None,
                          sea_level_ratio: Optional[float] = None) -> Dict[str, Any]:
    folder = folder_path.resolve()
    if not folder.exists() or not folder.is_dir():
        raise FileNotFoundError(f"Target planet folder does not exist: {folder}")

    # 1. Discover .sc file
    sc_files = list(folder.glob("*.sc"))
    if not sc_files:
        raise FileNotFoundError(f"No .sc file found in folder: {folder}")
    sc_file = sc_files[0]

    # 2. Discover Heightmap image
    heightmap_file = find_heightmap_file(folder)

    # 3. Parse .sc file
    blocks = parse_sc_blocks(sc_file)
    target_name = preferred_planet or folder.name
    planet_block, body_map = select_target_planet(blocks, target_name)
    if not planet_block:
        raise ValueError(f"Could not find any suitable planet in {sc_file.name}")

    # 4. Resolve Star System
    star_info = resolve_star_system(planet_block, body_map)

    # 5. Analyze Heightmap (if present)
    heightmap_data = None
    if heightmap_file:
        surface_block = planet_block.sub_blocks.get('Surface')
        bump_h = surface_block.get_num('BumpHeight', 15.0) if surface_block else 15.0
        bump_o = surface_block.get_num('BumpOffset', 3.0) if surface_block else 3.0
        sc_sea_lvl = surface_block.get_num('seaLevel', 0.0) if surface_block else None
        heightmap_data = analyze_heightmap(
            heightmap_file, 
            bump_h, 
            bump_o,
            sea_level_km_override=sea_level_km,
            sea_level_ratio_override=sea_level_ratio,
            sc_sea_level_ratio=sc_sea_lvl
        )

    # 6. Evaluate Astrometry & Physics
    profile = evaluate_planet_physics(planet_block, star_info, heightmap_data)
    profile['sc_source_file'] = str(sc_file)
    profile['heightmap_source_file'] = str(heightmap_file) if heightmap_file else "None (No image provided)"
    if heightmap_data:
        profile['topography_analysis'] = heightmap_data

    # 7. Write JSON & C++ deliverables
    out_dir = (output_dir or folder).resolve()
    out_dir.mkdir(parents=True, exist_ok=True)

    json_path = out_dir / "planet_profile.json"
    with open(json_path, 'w', encoding='utf-8') as f:
        json.dump(profile, f, indent=2)

    cpp_header_path = out_dir / "PlanetProfile.h"
    generate_cpp_header(profile, cpp_header_path)

    return profile


def print_summary_report(profile: Dict[str, Any]):
    print("=" * 78)
    print(f"  CAPITALIST PLANETARY EVALUATION REPORT: {profile['planet_name'].upper()}")
    print("=" * 78)
    print(f"  Class:         {profile['planet_class']}")
    print(f"  Host Star:     {profile['host_star']['name']} ({profile['host_star']['spectral_type']}) - {profile['host_star']['temperature_kelvin']} K")
    if profile['binary_companions']:
        for s in profile['binary_companions']:
            print(f"  Companion:     {s['name']} ({s['class']}) @ {s['distance_au']} AU, Flux: {s['surface_flux_w_m2']} W/m²")
    print("-" * 78)
    
    phys = profile['physical_dimensions']
    print("  [PHYSICAL DIMENSIONS & GRAVITY]")
    print(f"    Radius:             {phys['radius_km']:,.1f} km ({phys['radius_km']/R_EARTH_KM:.2f}x Earth)")
    print(f"    Mass:               {phys['mass_earth']} Earth Masses")
    print(f"    Surface Gravity:    {phys['surface_gravity_g']:.3f} g ({phys['surface_gravity_ms2']:.2f} m/s²)")
    print(f"    Total Surface Area: {phys['surface_area_total_million_km2']:,.1f} million km²")
    print(f"    Land Surface Area:  {phys['land_area_million_km2']:,.1f} million km²")
    print("-" * 78)

    cal = profile['celestial_calendar']
    print("  [CALENDAR & CELESTIAL CLOCK]")
    print(f"    Semi-Major Axis:    {cal['semi_major_axis_au']} AU (e = {cal['eccentricity']})")
    print(f"    Orbital Year:       {cal['year_earth_days']} Earth Days ({cal['orbital_period_years']} Earth Years)")
    print(f"    Sidereal Day:       {cal['sidereal_rotation_hours']:.4f} Hours")
    print(f"    Solar Day Length:   {cal['solar_day_hours']} Hours")
    print(f"    Local Days / Year:  {cal['local_days_per_year']} Local Days")
    print(f"    Obliquity (Tilt):   {cal['obliquity_deg']}°")
    print("-" * 78)

    atmo = profile['atmosphere_and_climate']
    print("  [ATMOSPHERE, CLIMATE & LOGISTICS]")
    print(f"    Surface Pressure:   {atmo['surface_pressure_atm']} atm")
    print(f"    Air Density:        {atmo['air_density_kg_m3']} kg/m³")
    print(f"    Mean Surface Temp:  {atmo['surface_temp_avg_c']:+.1f}°C ({atmo['surface_temp_avg_k']} K)")
    print(f"    pO2 Breathable:     {atmo['o2_partial_pressure_atm']} atm (Target: 0.16 - 0.28)")
    print(f"    Aviation Penalty:   {atmo['aviation_lift_penalty_factor']}x (Earth standard = 1.00x)")
    print(f"    Logistics Dominance:")
    for mode, desc in profile['logistics_profile'].items():
        print(f"      - {mode.replace('_', ' ').title()}: {desc}")
    print("-" * 78)

    hydro = profile['hydrology_and_land']
    print("  [GEOGRAPHY & HYDROLOGY (STRICTLY FROM SEA LEVEL)]")
    print(f"    Ocean Coverage:     {hydro['ocean_percentage']}%")
    print(f"    Land Coverage:      {hydro['land_percentage']}%")
    if 'topography_analysis' in profile:
        topo = profile['topography_analysis']
        print(f"    Heightmap Source:   {topo['bit_depth']} ({topo['resolution']})")
        print(f"    Sea Level Datum:    {topo['sea_level_km']:+.3f} km ({topo['sea_level_source']})")
        print(f"    Elevation Range:    {topo['elevation_min_km']:+.2f} km to {topo['elevation_max_km']:+.2f} km")
        print(f"    Mean Land Elev:     {topo['mean_land_elevation_km']:+.2f} km (90th Pct: {topo['peak_90th_percentile_km']:+.2f} km)")
        print(f"    Mountain Terrain:   {topo['mountain_terrain_percentage']}%")
    print("-" * 78)

    hab = profile['habitability_evaluation']
    print(f"  [HABITABILITY INDEX: {hab['overall_index']} / 100 - GRADE: {hab['grade']}]")
    print(f"    Gravity Score:      {hab['factor_scores']['gravity']} / 100")
    print(f"    Breathability:      {hab['factor_scores']['breathability']} / 100")
    print(f"    Temperature:        {hab['factor_scores']['surface_temperature']} / 100")
    print(f"    Hydrology:          {hab['factor_scores']['hydrology']} / 100")
    print("=" * 78)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description="CAPITALIST Planet Reader & Astrometry Engine")
    parser.add_argument("folder", help="Target planet folder containing .sc file and heightmap image")
    parser.add_argument("--planet", "-p", help="Target planet name inside .sc file (optional)")
    parser.add_argument("--output", "-o", help="Output directory for JSON and C++ header (defaults to planet folder)")
    parser.add_argument("--sea-level", type=float, help="Optionally set sea level in km (e.g. 0.0, -1.604, +0.1)")
    parser.add_argument("--sea-level-meters", type=float, help="Optionally set sea level in meters (e.g. 0, -1604, +100)")
    parser.add_argument("--sea-level-ratio", type=float, help="Optionally set normalized sea level ratio 0.0..1.0 (e.g. 0.183, 0.477)")

    args = parser.parse_args()

    sl_km = args.sea_level
    if sl_km is None and args.sea_level_meters is not None:
        sl_km = args.sea_level_meters / 1000.0

    try:
        profile_res = process_planet_folder(
            Path(args.folder), 
            args.planet, 
            Path(args.output) if args.output else None,
            sea_level_km=sl_km,
            sea_level_ratio=args.sea_level_ratio
        )
        print_summary_report(profile_res)
    except Exception as err:
        print(f"\n[ERROR] Planet Reader failed: {err}", file=sys.stderr)
        sys.exit(1)
