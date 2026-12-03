#pragma once

#include <QRectF>
#include <QSize>
#include <QString>

#include <algorithm>
#include <cmath>
#include <utility>

namespace zoominator {

struct FocusAxis {
	double start = 25.0;
	double end = 75.0;
	int pixels = 0;

	bool valid() const { return pixels > 0 || start < end; }

	std::pair<double, double> resolve(double length) const
	{
		if (pixels <= 0)
			return {length * start / 100.0, length * (end - start) / 100.0};

		const double extent = std::min<double>(pixels, length);
		const double weight = start + end > 0.0 ? start / (start + end) : 0.5;
		return {(length - extent) * weight, extent};
	}

	void setFromSpan(double offset, double extent, double length)
	{
		if (pixels <= 0) {
			start = offset * 100.0 / length;
			end = (offset + extent) * 100.0 / length;
			return;
		}

		pixels = std::max(1, (int)std::lround(extent));
		const double travel = length - pixels;
		// A full-span selection has no position. Keep its existing weights.
		if (travel > 0.0) {
			start = 100.0 * std::clamp(offset / travel, 0.0, 1.0);
			end = 100.0 - start;
		}
	}
};

struct FocusZone {
	QString capture; // Empty applies to any included PipeWire capture.
	FocusAxis horizontal;
	FocusAxis vertical;

	bool valid() const { return horizontal.valid() && vertical.valid(); }
	bool appliesTo(const QString &name) const { return capture.isEmpty() || capture == name; }

	QRectF rect(const QSize &size) const
	{
		const auto [x, width] = horizontal.resolve(size.width());
		const auto [y, height] = vertical.resolve(size.height());
		return {x, y, width, height};
	}
};

} // namespace zoominator
