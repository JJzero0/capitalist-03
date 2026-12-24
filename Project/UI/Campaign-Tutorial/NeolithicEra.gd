extends Control

## NeolithicEra.gd
## Primitive prototype for Year 00025 HE (Neolithic Era - First Settlement).
## Grounded physical simulation:
## - Population & labor assignment
## - Perishable meat (2 days raw, 7 days smoked)
## - Heavy gear (Basalt Quern = 45 kg)
## - Carry weight limits (240 kg max)
## - The Great Split: Brak leaves with hunters if you refuse to migrate
## - The Winter test & Spring payoff

# -------------------------------------------------------------
# Simulation State
# -------------------------------------------------------------
var day: int = 1
var month: int = 10 # Starts in October (Late Autumn)
var year: int = 25 # Year 00025 HE

# Clan Demographics
var total_population: int = 26
var hunters_count: int = 8
var gatherers_count: int = 6
var grinders_count: int = 2
var woodcutters_count: int = 2
var idle_count: int = 0

var adults: int = 18
var elders: int = 4
var children: int = 4

# Characters & Politics
var is_split: bool = false
var brak_with_us: bool = true
var brak_hunters: int = 10
var settlement_founded: bool = false

# Pantry & Resources (in kg)
var fresh_meat_kg: float = 28.0
var fresh_meat_timer: int = 2 # Days until rot
var smoked_meat_kg: float = 14.0
var smoked_meat_timer: int = 7 # Days until rot
var wild_grain_kg: float = 95.0 # Inedible raw
var flour_kg: float = 12.0 # Edible
var firewood_kg: float = 45.0

# Tech & Camp Improvements
var has_smoking_rack: bool = false
var has_basalt_quern: bool = false
var basalt_quern_progress: int = 0 # Needs 4 days of grinding labor
var has_storage_pit: bool = false
var storage_pit_progress: int = 0 # Needs 6 days of camp labor

# Max nomadic carry capacity (kg)
const MAX_CARRY_CAPACITY: float = 240.0

# UI Node References
@onready var date_label: Label = %DateLabel
@onready var season_label: Label = %SeasonLabel
@onready var weather_label: Label = %WeatherLabel

@onready var pop_label: Label = %PopLabel
@onready var demographics_label: Label = %DemographicsLabel
@onready var brak_status_label: Label = %BrakStatusLabel

@onready var weight_bar: ProgressBar = %WeightBar
@onready var weight_label: Label = %WeightLabel

@onready var fresh_meat_label: Label = %FreshMeatLabel
@onready var smoked_meat_label: Label = %SmokedMeatLabel
@onready var grain_label: Label = %GrainLabel
@onready var flour_label: Label = %FlourLabel
@onready var firewood_label: Label = %FirewoodLabel

@onready var hunters_val_label: Label = %HuntersValLabel
@onready var gatherers_val_label: Label = %GatherersValLabel
@onready var grinders_val_label: Label = %GrindersValLabel
@onready var woodcutters_val_label: Label = %WoodcuttersValLabel
@onready var available_workers_label: Label = %AvailableWorkersLabel

@onready var smoke_rack_btn: Button = %SmokeRackBtn
@onready var basalt_quern_btn: Button = %BasaltQuernBtn
@onready var storage_pit_btn: Button = %StoragePitBtn

@onready var advance_day_btn: Button = %AdvanceDayBtn
@onready var migrate_btn: Button = %MigrateBtn
@onready var event_log: RichTextLabel = %EventLog


func _ready() -> void:
	_connect_ui_signals()
	_log_event("[b]Year 00025 HE (Late Autumn)[/b]: Your nomadic band rests in the lush Oak-Pistachio foothills.")
	_log_event("The clan is led by your big cousin [b]Brak[/b], who demands meat and honor. You manage the baskets, hearth, and supplies.")
	_log_event("Wild emmer wheat and acorns are everywhere, but winter approaches. Nomadic law says to follow the herds south...")
	_update_ui()


func _unhandled_input(event: InputEvent) -> void:
	if event.is_action_pressed("ui_accept"): # Spacebar
		_on_advance_day_pressed()


func _connect_ui_signals() -> void:
	advance_day_btn.pressed.connect(_on_advance_day_pressed)
	migrate_btn.pressed.connect(_on_migrate_pressed)

	smoke_rack_btn.pressed.connect(_on_build_smoke_rack_pressed)
	basalt_quern_btn.pressed.connect(_on_build_basalt_quern_pressed)
	storage_pit_btn.pressed.connect(_on_build_storage_pit_pressed)

	%HuntersMinus.pressed.connect(func(): _adjust_worker("hunters", -1))
	%HuntersPlus.pressed.connect(func(): _adjust_worker("hunters", 1))

	%GatherersMinus.pressed.connect(func(): _adjust_worker("gatherers", -1))
	%GatherersPlus.pressed.connect(func(): _adjust_worker("gatherers", 1))

	%GrindersMinus.pressed.connect(func(): _adjust_worker("grinders", -1))
	%GrindersPlus.pressed.connect(func(): _adjust_worker("grinders", 1))

	%WoodcuttersMinus.pressed.connect(func(): _adjust_worker("woodcutters", -1))
	%WoodcuttersPlus.pressed.connect(func(): _adjust_worker("woodcutters", 1))

	%ExitToMenuBtn.pressed.connect(func(): get_tree().change_scene_to_file("res://UI/Menus/MainMenu.tscn"))


# -------------------------------------------------------------
# Worker Allocation
# -------------------------------------------------------------
func _get_assigned_workers() -> int:
	return hunters_count + gatherers_count + grinders_count + woodcutters_count


func _adjust_worker(role: String, delta: int) -> void:
	var total_assigned = _get_assigned_workers()
	var max_available = adults if not is_split else (adults - brak_hunters)

	if delta > 0 and total_assigned >= max_available:
		return # No free adults

	match role:
		"hunters":
			if delta < 0 and hunters_count <= 0: return
			hunters_count += delta
		"gatherers":
			if delta < 0 and gatherers_count <= 0: return
			gatherers_count += delta
		"grinders":
			if delta < 0 and grinders_count <= 0: return
			grinders_count += delta
		"woodcutters":
			if delta < 0 and woodcutters_count <= 0: return
			woodcutters_count += delta

	_update_ui()


# -------------------------------------------------------------
# Daily Simulation Tick
# -------------------------------------------------------------
func _on_advance_day_pressed() -> void:
	day += 1
	if day > 30:
		day = 1
		month += 1
		if month > 12:
			month = 1
			year += 1

	var is_winter: bool = (month == 11 or month == 12)
	var is_spring: bool = (month >= 1 and month <= 4)

	# 1. Weather & Season checks
	var weather_desc := "Clear & Mild"
	if is_winter:
		weather_desc = "Freezing Cold Rain & Frost"
	elif month == 10:
		weather_desc = "Chilly Autumn Breeze"
	elif is_spring:
		weather_desc = "Warm Spring Sun & Blooming Hills"

	weather_label.text = "Weather: " + weather_desc

	# 2. Check for The Great Split (Day 15 of Autumn)
	if month == 10 and day >= 15 and not is_split:
		_trigger_the_schism()

	# 3. Daily Production
	_process_production(is_winter)

	# 4. Daily Food & Firewood Consumption
	_process_consumption(is_winter)

	# 5. Food Spoilage & Preservation
	_process_spoilage(is_winter)

	# 6. Tech Building Progress
	_process_construction()

	# 7. Check for Victory / Spring Arrival
	if is_split and not settlement_founded and is_spring:
		_trigger_the_return_of_brak()

	_update_ui()


func _process_production(is_winter: bool) -> void:
	# A. Hunting: Brak & hunters chase game
	if hunters_count > 0:
		if is_winter:
			_log_event("Day %d: Hunters searched the hills, but the herds migrated south. Yield: 0 kg meat." % day)
		else:
			# Stochastic hunt: ~3.5 kg per hunter on average
			var hunt_roll = randf_range(0.5, 1.8)
			var meat_yield = round(hunters_count * 3.5 * hunt_roll)
			fresh_meat_kg += meat_yield
			fresh_meat_timer = 2 # Reset timer on new fresh meat
			_log_event("Day %d: Hunters brought back %.0f kg of fresh deer/gazelle meat." % [day, meat_yield])

	# B. Gathering: Wild emmer wheat & acorns
	if gatherers_count > 0:
		if is_winter:
			_log_event("Day %d: Gatherers found only bare branches in the frost. Yield: 0 kg grain." % day)
		else:
			var grain_yield = round(gatherers_count * 8.0)
			wild_grain_kg += grain_yield
			_log_event("Day %d: Gatherers harvested %.0f kg of wild emmer seed and acorns." % [day, grain_yield])

	# C. Grinding: Pounding grain into edible flour
	if grinders_count > 0 and wild_grain_kg > 0:
		var grind_rate_per_worker = 16.0 if has_basalt_quern else 2.5
		var can_grind = min(wild_grain_kg, grinders_count * grind_rate_per_worker)
		wild_grain_kg -= can_grind
		flour_kg += can_grind
		var tool_name = "Basalt Quern" if has_basalt_quern else "river pebbles"
		_log_event("Day %d: Grinders crushed %.0f kg of grain into flour using %s." % [day, can_grind, tool_name])

	# D. Woodcutting
	if woodcutters_count > 0:
		var wood_yield = round(woodcutters_count * 7.0)
		firewood_kg += wood_yield

	# E. Meat Smoking (Father's technique)
	if has_smoking_rack and fresh_meat_kg > 5.0 and firewood_kg >= 2.0:
		var to_smoke = min(fresh_meat_kg, 10.0)
		fresh_meat_kg -= to_smoke
		smoked_meat_kg += to_smoke
		smoked_meat_timer = 7
		firewood_kg -= 2.0
		_log_event("Day %d: Smoked %.0f kg of meat over green oak fire. It will now last 7 days." % [day, to_smoke])


func _process_consumption(is_winter: bool) -> void:
	var people = total_population
	var daily_food_needed = float(people) * 1.0 # 1 kg food per person per day

	# Food priority: 1. Fresh meat (eat before it rots) -> 2. Smoked meat -> 3. Flour
	var fed = 0.0

	# Eat fresh meat first
	if fresh_meat_kg > 0:
		var eat_fresh = min(fresh_meat_kg, daily_food_needed)
		fresh_meat_kg -= eat_fresh
		fed += eat_fresh

	# Eat smoked meat next
	if fed < daily_food_needed and smoked_meat_kg > 0:
		var eat_smoked = min(smoked_meat_kg, daily_food_needed - fed)
		smoked_meat_kg -= eat_smoked
		fed += eat_smoked

	# Eat ground flour porridge
	if fed < daily_food_needed and flour_kg > 0:
		var eat_flour = min(flour_kg, daily_food_needed - fed)
		flour_kg -= eat_flour
		fed += eat_flour

	if fed < daily_food_needed:
		_log_event("[color=red]Day %d: Food shortage! Clan needed %.0f kg, but only had %.0f kg. People went to sleep hungry.[/color]" % [day, daily_food_needed, fed])

	# Firewood consumption
	var wood_needed = 12.0 if is_winter else 4.0
	if firewood_kg >= wood_needed:
		firewood_kg -= wood_needed
	else:
		firewood_kg = 0.0
		if is_winter:
			_log_event("[color=red]Day %d: The hearth went cold in the freezing rain! Elders and children are shivering.[/color]" % day)


func _process_spoilage(is_winter: bool) -> void:
	# Fresh meat rot
	fresh_meat_timer -= 1
	if fresh_meat_timer <= 0 and fresh_meat_kg > 0:
		_log_event("[color=orange]Day %d: %.0f kg of unsmoked fresh meat spoiled into flies and rot![/color]" % [day, fresh_meat_kg])
		fresh_meat_kg = 0.0
		fresh_meat_timer = 2

	# Smoked meat rot
	if smoked_meat_kg > 0:
		smoked_meat_timer -= 1
		if smoked_meat_timer <= 0:
			_log_event("[color=orange]Day %d: Smoked meat batch went rancid.[/color]" % day)
			smoked_meat_kg = 0.0
			smoked_meat_timer = 7

	# Exposed grain damage in winter rain if no storage pit
	if is_winter and not has_storage_pit and wild_grain_kg > 0:
		var ruined = wild_grain_kg * 0.15
		wild_grain_kg -= ruined
		_log_event("[color=orange]Day %d: Freezing winter rain soaked the open grain baskets! Lost %.0f kg to rot and mold.[/color]" % [day, ruined])


func _process_construction() -> void:
	# Basalt quern crafting
	if not has_basalt_quern and basalt_quern_progress > 0:
		basalt_quern_progress += 1
		if basalt_quern_progress >= 4:
			has_basalt_quern = true
			_log_event("[color=cyan]Day %d: Completed carving the 45-kg Basalt Saddle Quern! Grinding capacity skyrocketed.[/color]" % day)

	# Storage pit digging
	if not has_storage_pit and storage_pit_progress > 0:
		storage_pit_progress += 1
		if storage_pit_progress >= 6:
			has_storage_pit = true
			_log_event("[color=cyan]Day %d: Completed digging the stone-lined dry Storage Pit! Grain is now 100%% safe from rain.[/color]" % day)


# -------------------------------------------------------------
# Story Events
# -------------------------------------------------------------
func _trigger_the_schism() -> void:
	is_split = true
	brak_with_us = false

	# Brak takes 10 prime hunters south
	total_population -= brak_hunters
	adults -= brak_hunters
	hunters_count = 0 # All prime hunters left!

	_log_event("\n[color=yellow]================================================================[/color]")
	_log_event("[b][color=yellow]EVENT: THE CLAN SCHISM (The Great Split)[/color][/b]")
	_log_event("Brak looks at the iced passes and sneers: [i]'The herds walk south! You want to sit in the mud with toothless elders and eat grass? Freeze then. We follow the blood.'[/i]")
	_log_event("Brak and 10 prime hunters march south with their spears.")
	_log_event("You are left behind with 16 souls: 4 Elders, 6 Mothers, 5 Children, and yourself.")
	_log_event("You have no elite hunters left. Your survival now depends entirely on your grain, fire, and logistics!")
	_log_event("[color=yellow]================================================================[/color]\n")


func _trigger_the_return_of_brak() -> void:
	settlement_founded = true
	total_population += 6 # Brak and surviving hunters

	_log_event("\n[color=green]================================================================[/color]")
	_log_event("[b][color=green]VICTORY: THE RETURN OF BRAK & THE FIRST VILLAGE[/color][/b]")
	_log_event("Spring sunshine floods the valley. Wildflowers bloom across the hills.")
	_log_event("A ragged band of 6 emaciated hunters stumbles over the ridge. It is Brak—frostbitten, ribs showing, spear trailing in the dirt.")
	_log_event("They expected to find your bones picked clean by hyenas. Instead, they smell warm oat-and-acorn bread baking on hot stones.")
	_log_event("Your elders are alive. Your children are healthy. Your stone huts kept everyone warm.")
	_log_event("Brak drops his spear in silence and asks for a bowl of porridge.")
	_log_event("[b]The 200,000-year nomadic cycle is broken. You have founded the first permanent settlement on Earth![/b]")
	_log_event("[color=green]================================================================[/color]\n")


# -------------------------------------------------------------
# Player Actions
# -------------------------------------------------------------
func _on_migrate_pressed() -> void:
	var total_weight = _calculate_current_weight()
	_log_event("\n[color=yellow]--- MIGRATION ROUTINE INITIATED ---[/color]")
	if total_weight > MAX_CARRY_CAPACITY:
		var excess = total_weight - MAX_CARRY_CAPACITY
		_log_event("Your clan can only carry %.0f kg! You had to abandon %.0f kg of grain on the dirt." % [MAX_CARRY_CAPACITY, excess])
		wild_grain_kg = max(0.0, wild_grain_kg - excess)

	if has_basalt_quern:
		_log_event("The 45-kg Basalt Quern was too heavy to carry over the mountain pass. Abandoned.")
		has_basalt_quern = false
		basalt_quern_progress = 0

	if has_storage_pit:
		_log_event("The Storage Pit is dug into bedrock and cannot be moved.")
		has_storage_pit = false
		storage_pit_progress = 0

	# Trek exhaustion
	day += 5
	_log_event("The clan marched for 5 grueling days through freezing rain.")
	_log_event("Arrived in the barren southern winter scrubland. Game is scarce. The clan is exhausted.")
	_update_ui()


func _on_build_smoke_rack_pressed() -> void:
	if firewood_kg >= 10.0:
		firewood_kg -= 10.0
		has_smoking_rack = true
		smoke_rack_btn.disabled = true
		smoke_rack_btn.text = "✔ Smoke Rack Built"
		_log_event("Constructed an oak-branch smoking tripod. You can now preserve meat for up to a week!")
		_update_ui()


func _on_build_basalt_quern_pressed() -> void:
	if basalt_quern_progress == 0:
		basalt_quern_progress = 1
		basalt_quern_btn.disabled = true
		basalt_quern_btn.text = "Carving Quern (In Progress...)"
		_log_event("Began carving a massive 45-kg Basalt Saddle Quern from the riverbed bluff...")
		_update_ui()


func _on_build_storage_pit_pressed() -> void:
	if storage_pit_progress == 0:
		storage_pit_progress = 1
		storage_pit_btn.disabled = true
		storage_pit_btn.text = "Digging Storage Pit (In Progress...)"
		_log_event("Began excavating a dry, bell-shaped limestone grain storage pit...")
		_update_ui()


# -------------------------------------------------------------
# Weight & UI Helpers
# -------------------------------------------------------------
func _calculate_current_weight() -> float:
	var w = fresh_meat_kg + smoked_meat_kg + wild_grain_kg + flour_kg + firewood_kg
	if has_basalt_quern:
		w += 45.0 # Basalt slab weight
	return w


func _update_ui() -> void:
	date_label.text = "Date: %02d/%02d/%05d HE" % [day, month, year]

	var season_text := "Late Autumn"
	if month == 11 or month == 12:
		season_text = "Winter Chill"
	elif month >= 1 and month <= 4:
		season_text = "Spring Blossom"
	season_label.text = "Season: " + season_text

	pop_label.text = "Clan Souls: %d" % total_population
	if is_split:
		demographics_label.text = "Village Roster: %d Adults | %d Elders | %d Children (Hunters departed)" % [adults, elders, children]
		brak_status_label.text = "Status: Brak and 10 hunters departed south into the lowlands."
		brak_status_label.add_theme_color_override("font_color", Color(0.9, 0.6, 0.3))
	else:
		demographics_label.text = "Clan Roster: %d Adults | %d Elders | %d Children" % [adults, elders, children]
		brak_status_label.text = "Status: Brak leads the hunting pack. Urging migration south."
		brak_status_label.add_theme_color_override("font_color", Color(0.4, 0.8, 1.0))

	# Inventory
	fresh_meat_label.text = "Fresh Meat: %.0f kg (Spoils in %d days)" % [fresh_meat_kg, fresh_meat_timer]
	smoked_meat_label.text = "Smoked Meat: %.0f kg (Spoils in %d days)" % [smoked_meat_kg, smoked_meat_timer]
	grain_label.text = "Wild Emmer Grain: %.0f kg (Dry, inedible raw)" % wild_grain_kg
	flour_label.text = "Ground Flour / Meal: %.0f kg (Ready to eat)" % flour_kg
	firewood_label.text = "Firewood: %.0f kg" % firewood_kg

	# Weight
	var cur_w = _calculate_current_weight()
	weight_bar.max_value = MAX_CARRY_CAPACITY
	weight_bar.value = cur_w
	weight_label.text = "Clan Weight: %.0f kg / %.0f kg Max Nomadic Capacity" % [cur_w, MAX_CARRY_CAPACITY]
	if cur_w > MAX_CARRY_CAPACITY:
		weight_label.add_theme_color_override("font_color", Color(1.0, 0.3, 0.3))
	else:
		weight_label.add_theme_color_override("font_color", Color(0.8, 0.9, 1.0))

	# Workers
	hunters_val_label.text = str(hunters_count)
	gatherers_val_label.text = str(gatherers_count)
	grinders_val_label.text = str(grinders_count)
	woodcutters_val_label.text = str(woodcutters_count)

	var assigned = _get_assigned_workers()
	var max_w = adults
	available_workers_label.text = "Assigned: %d / %d Adults available" % [assigned, max_w]

	# Buttons state
	if has_smoking_rack:
		smoke_rack_btn.disabled = true
		smoke_rack_btn.text = "✔ Smoke Rack Built"
	else:
		smoke_rack_btn.disabled = (firewood_kg < 10.0)

	if has_basalt_quern:
		basalt_quern_btn.disabled = true
		basalt_quern_btn.text = "✔ Basalt Quern (45 kg) in Camp"
	elif basalt_quern_progress > 0:
		basalt_quern_btn.disabled = true
		basalt_quern_btn.text = "Carving Quern (%d/4 days)" % basalt_quern_progress

	if has_storage_pit:
		storage_pit_btn.disabled = true
		storage_pit_btn.text = "✔ Storage Pit (Rainproof) Ready"
	elif storage_pit_progress > 0:
		storage_pit_btn.disabled = true
		storage_pit_btn.text = "Digging Storage Pit (%d/6 days)" % storage_pit_progress


func _log_event(msg: String) -> void:
	if event_log:
		event_log.append_text(msg + "\n")
