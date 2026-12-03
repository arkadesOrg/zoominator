#pragma once

#include <algorithm>
#include <cmath>

namespace zoominator {

class ZoomAnimation {
public:
	double value() const { return progress; }
	bool finished() const { return phase >= 1.0; }

	void advance(bool zoomIn, double seconds, double duration, double rate)
	{
		const double goal = zoomIn ? 1.0 : 0.0;
		if (duration <= 0.0) {
			target = progress = goal;
			phase = 1.0;
			velocity = 0.0;
			return;
		}

		const double phaseRate = rate / duration;
		if (goal != target) {
			start = progress;
			target = goal;
			phase = 0.0;
			// Carry the current direction into the new curve, with limited
			// travel before braking so a quick tap cannot keep zooming far in.
			const double tangent = std::clamp(velocity / (3.0 * phaseRate), -0.18, 0.18);
			control = std::clamp(start + tangent, 0.0, 1.0);
		}
		if (finished())
			return;

		phase = std::min(1.0, phase + seconds * phaseRate);
		const double rest = 1.0 - phase;
		progress = rest * rest * rest * start + 3.0 * rest * rest * phase * control +
			   phase * phase * (3.0 - 2.0 * phase) * target;
		velocity = 3.0 * rest * (rest * (control - start) + 2.0 * phase * (target - control)) * phaseRate;
	}

private:
	double progress = 0.0;
	double target = 0.0;
	double start = 0.0;
	double control = 0.0;
	double phase = 1.0;
	double velocity = 0.0;
};

// Keep magnification steady across the short lifts between pen strokes.
class PenZoomEnvelope {
public:
	double advance(double target, double seconds)
	{
		if (target > 0.0) {
			releaseDelay = 0.12;
		} else {
			const double held = std::min(releaseDelay, seconds);
			releaseDelay -= held;
			seconds -= held;
		}
		const double timeConstant = target > value ? 0.16 : 0.28;
		value += (target - value) * -std::expm1(-seconds / timeConstant);
		if (std::abs(value - target) < 0.0001)
			value = target;
		return value;
	}

private:
	double value = 0.0;
	double releaseDelay = 0.0;
};

inline double cursor_follow_step(double dx, double dy, double viewWidth, double viewHeight, double speed,
				 double seconds)
{
	const double distance = std::hypot(dx / std::max(1.0, viewWidth), dy / std::max(1.0, viewHeight));
	// Cap the pan at one viewport per second, even for a large pointer jump.
	const double maxStep = distance > 0.0 ? seconds / distance : 1.0;
	return std::min(-std::expm1(-speed * seconds), maxStep);
}

} // namespace zoominator
