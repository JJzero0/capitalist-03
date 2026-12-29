extends AspectRatioContainer

const PortraitCatalogScript := preload("res://UI/Components/Portrait/PortraitCatalog.gd")
const MAX_SVG_TEX_CACHE := 48

static var _svg_tex_cache: Dictionary = {}
static var _svg_tex_cache_order: Array[String] = []

## PortraitView.gd
## Reusable 3.5 : 4.5 passport-ratio head-and-shoulders portrait widget rendered from PortraitCatalog SVGs.

@export_range(0.15, 2.0, 0.05) var svg_scale: float = 0.75

@onready var portrait_texture_rect: TextureRect = %PortraitTextureRect

var _pending_face: Dictionary = {}
var _pending_appearance: Dictionary = {}
var _pending_custom_texture: Texture2D = null
var _has_pending: bool = false
var _last_svg: String = ""


func _ready() -> void:
	ratio = PortraitCatalogScript.ASPECT_RATIO
	stretch_mode = AspectRatioContainer.STRETCH_FIT
	if _pending_custom_texture != null:
		set_custom_texture(_pending_custom_texture)
	elif _has_pending:
		set_portrait(_pending_face, _pending_appearance)
	else:
		set_portrait(PortraitCatalogScript.default_face(), PortraitCatalogScript.default_appearance())


func set_portrait(face: Dictionary, appearance: Dictionary) -> void:
	_pending_custom_texture = null
	_pending_face = face.duplicate()
	_pending_appearance = appearance.duplicate()
	_has_pending = true
	if not is_node_ready() or portrait_texture_rect == null:
		return

	var svg := PortraitCatalogScript.build_svg(_pending_face, _pending_appearance)
	if svg.is_empty():
		return
	portrait_texture_rect.stretch_mode = TextureRect.STRETCH_KEEP_ASPECT_CENTERED
	if svg == _last_svg and portrait_texture_rect.texture != null:
		return
	_last_svg = svg

	var cache_key := "%.2f|%s" % [svg_scale, svg]
	if _svg_tex_cache.has(cache_key):
		portrait_texture_rect.texture = _svg_tex_cache[cache_key]
		return

	var img := Image.new()
	var err := img.load_svg_from_string(svg, svg_scale)
	if err != OK:
		push_error("PortraitView: Failed to rasterize portrait SVG (err=%d)" % err)
		return
	var tex := ImageTexture.create_from_image(img)
	if _svg_tex_cache_order.size() >= MAX_SVG_TEX_CACHE:
		var evict_key: String = _svg_tex_cache_order.pop_front()
		_svg_tex_cache.erase(evict_key)
	_svg_tex_cache[cache_key] = tex
	_svg_tex_cache_order.append(cache_key)
	portrait_texture_rect.texture = tex


func set_custom_texture(tex: Texture2D) -> void:
	_pending_custom_texture = tex
	if not is_node_ready() or portrait_texture_rect == null:
		return
	if tex == null:
		if _has_pending:
			set_portrait(_pending_face, _pending_appearance)
		return
	_last_svg = ""
	portrait_texture_rect.stretch_mode = TextureRect.STRETCH_KEEP_ASPECT_COVERED
	portrait_texture_rect.texture = tex


func set_codes(face_code: String, appearance_code: String) -> void:
	set_portrait(
		PortraitCatalogScript.decode_face(face_code),
		PortraitCatalogScript.decode_appearance(appearance_code)
	)


func get_last_svg() -> String:
	return _last_svg
