extends Button


# Called when the node enters the scene tree for the first time.
func _ready():
	self.pressed.connect(_on_exit_button_pressed)
	
func _on_exit_button_pressed():
	get_tree().quit()
