# Godot Sponza: Custom FPS counter implementation
# Inspired by <http://www.growingwiththeweb.com/2017/12/fast-simple-js-fps-counter.html>
#
# Copyright © 2017-present Hugo Locurcio and contributors - MIT License
# See `LICENSE.md` included in the source distribution for details.

extends Label

# Timestamps of frames rendered in the last second
var times := []

# Frames per second
var fps := 0

# Seconds since this label started processing
var elapsed := 0.0

# Biggest frame time seen during the current second
var max_frame_ms := 0.0


func _process(delta: float) -> void:
	elapsed += delta
	max_frame_ms = max(max_frame_ms, delta * 1000.0)

	var now := Time.get_ticks_msec()

	# Remove frames older than 1 second in the `times` array
	while times.size() > 0 and times[0] <= now - 1000:
		times.pop_front()

	times.append(now)
	fps = times.size()

	text = "%d FPS | %.3f sec | max %.1f ms" % [
		fps,
		elapsed,
		max_frame_ms
	]

	if times.size() == 1:
		max_frame_ms = 0.0
