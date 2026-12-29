# Godot Sponza: Custom FPS counter implementation
# Inspired by <http://www.growingwiththeweb.com/2017/12/fast-simple-js-fps-counter.html>
#
# Copyright © 2017-present Hugo Locurcio and contributors - MIT License
# See `LICENSE.md` included in the source distribution for details.

extends Label

# Timestamps of frames rendered in the last second
var times: Array[int] = []
var _head: int = 0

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
	var cutoff := now - 1000

	# O(1) amortized ring trimming instead of O(N) pop_front() per frame
	while _head < times.size() and times[_head] <= cutoff:
		_head += 1

	times.append(now)
	if _head >= 128 and _head * 2 >= times.size():
		times = times.slice(_head)
		_head = 0

	fps = times.size() - _head

	text = "%d FPS | %.3f sec | max %.1f ms" % [
		fps,
		elapsed,
		max_frame_ms
	]

	if fps == 1:
		max_frame_ms = 0.0
