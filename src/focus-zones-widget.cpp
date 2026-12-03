#include "focus-zones-widget.hpp"

#include <obs-module.h>
#include <obs.hpp>

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHideEvent>
#include <QLabel>
#include <QListWidget>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTimer>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <cstring>
#include <functional>
#include <mutex>

namespace {

QString focus_text(const char *key)
{
	return QString::fromUtf8(obs_module_text(key));
}

// Scroll the settings page without changing whichever field the pointer crosses.
template<typename Widget> class FocusEditor final : public Widget {
public:
	using Widget::Widget;

protected:
	void wheelEvent(QWheelEvent *event) override { event->ignore(); }
};

} // namespace

class CapturePreview final : public QWidget {
public:
	explicit CapturePreview(QWidget *parent) : QWidget(parent)
	{
		setMinimumHeight(200);
		poll.setInterval(125);
		connect(&poll, &QTimer::timeout, this, [this]() { refreshImage(); });
	}

	~CapturePreview() override { stop(); }

	void stopPermanently()
	{
		stopped = true;
		stop();
	}

	void setCapture(const QString &name)
	{
		if (captureName == name && rendering && !obs_source_removed(capture))
			return;
		stop();
		captureName = name;
		start();
		update();
	}

	void setZones(std::vector<zoominator::FocusZone> zones, int selected)
	{
		if (selectedZone != selected)
			dragging = false;
		regions = std::move(zones);
		selectedZone = selected;
		update();
	}

	std::function<void(const QRectF &, const QSize &)> rectangleDrawn;

protected:
	void showEvent(QShowEvent *event) override
	{
		QWidget::showEvent(event);
		start();
	}

	void hideEvent(QHideEvent *event) override
	{
		stop();
		QWidget::hideEvent(event);
	}

	void paintEvent(QPaintEvent *) override
	{
		QPainter painter(this);
		painter.fillRect(rect(), palette().brush(QPalette::Base));
		const QRectF viewport = imageRect();
		if (viewport.isEmpty()) {
			painter.setPen(palette().color(QPalette::Text));
			painter.drawText(rect(), Qt::AlignCenter, focus_text("Dialog.Focus.NoPreview"));
			return;
		}

		painter.setRenderHint(QPainter::SmoothPixmapTransform);
		painter.drawImage(viewport, image);
		painter.setClipRect(viewport);
		for (size_t i = 0; i < regions.size(); ++i) {
			const auto &zone = regions[i];
			if (!zone.valid() || !zone.appliesTo(captureName))
				continue;
			const QRectF span = zone.rect(sourceSize);
			const QRectF overlay(viewport.left() + span.left() * viewport.width() / sourceSize.width(),
					     viewport.top() + span.top() * viewport.height() / sourceSize.height(),
					     span.width() * viewport.width() / sourceSize.width(),
					     span.height() * viewport.height() / sourceSize.height());
			const bool selected = (int)i == selectedZone;
			QColor color = selected ? QColor(60, 225, 255) : QColor(255, 195, 70);
			painter.setPen(QPen(color, selected ? 2 : 1));
			color.setAlpha(selected ? 55 : 30);
			painter.setBrush(color);
			painter.drawRect(overlay);
		}
		if (dragging) {
			painter.setPen(QPen(Qt::white, 2, Qt::DashLine));
			painter.setBrush(Qt::NoBrush);
			painter.drawRect(QRectF(dragStart, dragEnd).normalized());
		}
	}

	void mousePressEvent(QMouseEvent *event) override
	{
		if (event->button() != Qt::LeftButton || selectedZone < 0 ||
		    !regions[(size_t)selectedZone].appliesTo(captureName) || !imageRect().contains(event->position()))
			return;
		dragStart = dragEnd = event->position();
		dragging = true;
		update();
	}

	void mouseMoveEvent(QMouseEvent *event) override
	{
		if (!dragging)
			return;
		const QRectF viewport = imageRect();
		dragEnd = {std::clamp(event->position().x(), viewport.left(), viewport.right()),
			   std::clamp(event->position().y(), viewport.top(), viewport.bottom())};
		update();
	}

	void mouseReleaseEvent(QMouseEvent *event) override
	{
		if (!dragging || event->button() != Qt::LeftButton)
			return;
		mouseMoveEvent(event);
		dragging = false;
		const QRectF viewport = imageRect();
		const QRectF area = QRectF(dragStart, dragEnd).normalized();
		if (!viewport.isEmpty() && area.width() >= 3.0 && area.height() >= 3.0 && rectangleDrawn) {
			const double sx = sourceSize.width() / viewport.width();
			const double sy = sourceSize.height() / viewport.height();
			rectangleDrawn({(area.x() - viewport.x()) * sx, (area.y() - viewport.y()) * sy, area.width() * sx,
					area.height() * sy},
				       sourceSize);
		}
		update();
	}

private:
	QRectF imageRect() const
	{
		if (image.isNull() || sourceSize.isEmpty())
			return {};
		const QSizeF fitted = QSizeF(sourceSize).scaled(size(), Qt::KeepAspectRatio);
		return {(width() - fitted.width()) / 2.0, (height() - fitted.height()) / 2.0, fitted.width(),
			fitted.height()};
	}

	void start()
	{
		if (stopped || rendering || !isVisible() || captureName.isEmpty())
			return;
		capture = obs_get_source_by_name(captureName.toUtf8().constData());
		if (!capture)
			return;
		obs_source_inc_showing(capture);
		rendering = true;
		obs_add_tick_callback(renderTick, this);
		poll.start();
	}

	void stop()
	{
		poll.stop();
		if (rendering) {
			obs_remove_tick_callback(renderTick, this);
			rendering = false;
			obs_enter_graphics();
			gs_stagesurface_destroy(surface);
			gs_texrender_destroy(render);
			obs_leave_graphics();
			obs_source_dec_showing(capture);
			capture = nullptr;
			surface = nullptr;
			render = nullptr;
		}
		stage = Stage::Render;
		elapsed = 0.125;
		pendingImage = {};
		image = {};
		sourceSize = {};
		dragging = false;
	}

	void refreshImage()
	{
		{
			std::lock_guard<std::mutex> lock(imageMutex);
			if (pendingImage.isNull())
				return;
			image = std::move(pendingImage);
			pendingImage = {};
			if (sourceSize != pendingSize)
				dragging = false;
			sourceSize = pendingSize;
		}
		update();
	}

	static void renderTick(void *data, float seconds)
	{
		auto &preview = *static_cast<CapturePreview *>(data);
		preview.elapsed += (double)seconds;
		if (preview.stage == Stage::Render && preview.elapsed < 0.125)
			return;
		obs_enter_graphics();
		preview.renderFrame();
		obs_leave_graphics();
	}

	void renderFrame()
	{
		switch (stage) {
		case Stage::Render: {
			elapsed = 0.0;
			const QSize input((int)obs_source_get_width(capture), (int)obs_source_get_height(capture));
			if (input.isEmpty() || obs_source_removed(capture))
				return;
			const QSize output = input.scaled(QSize(640, 400), Qt::KeepAspectRatio).expandedTo(QSize(1, 1));
			if (!render)
				render = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
			if (output != renderSize || !surface) {
				gs_stagesurface_destroy(surface);
				surface = gs_stagesurface_create((uint32_t)output.width(), (uint32_t)output.height(), GS_RGBA);
				renderSize = output;
			}
			if (!render || !surface)
				return;

			gs_texrender_reset(render);
			if (!gs_texrender_begin(render, (uint32_t)output.width(), (uint32_t)output.height()))
				return;

			vec4 clear{};
			gs_clear(GS_CLEAR_COLOR, &clear, 0.0f, 0);
			gs_viewport_push();
			gs_projection_push();
			gs_matrix_push();
			gs_matrix_identity();
			gs_set_viewport(0, 0, output.width(), output.height());
			gs_ortho(0.0f, (float)input.width(), 0.0f, (float)input.height(), -100.0f, 100.0f);
			gs_blend_state_push();
			gs_blend_function(GS_BLEND_ONE, GS_BLEND_ZERO);
			obs_source_video_render(capture);
			gs_blend_state_pop();
			gs_matrix_pop();
			gs_projection_pop();
			gs_viewport_pop();
			gs_texrender_end(render);
			renderSourceSize = input;
			stage = Stage::StageTexture;
			break;
		}
		case Stage::StageTexture:
			gs_stage_texture(surface, gs_texrender_get_texture(render));
			stage = Stage::ReadPixels;
			break;
		case Stage::ReadPixels: {
			uint8_t *pixels = nullptr;
			uint32_t stride = 0;
			if (gs_stagesurface_map(surface, &pixels, &stride)) {
				QImage frame(renderSize, QImage::Format_RGBX8888);
				if (!frame.isNull()) {
					for (int y = 0; y < frame.height(); ++y)
						std::memcpy(frame.scanLine(y), pixels + (size_t)y * stride,
							    (size_t)frame.bytesPerLine());
				}
				gs_stagesurface_unmap(surface);
				std::lock_guard<std::mutex> lock(imageMutex);
				pendingImage = std::move(frame);
				pendingSize = renderSourceSize;
			}
			stage = Stage::Render;
			break;
		}
		}
	}

	enum class Stage { Render, StageTexture, ReadPixels };
	Stage stage = Stage::Render;
	double elapsed = 0.125;
	gs_texrender_t *render = nullptr;
	gs_stagesurf_t *surface = nullptr;
	QSize renderSourceSize;
	QSize renderSize;

	std::mutex imageMutex;
	QImage pendingImage;
	QSize pendingSize;
	QImage image;
	QSize sourceSize;
	QTimer poll;
	OBSSourceAutoRelease capture;
	QString captureName;
	std::vector<zoominator::FocusZone> regions;
	int selectedZone = -1;
	bool rendering = false;
	bool stopped = false;
	bool dragging = false;
	QPointF dragStart;
	QPointF dragEnd;
};

FocusZonesWidget::FocusZonesWidget(QWidget *parent) : QWidget(parent)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(20, 20, 20, 20);
	layout->setSpacing(10);

	auto *toolbar = new QHBoxLayout;
	enabled = new QCheckBox(focus_text("Dialog.Focus.AutoZoom"), this);
	captureSelector = new FocusEditor<QComboBox>(this);
	auto *captureLabel = new QLabel(focus_text("Dialog.Focus.EditCapture"), this);
	captureLabel->setBuddy(captureSelector);
	toolbar->addWidget(enabled);
	toolbar->addStretch();
	toolbar->addWidget(captureLabel);
	toolbar->addWidget(captureSelector, 1);
	layout->addLayout(toolbar);

	auto *body = new QHBoxLayout;
	auto *visual = new QVBoxLayout;
	preview = new CapturePreview(this);
	visual->addWidget(preview, 1);
	auto *help = new QLabel(focus_text("Dialog.Focus.DrawHelp"), this);
	help->setWordWrap(true);
	visual->addWidget(help);
	body->addLayout(visual, 3);

	auto *side = new QVBoxLayout;
	list = new QListWidget(this);
	list->setMinimumWidth(210);
	list->setMinimumHeight(78);
	list->setAccessibleName(focus_text("Dialog.Tab.FocusZones"));
	side->addWidget(list, 1);

	auto *actions = new QHBoxLayout;
	add = new QPushButton(focus_text("Dialog.Focus.Add"), this);
	remove = new QPushButton(focus_text("Dialog.Focus.Remove"), this);
	moveUp = new QPushButton(QStringLiteral("↑"), this);
	moveDown = new QPushButton(QStringLiteral("↓"), this);
	moveUp->setAccessibleName(focus_text("Dialog.Focus.MoveUp"));
	moveDown->setAccessibleName(focus_text("Dialog.Focus.MoveDown"));
	moveUp->setToolTip(moveUp->accessibleName());
	moveDown->setToolTip(moveDown->accessibleName());
	for (auto *button : {add, remove, moveUp, moveDown}) {
		button->setAutoDefault(false);
		actions->addWidget(button);
	}
	side->addLayout(actions);

	editor = new QWidget(this);
	auto *fields = new QGridLayout(editor);
	fields->setContentsMargins(0, 0, 0, 0);

	auto makeAxis = [&](int row, const char *dimension, const char *first, const char *second,
			    zoominator::FocusAxis zoominator::FocusZone::*axis) {
		auto *pixels = new FocusEditor<QSpinBox>(editor);
		pixels->setKeyboardTracking(false);
		pixels->setRange(0, 32768);
		pixels->setSuffix(focus_text("Unit.Pixels"));
		pixels->setSpecialValueText(focus_text("Dialog.Focus.PercentMode"));
		pixels->setToolTip(focus_text("Dialog.Focus.SizeHelp"));
		auto *sizeLabel = new QLabel(focus_text(dimension), editor);
		sizeLabel->setBuddy(pixels);
		fields->addWidget(sizeLabel, row, 0);
		fields->addWidget(pixels, row, 1, 1, 2);

		auto makeEdge = [&](int column, const char *label, double zoominator::FocusAxis::*edge) {
			auto *spin = new FocusEditor<QDoubleSpinBox>(editor);
			spin->setKeyboardTracking(false);
			spin->setDecimals(2);
			spin->setRange(0.0, 100.0);
			spin->setSuffix(focus_text("Unit.Percent"));
			auto *edgeLabel = new QLabel(focus_text(label), editor);
			edgeLabel->setBuddy(spin);
			fields->addWidget(edgeLabel, row + 1, column);
			fields->addWidget(spin, row + 2, column);
			connect(spin, &QDoubleSpinBox::valueChanged, this, [this, axis, edge](double value) {
				if (auto *zone = editedZone()) {
					(zone->*axis).*edge = value;
					refreshPreview();
				}
			});
			return spin;
		};
		auto *start = makeEdge(1, first, &zoominator::FocusAxis::start);
		auto *end = makeEdge(2, second, &zoominator::FocusAxis::end);
		connect(pixels, &QSpinBox::valueChanged, this, [this, axis](int value) {
			if (auto *zone = editedZone()) {
				(zone->*axis).pixels = value;
				refreshPreview();
			}
		});
		return AxisControls{start, end, pixels};
	};
	horizontal = makeAxis(0, "Dialog.Focus.Width", "Dialog.Focus.Left", "Dialog.Focus.Right",
			      &zoominator::FocusZone::horizontal);
	vertical = makeAxis(3, "Dialog.Focus.Height", "Dialog.Focus.Top", "Dialog.Focus.Bottom",
			    &zoominator::FocusZone::vertical);
	side->addWidget(editor);

	auto *weights = new QLabel(focus_text("Dialog.Focus.WeightsHelp"), this);
	weights->setWordWrap(true);
	side->addWidget(weights);
	body->addLayout(side, 2);
	layout->addLayout(body, 1);

	connect(list, &QListWidget::currentRowChanged, this, [this](int row) { loadRow(row); });
	connect(captureSelector, &QComboBox::currentIndexChanged, this, [this]() {
		commitEdits();
		refreshList(0);
	});
	connect(add, &QPushButton::clicked, this, [this]() {
		const QString capture = editingCapture();
		if (capture.isEmpty())
			return;
		commitEdits();
		focusZones.push_back({capture, {}, {}});
		refreshList((int)visibleZones.size());
	});
	connect(remove, &QPushButton::clicked, this, [this]() {
		const int row = list->currentRow();
		if (row < 0)
			return;
		focusZones.erase(focusZones.begin() + visibleZones[(size_t)row]);
		refreshList(row);
	});

	auto move = [this](int offset) {
		const int from = list->currentRow();
		const int to = from + offset;
		if (from < 0 || to < 0 || (size_t)to >= visibleZones.size())
			return;
		commitEdits();
		std::swap(focusZones[visibleZones[(size_t)from]], focusZones[visibleZones[(size_t)to]]);
		refreshList(to);
	};
	connect(moveUp, &QPushButton::clicked, this, [move]() { move(-1); });
	connect(moveDown, &QPushButton::clicked, this, [move]() { move(1); });

	preview->rectangleDrawn = [this](const QRectF &rect, const QSize &size) {
		if (auto *zone = editedZone()) {
			zone->horizontal.setFromSpan(rect.x(), rect.width(), size.width());
			zone->vertical.setFromSpan(rect.y(), rect.height(), size.height());
			loadRow(list->currentRow());
		}
	};

	setCaptures({});
}

void FocusZonesWidget::setCaptures(const QStringList &names)
{
	if (captureSelector->count() > 0 && names == knownCaptures) {
		refreshPreview();
		return;
	}
	const QString previous = editingCapture();
	const int row = list->currentRow();
	knownCaptures = names;
	refreshCaptures(previous);
	if (previous == editingCapture() && !previous.isEmpty()) {
		refreshPreview();
		return;
	}
	refreshList(row < 0 ? 0 : row);
}

void FocusZonesWidget::refreshCaptures(const QString &preferred)
{
	QStringList targets = knownCaptures;
	for (const auto &zone : focusZones)
		if (!zone.capture.isEmpty() && !targets.contains(zone.capture))
			targets.append(zone.capture);
	if (!preferred.isEmpty() && !targets.contains(preferred))
		targets.append(preferred);
	scopeSharedZones(targets);

	const QSignalBlocker blocker(captureSelector);
	captureSelector->clear();
	if (targets.isEmpty())
		captureSelector->addItem(focus_text("Dialog.Focus.SelectCapture"), QString());
	for (const QString &name : targets) {
		const QString label = knownCaptures.contains(name) ? name : focus_text("Dialog.Focus.MissingCapture").arg(name);
		captureSelector->addItem(label, name);
	}
	captureSelector->setCurrentIndex(std::max(0, captureSelector->findData(preferred)));
}

void FocusZonesWidget::scopeSharedZones(const QStringList &targets)
{
	const auto isShared = [](const auto &zone) { return zone.capture.isEmpty(); };
	if (targets.isEmpty() || std::none_of(focusZones.begin(), focusZones.end(), isShared))
		return;

	// Preserve the priority of older shared zones within each capture's list.
	std::vector<zoominator::FocusZone> scoped;
	for (const auto &zone : focusZones) {
		if (isShared(zone)) {
			for (const QString &target : targets)
				scoped.push_back({target, zone.horizontal, zone.vertical});
		} else {
			scoped.push_back(zone);
		}
	}
	focusZones = std::move(scoped);
}

void FocusZonesWidget::load(bool on, const std::vector<zoominator::FocusZone> &zones, int row,
			    const QString &capture)
{
	enabled->setChecked(on);
	focusZones = zones;
	const int previousRow = zones.empty() ? 0 : std::clamp(row, 0, (int)zones.size() - 1);
	QString target = capture;
	if (target.isEmpty() && !zones.empty())
		target = zones[(size_t)previousRow].capture;
	refreshCaptures(target);
	const QString current = editingCapture();
	const int scopedRow = (int)std::count_if(zones.begin(), zones.begin() + previousRow,
						 [&](const auto &zone) { return zone.appliesTo(current); });
	refreshList(scopedRow);
}

int FocusZonesWidget::selectedZoneIndex() const
{
	const int row = list->currentRow();
	return row >= 0 ? (int)visibleZones[(size_t)row] : -1;
}

QString FocusZonesWidget::editingCapture() const
{
	return captureSelector->currentData().toString();
}

bool FocusZonesWidget::autoZoomEnabled() const
{
	return enabled->isChecked();
}

void FocusZonesWidget::stopPreview()
{
	preview->stopPermanently();
}

void FocusZonesWidget::refreshList(int row)
{
	const QSignalBlocker blockList(list);
	const QString capture = editingCapture();
	visibleZones.clear();
	list->clear();
	add->setEnabled(!capture.isEmpty());
	if (!capture.isEmpty()) {
		for (size_t i = 0; i < focusZones.size(); ++i) {
			if (focusZones[i].capture != capture)
				continue;
			visibleZones.push_back(i);
			list->addItem(focus_text("Dialog.Focus.Rectangle").arg(visibleZones.size()));
		}
	}
	const int selected = list->count() > 0 ? std::clamp(row, 0, list->count() - 1) : -1;
	list->setCurrentRow(selected);
	loadRow(selected);
}

void FocusZonesWidget::loadRow(int row)
{
	loading = true;
	const bool selected = row >= 0;
	editor->setEnabled(selected);
	remove->setEnabled(selected);
	moveUp->setEnabled(row > 0);
	moveDown->setEnabled(selected && row + 1 < list->count());
	if (selected) {
		const auto &zone = focusZones[visibleZones[(size_t)row]];
		auto loadAxis = [](const AxisControls &controls, const zoominator::FocusAxis &axis) {
			controls.start->setValue(axis.start);
			controls.end->setValue(axis.end);
			controls.pixels->setValue(axis.pixels);
		};
		loadAxis(horizontal, zone.horizontal);
		loadAxis(vertical, zone.vertical);
	}
	loading = false;
	refreshPreview();
}

void FocusZonesWidget::commitEdits()
{
	if (list->currentRow() < 0)
		return;
	for (const AxisControls &axis : {horizontal, vertical}) {
		axis.start->interpretText();
		axis.end->interpretText();
		axis.pixels->interpretText();
	}
}

zoominator::FocusZone *FocusZonesWidget::editedZone()
{
	const int row = list->currentRow();
	return !loading && row >= 0 ? &focusZones[visibleZones[(size_t)row]] : nullptr;
}

void FocusZonesWidget::refreshPreview()
{
	std::vector<zoominator::FocusZone> regions;
	regions.reserve(visibleZones.size());
	for (size_t i = 0; i < visibleZones.size(); ++i) {
		const auto &zone = focusZones[visibleZones[i]];
		regions.push_back(zone);
		list->item((int)i)->setToolTip(zone.valid() ? QString() : focus_text("Dialog.Focus.InvalidEdges"));
	}
	preview->setCapture(editingCapture());
	preview->setZones(std::move(regions), list->currentRow());
}
